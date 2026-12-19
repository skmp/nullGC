//raster_main : workgroup i takes tile list entry i (tiles[4 + 4i] : tile , start , count) , invocation
//(lx , ly) the quad at tile + (2lx , 2ly) , walks the tile's prims in order w/ its 4 efb pixels in fbc/fbz . tiles[1]
//bit 0 : every prim draws rgb565_z16 (wg.cpp flushes when that changes) , the quad's 8 words (gx_efb.h , a bijection :
//no other invocation touches them) , lines 264 and up are not drawn

//the bounding box of the tile's counted quads : ~left , right , ~top , bottom (0 : none)
var<workgroup> wbb: array<atomic<u32>, 4>;

@compute @workgroup_size(16, 16)
fn raster_main(@builtin(workgroup_id) wid: vec3<u32>, @builtin(local_invocation_id) lid: vec3<u32>, @builtin(local_invocation_index) li: u32) {
	//zeroed here , the device doesn't always clear workgroup memory
	if (li < 4u) {
		atomicStore(&wbb[li], 0u);
	}
	workgroupBarrier();
	let te = 4u + wid.x * 4u;
	let b = tiles[te];
	let start = tiles[te + 1u];
	let cnt = tiles[te + 2u];
	let tx0 = i32(b % TILES_X) * 32;
	let ty0 = i32(b / TILES_X) * 32;
	let qx = tx0 + i32(lid.x) * 2;
	let qy = ty0 + i32(lid.y) * 2;
	f2 = (tiles[1] & 1u) != 0u;
	let live = u32(qy) < select(EFB_H, F2_H, f2);
	if (live) {
		for (var i = 0u; i < 4u; i++) {
			let x = u32(qx + i32(i & 1u));
			let y = u32(qy + i32(i >> 1u));
			if (f2) {
				let a = f2_idx(x, y);
				fbc[2u * i] = fb[a];
				fbc[2u * i + 1u] = fb[a + 1u];
				fbz[2u * i] = fb[EFB_PIX + a];
				fbz[2u * i + 1u] = fb[EFB_PIX + a + 1u];
				continue;
			}
			let a = y * EFB_W + x;
			fbc[i] = fb[a];
			fbz[i] = fb[EFB_PIX + a];
		}
	}
	var last = 0xFFFFFFFFu;
	pe_bbc = false;
	for (var j = 0u; j < cnt; j++) {
		let p = tiles[TL_IDX + start + j] * PRIM_W;
		let x0 = max(pwi(p, 0u), tx0);
		let y0 = max(pwi(p, 1u), ty0);
		let x1 = min(pwi(p, 2u), tx0 + 31);
		let y1 = min(pwi(p, 3u), ty0 + 31);
		if (!live || qx + 1 < x0 || qx > x1 || qy + 1 < y0 || qy > y1) {
			continue;
		}
		q.x = qx;
		q.y = qy;
		let s = pw(p, PW_ST);
		st_base = s * ST_W;
		let m = rs_cover(p, x0, y0, x1, y1);
		if (m == 0u) {
			continue;
		}
		if (s != last) {
			pe_setup();
			tev_setup();
			tex_setup();
			last = s;
		}
		q.mask = m;
		rs_attrs(p);
		if (!pe_early()) {
			continue;
		}
		tev_shade();
		pe_late();
	}
	if (live) {
		for (var i = 0u; i < 4u; i++) {
			let x = u32(qx + i32(i & 1u));
			let y = u32(qy + i32(i >> 1u));
			if (f2) {
				let a = f2_idx(x, y);
				fb[a] = fbc[2u * i];
				fb[a + 1u] = fbc[2u * i + 1u];
				fb[EFB_PIX + a] = fbz[2u * i];
				fb[EFB_PIX + a + 1u] = fbz[2u * i + 1u];
				continue;
			}
			let a = y * EFB_W + x;
			fb[a] = fbc[i];
			fb[EFB_PIX + a] = fbz[i];
		}
	}
	if (pe_bbc) {
		atomicMax(&wbb[0], ~u32(qx));
		atomicMax(&wbb[1], u32(qx + 1));
		atomicMax(&wbb[2], ~u32(qy));
		atomicMax(&wbb[3], u32(qy + 1));
	}
	workgroupBarrier();
	if (li == 0u) {
		let o = OUT_BB + 4u + b * 4u;
		outb[o] = min(outb[o], ~atomicLoad(&wbb[0]));
		outb[o + 1u] = max(outb[o + 1u], atomicLoad(&wbb[1]));
		outb[o + 2u] = min(outb[o + 2u], ~atomicLoad(&wbb[2]));
		outb[o + 3u] = max(outb[o + 3u], atomicLoad(&wbb[3]));
	}
}

//rs_probe (tests , tests/gx_wg_test.cpp) : the raster attributes of single pixels , prm word 0 = n probes ,
//probe i : tiles[TL_IDX + 2i] prim index , tiles[TL_IDX + 2i + 1] px | py << 16 (efb , 16 bit signed) ;
//out at outb[32i] : covered , z , clr[2][r g b a] , tc[8][s t]
@compute @workgroup_size(64)
fn rs_probe(@builtin(global_invocation_id) g: vec3<u32>) {
	let i = g.x;
	if (i >= prm_w(0u)) {
		return;
	}
	let p = tiles[TL_IDX + 2u * i] * PRIM_W;
	let xy = tiles[TL_IDX + 2u * i + 1u];
	let x = (bitcast<i32>(xy) << 16u) >> 16u;
	let y = bitcast<i32>(xy) >> 16u;
	q.x = x & ~1;
	q.y = y & ~1;
	let n = u32((x & 1) | ((y & 1) << 1u));
	let m = rs_cover(p, x, y, x, y);
	rs_attrs(p);
	let o = i * 32u;
	outb[o] = m >> n;
	outb[o + 1u] = q.z[n];
	for (var c = 0u; c < 8u; c++) {
		outb[o + 2u + c] = bitcast<u32>(q.clr[c >> 2u][n][c & 3u]);
	}
	for (var t = 0u; t < 8u; t++) {
		outb[o + 10u + t * 2u] = bitcast<u32>(q.tc[t][n].x);
		outb[o + 11u + t * 2u] = bitcast<u32>(q.tc[t][n].y);
	}
}
