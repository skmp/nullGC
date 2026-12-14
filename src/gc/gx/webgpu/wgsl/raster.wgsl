//raster (raster+pe module) : coverage + attributes of one 2x2 quad for one prim , setup/setup.h's integer
//model (gx_px_edges , gx_px_in , gx_px_z , gx_px_weights , gx_px_color , gx_px_tc)

var<private> rs_e: array<vec3<i32>, 4>;

fn pw(p: u32, i: u32) -> u32 {
	return prims[p + i];
}
fn pwi(p: u32, i: u32) -> i32 {
	return bitcast<i32>(prims[p + i]);
}

fn rs_edges(p: u32, px: i32, py: i32) -> vec3<i32> {
	let ox = px - pwi(p, 0u);
	let oy = py - pwi(p, 1u);
	var e: vec3<i32>;
	for (var k = 0u; k < 3u; k++) {
		e[k] = pwi(p, PW_E + k) + pwi(p, PW_DX + k) * ox + pwi(p, PW_DY + k) * oy;
	}
	return e;
}

//covered pixels of the quad at (q.x , q.y) inside [x0 , x1] x [y0 , y1] (the tile part of the bbox)
fn rs_cover(p: u32, x0: i32, y0: i32, x1: i32, y1: i32) -> u32 {
	let b = pw(p, PW_BIAS);
	let bi = vec3<i32>(i32(b & 1u), i32((b >> 1u) & 1u), i32((b >> 2u) & 1u));
	var m = 0u;
	for (var i = 0u; i < 4u; i++) {
		let px = q.x + i32(i & 1u);
		let py = q.y + i32(i >> 1u);
		let e = rs_edges(p, px, py);
		rs_e[i] = e;
		if (px >= x0 && px <= x1 && py >= y0 && py <= y1 && all(e >= bi)) {
			m = m | (1u << i);
		}
	}
	return m;
}

fn rs_z(p: u32, e: vec3<i32>) -> u32 {
	var n = l_mul(e.x, pwi(p, PW_Z));
	n = l_add(n, l_mul(e.y, pwi(p, PW_Z + 1u)));
	n = l_add(n, l_mul(e.z, pwi(p, PW_Z + 2u)));
	let z = (l_divs(n, bitcast<i32>(pw(p, PW_AREA)), 1 << 30) + 8) >> 4u;
	return u32(clamp(z, 0, 0xFFFFFF));
}

//normalized weights (xyz) + D (w)
fn rs_wnorm(b0: vec2<u32>, b1: vec2<u32>, b2: vec2<u32>) -> vec4<i32> {
	let bits = max(max(l_bits(l_abs(b0)), l_bits(l_abs(b1))), l_bits(l_abs(b2)));
	let s = select(0u, bits - 29u, bits > 29u);
	let w = vec3<i32>(bitcast<i32>(l_sar(b0, s).x), bitcast<i32>(l_sar(b1, s).x), bitcast<i32>(l_sar(b2, s).x));
	return vec4<i32>(w, w.x + w.y + w.z);
}

fn rs_weights(p: u32, e: vec3<i32>) -> vec4<i32> {
	let lin = (pw(p, PW_FLAGS) & PF_LINEAR) != 0u;
	var w: vec4<i32>;
	if (lin) {
		w = rs_wnorm(l_i(e.x), l_i(e.y), l_i(e.z));
	} else {
		w = rs_wnorm(l_mul_iu(e.x, pw(p, PW_N)), l_mul_iu(e.y, pw(p, PW_N + 1u)), l_mul_iu(e.z, pw(p, PW_N + 2u)));
		if (w.w <= 0) {
			w = rs_wnorm(l_i(e.x), l_i(e.y), l_i(e.z));
		}
	}
	if (w.w <= 0) {
		w = vec4<i32>(1, 0, 0, 1);
	}
	return w;
}

//sum w_k a_k , a at word i of the prim (3 vertices)
fn rs_dot(p: u32, i: u32, w: vec4<i32>) -> vec2<u32> {
	var n = l_mul(w.x, pwi(p, i));
	n = l_add(n, l_mul(w.y, pwi(p, i + 1u)));
	return l_add(n, l_mul(w.z, pwi(p, i + 2u)));
}

fn rs_color(p: u32, i: u32, w: vec4<i32>) -> i32 {
	return clamp((l_divs(rs_dot(p, i, w), w.w, 1 << 30) + 128) >> 8u, 0, 255);
}

//texcoord t (s/q , t/q) , s17.7
fn rs_tc(p: u32, t: u32, w: vec4<i32>) -> vec2<i32> {
	let base = PW_T + t * 9u;
	let dsh = (pw(p, PW_TSH) >> (t * 4u)) & 15u;
	let nq0 = rs_dot(p, base + 6u, w);
	if (l_eq0(nq0)) {
		return vec2<i32>(0, 0);
	}
	var r: vec2<i32>;
	for (var i = 0u; i < 2u; i++) {
		var ns = rs_dot(p, base + i * 3u, w);
		var nq = nq0;
		if (l_isneg(nq)) {
			nq = l_neg(nq);
			ns = l_neg(ns);
		}
		let bits = l_bits(nq);
		let sh = select(0u, bits - 31u, bits > 31u);
		let d = bitcast<i32>(l_sar(nq, sh).x);
		var n: vec2<u32>;
		if (sh >= dsh) {
			n = l_sar(ns, sh - dsh);
		} else {
			n = l_shl(l_clamp(ns, TC_NLIM), dsh - sh);
		}
		let lim = l_shl(l_i(d), 17u);
		if (!l_lt(n, lim)) {
			r[i] = (1 << 24u) - 1;
		} else if (l_lt(n, l_neg(lim))) {
			r[i] = -(1 << 24u);
		} else {
			r[i] = clamp((l_divs(l_shl(n, 13u), d, 1 << 30) + 1) >> 6u, -(1 << 24u), (1 << 24u) - 1);
		}
	}
	return r;
}

//q.z , q.clr , q.tc for the 4 pixels (edges from rs_cover)
fn rs_attrs(p: u32) {
	let fl = pw(p, PW_FLAGS);
	let ncol = (fl >> 4u) & 3u;
	let ntex = fl & 15u;
	for (var i = 0u; i < 4u; i++) {
		let e = rs_e[i];
		q.z[i] = rs_z(p, e);
		let w = rs_weights(p, e);
		for (var c = 0u; c < 2u; c++) {
			var v = vec4<i32>(0, 0, 0, 0);
			if (c < ncol) {
				for (var j = 0u; j < 4u; j++) {
					v[j] = rs_color(p, PW_C + c * 12u + j * 3u, w);
				}
			}
			q.clr[c][i] = v;
		}
		for (var t = 0u; t < 8u; t++) {
			var v = vec2<i32>(0, 0);
			if (t < ntex && (fl & (PF_TC0 << t)) == 0u) {
				v = rs_tc(p, t, w);
			}
			q.tc[t][i] = v;
		}
	}
}
