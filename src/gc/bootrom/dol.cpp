#include "boot.h"
#include "gc/mem/mem.h"

u32 boot_be32(const u8* p)
{
	return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3];
}

//highest end of the 18 sections and the bss , 0 if the header has none
u32 dol_top(const u8* hdr)
{
	u32 top = 0;
	for (int i = 0; i < 18; i++)
	{
		u32 addr = boot_be32(&hdr[DOL_ADDR + i * 4]);
		u32 size = boot_be32(&hdr[DOL_SIZE + i * 4]);
		if (size && addr + size > top)
			top = addr + size;
	}
	u32 bss = boot_be32(&hdr[DOL_BSS]);
	u32 bss_size = boot_be32(&hdr[DOL_BSS_SIZE]);
	if (bss_size && bss + bss_size > top)
		top = bss + bss_size;
	return top;
}

//parses the dol header , bss cleared , then 7 text + 11 data sections
bool LoadDol(const char* filename, u32* entry, u32* top)
{
	FILE* f = fopen(filename, "rb");
	if (!f) return false;

	fseek(f, 0, SEEK_END);
	long flen = ftell(f);
	fseek(f, 0, SEEK_SET);

	if (flen < DOL_HDR_SIZE)
	{
		fclose(f);
		return false;
	}

	u8* temp = (u8*)malloc(flen);
	if (!temp || fread(temp, 1, flen, f) != (size_t)flen)
	{
		free(temp);
		fclose(f);
		return false;
	}
	fclose(f);

	//bss first , sdk dols list .sdata/.sdata2 inside the bss range
	u32 bss = boot_be32(&temp[DOL_BSS]);
	u32 bss_size = boot_be32(&temp[DOL_BSS_SIZE]);
	if (bss_size)
	{
		u32 pa = mem_ram_pa(bss, 1);
		if (pa != 0xFFFFFFFF && bss_size <= RAM_SIZE - pa)
			g_fill(pa, 0, bss_size);
		else
			printf("LoadDol: bss 0x%08X+0x%X not in ram , ignored\n", bss, bss_size);
	}

	for (int i = 0; i < 18; i++)
	{
		u32 offs = boot_be32(&temp[DOL_OFS + i * 4]);
		u32 addr = boot_be32(&temp[DOL_ADDR + i * 4]);
		u32 size = boot_be32(&temp[DOL_SIZE + i * 4]);
		if (size == 0)
			continue;
		u32 pa = mem_ram_pa(addr, 1);
		if (offs > (u32)flen || size > (u32)flen - offs || pa == 0xFFFFFFFF || size > RAM_SIZE - pa)
		{
			printf("LoadDol: section %d bad (0x%X+0x%X -> 0x%08X)\n", i, offs, size, addr);
			free(temp);
			return false;
		}
		g_copy_in(pa, &temp[offs], size);
	}

	if (entry)
		*entry = boot_be32(&temp[DOL_ENTRY]);
	if (top)
		*top = dol_top(temp);

	free(temp);

	return true;
}
