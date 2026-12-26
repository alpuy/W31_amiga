	.text
	move.l 4.w,%a6
	lea dn(%pc),%a1
	moveq #0,%d0
	jsr -552(%a6)
	move.l %d0,%a6
	lea entry(%pc),%a0
	lea tags(%pc),%a1
	move.l %a0,4(%a1)
	move.l %a1,%d1
	jsr -498(%a6)
2:	move.l #5000,%d1
	jsr -198(%a6)
	bra.s 2b
entry:	move.l 4.w,%a6
	lea n(%pc),%a1
	moveq #0,%d0
	jsr -552(%a6)
	move.l %d0,%a6
	moveq #0,%d0
	moveq #0,%d1
	jsr -42(%a6)
	rts
	.even
tags:	.long 0x800003EB,0,0x800003F3,8192,0
n:	.asciz "workbench.library"
dn:	.asciz "dos.library"
	.even
