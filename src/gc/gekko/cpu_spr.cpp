#include "spr.h"

void spr_reset()
{
	memset(spr, 0, sizeof(spr));
	gc_context* c = gc_ctx();
	c->spr_lr = c->spr_ctr = c->spr_srr0 = c->spr_srr1 = 0;
	memset(c->spr_gqr, 0, sizeof(c->spr_gqr));
	c->spr_hid2 = c->spr_wpar = 0;

	lr = 0x80000100;
	spr[SPR_PVR] = GEKKO_PVR;
}
