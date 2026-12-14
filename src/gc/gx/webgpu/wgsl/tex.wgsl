//textures (tex+tc module) : the maps of the state (aux_tex words from wg_tex_state) , raw guest texels from
//tc decoded here (every format , tlut from the tmem image) , wrap , filter , lod per quad , mips (tex/tex.cpp)
//tc words are the guest bytes as stored , a u32 read is the little endian view , tc_be swaps it to the be
//word the sw decoders see . a texel is decoded on its own : block , word , field , widen (tex/tex_dec.cpp)
//map descriptor (16 aux words , wg_tex.cpp) : 0 flags (bit 0 ok , 1 preloaded , 4-7 format , 8-9 wrap s ,
//10-11 wrap t , 12 mag , 13-15 min , 16 diagonal lod , 17-18 tlut format) , 1 w | h << 16 ,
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
//tlut entry (be halfwords in tmem) , format tf
fn ctlut(tf: u32, tl: u32, idx: u32) -> vec4<u32> {
	let a = (tl + idx * 2u) & TMEM_MASK;
	let w = tc_be(TC_TMEM + (a & ~3u));
	let v = select(w >> 16u, w & 0xFFFFu, (a & 2u) != 0u);
	if (tf == 1u) {
		return c565(v);
	}
	if (tf == 2u) {
		return c5a3(v);
	}
	return cia8(v);
}

//a level : a , b (tc byte offset or tmem even/odd) , w , h
struct TxLv {
	a: u32,
	b: u32,
	w: u32,
	h: u32,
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

//texel x , y (in the level) of map descriptor d
fn tx_texel(d: u32, lv: TxLv, x: u32, y: u32) -> vec4<u32> {
	let fl = aux_tex(d);
	let f = (fl >> 4u) & 15u;
	let pre = (fl & 2u) != 0u;
	let wl = tx_wl(f);
	let hl = tx_hl(f);
	let nbx = (lv.w + (1u << wl) - 1u) >> wl;
	let k = (y >> hl) * nbx + (x >> wl);
	let lx = x & ((1u << wl) - 1u);
	let ly = y & ((1u << hl) - 1u);
	if (f == 14u) {
		let sb = (ly >> 2u) * 2u + (lx >> 2u);
		let w0 = tx_word(pre, f, lv, k, sb * 2u);
		let w1 = tx_word(pre, f, lv, k, sb * 2u + 1u);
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
		v = (tx_word(pre, f, lv, k, n >> 3u) >> (28u - (n & 7u) * 4u)) & 15u;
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
			return ctlut(tf, tl, v);
		}
		case 10u: {
			return ctlut(tf, tl, v & 0x3FFFu);
		}
		default: {
			return vec4<u32>(0u);
		}
	}
}

//level l of map descriptor d (tex/tex.cpp img_make : ram levels follow each other , preloaded rgba8 levels
//move both halves on , other preloaded levels alternate even/odd)
fn tx_level(d: u32, l: u32) -> TxLv {
	let fl = aux_tex(d);
	let f = (fl >> 4u) & 15u;
	let wh = aux_tex(d + 1u);
	let w = wh & 0xFFFFu;
	let h = wh >> 16u;
	var lv: TxLv;
	lv.a = aux_tex(d + 6u);
	lv.b = aux_tex(d + 7u);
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
	lv.w = max(w >> l, 1u);
	lv.h = max(h >> l, 1u);
	return lv;
}

fn tx_wrap(i: i32, n: u32, mode: u32) -> u32 {
	if (mode == 1u || mode == 2u) {
		let p = select(n, n * 2u, mode == 2u);
		var r: u32;
		if ((p & (p - 1u)) != 0u) {
			let pi = i32(p);
			r = u32((i % pi + pi) % pi);
		} else {
			r = bitcast<u32>(i) & (p - 1u);
		}
		return select(p - 1u - r, r, r < n);
	}
	if (i < 0) {
		return 0u;
	}
	return min(u32(i), n - 1u);
}

