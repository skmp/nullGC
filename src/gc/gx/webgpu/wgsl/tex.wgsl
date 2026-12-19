//textures (tex+tc module) : the maps of the state (aux_tex words from wg_tex_state) , raw guest texels from
//tc decoded here (every format , tlut from the tmem image) , wrap , filter , lod per quad , mips (tex/tex.cpp)
//tc words are the guest bytes as stored , a u32 read is the little endian view , tc_be swaps it to the be
//word the sw decoders see . a texel is decoded on its own : block , word , field , widen (tex/tex_dec.cpp)
//map descriptor (16 aux words , wg_tex.cpp) : 0 flags (bit 0 ok , 1 preloaded , 4-7 format , 8-9 wrap s ,
//10-11 wrap t , 12 mag , 13-15 min , 16 diagonal lod , 17-18 tlut format , 19 field mode) , 1 w | h << 16 ,
//2 levels | bad levels << 16 , 3 bias (1/32) , 4 min lod , 5 max lod (1/16) , 6 a , 7 b , 8 tlut

const TMEM_MASK = 0xFFFFFu;

fn tex_setup() {
}

fn tc_be(a: u32) -> u32 {
	let v = tc[a >> 2u];
	return (v << 24u) | ((v & 0xFF00u) << 8u) | ((v >> 8u) & 0xFF00u) | (v >> 24u);
}

//block geometry (log2 texels) , level bytes
fn tx_wl(f: u32) -> u32 {
	return select(2u, 3u, f == 0u || f == 1u || f == 2u || f == 8u || f == 9u || f == 14u);
}
fn tx_hl(f: u32) -> u32 {
	return select(2u, 3u, f == 0u || f == 8u || f == 14u);
}
fn tx_lbytes(f: u32, w: u32, h: u32) -> u32 {
	let wl = tx_wl(f);
	let hl = tx_hl(f);
	let bx = (w + (1u << wl) - 1u) >> wl;
	let by = (h + (1u << hl) - 1u) >> hl;
	return bx * by * select(32u, 64u, f == 6u);
}

//widen n bit fields
fn x3(v: u32) -> u32 {
	return (v << 5u) | (v << 2u) | (v >> 1u);
}
fn x5(v: u32) -> u32 {
	return (v << 3u) | (v >> 2u);
}
fn x6(v: u32) -> u32 {
	return (v << 2u) | (v >> 4u);
}
fn c565(v: u32) -> vec4<u32> {
	return vec4<u32>(x5(v >> 11u), x6((v >> 5u) & 63u), x5(v & 31u), 255u);
}
fn c5a3(v: u32) -> vec4<u32> {
	if ((v & 0x8000u) != 0u) {
		return vec4<u32>(x5((v >> 10u) & 31u), x5((v >> 5u) & 31u), x5(v & 31u), 255u);
	}
	return vec4<u32>(((v >> 8u) & 15u) * 17u, ((v >> 4u) & 15u) * 17u, (v & 15u) * 17u, x3((v >> 12u) & 7u));
}
fn cia8(v: u32) -> vec4<u32> {
	let i = v & 255u;
	return vec4<u32>(i, i, i, v >> 8u);
}
//palette entry idx of texel x , y (be halfwords in tmem , the tlut at tmem byte tl : line (tl line | idx) & 0x3FFF , word
//(x & 1) * 3 + (y & 1) * 12 , tex_int.h tex_tlut_addr) , format tf , ci format f (tf 3 : a part of the entry)
fn ctlut(tf: u32, f: u32, tl: u32, idx: u32, x: u32, y: u32) -> vec4<u32> {
	let a = 0x80000u + ((((tl - 0x80000u) >> 5u) | idx) & 0x3FFFu) * 32u + ((x & 1u) * 3u + (y & 1u) * 12u) * 2u;
	let w = tc_be(TC_TMEM + (a & ~3u));
	let v = select(w >> 16u, w & 0xFFFFu, (a & 2u) != 0u);
	if (tf == 1u) {
		return c565(v);
	}
	if (tf == 2u) {
		return c5a3(v);
	}
	if (tf == 0u) {
		return cia8(v);
	}
	if (f == 8u) {
		return vec4<u32>(((v >> (12u - ((x & 1u) * 2u + (y & 1u)) * 4u)) & 15u) * 17u);
	}
	let b = (v >> (8u - (x & 1u) * 8u)) & 255u;
	if (f == 9u) {
		return vec4<u32>(b);
	}
	return vec4<u32>((b & 15u) * 17u, (b & 15u) * 17u, (b & 15u) * 17u, (b >> 4u) * 17u);
}

