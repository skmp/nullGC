//wii monitor : loaded once from the homebrew channel (wiiload) , then driven over tcp (wiimon.py)
//w addr len data / r addr len / x run / q quit to the loader . the host does everything else
//ios is only used for the network , polled , no interrupts

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef int s32;

#define PORT 4300
#define REG32(a) (*(volatile u32*)(a))
#define UNC(p) ((void*)((u32)(p) | 0x40000000))
#define PHYS(p) ((u32)(p) & 0x3FFFFFFF)
#define LOW_SIZE 0x4000
#define CHUNK 0x2000

extern u32 mon_exc[8];
u32 mon_call(u32* regs, u32 msr, u32 dec);
void mon_cpu_reset();
void mon_handler();

u32 low_save[LOW_SIZE / 4];
//ios buffers live in mem2 : sub word stores to mem1 from outside the cache (ios' copies of odd sized / unaligned
//network data , our uncached byte stores) corrupt the word around them
#define ipc_mem ((u8*)0x90080000)
#define in_mem ((u8*)0x90080040)
#define out_mem ((u8*)0x90080080)
#define vec_mem ((u8*)0x900800C0)
#define net_mem ((u8*)0x90080100)
static s32 ip_fd;

void* memcpy(void* d, const void* s, unsigned long n)
{
	u8* a = d;
	const u8* b = s;
	while (n--)
		*a++ = *b++;
	return d;
}
void* memset(void* d, int v, unsigned long n)
{
	u8* a = d;
	while (n--)
		*a++ = (u8)v;
	return d;
}

static u32 tb()
{
	u32 v;
	asm volatile("mftb %0" : "=r"(v));
	return v;
}
static void delay_ms(u32 ms)
{
	u32 t = tb();
	while (tb() - t < ms * 60750)
		;
}
static void code_sync(u32 a, u32 n)
{
	u32 e = a + n;
	for (a &= ~31u; a < e; a += 32)
		asm volatile("dcbst 0,%0 ; sync ; icbi 0,%0" : : "r"(a));
	asm volatile("sync ; isync");
}

//log on the tv : rows of hex words , 640x480 progressive xfb , 3x5 digits x4
#define XFB 0x01400000
static u32 log_row;
static void con_init()
{
	volatile u32* p = (volatile u32*)(0xC0000000 + XFB);
	for (u32 i = 0; i < 640 * 480 / 2; i++)
		p[i] = 0x10801080;
	REG32(0xCC00201C) = 0x10000000 | (XFB >> 5);
	REG32(0xCC002024) = 0x10000000 | (XFB >> 5);
	REG32(0xCC00200C) = 0x00060030;
	REG32(0xCC002010) = 0x00060030;
	*(volatile u16*)0xCC002048 = 0x2828;
	*(volatile u16*)0xCC002000 = 0x1E0C;
}
static void con_log(u32 n, u32 a, u32 b, u32 c, u32 d)
{
	static const u16 font[] = { 0x7B6F, 0x2C97, 0x73E7, 0x73CF, 0x5BC9, 0x79CF, 0x79EF, 0x7249, 0x7BEF, 0x7BCF, 0x7BED,
	                            0x6BAE, 0x7927, 0x6B6E, 0x79A7, 0x79A4 };
	u32 w[4] = { a, b, c, d };
	u32 y0 = 24 + (log_row++ % 18) * 24;
	volatile u32* p = (volatile u32*)(0xC0000000 + XFB);
	for (u32 y = y0; y < y0 + 48 && y < 480; y++)
		for (u32 x = 0; x < 320; x++)
			p[y * 320 + x] = 0x10801080;
	for (u32 i = 0; i < n * 8; i++)
	{
		u32 f = font[(w[i / 8] >> (28 - (i & 7) * 4)) & 15];
		u32 x0 = 16 + (i + i / 8) * 8;
		for (u32 y = 0; y < 20; y++)
			for (u32 x = 0; x < 6; x++)
				if (f >> (14 - (y / 4 * 3 + x / 2)) & 1)
					p[(y0 + y) * 320 + x0 + x] = 0xEB80EB80;
	}
}
void mon_crash()
{
	con_log(4, 0xDEAD0000 | mon_exc[0], mon_exc[2], mon_exc[4], mon_exc[5]);
	con_log(4, 0xDEAD0001, mon_exc[3], mon_exc[6], mon_exc[7]);
	for (;;)
		;
}

