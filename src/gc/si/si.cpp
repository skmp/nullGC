#include "si.h"
#include "gc/gc_context.h"
#include "gc/mmio.h"
#include "gc/sched.h"
#include "gc/pi/pi.h"
#include "gc/vi/vi.h"
#include "gc/host/pad_in.h"

#define si (gc_ctx()->si)

//the si polls in step w/ the vi : poll k (0..Y-1) of a field is X*k lines after the field start ,
//out buffers w/ VBCPY are copied there too (the vi field hook) , lines as long as the vi makes them

//standard controller

static void si_pad_status(u32 ch, u32 mode, u8* r)
{
	pad_state s;
	pad_get(ch, &s);
	//b0 : get origin , start y x b a , b1 : 1 (use origin) l r z up down right left
	r[0] = (u8)((si.ch[ch].need_origin ? 0x20 : 0) | ((s.buttons >> 8) & 0x1F));
	r[1] = (u8)(0x80 | (s.buttons & 0x7F));
	r[2] = s.stick_x;
	r[3] = s.stick_y;
	//analog mode : which of c stick , triggers , analog a/b get full bytes , the rest nibbles
	//(there are no analog a/b buttons , they read 0)
	switch (mode)
	{
	case 1:
		r[4] = (u8)((s.cstick_x & 0xF0) | (s.cstick_y >> 4));
		r[5] = s.trig_l;
		r[6] = s.trig_r;
		r[7] = 0;
		break;
	case 2:
		r[4] = (u8)((s.cstick_x & 0xF0) | (s.cstick_y >> 4));
		r[5] = (u8)((s.trig_l & 0xF0) | (s.trig_r >> 4));
		r[6] = 0;
		r[7] = 0;
		break;
	case 3:
		r[4] = s.cstick_x;
		r[5] = s.cstick_y;
		r[6] = s.trig_l;
		r[7] = s.trig_r;
		break;
	case 4:
		r[4] = s.cstick_x;
		r[5] = s.cstick_y;
		r[6] = 0;
		r[7] = 0;
		break;
	default:
		r[4] = s.cstick_x;
		r[5] = s.cstick_y;
		r[6] = (u8)((s.trig_l & 0xF0) | (s.trig_r >> 4));
		r[7] = 0;
		break;
	}
}

s32 si_dev_xfer(u32 ch, const u8* out, u32 olen, u8* in)
{
	if (ch >= 4 || !pad_connected(ch) || olen == 0)
		return -1;
	switch (out[0])
	{
	case SI_CMD_RESET:
		si.ch[ch].need_origin = 1;
		//fallthrough
	case SI_CMD_ID:
		in[0] = (u8)(SI_ID_PAD >> 16);
		in[1] = (u8)(SI_ID_PAD >> 8);
		in[2] = (u8)SI_ID_PAD;
		return SI_LEN_ID;

	case SI_CMD_STATUS:
		//40 mode motor
		if (olen < 3)
			return -1;
		si_pad_status(ch, out[1] & 7, in);
		return SI_LEN_STATUS;

	case SI_CMD_ORIGIN:
	case SI_CMD_RECAL:
		//the neutral position : buttons , sticks centered , triggers / analog a b released
		si.ch[ch].need_origin = 0;
		in[0] = 0;
		in[1] = 0x80;
		for (u32 i = 2; i < 6; i++)
			in[i] = 0x80;
		for (u32 i = 6; i < 10; i++)
			in[i] = 0;
		return SI_LEN_ORIGIN;
	}
	return -1;
}

//interrupt line

static bool si_rdst()
{
	return (si.sr & (SI_SR_RDST * 0x01010101)) != 0;
}

static void si_irq()
{
	bool tc = (si.comcsr & SI_CSR_TCINT) && (si.comcsr & SI_CSR_TCINTMSK);
	bool rd = si_rdst() && (si.comcsr & SI_CSR_RDSTINTMSK);
	pi_irq_set(PI_INT_SI, tc || rd);
}

//polling

