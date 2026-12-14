//webgpu gx shaders , one source : common raster tex tev pe copy main (this order , CMakeLists.txt) .
//common : bindings , layout constants (wg.h , setup/setup.h) , 64 bit integer helpers , the quad state
//shared by the modules . everything is integer math (setup/setup.h's model) , bit exact w/ the sw backend
//
//module interface (raster_main in main.wgsl calls them in this order , per prim of the tile list , for the
//invocation's 2x2 quad) :
//  state change (prim.st differs from the last prim's) : st_base set , then pe_setup() tev_setup() tex_setup()
//  raster.wgsl : rs_cover(p) -> mask (edges in rs_e) , rs_attrs(p) fills q (z , clr , tc) for all 4 pixels
//  pe.wgsl : pe_early() -> bool : field mask , early z on q.mask (false : nothing left)
//  tev.wgsl : tev_shade() : q -> qo (color , z , mask & alpha test) , samples through tex_sample
//  tex.wgsl : tex_sample(map , st (s17.7 texels , 4 pixels) , mask) -> 4 texels r g b a (0-255)
//  pe.wgsl : pe_late() : qo.mask , late z , fog , blend/logic , dither , format , masks -> fbc/fbz
//the quad's efb pixels live in fbc/fbz (color/z words , sw/sw.h encoding) from load to store (main.wgsl)
//copy.wgsl : its own entry points , run by wg_copy (wg_run , params in prm)
//modules decode what they need from the state slot (bp , tevreg , their aux words from wg_*_state)

const EFB_W = 640u;
const EFB_H = 528u;
const EFB_PIX = 337920u;//640 * 528 , z words start here
const TILES_X = 20u;
const PRIM_W = 120u;//GX_PRIM_WORDS
const PW_E = 4u;
const PW_DX = 7u;
const PW_DY = 10u;
const PW_BIAS = 13u;
const PW_AREA = 14u;
const PW_ST = 15u;
const PW_FLAGS = 16u;
const PW_N = 17u;
const PW_Z = 20u;
const PW_C = 23u;//[chan][r g b a][vertex]
const PW_T = 47u;//[coord][s t q][vertex]
const PW_TSH = 119u;
const PF_LINEAR = 0x40u;
const PF_TC0 = 0x100u;
const TC_NLIM = vec2<u32>(0u, 0x8000u);//2^47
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
	clr: array<array<vec4<i32>, 4>, 2>,//[chan][pixel]
	tc: array<array<vec2<i32>, 4>, 8>,//[coord][pixel] s17.7
}
struct QuadOut {
	c: array<vec4<u32>, 4>,
	z: array<u32, 4>,
	mask: u32,
}
var<private> q: Quad;
var<private> qo: QuadOut;
var<private> fbc: array<u32, 4>;
var<private> fbz: array<u32, 4>;

//64 bit integers : vec2<u32>(lo , hi) , two's complement
fn l_i(a: i32) -> vec2<u32> {
	return vec2<u32>(bitcast<u32>(a), select(0u, 0xFFFFFFFFu, a < 0));
}
fn l_add(a: vec2<u32>, b: vec2<u32>) -> vec2<u32> {
	let lo = a.x + b.x;
	return vec2<u32>(lo, a.y + b.y + select(0u, 1u, lo < a.x));
}
fn l_neg(a: vec2<u32>) -> vec2<u32> {
	return l_add(~a, vec2<u32>(1u, 0u));
}
fn l_sub(a: vec2<u32>, b: vec2<u32>) -> vec2<u32> {
	return l_add(a, l_neg(b));
}
fn l_isneg(a: vec2<u32>) -> bool {
	return (a.y >> 31u) != 0u;
}
fn l_abs(a: vec2<u32>) -> vec2<u32> {
	return select(a, l_neg(a), l_isneg(a));
}
fn l_lt(a: vec2<u32>, b: vec2<u32>) -> bool {
	if (a.y != b.y) {
		return bitcast<i32>(a.y) < bitcast<i32>(b.y);
	}
	return a.x < b.x;
}
//clamp(a , -l , l)
fn l_clamp(a: vec2<u32>, l: vec2<u32>) -> vec2<u32> {
	if (l_lt(l, a)) {
		return l;
	}
	if (l_lt(a, l_neg(l))) {
		return l_neg(l);
	}
	return a;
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
//i32 x u32 -> s64
fn l_mul_iu(a: i32, b: u32) -> vec2<u32> {
	let m = l_mulu(select(bitcast<u32>(a), 0u - bitcast<u32>(a), a < 0), b);
	return select(m, l_neg(m), a < 0);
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
//(u1:u0) / v , u1 < v , -> (quotient , remainder) , long division in 16 bit digits
fn divlu(u1: u32, u0: u32, v0: u32) -> vec2<u32> {
	let s = 31u - firstLeadingBit(v0);
	let v = v0 << s;
	let vn1 = v >> 16u;
	let vn0 = v & 0xFFFFu;
	var un32 = u1 << s;
	if (s != 0u) {
		un32 = un32 | (u0 >> (32u - s));
	}
	let un10 = u0 << s;
	let un1 = un10 >> 16u;
	let un0 = un10 & 0xFFFFu;
	var q1 = un32 / vn1;
	var rh = un32 - q1 * vn1;
	loop {
		if (q1 >= 0x10000u || q1 * vn0 > ((rh << 16u) | un1)) {
			q1 = q1 - 1u;
			rh = rh + vn1;
			if (rh < 0x10000u) {
				continue;
			}
		}
		break;
	}
	let un21 = (un32 << 16u) + un1 - q1 * v;
	var q0 = un21 / vn1;
	rh = un21 - q0 * vn1;
	loop {
		if (q0 >= 0x10000u || q0 * vn0 > ((rh << 16u) | un0)) {
			q0 = q0 - 1u;
			rh = rh + vn1;
			if (rh < 0x10000u) {
				continue;
			}
		}
		break;
	}
	return vec2<u32>((q1 << 16u) | q0, ((un21 << 16u) + un0 - q0 * v) >> s);
}
//clamp(floor(n / d) , -lim , lim) , d > 0 (setup.h gx_divs)
fn l_divs(n: vec2<u32>, d: i32, lim: i32) -> i32 {
	let ng = l_isneg(n);
	let m = l_abs(n);
	let ud = bitcast<u32>(d);
	let ul = bitcast<u32>(lim);
	if (m.y >= ud) {
		return select(lim, -lim, ng);
	}
	let qr = divlu(m.y, m.x, ud);
	if (!ng) {
		return bitcast<i32>(min(qr.x, ul));
	}
	let c = qr.x + select(0u, 1u, qr.y != 0u);
	if (c > ul || c < qr.x) {
		return -lim;
	}
	return -bitcast<i32>(c);
}
