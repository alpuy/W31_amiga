	.text
	.globl ctx_switch
ctx_switch:			| (unsigned char **from, unsigned char *to)
	move.l %sp@(4),%a0
	move.l %sp@(8),%a1
	movem.l %d2-%d7/%a2-%a6,%sp@-
	move.l %sp,%a0@
	move.l %a1,%sp
	movem.l %sp@+,%d2-%d7/%a2-%a6
	rts
