//webgpu gx shaders , one source : common raster tex tev pe copy main (this order , CMakeLists.txt) .
//common : bindings , layout constants (wg.h , setup/setup.h) , 64 bit integer helpers , the quad state
//shared by the modules . everything is integer math (setup/setup.h's model) , bit exact w/ the sw backend
//
//module interface (raster_main in main.wgsl calls them in this order , per prim of the tile list , for the
//invocation's 2x2 quad) :
//  state change (prim.st differs from the last prim's) : st_base set , then pe_setup() tev_setup() tex_setup()
//  raster.wgsl : rs_cover(p) -> mask , rs_attrs(p) fills q (z , clr , tc) for all 4 pixels
//  pe.wgsl : pe_early() -> bool : field mask , early z on q.mask (false : nothing left)
//  tev.wgsl : tev_shade() : q -> qo (color , z , mask & alpha test) , samples through tex_sample
//  tex.wgsl : tex_sample(map , st (s17.7 texels , 4 pixels) , mask) -> 4 texels r g b a (0-255)
//  pe.wgsl : pe_late() : qo.mask , late z , fog , blend/logic , dither , format , masks -> fbc/fbz
//the quad's efb pixels live in fbc/fbz (color/z words , sw/sw.h encoding) from load to store (main.wgsl) ; rgb565_z16
//(the dispatch's tiles[1] bit 0 , f2) : pixel i's 2 sample words at 2i , 2i + 1 (gx/gx_efb.h)
//copy.wgsl : its own entry points , run by wg_copy (wg_run , params in prm)
//modules decode what they need from the state slot (bp , tevreg , their aux words from wg_*_state)

const EFB_W = 640u;
const EFB_H = 528u;
const EFB_PIX = 337920u;//640 * 528 , z words start here
const TILES_X = 20u;
const PRIM_W = 192u;//GX_PRIM_WORDS
const PW_E = 4u;
const PW_DX = 7u;
const PW_DY = 10u;
const PW_BIAS = 13u;
const PW_ST = 14u;
const PW_FLAGS = 15u;
const PW_Z = 16u;//k sx sy (lo hi)
const PW_C = 22u;//[chan][r g b a] , k sx sy
const PW_TK = 46u;
const PW_T = 48u;//[coord][s t q] , k sx sy (lo hi)
const PF_TC0 = 0x100u;
const PF_TCA = 0x10000u;
const TL_IDX = 1364u;//WG_TL_IDX
const ST_W = 512u;
const SW_TEVREG = 256u;
const SW_SEQ = 272u;
const SW_OFSX = 273u;
const SW_OFSY = 274u;
const SA_PE = 288u;
const SA_TEV = 320u;
const SA_TEX = 384u;
const TC_TMEM = 0u;//byte offset of the tmem image in tc
const OUT_BB = 2097664u;//WG_OUT_BB / 4
const BB_TILES = 340u;//GX_TILES

@group(0) @binding(0) var<storage, read_write> fb: array<u32>;
@group(0) @binding(1) var<storage, read_write> tc: array<u32>;
@group(0) @binding(2) var<storage, read> prims: array<u32>;
@group(0) @binding(3) var<storage, read> tiles: array<u32>;
@group(0) @binding(4) var<storage, read> stb: array<u32>;
@group(0) @binding(5) var<storage, read_write> outb: array<u32>;
@group(0) @binding(6) var<uniform> prm: array<vec4<u32>, 16>;

fn prm_w(i: u32) -> u32 {
	return prm[i >> 2u][i & 3u];
}

//the current state slot
var<private> st_base: u32;
fn bp(r: u32) -> u32 {
	return stb[st_base + r];
}
//bp 0xE0 + r (0-7) as a tev color reg (k 0) / konst reg (k 1) , the last write of each (gx_types.h tevreg)
fn tevreg(k: u32, r: u32) -> u32 {
	return stb[st_base + SW_TEVREG + k * 8u + r];
}
fn aux_pe(i: u32) -> u32 {
	return stb[st_base + SA_PE + i];
}
fn aux_tev(i: u32) -> u32 {
	return stb[st_base + SA_TEV + i];
}
fn aux_tex(i: u32) -> u32 {
	return stb[st_base + SA_TEX + i];
}

//gx_quad / gx_quad_out (gx_types.h)
struct Quad {
	x: i32,
	y: i32,
	mask: u32,
	z: array<u32, 4>,
	zf: array<u32, 6>,//z for the fog (setup/fog.h gx_fz_set) , set w/ fog only
	clr: array<array<vec4<i32>, 4>, 2>,//[chan][pixel]
	tc: array<array<vec2<i32>, 4>, 8>,//[coord][pixel] s17.7
	sm: u32,//multisampling : covered samples , bit 3 i + k
}
struct QuadOut {
	c: array<vec4<u32>, 4>,
	z: array<u32, 4>,
	zf: u32,
	mask: u32,
}
var<private> q: Quad;
var<private> qo: QuadOut;
var<private> fbc: array<u32, 8>;
var<private> fbz: array<u32, 8>;
var<private> f2: bool;

