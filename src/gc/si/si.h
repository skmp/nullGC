#pragma once
#include "types.h"
#include "si_state.h"
#include "gc/vi/vi.h"

//si : serial interface : 4 pad channels , 0xCC006400 , 32 bit regs
//interrupt : PI_INT_SI (pi_irq_set , level : TCINT&TCINTMSK | RDSTINT&RDSTINTMSK)

//register offsets , channel n regs at n*SI_CH_STRIDE
#define SI_OUTBUF 0x00
#define SI_INBUFH 0x04
#define SI_INBUFL 0x08
#define SI_CH_STRIDE 0x0C
#define SI_POLL 0x30
#define SI_COMCSR 0x34
#define SI_SR 0x38
#define SI_EXILK 0x3C
#define SI_IO 0x80//..0xFF , communication buffer
#define SI_IO_SIZE 128

//SIPOLL
#define SI_POLL_X(v) (((v) >> 16) & 0x3FF)//lines between polls
#define SI_POLL_Y(v) (((v) >> 8) & 0xFF)//polls per field
#define SI_POLL_EN(n) (0x80 >> (n))//channel n polled
#define SI_POLL_VBCPY(n) (0x08 >> (n))//channel n out buffer copied at vblank (else by SISR WR)
#define SI_POLL_MASK 0x03FFFFFF

//SICOMCSR
#define SI_CSR_TCINT 0x80000000//transfer done , write 1 to clear
#define SI_CSR_TCINTMSK 0x40000000
#define SI_CSR_COMERR 0x20000000//last transfer had an error (see SISR)
#define SI_CSR_RDSTINT 0x10000000//some channel has RDST
#define SI_CSR_RDSTINTMSK 0x08000000
#define SI_CSR_OUTLEN(v) (((v) >> 16) & 0x7F)//0 = 128
#define SI_CSR_INLEN(v) (((v) >> 8) & 0x7F)//0 = 128
#define SI_CSR_CHAN(v) (((v) >> 1) & 3)
#define SI_CSR_TSTART 0x00000001//write 1 starts , reads 1 while busy
#define SI_CSR_RW (SI_CSR_TCINTMSK | SI_CSR_RDSTINTMSK | 0x007F7F06)

//SISR , channel n byte at SI_SR_SH(n)
#define SI_SR_SH(n) (24 - 8 * (n))
#define SI_SR_UNRUN 0x01//reply shorter than expected
#define SI_SR_OVRUN 0x02//reply longer than expected
#define SI_SR_COLL 0x04
#define SI_SR_NOREP 0x08//no reply (no device)
#define SI_SR_WRST 0x10//out buffer written , not copied yet
#define SI_SR_RDST 0x20//new poll data in the in buffer , cleared by reading INBUFH
#define SI_SR_ERR 0x0F//write 1 to clear
#define SI_SR_WR 0x80000000//write 1 : copy all out buffers now

//SICnINBUFH
#define SI_IN_ERRSTAT 0x80000000//last poll failed
#define SI_IN_ERRLATCH 0x40000000//a poll failed since the last INBUFH read

#define SI_EXILK_RESET 0x80000000

//joybus timing : 4 us per bit , one stop bit per direction , a missing device times out
#define SI_BIT_CYC (4 * 486)
#define SI_NOREP_CYC (100 * 486)
//poll line period while the vi is off (its blank ntsc fields)
#define SI_IDLE_LINE_CYC (VI_IDLE_FIELD_CYC * 2 / 525)

//standard controller (pad_in ports) , the joybus commands
#define SI_CMD_ID 0x00
#define SI_CMD_STATUS 0x40
#define SI_CMD_ORIGIN 0x41
#define SI_CMD_RECAL 0x42
#define SI_CMD_RESET 0xFF
#define SI_ID_PAD 0x090000//standard controller w/ rumble motor
//reply lengths
#define SI_LEN_ID 3
#define SI_LEN_STATUS 8
#define SI_LEN_ORIGIN 10

//the device on channel ch answers out[0..olen) : reply in in[] (room for SI_IO_SIZE) , returns its
//length , -1 = no reply (no device / unknown command)
s32 si_dev_xfer(u32 ch, const u8* out, u32 olen, u8* in);

//off relative to 0xCC006400 , sz 1/2/4 (see gc/mmio.h)
u32 si_read(u32 off, u32 sz);
void si_write(u32 off, u32 v, u32 sz);

//gc_init / gc_reset (state is zeroed before si_reset) / gc_term
bool si_init();
void si_reset();
void si_term();
