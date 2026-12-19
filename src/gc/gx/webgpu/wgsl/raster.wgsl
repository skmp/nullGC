//raster (raster+pe module) : coverage + attributes of one 2x2 quad for one prim , setup/setup.h's integer
//model (gx_px_edges , gx_px_in , gx_px_z , gx_px_color , gx_px_tc) . the planes are evaluated once per quad , the
//pixels add their offsets , all mod 2^64 (colors mod 2^32)

fn pw(p: u32, i: u32) -> u32 {
	return prims[p + i];
}
fn pwi(p: u32, i: u32) -> i32 {
	return bitcast<i32>(prims[p + i]);
}
fn pwi3(p: u32, i: u32) -> vec3<i32> {
	return vec3<i32>(pwi(p, i), pwi(p, i + 1u), pwi(p, i + 2u));
}

//multisampling (sw_raster.cpp aa_cover) : the samples of pixel (px , py) the prim covers , e its center's edge values ,
//sample positions from BP 1-4 (the state's , a pixel w/ odd x reads byte k of BP 1 + 1 ..) , the 1/12 grid visit
fn rs_aa_in(e: vec3<i32>, d: vec3<i32>, dd: vec3<i32>, bi: vec3<i32>, sx: i32, sy: i32) -> bool {
	return all(e + d * (sx - 6) + dd * (sy - 6) >= bi);
}
fn rs_aa(e: vec3<i32>, dx: vec3<i32>, dy: vec3<i32>, bi: vec3<i32>, px: i32, py: i32) -> u32 {
	let d = dx / vec3<i32>(12);
	let dd = dy / vec3<i32>(12);
	let r = bp(1u + u32(px & 1) + 2u * u32(py & 1));
	let lx = select(1, 0, (px & 1) != 0);
	let ly = select(1, 0, (py & 1) != 0);
	var m = 0u;
	var vis = false;
	for (var k = 0u; k < 3u; k++) {
		let v = (r >> (8u * k)) & 255u;
		let sx = select(12 - i32(v & 15u), i32(v & 15u), (px & 1) != 0);
		let sy = select(12 - i32(v >> 4u), i32(v >> 4u), (py & 1) != 0);
		if (rs_aa_in(e, d, dd, bi, sx, sy)) {
			m = m | (1u << k);
			vis = vis || (sx >= lx && sx <= 11 && sy >= ly && sy <= 11);
		}
	}
	for (var gy = ly; m != 0u && !vis && gy <= 11; gy++) {
		for (var gx = lx; !vis && gx <= 11; gx++) {
			vis = rs_aa_in(e, d, dd, bi, gx, gy);
		}
	}
	return select(0u, m, vis);
}

//covered pixels of the quad at (q.x , q.y) inside [x0 , x1] x [y0 , y1] (the tile part of the bbox) ; multisampling
//(rgb565_z16 , BP_GENMODE bit 9) : a pixel w/ a covered sample , q.sm the samples
fn rs_cover(p: u32, x0: i32, y0: i32, x1: i32, y1: i32) -> u32 {
	let b = pw(p, PW_BIAS);
	let bi = vec3<i32>(i32(b & 1u), i32((b >> 1u) & 1u), i32((b >> 2u) & 1u));
	let dx = pwi3(p, PW_DX);
	let dy = pwi3(p, PW_DY);
	let e = pwi3(p, PW_E) + dx * (q.x - pwi(p, 0u)) + dy * (q.y - pwi(p, 1u));
	let aa = (bp(0x43u) & 7u) == 2u && ((bp(0u) >> 9u) & 1u) != 0u;
	var m = 0u;
	q.sm = 0u;
	for (var i = 0u; i < 4u; i++) {
		let ix = i32(i & 1u);
		let iy = i32(i >> 1u);
		let px = q.x + ix;
		let py = q.y + iy;
		if (px < x0 || px > x1 || py < y0 || py > y1) {
			continue;
		}
		let ep = e + dx * ix + dy * iy;
		if (aa) {
			let c = rs_aa(ep, dx, dy, bi, px, py);
			q.sm = q.sm | (c << (3u * i));
			m = m | select(0u, 1u << i, c != 0u);
		} else if (all(ep >= bi)) {
			m = m | (1u << i);
		}
	}
	return m;
}

