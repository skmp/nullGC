//texture environment (tev+ind module) : indirect stages , 16 color/alpha stages , z texture , alpha test
//(tev/tev.cpp's integer model , every width and rounding as documented there) , q -> qo
//per state words come from wg_tev_state (aux_tev , layout in wg_tev.cpp) , per stage words straight from bp

const TA_REG = 0u;
const TA_KONST = 8u;
const TA_SWAP = 12u;
const TA_MTX = 13u;
const TA_EXP = 31u;
const TA_N = 34u;
const TA_ATEST = 35u;
const TA_ZBIAS = 36u;
const TA_ZMODE = 37u;
const TA_IREF = 38u;
const TA_ISCALE = 39u;

var<private> tev_n: u32;
var<private> tev_nind: u32;
//tests : a fake sampler (tev_probe) instead of tex_sample
var<private> tev_fake: u32;

//per pixel state
var<private> tv_reg: array<array<vec4<i32>, 4>, 4>;//[pixel][reg]
var<private> tv_itex: array<array<vec4<u32>, 4>, 4>;//[ind stage][pixel]
var<private> tv_tex: array<vec4<u32>, 4>;
var<private> tv_prev: array<vec2<i32>, 4>;
var<private> tv_st: array<vec2<i32>, 4>;

fn tev_setup() {
	let n = aux_tev(TA_N);
	tev_n = n & 31u;
	tev_nind = (n >> 8u) & 7u;
}

fn tev_fake_px(map: u32, st: vec2<i32>, quad: u32) -> vec4<u32> {
	var h = (bitcast<u32>(st.x) * 0x9E3779B1u) ^ (bitcast<u32>(st.y) * 0x85EBCA77u) ^ ((map + 1u) * 0xC2B2AE3Du) ^ quad;
	h = (h ^ (h >> 15u)) * 0x2C1B3C6Du;
	h = (h ^ (h >> 12u)) * 0x297A2D39u;
	h = h ^ (h >> 15u);
	var v = h;
	if ((h & 0x10000u) != 0u) {
		v = h & 0xC0C0C0C0u;
	}
	return vec4<u32>(v & 255u, (v >> 8u) & 255u, (v >> 16u) & 255u, v >> 24u);
}

fn tev_sample(map: u32, st: array<vec2<i32>, 4>, mask: u32) -> array<vec4<u32>, 4> {
	if (tev_fake != 0u) {
		var o: array<vec4<u32>, 4>;
		var s = st;
		var h = tev_fake;
		for (var p = 0u; p < 4u; p++) {
			h = h * 33u + bitcast<u32>(s[p].x) * 5u + bitcast<u32>(s[p].y);
		}
		for (var p = 0u; p < 4u; p++) {
			if (((mask >> p) & 1u) != 0u) {
				o[p] = tev_fake_px(map, s[p], h);
			}
		}
		return o;
	}
	return tex_sample(map, st, mask);
}

//v * 2^sh , floor , mod 2^32
fn tc_scale(v: i32, sh: i32) -> i32 {
	if (sh >= 0) {
		return v << u32(sh);
	}
	return v >> u32(-sh);
}

fn tev_sat(v: i32, cl: u32) -> i32 {
	if (cl != 0u) {
		return clamp(v, 0, 255);
	}
	return clamp(v, -1024, 1023);
}

fn tev_lerp(a: u32, b: u32, c: u32, d: i32, sub: u32, bias: u32, scale: u32, cl: u32) -> i32 {
	let c9 = c + (c >> 7u);
	let l = i32(a * (256u - c9) + b * c9);
	let db = d + select(select(0, -128, bias == 2u), 128, bias == 1u);
	if (scale == 3u) {
		return tev_sat((db + select(l >> 8u, -(l >> 8u), sub != 0u)) >> 1u, cl);
	}
	let ls = l << scale;
	return tev_sat((db << scale) + ((select(ls, -ls, sub != 0u) + 128) >> 8u), cl);
}

fn tev_cmp(op: u32, a: u32, b: u32) -> bool {
	return select(a > b, a == b, (op & 1u) != 0u);
}

