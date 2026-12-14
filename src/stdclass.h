#pragma once
#include "types.h"
#include "platform/plat.h"

//guest page size
#undef PAGE_SIZE
#undef PAGE_MASK
#define PAGE_SIZE 4096
#define PAGE_MASK (PAGE_SIZE-1)

//Threads
#define THREADCALL

typedef u32 ThreadEntryFP(void* param);

//thread is created on first Start(), there is no suspend/resume
class cThread
{
private:
	ThreadEntryFP* Entry;
	void* param;
	plat_thread* hThread;
public :
	cThread(ThreadEntryFP* function,void* param);
	~cThread();
	//Simple thread functions
	void Start();
	void Suspend();
	void WaitToEnd(u32 msec);
};

class VArray
{
public:

	u8* data;
	u32 size;
	bool Init(u32 sz);
	void Term();
	void LockRegion(u32 offset,u32 size);
	void UnLockRegion(u32 offset,u32 size);

	void Zero()
	{
		UnLockRegion(0,size);
		memset(data,0,size);
	}

	INLINE u8& operator [](const u32 i)
	{
#ifdef MEM_BOUND_CHECK
		if (i>=size)
		{
			printf("Error: VArray , index out of range (%u>%u)\n",i,size-1);
			dbgbreak;
		}
#endif
		return data[i];
	}
};