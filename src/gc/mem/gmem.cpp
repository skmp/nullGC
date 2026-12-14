#include "gmem.h"
#include "gc/gc_context.h"

u8* mem_base;

static u8* gmem_block;
static size_t gmem_block_size;
static bool gmem_window;

//context pages , GC_CTX_SIZE rounded to host pages
static size_t ctx_span()
{
	size_t ps = plat_page_size();
	return (GC_CTX_SIZE + ps - 1) & ~(ps - 1);
}

//le : [window/ram ... ram_top) [context) , base=ram_top-4
//be : [context) [base=ram ... window)
bool gmem_init()
{
	size_t ctx = ctx_span();
	gmem_window = false;

#if NGC_FASTMEM_WINDOW
	//whole 512mb physical space , only ram + context are committed , the rest stays PROT_NONE
	gmem_block_size = GMEM_WINDOW_SIZE + ctx;
	gmem_block = (u8*)plat_vmem_reserve(gmem_block_size);
	if (gmem_block)
	{
#if HOST_BIG_ENDIAN
		u8* commit = gmem_block;
		mem_base = gmem_block + ctx;
#else
		u8* ram_top = gmem_block + GMEM_WINDOW_SIZE;
		u8* commit = ram_top - RAM_SIZE;
		mem_base = ram_top - 4;
#endif
		if (plat_vmem_commit(commit, RAM_SIZE + ctx))
		{
			gmem_window = true;
			return true;
		}
		EMUWARN("gmem: commit failed , no fastmem window");
		plat_vmem_release(gmem_block, gmem_block_size);
	}
	else
		EMUWARN("gmem: can't reserve the fastmem window");
#endif

	//just ram + context , same base arithmetic
	gmem_block_size = RAM_SIZE + ctx;
	gmem_block = (u8*)plat_page_alloc(gmem_block_size);
	if (!gmem_block)
		return false;
#if HOST_BIG_ENDIAN
	mem_base = gmem_block + ctx;
#else
	mem_base = gmem_block + RAM_SIZE - 4;
#endif
	return true;
}

void gmem_term()
{
	if (gmem_block)
	{
		if (gmem_window)
			plat_vmem_release(gmem_block, gmem_block_size);
		else
			plat_page_free(gmem_block, gmem_block_size);
	}
	gmem_block = 0;
	gmem_window = false;
	mem_base = 0;
}

bool gmem_has_window()
{
	return gmem_window;
}

//guest order bytes , reversed on le (8 at a time , a reversed u64 is a bswap)
void g_copy_in(u32 pa, const void* src, u32 len)
{
#if HOST_BIG_ENDIAN
	memcpy(gptr(pa, len), src, len);
#else
	const u8* s = (const u8*)src;
	u8* d = gptr(pa, len) + len;
	while (len >= 8)
	{
		u64 v;
		memcpy(&v, s, 8);
		v = __builtin_bswap64(v);
		d -= 8;
		memcpy(d, &v, 8);
		s += 8;
		len -= 8;
	}
	while (len--)
		*--d = *s++;
#endif
}

void g_copy_out(void* dst, u32 pa, u32 len)
{
#if HOST_BIG_ENDIAN
	memcpy(dst, gptr(pa, len), len);
#else
	u8* d = (u8*)dst;
	const u8* s = gptr(pa, len) + len;
	while (len >= 8)
	{
		u64 v;
		s -= 8;
		memcpy(&v, s, 8);
		v = __builtin_bswap64(v);
		memcpy(d, &v, 8);
		d += 8;
		len -= 8;
	}
	while (len--)
		*d++ = *--s;
#endif
}
