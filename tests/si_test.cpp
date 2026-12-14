//si : pad command replies (lengths/format , analog modes , origin) , COMCSR transfers (timing , errors ,
//TCINT) , polling (in buffers , RDST , field/line timing , out buffer copy) , --input inline scripts
#include "unit.h"
#include "gc/gc.h"
#include "gc/gc_config.h"
#include "gc/gc_context.h"
#include "gc/sched.h"
#include "gc/si/si.h"
#include "gc/pi/pi.h"
#include "gc/host/pad_in.h"
#include "gc/mem/mem.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d : %s\n",__FILE__,__LINE__,#c); } } while(0)

#define SI 0xCC006400
#define SIR(o) ReadMem32(SI + (o))
#define SIW(o, v) WriteMem32(SI + (o), v)

//runs the scheduler up to cycle c
static void run_to(u64 c)
{
	while (sched_next <= c)
	{
		if (sched_next > sched_cyc)
			sched_cyc = sched_next;
		sched_run_due();
	}
	sched_cyc = c;
}

static void set_pad(u32 p, u16 b, u8 sx, u8 sy, u8 cx, u8 cy, u8 l, u8 r)
{
	pad_state s = { b, sx, sy, cx, cy, l, r };
	pad_set(p, &s);
}

static void t_replies()
{
	gc_reset(0x80003100);
	u8 in[SI_IO_SIZE];
	u8 c[3] = { SI_CMD_ID, 0, 0 };
	CHECK(si_dev_xfer(0, c, 1, in) == SI_LEN_ID);
	CHECK(in[0] == 0x09 && in[1] == 0 && in[2] == 0);
	//only port 1 has a pad (--pads 1)
	CHECK(si_dev_xfer(1, c, 1, in) == -1);
	CHECK(si_dev_xfer(3, c, 1, in) == -1);
	c[0] = 0x13;
	CHECK(si_dev_xfer(0, c, 1, in) == -1);

	set_pad(0, PAD_A | PAD_START | PAD_LEFT | PAD_Z, 0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC);
	c[0] = SI_CMD_STATUS;
	c[1] = 3;
	CHECK(si_dev_xfer(0, c, 1, in) == -1);
	CHECK(si_dev_xfer(0, c, 3, in) == SI_LEN_STATUS);
	//get origin pending after reset
	CHECK(in[0] == (0x20 | 0x10 | 0x01) && in[1] == (0x80 | 0x10 | 0x01));
	CHECK(in[2] == 0x12 && in[3] == 0x34 && in[4] == 0x56 && in[5] == 0x78 && in[6] == 0x9A && in[7] == 0xBC);
	u8 o[1] = { SI_CMD_ORIGIN };
	CHECK(si_dev_xfer(0, o, 1, in) == SI_LEN_ORIGIN);
	CHECK(in[0] == 0 && in[1] == 0x80 && in[2] == 0x80 && in[5] == 0x80 && in[6] == 0 && in[9] == 0);
	CHECK(si_dev_xfer(0, c, 3, in) == SI_LEN_STATUS && in[0] == 0x11);
	//analog modes
	static const u8 want[5][4] = {
		{ 0x56, 0x78, 0x9B, 0x00 },
		{ 0x57, 0x9A, 0xBC, 0x00 },
		{ 0x57, 0x9B, 0x00, 0x00 },
		{ 0x56, 0x78, 0x9A, 0xBC },
		{ 0x56, 0x78, 0x00, 0x00 },
	};
	for (u32 m = 0; m < 8; m++)
	{
		c[1] = (u8)m;
		CHECK(si_dev_xfer(0, c, 3, in) == SI_LEN_STATUS);
		const u8* w = want[m < 5 ? m : 0];
		CHECK(in[4] == w[0] && in[5] == w[1] && in[6] == w[2] && in[7] == w[3]);
	}
	//reset command : id reply , origin wanted again , recalibrate clears it
	c[0] = SI_CMD_RESET;
	CHECK(si_dev_xfer(0, c, 1, in) == SI_LEN_ID && in[0] == 0x09);
	c[0] = SI_CMD_STATUS;
	CHECK(si_dev_xfer(0, c, 3, in) == SI_LEN_STATUS && (in[0] & 0x20));
	c[0] = SI_CMD_RECAL;
	CHECK(si_dev_xfer(0, c, 3, in) == SI_LEN_ORIGIN);
	c[0] = SI_CMD_STATUS;
	CHECK(si_dev_xfer(0, c, 3, in) == SI_LEN_STATUS && !(in[0] & 0x20));
	set_pad(0, 0, 0x80, 0x80, 0x80, 0x80, 0, 0);
}

