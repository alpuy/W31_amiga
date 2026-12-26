| RESTART.EXE - asks for the disk of a game that starts by itself, then resets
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
	move.l %d0,%d4
	beq.s 9f
	move.l %d4,%d1
	lea msg(%pc),%a0
	move.l %a0,%d2
	move.l #msge-msg,%d3
	jsr -48(%a6)
	move.l %d4,%d1
	lea buf(%pc),%a0
	move.l %a0,%d2
	moveq #40,%d3
	jsr -42(%a6)
	move.l %d0,%d5
	move.l %d4,%d1
	jsr -36(%a6)
	tst.l %d5
	ble.s 9f
	moveq #100,%d1
	jsr -198(%a6)
	move.l 4.w,%a6
	jmp -726(%a6)
9:	moveq #0,%d0
	rts
dn:	.asciz "dos.library"
con:	.asciz "CON:20/60/600/110/Restart Amiga/CLOSE"
msg:	.ascii "\n  The Amiga will restart.\n\n  To start a game from its floppy, put it in DF0: now.\n\n  Return: restart      Close this window: cancel "
msge:
buf:	.space 44
	.even
