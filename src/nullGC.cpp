// nullGC.cpp : Defines the entry point for the console application.
//
#include "types.h"
#include "gc/gc.h"
#include "gc/mem/mem.h"
#ifdef NGC_FRONTEND_SDL
#include "frontend/sdl/sdl_frontend.h"
#endif

//hw-tests result block , see hw-tests/test.h
#define T_RESULT	0x80002000
#define T_MAGIC		0x4E474354
#define T_LOG_MAX	64

static void usage()
{
	printf("usage: nullGC [--headless] [--max-cycles N] [--test] [--known-fail id,id,..] [--halt-on-invalid] file.dol\n");
	printf("  --test        stop on 'b .' , print the hw-tests result block , exit 0 pass / 1 fail / 2 no result\n");
	printf("  --known-fail  with --test , these failing check ids (and only these) still count as a pass\n");
	printf("  --halt-on-invalid  log + stop on an invalid/unimplemented opcode instead of a program exception (--test does this)\n");
}

static bool in_list(u32* list, u32 cnt, u32 v)
{
	for (u32 i = 0; i < cnt; i++)
		if (list[i] == v)
			return true;
	return false;
}

//reads the result block the test dol left in ram
static int test_result(u32* known, u32 known_cnt)
{
	if (ReadMem32(T_RESULT + 0x00) != T_MAGIC)
	{
		printf("test: no result block at 0x%08X\n", T_RESULT);
		return 2;
	}

	u32 total = ReadMem32(T_RESULT + 0x04);
	u32 passed = ReadMem32(T_RESULT + 0x08);
	u32 failed = ReadMem32(T_RESULT + 0x0C);
	u32 first = ReadMem32(T_RESULT + 0x10);
	printf("test: total %u passed %u failed %u first failed %u\n", total, passed, failed, first);

	u32 logged = failed < T_LOG_MAX ? failed : T_LOG_MAX;
	bool unexpected = failed > T_LOG_MAX;
	u32 known_hit = 0;
	for (u32 i = 0; i < logged; i++)
	{
		u32 e = T_RESULT + 0x20 + i * 12;
		u32 id = ReadMem32(e);
		bool k = in_list(known, known_cnt, id);
		printf("  fail id %u: got 0x%08X want 0x%08X%s\n", id, ReadMem32(e + 4), ReadMem32(e + 8), k ? " (known)" : "");
		if (k)
			known_hit++;
		else
			unexpected = true;
	}

	if (failed == 0 && known_cnt == 0)
	{
		printf("test: PASS\n");
		return 0;
	}
	if (!unexpected && known_hit == known_cnt)
	{
		printf("test: PASS (only the %u known failures)\n", known_cnt);
		return 0;
	}
	if (!unexpected)
		printf("test: FAIL , some known failures now pass , update --known-fail\n");
	else
		printf("test: FAIL\n");
	return 1;
}

int main(int argc, char* argv[])
{
	bool headless = false;
	bool test = false;
	bool halt_invalid = false;
	u64 max_cycles = 0;
	u32 known[64];
	u32 known_cnt = 0;
	const char* file = 0;

#ifndef NGC_FRONTEND_SDL
	headless = true;
#endif

	for (int i = 1; i < argc; i++)
	{
		if (strcmp(argv[i], "--headless") == 0)
			headless = true;
		else if (strcmp(argv[i], "--test") == 0)
			test = true;
		else if (strcmp(argv[i], "--halt-on-invalid") == 0)
			halt_invalid = true;
		else if (strcmp(argv[i], "--max-cycles") == 0 && i + 1 < argc)
			max_cycles = strtoull(argv[++i], 0, 0);
		else if (strcmp(argv[i], "--known-fail") == 0 && i + 1 < argc)
		{
			char* p = argv[++i];
			while (*p && known_cnt < 64)
			{
				char* s = p;
				u32 id = (u32)strtoul(p, &p, 0);
				if (p == s)
					break;
				if (!in_list(known, known_cnt, id))
					known[known_cnt++] = id;
				while (*p == ',')
					p++;
			}
		}
		else if (argv[i][0] != '-' && !file)
			file = argv[i];
		else
		{
			usage();
			return 2;
		}
	}

	if (!file)
	{
		usage();
		return 2;
	}

	//tests must end , even if they never reach 'b .'
	if (test && max_cycles == 0)
		max_cycles = 1000000000;

	gc_set_cpu_core(GC_CPU_INTERPRETER);

	fverify(gc_init());

	gc_reset(0x80003100);

	u32 entry = 0x80003100;
	if (!LoadDol(file, &entry))
	{
		printf("can't load %s\n", file);
		gc_term();
		return 2;
	}
	gc_reset_cpu(entry);
	gc_set_test_mode(test, max_cycles);
	if (halt_invalid)
		gc_set_halt_on_invalid(true);

#ifdef NGC_FRONTEND_SDL
	bool sdl = !headless && sdl_frontend_init();
#else
	(void)headless;
#endif

	gc_start();

#ifdef NGC_FRONTEND_SDL
	if (sdl)
		sdl_frontend_run();
#endif

	gc_waitend();

	ngc_log("gc thead exited");

	int rv = 0;
	if (test)
		rv = test_result(known, known_cnt);

#ifdef NGC_FRONTEND_SDL
	if (sdl)
		sdl_frontend_term();
#endif

	gc_term();

	return rv;
}