static void t_regs()
{
	gc_reset(0x80003100);
	CHECK(SIR(SI_EXILK) == SI_EXILK_RESET);
	SIW(SI_EXILK, 0xFFFFFFFF);
	CHECK(SIR(SI_EXILK) == SI_EXILK_RESET);
	SIW(SI_EXILK, 0);
	CHECK(SIR(SI_EXILK) == 0);
	CHECK(SIR(SI_COMCSR) == 0 && SIR(SI_SR) == 0 && SIR(SI_POLL) == 0);
	SIW(SI_POLL, 0xFFFFFFFF);
	CHECK(SIR(SI_POLL) == SI_POLL_MASK);
	SIW(SI_POLL, 0);
	//io buffer , be bytes , narrow accesses
	SIW(SI_IO, 0x11223344);
	SIW(SI_IO + 0x7C, 0xAABBCCDD);
	CHECK(SIR(SI_IO) == 0x11223344 && SIR(SI_IO + 0x7C) == 0xAABBCCDD);
	CHECK(ReadMem8(SI + SI_IO + 1) == 0x22 && ReadMem16(SI + SI_IO + 2) == 0x3344);
	WriteMem8(SI + SI_IO + 3, 0x55);
	CHECK(SIR(SI_IO) == 0x11223355);
	//out buffer : 24 bits , WRST until SISR WR copies it
	SIW(SI_OUTBUF + SI_CH_STRIDE * 2, 0xFF400300);
	CHECK(SIR(SI_OUTBUF + SI_CH_STRIDE * 2) == 0x400300);
	CHECK(SIR(SI_SR) == (SI_SR_WRST << SI_SR_SH(2)));
	//public layout (yagcd , sdk / homebrew headers) : WRST = byte bit 4 , RDST = byte bit 5
	CHECK(SIR(SI_SR) == 0x00001000);
	CHECK(gc_ctx()->si.ch[2].cmd == 0);
	SIW(SI_SR, SI_SR_WR);
	CHECK(SIR(SI_SR) == 0 && gc_ctx()->si.ch[2].cmd == 0x400300);
}

//starts a COMCSR transfer of the bytes in io[0..]
static void xfer(u32 ch, u32 olen, u32 ilen, u32 extra)
{
	SIW(SI_COMCSR, ((olen & 0x7F) << 16) | ((ilen & 0x7F) << 8) | (ch << 1) | SI_CSR_TSTART | extra);
}