//to ram and out of the cache , for buffers ios reads or writes
static void flush(const void* p, u32 n)
{
	for (u32 a = (u32)p & ~31u; a < (u32)p + n; a += 32)
		asm volatile("dcbf 0,%0" : : "r"(a));
	asm volatile("sync");
}

//one blocking ipc round : ppcmsg + x1 , y2 (taken) , y1 + armmsg (done) , x2 (relaunch)
//ppcctrl : x1 1 , y2 2 , y1 4 , x2 8 , the irq enables stay 0
static u32 ipc_log = 1;
static s32 ipc(u32 cmd, u32 fd, u32 a0, u32 a1, u32 a2, u32 a3, u32 a4)
{
	volatile u32* q = UNC(ipc_mem);
	q[0] = cmd;
	q[1] = 0;
	q[2] = fd;
	q[3] = a0;
	q[4] = a1;
	q[5] = a2;
	q[6] = a3;
	q[7] = a4;
	asm volatile("sync");
	REG32(0xCD000000) = PHYS(ipc_mem);
	REG32(0xCD000004) = 1;
	for (;;)
	{
		u32 c = REG32(0xCD000004);
		if (c & 2)
			REG32(0xCD000004) = 2;
		if (c & 4)
		{
			u32 r = REG32(0xCD000008);
			REG32(0xCD000004) = 4;
			REG32(0xCD000004) = 8;
			if (r == PHYS(ipc_mem))
				break;
		}
	}
	asm volatile("sync");
	if (ipc_log)
		con_log(4, (cmd << 28) | (fd & 0xFFFF), a0, q[1], REG32(0xC0000000 | PHYS(out_mem)));
	return (s32)q[1];
}
static s32 ios_open(const char* name)
{
	char* p = (char*)in_mem;
	u32 i = 0;
	do
		p[i] = name[i];
	while (name[i++]);
	flush(in_mem, 0x40);
	return ipc(1, 0, PHYS(in_mem), 0, 0, 0, 0);
}
static s32 ios_ioctl(s32 fd, u32 n, u32 in_len, u32 out_len)
{
	return ipc(6, (u32)fd, n, in_len ? PHYS(in_mem) : 0, in_len, out_len ? PHYS(out_mem) : 0, out_len);
}

static s32 so_recv(s32 s, u32 n)
{
	volatile u32* in = UNC(in_mem);
	volatile u32* v = UNC(vec_mem);
	flush(net_mem, n);
	in[0] = (u32)s;
	in[1] = 0;
	v[0] = PHYS(in_mem);
	v[1] = 8;
	v[2] = PHYS(net_mem);
	v[3] = n;
	v[4] = 0;
	v[5] = 0;
	return ipc(7, (u32)ip_fd, 12, 1, 2, PHYS(vec_mem), 0);
}
static s32 so_send(s32 s, u32 n)
{
	volatile u32* in = UNC(in_mem);
	volatile u32* v = UNC(vec_mem);
	for (u32 i = 0; i < 10; i++)
		in[i] = 0;
	in[0] = (u32)s;
	v[0] = PHYS(net_mem);
	v[1] = n;
	v[2] = PHYS(in_mem);
	v[3] = 40;
	return ipc(7, (u32)ip_fd, 13, 2, 0, PHYS(vec_mem), 0);
}

