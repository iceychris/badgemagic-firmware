/* Same RAM budget as the badge has left for heap and stack, so the test runs
   out of memory where the firmware would */
ENTRY(_start)
MEMORY
{
	CODE (rx) : ORIGIN = 0x80000000, LENGTH = 1M
	RAM (rw) : ORIGIN = 0x80100000, LENGTH = 64K
}
SECTIONS
{
	.text : { KEEP(*(.init)) *(.text*) *(.rodata*) *(.srodata*) } > CODE
	.data : {
		*(.data*)
		. = ALIGN(8);
		PROVIDE(__global_pointer$ = . + 0x800);
		*(.sdata*)
	} > RAM
	.bss : { *(.sbss*) *(.bss*) *(COMMON) . = ALIGN(8); } > RAM
	PROVIDE(_heap_start = .);
	PROVIDE(_heap_end = . + HEAP_BYTES);
	PROVIDE(_stack_bottom = _heap_end);
	PROVIDE(_stack_top = _heap_end + STACK_BYTES);
}
