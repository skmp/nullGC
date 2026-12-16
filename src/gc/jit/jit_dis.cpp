//host code disassembly for reports (jit.h jit_dis) : llvm-mc or objdump when the host has them (popen , a temp
//file for objdump) , else a hex dump . no in-tree disassembler (design sec. 21.10)
#include "jit.h"
#if NGC_JIT_HOST
#include <unistd.h>
#endif

static u32 hexdump(const u8* p, u32 len, u64 addr, char* buf, u32 cap)
{
	u32 o = 0;
	for (u32 i = 0; i < len && o + 64 < cap; i += 16)
	{
		o += snprintf(buf + o, cap - o, "  %012llX:", (unsigned long long)(addr + i));
		for (u32 k = i; k < len && k < i + 16 && o + 8 < cap; k++)
			o += snprintf(buf + o, cap - o, " %02X", p[k]);
		o += snprintf(buf + o, cap - o, "\n");
	}
	return o;
}

const char* jit_dis(const u8* p, u32 len, u64 addr, char* buf, u32 cap)
{
	if (!cap)
		return buf;
	buf[0] = 0;
#if NGC_JIT_HOST
	if (len)
	{
		//objdump reads a file : the bytes into a temp one
		char tmp[64];
		const char* td = getenv("TMPDIR");
		snprintf(tmp, sizeof(tmp), "%s/ngc_dis_XXXXXX", td && strlen(td) < 40 ? td : "/tmp");
		int fd = mkstemp(tmp);
		if (fd >= 0)
		{
			bool ok = write(fd, p, len) == (ssize_t)len;
			close(fd);
			char cmd[256];
			snprintf(cmd, sizeof(cmd), "objdump -D -b binary -m i386:x86-64 -M intel --adjust-vma=0x%llX %s 2>/dev/null", (unsigned long long)addr, tmp);
			FILE* pf = ok ? popen(cmd, "r") : 0;
			u32 o = 0;
			if (pf)
			{
				char line[256];
				bool body = false;
				while (fgets(line, sizeof(line), pf))
				{
					//skip objdump's header up to the first address line
					if (!body && !strstr(line, ">:"))
						continue;
					body = true;
					u32 n = strlen(line);
					if (o + n + 1 >= cap)
						break;
					memcpy(buf + o, line, n + 1);
					o += n;
				}
				pclose(pf);
			}
			unlink(tmp);
			if (o)
				return buf;
		}
	}
#endif
	hexdump(p, len, addr, buf, cap);
	return buf;
}
