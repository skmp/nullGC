//webgpu raster + pe module (wgsl/raster.wgsl , wgsl/pe.wgsl) : per state aux words for the pe wgsl , the fog
//state of setup/fog.h's gx_fog_setup (shared , so both renderers decode the regs once , the same way) :
//  0 type , 1 flags (bit 0 ortho , 1 range , 2 a's sign , 3 c's) , 2 a mantissa , 3 exponent , 4 c mantissa , 5 exponent ,
//  6 b , 7 bsh , 8 range center , 9-19 range k[11] , 20 color (r << 16 | g << 8 | b)
//blend / z / masks are decoded from the bp words in the wgsl (pe_setup)
#include "wg.h"
#include "gc/gx/setup/fog.h"

void wg_pe_state(const gx_snap* st, u32* aux)
{
	gx_fog f;
	gx_fog_setup(&f, st);
	aux[0] = f.type;
	aux[1] = (f.ortho ? 1 : 0) | (f.range ? 2 : 0) | f.as << 2 | f.cs << 3;
	aux[2] = f.am;
	aux[3] = (u32)f.ae;
	aux[4] = f.cm;
	aux[5] = (u32)f.ce;
	aux[6] = f.b;
	aux[7] = f.bsh;
	aux[8] = (u32)f.center;
	for (u32 i = 0; i < 11; i++)
		aux[9 + i] = f.k[i];
	aux[20] = (u32)f.clr[0] << 16 | (u32)f.clr[1] << 8 | (u32)f.clr[2];
}
