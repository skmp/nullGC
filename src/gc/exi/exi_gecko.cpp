#include "exi_dev.h"

//usb gecko in slot b (ch1 dev0) , --usbgecko , a usb serial bridge homebrew uses as a console
//every command is one 16 bit read/write immediate transfer , the top nibble picks it ,
//the reply comes back in the same 16 bits :
//  0x9000 identify : replies 0x0470
//  0xA000 receive a byte : bit 11 set = a byte came , it is in the low 8 bits
//  0xB0n0 send byte n (bits 4-11) : bit 10 set = accepted
//  0xC000 can send : bit 10 set = room in the tx fifo
//  0xD000 can receive : bit 10 set = rx data waiting
//tx goes to the console (stdout) , rx is always empty , tx is always ready

#define GECKO_ID 0x0470
#define GECKO_OK 0x0400

static void gecko_select(u32 ch, u32 dev)
{
}

static void gecko_deselect(u32 ch, u32 dev)
{
}

static void gecko_xfer(u32 ch, u32 dev, u8* buf, u32 len, u32 mode)
{
	u32 cmd = mode == EXI_READ ? 0 : (buf[0] << 8) | (len > 1 ? buf[1] : 0);
	u32 r = 0;
	switch (cmd >> 12)
	{
	case 0x9:
		r = GECKO_ID;
		break;
	case 0xB:
		exi_con_out((u8)(cmd >> 4));
		r = GECKO_OK;
		break;
	case 0xC:
		r = GECKO_OK;
		break;
	}
	if (mode == EXI_WRITE)
		return;
	memset(buf, 0, len);
	buf[0] = (u8)(r >> 8);
	if (len > 1)
		buf[1] = (u8)r;
}

const exi_dev_ops exi_gecko_ops = { gecko_select, gecko_deselect, gecko_xfer };