//the plane at word i of the prim : its value at the quad n from the prim's first (n : quads * 24) , w/o the pixel
//offsets . o : the offsets' x , y parts , slope & ms * mo
struct RsPl {
	v: vec2<u32>,
	ox: vec2<u32>,
	oy: vec2<u32>,
}
fn rs_pl(i: u32, n: vec2<i32>, ms: u32, mo: i32) -> RsPl {
	let sx = vec2<u32>(prims[i + 2u], prims[i + 3u]);
	let sy = vec2<u32>(prims[i + 4u], prims[i + 5u]);
	var o: RsPl;
	o.v = l_add(vec2<u32>(prims[i], prims[i + 1u]), l_add(l_muls(sx, n.x), l_muls(sy, n.y)));
	o.ox = l_muls(vec2<u32>(sx.x & ms, sx.y), mo);
	o.oy = l_muls(vec2<u32>(sy.x & ms, sy.y), mo);
	return o;
}
const RS_OM = vec2<u32>(0xFFFFC000u, 0xFFFFFFFFu);//~0x3FFF

//gx_z_clamp
fn rs_zclamp(v: vec2<u32>) -> u32 {
	let z = select((v.x >> 15u) | (v.y << 17u), 0xFFFFFFu, v.y >= 0x80u);
	return select(z, 0u, l_isneg(v));
}
//gx_fz_clamp , 46 bits
fn rs_fzclamp(v: vec2<u32>) -> u32 {
	return rs_zclamp(vec2<u32>(v.x, bitcast<u32>(bitcast<i32>(v.y << 18u) >> 18u)));
}
//z of the 4 pixels , gx_pl_ofs + gx_z_clamp , and the fog's (gx_fz_set)
fn rs_z(p: u32, n: vec2<i32>) {
	let l = rs_pl(p + PW_Z, n, 0xFFFFFC00u, 6);
	let fog = aux_pe(0u) != 0u;
	let half = vec2<u32>(0x4000u, 0u);
	for (var i = 0u; i < 4u; i++) {
		let ox = select(l_neg(l.ox), l.ox, (i & 1u) != 0u);
		let oy = select(l_neg(l.oy), l.oy, (i & 2u) != 0u);
		let v = l_add(l.v, l_add(ox, oy) & RS_OM);
		q.z[i] = rs_zclamp(v);
		if (fog) {
			q.zf[i] = rs_fzclamp(l_add(v, half));
		}
	}
	if (fog) {
		q.zf[4] = rs_fzclamp(l_add(l.v, half));
		q.zf[5] = rs_fzclamp(l.v);
	}
}

//channel c of the 4 pixels , gx_px_color
fn rs_color(p: u32, c: u32, n: vec2<i32>) {
	let b = p + PW_C + c * 12u;
	let sx = vec4<i32>(pwi(b, 1u), pwi(b, 4u), pwi(b, 7u), pwi(b, 10u));
	let sy = vec4<i32>(pwi(b, 2u), pwi(b, 5u), pwi(b, 8u), pwi(b, 11u));
	let v = vec4<i32>(pwi(b, 0u), pwi(b, 3u), pwi(b, 6u), pwi(b, 9u)) + sx * n.x + sy * n.y;
	let ox = (sx & vec4<i32>(~0x7FF)) * 6;
	let oy = (sy & vec4<i32>(~0x7FF)) * 6;
	for (var i = 0u; i < 4u; i++) {
		let o = select(-ox, ox, (i & 1u) != 0u) + select(-oy, oy, (i & 2u) != 0u);
		q.clr[c][i] = clamp((v + (o & vec4<i32>(~0x3FFF))) >> vec4<u32>(15u), vec4<i32>(0), vec4<i32>(255));
	}
}

