//the trace reader (fpga/trace) : which draws count as overwrite only
#include "unit.h"
#include "gxt_read.h"
#include <string.h>

static int t_trace()
{
	int fails = 0;
	gxt_state s;
	memset(&s, 0, sizeof(s));
	const uint32_t ow = GXT_S_ZEN | GXT_S_ZUPD | GXT_S_EARLY | GXT_S_CUPD;
	static const struct
	{
		uint32_t flags;
		bool want;
	} t[] = {
		{ ow, true },
		{ ow | GXT_S_SUB, true },//the subtract bit does nothing on a wii
		{ ow | GXT_S_BLEND, false },
		{ ow | GXT_S_LOGIC, false },
		{ ow | GXT_S_ZTEX, false },
		{ ow | GXT_S_AKILL, false },
		{ ow & ~GXT_S_ZUPD, false },
	};
	for (auto& c : t)
	{
		s.flags = c.flags;
		if (gxt_state_overwrite(&s) != c.want)
		{
			fails++;
			printf("FAIL gx_trace_read : flags 0x%X\n", c.flags);
		}
	}
	return fails;
}
UNIT_TEST(gx_trace_read, t_trace);
