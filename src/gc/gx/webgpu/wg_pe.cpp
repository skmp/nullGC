//webgpu raster + pe module (wgsl/raster.wgsl , wgsl/pe.wgsl) : per state aux words for the pe wgsl , the fog
//state of setup/'s gx_fog_setup (shared , so both renderers decode the regs once , the same way) :
//  0 type , 1 flags (bit 0 ortho , 1 range , 2 a's sign) , 2 a mantissa , 3 a exponent , 4-5 c (s64 lo hi) ,
//  6 bmag , 7 bsh , 8 range center , 9-18 range k[10] , 19 color (r << 16 | g << 8 | b)
//blend / z / masks are decoded from the bp words in the wgsl (pe_setup)
#include "wg.h"

void wg_pe_state(const gx_snap* st, u32* aux)
{
	gx_fog f;
	gx_fog_setup(&f, st);
	aux[0] = f.type;
	aux[1] = (f.ortho ? 1 : 0) | (f.range ? 2 : 0) | f.as << 2;
	aux[2] = f.am;
	aux[3] = f.ae;
	aux[4] = (u32)(u64)f.c;
	aux[5] = (u32)((u64)f.c >> 32);
	aux[6] = (u32)f.bmag;
	aux[7] = f.bsh;
	aux[8] = (u32)f.center;
	for (u32 i = 0; i < 10; i++)
		aux[9 + i] = f.k[i];
	aux[19] = (u32)f.clr[0] << 16 | (u32)f.clr[1] << 8 | (u32)f.clr[2];
}
