#include "fb_mailbox.h"
#include "gc/mem/gmem.h"

static plat_mutex* fb_lock;
static u32* fb_buf;
static bool fb_new;
static bool fb_enabled;
static std::atomic<u32> fb_frames(0);

void fb_mailbox_enable(bool en)
{
	if (en && !fb_lock)
	{
		fb_lock = plat_mutex_create();
		fb_buf = (u32*)calloc(FB_WIDTH * FB_HEIGHT, 4);
	}
	fb_enabled = en;
}

void DrawFB(u32 pa)
{
	fb_frames++;
	if (!fb_enabled || pa > RAM_SIZE - FB_WIDTH * FB_HEIGHT * 4)
		return;

	plat_mutex_lock(fb_lock);
	g_stream s;
	s.init(pa);
	for (u32 i = 0; i < FB_WIDTH * FB_HEIGHT; i++)
		fb_buf[i] = s.r32();
	fb_new = true;
	plat_mutex_unlock(fb_lock);
}

bool fb_mailbox_take(u32* dst)
{
	if (!fb_enabled)
		return false;

	bool rv = false;
	plat_mutex_lock(fb_lock);
	if (fb_new)
	{
		memcpy(dst, fb_buf, FB_WIDTH * FB_HEIGHT * 4);
		fb_new = false;
		rv = true;
	}
	plat_mutex_unlock(fb_lock);
	return rv;
}

u32 fb_frame_count()
{
	return fb_frames;
}
