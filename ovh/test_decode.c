//checks gekko_decode() against a linear mask/key scan of gekko_ops.inc
//cc -std=c99 -O2 -Wall -I src/gc/gekko ovh/test_decode.c && ./a.out [fuzz count]
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

typedef uint16_t u16;
typedef uint32_t u32;

#include "gekko_decode.inc"

struct op_entry
{
	const char* name;
	u32 mask;
	u32 key;
};

static const struct op_entry op_list[GOP_COUNT] = {
#define GEKKO_OP(n, d, p, m, k) { d, m, k },
#include "gekko_ops.inc"
#undef GEKKO_OP
};

static u32 rng_state = 0x6e756c6c;
static u32 rng(void)
{
	//xorshift32
	u32 x = rng_state;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	rng_state = x;
	return x;
}

static int fails;

static u32 scan(u32 op)
{
	u32 hit = GOP_INVALID;
	for (u32 i = 0; i < GOP_COUNT; i++)
	{
		if ((op & op_list[i].mask) == op_list[i].key)
		{
			if (hit != GOP_INVALID && fails++ < 10)
				printf("0x%08x matches %s and %s\n", op, op_list[hit].name, op_list[i].name);
			hit = i;
		}
	}
	return hit;
}

static void check(u32 op)
{
	u32 a = gekko_decode(op);
	u32 b = scan(op);
	if (a != b && fails++ < 10)
		printf("0x%08x: decode %s, scan %s\n", op, a < GOP_COUNT ? op_list[a].name : "invalid", b < GOP_COUNT ? op_list[b].name : "invalid");
}

int main(int argc, char** argv)
{
	u32 n = argc > 1 ? (u32)strtoul(argv[1], 0, 0) : 16000000;

	if (GOP_COUNT != 222)
	{
		printf("expected 222 ops, got %d\n", GOP_COUNT);
		fails++;
	}
	for (u32 i = 0; i < GOP_COUNT; i++)
	{
		if (gekko_decode(op_list[i].key) != i && fails++ < 10)
			printf("key of %s does not decode to itself\n", op_list[i].name);
		check(op_list[i].key);
		check(op_list[i].key | ~op_list[i].mask);
	}

	//sync's l field is don't care (lwsync , sdl2's spinlock)
	if (gekko_decode(0x7c2004ac) != GOP_sync || gekko_decode(0x7c4004ac) != GOP_sync)
	{
		printf("lwsync does not decode to sync\n");
		fails++;
	}

	//random words, valid encodings with random fields, and those with one bit flipped
	for (u32 i = 0; i < n; i++)
	{
		u32 r = rng();
		u32 sel = i % 3;
		if (sel)
		{
			const struct op_entry* e = &op_list[rng() % GOP_COUNT];
			r = e->key | (r & ~e->mask);
			if (sel == 2)
				r ^= 1u << (rng() & 31);
		}
		check(r);
	}

	printf("test_decode: %d ops, %u fuzzed, %d failures\n", GOP_COUNT, n, fails);
	return fails ? 1 : 0;
}
