#include "exi_dev.h"
#include "gc/gc_context.h"

//ad16 , a 32 bit register on the debug port , development hardware writes trace values to it
//after select the first byte is a command , the bytes after it its data (msb first) :
//  0x00 id : reads return the id , 0xA0 write the register , 0xA2 read the register

#define AD16_ID 0x04120000

#define exi (gc_ctx()->exi)

static exi_ad16_state& st(u32 ch)
{
	return exi.ad16[ch == 2];
}

static void ad16_select(u32 ch, u32 dev)
{
	exi_ad16_state& a = st(ch);
	a.have_cmd = 0;
	a.widx = 0;
	a.ridx = 0;
}

static void ad16_deselect(u32 ch, u32 dev)
{
	st(ch).have_cmd = 0;
}

static u8 rd(exi_ad16_state& a)
{
	if (!a.have_cmd || a.ridx >= 4)
		return 0;
	u32 sh = (3 - a.ridx++) * 8;
	if (a.cmd == 0x00)
		return (u8)(AD16_ID >> sh);
	if (a.cmd == 0xA2)
		return (u8)(a.reg >> sh);
	return 0;
}

static void wr(exi_ad16_state& a, u8 v)
{
	if (!a.have_cmd)
	{
		a.have_cmd = 1;
		a.cmd = v;
		return;
	}
	if (a.cmd == 0xA0 && a.widx < 4)
	{
		u32 sh = (3 - a.widx++) * 8;
		a.reg = (a.reg & ~(0xFFu << sh)) | ((u32)v << sh);
	}
}

static void ad16_xfer(u32 ch, u32 dev, u8* buf, u32 len, u32 mode)
{
	exi_ad16_state& a = st(ch);
	for (u32 i = 0; i < len; i++)
	{
		u8 o = buf[i];
		if (mode != EXI_WRITE)
			buf[i] = rd(a);
		if (mode != EXI_READ)
			wr(a, o);
	}
}

const exi_dev_ops exi_ad16_ops = { ad16_select, ad16_deselect, ad16_xfer };
