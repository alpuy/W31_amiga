| a program's image starts with this: APPHDR in kernel/kern.h
	.section .text.start,"ax"
	.globl _start
_start:	moveq #20,%d0		| run from the Shell: not a program for it
	rts
	.ascii "W68A"
	.long __bss_start,_end,app_main,w68_api,w68_ds,w68_dsbase
	.word 0x030A,0
	.word __stack_size,__heap_size
