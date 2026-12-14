#pragma once
#include "types.h"
#include "_vmem.h"

#define RAM_SIZE (24*1024*1024)
#define RAM_MASK ((32*1024*1024)-1)

#define EFB_SIZE (2*1024*1024)
bool mem_init();
void mem_reset();
void mem_term();

bool LoadDol(const char* filename,u32* entry=0);

#define ReadMem8 _vmem_ReadMem8
#define ReadMem16 _vmem_ReadMem16
#define ReadMem32 _vmem_ReadMem32

#define WriteMem8 _vmem_WriteMem8
#define WriteMem16 _vmem_WriteMem16
#define WriteMem32 _vmem_WriteMem32

#define IReadMem32 ReadMem32

bool IsOnRam(u32 address);
u32 GetRamPageFromAddress(u32 RamAddress);

extern VArray ram;
extern VArray efb;