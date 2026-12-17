/* the wii monitor sits high in mem1 , the rebuilt hw-tests run at 0x80003100 as on the gc */
OUTPUT_FORMAT("elf32-powerpc")
OUTPUT_ARCH(powerpc:common)
ENTRY(_start)
PHDRS { text PT_LOAD FLAGS(5); data PT_LOAD FLAGS(6); }
SECTIONS
{
	. = 0x81200000;
	.text : { KEEP(*(.init)) *(.text .text.*) . = ALIGN(32); } :text
	.data ALIGN(32) : { *(.rodata .rodata.*) *(.data .data.*) *(.sdata .sdata.*) . = ALIGN(32); } :data
	.bss (NOLOAD) : ALIGN(32)
	{
		__bss_start = .;
		*(.sbss .sbss.*) *(.bss .bss.*) *(COMMON)
		. = ALIGN(32);
		. += 0x8000;
		_stack_top = .;
		__bss_end = .;
	} :data
	/DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.gnu.attributes) *(.PPC.EMB.apuinfo) }
}