//a level : a , b (tc byte offset or tmem even/odd) , w , h , pitch (blocks a row)
struct TxLv {
	a: u32,
	b: u32,
	w: u32,
	h: u32,
	p: u32,
}

//word i of block k (rgba8 : 16 words , ar then gb)
fn tx_word(pre: bool, f: u32, lv: TxLv, k: u32, i: u32) -> u32 {
	if (!pre) {
		return tc_be(lv.a + k * select(32u, 64u, f == 6u) + i * 4u);
	}
	if (f == 6u && i >= 8u) {
		return tc_be(TC_TMEM + ((lv.b + k * 32u) & TMEM_MASK) + (i - 8u) * 4u);
	}
	return tc_be(TC_TMEM + ((lv.a + k * 32u) & TMEM_MASK) + i * 4u);
}

//the same for the 4 bit formats (I4 , CI4 , CMPR) : preloaded , nibble q of the block from tmem nibble (q & 0x30) |
//rotl4(q & 15) (tex_int.h tex_nib4)
fn tx_word4(pre: bool, f: u32, lv: TxLv, k: u32, i: u32) -> u32 {
	if (!pre) {
		return tx_word(pre, f, lv, k, i);
	}
	var o = 0u;
	for (var j = 0u; j < 8u; j++) {
		let q = i * 8u + j;
		let s = (q & 0x30u) | ((q << 1u) & 0xEu) | ((q >> 3u) & 1u);
		o = o | (((tx_word(pre, f, lv, k, s >> 3u) >> (28u - (s & 7u) * 4u)) & 15u) << (28u - j * 4u));
	}
	return o;
}

//texel x , y (in the level) of map descriptor d
fn tx_texel(d: u32, lv: TxLv, x: u32, y: u32) -> vec4<u32> {
	let fl = aux_tex(d);
	let f = (fl >> 4u) & 15u;
	let pre = (fl & 2u) != 0u;
	let wl = tx_wl(f);
	let hl = tx_hl(f);
	let k = (y >> hl) * lv.p + (x >> wl);
	let lx = x & ((1u << wl) - 1u);
	let ly = y & ((1u << hl) - 1u);
	if (f == 14u) {
		let sb = (ly >> 2u) * 2u + (lx >> 2u);
		let w0 = tx_word4(pre, f, lv, k, sb * 2u);
		let w1 = tx_word4(pre, f, lv, k, sb * 2u + 1u);
		let c0 = w0 >> 16u;
		let c1 = w0 & 0xFFFFu;
		let ix = (w1 >> (30u - (ly & 3u) * 8u - (lx & 3u) * 2u)) & 3u;
		let p0 = c565(c0);
		let p1 = c565(c1);
		if (ix == 0u) {
			return p0;
		}
		if (ix == 1u) {
			return p1;
		}
		if (c0 > c1) {
			if (ix == 2u) {
				return vec4<u32>((p0.xyz * 5u + p1.xyz * 3u) >> vec3<u32>(3u), 255u);
			}
			return vec4<u32>((p0.xyz * 3u + p1.xyz * 5u) >> vec3<u32>(3u), 255u);
		}
		return vec4<u32>((p0.xyz + p1.xyz) / vec3<u32>(2u), select(0u, 255u, ix == 2u));
	}
	let n = (ly << wl) + lx;
	//4 , 8 , 16 bit fields
	var v: u32;
	if (f == 0u || f == 8u) {
		v = (tx_word4(pre, f, lv, k, n >> 3u) >> (28u - (n & 7u) * 4u)) & 15u;
	} else if (f == 1u || f == 2u || f == 9u) {
		v = (tx_word(pre, f, lv, k, n >> 2u) >> (24u - (n & 3u) * 8u)) & 255u;
	} else {
		v = (tx_word(pre, f, lv, k, n >> 1u) >> (16u - (n & 1u) * 16u)) & 0xFFFFu;
	}
	let tf = (fl >> 17u) & 3u;
	let tl = aux_tex(d + 8u);
	switch f {
		case 0u: {
			return vec4<u32>(v * 17u);
		}
		case 1u: {
			return vec4<u32>(v);
		}
		case 2u: {
			let i = (v & 15u) * 17u;
			return vec4<u32>(i, i, i, (v >> 4u) * 17u);
		}
		case 3u: {
			return cia8(v);
		}
		case 4u: {
			return c565(v);
		}
		case 5u: {
			return c5a3(v);
		}
		case 6u: {
			let gb = (tx_word(pre, f, lv, k, 8u + (n >> 1u)) >> (16u - (n & 1u) * 16u)) & 0xFFFFu;
			return vec4<u32>(v & 255u, gb >> 8u, gb & 255u, v >> 8u);
		}
		case 8u, 9u: {
			return ctlut(tf, f, tl, v, x, y);
		}
		case 10u: {
			return ctlut(tf, f, tl, v & 0x3FFFu, x, y);
		}
		default: {
			return vec4<u32>(0u);
		}
	}
}

