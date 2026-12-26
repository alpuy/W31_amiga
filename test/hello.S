| a small Amiga program: a window on the Workbench screen, text in its console, 6 seconds
	.text
_start:	move.l 4,%a6
	lea dosn(%pc),%a1
	moveq #37,%d0
	jsr -552(%a6)
	move.l %d0,%a5
	lea intn(%pc),%a1
	moveq #37,%d0
	jsr -552(%a6)
	move.l %d0,%a4
	move.l %a5,%a6
	jsr -60(%a6)
	move.l %d0,%d1
	lea msg(%pc),%a0
	move.l %a0,%d2
	moveq #msge-msg,%d3
	jsr -48(%a6)
	move.l %a4,%a6
	sub.l %a0,%a0
	lea tags(%pc),%a1
	jsr -606(%a6)
	move.l %d0,%d7
	move.l %a5,%a6
	move.l #300,%d1
	jsr -198(%a6)
	tst.l %d7
	beq.s 1f
	move.l %d7,%a0
	move.l %a4,%a6
	jsr -72(%a6)
1:	moveq #0,%d0
	rts
dosn:	.asciz "dos.library"
intn:	.asciz "intuition.library"
msg:	.ascii "Hello from a native Amiga program\n"
msge:
	.even
tags:	.long 0x80000064,100,0x80000065,60,0x80000066,400,0x80000067,80
	.long 0x80000082,1,0x80000083,1,0x80000084,1,0
	.long 0
