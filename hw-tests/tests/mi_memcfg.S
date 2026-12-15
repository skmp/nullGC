//mi 0x28 : memory size config , what the ipl leaves on a retail console (24 mb)
//not in the public mi descriptions (yagcd lists 0x00-0x24 and the counters) ; the encoding is the one
//swiss reads in __SYS_PreInit (bits 0-2 : 0 16 mb , 1/4 32 mb , 2/6 24 mb , 3/7 48 mb , 5 64 mb)
//real hardware notes : bit 2 is not checked (24 mb reads 2 or 6 there)
//ngc-no-oracle
#include "test.h"

	TEST_BEGIN

	LI32 r31, 0xCC004000
	lhz r10, 0x28(r31)
	andi. r10, r10, 3
	CHECK 1, r10, 2

	TEST_END
