//efb copies (copy module , sw/sw_copy.cpp's model , bit exact) : entry points run by wg_copy (wg_copy.cpp) ,
//parameters in prm (CP_* word indices) . the source is fb (color in the BP_PE_CTRL format , or z for z24) ,
//read clamped to the efb , the vertical filter / 2x box / gamma / yuv as in sw_copy.cpp
//  copy_xfb : one invocation per yuyv pixel pair , lines [line0 , + n) of the output -> outb , packed (pw * 2
//    bytes a line)
//  copy_tex : one invocation per texture block , block rows [row0 , + n) -> outb , packed (nbx blocks a row)
//  copy_clear : the clear color/z on the (efb clamped) source rect , a multiple of 4 wide
//outb holds guest order bytes (byte i of a line at bits 8 (i & 3) of word i >> 2)

const CP_FMT = 0u;
const CP_X0 = 1u;
const CP_Y0 = 2u;
const CP_X1 = 3u;
const CP_Y1 = 4u;
const CP_WP = 5u;
const CP_WC = 6u;
const CP_WN = 7u;
const CP_CT = 8u;
const CP_CB = 9u;
const CP_Z = 10u;
//xfb
const CP_S = 11u;
const CP_PW = 13u;
const CP_H = 14u;
const CP_R0 = 15u;//xfb line / texture block row of outb line 0
const CP_N = 16u;
//texture
const CP_TF = 11u;
const CP_INT = 12u;
const CP_HALF = 13u;
const CP_BW = 14u;
const CP_BH = 17u;
const CP_NBX = 18u;
const CP_BSZ = 19u;
//clear (rect in CP_X0..CP_Y1 , efb clamped)
const CP_CV = 11u;
const CP_WM = 12u;
const CP_ZW = 13u;
const CP_ZV = 14u;
const CP_GAM = 20u;//table (1 1.7 , 2 2.2) , 0 none
const CP_PRM = 21u;

//gamma 1.7 , 2.2 : round (255 (i / 255) ^ (1 / g)) , 4 per word (sw_copy.cpp's tables)
var<private> cp_gam: array<u32, 128> = array<u32, 128>(
	0x130F0A00u, 0x1F1C1916u, 0x28262421u, 0x302E2C2Au, 0x37363432u, 0x3E3C3B39u, 0x44434140u, 0x4A484746u,
	0x4F4E4D4Bu, 0x54535251u, 0x59585756u, 0x5E5D5C5Bu, 0x6362615Fu, 0x67666564u, 0x6C6B6A69u, 0x706F6E6Du,
	0x74737271u, 0x78777675u, 0x7C7B7A79u, 0x807F7E7Du, 0x84838281u, 0x87878685u, 0x8B8A8988u, 0x8F8E8D8Cu,
	0x92919090u, 0x96959493u, 0x99989796u, 0x9C9C9B9Au, 0xA09F9E9Du, 0xA3A2A1A0u, 0xA6A5A4A4u, 0xA9A8A8A7u,
	0xACACABAAu, 0xAFAFAEADu, 0xB2B2B1B0u, 0xB5B5B4B3u, 0xB8B8B7B6u, 0xBBBBBAB9u, 0xBEBEBDBCu, 0xC1C0C0BFu,
	0xC4C3C3C2u, 0xC7C6C5C5u, 0xCAC9C8C7u, 0xCCCCCBCAu, 0xCFCECECDu, 0xD2D1D0D0u, 0xD4D4D3D2u, 0xD7D6D6D5u,
	0xDAD9D8D8u, 0xDCDCDBDAu, 0xDFDEDEDDu, 0xE2E1E0E0u, 0xE4E3E3E2u, 0xE7E6E5E5u, 0xE9E9E8E7u, 0xECEBEAEAu,
	0xEEEEEDECu, 0xF1F0EFEFu, 0xF3F2F2F1u, 0xF5F5F4F4u, 0xF8F7F7F6u, 0xFAFAF9F8u, 0xFDFCFBFBu, 0xFFFEFEFDu,
	0x221C1500u, 0x322E2B27u, 0x3D3B3835u, 0x46444240u, 0x4E4C4A48u, 0x55545250u, 0x5C5A5957u, 0x62605F5Du,
	0x67666563u, 0x6D6B6A69u, 0x72706F6Eu, 0x76757473u, 0x7B7A7877u, 0x7F7E7D7Cu, 0x83828180u, 0x87868584u,
	0x8B8A8988u, 0x8F8E8D8Cu, 0x92919090u, 0x96959493u, 0x99989797u, 0x9C9C9B9Au, 0xA09F9E9Du, 0xA3A2A1A0u,
	0xA6A5A4A4u, 0xA9A8A7A7u, 0xACABAAAAu, 0xAFAEADADu, 0xB2B1B0AFu, 0xB4B4B3B2u, 0xB7B6B6B5u, 0xBAB9B8B8u,
	0xBCBCBBBAu, 0xBFBEBEBDu, 0xC2C1C0C0u, 0xC4C3C3C2u, 0xC7C6C5C5u, 0xC9C8C8C7u, 0xCBCBCACAu, 0xCECDCDCCu,
	0xD0CFCFCEu, 0xD2D2D1D1u, 0xD5D4D4D3u, 0xD7D6D6D5u, 0xD9D9D8D7u, 0xDBDBDADAu, 0xDDDDDCDCu, 0xE0DFDFDEu,
	0xE2E1E1E0u, 0xE4E3E3E2u, 0xE6E5E5E4u, 0xE8E7E7E6u, 0xEAE9E9E8u, 0xECEBEBEAu, 0xEEEDEDECu, 0xF0EFEFEEu,
	0xF2F1F1F0u, 0xF4F3F3F2u, 0xF6F5F5F4u, 0xF8F7F7F6u, 0xF9F9F9F8u, 0xFBFBFAFAu, 0xFDFDFCFCu, 0xFFFFFEFEu,
);

