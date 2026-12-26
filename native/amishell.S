| AMISHELL.EXE - an AmigaDOS shell in a window of its own, until EndCLI
	.text
	move.l 4.w,%a6
	lea dn(%pc),%a1
	moveq #37,%d0
	jsr -552(%a6)
	move.l %d0,%a6
	tst.l %d0
	beq.s 9f
	lea con(%pc),%a0
	move.l %a0,%d1
	move.l #1005,%d2
	jsr -30(%a6)
	tst.l %d0
	beq.s 9f
	move.l %d0,%d4
	move.l %d0,%d2
	moveq #0,%d3
	lea cmd(%pc),%a0
	move.l %a0,%d1
	jsr -222(%a6)			| Execute: commands from the window
	move.l %d4,%d1
	jsr -36(%a6)
9:	moveq #0,%d0
	rts
	.even
dn:	.asciz "dos.library"
con:	.asciz "CON:0/20/640/200/Amiga Shell  (EndCLI: volver a Windows)/CLOSE"
cmd:	.asciz ""
	.even
