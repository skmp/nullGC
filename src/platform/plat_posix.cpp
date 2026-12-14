#ifndef __PSL1GHT__
//64 bit off_t on 32 bit hosts (disc images)
#define _FILE_OFFSET_BITS 64
#include "plat.h"
#include <stdlib.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <errno.h>
#include <time.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/mman.h>

//threads
struct plat_thread
{
	pthread_t th;
	plat_thread_fn* fn;
	void* param;
	u32 rv;
};

static void* plat_thread_tramp(void* p)
{
	plat_thread* t = (plat_thread*)p;
	t->rv = t->fn(t->param);
	return 0;
}

plat_thread* plat_thread_create(plat_thread_fn* fn, void* param)
{
	plat_thread* t = (plat_thread*)malloc(sizeof(plat_thread));
	if (!t)
		return 0;
	t->fn = fn;
	t->param = param;
	t->rv = 0;
	if (pthread_create(&t->th, 0, plat_thread_tramp, t) != 0)
	{
		free(t);
		return 0;
	}
	return t;
}

u32 plat_thread_join(plat_thread* t)
{
	pthread_join(t->th, 0);
	u32 rv = t->rv;
	free(t);
	return rv;
}

//mutex
struct plat_mutex
{
	pthread_mutex_t m;
};

plat_mutex* plat_mutex_create()
{
	plat_mutex* m = (plat_mutex*)malloc(sizeof(plat_mutex));
	if (m)
		pthread_mutex_init(&m->m, 0);
	return m;
}
void plat_mutex_destroy(plat_mutex* m)
{
	pthread_mutex_destroy(&m->m);
	free(m);
}
void plat_mutex_lock(plat_mutex* m)
{
	pthread_mutex_lock(&m->m);
}
void plat_mutex_unlock(plat_mutex* m)
{
	pthread_mutex_unlock(&m->m);
}

//condition variable , on the monotonic clock
struct plat_cond
{
	pthread_cond_t c;
};

plat_cond* plat_cond_create()
{
	plat_cond* c = (plat_cond*)malloc(sizeof(plat_cond));
	if (c)
	{
		pthread_condattr_t ca;
		pthread_condattr_init(&ca);
		pthread_condattr_setclock(&ca, CLOCK_MONOTONIC);
		pthread_cond_init(&c->c, &ca);
		pthread_condattr_destroy(&ca);
	}
	return c;
}
void plat_cond_destroy(plat_cond* c)
{
	pthread_cond_destroy(&c->c);
	free(c);
}
void plat_cond_wait(plat_cond* c, plat_mutex* m)
{
	pthread_cond_wait(&c->c, &m->m);
}
bool plat_cond_wait_ms(plat_cond* c, plat_mutex* m, u32 ms)
{
	timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	ts.tv_sec += ms / 1000;
	ts.tv_nsec += (long)(ms % 1000) * 1000000;
	if (ts.tv_nsec >= 1000000000)
	{
		ts.tv_sec++;
		ts.tv_nsec -= 1000000000;
	}
	return pthread_cond_timedwait(&c->c, &m->m, &ts) != ETIMEDOUT;
}
void plat_cond_signal(plat_cond* c)
{
	pthread_cond_signal(&c->c);
}
void plat_cond_broadcast(plat_cond* c)
{
	pthread_cond_broadcast(&c->c);
}

//time
void plat_sleep_ms(u32 ms)
{
	timespec ts;
	ts.tv_sec = ms / 1000;
	ts.tv_nsec = (long)(ms % 1000) * 1000000;
	while (nanosleep(&ts, &ts) != 0 && errno == EINTR)
		;
}
void plat_sleep_us(u32 us)
{
	timespec ts;
	ts.tv_sec = us / 1000000;
	ts.tv_nsec = (long)(us % 1000000) * 1000;
	while (nanosleep(&ts, &ts) != 0 && errno == EINTR)
		;
}
u64 plat_time_us()
{
	timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (u64)ts.tv_sec * 1000000 + (u64)ts.tv_nsec / 1000;
}
s64 plat_time_unix()
{
	return (s64)time(0);
}
s32 plat_time_utc_ofs()
{
	time_t t = time(0);
	tm lt;
	if (!localtime_r(&t, &lt))
		return 0;
	return (s32)lt.tm_gmtoff;
}

//files
struct plat_file
{
	int fd;
};

plat_file* plat_file_open(const char* path, plat_file_mode mode)
{
	int fl = mode == PLAT_FILE_READ ? O_RDONLY : mode == PLAT_FILE_RW ? O_RDWR
	                                                                  : (O_RDWR | O_CREAT | O_TRUNC);
	int fd = open(path, fl | O_CLOEXEC, 0644);
	if (fd < 0)
		return 0;
	plat_file* f = (plat_file*)malloc(sizeof(plat_file));
	if (!f)
	{
		close(fd);
		return 0;
	}
	f->fd = fd;
	return f;
}
void plat_file_close(plat_file* f)
{
	if (!f)
		return;
	close(f->fd);
	free(f);
}
u64 plat_file_size(plat_file* f)
{
	struct stat st;
	if (fstat(f->fd, &st) != 0)
		return 0;
	return (u64)st.st_size;
}
u32 plat_file_read(plat_file* f, u64 ofs, void* dst, u32 len)
{
	u32 done = 0;
	while (done < len)
	{
		ssize_t r = pread(f->fd, (u8*)dst + done, len - done, (off_t)(ofs + done));
		if (r < 0 && errno == EINTR)
			continue;
		if (r <= 0)
			break;
		done += (u32)r;
	}
	return done;
}
u32 plat_file_write(plat_file* f, u64 ofs, const void* src, u32 len)
{
	u32 done = 0;
	while (done < len)
	{
		ssize_t r = pwrite(f->fd, (const u8*)src + done, len - done, (off_t)(ofs + done));
		if (r < 0 && errno == EINTR)
			continue;
		if (r <= 0)
			break;
		done += (u32)r;
	}
	return done;
}

//host pages
size_t plat_page_size()
{
	static size_t ps = 0;
	if (ps == 0)
		ps = (size_t)sysconf(_SC_PAGESIZE);
	return ps;
}
void* plat_page_alloc(size_t size)
{
	void* rv = mmap(0, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	return rv == MAP_FAILED ? 0 : rv;
}
void plat_page_free(void* ptr, size_t size)
{
	munmap(ptr, size);
}
bool plat_page_protect(void* ptr, size_t size, bool writable)
{
	//mprotect wants a host page aligned start
	unat mask = (unat)plat_page_size() - 1;
	unat start = (unat)ptr & ~mask;
	size += (unat)ptr - start;
	return mprotect((void*)start, size, writable ? (PROT_READ | PROT_WRITE) : PROT_READ) == 0;
}
//address space
void* plat_vmem_reserve(size_t size)
{
	void* rv = mmap(0, size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
	return rv == MAP_FAILED ? 0 : rv;
}
bool plat_vmem_commit(void* ptr, size_t size)
{
	return mprotect(ptr, size, PROT_READ | PROT_WRITE) == 0;
}
bool plat_vmem_protect(void* ptr, size_t size, plat_prot prot)
{
	int p = prot == PLAT_PROT_RW ? (PROT_READ | PROT_WRITE) : prot == PLAT_PROT_RO ? PROT_READ
	                                                                               : PROT_NONE;
	return mprotect(ptr, size, p) == 0;
}
void plat_vmem_release(void* ptr, size_t size)
{
	munmap(ptr, size);
}
#endif
