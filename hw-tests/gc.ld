/* gc DOL layout: text at 0x80003100, data right after it, bss + stack last.
   file layout from elf2dol mirrors memory, so the old raw load at 0x80003000 also works */
OUTPUT_FORMAT("elf32-powerpc")
OUTPUT_ARCH(powerpc:common)
ENTRY(_start)

t_result = 0x80002000;

PHDRS
{
	text PT_LOAD FLAGS(5);
	data PT_LOAD FLAGS(6);
}

SECTIONS
{
	. = DEFINED(T_BASE) ? T_BASE : 0x80003100;
	.text :
	{
		KEEP(*(.init))
		*(.text .text.*)
		. = ALIGN(32);
	} :text

	.rodata ALIGN(32) :
	{
		*(.rodata .rodata.*)
	} :data
	.data :
	{
		*(.data .data.*)
		*(.sdata .sdata.*)
		. = ALIGN(32);
	} :data

	.bss (NOLOAD) : ALIGN(32)
	{
		__bss_start = .;
		*(.sbss .sbss.*)
		*(.bss .bss.*)
		*(COMMON)
		. = ALIGN(32);
		. += 0x4000;
		_stack_top = .;
		__bss_end = .;
	} :data

	/DISCARD/ :
	{
		*(.comment) *(.note*) *(.eh_frame*) *(.gnu.attributes) *(.PPC.EMB.apuinfo)
	}
}
