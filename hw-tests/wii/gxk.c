//gx probe kernel : gp reset , fifo , a command stream from ram through the gather pipe , draw done wait , efb readback
//freestanding , the same image runs under the wii monitor and nullgc (emu.py)

typedef unsigned short u16;
typedef unsigned int u32;

#define R16(a) (*(volatile u16*)(a))
#define R32(a) (*(volatile u32*)(a))
#define FIFO 0x00500000
#define FIFO_SIZE 0x40000

struct req
{
	//1 : gp reset first , 2 : keep the fifo as it is , 4 : 20 ms between the stream and the wait ,
	//8 : no readback , rect[] is nrect steps on the pe isr (pe.py)
	//16 : wii only , hollywood gfx reset (HW_RESETS bits 12 13) before the gp reset , if ahbprot lets the ppc write it
	u32 flags;
	u32 src, bytes;//stream , 32 byte multiple
	u32 nrect;
	u32 rect[8][6];//x y w h z(1) dst : words , 32 bits a pixel
	//out
	u32 done;//1 : draw done came , 2 : the pipe blocked (fifo didn't drain) , 3 : gfx reset done , no draw done
	u32 cp_sr, dist, token, isr;
};

static u32 tb()
{
	u32 v;
	asm volatile("mftb %0" : "=r"(v));
	return v;
}
static void us(u32 n)
{
	u32 t = tb();
	while (tb() - t < n * 61)
		;
}
static void cp32(u32 o, u32 v)
{
	R16(0xCC000000 + o) = (u16)v;
	R16(0xCC000002 + o) = (u16)(v >> 16);
}
static u32 dist()
{
	return R16(0xCC000030) | (u32)R16(0xCC000032) << 16;
}

u32 gxk(struct req* q) __attribute__((section(".init")));
u32 gxk(struct req* q)
{
	q->done = 0;
	if (q->flags & 16)
	{
		//only with full access (HW_AHBPROT bit 31) and a sane read : a 0 written back would reset the whole system
		u32 r = R32(0xCD800194);
		if ((R32(0xCD800064) & 0x80000000) && (r & 0x3001) == 0x3001)
		{
			R32(0xCD800194) = r & ~0x3000;
			us(50);
			R32(0xCD800194) = r;
			us(50);
			q->done = 3;
		}
	}
	if (q->flags & 1)
	{
		R16(0xCC000002) = 0;
		R32(0xCC003018) = 1;
		us(50);
		R32(0xCC003018) = 0;
		us(50);
	}
	if (!(q->flags & 2))
	{
		R16(0xCC000002) = 0;
		R32(0xCC00300C) = FIFO;
		R32(0xCC003010) = FIFO + FIFO_SIZE - 4;
		R32(0xCC003014) = FIFO;
		cp32(0x20, FIFO);
		cp32(0x24, FIFO + FIFO_SIZE - 4);
		cp32(0x28, FIFO_SIZE - 0x4000);
		cp32(0x2C, FIFO_SIZE / 2);
		cp32(0x30, 0);
		cp32(0x34, FIFO);
		cp32(0x38, FIFO);
		cp32(0x3C, 0);
		asm volatile("sync");
		R16(0xCC000004) = 3;
		R16(0xCC000002) = 0x11;
	}
	//acked + enabled : the status bits read 0 on hw , the pi lines show them (pi masks the interrupts)
	R16(0xCC00100A) = 0xF;
	const u32* p = (const u32*)q->src;
	for (u32 n = 0; n < q->bytes; n += 32)
	{
		//never let the cpu block on a full fifo : a stuck gp would hang the bus
		u32 t = tb();
		while (dist() > FIFO_SIZE - 0x2000)
			if (tb() - t > 60750000)
			{
				q->done = 2;
				goto out;
			}
		for (u32 i = 0; i < 8; i++)
			R32(0xCC008000) = *p++;
	}
	asm volatile("sync");
	if (q->flags & 4)
		us(20000);
	for (u32 t = tb(); tb() - t < 60750000;)
		if (R32(0xCC003000) & 0x400)
		{
			q->done = 1;
			break;
		}
out:
	q->cp_sr = R16(0xCC000000);
	q->dist = dist();
	q->token = R16(0xCC00100E);
	q->isr = R16(0xCC00100A);
	if (q->flags & 8)
	{
		//a step : bit 31 only read , bit 30 or the value to what is read , else write it
		//-> isr << 16 | pi intsr (low half) after it
		u32* s = &q->rect[0][0];
		for (u32 i = 0; i < q->nrect; i++)
		{
			u32 v = s[i];
			if (!(v >> 31))
				R16(0xCC00100A) = (u16)(v >> 30 ? v | R16(0xCC00100A) : v);
			s[i] = (u32)R16(0xCC00100A) << 16 | (R32(0xCC003000) & 0xFFFF);
		}
		R16(0xCC00100A) = 0xF;
	}
	else if (q->done == 1)
		for (u32 r = 0; r < q->nrect; r++)
		{
			const u32* c = q->rect[r];
			volatile u32* d = (volatile u32*)c[5];
			for (u32 y = 0; y < c[3]; y++)
				for (u32 x = 0; x < c[2]; x++)
					*d++ = R32((c[4] ? 0xC8400000 : 0xC8000000) + ((c[1] + y) << 12) + ((c[0] + x) << 2));
		}
	return q->done;
}
