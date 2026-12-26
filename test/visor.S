| Visor: shows what it was started with, the WBArgs' names or the command's
| words, and the beginning of each file Workbench's way gave it
	.text
	move.l 4.w,%a6
	sub.l %a1,%a1
	jsr -294(%a6)
	move.l %d0,%a3
	moveq #0,%d7
	moveq #0,%d5
	tst.l 172(%a3)
	bne.s 1f
	lea 92(%a3),%a0
	jsr -384(%a6)
	lea 92(%a3),%a0
	jsr -372(%a6)
	move.l %d0,%d7
1:	lea dn(%pc),%a1
	moveq #37,%d0
	jsr -552(%a6)
	move.l %d0,%a6
	lea con(%pc),%a0
	move.l %a0,%d1
	move.l #1005,%d2
	jsr -30(%a6)
	move.l %d0,%d4
	lea m0(%pc),%a0
	bsr out
	tst.l %d7
	bne.s 6f
	jsr -534(%a6)
	move.l %d0,%a0
	bsr out
	bra 3f
6:	lea m1(%pc),%a0
	bsr out
	move.l %d7,%a2
	move.l 28(%a2),%d6
	move.l 36(%a2),%a3
2:	move.l (%a3)+,%d1
	lea buf(%pc),%a0
	move.l %a0,%d2
	move.l #200,%d3
	jsr -402(%a6)
	lea buf(%pc),%a0
	bsr out
	lea sp_(%pc),%a0
	bsr out
	move.l (%a3)+,%a0
	bsr out
	lea nl(%pc),%a0
	bsr out
	tst.l %d5
	beq.s 7f
	move.l -8(%a3),%d1
	jsr -126(%a6)
	move.l %d0,%d5
	move.l -4(%a3),%d1
	move.l #1005,%d2
	jsr -30(%a6)
	move.l %d0,%a5
	move.l %d5,%d1
	jsr -126(%a6)
	move.l %a5,%d1
	beq.s 7f
	lea buf(%pc),%a0
	move.l %a0,%d2
	move.l #200,%d3
	jsr -42(%a6)
	lea buf(%pc),%a0
	clr.b (%a0,%d0.l)
	bsr out
	move.l %a5,%d1
	jsr -36(%a6)
7:	moveq #1,%d5
	subq.l #1,%d6
	bne 2b
3:	move.l #250,%d1
	jsr -198(%a6)
	move.l %d4,%d1
	jsr -36(%a6)
	tst.l %d7
	beq.s 4f
	move.l 4.w,%a6
	jsr -132(%a6)
	move.l %d7,%a1
	jsr -378(%a6)
4:	moveq #0,%d0
	rts
out:	move.l %a0,%d2
	moveq #-1,%d3
5:	addq.l #1,%d3
	tst.b (%a0)+
	bne.s 5b
	move.l %d4,%d1
	jmp -48(%a6)
dn:	.asciz "dos.library"
con:	.asciz "CON:0/20/640/190/Visor"
m0:	.asciz "Visor, un programa de Amiga. "
m1:	.asciz "Desde el icono:\n"
sp_:	.asciz " | "
nl:	.asciz "\n"
	.even
buf:	.space 204
