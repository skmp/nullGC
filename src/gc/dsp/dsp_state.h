#pragma once
#include "types.h"

//dsp state , in gc_context (gc_ctx()->dsp)
//keep it small (no big buffers , they go outside the context) and host endian

//hle core (dsp_hle.cpp) , see dsp_core.h
struct dsp_hle_state
{
	u32 st;//HLE_* in dsp_hle.cpp
	u32 boot[8];//irom boot parameters , 0x80F3x00y commands
	u32 cmd;//irom : command mail waiting for its value , 0 = none
	u32 hash;//crc32 of the running ucode image
	s32 ucode;//index in the ucode table , -1 = generic
	u32 outq[8];//dsp -> cpu mails waiting for the mailbox
	u32 outq_n;
	u32 outq_irq;//bit i : outq[i] comes w/ DSPINT
	u64 ev;//pending core event
	u32 ev_what;
	u32 polled;//generic ucode : the cpu polled the dsp mailbox since the ucode started
	u32 taken;//generic ucode : mails taken since its last answer
};

struct dsp_state
{
	//mailboxes , bit 31 of the stored value is data , the valid flags are separate
	u32 cmb;//cpu -> dsp , hi half latched until lo is written
	u32 cmb_hi;
	u32 cmb_valid;//cpu wrote lo , dsp has not read it
	u32 dmb;//dsp -> cpu
	u32 dmb_valid;//dsp wrote it , cpu has not read lo

	u32 csr;//stored DSP_CSR_* bits (RES/DMA/INIT busy are computed)
	u32 booted;//the core left reset (unhalted once after RES)
	u64 res_end;//cycle RES reads back 0
	u64 init_end;//cycle the init code copy (csr bit 10) is done

	//aram
	u16 ar_size;//0x12
	u16 ar_mode;//0x16
	u16 ar_refresh;//0x1A
	u32 ar_mm;//0x20/0x22 main memory address
	u32 ar_ar;//0x24/0x26 aram address
	u32 ar_cnt;//0x28/0x2A , bit 31 direction (1 = aram -> main memory) , length
	u32 ar_busy;
	u32 ar_job_mm, ar_job_ar, ar_job_cnt;//the running dma
	u64 ar_ev;

	//ai dma
	u32 aid_start;//0x30/0x32
	u16 aid_ctl;//0x36 , bit 15 enable , blocks
	u16 aid_left;//0x3A blocks left of the current buffer
	u32 aid_addr;//current read address
	u32 aid_run;
	u64 aid_ev;

	dsp_hle_state hle;
};