//level l of map descriptor d (tex/tex.cpp img_make , tex_int.h tex_lvl_get) : ram levels at their blocks from the base
//in the tc slot (I4 .. RGBA8 : ((w - 1) >> l) + 1 texels , pitch max(bw >> l , 1) , the lsb chain , the base past top + 1
//and 3 ; ci , cmpr : max(w >> l , 1) , whole blocks , one after another , the base past top + 1 and 3) , preloaded rgba8
//levels move both halves on , other preloaded levels alternate even/odd
fn tx_level(d: u32, l: u32) -> TxLv {
	let fl = aux_tex(d);
	let f = (fl >> 4u) & 15u;
	let wh = aux_tex(d + 1u);
	let w = wh & 0xFFFFu;
	let h = wh >> 16u;
	let wl = tx_wl(f);
	let hl = tx_hl(f);
	var lv: TxLv;
	lv.a = aux_tex(d + 6u);
	lv.b = aux_tex(d + 7u);
	if ((fl & 2u) == 0u && f <= 6u) {
		let bw = (w + (1u << wl) - 1u) >> wl;
		let bh = (h + (1u << hl) - 1u) >> hl;
		let lw = bw & (0u - bw);
		let lh = bh & (0u - bh);
		lv.w = ((w - 1u) >> l) + 1u;
		lv.h = ((h - 1u) >> l) + 1u;
		lv.p = max(bw >> l, 1u);
		let top = firstLeadingBit(4u * max(lw, lh));
		if (l > top + 1u && l > 3u) {
			return lv;
		}
		var n = 0u;
		for (var k = 0u; k < l; k++) {
			n = n + max(lw >> k, 1u) * max(lh >> k, 1u);
		}
		lv.a = lv.a + n * select(32u, 64u, f == 6u);
		return lv;
	}
	lv.w = max(w >> l, 1u);
	lv.h = max(h >> l, 1u);
	lv.p = (lv.w + (1u << wl) - 1u) >> wl;
	let top = firstLeadingBit(max(w, h));
	if ((fl & 2u) == 0u && l > top + 1u && l > 3u) {
		return lv;
	}
	for (var j = 0u; j < l; j++) {
		let sz = tx_lbytes(f, max(w >> j, 1u), max(h >> j, 1u));
		if ((fl & 2u) == 0u) {
			lv.a = lv.a + sz;
		} else if (f == 6u) {
			lv.a = lv.a + sz / 2u;
			lv.b = lv.b + sz / 2u;
		} else {
			let t = lv.b;
			lv.b = lv.a + sz;
			lv.a = t;
		}
	}
	return lv;
}

