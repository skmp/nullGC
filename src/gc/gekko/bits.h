#pragma once
//register bit masks , ppc bit 0 is the msb (mask 0x80000000)
//values from the 750cl / gekko user manuals

//msr
#define MSR_POW 0x00040000	//13 power management enable
#define MSR_ILE 0x00010000	//15 exception little endian
#define MSR_EE 0x00008000	//16 external interrupt enable
#define MSR_PR 0x00004000	//17 privilege level (1 = user)
#define MSR_FP 0x00002000	//18 fp available
#define MSR_ME 0x00001000	//19 machine check enable
#define MSR_FE0 0x00000800	//20 fp exception mode 0
#define MSR_SE 0x00000400	//21 single step trace
#define MSR_BE 0x00000200	//22 branch trace
#define MSR_FE1 0x00000100	//23 fp exception mode 1
#define MSR_IP 0x00000040	//25 exception prefix (0xFFF00000)
#define MSR_IR 0x00000020	//26 instruction address translation
#define MSR_DR 0x00000010	//27 data address translation
#define MSR_PM 0x00000004	//29 performance monitor marked mode
#define MSR_RI 0x00000002	//30 recoverable exception
#define MSR_LE 0x00000001	//31 little endian
//bits saved to srr1 on an exception and restored by rfi (16-23 , 25-27 , 30-31)
#define MSR_SRR1_MASK 0x0000FF73

//srr1 , program exception reason (bits 11-15)
#define SRR1_PROG_FPE 0x00100000	//11 fp enabled exception
#define SRR1_PROG_ILL 0x00080000	//12 illegal instruction
#define SRR1_PROG_PRIV 0x00040000	//13 privileged instruction
#define SRR1_PROG_TRAP 0x00020000	//14 trap
#define SRR1_PROG_NEXT 0x00010000	//15 srr0 is the next instruction (imprecise)

//xer
#define XER_SO 0x80000000
#define XER_OV 0x40000000
#define XER_CA 0x20000000
#define XER_BC 0x0000007F	//string byte count

//fpscr
#define FPSCR_FX 0x80000000	//any exception (sticky)
#define FPSCR_FEX 0x40000000	//enabled exception summary
#define FPSCR_VX 0x20000000	//invalid summary
#define FPSCR_OX 0x10000000
#define FPSCR_UX 0x08000000
#define FPSCR_ZX 0x04000000
#define FPSCR_XX 0x02000000
#define FPSCR_VXSNAN 0x01000000
#define FPSCR_VXISI 0x00800000	//inf - inf
#define FPSCR_VXIDI 0x00400000	//inf / inf
#define FPSCR_VXZDZ 0x00200000	//0 / 0
#define FPSCR_VXIMZ 0x00100000	//inf * 0
#define FPSCR_VXVC 0x00080000	//invalid compare
#define FPSCR_FR 0x00040000	//fraction rounded
#define FPSCR_FI 0x00020000	//fraction inexact
#define FPSCR_FPRF 0x0001F000	//result flags , c + fpcc
#define FPSCR_C 0x00010000
#define FPSCR_FPCC 0x0000F000
#define FPSCR_FL 0x00008000	//< or negative
#define FPSCR_FG 0x00004000	//> or positive
#define FPSCR_FE 0x00002000	//= or zero
#define FPSCR_FU 0x00001000	//unordered or nan
#define FPSCR_VXSOFT 0x00000400
#define FPSCR_VXSQRT 0x00000200
#define FPSCR_VXCVI 0x00000100
#define FPSCR_VE 0x00000080
#define FPSCR_OE 0x00000040
#define FPSCR_UE 0x00000020
#define FPSCR_ZE 0x00000010
#define FPSCR_XE 0x00000008
#define FPSCR_NI 0x00000004	//non ieee mode
#define FPSCR_RN 0x00000003	//rounding , 0 nearest 1 zero 2 +inf 3 -inf
#define FPSCR_VX_ALL (FPSCR_VXSNAN | FPSCR_VXISI | FPSCR_VXIDI | FPSCR_VXZDZ | FPSCR_VXIMZ | FPSCR_VXVC | FPSCR_VXSOFT | FPSCR_VXSQRT | FPSCR_VXCVI)
//exception bits that set FX when they go 0->1
#define FPSCR_EXC_ALL (FPSCR_OX | FPSCR_UX | FPSCR_ZX | FPSCR_XX | FPSCR_VX_ALL)