//rgb565_z16 (gx/gx_efb.h) : the even word of pixel (x , y) , the samples of 2 words , the 16 bit z
const F2_H = 264u;
fn f2_idx(x: u32, y: u32) -> u32 {
	let r = 2u * (y & ~1u) + 2u * ((x >> 5u) & 1u) + (x & 1u);
	return r * EFB_W + 64u * (x >> 6u) + 4u * ((x & 31u) >> 1u) + 2u * ((y ^ (x >> 5u)) & 1u);
}
fn f2_get(w0: u32, w1: u32) -> vec3<u32> {
	return vec3<u32>(w0 & 0xFFFFu, ((w0 >> 16u) & 0xFFu) | ((w1 & 0xFFu) << 8u), (w1 >> 8u) & 0xFFFFu);
}
fn f2_set(s: vec3<u32>) -> vec2<u32> {
	return vec2<u32>(((s.y & 0xFFu) << 16u) | (s.x & 0xFFFFu), ((s.z & 0xFFFFu) << 8u) | ((s.y >> 8u) & 0xFFu));
}
fn zcomp(zf: u32, z: u32) -> u32 {
	let zz = z & 0xFFFFFFu;
	let f = zf & 3u;
	var u: u32;
	if (f == 0u) {
		u = zz >> 8u;
	} else {
		let eb = f + 1u;
		let emax = select(select(12u, 7u, f == 2u), 3u, f == 1u);
		let base = 8u + f;
		let n = countLeadingZeros(~(zz << 8u) | 0xFFu);
		let e = min(n, emax);
		let m = 16u - eb;
		let sh = i32(base) - i32(min(e, emax - 1u));
		u = (e << m) | ((zz >> u32(max(sh, 0))) & ((1u << m) - 1u));
	}
	return select(u, ~u & 0xFFFFu, (zf & 4u) != 0u);
}

//64 bit integers : vec2<u32>(lo , hi) , two's complement
fn l_add(a: vec2<u32>, b: vec2<u32>) -> vec2<u32> {
	let lo = a.x + b.x;
	return vec2<u32>(lo, a.y + b.y + select(0u, 1u, lo < a.x));
}
fn l_neg(a: vec2<u32>) -> vec2<u32> {
	return l_add(~a, vec2<u32>(1u, 0u));
}
fn l_isneg(a: vec2<u32>) -> bool {
	return (a.y >> 31u) != 0u;
}
fn l_eq0(a: vec2<u32>) -> bool {
	return (a.x | a.y) == 0u;
}
//u32 x u32 -> u64
fn l_mulu(a: u32, b: u32) -> vec2<u32> {
	let a0 = a & 0xFFFFu;
	let a1 = a >> 16u;
	let b0 = b & 0xFFFFu;
	let b1 = b >> 16u;
	let p00 = a0 * b0;
	let p01 = a0 * b1;
	let p10 = a1 * b0;
	let mid = (p00 >> 16u) + (p01 & 0xFFFFu) + (p10 & 0xFFFFu);
	return vec2<u32>((p00 & 0xFFFFu) | (mid << 16u), a1 * b1 + (p01 >> 16u) + (p10 >> 16u) + (mid >> 16u));
}
//i32 x i32 -> s64
fn l_mul(a: i32, b: i32) -> vec2<u32> {
	let m = l_mulu(select(bitcast<u32>(a), 0u - bitcast<u32>(a), a < 0), select(bitcast<u32>(b), 0u - bitcast<u32>(b), b < 0));
	return select(m, l_neg(m), (a < 0) != (b < 0));
}
//s64 x b , |b| < 2^16 , mod 2^64
fn l_muls(a: vec2<u32>, b: i32) -> vec2<u32> {
	let m = u32(abs(b));
	let p = (a.x >> 16u) * m;
	let r = l_add(vec2<u32>((a.x & 0xFFFFu) * m, a.y * m), vec2<u32>(p << 16u, p >> 16u));
	return select(r, l_neg(r), b < 0);
}
//arithmetic shift right , 0 <= s < 64
fn l_sar(a: vec2<u32>, s: u32) -> vec2<u32> {
	if (s == 0u) {
		return a;
	}
	let hs = bitcast<i32>(a.y);
	if (s < 32u) {
		return vec2<u32>((a.x >> s) | (a.y << (32u - s)), bitcast<u32>(hs >> s));
	}
	return vec2<u32>(bitcast<u32>(hs >> (s - 32u)), bitcast<u32>(hs >> 31u));
}
//shift left , 0 <= s < 64
fn l_shl(a: vec2<u32>, s: u32) -> vec2<u32> {
	if (s == 0u) {
		return a;
	}
	if (s < 32u) {
		return vec2<u32>(a.x << s, (a.y << s) | (a.x >> (32u - s)));
	}
	return vec2<u32>(0u, a.x << (s - 32u));
}
//bits of an unsigned value (0 for 0 , else floor(log2) + 1)
fn l_bits(a: vec2<u32>) -> u32 {
	if (a.y != 0u) {
		return 33u + firstLeadingBit(a.y);
	}
	if (a.x != 0u) {
		return 1u + firstLeadingBit(a.x);
	}
	return 0u;
}
