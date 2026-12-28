// Entry for the QEMU virt machine: RAM starts at 0x80000000, nothing is set up
.section .init
.global _start
_start:
	.option push
	.option norelax
	la gp, __global_pointer$
	.option pop
	la sp, _stack_top
	call main
	call exit
