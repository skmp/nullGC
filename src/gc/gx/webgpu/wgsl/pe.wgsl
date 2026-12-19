//pixel engine (raster+pe module) , sw/sw_pe.cpp on fbc/fbz : field mask , early/late z , fog (setup/fog.h's
//integer gx_fog_factor , state from wg_pe_state's aux words) , blend/logic , dst alpha , dither ,
//efb formats , update masks , bounding box (gx_bbox.h : pe_bbc , the quad counted , main.wgsl puts it in) .
//rgb565_z16 (f2) : per sample (pe_sm , bit 3 i + k) , z16 (zcomp)

var<private> pe_fmt: u32;
var<private> pe_zm: u32;
var<private> pe_bm: u32;
var<private> pe_wmask: u32;
var<private> pe_early_z: bool;
var<private> pe_dither: bool;
var<private> pe_ca: u32;
var<private> pe_bbc: bool;
var<private> pe_aa: bool;
var<private> pe_sm: u32;

fn pe_setup() {
	pe_fmt = bp(0x43u) & 7u;
	pe_early_z = ((bp(0x43u) >> 6u) & 1u) != 0u;
	pe_zm = bp(0x40u);
	pe_bm = bp(0x41u);
	pe_ca = bp(0x42u);
	pe_aa = pe_fmt == 2u && ((bp(0u) >> 9u) & 1u) != 0u;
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

//the z test on m , updates on m & wr
fn pe_zquad(z: array<u32, 4>, m: u32, wr: u32) -> u32 {
	var o = 0u;
	for (var i = 0u; i < 4u; i++) {
		if (((m >> i) & 1u) == 0u) {
			continue;
		}
		if (!pe_ztest((pe_zm >> 1u) & 7u, z[i], fbz[i])) {
			continue;
		}
		if (((pe_zm >> 4u) & 1u) != 0u && ((wr >> i) & 1u) != 0u) {
			fbz[i] = z[i];
		}
		o = o | (1u << i);
	}
	return o;
}

//rgb565_z16 : the same per sample , sm / the result bit 3 i + k
fn pe_zquad_f2(z: array<u32, 4>, sm: u32, wr: u32) -> u32 {
	var o = 0u;
	let up = ((pe_zm >> 4u) & 1u) != 0u;
	for (var i = 0u; i < 4u; i++) {
		let m = (sm >> (3u * i)) & 7u;
		if (m == 0u) {
			continue;
		}
		var s = f2_get(fbz[2u * i], fbz[2u * i + 1u]);
		let u = zcomp((bp(0x43u) >> 3u) & 7u, z[i]);
		var n = 0u;
		for (var k = 0u; k < 3u; k++) {
			if (((m >> k) & 1u) == 0u || !pe_ztest((pe_zm >> 1u) & 7u, u, s[k])) {
				continue;
			}
			if (up && ((wr >> i) & 1u) != 0u) {
				s[k] = u;
			}
			n = n | (1u << k);
		}
		let w = f2_set(s);
		fbz[2u * i] = w.x;
		fbz[2u * i + 1u] = w.y;
		o = o | (n << (3u * i));
	}
	return o;
}
fn pe_smpx(sm: u32) -> u32 {
	var m = 0u;
	for (var i = 0u; i < 4u; i++) {
		m = m | select(0u, 1u << i, ((sm >> (3u * i)) & 7u) != 0u);
	}
	return m;
}
fn pe_pxsm(m: u32) -> u32 {
	return (m & 1u) * 7u | (m & 2u) * 28u | (m & 4u) * 112u | (m & 8u) * 448u;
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

//fog : setup/fog.cpp's gx_fog_exp , 4 per word
var<private> pe_exp: array<u32, 64> = array<u32, 64>(
	0xFDFEFEFFu, 0xFAFBFCFCu, 0xF8F8F9FAu, 0xF5F6F6F7u, 0xF2F3F4F4u, 0xF0F0F1F2u, 0xEDEEEEEFu, 0xEAEBECECu,
	0xE8E9E9EAu, 0xE5E6E7E7u, 0xE3E4E4E5u, 0xE1E1E2E2u, 0xDEDFDFE0u, 0xDCDCDDDEu, 0xD9DADBDBu, 0xD7D8D8D9u,
	0xD5D5D6D6u, 0xD2D3D4D4u, 0xD0D1D1D2u, 0xCECECFD0u, 0xCCCCCDCDu, 0xC9CACBCBu, 0xC7C8C8C9u, 0xC5C6C6C7u,
	0xC3C4C4C5u, 0xC1C1C2C3u, 0xBFBFC0C0u, 0xBDBDBEBEu, 0xBBBBBCBCu, 0xB9B9BABAu, 0xB7B7B8B8u, 0xB5B5B6B6u,
	0xB3B3B4B4u, 0xB1B1B2B2u, 0xAFAFB0B0u, 0xADAEAEAFu, 0xABACACADu, 0xA9AAAAABu, 0xA8A8A9A9u, 0xA6A6A7A7u,
	0xA4A4A5A5u, 0xA2A3A3A4u, 0xA0A1A1A2u, 0x9F9FA0A0u, 0x9D9D9E9Eu, 0x9B9C9C9Du, 0x9A9A9B9Bu, 0x98989999u,
	0x96979798u, 0x95959696u, 0x93949494u, 0x92929293u, 0x90909191u, 0x8E8F8F90u, 0x8D8D8E8Eu, 0x8B8C8C8Du,
	0x8A8A8B8Bu, 0x8889898Au, 0x87878888u, 0x86868687u, 0x84848585u, 0x83838384u, 0x81828282u, 0x7F808181u,
);

fn pe_bits(v: u32) -> u32 {
	return select(0u, firstLeadingBit(v) + 1u, v != 0u);
}
//a 12 bit mantissa , y its exponent , held to at most 255
fn pe_mul12(m: vec2<i32>, v: u32) -> vec2<i32> {
	let p = u32(m.x) * v;
	let n = pe_bits(p);
	return vec2<i32>(i32(select(p << (12u - min(n, 12u)), p >> (max(n, 12u) - 12u), n > 12u)), min(m.y + i32(n) - 12, 255));
}

//fog_sub
fn pe_fog_sub(a: vec2<i32>) -> u32 {
	let fl = aux_pe(1u);
	var h = vec2<i32>(a.x, select(-1000, a.y, a.x != 0));
	let cm = i32(aux_pe(4u));
	var l = vec2<i32>(cm, select(-1000, i32(aux_pe(5u)), cm != 0));
	var hs = (fl & 4u) != 0u;
	var ls = (fl & 8u) == 0u;
	let sw = l.y > h.y || (l.y == h.y && l.x > h.x);
	if (sw) {
		let t = h;
		h = l;
		l = t;
		let ts = hs;
		hs = ls;
		ls = ts;
	}
	if (h.x == 0) {
		return 0u;
	}
	let d = u32(h.y - l.y);
	let x = u32(h.x) << 3u;
	var y = u32(l.x) << 3u;
	if (d > 15u) {
		y = select(0u, 1u, y != 0u);
	} else {
		y = (y >> d) | select(0u, 1u, (y & ((1u << d) - 1u)) != 0u);
	}
	var s = select(x + y, x - y, ls);
	let cy = s >= 32768u;
	if (cy && (s & 7u) == 7u) {
		s += 1u;
	}
	if ((cy && h.y == 255) || s == 0u) {
		return 0u;
	}
	let er = h.y + i32(pe_bits(s)) - 15;
	if (l.x != 0 && hs != ls && er < 0) {
		return select(2047u, 0u, hs);
	}
	if (hs) {
		return 0u;
	}
	let sh = h.y - 130;
	if (sh >= 0) {
		return min(s << u32(min(sh, 11)), 2047u);
	}
	return min(select(s >> u32(min(-sh, 31)), 0u, sh < -31), 2047u);
}

//efb x , z 24 bit -> 0-256 (gx_fog_factor)
fn pe_fog(x: i32, z: u32) -> u32 {
	let fl = aux_pe(1u);
	var m = vec2<i32>(i32(aux_pe(2u)), i32(aux_pe(3u)));
	if ((fl & 1u) != 0u) {
		let n = pe_bits(z);
		m.y += select(-24, i32(n) - 36, n > 12u);
		m = pe_mul12(m, z >> (max(n, 12u) - 12u));
		if (m.y <= 0) {
			m.x = 0;
		}
	} else {
		let den = (aux_pe(6u) - (z >> (aux_pe(7u) & 31u))) & 0xFFFFFFu;
		let n = pe_bits(den);
		if (den != 0u) {
			let dm = select(den << (12u - min(n, 12u)), den >> (max(n, 12u) - 12u), n > 12u);
			m.y += 13 - i32(n);
			m = pe_mul12(m, (0x1000000u / dm + 1u) >> 1u);
		} else {
			m.y = min(m.y + 127, 255);
		}
	}
	if ((fl & 2u) != 0u) {
		let d = u32(abs((x | 1) + bitcast<i32>(stb[st_base + SW_OFSX]) - bitcast<i32>(aux_pe(8u))));
		let i = d >> 5u;
		let t = d & 31u;
		var k = aux_pe(19u);
		if (i < 10u) {
			k = (aux_pe(9u + i) * (32u - t) + aux_pe(10u + i) * t + 16u) >> 5u;
		}
		if (k != 0u) {
			m.y -= 8;
			m = pe_mul12(m, k);
		} else {
			m.y -= 12;
		}
	}
	if (m.x != 0) {
		m.y = max(m.y, 0);
		if (m.y == 0 && m.x == 2048) {
			m.x = 0;
		}
	}
	var r = pe_fog_sub(m);
	let ty = aux_pe(0u);
	var o: u32;
	if (ty < 4u) {
		o = select(0u, r >> 3u, ty != 0u);
	} else {
		if ((ty & 2u) != 0u) {
			r = 2047u - r;
		}
		if ((ty & 1u) != 0u) {
			r = (r * (r + (r >> 10u))) >> 11u;
		}
		o = ((pe_exp[(r & 255u) >> 2u] >> ((r & 3u) * 8u)) & 255u) >> (r >> 8u);
		o = select(o, 255u - o, ty < 6u);
	}
	return o + (o >> 7u);
}

//the fog's z of a quad w/ the pixels m covered (gx_fog_z)
fn pe_fog_z(m: u32) -> u32 {
	//gx_fz_rep , 4 bits each
	let r = (select(0x01020100u, 0x43221103u, m >= 8u) >> ((m & 7u) * 4u)) & 15u;
	return q.zf[r];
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

//the color word of pixel (x , y) over its old value e : s the tev color after the fog
fn pe_px(s: vec4<u32>, e: u32, x: i32, y: i32) -> u32 {
	let d = pe_dec(e);
	var o = s;
	let bl = (pe_bm & 1u) != 0u;
	if (bl) {
		let sf = (pe_bm >> 8u) & 7u;
		let df = (pe_bm >> 5u) & 7u;
		for (var c = 0u; c < 4u; c++) {
			o[c] = min((s[c] * pe_bfac(sf, s, d, c, true) + d[c] * pe_bfac(df, s, d, c, false)) >> 8u, 255u);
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
			let t = select(2u * dv + u32(((x >> 1u) ^ (y >> 1u)) & 1), dv, k == 2u);
			o[c] = (o[c] + t - (o[c] >> (8u - k))) & 255u;
		}
	}
	return (e & ~pe_wmask) | (pe_enc(o) & pe_wmask);
}

//one pixel (quad pixel i , fog factor f) : fog , then pe_px (f2 : the samples of pe_sm)
fn pe_pixel(i: u32, f: u32) {
	let x = q.x + i32(i & 1u);
	let y = q.y + i32(i >> 1u);
	var s = qo.c[i];
	if (aux_pe(0u) != 0u) {
		let fc = aux_pe(20u);
		let c = vec3<u32>((fc >> 16u) & 255u, (fc >> 8u) & 255u, fc & 255u);
		let v = (s.rgb * (256u - f) + c * f + vec3<u32>(128u)) >> vec3<u32>(8u);
		s = vec4<u32>(v, s.a);
	}
	if (!f2) {
		fbc[i] = pe_px(s, fbc[i], x, y);
		return;
	}
	let m = (pe_sm >> (3u * i)) & 7u;
	var v = f2_get(fbc[2u * i], fbc[2u * i + 1u]);
	for (var k = 0u; k < 3u; k++) {
		if (((m >> k) & 1u) != 0u) {
			v[k] = pe_px(s, v[k], x, y);
		}
	}
	let w = f2_set(v);
	fbc[2u * i] = w.x;
	fbc[2u * i + 1u] = w.y;
}

//the pixels on written lines (BP_FIELD_MASK bit 0 even , 1 odd ; pixels 0 1 even)
fn pe_field() -> u32 {
	let l = bp(0x44u) & 3u;
	return select(0u, 3u, (l & 1u) != 0u) | select(0u, 12u, (l & 2u) != 0u);
}

//q.mask : the fog's pixels (covered , early z) , the field only masks the writes (sw_pe.cpp)
//bounding box : BP_PE_CTRL bit 6 counts the covered quad , else the tev runs for it on any line (alpha test) and late
//z tests the pixels on masked lines w/o updating them
fn pe_early() -> bool {
	let fl = pe_field();
	var m = q.mask;
	if (pe_early_z) {
		pe_bbc = pe_bbc || m != 0u;
	}
	if (f2) {
		pe_sm = select(pe_pxsm(m), q.sm & pe_pxsm(m), pe_aa);
		if ((m & fl) != 0u && pe_early_z && (pe_zm & 1u) != 0u) {
			pe_sm = pe_zquad_f2(q.z, pe_sm, fl);
			m = pe_smpx(pe_sm);
		}
	} else if ((m & fl) != 0u && pe_early_z && (pe_zm & 1u) != 0u) {
		m = pe_zquad(q.z, m, fl);
	}
	q.mask = m;
	return (m & select(15u, fl, pe_early_z)) != 0u;
}

fn pe_late() {
	let fl = pe_field();
	var m = q.mask & qo.mask;
	if (f2) {
		pe_sm = pe_sm & pe_pxsm(m);
		if (!pe_early_z && (pe_zm & 1u) != 0u) {
			pe_sm = pe_zquad_f2(qo.z, pe_sm, fl);
		}
		m = pe_smpx(pe_sm);
	} else if (!pe_early_z && (pe_zm & 1u) != 0u) {
		m = pe_zquad(qo.z, m, fl);
	}
	if (!pe_early_z && m != 0u) {
		pe_bbc = true;
	}
	m = m & fl;
	pe_sm = pe_sm & pe_pxsm(m);
	var f = 0u;
	if (m != 0u && aux_pe(0u) != 0u) {
		f = pe_fog(q.x, qo.zf);
	}
	for (var i = 0u; i < 4u; i++) {
		if (((m >> i) & 1u) != 0u) {
			pe_pixel(i, f);
		}
	}
}

//the bounding box (wg.cpp) : outb[OUT_BB ..] l r t b , then a slot per tile (raster_main , l t from 0xFFFFFFFF , r b
//from 0) . pe_bbox folds the slots into the box and clears them , then prm 0 = 1 + i (0 none) sets pair i
//(BP_BBOX0/1) to prm 1 , 2
@compute @workgroup_size(1)
fn pe_bbox() {
	for (var t = 0u; t < BB_TILES; t++) {
		let o = OUT_BB + 4u + t * 4u;
		outb[OUT_BB] = min(outb[OUT_BB], outb[o]);
		outb[OUT_BB + 1u] = max(outb[OUT_BB + 1u], outb[o + 1u]);
		outb[OUT_BB + 2u] = min(outb[OUT_BB + 2u], outb[o + 2u]);
		outb[OUT_BB + 3u] = max(outb[OUT_BB + 3u], outb[o + 3u]);
		outb[o] = 0xFFFFFFFFu;
		outb[o + 1u] = 0u;
		outb[o + 2u] = 0xFFFFFFFFu;
		outb[o + 3u] = 0u;
	}
	let op = prm_w(0u);
	if (op != 0u) {
		let i = OUT_BB + (op - 1u) * 2u;
		outb[i] = prm_w(1u);
		outb[i + 1u] = prm_w(2u);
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

//pe_fog_table (tests) : pe_exp -> outb[0 .. 64)
@compute @workgroup_size(1)
fn pe_fog_table() {
	for (var j = 0u; j < 64u; j++) {
		outb[j] = pe_exp[j];
	}
}
