#pragma once
#include "types.h"
#include "_vmem.h"

#define RAM_SIZE (24*1024*1024)
#define EFB_SIZE (2*1024*1024)
bool mem_init();
void mem_reset();
void mem_term();

bool LoadDol(char* filename);

#define ReadMem8 _vmem_ReadMem8
#define ReadMem16 _vmem_ReadMem16
#define ReadMem32 _vmem_ReadMem32

#define WriteMem8 _vmem_WriteMem8
#define WriteMem16 _vmem_WriteMem16
#define WriteMem32 _vmem_WriteMem32

#define IReadMem32 ReadMem32