static void si_poll_chan(u32 n)
{
	si_chan* c = &si.ch[n];
	u8 out[3] = { (u8)(c->cmd >> 16), (u8)(c->cmd >> 8), (u8)c->cmd };
	u8 in[SI_IO_SIZE];
	memset(in, 0, 8);
	s32 r = si_dev_xfer(n, out, 3, in);
	if (r < 0)
	{
		c->inh |= SI_IN_ERRSTAT | SI_IN_ERRLATCH;
		si.sr |= SI_SR_NOREP << SI_SR_SH(n);
		return;
	}
	c->inh = (c->inh & SI_IN_ERRLATCH) | (((u32)in[0] << 24) & 0x3F000000) | ((u32)in[1] << 16) | ((u32)in[2] << 8) | in[3];
	c->inl = ((u32)in[4] << 24) | ((u32)in[5] << 16) | ((u32)in[6] << 8) | in[7];
	si.sr |= SI_SR_RDST << SI_SR_SH(n);
}

static void si_poll_ev(u32 param, u32 late)
{
	si.poll_ev = 0;
	for (u32 n = 0; n < 4; n++)
	{
		if (si.poll & SI_POLL_EN(n))
			si_poll_chan(n);
	}
	si_irq();
	si.poll_k++;
	u32 x = SI_POLL_X(si.poll);
	if (si.poll_k < SI_POLL_Y(si.poll))
		si.poll_ev = sched_add(si.field_start + (u64)si.poll_k * (x ? x : 1) * si.line_cyc, si_poll_ev, 0);
}

static void si_copy_out(u32 n)
{
	si.ch[n].cmd = si.ch[n].out;
	si.sr &= ~(SI_SR_WRST << SI_SR_SH(n));
}

//vi field start (vi_set_field_hook) : vblank copy , the polls of this field
static void si_vi_field(u32 vfield)
{
	si.field++;
	si.field_start = sched_now();
	si.line_cyc = vi_line_cycles();
	if (si.line_cyc == 0)
		si.line_cyc = SI_IDLE_LINE_CYC;
	for (u32 n = 0; n < 4; n++)
	{
		if ((si.poll & SI_POLL_VBCPY(n)) && (si.sr & (SI_SR_WRST << SI_SR_SH(n))))
			si_copy_out(n);
	}
	sched_cancel(si.poll_ev);
	si.poll_ev = 0;
	si.poll_k = 0;
	if ((si.poll & 0xF0) && SI_POLL_Y(si.poll))
		si.poll_ev = sched_add(si.field_start, si_poll_ev, 0);
}

//COMCSR transfers : out bytes from the io buffer , the reply goes back to its start

static void si_xfer_done(u32 param, u32 late)
{
	u32 n = SI_CSR_CHAN(si.comcsr);
	si.xfer_ev = 0;
	si.comcsr &= ~SI_CSR_TSTART;
	si.comcsr |= SI_CSR_TCINT;
	if (si.xfer_sr)
	{
		si.comcsr |= SI_CSR_COMERR;
		si.sr |= si.xfer_sr << SI_SR_SH(n);
	}
	si_irq();
}

static void si_xfer_start()
{
	u32 n = SI_CSR_CHAN(si.comcsr);
	u32 olen = SI_CSR_OUTLEN(si.comcsr);
	u32 ilen = SI_CSR_INLEN(si.comcsr);
	if (olen == 0)
		olen = SI_IO_SIZE;
	if (ilen == 0)
		ilen = SI_IO_SIZE;
	si.comcsr |= SI_CSR_TSTART;
	si.comcsr &= ~SI_CSR_COMERR;

	u8 out[SI_IO_SIZE], in[SI_IO_SIZE];
	memcpy(out, si.io, olen);
	s32 r = si_dev_xfer(n, out, olen, in);
	u64 cyc = (u64)(olen * 8 + 1) * SI_BIT_CYC;
	if (r < 0)
	{
		si.xfer_sr = SI_SR_NOREP;
		cyc += SI_NOREP_CYC;
	}
	else
	{
		si.xfer_sr = (u32)r < ilen ? SI_SR_UNRUN : (u32)r > ilen ? SI_SR_OVRUN
		                                                         : 0;
		memcpy(si.io, in, (u32)r < ilen ? (u32)r : ilen);
		cyc += (u64)(r * 8 + 1) * SI_BIT_CYC;
	}
	si.xfer_ev = sched_in(cyc, si_xfer_done, 0);
}