//the low 25 bits , signed (gx_tc_wrap)
fn rs_wrap(v: vec2<u32>) -> i32 {
	return bitcast<i32>(v.x << 7u) >> 7u;
}
//q's reciprocal (gx_rcp_px) : base , slope
const RS_RCP = array<vec2<u32>, 32>(
	vec2<u32>(8190u, 248u), vec2<u32>(7942u, 233u), vec2<u32>(7709u, 221u), vec2<u32>(7488u, 208u),
	vec2<u32>(7280u, 196u), vec2<u32>(7084u, 187u), vec2<u32>(6897u, 177u), vec2<u32>(6720u, 168u),
	vec2<u32>(6552u, 160u), vec2<u32>(6392u, 152u), vec2<u32>(6240u, 144u), vec2<u32>(6096u, 140u),
	vec2<u32>(5956u, 132u), vec2<u32>(5824u, 128u), vec2<u32>(5697u, 121u), vec2<u32>(5576u, 116u),
	vec2<u32>(5460u, 112u), vec2<u32>(5348u, 107u), vec2<u32>(5241u, 101u), vec2<u32>(5140u, 100u),
	vec2<u32>(5040u, 95u), vec2<u32>(4945u, 92u), vec2<u32>(4853u, 88u), vec2<u32>(4765u, 85u),
	vec2<u32>(4680u, 81u), vec2<u32>(4599u, 80u), vec2<u32>(4519u, 77u), vec2<u32>(4442u, 74u),
	vec2<u32>(4368u, 72u), vec2<u32>(4296u, 68u), vec2<u32>(4228u, 68u), vec2<u32>(4160u, 64u),
);
fn rs_rcp(m: u32) -> u32 {
	let s = RS_RCP[(m >> 15u) & 31u];
	let g = (s.x * 128u - s.y * ((m >> 8u) & 127u)) >> 7u;
	//2^34 - 1 - m g , >> 11 : 23 bits
	let a = l_mulu(m, g);
	let v = l_mulu(g, (~a.x >> 11u) | ((~a.y & 3u) << 21u));
	return (v.x >> 14u) | (v.y << 18u);
}
//s a plane value , r , e : q's reciprocal and bits , k : K' (gx_tc_mul)
fn rs_mul(s: vec2<u32>, ng: bool, r: u32, e: u32, k: u32) -> i32 {
	let a = l_sar(s, 14u);
	let lo = l_mulu(a.x & 0x3FFFFFFu, r);
	var v = l_add(l_shl(l_mul(bitcast<i32>(l_sar(a, 26u).x), i32(r)), 7u), vec2<u32>((lo.x >> 19u) | (lo.y << 13u), lo.y >> 19u));
	if (ng) {
		v = ~v;
	}
	let sh = i32(k + e) - 30;
	if (sh >= 0) {
		return rs_wrap(l_sar(v, u32(min(sh, 63))));
	}
	return rs_wrap(l_shl(v, u32(-sh)));
}

//texcoord t (s/q , t/q) of the 4 pixels , s17.7 (gx_px_tc)
fn rs_tc(p: u32, t: u32, n: vec2<i32>, aff: bool) {
	let b = p + PW_T + t * 18u;
	let ks = (pw(p, PW_TK) >> (t * 4u)) & 15u;
	let kt = (pw(p, PW_TK + 1u) >> (t * 4u)) & 15u;
	let ls = rs_pl(b, n, 0xFFFFFFFFu, 12);
	let lt = rs_pl(b + 6u, n, 0xFFFFFFFFu, 12);
	var lq: RsPl;
	if (!aff) {
		lq = rs_pl(b + 12u, n, 0xFFFFFFFFu, 12);
	}
	for (var i = 0u; i < 4u; i++) {
		let mx = vec2<u32>(select(0u, 0xFFFFFFFFu, (i & 1u) != 0u));
		let my = vec2<u32>(select(0u, 0xFFFFFFFFu, (i & 2u) != 0u));
		let vs = l_add(ls.v, l_add(ls.ox & mx, ls.oy & my) & RS_OM);
		let vt = l_add(lt.v, l_add(lt.ox & mx, lt.oy & my) & RS_OM);
		if (aff) {
			q.tc[t][i] = vec2<i32>(rs_wrap(l_sar(vs, ks + 8u)), rs_wrap(l_sar(vt, kt + 8u)));
			continue;
		}
		//gx_tc_rcp
		let vq = l_sar(l_add(lq.v, l_add(lq.ox & mx, lq.oy & my) & RS_OM), 14u);
		let ng = l_isneg(vq);
		var qa = select(vq, ~vq, ng);
		if (l_eq0(qa)) {
			qa = vec2<u32>(1u, 0u);
		}
		let e = l_bits(qa);
		var qm: u32;
		if (e > 21u) {
			qm = l_sar(qa, e - 21u).x;
		} else {
			qm = qa.x << (21u - e);
		}
		let r = rs_rcp(qm);
		q.tc[t][i] = vec2<i32>(rs_mul(vs, ng, r, e, ks), rs_mul(vt, ng, r, e, kt));
	}
}

//q.z , q.clr , q.tc for the 4 pixels (q.x , q.y even)
fn rs_attrs(p: u32) {
	let fl = pw(p, PW_FLAGS);
	let ncol = (fl >> 4u) & 3u;
	let ntex = fl & 15u;
	let n = vec2<i32>((q.x >> 1u) - (pwi(p, 0u) >> 1u), (q.y >> 1u) - (pwi(p, 1u) >> 1u)) * 24;
	rs_z(p, n);
	for (var c = 0u; c < 2u; c++) {
		if (c < ncol) {
			rs_color(p, c, n);
		} else {
			q.clr[c] = array<vec4<i32>, 4>();
		}
	}
	for (var t = 0u; t < 8u; t++) {
		if (t < ntex && (fl & (PF_TC0 << t)) == 0u) {
			rs_tc(p, t, n, (fl & (PF_TCA << t)) != 0u);
		} else {
			q.tc[t] = array<vec2<i32>, 4>();
		}
	}
}
