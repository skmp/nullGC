#include "types.h"
#include "stdclass.h"
#include <stdarg.h>

//comonly used classes across the project

//logging
void ngc_msg(const char* kind,const char* file,const char* func,int line,const char* fmt,...)
{
	va_list va;
	printf("%s in %s:%s:%d  -> ",kind,file,func,line);
	va_start(va,fmt);
	vprintf(fmt,va);
	va_end(va);
	printf("\n");
}

void ngc_log_f(const char* func,const char* fmt,...)
{
	va_list va;
	va_start(va,fmt);
	vprintf(fmt,va);
	va_end(va);
	printf(" (from %s)\n",func);
}

//Thread class
cThread::cThread(ThreadEntryFP* function,void* prm)
{
	Entry=function;
	param=prm;
	hThread=0;
}
cThread::~cThread()
{
	//still running ? leak it , can't kill it safely
}

void cThread::Start()
{
	if (hThread)
	{
		EMUWARN("thread already running, resume is not supported");
		return;
	}
	hThread=plat_thread_create(Entry,param);
	verify(hThread!=0);
}
void cThread::Suspend()
{
	EMUWARN("thread suspend is not supported");
}
void cThread::WaitToEnd(u32 msec)
{
	//only infinite waits are used
	if (msec!=0xFFFFFFFF)
		EMUWARN("timed wait (%u ms) not supported, waiting forever",msec);
	if (hThread)
	{
		plat_thread_join(hThread);
		hThread=0;
	}
}
//End thread class

bool VArray::Init(u32 sz)
{
	size=sz;
	data=(u8*)plat_page_alloc(size);
	return data!=0;
}
void VArray::Term()
{
	if (data)
		plat_page_free(data,size);
	data=0;
}
void VArray::LockRegion(u32 offset,u32 size)
{
	if (!plat_page_protect(data+offset,size,false))
		EMUWARN("LockRegion(0x%X,0x%X) failed",offset,size);
}
void VArray::UnLockRegion(u32 offset,u32 size)
{
	if (!plat_page_protect(data+offset,size,true))
		EMUWARN("UnLockRegion(0x%X,0x%X) failed",offset,size);
}