//registers

static u32 si_io_rd(u32 off)
{
	const u8* p = &si.io[off - SI_IO];
	return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3];
}

//no side effects (narrow write merges)
static u32 si_peek(u32 off)
{
	if (off < SI_POLL)
	{
		si_chan* c = &si.ch[off / SI_CH_STRIDE];
		switch (off % SI_CH_STRIDE)
		{
		case SI_OUTBUF:
			return c->out;
		case SI_INBUFH:
			return c->inh;
		default:
			return c->inl;
		}
	}
	if (off > 0xFF)
		return 0;
	if (off >= SI_IO)
		return si_io_rd(off);
	switch (off)
	{
	case SI_POLL:
		return si.poll;
	case SI_COMCSR:
		return si.comcsr | (si_rdst() ? SI_CSR_RDSTINT : 0);
	case SI_SR:
		return si.sr;
	case SI_EXILK:
		return si.exilk;
	}
	return 0;
}

static u32 si_r32(u32 off)
{
	if (off < SI_POLL && off % SI_CH_STRIDE == SI_INBUFH)
	{
		//reading the high half acks the poll data and the error latch
		u32 n = off / SI_CH_STRIDE;
		u32 v = si.ch[n].inh;
		si.ch[n].inh &= ~SI_IN_ERRLATCH;
		si.sr &= ~(SI_SR_RDST << SI_SR_SH(n));
		si_irq();
		return v;
	}
	if ((off > SI_EXILK && off < SI_IO) || off > 0xFC)
		mmio_unknown(MMIO_SI, off, 4, false, 0);
	return si_peek(off);
}

static void si_w32(u32 off, u32 v)
{
	if (off < SI_POLL)
	{
		u32 n = off / SI_CH_STRIDE;
		if (off % SI_CH_STRIDE == SI_OUTBUF)
		{
			si.ch[n].out = v & 0xFFFFFF;
			si.sr |= SI_SR_WRST << SI_SR_SH(n);
		}
		//in buffers are read only
		return;
	}
	if (off >= SI_IO && off <= 0xFC)
	{
		u8* p = &si.io[off - SI_IO];
		p[0] = (u8)(v >> 24);
		p[1] = (u8)(v >> 16);
		p[2] = (u8)(v >> 8);
		p[3] = (u8)v;
		return;
	}
	switch (off)
	{
	case SI_POLL:
		//takes effect at the next field
		si.poll = v & SI_POLL_MASK;
		return;
	case SI_COMCSR:
		if (v & SI_CSR_TCINT)
			si.comcsr &= ~SI_CSR_TCINT;
		si.comcsr = (si.comcsr & ~SI_CSR_RW) | (v & SI_CSR_RW);
		if ((v & SI_CSR_TSTART) && !(si.comcsr & SI_CSR_TSTART))
			si_xfer_start();
		si_irq();
		return;
	case SI_SR:
		si.sr &= ~(v & (SI_SR_ERR * 0x01010101));
		if (v & SI_SR_WR)
		{
			for (u32 n = 0; n < 4; n++)
			{
				if (si.sr & (SI_SR_WRST << SI_SR_SH(n)))
					si_copy_out(n);
			}
		}
		return;
	case SI_EXILK:
		si.exilk = v & SI_EXILK_RESET;
		return;
	}
	mmio_unknown(MMIO_SI, off, 4, true, v);
}

u32 si_read(u32 off, u32 sz)
{
	return mmio_rd32(off, sz, si_r32);
}

void si_write(u32 off, u32 v, u32 sz)
{
	mmio_wr32(off, v, sz, si_peek, si_w32);
}

bool si_init()
{
	return true;
}

void si_reset()
{
	si.exilk = SI_EXILK_RESET;
	//pads were just plugged in : they want the origin read
	for (u32 n = 0; n < 4; n++)
		si.ch[n].need_origin = 1;
	si.line_cyc = SI_IDLE_LINE_CYC;
	vi_set_field_hook(si_vi_field);
	pi_irq_lower(PI_INT_SI);
}

void si_term()
{
	vi_set_field_hook(0);
}