//words when both sides are aligned (mmio , uncached)
static void copyw(void* d, const void* s, u32 n)
{
	if (!(((u32)d | (u32)s) & 3))
	{
		volatile u32* a = d;
		const volatile u32* b = s;
		for (; n >= 4; n -= 4)
			*a++ = *b++;
		d = (void*)a;
		s = (const void*)b;
	}
	volatile u8* a = d;
	const volatile u8* b = s;
	while (n--)
		*a++ = *b++;
}
static s32 get(s32 s, void* p, u32 n)
{
	u8* d = p;
	while (n)
	{
		s32 r = so_recv(s, n > CHUNK ? CHUNK : n);
		if (r <= 0)
			return -1;
		copyw(d, net_mem, (u32)r);
		d += r;
		n -= (u32)r;
	}
	return 0;
}
static s32 put(s32 s, const void* p, u32 n)
{
	const u8* d = p;
	while (n)
	{
		u32 c = n > CHUNK ? CHUNK : n;
		copyw(net_mem, d, c);
		flush(net_mem, c);
		s32 r = so_send(s, c);
		if (r <= 0)
			return -1;
		d += r;
		n -= (u32)r;
	}
	return 0;
}

static void vectors()
{
	static const u16 vec[] = { 0x100, 0x200, 0x300, 0x400, 0x500, 0x600, 0x700, 0x800, 0x900, 0xC00, 0xD00, 0xF00,
	                           0x1300, 0x1400, 0x1700 };
	for (u32 i = 0; i < sizeof(vec) / sizeof(vec[0]); i++)
	{
		volatile u32* p = (volatile u32*)(0x80000000 + vec[i]);
		p[0] = 0x38800000 | vec[i];
		p[1] = 0x48000002 | PHYS(mon_handler);
		code_sync((u32)p, 8);
	}
}
//a decrementer exception left pending (it ran out w/ ee off) is taken and dropped here
static void drain_dec()
{
	volatile u32* p = (volatile u32*)0x80000900;
	u32 a = p[0];
	p[0] = 0x4C000064;
	code_sync((u32)p, 4);
	asm volatile("mtdec %0 ; isync ; mtmsr %1 ; isync ; nop ; nop ; mtmsr %2 ; isync" : : "r"(0x7FFFFFFF), "r"(0xB032),
	                                                                                      "r"(0x3032));
	p[0] = a;
	code_sync((u32)p, 4);
}
static void quiet()
{
	REG32(0xCC003004) = 0;
	REG32(0xCD000034) = 0;
	mon_cpu_reset();
	vectors();
}

//x : addr , r3-r6 , msr or bits , decrementer ticks (a hang w/ ee on ends w/ vector 0x900)
//reply : mon_exc (status , r3 , srr0 , srr1 , dar , dsisr , lr , r1) , time base ticks
static s32 run(s32 s)
{
	u32 a[7], r[9];
	if (get(s, a, sizeof(a)))
		return -1;
	for (u32 i = 0; i < 8; i++)
		mon_exc[i] = 0;
	drain_dec();
	u32 t = tb();
	mon_call(a, 0x3032 | a[5], a[6]);
	r[8] = tb() - t;
	quiet();
	for (u32 i = 0; i < 8; i++)
		r[i] = mon_exc[i];
	return put(s, r, sizeof(r));
}

//1 : quit
static u32 serve(s32 s)
{
	u32 h[3];
	for (;;)
	{
		if (get(s, h, 4))
			return 0;
		switch (h[0])
		{
		case 'w':
			if (get(s, h + 1, 8) || get(s, (void*)h[1], h[2]))
				return 0;
			if ((h[1] >> 28) == 8 || (h[1] >> 28) == 9)
				code_sync(h[1], h[2]);
			h[0] = 'W';
			if (put(s, h, 4))
				return 0;
			break;
		case 'r':
			if (get(s, h + 1, 8) || put(s, (void*)h[1], h[2]))
				return 0;
			break;
		case 'x':
			if (run(s))
				return 0;
			break;
		case 'q':
			return 1;
		default:
			return 0;
		}
	}
}

