#include "mmio.h"

const char* const mmio_blk_name[MMIO_BLK_CNT] = {
	"cp", "pe", "vi", "pi", "mi", "dsp", "di", "si", "exi", "ai", "gp", "unmapped"
};

bool mmio_trace;

//one bit per block , direction , offset (blocks are <= 4k , unmapped uses off&0xFFFF>>4)
static u8 mmio_seen[MMIO_BLK_CNT][2][0x1000 / 8];

void mmio_unknown(u32 blk, u32 off, u32 sz, bool wr, u32 v)
{
	if (blk >= MMIO_BLK_CNT)
		blk = MMIO_NONE;
	u32 i = (blk == MMIO_NONE ? off >> 4 : off) & 0xFFF;
	u8* s = &mmio_seen[blk][wr][i >> 3];
	if (*s & (1 << (i & 7)))
		return;
	*s |= 1 << (i & 7);
	if (wr)
		printf("%s: unknown write%u 0x%03X = 0x%X\n", mmio_blk_name[blk], sz * 8, off, v);
	else
		printf("%s: unknown read%u 0x%03X\n", mmio_blk_name[blk], sz * 8, off);
}
