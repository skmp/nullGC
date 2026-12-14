/* hw-tests apploader: loaded from the disc to 0x81200000, mkgcm.py flattens the PT_LOAD segments
   from there. everything (incl. bss) is file backed, so the image needs no clearing */
OUTPUT_FORMAT("elf32-powerpc")
OUTPUT_ARCH(powerpc:common)
ENTRY(_start)

PHDRS
{
	text PT_LOAD FLAGS(5);
	data PT_LOAD FLAGS(6);
}

SECTIONS
{
	. = 0x81200000;
	.text :
	{
		*(.text .text.*)
		. = ALIGN(32);
	} :text
	.data :
	{
		*(.rodata .rodata.*)
		*(.data .data.*)
		*(.sdata .sdata.*)
		*(.sbss .sbss.*)
		*(.bss .bss.*)
		*(COMMON)
		. = ALIGN(32);
	} :data

	/DISCARD/ :
	{
		*(.comment) *(.note*) *(.eh_frame*) *(.gnu.attributes) *(.PPC.EMB.apuinfo)
	}
}
