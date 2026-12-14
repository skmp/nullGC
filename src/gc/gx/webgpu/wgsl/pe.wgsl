//pixel engine (raster+pe module) , sw/sw_pe.cpp on fbc/fbz : field mask , early/late z , fog (setup.h's
//integer gx_fog_factor , state from wg_pe_state's aux words) , blend/subtract/logic , dst alpha , dither ,
//efb formats , update masks

var<private> pe_fmt: u32;
var<private> pe_zm: u32;
var<private> pe_bm: u32;
var<private> pe_wmask: u32;
var<private> pe_early_z: bool;
var<private> pe_dither: bool;
var<private> pe_ca: u32;

fn pe_setup() {
	pe_fmt = bp(0x43u) & 7u;
	pe_early_z = ((bp(0x43u) >> 6u) & 1u) != 0u;
	pe_zm = bp(0x40u);
	pe_bm = bp(0x41u);
	pe_ca = bp(0x42u);
	pe_dither = ((pe_bm >> 2u) & 1u) != 0u && (pe_fmt == 1u || pe_fmt == 2u);
	let cm = select(select(0xFFFFFFu, 0xFFFFu, pe_fmt == 2u), 0xFFFFC0u, pe_fmt == 1u);
	let am = select(0u, 0x3Fu, pe_fmt == 1u);
	pe_wmask = select(0u, cm, ((pe_bm >> 3u) & 1u) != 0u) | select(0u, am, ((pe_bm >> 4u) & 1u) != 0u);
}

fn pe_ztest(f: u32, z: u32, o: u32) -> bool {
	switch (f) {
		case 0u: { return false; }
		case 1u: { return z < o; }
		case 2u: { return z == o; }
		case 3u: { return z <= o; }
		case 4u: { return z > o; }
		case 5u: { return z != o; }
		case 6u: { return z >= o; }
		default: { return true; }
	}
}

fn pe_zquad(z: array<u32, 4>, m: u32) -> u32 {
	var o = 0u;
	for (var i = 0u; i < 4u; i++) {
		if (((m >> i) & 1u) == 0u) {
			continue;
		}
		let zz = select(z[i], z[i] & 0xFFFF00u, pe_fmt == 2u);
		if (!pe_ztest((pe_zm >> 1u) & 7u, zz, fbz[i])) {
			continue;
		}
		if (((pe_zm >> 4u) & 1u) != 0u) {
			fbz[i] = zz;
		}
		o = o | (1u << i);
	}
	return o;
}

fn pe_enc(c: vec4<u32>) -> u32 {
	switch (pe_fmt) {
		case 1u: { return (c.r >> 2u) << 18u | (c.g >> 2u) << 12u | (c.b >> 2u) << 6u | (c.a >> 2u); }
		case 2u: { return (c.r >> 3u) << 11u | (c.g >> 2u) << 5u | (c.b >> 3u); }
		default: { return (c.r << 16u | c.g << 8u | c.b) & 0xFFFFFFu; }
	}
}

fn pe_dec(v: u32) -> vec4<u32> {
	switch (pe_fmt) {
		case 1u: {
			let c = vec4<u32>(v >> 18u, v >> 12u, v >> 6u, v) & vec4<u32>(63u);
			return (c << vec4<u32>(2u)) | (c >> vec4<u32>(4u));
		}
		case 2u: {
			let r = (v >> 11u) & 31u;
			let g = (v >> 5u) & 63u;
			let b = v & 31u;
			return vec4<u32>(r << 3u | r >> 2u, g << 2u | g >> 4u, b << 3u | b >> 2u, 255u);
		}
		default: { return vec4<u32>((v >> 16u) & 255u, (v >> 8u) & 255u, v & 255u, 255u); }
	}
}

//fog : setup.cpp's gx_fog_t (2^-2^-j in 1.31)
const PE_FOG_T = array<u32, 21>(0u, 0x5A82799Au, 0x6BA27E65u, 0x75606374u, 0x7A92BE8Bu, 0x7D41D96Eu, 0x7E9F0606u,
	0x7F4F08AEu, 0x7FA765ADu, 0x7FD3AB29u, 0x7FE9D3A9u, 0x7FF4E959u, 0x7FFA748Eu, 0x7FFD3A3Fu, 0x7FFE9D1Eu,
	0x7FFF4E8Eu, 0x7FFFA747u, 0x7FFFD3A4u, 0x7FFFE9D2u, 0x7FFFF4E9u, 0x7FFFFA74u);
const PE_ZE_LIM = vec2<u32>(0u, 0x10000u);//2^48