fn pack_cmp(op: u32, v: vec3<u32>) -> u32 {
	switch (op >> 1u) {
		case 0u: { return v.x; }
		case 1u: { return v.x | (v.y << 8u); }
		default: { return v.x | (v.y << 8u) | (v.z << 16u); }
	}
}

fn atest(op: u32, a: u32, r: u32) -> bool {
	switch (op) {
		case 0u: { return false; }
		case 1u: { return a < r; }
		case 2u: { return a == r; }
		case 3u: { return a <= r; }
		case 4u: { return a > r; }
		case 5u: { return a != r; }
		case 6u: { return a >= r; }
		default: { return true; }
	}
}

fn konst_c(sel: u32, comp: u32) -> u32 {
	if (sel < 8u) {
		return (8u - sel) * 32u - select(0u, 1u, sel < 4u);
	}
	if (sel < 12u) {
		return 0u;
	}
	if (sel < 16u) {
		return select((aux_tev(TA_KONST + sel - 12u) >> (comp * 8u)) & 255u, 0u, comp == 3u);
	}
	return (aux_tev(TA_KONST + (sel & 3u)) >> (((sel - 16u) >> 2u) * 8u)) & 255u;
}

fn swap_v(v: vec4<u32>, tbl: u32) -> vec4<u32> {
	let w = aux_tev(TA_SWAP) >> (tbl * 8u);
	return vec4<u32>(v[w & 3u], v[(w >> 2u) & 3u], v[(w >> 4u) & 3u], v[(w >> 6u) & 3u]);
}

//color input sel of pixel p , 3 components
fn tev_cin(sel: u32, p: u32, ras: vec4<u32>, kc: vec3<u32>) -> vec3<i32> {
	if (sel < 8u) {
		let r = tv_reg[p][sel >> 1u];
		if ((sel & 1u) != 0u) {
			return vec3<i32>(r.a);
		}
		return r.rgb;
	}
	switch (sel) {
		case 8u: { return vec3<i32>(tv_tex[p].rgb); }
		case 9u: { return vec3<i32>(i32(tv_tex[p].a)); }
		case 10u: { return vec3<i32>(ras.rgb); }
		case 11u: { return vec3<i32>(i32(ras.a)); }
		case 12u: { return vec3<i32>(255); }
		case 13u: { return vec3<i32>(128); }
		case 14u: { return vec3<i32>(kc); }
		default: { return vec3<i32>(0); }
	}
}

fn tev_ain(sel: u32, p: u32, ras: vec4<u32>, ka: u32) -> i32 {
	if (sel < 4u) {
		return tv_reg[p][sel].a;
	}
	switch (sel) {
		case 4u: { return i32(tv_tex[p].a); }
		case 5u: { return i32(ras.a); }
		case 6u: { return i32(ka); }
		default: { return 0; }
	}
}

fn lo8(v: vec3<i32>) -> vec3<u32> {
	return bitcast<vec3<u32>>(v) & vec3<u32>(255u);
}

