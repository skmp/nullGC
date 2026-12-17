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

//covered pixels of the quad at (q.x , q.y) inside [x0 , x1] x [y0 , y1] (the tile part of the bbox)
fn rs_cover(p: u32, x0: i32, y0: i32, x1: i32, y1: i32) -> u32 {
	let b = pw(p, PW_BIAS);
	let bi = vec3<i32>(i32(b & 1u), i32((b >> 1u) & 1u), i32((b >> 2u) & 1u));
	let dx = pwi3(p, PW_DX);
	let dy = pwi3(p, PW_DY);
	let e = pwi3(p, PW_E) + dx * (q.x - pwi(p, 0u)) + dy * (q.y - pwi(p, 1u));
	var m = 0u;
	for (var i = 0u; i < 4u; i++) {
		let ix = i32(i & 1u);
		let iy = i32(i >> 1u);
		let px = q.x + ix;
		let py = q.y + iy;
		if (px >= x0 && px <= x1 && py >= y0 && py <= y1 && all(e + dx * ix + dy * iy >= bi)) {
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
//gx_fz_clamp , 48 bits
fn rs_fzclamp(v: vec2<u32>) -> u32 {
	return rs_zclamp(vec2<u32>(v.x, bitcast<u32>(bitcast<i32>(v.y << 16u) >> 16u)));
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

//clamp(v , -2^24 , 2^24 - 1) (gx_tc_sat)
fn rs_sat(v: vec2<u32>) -> i32 {
	let h = bitcast<i32>(v.y);
	let l = bitcast<i32>(v.x);
	if (h == h >> 31u && l >> 24u == h) {
		return l;
	}
	return select((1 << 24u) - 1, -(1 << 24u), h < 0);
}
//s a plane value , r , e : q's reciprocal and exponent , k : K (gx_tc_mul)
fn rs_mul(s: vec2<u32>, ng: bool, r: u32, e: u32, k: u32) -> i32 {
	let a = l_sar(s, 14u);
	let sn = l_isneg(a);
	var m = select(a, l_neg(a), sn);
	//|s >> 14| to 2^40 , r to 2^21
	if (m.y >= 0x100u) {
		m = vec2<u32>(0u, 0x100u);
	}
	var v = l_mulu(m.x, r);
	v.y = v.y + m.y * r;
	if (sn != ng) {
		v = l_neg(v);
	}
	let sh = i32(k + e) - 25;
	if (sh >= 0) {
		return rs_sat(l_sar(v, u32(min(sh, 63))));
	}
	return rs_sat(l_shl(l_i(rs_sat(v)), u32(-sh)));
}

//texcoord t (s/q , t/q) of the 4 pixels , s17.7 (gx_px_tc)
fn rs_tc(p: u32, t: u32, n: vec2<i32>, aff: bool) {
	let b = p + PW_T + t * 18u;
	let ks = (pw(p, PW_TK) >> (t * 4u)) & 15u;
	let kt = (pw(p, PW_TK + 1u) >> (t * 4u)) & 15u;
	let ls = rs_pl(b, n, 0xFFFFFFF8u, 12);
	let lt = rs_pl(b + 6u, n, 0xFFFFFFF8u, 12);
	var lq: RsPl;
	if (!aff) {
		lq = rs_pl(b + 12u, n, 0xFFFFFFF8u, 12);
	}
	for (var i = 0u; i < 4u; i++) {
		let mx = vec2<u32>(select(0u, 0xFFFFFFFFu, (i & 1u) != 0u));
		let my = vec2<u32>(select(0u, 0xFFFFFFFFu, (i & 2u) != 0u));
		let vs = l_add(ls.v, l_add(ls.ox & mx, ls.oy & my) & RS_OM);
		let vt = l_add(lt.v, l_add(lt.ox & mx, lt.oy & my) & RS_OM);
		if (aff) {
			q.tc[t][i] = vec2<i32>(rs_sat(l_sar(vs, ks + 8u)), rs_sat(l_sar(vt, kt + 8u)));
			continue;
		}
		let vq = l_add(lq.v, l_add(lq.ox & mx, lq.oy & my) & RS_OM);
		let qa = l_abs(vq);
		let e = l_bits(qa);
		if (e == 0u) {
			q.tc[t][i] = vec2<i32>(0, 0);
			continue;
		}
		//r = 2^41 / qm , qm : |q|'s top 21 bits , in two steps (gx_tc_rcp)
		var qm: u32;
		if (e > 21u) {
			qm = l_sar(qa, e - 21u).x & 0x1FFFFFu;
		} else {
			qm = qa.x << (21u - e);
		}
		let h = 0x80000000u / qm;
		let r = (h << 10u) + ((0x80000000u - h * qm) << 10u) / qm;
		q.tc[t][i] = vec2<i32>(rs_mul(vs, l_isneg(vq), r, e, ks), rs_mul(vt, l_isneg(vq), r, e, kt));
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
