#include "exi_dev.h"

//memory card slots (ch0 dev0 , ch1 dev0) : no card in phase 3 , the slot kind is EXI_DEV_NONE
//(reads 0 , EXT clear) , a card device plugs in here later : kind EXI_DEV_MEMCARD +
//exi_set_attached(ch , true) , its image outside the context like the sram
//until then the ops are an unattached card : nothing answers

static void mc_select(u32 ch, u32 dev)
{
}

static void mc_deselect(u32 ch, u32 dev)
{
}

static void mc_xfer(u32 ch, u32 dev, u8* buf, u32 len, u32 mode)
{
	if (mode != EXI_WRITE)
		memset(buf, 0, len);
}

const exi_dev_ops exi_memcard_ops = { mc_select, mc_deselect, mc_xfer };