//a mask w/ n - 1 (tex/tex.cpp wrap)
fn tx_wrap(i: i32, n: u32, mode: u32) -> u32 {
	let u = bitcast<u32>(i);
	if (mode == 1u) {
		return u & (n - 1u);
	}
	if (mode == 2u) {
		return select(u, ~u, (u & n) != 0u) & (n - 1u);
	}
	if (i < 0) {
		return 0u;
	}
	return min(u32(i), n - 1u);
}

//the second texel of a linear pair , a = tx_wrap(i , n , mode) (wrap1)
fn tx_wrap1(i: i32, a: u32, n: u32, mode: u32) -> u32 {
	if (mode == 1u) {
		return select(a + 1u, 0u, a == n - 1u);
	}
	if (mode == 2u) {
		if ((bitcast<u32>(i) & n) != 0u) {
			return select(a - 1u, 0u, a == 0u);
		}
		return select(a + 1u, a, a == n - 1u);
	}
	return tx_wrap(i + 1, n, mode);
}

//a level 0 coord (7 fraction bits) -> level l's first texel w/ the 6 bit weight of the second (tex/tex.cpp lin_pos)
fn tx_lin(s: i32, l: u32) -> i32 {
	return ((s >> l) - 64) >> 1u;
}
//the same at level l + 1 , blended w/ l : halved after the mirroring . n : level l's size (lin_next)
fn tx_lin_next(s: i32, l: u32, n: u32, mode: u32) -> i32 {
	if (mode == 2u && (bitcast<u32>(s >> (l + 7u)) & n) != 0u) {
		return -((32 - tx_lin(s, l)) >> 1u);
	}
	return tx_lin(s, l + 1u);
}

//one texel filtered at level l0 + k , c : s , t level 0 coords (level_pos , texel)
fn tx_filter(d: u32, l0: u32, k: u32, c: vec2<i32>, lin: bool) -> vec4<u32> {
	let l = l0 + k;
	let wl = aux_tex(d + 2u);
	if (((wl >> 16u) & (1u << l)) != 0u) {
		return vec4<u32>(0u);
	}
	let fl = aux_tex(d);
	let ws = (fl >> 8u) & 3u;
	let wt = (fl >> 10u) & 3u;
	let lv = tx_level(d, l);
	if (!lin) {
		return tx_texel(d, lv, tx_wrap(c.x >> (l + 7u), lv.w, ws), tx_wrap(c.y >> (l + 7u), lv.h, wt));
	}
	var u: i32;
	var v: i32;
	if (k == 0u) {
		u = tx_lin(c.x, l);
		v = tx_lin(c.y, l);
	} else {
		let lp = tx_level(d, l0);
		u = tx_lin_next(c.x, l0, lp.w, ws);
		v = tx_lin_next(c.y, l0, lp.h, wt);
	}
	let fu = u32(u & 63);
	let fv = u32(v & 63);
	let x0 = tx_wrap(u >> 6u, lv.w, ws);
	let x1 = tx_wrap1(u >> 6u, x0, lv.w, ws);
	let y0 = tx_wrap(v >> 6u, lv.h, wt);
	let y1 = tx_wrap1(v >> 6u, y0, lv.h, wt);
	let p00 = tx_texel(d, lv, x0, y0);
	let p10 = tx_texel(d, lv, x1, y0);
	let p01 = tx_texel(d, lv, x0, y1);
	let p11 = tx_texel(d, lv, x1, y1);
	let r0 = (p00 * (64u - fu) + p10 * fu) >> vec4<u32>(6u);
	let r1 = (p01 * (64u - fu) + p11 * fu) >> vec4<u32>(6u);
	return (r0 * (64u - fv) + r1 * fv) >> vec4<u32>(6u);
}

