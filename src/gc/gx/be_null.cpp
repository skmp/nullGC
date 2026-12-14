//null backend : drops everything , efb reads 0
#include "backend.h"

static bool null_init()
{
	return true;
}

static void null_reset()
{
}

static void null_term()
{
}

static void null_draw(const gx_snap* st, const gx_tri* t, u32 n)
{
}

static void null_op(const gx_snap* st, u32 reg)
{
}

static void null_sync()
{
}

static u32 null_peek(u32 x, u32 y, bool z)
{
	return 0;
}

static void null_poke(u32 x, u32 y, bool z, u32 v)
{
}

gx_backend gx_be_null = {
	"null",
	null_init,
	null_reset,
	null_term,
	null_draw,
	null_op,
	null_sync,
	null_peek,
	null_poke,
};