fn cp_px(x: i32, y: i32) -> u32 {
	return u32(clamp(y, 0, i32(EFB_H) - 1)) * EFB_W + u32(clamp(x, 0, i32(EFB_W) - 1));
}

//sw_efb_dec
fn cp_dec(fmt: u32, v: u32) -> vec4<u32> {
	if (fmt == 1u) {
		let c = (vec4<u32>(v >> 18u, v >> 12u, v >> 6u, v) & vec4<u32>(63u));
		return (c << vec4<u32>(2u)) | (c >> vec4<u32>(4u));
	}
	if (fmt == 2u) {
		let r = (v >> 11u) & 31u;
		let g = (v >> 5u) & 63u;
		let b = v & 31u;
		return vec4<u32>((r << 3u) | (r >> 2u), (g << 2u) | (g >> 4u), (b << 3u) | (b >> 2u), 255u);
	}
	return vec4<u32>((v >> 16u) & 255u, (v >> 8u) & 255u, v & 255u, 255u);
}

fn cp_zc(z: u32) -> vec4<u32> {
	return vec4<u32>((z >> 16u) & 255u, (z >> 8u) & 255u, z & 255u, 255u);
}

fn cp_src(x: i32, y: i32) -> vec4<u32> {
	return cp_dec(prm_w(CP_FMT), fb[cp_px(x, y)]);
}

//one source pixel through the vertical filter (z : z as color)
fn cp_filt(x: i32, y: i32) -> vec4<u32> {
	if (prm_w(CP_Z) != 0u) {
		return cp_zc(fb[EFB_PIX + cp_px(x, y)]);
	}
	var yp = y - 1;
	var yn = y + 1;
	if (prm_w(CP_CT) != 0u && yp < bitcast<i32>(prm_w(CP_Y0))) {
		yp = bitcast<i32>(prm_w(CP_Y0));
	}
	if (prm_w(CP_CB) != 0u && yn > bitcast<i32>(prm_w(CP_Y1))) {
		yn = bitcast<i32>(prm_w(CP_Y1));
	}
	let p = cp_src(x, yp);
	let c = cp_src(x, y);
	let n = cp_src(x, yn);
	let v = min(((p * prm_w(CP_WP) + c * prm_w(CP_WC) + n * prm_w(CP_WN)) >> vec4<u32>(6u)) & vec4<u32>(511u), vec4<u32>(255u));
	return vec4<u32>(v.xyz, c.w);
}

