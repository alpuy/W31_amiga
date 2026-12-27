/* ramboot.h - a part of amiga.c: the Amiga starts from a disk image kept in
   memory. Two residents go through the reset in chip memory (Exec's
   KickMemPtr, KickTagPtr): the first takes the image's memory again as soon
   as there is any, the second puts itself before trackdisk.device: what is
   asked of DF0: comes from the image. Only once: the next reset is a usual
   one. What reads the drive by itself, without the system, does not see it. */
__asm__(
"	.text\n	.balign 4\n	.globl rb_code\nrb_code:\n"
/* the first: 104, after expansion.library */
"	.globl rb_one, rb_two, rb_dev\nrb_one:	movem.l %d2-%d7/%a2-%a6,-(%sp)\n"
"	moveq #0,%d0\n	move.l %d0,546(%a6)\n	move.l %d0,550(%a6)\n	move.l %d0,554(%a6)\n"
"	lea rb_data(%pc),%a5\n"
"	move.l (%a5),%a1\n	move.l 4(%a5),%d0\n	jsr -204(%a6)\n"            /* AllocAbs */
"	tst.l %d0\n	beq.s 2f\n"
"	move.l (%a5),%a0\n	move.l 4(%a5),%d1\n	lsr.l #2,%d1\n	moveq #0,%d0\n"
"1:	add.l (%a0)+,%d0\n	rol.l #1,%d0\n	subq.l #1,%d1\n	bne.s 1b\n"
"	cmp.l 8(%a5),%d0\n	bne.s 2f\n"
"	moveq #1,%d0\n	move.l %d0,12(%a5)\n"
"2:	movem.l (%sp)+,%d2-%d7/%a2-%a6\n	moveq #0,%d0\n	rts\n"
/* the second: 5, after trackdisk.device */
"rb_two:	movem.l %d2-%d7/%a2-%a6,-(%sp)\n"
"	lea rb_data(%pc),%a5\n	tst.l 12(%a5)\n	beq.s 1f\n"
"	lea rb_dev(%pc),%a0\n	lea 28(%a5),%a1\n	moveq #0,%d0\n	moveq #0,%d1\n	jsr -444(%a6)\n"      /* OpenDevice */
"	tst.l %d0\n	bne.s 1f\n"
"	move.l 28+24(%a5),16(%a5)\n"            /* io_Unit */
"	move.l 28+20(%a5),%a1\n	move.w #-30,%a0\n	lea rb_begin(%pc),%a2\n	move.l %a2,%d0\n	jsr -420(%a6)\n"  /* SetFunction: BeginIO */
"	move.l %d0,20(%a5)\n"
"	jsr -636(%a6)\n"                        /* CacheClearU */
"1:	movem.l (%sp)+,%d2-%d7/%a2-%a6\n	moveq #0,%d0\n	rts\n"
/* BeginIO: a1 the request */
"rb_begin:	move.l 24(%a1),%d0\n	cmp.l rb_data+16(%pc),%d0\n	bne.s 8f\n"
"	moveq #0,%d0\n	move.w 28(%a1),%d0\n	bclr #15,%d0\n"
"	cmp.w #20,%d0\n	beq.s 8f\n	cmp.w #21,%d0\n	bne.s 9f\n"       /* the change interrupts: its */
"8:	move.l rb_data+20(%pc),-(%sp)\n	rts\n"
"9:	movem.l %d2/%a2-%a3/%a5-%a6,-(%sp)\n"
"	move.l %a1,%a2\n	lea rb_data(%pc),%a5\n	move.l 4.w,%a6\n"
"	move.b #5,8(%a2)\n	clr.b 31(%a2)\n	clr.l 32(%a2)\n"
"	cmp.w #2,%d0\n	beq.s 20f\n	cmp.w #3,%d0\n	beq.s 20f\n	cmp.w #11,%d0\n	beq.s 20f\n"
"	cmp.w #9,%d0\n	beq.s 30f\n	cmp.w #13,%d0\n	beq.s 40f\n	cmp.w #18,%d0\n	beq.s 40f\n"
"	cmp.w #19,%d0\n	beq.s 50f\n	cmp.w #22,%d0\n	beq.s 60f\n"
"	tst.w %d0\n	beq.s 10f\n	cmp.w #16,%d0\n	beq.s 10f\n	cmp.w #17,%d0\n	beq.s 10f\n	cmp.w #23,%d0\n	bcs.s 90f\n"
"10:	move.b #-3,31(%a2)\n	bra.s 90f\n"            /* IOERR_NOCMD: raw tracks */
"20:	move.w %d0,%d2\n	move.l 36(%a2),%d0\n	move.l 44(%a2),%d1\n"
"	cmp.l 4(%a5),%d1\n	bhi.s 21f\n	move.l 4(%a5),%a0\n	suba.l %d1,%a0\n	cmp.l %a0,%d0\n	bls.s 22f\n"
"21:	move.b #-4,31(%a2)\n	bra.s 90f\n"            /* IOERR_BADLENGTH */
"22:	move.l %d0,32(%a2)\n	move.l (%a5),%a0\n	adda.l %d1,%a0\n	move.l 40(%a2),%a1\n"
"	cmp.w #2,%d2\n	beq.s 23f\n	exg %a0,%a1\n"
"23:	jsr -624(%a6)\n	jsr -636(%a6)\n	bra.s 90f\n"  /* CopyMem; what was read may be a program */
"30:	move.l 24(%a5),32(%a2)\n	move.l 36(%a2),24(%a5)\n	bra.s 90f\n"      /* the motor, as it was */
"40:	moveq #1,%d0\n	move.l %d0,32(%a2)\n	bra.s 90f\n"            /* one change; a 3.5 inch drive */
"50:	move.l #160,32(%a2)\n	bra.s 90f\n"
"60:	move.l 40(%a2),%a0\n	lea rb_geo(%pc),%a1\n	moveq #7,%d0\n"
"61:	move.l (%a1)+,(%a0)+\n	dbra %d0,61b\n"
"90:	btst #0,30(%a2)\n	bne.s 91f\n	move.l %a2,%a1\n	jsr -378(%a6)\n"        /* ReplyMsg */
"91:	movem.l (%sp)+,%d2/%a2-%a3/%a5-%a6\n	rts\n"
"	.balign 4\n"
"rb_geo:	.long 512,1760,80,22,2,11,1,0x00010000\n"
"rb_dev:	.asciz \"trackdisk.device\"\n	.balign 4\n"
"	.globl rb_name\nrb_name:	.asciz \"w31image1\"\n	.asciz \"w31image2\"\n	.balign 4\n"
"	.globl rb_data\nrb_data:	.space 28+56\n"  /* the image, its size, its sum, there, the unit, BeginIO, the motor; a request */
"	.globl rb_end\nrb_end:\n");
extern U8 rb_code[], rb_one[], rb_two[], rb_name[], rb_data[], rb_end[];
static U8 *rbmem, *rbexec;
#define RBSIZE 1200
static void rb_cancel(void)
{
    if (rbmem)
        FreeMem(rbmem, RBSIZE);
    if (rbexec)
        FreeMem(rbexec, 1024);
    rbmem = rbexec = 0;
}
/* the image is 901120 bytes at p, which stay there until the reset */
static long rb_ready(const U32 *p)
{
    U8 *m, *c;
    U32 s = 0;
    long i, k;
    rb_cancel();                        /* (MEMF_REVERSE: games have places of their own lower) */
    if (P(p) & 3 || !(rbexec = AllocMem(1024, 0x10002UL)) || !(m = AllocMem(RBSIZE, 0x50002UL)))
        return DKE_FULL;
    c = m + 128;
    for (i = 0; i < rb_end - rb_code; i++)
        c[i] = rb_code[i];
    for (i = 0; i < 901120L / 4; i++)
        s += p[i], s = s << 1 | s >> 31;
    L(c, rb_data - rb_code) = P(p), L(c, rb_data - rb_code + 4) = 901120UL, L(c, rb_data - rb_code + 8) = s;
    B(m, 8) = 10, W(m, 14) = 1, L(m, 16) = P(m), L(m, 20) = RBSIZE;     /* a MemList */
    for (k = 0; k < 2; k++) {
        U8 *r = m + 32 + 32 * k;        /* a Resident */
        L(m, 100 + 4 * k) = P(r);
        W(r, 0) = 0x4AFC, L(r, 2) = P(r), L(r, 6) = P(r + 26);
        B(r, 10) = 1, B(r, 11) = 1, B(r, 12) = 0, B(r, 13) = k ? 5 : 104;       /* RTF_COLDSTART */
        L(r, 14) = L(r, 18) = P(c + (rb_name - rb_code) + 10 * k);       /* (the ROM keeps one of each name) */
        L(r, 22) = P(c + ((k ? rb_two : rb_one) - rb_code));
    }
    L(m, 108) = 0;
    rbmem = m;
    return 0;
}
static void rb_set(void)                /* the last thing before ColdReboot */
{
    if (!rbmem)
        return;
    Forbid();
    L(Exec, 546) = P(rbmem), L(Exec, 550) = P(rbmem + 100);
    L(Exec, 554) = call(Exec, -612, 0, 0, 0, 0, 0, 0, 0);       /* SumKickData */
    if (!(call(Exec, -534, 0, 0, 0, 0, 0, P(Exec), 0) & 2)) {   /* TypeOfMem */
        /* ExecBase is in fast memory, which a reset takes away for a moment:
           the ROM would find none, and know nothing of the residents. It
           gets a copy in chip memory */
        U8 *e = rbexec;
        U16 sum = 0;
        long i;
        call(Exec, -120, 0, 0, 0, 0, 0, 0, 0);          /* Disable */
        for (i = 0; i < 632; i += 4)
            L(e, i) = L(Exec, i);
        L(e, 38) = ~P(e), W(e, 82) = 0;                 /* ChkBase, ChkSum */
        for (i = 34; i < 82; i += 2)
            sum += W(e, i);
        W(e, 82) = ~sum;
        __asm__ volatile("move.l %0,4.w" : : "d"(P(e)));
    }
    call(Exec, -636, 0, 0, 0, 0, 0, 0, 0);
}