static s32 net_up()
{
	volatile u32* out = UNC(out_mem);
	volatile u32* v = UNC(vec_mem);
	s32 fd = ios_open("/dev/net/ncd/manage");
	if (fd >= 0)
	{
		v[0] = PHYS(out_mem);
		v[1] = 0x20;
		ipc(7, (u32)fd, 7, 0, 1, PHYS(vec_mem), 0);
		ipc(2, (u32)fd, 0, 0, 0, 0, 0);
	}
	fd = ios_open("/dev/net/kd/request");
	if (fd >= 0)
	{
		for (u32 i = 0; i < 20; i++)
		{
			s32 r = ios_ioctl(fd, 6, 0, 0x20);
			if (r >= 0 && (s32)out[0] != -29)
				break;
			delay_ms(200);
		}
		ipc(2, (u32)fd, 0, 0, 0, 0, 0);
	}
	ip_fd = ios_open("/dev/net/ip/top");
	if (ip_fd < 0)
		return -1;
	ios_ioctl(ip_fd, 31, 0, 0);
	for (u32 i = 0; i < 150; i++)
	{
		if (ios_ioctl(ip_fd, 16, 0, 0))
			return 0;
		delay_ms(200);
	}
	return -1;
}

static u32 listen_loop()
{
	volatile u32* in = UNC(in_mem);
	volatile u32* out = UNC(out_mem);
	in[0] = 2;
	in[1] = 1;
	in[2] = 0;
	s32 l = ios_ioctl(ip_fd, 15, 12, 0);
	u32 q = 0;
	if (l < 0)
		return 0;
	for (u32 i = 0; i < 9; i++)
		in[i] = 0;
	in[0] = (u32)l;
	in[1] = 1;
	in[2] = 0x08020000 | PORT;
	s32 r = ios_ioctl(ip_fd, 2, 36, 0);
	in[0] = (u32)l;
	in[1] = 1;
	if (r >= 0 && ios_ioctl(ip_fd, 10, 8, 0) >= 0)
		for (u32 bad = 0; !q && bad < 20;)
		{
			in[0] = (u32)l;
			out[0] = 0x08020000;
			out[1] = 0;
			s32 s = ios_ioctl(ip_fd, 1, 4, 8);
			if (s < 0)
			{
				bad++;
				delay_ms(200);
				continue;
			}
			bad = 0;
			ipc_log = 0;
			q = serve(s);
			in[0] = (u32)s;
			ios_ioctl(ip_fd, 3, 4, 0);
			ipc_log = 1;
		}
	in[0] = (u32)l;
	ios_ioctl(ip_fd, 3, 4, 0);
	return q;
}

#ifdef MON_SELFTEST
//everything but ios , run in nullgc : a return , an illegal op , a hang
static u32 st_ret(u32 a, u32 b, u32 c, u32 d)
{
	return a + b * 2 + c * 3 + d * 4;
}
static void st_ill()
{
	asm volatile(".long 0");
}
static void st_hang()
{
	for (;;)
		asm volatile("nop");
}
static void selftest()
{
	u32 f[] = { (u32)st_ret, (u32)st_ill, (u32)st_hang, (u32)st_ret };
	for (u32 i = 0; i < 4; i++)
	{
		u32 a[5] = { f[i], 1, 2, 3, 4 };
		drain_dec();
		mon_call(a, 0xB032, 60750);
		quiet();
		con_log(4, i, mon_exc[0], mon_exc[1], mon_exc[2]);
	}
	con_log(4, 0x01234567, 0x89ABCDEF, REG32(0x80001804), REG32(0x80001808));
	for (;;)
		;
}
#endif

void mon_main()
{
	copyw(low_save, (void*)0x80000000, LOW_SIZE);
	//used through the uncached mirror from here
	memset(ipc_mem, 0, 0x100 + CHUNK);
	flush(ipc_mem, 0x100 + CHUNK);
	quiet();
	con_init();
	con_log(4, 0x11111111, low_save[0x1804 / 4], low_save[0x1808 / 4], low_save[0x3140 / 4]);
#ifdef MON_SELFTEST
	selftest();
#endif
	u32 q = 0;
	while (!q)
	{
		s32 r = net_up();
		con_log(2, 0x22222222, (u32)r, 0, 0);
		if (!r)
			q = listen_loop();
		if (ip_fd >= 0)
			ipc(2, (u32)ip_fd, 0, 0, 0, 0, 0);
		if (!q)
			delay_ms(2000);
	}
	con_log(2, 0x33333333, q, 0, 0);
	//mem1 low (the loader's stub) back
	copyw((void*)0x80000000, low_save, LOW_SIZE);
	code_sync(0x80000000, LOW_SIZE);
}