//max(|a - b|) , |d| = ~d below 0
fn tx_rho(a: vec2<i32>, b: vec2<i32>) -> u32 {
	let d = a - b;
	let m = bitcast<vec2<u32>>(d ^ (d >> vec2<u32>(31u)));
	return max(m.x, m.y);
}

//4 pixels from map , st : s , t in texels w/ 7 fraction bits (all 4 valid , lod) , out for the pixels in mask
fn tex_sample(map: u32, st: array<vec2<i32>, 4>, mask: u32) -> array<vec4<u32>, 4> {
	var o: array<vec4<u32>, 4>;
	var c = st;
	let d = (map & 7u) * 16u;
	let fl = aux_tex(d);
	if ((fl & 1u) == 0u) {
		return o;
	}
	//lod (1/32 , biased) , quad_lod
	var r: u32;
	let fm = (fl >> 19u) & 1u;
	if (((fl >> 16u) & 1u) != 0u) {
		r = max(tx_rho(c[3], c[0]), tx_rho(c[2], c[1]) >> fm);
	} else {
		r = max(tx_rho(c[1], c[0]), tx_rho(c[2], c[0]) >> fm);
	}
	var lod = -0x10000;
	if (r != 0u) {
		let e = firstLeadingBit(r);
		let m = select(r >> (max(e, 5u) - 5u), r << (5u - min(e, 5u)), e < 5u);
		lod = (i32(e) - 8) * 32 + i32(m) + bitcast<i32>(aux_tex(d + 3u));
	}
	//the filter from the biased lod , the level from the clamped one
	let mn = (fl >> 13u) & 7u;
	let lin = select((mn & 4u) != 0u, ((fl >> 12u) & 1u) != 0u, lod < 0);
	lod = max(lod, i32(aux_tex(d + 4u)) * 2);
	lod = min(lod, i32(aux_tex(d + 5u)) * 2);
	var l0 = 0u;
	var f = 0u;
	let mip = mn & 3u;
	if (mip != 0u && lod > 0) {
		let top = (aux_tex(d + 2u) & 0xFFFFu) - 1u;
		if (mip == 1u) {
			l0 = u32(lod + 16) >> 5u;
		} else {
			l0 = u32(lod) >> 5u;
			f = u32(lod) & 31u;
		}
		if (l0 >= top) {
			l0 = top;
			f = 0u;
		}
	}
	for (var i = 0u; i < 4u; i++) {
		if ((mask & (1u << i)) == 0u) {
			continue;
		}
		var a = tx_filter(d, l0, 0u, c[i], lin);
		if (f != 0u) {
			let b = tx_filter(d, l0, 1u, c[i], lin);
			a = (a * (32u - f) + b * f) >> vec4<u32>(5u);
		}
		o[i] = a;
	}
	return o;
}

//tex_probe (tests , tests/gx_wgpu_tex_test.cpp) : tex_sample of quads , prm word 0 = n probes , word 1 = the
//state slot ; probe i : tiles[TL_IDX + 10i] map , + 1 mask , + 2 .. 9 s , t of the 4 pixels ;
//out at outb[4i] : the 4 texels , r | g << 8 | b << 16 | a << 24
@compute @workgroup_size(64)
fn tex_probe(@builtin(global_invocation_id) g: vec3<u32>) {
	let i = g.x;
	if (i >= prm_w(0u)) {
		return;
	}
	st_base = prm_w(1u) * ST_W;
	tex_setup();
	let b = TL_IDX + 10u * i;
	var c: array<vec2<i32>, 4>;
	for (var k = 0u; k < 4u; k++) {
		c[k] = vec2<i32>(bitcast<i32>(tiles[b + 2u + k * 2u]), bitcast<i32>(tiles[b + 3u + k * 2u]));
	}
	let t = tex_sample(tiles[b], c, tiles[b + 1u]);
	for (var k = 0u; k < 4u; k++) {
		outb[i * 4u + k] = t[k].x | (t[k].y << 8u) | (t[k].z << 16u) | (t[k].w << 24u);
	}
}
