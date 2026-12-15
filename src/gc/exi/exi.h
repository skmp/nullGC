#pragma once
#include "types.h"
#include "exi_state.h"

//exi : external interface : 3 channels , 0xCC006800 , 32 bit regs , channel n at n*0x14 , repeated every 0x40
//interrupt : PI_INT_EXI (level , any channel w/ a status bit and its enable set)
//devices (exi_dev.h) :
//  ch0 dev0 memory card slot a (empty) , ch0 dev1 ipl rom/rtc/sram/uart , ch0 dev2 ad16
//  ch1 dev0 memory card slot b (empty , usb gecko w/ --usbgecko) , ch2 dev0 ad16

//per channel registers
#define EXI_CSR 0x00
#define EXI_MAR 0x04
#define EXI_LEN 0x08
#define EXI_CR 0x0C
#define EXI_DATA 0x10
#define EXI_CHAN_SIZE 0x14
#define EXI_MIRROR 0x40	//our choice , libogc2 only shows +0x80 (a 0x80 period gives the same there)

//csr bits
#define EXI_CSR_EXIMSK 0x0001//device interrupt enable
#define EXI_CSR_EXIINT 0x0002//device interrupt , write 1 to clear
#define EXI_CSR_TCMSK 0x0004//transfer complete enable
#define EXI_CSR_TCINT 0x0008//transfer complete , write 1 to clear
#define EXI_CSR_CLK 0x0070//clock , 1 mhz << n (n 0-5)
#define EXI_CSR_CLK_SH 4
#define EXI_CSR_CS 0x0380//chip select , one bit per device
#define EXI_CSR_CS_SH 7
#define EXI_CSR_EXTMSK 0x0400//attach/detach interrupt enable
#define EXI_CSR_EXTINT 0x0800//attach/detach , write 1 to clear
#define EXI_CSR_EXT 0x1000//device in the slot , read only (ch0/ch1)
#define EXI_CSR_ROMDIS 0x2000//ch0 , ipl rom descrambler off , sticks until reset
#define EXI_CSR_W1C (EXI_CSR_EXIINT | EXI_CSR_TCINT | EXI_CSR_EXTINT)
#define EXI_CSR_RW (EXI_CSR_EXIMSK | EXI_CSR_TCMSK | EXI_CSR_CLK | EXI_CSR_CS | EXI_CSR_EXTMSK)

//cr bits
#define EXI_CR_TSTART 0x01//start , reads 1 until the transfer completes
#define EXI_CR_DMA 0x02
#define EXI_CR_RW 0x0C//EXI_READ/EXI_WRITE/EXI_RDWR << 2
#define EXI_CR_RW_SH 2
#define EXI_CR_TLEN 0x30//immediate length - 1
#define EXI_CR_TLEN_SH 4
#define EXI_CR_MASK 0x3F

#define EXI_READ 0
#define EXI_WRITE 1
#define EXI_RDWR 2

//dma mar/length : 32 byte units
#define EXI_DMA_MASK 0x03FFFFE0

#define EXI_NOSEL 0xFFFFFFFF

//gekko cycles for n bytes at csr clock clk (8 bits a byte , no setup cost)
u64 exi_xfer_cycles(u32 n, u32 clk);

//device interrupt (EXIINT) for channel ch , devices call it
void exi_dev_irq(u32 ch);
//slot ch (0/1) device attached/removed : EXT follows , a change latches EXTINT
void exi_set_attached(u32 ch, bool on);

//ipl device , for the hle boot : rtc now (seconds since 2000-01-01) and the 64 byte sram
u32 exi_rtc_now();
const u8* exi_sram();

//console text from the ipl uart and the usb gecko , stdout by default , tests may hook it
typedef void exi_con_fn(u8 c);
extern exi_con_fn* exi_con_out;

//off relative to 0xCC006800 , sz 1/2/4 (see gc/mmio.h)
u32 exi_read(u32 off, u32 sz);
void exi_write(u32 off, u32 v, u32 sz);

//gc_init / gc_reset (state is zeroed before exi_reset) / gc_term
bool exi_init();
void exi_reset();
void exi_term();