fn tev_shade() {
	let mask = q.mask;
	qo.z = q.z;
	qo.zf = pe_fog_z(mask);

	//indirect stages
	let iref = aux_tev(TA_IREF);
	let isc = aux_tev(TA_ISCALE);
	for (var k = 0u; k < 4u; k++) {
		if (k >= tev_nind) {
			for (var p = 0u; p < 4u; p++) {
				tv_itex[k][p] = vec4<u32>(0u);
			}
			continue;
		}
		let r = iref >> (k * 8u);
		let c = (r >> 3u) & 7u;
		let ss = (isc >> (k * 8u)) & 15u;
		let ts = (isc >> (k * 8u + 4u)) & 15u;
		var st: array<vec2<i32>, 4>;
		for (var p = 0u; p < 4u; p++) {
			st[p] = vec2<i32>(q.tc[c][p].x >> ss, q.tc[c][p].y >> ts);
		}
		tv_itex[k] = tev_sample(r & 7u, st, 15u);
	}

	for (var p = 0u; p < 4u; p++) {
		for (var r = 0u; r < 4u; r++) {
			let w0 = aux_tev(TA_REG + r * 2u);
			let w1 = aux_tev(TA_REG + r * 2u + 1u);
			tv_reg[p][r] = vec4<i32>(bitcast<i32>(w0 << 16u) >> 16u, bitcast<i32>(w0) >> 16u, bitcast<i32>(w1 << 16u) >> 16u, bitcast<i32>(w1) >> 16u);
		}
		tv_prev[p] = vec2<i32>(0);
		tv_tex[p] = vec4<u32>(0u);
	}
	let zm = aux_tev(TA_ZMODE);
	let zfmt = zm & 3u;
	//op 3 adds , as 1
	let zop = select((zm >> 2u) & 3u, 1u, ((zm >> 2u) & 3u) == 3u);
	let zbias = aux_tev(TA_ZBIAS);
	var last_c = 0u;
	var last_a = 0u;

	for (var si = 0u; si < tev_n; si++) {
		let cw = bp(0xC0u + si * 2u);
		let aw = bp(0xC1u + si * 2u);
		let kw = bp(0xF6u + (si >> 1u)) >> ((si & 1u) * 10u);
		let ow = bp(0x28u + (si >> 1u)) >> ((si & 1u) * 12u);
		let ic = bp(0x10u + si);
		let coord = (ow >> 3u) & 7u;
		//codes 2-4 read channel 0
		let chan = select((ow >> 7u) & 7u, 0u, ((ow >> 7u) & 7u) - 2u < 3u);
		let bt = ic & 3u;
		let ifmt = (ic >> 2u) & 3u;
		let ibias = (ic >> 4u) & 7u;
		let bs = (ic >> 7u) & 3u;
		let mid = (ic >> 9u) & 15u;
		let swr = (ic >> 13u) & 7u;
		let twr = (ic >> 16u) & 7u;
		let addprev = ((ic >> 20u) & 1u) != 0u;
		//offset : texel >> , bump alpha : texel <<
		let iosh = select(ifmt + 2u, 0u, ifmt == 0u);
		let ibsh = select(6u - ifmt, 0u, ifmt == 0u);
		let m = mid & 3u;
		let kind = mid >> 2u;

		//indirect : texcoord + bump alpha
		var bump: array<u32, 4>;
		for (var p = 0u; p < 4u; p++) {
			var it = vec4<u32>(0u);
			if (bt < tev_nind) {
				it = tv_itex[bt][p];
			}
			let raw = vec3<u32>(it.a, it.b, it.g);
			bump[p] = 0u;
			if (bs != 0u) {
				bump[p] = (raw[bs - 1u] << ibsh) & select(0xFFu, 0xF8u, ifmt == 0u);
			}
			var off = vec3<i32>(raw >> vec3<u32>(iosh));
			for (var j = 0u; j < 3u; j++) {
				if ((ibias & (1u << j)) != 0u) {
					off[j] += select(-128, 1, ifmt != 0u);
				}
			}
			let base = q.tc[coord][p];
			var o = vec2<i32>(0);
			if (m != 0u && kind < 3u) {
				let mi = m - 1u;
				let e = bitcast<i32>(aux_tev(TA_EXP + mi));
				if (kind == 0u) {
					for (var r = 0u; r < 2u; r++) {
						let mb = TA_MTX + mi * 6u + r * 3u;
						let sum = bitcast<i32>(aux_tev(mb)) * off.x + bitcast<i32>(aux_tev(mb + 1u)) * off.y + bitcast<i32>(aux_tev(mb + 2u)) * off.z;
						o[r] = tc_scale(sum, e);
					}
				} else {
					let f = select(off.y, off.x, kind == 1u);
					//11 bits of the coordinate , s8.2
					o.x = tc_scale(((base.x << 16u) >> 21u) * f, e);
					o.y = tc_scale(((base.y << 16u) >> 21u) * f, e);
				}
			}
			var res = vec2<i32>(0);
			for (var r = 0u; r < 2u; r++) {
				let w = select(swr, twr, r != 0u);
				var b = base[r];
				if (w != 0u) {
					if (w >= 6u) {
						b = 0;
					} else {
						b = b & ((256 >> (w - 1u)) * 128 - 1);
					}
				}
				var v = b + o[r];
				if (addprev) {
					v += tv_prev[p][r];
				}
				res[r] = (v << 7u) >> 7u;
			}
			tv_st[p] = res;
			tv_prev[p] = res;
		}

		//texture
		let last = si == tev_n - 1u;
		if (((ow >> 6u) & 1u) != 0u) {
			var raw = tev_sample(ow & 7u, tv_st, mask);
			let ts = (aw >> 2u) & 3u;
			var zmin = 0xFFFFFFu;
			for (var p = 0u; p < 4u; p++) {
				tv_tex[p] = swap_v(raw[p], ts);
				if (last && zop != 0u) {
					var zt: u32;
					if (zfmt == 0u) {
						zt = raw[p].a;
					} else if (zfmt == 1u) {
						zt = (raw[p].a << 8u) | raw[p].r;
					} else {
						zt = (raw[p].r << 16u) | (raw[p].g << 8u) | raw[p].b;
					}
					if (((mask >> p) & 1u) != 0u) {
						zmin = min(zmin, (zt + zbias + select(0u, q.zf[5], zop == 1u)) & 0xFFFFFFu);
					}
					if (zop == 1u) {
						qo.z[p] = (q.z[p] + zt + zbias) & 0xFFFFFFu;
					} else if (zop == 2u) {
						qo.z[p] = (zt + zbias) & 0xFFFFFFu;
					}
				}
			}
			if (last && (zop == 1u || zop == 2u)) {
				qo.zf = zmin;
			}
		} else {
			for (var p = 0u; p < 4u; p++) {
				tv_tex[p] = vec4<u32>(0u);
				if (last && zop == 1u) {
					qo.z[p] = (q.z[p] + zbias) & 0xFFFFFFu;
				} else if (last && zop == 2u) {
					qo.z[p] = zbias;
				}
			}
			if (last && (zop == 1u || zop == 2u)) {
				qo.zf = (zbias + select(0u, q.zf[5], zop == 1u)) & 0xFFFFFFu;
			}
		}

		let ksc = (kw >> 4u) & 31u;
		let kc = vec3<u32>(konst_c(ksc, 0u), konst_c(ksc, 1u), konst_c(ksc, 2u));
		let ka = konst_c((kw >> 9u) & 31u, 3u);
		let cdest = (cw >> 22u) & 3u;
		let adest = (aw >> 22u) & 3u;
		let cbias = (cw >> 16u) & 3u;
		let csub = (cw >> 18u) & 1u;
		let ccl = (cw >> 19u) & 1u;
		let csc = (cw >> 20u) & 3u;
		let abias = (aw >> 16u) & 3u;
		let asub = (aw >> 18u) & 1u;
		let acl = (aw >> 19u) & 1u;
		let asc = (aw >> 20u) & 3u;

		for (var p = 0u; p < 4u; p++) {
			var ras0 = vec4<u32>(0u);
			if (chan < 2u) {
				ras0 = vec4<u32>(clamp(q.clr[chan][p], vec4<i32>(0), vec4<i32>(255)));
			} else if (chan == 5u) {
				ras0 = vec4<u32>(bump[p]);
			} else if (chan == 6u) {
				ras0 = vec4<u32>(bump[p] | (bump[p] >> 5u));
			}
			let ras = swap_v(ras0, aw & 3u);

			let ca = tev_cin((cw >> 12u) & 15u, p, ras, kc);
			let cb = tev_cin((cw >> 8u) & 15u, p, ras, kc);
			let cc = tev_cin((cw >> 4u) & 15u, p, ras, kc);
			let cd = tev_cin(cw & 15u, p, ras, kc);
			let aa = tev_ain((aw >> 13u) & 7u, p, ras, ka);
			let ab = tev_ain((aw >> 10u) & 7u, p, ras, ka);
			let ac = tev_ain((aw >> 7u) & 7u, p, ras, ka);
			let ad = tev_ain((aw >> 4u) & 7u, p, ras, ka);
			let ca8 = lo8(ca);
			let cb8 = lo8(cb);
			let cc8 = lo8(cc);
			var rc: vec3<i32>;
			if (cbias == 3u) {
				let op = (csc << 1u) | csub;
				let all = tev_cmp(op, pack_cmp(op, ca8), pack_cmp(op, cb8));
				for (var c = 0u; c < 3u; c++) {
					var hit = all;
					if (op >= 6u) {
						hit = tev_cmp(op, ca8[c], cb8[c]);
					}
					rc[c] = tev_sat(cd[c] + select(0, i32(cc8[c]), hit), ccl);
				}
			} else {
				for (var c = 0u; c < 3u; c++) {
					rc[c] = tev_lerp(ca8[c], cb8[c], cc8[c], cd[c], csub, cbias, csc, ccl);
				}
			}
			let aa8 = bitcast<u32>(aa) & 255u;
			let ab8 = bitcast<u32>(ab) & 255u;
			let ac8 = bitcast<u32>(ac) & 255u;
			var ra: i32;
			if (abias == 3u) {
				let op = (asc << 1u) | asub;
				var hit: bool;
				if (op >= 6u) {
					hit = tev_cmp(op, aa8, ab8);
				} else {
					hit = tev_cmp(op, pack_cmp(op, ca8), pack_cmp(op, cb8));
				}
				ra = tev_sat(ad + select(0, i32(ac8), hit), acl);
			} else {
				ra = tev_lerp(aa8, ab8, ac8, ad, asub, abias, asc, acl);
			}
			tv_reg[p][cdest] = vec4<i32>(rc, tv_reg[p][cdest].a);
			tv_reg[p][adest].a = ra;
		}
		last_c = cdest;
		last_a = adest;
	}

	let at = aux_tev(TA_ATEST);
	var amask = 0u;
	for (var p = 0u; p < 4u; p++) {
		let a = bitcast<u32>(tv_reg[p][last_a].a) & 255u;
		qo.c[p] = vec4<u32>(lo8(tv_reg[p][last_c].rgb), a);
		let t0 = atest((at >> 16u) & 7u, a, at & 255u);
		let t1 = atest((at >> 19u) & 7u, a, (at >> 8u) & 255u);
		var ok: bool;
		switch ((at >> 22u) & 3u) {
			case 0u: { ok = t0 && t1; }
			case 1u: { ok = t0 || t1; }
			case 2u: { ok = t0 != t1; }
			default: { ok = t0 == t1; }
		}
		if (ok) {
			amask |= 1u << p;
		}
	}
	qo.mask = mask & amask;
}