//min(v 2^k , 2^48) , k < 0 : v >> -k (v < 2^63)
fn pe_shl_sat(v: vec2<u32>, k: i32) -> vec2<u32> {
	if (k < 0) {
		if (k <= -64) {
			return vec2<u32>(0u, 0u);
		}
		return l_sar(v, u32(-k));
	}
	if (l_eq0(v)) {
		return v;
	}
	if (k > 48 || l_lt(l_sar(PE_ZE_LIM, u32(k)), v)) {
		return PE_ZE_LIM;
	}
	return l_shl(v, u32(k));
}

//u64 / u32
fn pe_divu(n: vec2<u32>, d: u32) -> vec2<u32> {
	let hi = n.y / d;
	return vec2<u32>(divlu(n.y - hi * d, n.x, d).x, hi);
}

//2^(-x / 2^20) in 1.31
fn pe_exp2n(x: u32) -> u32 {
	var t = PE_FOG_T;
	var g = 0x80000000u;
	for (var j = 1u; j <= 20u; j++) {
		if (((x >> (20u - j)) & 1u) != 0u) {
			let m = l_mulu(g, t[j]);
			g = (m.x >> 31u) | (m.y << 1u);
		}
	}
	return g >> (x >> 20u);
}

//efb x , z 24 bit -> 0-256 (gx_fog_factor)
fn pe_fog(x: i32, z: u32) -> u32 {
	let fl = aux_pe(1u);
	let am = aux_pe(2u);
	let ae = i32(aux_pe(3u));
	let bsh = aux_pe(7u) & 31u;
	var ze: vec2<u32>;
	var inf = false;
	if ((fl & 1u) != 0u) {
		ze = pe_shl_sat(l_mulu(am, z), ae + i32(bsh) - 142);
	} else {
		let den = bitcast<i32>(aux_pe(6u)) - i32(z >> bsh);
		let k = ae - 94;
		if (den <= 0) {
			ze = PE_ZE_LIM;
			inf = true;
		} else if (k < 0) {
			ze = pe_shl_sat(vec2<u32>(am / u32(den), 0u), k);
		} else {
			let kk = min(k, 40);
			ze = pe_shl_sat(pe_divu(l_shl(vec2<u32>(am, 0u), u32(kk)), u32(den)), k - kk);
		}
	}
	if ((fl & 4u) != 0u && !inf) {
		ze = l_neg(ze);
	}
	if ((fl & 2u) != 0u) {
		let d = abs(x + bitcast<i32>(stb[st_base + SW_OFSX]) - bitcast<i32>(aux_pe(8u)));
		let k = aux_pe(9u + min(u32(d) >> 5u, 9u));
		let m = l_abs(ze);
		var p = l_mulu(m.x, k);
		p.y = p.y + m.y * k;
		ze = l_sar(select(p, l_neg(p), l_isneg(ze)), 8u);
	}
	let fv = l_sub(ze, vec2<u32>(aux_pe(4u), aux_pe(5u)));
	var fr = 0x100000u;
	if (l_isneg(fv)) {
		fr = 0u;
	} else if (l_lt(fv, vec2<u32>(0x100000u, 0u))) {
		fr = fv.x;
	}
	let inv = 0x100000u - fr;
	var xx: u32;
	switch (aux_pe(0u)) {
		case 2u: { return (fr * 256u + 0x80000u) >> 20u; }
		case 4u: { xx = fr * 8u; }
		case 5u: {
			let m = l_mulu(fr, fr);
			xx = ((m.x >> 20u) | (m.y << 12u)) * 8u;
		}
		case 6u: { xx = inv * 8u; }
		case 7u: {
			let m = l_mulu(inv, inv);
			xx = ((m.x >> 20u) | (m.y << 12u)) * 8u;
		}
		default: { return 0u; }
	}
	let r = (pe_exp2n(xx) + 0x400000u) >> 23u;
	return select(r, 256u - r, aux_pe(0u) < 6u);
}

//blend factor (0-256) , src : the source's factor
fn pe_bfac(f: u32, s: vec4<u32>, d: vec4<u32>, ch: u32, src: bool) -> u32 {
	var v: u32;
	switch (f) {
		case 0u: { return 0u; }
		case 1u: { return 256u; }
		case 2u: { v = select(s[ch], d[ch], src); }
		case 3u: { v = 255u - select(s[ch], d[ch], src); }
		case 4u: { v = s.a; }
		case 5u: { v = 255u - s.a; }
		case 6u: { v = d.a; }
		default: { v = 255u - d.a; }
	}
	return v + (v >> 7u);
}

