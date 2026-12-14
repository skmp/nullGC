#pragma once
#include "types.h"

//tiny unit test registry , unit_main.cpp runs them after gc_init/gc_reset
//a test returns its failure count
typedef int unit_test_fn();
struct unit_test
{
	const char* name;
	unit_test_fn* fn;
	unit_test* next;
	unit_test(const char* n, unit_test_fn* f);
};
#define UNIT_TEST(name, fn) static unit_test unit_##name(#name,fn)