static void t_xfer()
{
	gc_reset(0x80003100);
	WriteMem32(0xCC003004, PI_INT_SI);
	//id on channel 0 : 1 byte out , 3 in , 4 us a bit + a stop bit each way
	SIW(SI_IO, 0x00000000);
	u64 t0 = sched_now();
	xfer(0, 1, 3, SI_CSR_TCINTMSK);
	u64 done = t0 + (u64)(1 * 8 + 1 + 3 * 8 + 1) * SI_BIT_CYC;
	CHECK(SIR(SI_COMCSR) & SI_CSR_TSTART);
	run_to(done - 1);
	CHECK((SIR(SI_COMCSR) & (SI_CSR_TSTART | SI_CSR_TCINT)) == SI_CSR_TSTART);
	CHECK(!(pi_irq_active() & PI_INT_SI));
	run_to(done);
	u32 cs = SIR(SI_COMCSR);
	CHECK((cs & (SI_CSR_TSTART | SI_CSR_TCINT | SI_CSR_COMERR)) == SI_CSR_TCINT);
	CHECK((SIR(SI_IO) >> 8) == SI_ID_PAD);
	CHECK(pi_irq_active() & PI_INT_SI);
	//ack (write 1) lowers the line , mask alone too
	SIW(SI_COMCSR, SI_CSR_TCINT | SI_CSR_TCINTMSK);
	CHECK(!(SIR(SI_COMCSR) & SI_CSR_TCINT) && !(pi_irq_active() & PI_INT_SI));

	//no device on channel 2 : NOREP , COMERR , timeout
	SIW(SI_IO, 0x00000000);
	t0 = sched_now();
	xfer(2, 1, 3, 0);
	run_to(t0 + 9 * SI_BIT_CYC + SI_NOREP_CYC);
	cs = SIR(SI_COMCSR);
	CHECK((cs & (SI_CSR_TSTART | SI_CSR_TCINT | SI_CSR_COMERR)) == (SI_CSR_TCINT | SI_CSR_COMERR));
	CHECK(SIR(SI_SR) == (SI_SR_NOREP << SI_SR_SH(2)));
	//tcint w/o its mask : no line
	CHECK(!(pi_irq_active() & PI_INT_SI));
	SIW(SI_SR, SI_SR_NOREP << SI_SR_SH(2));
	CHECK(SIR(SI_SR) == 0);

	//reply longer / shorter than the in length
	SIW(SI_COMCSR, SI_CSR_TCINT);
	SIW(SI_IO, 0x00000000);
	xfer(0, 1, 2, 0);
	run_to(sched_now() + 100000);
	CHECK((SIR(SI_COMCSR) & SI_CSR_COMERR) && SIR(SI_SR) == SI_SR_OVRUN << 24);
	CHECK(SIR(SI_IO) == 0x09000000);
	SIW(SI_SR, 0xFFFFFFFF);
	SIW(SI_IO, 0x00000000);
	xfer(0, 1, 5, 0);
	run_to(sched_now() + 100000);
	CHECK((SIR(SI_COMCSR) & SI_CSR_COMERR) && SIR(SI_SR) == SI_SR_UNRUN << 24);
	SIW(SI_SR, 0xFFFFFFFF);
	//status via COMCSR (lengths 0 = 128 not used) , origin then status : 10 and 8 bytes
	SIW(SI_IO, 0x41000000);
	xfer(0, 1, 10, 0);
	run_to(sched_now() + 400000);
	CHECK(!(SIR(SI_COMCSR) & SI_CSR_COMERR));
	CHECK(SIR(SI_IO) == 0x00808080 && SIR(SI_IO + 4) == 0x80800000 && (SIR(SI_IO + 8) >> 16) == 0);
	SIW(SI_IO, 0x40030000);
	xfer(0, 3, 8, 0);
	run_to(sched_now() + 400000);
	CHECK(!(SIR(SI_COMCSR) & SI_CSR_COMERR));
	CHECK(SIR(SI_IO) == 0x00808080 && SIR(SI_IO + 4) == 0x80800000);
	WriteMem32(0xCC003004, 0);
}

//runs to the next vi field start (the si hook)
static void next_field(si_state* s)
{
	u32 f = s->field;
	u64 lim = sched_now() + 40000000;
	while (s->field == f && sched_cyc < lim)
		run_to(sched_next > sched_cyc ? sched_next : sched_cyc);
}