fn pe_logic(op: u32, s: u32, d: u32) -> u32 {
	var r: u32;
	switch (op) {
		case 0u: { r = 0u; }
		case 1u: { r = s & d; }
		case 2u: { r = s & ~d; }
		case 3u: { r = s; }
		case 4u: { r = ~s & d; }
		case 5u: { r = d; }
		case 6u: { r = s ^ d; }
		case 7u: { r = s | d; }
		case 8u: { r = ~(s | d); }
		case 9u: { r = ~(s ^ d); }
		case 10u: { r = ~d; }
		case 11u: { r = s | ~d; }
		case 12u: { r = ~s; }
		case 13u: { r = ~s | d; }
		case 14u: { r = ~(s & d); }
		default: { r = 255u; }
	}
	return r & 255u;
}

//one pixel (quad pixel i) : fog , blend/logic , dst alpha , dither , format , update mask
fn pe_pixel(i: u32) {
	let x = q.x + i32(i & 1u);
	let y = q.y + i32(i >> 1u);
	var s = qo.c[i];
	if (aux_pe(0u) != 0u) {
		let f = pe_fog(x, qo.z[i]);
		let fc = aux_pe(19u);
		let c = vec3<u32>((fc >> 16u) & 255u, (fc >> 8u) & 255u, fc & 255u);
		let v = (s.rgb * (256u - f) + c * f + vec3<u32>(128u)) >> vec3<u32>(8u);
		s = vec4<u32>(v, s.a);
	}
	let d = pe_dec(fbc[i]);
	var o = s;
	let bl = (pe_bm & 1u) != 0u;
	if (bl && ((pe_bm >> 11u) & 1u) != 0u) {
		o = select(vec4<u32>(0u), d - s, d > s);
	} else if (bl) {
		let sf = (pe_bm >> 8u) & 7u;
		let df = (pe_bm >> 5u) & 7u;
		for (var c = 0u; c < 4u; c++) {
			o[c] = min((s[c] * pe_bfac(sf, s, d, c, true) + d[c] * pe_bfac(df, s, d, c, false) + 128u) >> 8u, 255u);
		}
	} else if (((pe_bm >> 1u) & 1u) != 0u) {
		let op = (pe_bm >> 12u) & 15u;
		for (var c = 0u; c < 4u; c++) {
			o[c] = pe_logic(op, s[c], d[c]);
		}
	}
	if (((pe_ca >> 8u) & 1u) != 0u) {
		o.a = pe_ca & 255u;
	}
	if (pe_dither) {
		//bayer 0 2 / 3 1
		let dv = (0x1320u >> ((u32(y & 1) * 2u + u32(x & 1)) * 4u)) & 15u;
		for (var c = 0u; c < 3u; c++) {
			let k = select(3u, 2u, pe_fmt == 1u || c == 1u);
			o[c] = (o[c] + (dv << (k - 2u)) - (o[c] >> (8u - k))) & 255u;
		}
	}
	fbc[i] = (fbc[i] & ~pe_wmask) | (pe_enc(o) & pe_wmask);
}

fn pe_early() -> bool {
	let l = bp(0x44u) & 3u;
	var m = q.mask & (select(0u, 3u, (l & 2u) != 0u) | select(0u, 12u, (l & 1u) != 0u));
	if (m != 0u && pe_early_z && (pe_zm & 1u) != 0u) {
		m = pe_zquad(q.z, m);
	}
	q.mask = m;
	return m != 0u;
}

fn pe_late() {
	var m = q.mask & qo.mask;
	if (!pe_early_z && (pe_zm & 1u) != 0u) {
		m = pe_zquad(qo.z, m);
	}
	for (var i = 0u; i < 4u; i++) {
		if (((m >> i) & 1u) != 0u) {
			pe_pixel(i);
		}
	}
}

//pe_fog_probe (tests , tests/gx_wgpu_raster_test.cpp) : fog factors , prm word 0 = n probes ; probe i :
//tiles[TL_IDX + 3i] state slot , + 1 efb x (signed) , + 2 z ; out at outb[i]
@compute @workgroup_size(64)
fn pe_fog_probe(@builtin(global_invocation_id) g: vec3<u32>) {
	let i = g.x;
	if (i >= prm_w(0u)) {
		return;
	}
	let t = TL_IDX + 3u * i;
	st_base = tiles[t] * ST_W;
	outb[i] = pe_fog(bitcast<i32>(tiles[t + 1u]), tiles[t + 2u]);
}

//pe_fog_table (tests) : PE_FOG_T -> outb[0 .. 21)
@compute @workgroup_size(1)
fn pe_fog_table() {
	var t = PE_FOG_T;
	for (var j = 0u; j < 21u; j++) {
		outb[j] = t[j];
	}
}