//sw_rgb_yuv
fn cp_yuv(c: vec4<u32>) -> vec3<u32> {
	let r = i32(c.x);
	let g = i32(c.y);
	let b = i32(c.z);
	return vec3<u32>(u32((66 * r + 129 * g + 25 * b + 4224) >> 8u) & 255u, u32((112 * b - 38 * r - 74 * g + 32896) >> 8u) & 255u,
	                 u32((112 * r - 94 * g - 18 * b + 32896) >> 8u) & 255u);
}

fn cp_g(t: u32, v: u32) -> u32 {
	let i = t * 64u + (v >> 2u);
	return (cp_gam[i] >> ((v & 3u) * 8u)) & 255u;
}
fn cp_gamma(c: vec4<u32>) -> vec4<u32> {
	let gm = prm_w(CP_GAM);
	if (gm == 0u) {
		return c;
	}
	return vec4<u32>(cp_g(gm - 1u, c.x), cp_g(gm - 1u, c.y), cp_g(gm - 1u, c.z), c.w);
}

//y0 u y1 v of the pixel pair at column x (even) , efb line y
fn cp_pair(x: u32, y: i32) -> vec4<u32> {
	let x0 = bitcast<i32>(prm_w(CP_X0)) + i32(x);
	let l = cp_yuv(cp_gamma(cp_filt(x0 - select(0, 1, x != 0u), y)));
	let a = cp_yuv(cp_gamma(cp_filt(x0, y)));
	let b = cp_yuv(cp_gamma(cp_filt(x0 + 1, y)));
	return vec4<u32>(a.x, (l.y + 2u * a.y + b.y) >> 2u, b.x, (l.z + 2u * a.z + b.z) >> 2u);
}

@compute @workgroup_size(64)
fn copy_xfb(@builtin(global_invocation_id) g: vec3<u32>) {
	let np = prm_w(CP_PW) >> 1u;
	if (g.x >= np || g.y >= prm_w(CP_N)) {
		return;
	}
	let h = prm_w(CP_H);
	let t = (prm_w(CP_R0) + g.y) * prm_w(CP_S);
	let y0 = bitcast<i32>(prm_w(CP_Y0));
	let f = t & 255u;
	var o = cp_pair(g.x * 2u, y0 + i32(min(t >> 8u, h - 1u)));
	if (f != 0u) {
		let n = cp_pair(g.x * 2u, y0 + i32(min((t >> 8u) + 1u, h - 1u)));
		o = (o * (256u - f) + n * f + vec4<u32>(128u)) >> vec4<u32>(8u);
	}
	outb[g.y * np + g.x] = o.x | (o.y << 8u) | (o.z << 16u) | (o.w << 24u);
}

//a color pixel as a texture stores it : filter , gamma , y in r (z : as is)
fn cp_tc(x: i32, y: i32) -> vec4<u32> {
	var c = cp_filt(x, y);
	if (prm_w(CP_Z) != 0u) {
		return c;
	}
	c = cp_gamma(c);
	if (prm_w(CP_INT) != 0u) {
		c.x = cp_yuv(c).x;
	}
	return c;
}

//output pixel (ox , oy) of a texture copy
fn cp_tpx(ox: u32, oy: u32) -> vec4<u32> {
	let x0 = bitcast<i32>(prm_w(CP_X0));
	let y0 = bitcast<i32>(prm_w(CP_Y0));
	if (prm_w(CP_HALF) == 0u) {
		return cp_tc(x0 + i32(ox), y0 + i32(oy));
	}
	let x = x0 + i32(ox) * 2;
	let y = y0 + i32(oy) * 2;
	if (prm_w(CP_Z) != 0u) {
		let z = (fb[EFB_PIX + cp_px(x, y)] + fb[EFB_PIX + cp_px(x + 1, y)] + fb[EFB_PIX + cp_px(x, y + 1)] + fb[EFB_PIX + cp_px(x + 1, y + 1)] + 2u) >> 2u;
		return cp_zc(z);
	}
	return (cp_tc(x, y) + cp_tc(x + 1, y) + cp_tc(x, y + 1) + cp_tc(x + 1, y + 1)) >> vec4<u32>(2u);
}