//hid0
#define HID0_EMCP 0x80000000
#define HID0_DBP 0x40000000
#define HID0_EBA 0x20000000
#define HID0_EBD 0x10000000
#define HID0_BCLK 0x08000000
#define HID0_ECLK 0x02000000
#define HID0_PAR 0x01000000
#define HID0_DOZE 0x00800000
#define HID0_NAP 0x00400000
#define HID0_SLEEP 0x00200000
#define HID0_DPM 0x00100000
#define HID0_NHR 0x00010000
#define HID0_ICE 0x00008000
#define HID0_DCE 0x00004000
#define HID0_ILOCK 0x00002000
#define HID0_DLOCK 0x00001000
#define HID0_ICFI 0x00000800
#define HID0_DCFI 0x00000400
#define HID0_SPD 0x00000200
#define HID0_IFEM 0x00000100
#define HID0_SGE 0x00000080
#define HID0_DCFA 0x00000040
#define HID0_BTIC 0x00000020
#define HID0_ABE 0x00000008
#define HID0_BHT 0x00000004
#define HID0_NOOPTI 0x00000001

//hid2 (gekko)
#define HID2_LSQE 0x80000000	//0 psq_l/psq_st (non indexed) enable
#define HID2_WPE 0x40000000	//1 write gather pipe enable
#define HID2_PSE 0x20000000	//2 paired single enable
#define HID2_LCE 0x10000000	//3 locked cache enable
#define HID2_DMAQL 0x0F000000	//4-7 dma queue length (read only)
#define HID2_DMAQL_SHIFT 24
#define HID2_DCHERR 0x00800000	//dcbz_l cache hit error (sticky)
#define HID2_DNCERR 0x00400000	//dma access to normal cache error (sticky)
#define HID2_DCMERR 0x00200000	//dma cache miss error (sticky)
#define HID2_DQOERR 0x00100000	//dma queue overflow error (sticky)
#define HID2_DCHEE 0x00080000
#define HID2_DNCEE 0x00040000
#define HID2_DCMEE 0x00020000
#define HID2_DQOEE 0x00010000

//thrm1/thrm2 (spr 1020/1021) , thermal assist unit thresholds
#define THRM_TIN 0x80000000	//0 crossed the threshold (read only , valid w/ tiv)
#define THRM_TIV 0x40000000	//1 tin valid (read only)
#define THRM_THR 0x3F800000	//2-8 threshold , degrees c
#define THRM_THR_SHIFT 23
#define THRM_TID 0x00000004	//29 0 = tin when above the threshold , 1 = below
#define THRM_TIE 0x00000002	//30 interrupt enable
#define THRM_V 0x00000001	//31 valid

//thrm3 (spr 1022)
#define THRM3_SITV 0x00003FFE	//18-30 sample interval
#define THRM3_E 0x00000001	//31 tau enable

//wpar (spr 921)
#define WPAR_GB_ADDR 0xFFFFFFE0	//gather buffer address
#define WPAR_BNE 0x00000001	//buffer not empty (read only)

//dma_u / dma_l (spr 922/923) , locked cache dma
#define DMAU_MEM_ADDR 0xFFFFFFE0
#define DMAU_LEN_U 0x0000001F	//length bits 0-4 , in 32 byte lines
#define DMAL_LC_ADDR 0xFFFFFFE0
#define DMAL_LD 0x00000010	//1 = load (ram -> lc) , 0 = store
#define DMAL_LEN_L 0x0000000C	//length bits 5-6
#define DMAL_T 0x00000002	//trigger
#define DMAL_F 0x00000001	//flush

//gqr (spr 912-919)
#define GQR_ST_TYPE 0x00000007
#define GQR_ST_SCALE 0x00003F00
#define GQR_ST_SCALE_SHIFT 8
#define GQR_LD_TYPE 0x00070000
#define GQR_LD_TYPE_SHIFT 16
#define GQR_LD_SCALE 0x3F000000
#define GQR_LD_SCALE_SHIFT 24
//quantize types
#define GQR_T_F32 0
#define GQR_T_U8 4
#define GQR_T_U16 5
#define GQR_T_S8 6
#define GQR_T_S16 7