//tev_probe (tests , tests/gx_wgpu_tev.cpp) : tev_shade on given quads w/ the fake sampler , prm word 0 = n
//quads , word 1 the fake sampler's salt ; quad i at tiles[TL_IDX + 108i] : state slot , mask , z[4] ,
//clr[2][4][4] , tc[8][4][2] , zf[6] ; out at outb[16i] : c[4] (r | g << 8 | b << 16 | a << 24) , z[4] , mask , zf
@compute @workgroup_size(64)
fn tev_probe(@builtin(global_invocation_id) g: vec3<u32>) {
	let i = g.x;
	if (i >= prm_w(0u)) {
		return;
	}
	tev_fake = prm_w(1u) | 1u;
	let b = TL_IDX + i * 108u;
	st_base = tiles[b] * ST_W;
	tev_setup();
	q.mask = tiles[b + 1u];
	for (var p = 0u; p < 4u; p++) {
		q.z[p] = tiles[b + 2u + p];
		for (var c = 0u; c < 2u; c++) {
			let o = b + 6u + c * 16u + p * 4u;
			q.clr[c][p] = bitcast<vec4<i32>>(vec4<u32>(tiles[o], tiles[o + 1u], tiles[o + 2u], tiles[o + 3u]));
		}
	}
	for (var t = 0u; t < 8u; t++) {
		for (var p = 0u; p < 4u; p++) {
			let o = b + 38u + t * 8u + p * 2u;
			q.tc[t][p] = vec2<i32>(bitcast<i32>(tiles[o]), bitcast<i32>(tiles[o + 1u]));
		}
	}
	for (var k = 0u; k < 6u; k++) {
		q.zf[k] = tiles[b + 102u + k];
	}
	tev_shade();
	let o = i * 16u;
	for (var p = 0u; p < 4u; p++) {
		let c = qo.c[p];
		outb[o + p] = c.r | (c.g << 8u) | (c.b << 16u) | (c.a << 24u);
		outb[o + 4u + p] = qo.z[p];
	}
	outb[o + 8u] = qo.mask;
	outb[o + 9u] = qo.zf;
}