static void t_poll()
{
	gc_reset(0x80003100);
	si_state* s = &gc_ctx()->si;
	gc_cfg.pads = 2;
	set_pad(0, PAD_B | PAD_R, 1, 2, 3, 4, 5, 6);
	set_pad(1, PAD_Y, 0x80, 0x80, 0x80, 0x80, 0, 0);
	//lines from the vi : ntsc at reset , 429 samples a half line -> 1716 at 27 mhz -> 30888 cycles
	next_field(s);
	CHECK(s->field == 1 && s->field_start == sched_now());
	CHECK(s->line_cyc == vi_line_cycles() && s->line_cyc == 30888);
	const u64 L = s->line_cyc;

	//ch0 , ch1 , ch2 polled (ch2 no pad) , 3 polls 10 lines apart
	SIW(SI_OUTBUF, 0x400300);
	SIW(SI_OUTBUF + SI_CH_STRIDE, 0x400300);
	SIW(SI_OUTBUF + SI_CH_STRIDE * 2, 0x400300);
	SIW(SI_SR, SI_SR_WR);
	SIW(SI_POLL, (10 << 16) | (3 << 8) | SI_POLL_EN(0) | SI_POLL_EN(1) | SI_POLL_EN(2));
	SIW(SI_COMCSR, SI_CSR_RDSTINTMSK);
	WriteMem32(0xCC003004, PI_INT_SI);
	CHECK(SIR(SI_SR) == 0);
	//takes effect at the next field
	run_to(sched_now() + 20 * L);
	CHECK(SIR(SI_SR) == 0);
	next_field(s);
	u64 fs = s->field_start;
	u32 rd = (SI_SR_RDST << 24) | (SI_SR_RDST << 16);
	CHECK(SIR(SI_SR) == (rd | (SI_SR_NOREP << 8)));
	CHECK(SIR(SI_COMCSR) & SI_CSR_RDSTINT);
	CHECK(pi_irq_active() & PI_INT_SI);
	//in buffers : get origin bit , buttons , sticks / c stick / triggers (mode 3)
	CHECK(SIR(SI_INBUFL) == 0x03040506);
	CHECK(SIR(SI_INBUFH) == 0x22A00102);
	CHECK(SIR(SI_SR) == ((SI_SR_RDST << 16) | (SI_SR_NOREP << 8)));
	CHECK(pi_irq_active() & PI_INT_SI);
	CHECK(SIR(SI_INBUFH + SI_CH_STRIDE) == 0x28808080 && SIR(SI_INBUFL + SI_CH_STRIDE) == 0x80800000);
	CHECK(!(SIR(SI_COMCSR) & SI_CSR_RDSTINT) && !(pi_irq_active() & PI_INT_SI));
	//no pad : errstat + errlatch , the latch goes on read
	CHECK(SIR(SI_INBUFH + SI_CH_STRIDE * 2) == (SI_IN_ERRSTAT | SI_IN_ERRLATCH));
	CHECK(SIR(SI_INBUFH + SI_CH_STRIDE * 2) == SI_IN_ERRSTAT);
	SIW(SI_SR, 0xFFFFFFFF);
	//next polls at +10 , +20 lines , none at +30
	run_to(fs + 10 * L - 1);
	CHECK(SIR(SI_SR) == 0);
	run_to(fs + 10 * L);
	CHECK(SIR(SI_SR) == (rd | (SI_SR_NOREP << 8)));
	SIR(SI_INBUFH);
	SIR(SI_INBUFH + SI_CH_STRIDE);
	SIW(SI_SR, 0xFFFFFFFF);
	run_to(fs + 20 * L);
	CHECK(SIR(SI_SR) == (rd | (SI_SR_NOREP << 8)));
	SIR(SI_INBUFH);
	SIR(SI_INBUFH + SI_CH_STRIDE);
	SIW(SI_SR, 0xFFFFFFFF);
	run_to(fs + 40 * L);
	CHECK(SIR(SI_SR) == 0);

	//vbcpy : the new command waits for the field start , ch0 analog mode 0 now
	SIW(SI_POLL, (10 << 16) | (1 << 8) | SI_POLL_EN(0) | SI_POLL_VBCPY(0));
	SIW(SI_OUTBUF, 0x400000);
	CHECK(SIR(SI_SR) == SI_SR_WRST << 24);
	run_to(fs + 100 * L);
	CHECK(SIR(SI_SR) == SI_SR_WRST << 24);
	next_field(s);
	CHECK(SIR(SI_SR) == SI_SR_RDST << 24 && SIR(SI_SR) == 0x20000000);
	CHECK(SIR(SI_INBUFL) == 0x03040000);
	SIW(SI_POLL, 0);
	SIW(SI_COMCSR, 0);
	WriteMem32(0xCC003004, 0);
	gc_cfg.pads = 1;
	set_pad(0, 0, 0x80, 0x80, 0x80, 0x80, 0, 0);
	set_pad(1, 0, 0x80, 0x80, 0x80, 0x80, 0, 0);
}

static void t_script()
{
	CHECK(!pad_script_load("inline:0 p1 a+bogus"));
	pad_in_term();
	CHECK(pad_in_init());
	CHECK(pad_script_load("inline:0 p2 a+start 1 2 3 4 5 6/# c/0 x+left/999999 b"));
	pad_in_reset();
	gc_cfg.pads = 2;
	pad_state p;
	pad_get(1, &p);
	CHECK(p.buttons == (PAD_A | PAD_START) && p.stick_x == 1 && p.cstick_y == 4 && p.trig_r == 6);
	pad_get(0, &p);
	CHECK(p.buttons == (PAD_X | PAD_LEFT) && p.stick_x == 0x80 && p.trig_l == 0);
	//scripted ports ignore the frontend
	set_pad(0, PAD_B, 0x80, 0x80, 0x80, 0x80, 0, 0);
	pad_get(0, &p);
	CHECK(p.buttons == (PAD_X | PAD_LEFT));
	gc_cfg.pads = 1;
	pad_in_term();
	CHECK(pad_in_init());
	pad_in_reset();
}

static int si_tests()
{
	fails = 0;
	t_replies();
	t_regs();
	t_xfer();
	t_poll();
	t_script();
	gc_reset(0x80003100);
	return fails;
}
UNIT_TEST(si, si_tests);