var<private> cp_blk: array<u32, 16>;
fn cp_put(i: u32, v: u32) {
	cp_blk[i >> 2u] |= (v & 255u) << ((i & 3u) * 8u);
}

@compute @workgroup_size(64)
fn copy_tex(@builtin(global_invocation_id) g: vec3<u32>) {
	let nbx = prm_w(CP_NBX);
	if (g.x >= nbx || g.y >= prm_w(CP_N)) {
		return;
	}
	let tf = prm_w(CP_TF);
	let bw = prm_w(CP_BW);
	let bh = prm_w(CP_BH);
	let by = prm_w(CP_R0) + g.y;
	let nw = prm_w(CP_BSZ) >> 2u;
	for (var k = 0u; k < 16u; k++) {
		cp_blk[k] = 0u;
	}
	for (var py = 0u; py < bh; py++) {
		for (var px = 0u; px < bw; px++) {
			let c = cp_tpx(g.x * bw + px, by * bh + py);
			let x = c.x;
			let i = py * bw + px;
			switch (tf) {
				case 0u: {
					cp_put(i >> 1u, (x >> 4u) << select(4u, 0u, (i & 1u) != 0u));
				}
				case 1u: {
					cp_put(i, x);
				}
				case 2u: {
					cp_put(i, (c.w & 0xF0u) | (x >> 4u));
				}
				case 7u: {
					cp_put(i, c.w);
				}
				case 8u: {
					cp_put(i, c.x);
				}
				case 9u: {
					cp_put(i, c.y);
				}
				case 10u: {
					cp_put(i, c.z);
				}
				case 6u: {
					cp_put(i * 2u, c.w);
					cp_put(i * 2u + 1u, c.x);
					cp_put(32u + i * 2u, c.y);
					cp_put(32u + i * 2u + 1u, c.z);
				}
				default: {
					var v: u32;
					if (tf == 3u) {
						v = (c.w << 8u) | x;
					} else if (tf == 4u) {
						v = ((c.x >> 3u) << 11u) | ((c.y >> 2u) << 5u) | (c.z >> 3u);
					} else if (tf == 5u) {
						if (c.w >= 0xE0u) {
							v = 0x8000u | ((c.x >> 3u) << 10u) | ((c.y >> 3u) << 5u) | (c.z >> 3u);
						} else {
							v = ((c.w >> 5u) << 12u) | ((c.x >> 4u) << 8u) | ((c.y >> 4u) << 4u) | (c.z >> 4u);
						}
					} else if (tf == 11u) {
						v = (c.x << 8u) | c.y;
					} else {
						v = (c.y << 8u) | c.z;
					}
					cp_put(i * 2u, v >> 8u);
					cp_put(i * 2u + 1u, v);
				}
			}
		}
	}
	let o = (g.y * nbx + g.x) * nw;
	for (var k = 0u; k < nw; k++) {
		outb[o + k] = cp_blk[k];
	}
}

@compute @workgroup_size(16, 16)
fn copy_clear(@builtin(global_invocation_id) g: vec3<u32>) {
	let x = prm_w(CP_X0) + g.x;
	let y = prm_w(CP_Y0) + g.y;
	if (x > prm_w(CP_X1) || y > prm_w(CP_Y1)) {
		return;
	}
	let i = y * EFB_W + x;
	let wm = prm_w(CP_WM);
	fb[i] = (fb[i] & ~wm) | (prm_w(CP_CV) & wm);
	if (prm_w(CP_ZW) != 0u) {
		fb[EFB_PIX + i] = prm_w(CP_ZV);
	}
}