//one texel filtered at level l , s/t level 0 coords (tex/tex.cpp texel)
fn tx_filter(d: u32, l: u32, s0: i32, t0: i32, lin: bool) -> vec4<u32> {
	if (((aux_tex(d + 2u) >> 16u) & (1u << l)) != 0u) {
		return vec4<u32>(0u);
	}
	let fl = aux_tex(d);
	let ws = (fl >> 8u) & 3u;
	let wt = (fl >> 10u) & 3u;
	let lv = tx_level(d, l);
	var s = s0 >> l;
	var t = t0 >> l;
	if (!lin) {
		return tx_texel(d, lv, tx_wrap(s >> 7u, lv.w, ws), tx_wrap(t >> 7u, lv.h, wt));
	}
	s = s - 64;
	t = t - 64;
	let fu = u32(s & 127);
	let fv = u32(t & 127);
	let x0 = tx_wrap(s >> 7u, lv.w, ws);
	let x1 = tx_wrap((s >> 7u) + 1, lv.w, ws);
	let y0 = tx_wrap(t >> 7u, lv.h, wt);
	let y1 = tx_wrap((t >> 7u) + 1, lv.h, wt);
	let p00 = tx_texel(d, lv, x0, y0);
	let p10 = tx_texel(d, lv, x1, y0);
	let p01 = tx_texel(d, lv, x0, y1);
	let p11 = tx_texel(d, lv, x1, y1);
	let w00 = (128u - fu) * (128u - fv);
	let w10 = fu * (128u - fv);
	let w01 = (128u - fu) * fv;
	let w11 = fu * fv;
	return (p00 * w00 + p10 * w10 + p01 * w01 + p11 * w11 + vec4<u32>(8192u)) >> vec4<u32>(14u);
}

//log2(v) w/ 4 fraction bits , v > 0 (tex/tex.cpp log2_16 : 1.31 mantissa squared 4 times)
fn tx_log2_16(v: vec2<u32>) -> i32 {
	let e = l_bits(v) - 1u;
	var m: u32;
	if (e >= 31u) {
		m = l_sar(v, e - 31u).x;
	} else {
		m = l_shl(v, 31u - e).x;
	}
	var r = e << 4u;
	for (var b = 3; b >= 0; b--) {
		let p = l_mulu(m, m);
		if ((p.y >> 31u) != 0u) {
			m = p.y;
			r = r | (1u << u32(b));
		} else {
			m = (p.y << 1u) | (p.x >> 31u);
		}
	}
	return i32(r);
}

//squared length of a - b , 14 fraction bits , components clamped to +-2^30
fn tx_dist2(a: vec2<i32>, b: vec2<i32>) -> vec2<u32> {
	let lim = l_i(1 << 30u);
	let nlim = l_i(-(1 << 30u));
	var x = l_sub(l_i(a.x), l_i(b.x));
	var y = l_sub(l_i(a.y), l_i(b.y));
	if (l_lt(x, nlim)) {
		x = nlim;
	}
	if (l_lt(lim, x)) {
		x = lim;
	}
	if (l_lt(y, nlim)) {
		y = nlim;
	}
	if (l_lt(lim, y)) {
		y = lim;
	}
	let xi = bitcast<i32>(x.x);
	let yi = bitcast<i32>(y.x);
	return l_add(l_mul(xi, xi), l_mul(yi, yi));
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
	//lod (1/16 , biased) , quad_lod
	var r: vec2<u32>;
	var r2: vec2<u32>;
	var adj = -224;
	if (((fl >> 16u) & 1u) != 0u) {
		r = tx_dist2(c[3], c[0]);
		r2 = tx_dist2(c[2], c[1]);
		adj = adj - 16;
	} else {
		r = tx_dist2(c[1], c[0]);
		r2 = tx_dist2(c[2], c[0]);
	}
	if (l_lt(r, r2)) {
		r = r2;
	}
	var lod = -0x10000;
	if (!l_eq0(r)) {
		lod = tx_log2_16(r) + adj;
	}
	lod = (lod + bitcast<i32>(aux_tex(d + 3u))) >> 1u;
	//the filter from the biased lod , the level from the clamped one
	let mn = (fl >> 13u) & 7u;
	let lin = select((mn & 4u) != 0u, ((fl >> 12u) & 1u) != 0u, lod <= 0);
	lod = max(lod, i32(aux_tex(d + 4u)));
	lod = min(lod, i32(aux_tex(d + 5u)));
	var l0 = 0u;
	var l1 = 0u;
	var f = 0u;
	let mip = mn & 3u;
	if (mip != 0u && lod > 0) {
		let top = (aux_tex(d + 2u) & 0xFFFFu) - 1u;
		if (mip == 1u) {
			l0 = min(u32(lod + 8) >> 4u, top);
		} else {
			l0 = u32(lod) >> 4u;
			f = u32(lod) & 15u;
			if (l0 >= top) {
				l0 = top;
				f = 0u;
			}
			l1 = l0 + 1u;
		}
	}
	for (var i = 0u; i < 4u; i++) {
		if ((mask & (1u << i)) == 0u) {
			continue;
		}
		var a = tx_filter(d, l0, c[i].x, c[i].y, lin);
		if (f != 0u) {
			let b = tx_filter(d, l1, c[i].x, c[i].y, lin);
			a = (a * (16u - f) + b * f + vec4<u32>(8u)) >> vec4<u32>(4u);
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
