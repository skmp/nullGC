//prints the result block and exits, linux ppc32 oracle builds only
#include "test.h"

extern t_result_block t_result;

static long sys3(long nr, long a, long b, long c)
{
	register long r0 __asm__("r0") = nr;
	register long r3 __asm__("r3") = a;
	register long r4 __asm__("r4") = b;
	register long r5 __asm__("r5") = c;
	__asm__ volatile("sc" : "+r"(r0), "+r"(r3), "+r"(r4), "+r"(r5) : : "memory", "cr0", "r6", "r7", "r8", "r9", "r10", "r11", "r12", "ctr");
	return r3;
}

static void put_s(const char* s)
{
	int n = 0;
	while (s[n])
		n++;
	sys3(4, 1, (long)s, n);
}

static void put_x(unsigned int v)
{
	char b[11];
	b[0] = '0';
	b[1] = 'x';
	for (int i = 0; i < 8; i++)
		b[2 + i] = "0123456789ABCDEF"[(v >> (28 - i * 4)) & 15];
	b[10] = 0;
	put_s(b);
}

static void put_u(unsigned int v)
{
	char b[12];
	int i = 11;
	b[i] = 0;
	do
	{
		b[--i] = '0' + v % 10;
		v /= 10;
	}
	while (v);
	put_s(b + i);
}

void t_report(void)
{
	t_result_block* r = &t_result;
	unsigned int n = r->failed < T_LOG_MAX ? r->failed : T_LOG_MAX;

	put_s("total ");
	put_u(r->total);
	put_s(" passed ");
	put_u(r->passed);
	put_s(" failed ");
	put_u(r->failed);
	put_s(" first ");
	put_u(r->first_failed);
	put_s("\n");
	for (unsigned int i = 0; i < n; i++)
	{
		put_s("  fail id ");
		put_u(r->log[i][0]);
		put_s(" got ");
		put_x(r->log[i][1]);
		put_s(" want ");
		put_x(r->log[i][2]);
		put_s("\n");
	}
	sys3(1, (r->magic == T_MAGIC && r->failed == 0) ? 0 : 1, 0, 0);
	for (;;)
		;
}
