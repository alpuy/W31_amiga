/* amiga.c - struct sysif on AmigaOS 3.x: a hires laced screen of 16
   colours whose bitmap the display driver draws in directly, Intuition's
   input, the pointer as a sprite, dos.library's files and programs.
   No system headers: calls by library offset, structures by field offset
   (Amiga ROM Kernel Reference Manuals; NDK 3.1 autodocs and includes). */
#include "sysif.h"
typedef unsigned char U8;
typedef unsigned short U16;
typedef unsigned long U32;
#define L(p, o) (*(U32 *)((U8 *)(p) + (o)))
#define W(p, o) (*(U16 *)((U8 *)(p) + (o)))
#define B(p, o) (*((U8 *)(p) + (o)))

/* ---- start and end ---- */
__asm__(
"	.section .text.start,\"ax\"\n"
"	.globl _start\n"
"_start:	movem.l %d2-%d7/%a2-%a6,-(%sp)\n"
"	lea __bss_start,%a0\n	lea _end,%a1\n"
"1:	cmp.l %a1,%a0\n	bcc.s 2f\n	clr.l (%a0)+\n	bra.s 1b\n"
"2:	move.l %sp,ami_sp\n"
"	jsr ami_init\n"
"	tst.l %d0\n	beq.s ami_done\n"
"	move.l %d0,%sp\n"                   /* its own stack */
"	jsr ami_run\n"
"	.globl ami_done\n"
"ami_done:	move.l ami_sp,%sp\n"
"	jsr ami_close\n"
"	movea.l %d0,%a0\n	tst.l %d0\n"
"	movem.l (%sp)+,%d2-%d7/%a2-%a6\n"
"	bne.s 1f\n	rts\n1:	jmp (%a0)\n"
/* Windows again: this runs from a piece of memory of its own. The program
   goes, and the one just loaded starts in its place, called by who
   called this one */
"	.balign 4\n	.globl again_code\nagain_code:	move.l %a6,-(%sp)\n"
"	movea.l again_data(%pc),%a6\n	move.l again_data+4(%pc),%d1\n	jsr -156(%a6)\n"        /* UnLoadSeg */
"	movea.l %a6,%a1\n	movea.l 4.w,%a6\n	jsr -414(%a6)\n"           /* CloseLibrary */
"	movea.l (%sp)+,%a6\n	movea.l again_data+8(%pc),%a0\n	moveq #0,%d0\n	jmp (%a0)\n"
"	.balign 4\n	.globl again_data\nagain_data:	.long 0,0,0\n"
"	.text\n"
/* long lvo(base, offset, long r[10]): d0-d5, a0-a3 */
"	.globl lvo\n"
"lvo:	movem.l %d2-%d7/%a2-%a6,-(%sp)\n"
"	move.l 48(%sp),%a6\n	move.l %a6,%a4\n	add.l 52(%sp),%a4\n"
"	move.l 56(%sp),%a5\n	movem.l (%a5),%d0-%d5/%a0-%a3\n"
"	jsr (%a4)\n"
"	movem.l (%sp)+,%d2-%d7/%a2-%a6\n	rts\n");
__asm__(
"	.text\n"
/* long orig(fn, U32 r[15]): fn with d0-d7, a0-a4, a6 */
"	.globl orig\norig:	movem.l %d2-%d7/%a2-%a6,-(%sp)\n"
"	move.l 52(%sp),%a5\n	pea 1f\n	move.l 52(%sp),-(%sp)\n"
"	movem.l (%a5),%d0-%d7/%a0-%a4\n	move.l 56(%a5),%a6\n	rts\n"
"1:	movem.l (%sp)+,%d2-%d7/%a2-%a6\n	rts\n"
/* where workbench.library's functions come (apps_patch's stubs), the
   function's number on the stack; in the caller's process */
"	.globl apphook\napphook:	movem.l %d0-%d7/%a0-%a6,-(%sp)\n"
"	move.l %sp,-(%sp)\n	move.l 64(%sp),-(%sp)\n	jsr app_hook\n	addq.l #8,%sp\n"
"	move.l %d0,(%sp)\n	movem.l (%sp)+,%d0-%d7/%a0-%a6\n	addq.l #4,%sp\n	rts\n");
__asm__(
"	.text\n	.globl expose\nexpose:	movem.l %d0-%d7/%a0-%a6,-(%sp)\n"
"	move.l %a1,-(%sp)\n	move.l %a2,-(%sp)\n	jsr exposed\n	addq.l #8,%sp\n"
"	movem.l (%sp)+,%d0-%d7/%a0-%a6\n	rts\n");
extern void expose(void);
__asm__(
"	.text\n	.globl openhook\nopenhook:	movem.l %d0-%d7/%a0-%a6,-(%sp)\n"
"	move.l %sp,-(%sp)\n	move.l 64(%sp),-(%sp)\n	jsr open_hook\n	addq.l #8,%sp\n"
"	move.l %d0,(%sp)\n	movem.l (%sp)+,%d0-%d7/%a0-%a6\n	addq.l #4,%sp\n	rts\n");
extern void openhook(void);
extern long orig(U32 fn, U32 *r);
extern void apphook(void);
extern long lvo(void *base, long off, U32 *r);
extern void ami_done(void);
U32 ami_sp;
/* the last calls Windows' own process made, for watch() to tell: in memory
   only, as writing them would change the times */
#define NTRACE 128                      /* (a power of 2) */
typedef struct { U32 from, base, d1, a0; short off; U16 beat, times; U16 done; } TRACE;
static TRACE trace[NTRACE];
static U32 ntrace;
static volatile U16 beat;               /* watch()'s, 5 a second */
static U32 traced;                      /* the process, 0 not yet */
static long __attribute__((noinline)) call(void *b, long o, U32 d0, U32 d1, U32 d2, U32 d3, U32 a0, U32 a1, U32 a2)
{
    U32 r[10], from = (U32)__builtin_return_address(0);
    TRACE *t = 0;
    long v;
    r[0] = d0, r[1] = d1, r[2] = d2, r[3] = d3, r[4] = r[5] = 0, r[6] = a0, r[7] = a1, r[8] = a2, r[9] = 0;
    /* (GetSysTime and GetMsg are most of them) */
    if (traced && *(U32 *)(*(U32 *)4 + 276) == traced && o != -66 && o != -372) {
        t = &trace[(ntrace - 1) & (NTRACE - 1)];
        if (t->from != from || t->off != o || t->d1 != d1) {
            t = &trace[ntrace++ & (NTRACE - 1)];
            t->from = from, t->base = (U32)b, t->off = o, t->d1 = d1, t->times = 0;
        }
        t->a0 = a0, t->beat = beat, t->times++, t->done = 0;
    }
    v = lvo(b, o, r);
    if (t)
        t->done = 1;
    return v;
}
static void *Exec, *Dos, *Int, *Gfx, *Key, *Timer, *Icon;
#define P(x) ((U32)(x))
#define AllocMem(n, f) ((void *)call(Exec, -198, P(n), f, 0, 0, 0, 0, 0))
#define FreeMem(p, n) call(Exec, -210, P(n), 0, 0, 0, 0, P(p), 0)
#define AvailMem(f) ((U32)call(Exec, -216, 0, f, 0, 0, 0, 0, 0))
#define OpenLib(n, v) ((void *)call(Exec, -552, v, 0, 0, 0, 0, P(n), 0))
#define CloseLib(l) call(Exec, -414, 0, 0, 0, 0, 0, P(l), 0)
#define FindTask(n) ((void *)call(Exec, -294, 0, 0, 0, 0, 0, P(n), 0))
#define GetMsg(p) ((void *)call(Exec, -372, 0, 0, 0, 0, P(p), 0, 0))
#define ReplyMsg(m) call(Exec, -378, 0, 0, 0, 0, 0, P(m), 0)
#define WaitPort(p) call(Exec, -384, 0, 0, 0, 0, P(p), 0, 0)
#define Wait(s) ((U32)call(Exec, -318, s, 0, 0, 0, 0, 0, 0))
#define SetSignal(n, m) call(Exec, -306, n, m, 0, 0, 0, 0, 0)
#define CreateMsgPort() ((void *)call(Exec, -666, 0, 0, 0, 0, 0, 0, 0))
#define DeleteMsgPort(p) call(Exec, -672, 0, 0, 0, 0, P(p), 0, 0)
#define CreateIORequest(p, n) ((void *)call(Exec, -654, n, 0, 0, 0, P(p), 0, 0))
#define DeleteIORequest(r) call(Exec, -660, 0, 0, 0, 0, P(r), 0, 0)
#define OpenDevice(n, u, r) call(Exec, -444, u, 0, 0, 0, P(n), P(r), 0)
#define CloseDevice(r) call(Exec, -450, 0, 0, 0, 0, 0, P(r), 0)
#define SendIO(r) call(Exec, -462, 0, 0, 0, 0, 0, P(r), 0)
#define DoIO(r) call(Exec, -456, 0, 0, 0, 0, 0, P(r), 0)
#define CheckIO(r) call(Exec, -468, 0, 0, 0, 0, 0, P(r), 0)
#define WaitIO(r) call(Exec, -474, 0, 0, 0, 0, 0, P(r), 0)
#define AbortIO(r) call(Exec, -480, 0, 0, 0, 0, 0, P(r), 0)
#define DOS(o, a, b, c) call(Dos, o, 0, P(a), P(b), P(c), 0, 0, 0)
#define Open(n, m) DOS(-30, n, m, 0)
#define Close(f) DOS(-36, f, 0, 0)
#define Read(f, b, n) DOS(-42, f, b, n)
#define Write(f, b, n) DOS(-48, f, b, n)
#define Seek(f, o, m) DOS(-66, f, o, m)
#define DeleteFile(n) DOS(-72, n, 0, 0)
#define Rename(a, b) DOS(-78, a, b, 0)
#define SetComment(a, b) DOS(-180, a, b, 0)
#define SetProtection(a, b) DOS(-186, a, b, 0)
#define SetFileDate(a, b) DOS(-396, a, b, 0)
#define Lock(n) DOS(-84, n, -2, 0)
#define UnLock(l) DOS(-90, l, 0, 0)
#define Examine(l, f) DOS(-102, l, f, 0)
#define ExNext(l, f) DOS(-108, l, f, 0)
#define Info(l, i) DOS(-114, l, i, 0)
#define CreateDir(n) DOS(-120, n, 0, 0)
#define CurrentDir(l) DOS(-126, l, 0, 0)
#define IoErr() DOS(-132, 0, 0, 0)
#define DateStamp(d) DOS(-192, d, 0, 0)
#define NameFromLock(l, b, n) DOS(-402, l, b, n)
#define SystemTags(c, t) DOS(-606, c, t, 0)
#define LoadSeg(n) DOS(-150, n, 0, 0)
#define UnLoadSeg(s) DOS(-156, s, 0, 0)
#define Delay(t) DOS(-198, t, 0, 0)
#define DupLock(l) DOS(-96, l, 0, 0)
#define ParentDir(l) DOS(-210, l, 0, 0)
#define SameLock(a, b) DOS(-420, a, b, 0)
#define CreateNewProc(t) DOS(-498, t, 0, 0)
#define Forbid() call(Exec, -132, 0, 0, 0, 0, 0, 0, 0)
#define Permit() call(Exec, -138, 0, 0, 0, 0, 0, 0, 0)
#define PutMsg(p, m) call(Exec, -366, 0, 0, 0, 0, P(p), P(m), 0)
#define GetDiskObject(n) ((U8 *)call(Icon, -78, 0, 0, 0, 0, P(n), 0, 0))
#define FreeDiskObject(o) call(Icon, -90, 0, 0, 0, 0, P(o), 0, 0)
#define GetProgramDir() DOS(-600, 0, 0, 0)
#define LockDosList(f) DOS(-654, f, 0, 0)
#define UnLockDosList(f) DOS(-660, f, 0, 0)
#define AttemptLockDosList(f) ((U32)DOS(-666, f, 0, 0))
#define AssignLock(n, l) DOS(-612, n, l, 0)
#define Inhibit(n, f) DOS(-726, n, f, 0)
#define NextDosEntry(d, f) DOS(-690, d, f, 0)

static void *self, *wbmsg, *stack, *tport, *treq, *scr, *win, *chip, *ptrchip, *ptrobj, *pool;
static U32 poolsize, oldwp = 1, basesec;
static U8 bitmap[40], pbm[40];
#define STACK 32768L
#define SCRW 640L
static long scrh = 480;
#define SCRH scrh

static long len(const char *s) { long n = 0; while (s[n]) n++; return n; }
static char *cpy(char *d, const char *s) { while ((*d = *s++) != 0) d++; return d; }
static int up(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }

static long logging;
static void a_log(const char *s)
{
    long f;
    if (!logging)
        return;
    f = Open("PROGDIR:w16.log", 1004);
    if (!f)
        return;
    Seek(f, 0, 1);
    Write(f, s, len(s));
    Close(f);
}
static void lognum(const char *s, U32 v)
{
    char t[12], *p = t + 11;
    if (!logging)
        return;
    *p = 0, *--p = '\n';
    do
        *--p = '0' + v % 10;
    while ((v /= 10) != 0 && p > t);
    a_log(s);
    a_log(p);
}

static volatile U16 alive;              /* the beat of the last look for input (watch.h) */
static volatile U8 watchask;            /* Ctrl+Alt+Help */

/* ---- drives: C: this program's directory, D: SYS:, E: RAM:, A: DF0:,
   F: and on the other volumes mounted at the start ---- */
#define NDRV 26
static char drv[NDRV][64];
static U8 on[NDRV];                     /* a letter in use now */
static U32 vols[NDRV];                  /* what is in it: its volume */
static U32 *dreq;                       /* Disk menu's work (below) */
static void *dport;
static long ddrive;
static U32 changed;                     /* drives changed, for SE_DISK */

static U32 locktask(const char *n)
{
    long l = Lock(n);
    U32 t = 0;
    if (l) {
        t = L(l << 2, 12);              /* fl_Task */
        UnLock(l);
    }
    return t;
}
static int same_name(const char *a, const char *b)
{
    while (*a && up((U8)*a) == up((U8)*b))
        a++, b++;
    return *a == *b;
}
/* the volumes there are now: what is in A: and B:, a letter for each of the
   others. A letter stays its volume's while it is away. */
static U8 pc[2], cross[2];
static void pcross(int d);
static U32 pf_dev(int d), pf_task(int d);
static U32 anode[8];                    /* ADF0: to ADF7:'s nodes (native/adfdisk.c) */
static U8 image[NDRV];                  /* a drive's unit there + 1 */
static void volumes(void)
{
    U8 unit[16];
    static char name[16][34];
    static U32 node[16];
    static U32 fixed[3];
    U32 d, e, fl[2], cd[2] = { 0, 0 }, in[2] = { 0, 0 };
    U8 seen[NDRV];
    long n = 0, i, k;
    if (!fixed[1])
        for (i = 0; i < 3; i++)
            fixed[i] = locktask(drv[2 + i]);
    fl[0] = fl[1] = 0;
    for (d = LockDosList(4 | 1), e = d; (e = NextDosEntry(e, 4)) != 0; ) {     /* devices */
        U8 *b = (U8 *)(L(e, 40) << 2);
        if (b[0] == 3 && up(b[1]) == 'D' && up(b[2]) == 'F' && (b[3] == '0' || b[3] == '1')) {
            k = b[3] - '0';
            fl[k] = L(e, 8);
            cpy(drv[k], k ? "DF1:" : "DF0:");
            on[k] = 1;
        }
        if (b[0] == 3 && up(b[1]) == 'P' && up(b[2]) == 'C' && (b[3] == '0' || b[3] == '1'))
            if (e != pf_dev(b[3] - '0'))
                cd[b[3] - '0'] = L(e, 8);
    }
    cross[0] = cd[0] != 0, cross[1] = cd[1] != 0;
    for (k = 0; k < 2; k++)
        if (cross[k] && pc[k])          /* CrossDOS has just started */
            pcross(k);
    UnLockDosList(4 | 1);
    for (d = LockDosList(8 | 1), e = d; (e = NextDosEntry(e, 8)) != 0; ) {     /* volumes */
        U8 *b = (U8 *)(L(e, 40) << 2);
        U32 t = L(e, 8);
        if (!t || b[0] > 30 || t == pf_task(0) || t == pf_task(1))      /* not in a drive now; ours */
            continue;
        if (t == fl[0] || t == fl[1]) {
            in[t == fl[0] ? 0 : 1] = e ^ L(e, 40);
            continue;
        }
        if (t == cd[0] || t == cd[1]) { /* CrossDOS has the disk */
            k = t != cd[0];
            in[k] = e ^ L(e, 40);
            cpy(drv[k], k ? "PC1:" : "PC0:");
            continue;
        }
        if (t == fixed[0] || t == fixed[1] || t == fixed[2] || n == 16)
            continue;
        for (i = 0; i < b[0]; i++)
            name[n][i] = b[1 + i];
        name[n][i] = ':', name[n][i + 1] = 0;
        for (k = 0; k < 8 && !(anode[k] && L(anode[k], 8) == t); k++)
            ;
        unit[n] = k < 8 ? k + 1 : 0;
        if (k < 8)                      /* an image: by the drive, two may have one name */
            cpy(name[n], "ADF0:"), name[n][3] += (char)k;
        node[n++] = e ^ L(e, 40);
    }
    UnLockDosList(8 | 1);
    for (k = 0; k < 2; k++)
        if (!pc[k] && in[k] != vols[k])
            vols[k] = in[k], changed |= 1UL << k;
    for (i = 0; i < NDRV; i++)
        seen[i] = 0;
    for (i = 0; i < n; i++) {
        for (k = 5; k < NDRV && !(drv[k][0] && same_name(drv[k], name[i])); k++)
            ;
        if (k == NDRV) {
            for (k = 5; k < NDRV && drv[k][0]; k++)
                ;
            if (k == NDRV)
                for (k = 5; k < NDRV && (on[k] || seen[k]); k++)
                    ;
            if (k == NDRV)
                continue;
            cpy(drv[k], name[i]);
        } else if (seen[k])             /* two of one name: the first */
            continue;
        seen[k] = 1, image[k] = unit[i];
        if (!on[k] || vols[k] != node[i])
            on[k] = 1, vols[k] = node[i], changed |= 1UL << k;
    }
    for (k = 5; k < NDRV; k++)
        if (on[k] && !seen[k])
            on[k] = 0, vols[k] = 0, changed |= 1UL << k;
}
/* has any come or gone? Only looks at the list, so it can be often */
static U32 volsum;
static void pcpoll(void);
static void volumes_poll(void)
{
    U32 d = AttemptLockDosList(8 | 1), e, h = 1;
    if (d <= 1)
        return;
    for (e = d; (e = NextDosEntry(e, 8)) != 0; )
        if (L(e, 8))
            h = h * 33 + (e ^ L(e, 8) ^ (L(e, 40) << 3));
    UnLockDosList(8 | 1);
    if (h != volsum)
        volsum = h, volumes();
    if (scr)
        pcpoll();
}
/* the disk images: ADFDISK.EXE's process is asked (its ASK), and started if
   it is not there. op 0 only tells the drives; 1 path in: the unit; 2 out */
static const char *base(const char *p);
typedef struct {
    U32 msg[5];
    long op, unit;
    const char *path;
    long answer;
    U32 node[8], in[8], id[11];
} ASK;
static U32 adfid[11];                   /* the last one's name and date */
#define AdfPort() call(Exec, -390, 0, 0, 0, 0, 0, P("W31 disk images"), 0)
static long adf(long op, const char *p, long unit)
{
    static ASK a;
    char b[140];
    U32 t[10], port, rp, i, k = 0;
    long seg;
    port = AdfPort();
    if (!port && op == 1) {
        cpy(cpy(b, base(drv[2])[0] ? drv[2] : "PROGDIR:"), base(drv[2])[0] ? "/WINDOWS/ADFDISK.EXE" : "WINDOWS/ADFDISK.EXE");
        seg = LoadSeg(b);
        if (!seg)
            return DKE_ERROR;
        t[k++] = 0x800003E9UL, t[k++] = seg;    /* NP_Seglist; it stays */
        t[k++] = 0x800003EAUL, t[k++] = 0;
        t[k++] = 0x800003F3UL, t[k++] = 4096;
        t[k++] = 0x800003F4UL, t[k++] = P("ADFDISK");
        t[k++] = 0x800003F5UL, t[k++] = 5;      /* NP_Priority */
        t[k] = 0;
        if (!CreateNewProc(t)) {
            UnLoadSeg(seg);
            return DKE_ERROR;
        }
        for (i = 0; i < 50 && !(port = AdfPort()); i++)
            Delay(2);
    }
    if (!port)
        return DKE_NODRIVE;
    rp = P(CreateMsgPort());
    if (!rp)
        return DKE_ERROR;
    a.op = op, a.path = p, a.unit = unit, a.answer = DKE_NODRIVE;
    B(a.msg, 8) = 5, L(a.msg, 14) = rp, W(a.msg, 18) = sizeof a;
    PutMsg(port, a.msg);
    while (!GetMsg(rp))
        WaitPort(rp);
    DeleteMsgPort(rp);
    for (i = 0; i < 8; i++)
        anode[i] = a.node[i];
    for (i = 0; i < 11; i++)
        adfid[i] = a.id[i];
    return a.answer;
}
static void drives(void)
{
    long l;
    l = GetProgramDir();
    if (!l || !NameFromLock(l, drv[2], 60))
        cpy(drv[2], "SYS:");
    cpy(drv[3], "SYS:");
    cpy(drv[4], "RAM:");
    on[2] = on[3] = on[4] = 1;
    adf(0, 0, 0);                       /* those of before, if any */
    volumes_poll();
    changed = 0;
}

#include "dosname.h"
static U8 fibs[3][264] __attribute__((aligned(4)));
/* X:\DIR\FILE as an AmigaDOS path; names with ~ are looked for */
static char pb[2][400];
/* The last names found, for 2 seconds: a program opens a file several times
   over. A short name comes from the long one alone (dosname), so that an old
   answer is never another file's */
static struct { char dir[284], as[16], real[108]; U16 at; } known[4];
static long known_at;
static long same(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}
/* AmigaDOS takes no more than 255 letters in a name: what is before them
   gets one of its own (an assign), until the next path is asked for */
static U8 longp[2];
static char longn[] = "W31LONG0:";
static void unlong(int k)
{
    if (longp[k]) {
        longn[7] = '0' + k, longn[8] = 0;
        AssignLock(longn, 0);
        longp[k] = 0;
    }
}
static char *path(const char *p, int k)
{
    char *o, *b = pb[k];
    long d = up(*p) - 'A';
    unlong(k);
    if (!k)
        unlong(1);
    if (d < 0 || d >= NDRV || !drv[d][0])
        return cpy(b, "NIL:x"), b;
    o = cpy(b, d < 2 && pc[d] && pf_dev((int)d) ? (d ? "PC1:" : "PC0:") : drv[d]);
    p += 2;
    while (*p) {
        char c[108], *start;
        long n = 0, tilde = 0;
        while (*p == '\\' || *p == '/')
            p++;
        while (*p && *p != '\\' && *p != '/') {
            if (n < 107)
                c[n++] = *p;
            if (*p == '~')
                tilde = 1;
            p++;
        }
        c[n] = 0;
        if (!n)
            break;
        start = o;
        if (tilde && n < 16) {
            long l, j;
            char m[16];
            for (j = 0; j < n; j++)
                c[j] = up(c[j]);
            for (j = 0; j < 4; j++)
                if (!longp[k] && known[j].as[0] && (U16)(beat - known[j].at) < 10 && same(known[j].as, c) && same(known[j].dir, b))
                    break;
            l = j < 4 ? 0 : Lock(b);
            if (j < 4)
                cpy(c, known[j].real);
            if (l) {
                if (Examine(l, fibs[2]))
                    while (ExNext(l, fibs[2])) {
                        long i;
                        dosname((char *)fibs[2] + 8, m);
                        for (i = 0; m[i] && m[i] == up(c[i]); i++)
                            ;
                        if (!m[i] && !c[i]) {
                            j = known_at++ & 3;
                            if (!longp[k] && o - b < 284)
                                cpy(known[j].dir, b), cpy(known[j].as, c), cpy(known[j].real, (char *)fibs[2] + 8), known[j].at = beat;
                            cpy(c, (char *)fibs[2] + 8);
                            break;
                        }
                    }
                UnLock(l);
            }
        }
        if (o[-1] != ':' && o[-1] != '/')
            *o++ = '/';
        (void)start;
        if (o - b + len(c) > 240) {
            long l;
            if (o[-1] == '/')
                o[-1] = 0;
            l = Lock(b);
            longn[7] = '0' + k, longn[8] = 0;
            if (l && AssignLock(longn, l))
                longp[k] = 1, o = cpy(b, longn), *o++ = ':', *o = 0;
            else {                      /* it is not there: neither what follows */
                if (l)
                    UnLock(l);
                cpy(b + len(b), "/x");
                return b;
            }
        }
        o = cpy(o, c);
    }
    return b;
}

static void civil(U32 days, long *y, long *m, long *d)     /* days since 1978 */
{
    static const U8 ml[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    *y = 1978;
    for (;;) {
        U32 n = (*y & 3) ? 365 : 366;
        if (days < n)
            break;
        days -= n, ++*y;
    }
    for (*m = 1; ; ++*m) {
        U32 n = ml[*m - 1] + (*m == 2 && !(*y & 3));
        if (days < n)
            break;
        days -= n;
    }
    *d = days + 1;
}

/* SYSTEM.INI [Amiga]: DisplayID=0x... another screen mode, Memory=n the
   most KB Windows takes */
static U32 setting(const char *key, long base)
{
    static char b[4096];
    long f = Open(path("C:\\WINDOWS\\SYSTEM.INI", 0), 1005), n, i, k;
    U32 v = 0;
    if (!f)
        return 0;
    n = Read(f, b, 4095);
    Close(f);
    if (n < 0)
        n = 0;
    b[n] = 0;
    for (i = 0; i < n; i++) {
        for (k = 0; key[k] && up(b[i + k]) == up(key[k]); k++)
            ;
        if (!key[k] && (!i || b[i - 1] == '\n')) {
            for (i += k; i < n && b[i] > ' '; i++) {
                int c = up(b[i]);
                if (c == 'X') v = 0;
                else if (c >= '0' && c <= '9') v = v * base + c - '0';
                else if (c >= 'A' && c <= 'F') v = v * base + c - 'A' + 10;
            }
            return v;
        }
    }
    return 0;
}

#include "pcdisk.h"
static U32 pf_dev(int d) { return pf.dev[d]; }
static U32 pf_task(int d) { return pf.port[d]; }

/* ---- files ---- */
static long a_isdir(const char *p)
{
    int d = pcd(p);
    FATENT e;
    long l, r = 0;
    if (d >= 0)
        return FS(fat_stat(d, p + 2, &e)) && e.attr & 0x10;
    l = Lock(path(p, 0));
    if (!l)
        return 0;
    if (Examine(l, fibs[0]))
        r = (long)L(fibs[0], 4) > 0;
    UnLock(l);
    return r;
}
static long amiga_list(void);
static long a_open(const char *p, long m)
{
    long f = len(p);
    if (f > 7 && p[f - 7] == '\\' && up(p[f - 6]) == 'A' && up(p[f - 5]) == 'M' && up(p[f - 4]) == 'I' &&
        up(p[f - 3]) == 'G' && up(p[f - 2]) == 'A' && p[f - 1] == '$')
        return amiga_list();
    if (pcd(p) >= 0)
        return FS(fat_open(pcd(p), p + 2, m == 3));
    f = Open(path(p, 0), m == 3 ? 1006 : 1005);
    return f ? f : -1;
}
static long a_close(long h) { return h >= FAT_H0 ? FS(fat_close(h)) : Close(h); }
static long a_read(long h, void *b, long n) { return h >= FAT_H0 ? pused = a_ticks(), FS(fat_read(h, b, n)) : Read(h, b, n); }
static long a_write(long h, const void *b, long n) { return h >= FAT_H0 ? pused = a_ticks(), FS(fat_write(h, b, n)) : n ? Write(h, b, n) : 0; }
static long a_seek(long h, long o, long w)
{
    long r;
    if (h >= FAT_H0)
        return FS(fat_seek(h, o, (int)w));
    r = Seek(h, o, w - 1);
    if (r < 0)
        return -1;
    return w == 0 ? o : Seek(h, 0, 0);
}
static long err(long ok)
{
    known[0].as[0] = known[1].as[0] = known[2].as[0] = known[3].as[0] = 0;      /* (deleted, renamed) */
    long e;
    if (ok)
        return 0;
    e = IoErr();
    return e == 205 || e == 218 ? 2 : e == 204 ? 3 : 5;
}
static long a_unlink(const char *p) { return pcd(p) >= 0 ? FS(fat_unlink(pcd(p), p + 2)) : err(DeleteFile(path(p, 0))); }
static long a_rename(const char *a, const char *b)
{
    if (pcd(a) >= 0 || pcd(b) >= 0)
        return pcd(a) != pcd(b) ? 17 : FS(fat_rename(pcd(a), a + 2, b + 2));
    path(a, 0); path(b, 1); 
    return err(Rename(pb[0], pb[1]));
}
static long a_mkdir(const char *p)
{
    long l;
    if (pcd(p) >= 0)
        return FS(fat_mkdir(pcd(p), p + 2));
    l = CreateDir(path(p, 0));
    if (!l)
        return err(0);
    UnLock(l);
    return 0;
}
static long a_rmdir(const char *p) { return pcd(p) >= 0 ? FS(fat_rmdir(pcd(p), p + 2)) : a_isdir(p) ? err(DeleteFile(pb[0])) : 3; }
#define NFIND 16
static struct { U32 fib[66]; long lock; } fnd[NFIND] __attribute__((aligned(4)));
/* dir: the directory's lock */
static void entry(U32 *b, long dir, SYSFIND *f)
{
    long y, m, d, n;
    char *s = (char *)b + 8;
    dosname(s, f->name);
    for (n = 0; n < 107 && s[n]; n++)
        f->real[n] = s[n];
    f->real[n] = 0;
    f->attr = (long)b[1] > 0 ? 0x10 : 0x20;
    f->prot = b[29] & 0xFF;
    if (b[29] & 5)                      /* delete or write forbidden */
        f->attr |= 1;
    n = len(s);
    if (dir && n > 5 && s[n - 5] == '.' && up(s[n - 4]) == 'I' && up(s[n - 3]) == 'N' && up(s[n - 2]) == 'F' && up(s[n - 1]) == 'O')
    {                                   /* Workbench's icons: hidden, but one
                                           without its file is a program's */
        long old = CurrentDir(dir), l;
        s[n - 5] = 0;
        l = Lock(s);
        s[n - 5] = '.';
        CurrentDir(old);
        if (l)
            UnLock(l), f->attr |= 2;
    }
    f->size = b[31];
    civil(b[33], &y, &m, &d);
    f->date = y < 1980 ? 0x21 : ((y - 1980) << 9) | (m << 5) | d;
    f->time = ((b[34] / 60) << 11) | ((b[34] % 60) << 5) | (b[35] / 100);
}
static long fnext(int i, SYSFIND *f)
{
    if (!ExNext(fnd[i].lock, fnd[i].fib)) {
        UnLock(fnd[i].lock);
        fnd[i].lock = 0;
        return 0;
    }
    entry(fnd[i].fib, fnd[i].lock, f);
    return 1;
}
static long a_stat(const char *p, SYSFIND *f)
{
    FATENT e;
    long l, dir, r = 0;
    if (pcd(p) >= 0) {
        if (!FS(fat_stat(pcd(p), p + 2, &e)))
            return 0;
        pcentry(&e, f);
        return 1;
    }
    l = Lock(path(p, 0));
    if (!l)
        return 0;
    if (Examine(l, fibs[0])) {
        dir = ParentDir(l);
        entry((U32 *)fibs[0], dir, f);
        if (dir)
            UnLock(dir);
        r = 1;
    }
    UnLock(l);
    return r;
}
/* (the protection last: it may forbid the rest) */
static long a_likeness(const char *from, const char *to)
{
    long l, ok;
    U32 *b = (U32 *)fibs[0];
    static SYSFIND s;
    if (pcd(from) >= 0 || pcd(to) >= 0) {       /* only the date goes from one to the other */
        if (!a_stat(from, &s))
            return 2;
        if (pcd(to) >= 0)
            return FS(fat_setdate(pcd(to), to + 2, s.date, s.time));
        {
            U32 t[3], y = 1978 + 2, m = s.date >> 5 & 15, d = 730;      /* 1 January 1980 */
            for (; y < 1980 + (s.date >> 9); y++)
                d += y & 3 ? 365 : 366;
            for (; m > 1; m--)
                d += m - 1 == 2 ? (y & 3 ? 28 : 29) : (0xAD5 >> (m - 2) & 1) ? 31 : 30;
            t[0] = d + (s.date & 31) - 1, t[1] = (s.time >> 11) * 60 + (s.time >> 5 & 63), t[2] = (s.time & 31) * 100;
            return SetFileDate(path(to, 1), t) ? 0 : 5;
        }
    }
    l = Lock(path(from, 0));
    if (!l)
        return err(0);
    ok = Examine(l, fibs[0]);
    UnLock(l);
    if (!ok)
        return err(0);
    path(to, 1);
    ok = SetComment(pb[1], (char *)fibs[0] + 144);
    ok &= SetFileDate(pb[1], b + 33);
    ok &= SetProtection(pb[1], b[29]);
    return ok ? 0 : 5;
}
/* read-only: neither written nor deleted; archive: the bit is 0 when the
   file is to be kept yet */
static long a_setattr(const char *p, long a)
{
    long l, ok, v;
    if (pcd(p) >= 0)
        return FS(fat_setattr(pcd(p), p + 2, !(a & SP_SET) ? a : (a & (SP_DELETE | SP_WRITE) ? 1 : 0) | (a & SP_ARCHIVE ? 0 : 0x20)));
    l = Lock(path(p, 0));
    if (!l)
        return err(0);
    ok = Examine(l, fibs[0]);
    UnLock(l);
    if (!ok)
        return err(0);
    v = ((U32 *)fibs[0])[29];
    v = a & SP_SET ? (v & ~0xFFL) | (a & 0xFF) : a & 1 ? v | 5 : v & ~5L;
    return err(SetProtection(pb[0], v));
}
static long a_findfirst(const char *p, SYSFIND *f)
{
    int i;
    long l;
    if (pcd(p) >= 0) {
        FATENT e;
        l = FS(fat_findfirst(pcd(p), p + 2, &e));
        if (l)
            pcentry(&e, f);
        return l;
    }
    for (i = 0; i < NFIND && fnd[i].lock; i++)
        ;
    if (i == NFIND)
        i = NFIND - 1, UnLock(fnd[i].lock), fnd[i].lock = 0;
    l = Lock(path(p, 0));
    if (!l)
        return 0;
    if (!Examine(l, fnd[i].fib) || (long)fnd[i].fib[1] <= 0) {
        UnLock(l);
        return 0;
    }
    fnd[i].lock = l;
    return fnext(i, f) ? i + 1 : 0;
}
static long a_findnext(long h, SYSFIND *f)
{
    FATENT e;
    if (h >= FAT_F0) {
        if (!FS(fat_findnext(h, &e)))
            return 0;
        pcentry(&e, f);
        return 1;
    }
    return fnd[h - 1].lock ? fnext((int)h - 1, f) : 0;
}
static void a_findclose(long h)
{
    if (h >= FAT_F0) {
        fat_findclose(h);
        return;
    }
    if (fnd[h - 1].lock)
        UnLock(fnd[h - 1].lock);
    fnd[h - 1].lock = 0;
}
static void a_gettime(long *t)
{
    U32 d[3];
    DateStamp(d);
    civil(d[0], &t[0], &t[1], &t[2]);
    t[3] = d[1] / 60, t[4] = d[1] % 60, t[5] = d[2] / 50, t[6] = d[0] % 7;  /* 1 Jan 1978: a Sunday */
}
static long a_drivetype(long d)
{
    if (d < 0 || d >= NDRV || !on[d])
        return 0;
    return d < 2 || image[d] ? 2 : 3;
}
static long a_volume(long d, char *label, U32 *total, U32 *fr)
{
    static U32 id[9] __attribute__((aligned(4)));
    long l, i, sh;
    U32 v;
    if (d >= 0 && d < 2 && pc[d]) {
        pused = a_ticks();
        fsget(), fat_volume((int)d, label, total, fr), fsput();
        if (!label[0])
            cpy(label, "PC Disk");
        return 1;
    }
    if (!a_drivetype(d) || !(l = Lock(drv[d])))
        return 0;
    if (!Info(l, id)) {
        UnLock(l);
        return 0;
    }
    UnLock(l);
    label[0] = 0;
    if (id[7]) {
        U8 *b = (U8 *)(L(id[7] << 2, 40) << 2);
        for (i = 0; i < b[0] && i < 30; i++)
            label[i] = b[1 + i];
        label[i] = 0;
    }
    /* (488 bytes a block in OFS). At most 2 GB, as DOS */
    sh = id[5] ? id[5] : 512;
    v = 0x7FFF0000UL / (U32)sh;
    *total = id[3] >= v ? 0x7FFF0000UL : id[3] * sh;
    *fr = id[3] - id[4] >= v ? 0x7FFF0000UL : (id[3] - id[4]) * sh;
    return 1;
}

/* ---- the Amiga's programs ----
   Each has a process of ours, the launcher, which starts it, waits for its
   end and brings Windows' screen back. A program or project with an icon
   is started as Workbench does (the WBStartup message, the icon's stack
   and default tool: what WHDLoad's games need), any other as a command. */
#define NJOB 8
#define NDOC 8                          /* files dropped on a program */
#define CONTITLE "Programa de Amiga  (cierra: volver a Windows)"
typedef struct {
    long state;                         /* 0 free, 1 to start, 2 running */
    long wb, stack, nargs, dir;
    char cmd[1300], tool[400], proj[1200], *doc[NDOC];     /* doc: in proj */
    U32 msg[10], arg[2 + 2 * NDOC];     /* struct WBStartup, the WBArgs */
} JOB;
static JOB jobs[NJOB];

static long mount(const char *p);
static long hunk(const char *p)
{
    long f = Open(p, 1005);
    U32 w = 0;
    if (!f)
        return 0;
    Read(f, &w, 4);
    Close(f);
    return w == 0x3F3;
}
static const char *base(const char *p)
{
    const char *b = p;
    for (; *p; p++)
        if (*p == ':' || *p == '/')
            b = p + 1;
    return b;
}
static long isinfo(const char *s)
{
    static const char x[] = ".INFO";
    long n = len(s), i;
    if (n < 6)
        return 0;
    for (i = 0; i < 5; i++)
        if (up(s[n - 5 + i]) != x[i])
            return 0;
    return 1;
}
static long lockdir(const char *p)      /* the directory of a file */
{
    char d[400];
    long n = base(p) - p;
    cpy(d, p);
    if (n && d[n - 1] == '/')
        n--;
    d[n] = 0;
    return Lock(d);
}
/* an icon's default tool: where it says, by the project, in C:, or in
   Workbench's drawers */
static long findtool(const char *t, const char *proj, char *o)
{
    static const char *const in[] = { "C:", "SYS:Utilities/", "SYS:Tools/", "SYS:System/", "SYS:WHDLoad/", 0 };
    const char *b = base(t);
    char *e;
    int i;
    if (len(t) > 200 || !*b)
        return 0;
    cpy(o, t);
    for (e = o; *e && *e != ':'; e++)
        ;
    if (*e && hunk(o))
        return 1;
    e = cpy(o, proj);
    cpy(o + (base(o) - o), *e ? b : t);
    if (hunk(o))
        return 1;
    for (i = 0; in[i]; i++) {
        cpy(cpy(o, in[i]), b);
        if (hunk(o))
            return 1;
    }
    return 0;
}

static long iconx(const char *t)
{
    static const char x[] = "ICONX";
    long i;
    t = base(t);
    for (i = 0; i < 6 && up(t[i]) == x[i]; i++)
        ;
    return i == 6;
}
static long conopen(void)               /* a command's console, on any screen */
{
    U32 s, w, r = 0, lk = call(Int, -414, 0, 0, 0, 0, 0, 0, 0);     /* LockIBase */
    for (s = L(Int, 60); s; s = L(s, 0))
        for (w = L(s, 4); w; w = L(w, 0)) {
            const char *t = (const char *)L(w, 32), *c = CONTITLE;
            while (t && *c && *t == *c)
                t++, c++;
            if (t && !*c)
                r = 1;
        }
    call(Int, -420, 0, 0, 0, 0, lk, 0, 0);
    return r;
}
static void back(void)
{
    U32 f;
    Forbid();
    f = L(Int, 60);
    if (scr && f != P(scr) && (!f || (W(f, 20) & 15) == 1))     /* over Workbench's only */
        call(Int, -252, 0, 0, 0, 0, P(scr), 0, 0);              /* ScreenToFront */
    Permit();
}
static void run_wb(JOB *j)
{
    U32 t[20], port = P(CreateMsgPort()), p;
    long seg = port ? LoadSeg(j->tool) : 0, i, k = 0;
    const char *n = base(j->tool);
    if (seg) {
        for (i = 0; i < 10; i++)
            j->msg[i] = 0;
        j->arg[0] = lockdir(j->tool), j->arg[1] = P(n);
        for (i = 1; i < j->nargs; i++)
            j->arg[i * 2] = lockdir(j->doc[i - 1]), j->arg[i * 2 + 1] = P(base(j->doc[i - 1]));
        t[k++] = 0x800003E9UL, t[k++] = seg;            /* NP_Seglist, ours to free */
        t[k++] = 0x800003EAUL, t[k++] = 0;
        t[k++] = 0x800003F3UL, t[k++] = j->stack;
        t[k++] = 0x800003F4UL, t[k++] = P(n);
        t[k++] = 0x800003F2UL, t[k++] = DupLock(j->arg[j->nargs > 1 ? 2 : 0]);  /* NP_CurrentDir */
        t[k++] = 0x800003F8UL, t[k++] = DupLock(j->arg[0]);     /* NP_HomeDir */
        t[k++] = 0x800003F7UL, t[k++] = 0;                      /* NP_WindowPtr */
        t[k] = 0;
        p = CreateNewProc(t);
        if (p) {
            B(j->msg, 8) = 5;                   /* NT_MESSAGE */
            L(j->msg, 14) = port, W(j->msg, 18) = 40;
            L(j->msg, 20) = p + 92, L(j->msg, 24) = seg;
            L(j->msg, 28) = j->nargs, L(j->msg, 36) = P(j->arg);
            PutMsg(p + 92, j->msg);
            while (!GetMsg(port))
                WaitPort(port);
        }
        UnLoadSeg(seg);
        for (i = 0; i < j->nargs; i++)
            if (j->arg[i * 2])
                UnLock(j->arg[i * 2]);
    }
    if (port)
        DeleteMsgPort(port);
}
static void run_script(JOB *j)          /* IconX's work: the commands of a file */
{
    long in = Open(j->proj, 1005), out = in ? Open("CON:0/20/640/180/" CONTITLE "/AUTO/CLOSE/WAIT", 1006) : 0;
    if (out) {
        DOS(-222, "", in, out);         /* Execute */
        Close(out);
        do
            Delay(15);
        while (conopen());
    }
    if (in)
        Close(in);
}
static void run_cli(JOB *j)
{
    U32 t[8];
    long in = Open("CON:0/20/640/180/" CONTITLE "/AUTO/CLOSE/WAIT", 1005), k = 0;
    if (!in)
        in = Open("NIL:", 1005);
    t[k++] = 0x80000021UL, t[k++] = in;         /* SYS_Input */
    t[k++] = 0x80000022UL, t[k++] = 0;          /* SYS_Output: as the input */
    t[k++] = 0x800003F3UL, t[k++] = j->stack;
    t[k] = 0;
    SystemTags(j->cmd, t);
    Close(in);
    do                                  /* what it wrote stays until read */
        Delay(15);
    while (conopen());
}
static void launcher(void)
{
    JOB *j;
    L(FindTask(0), 184) = 0;            /* requesters: on the public screen, ours */
    Forbid();
    for (j = jobs; j < jobs + NJOB - 1 && j->state != 1; j++)
        ;
    j->state = 2;
    Permit();
    if (j->wb == 2)
        run_script(j);
    else if (j->wb)
        run_wb(j);
    else
        run_cli(j);
    back();
    Forbid();                           /* until we are gone: our code may go too */
    j->state = 0;
}

static char *quote(char *o, const char *s)      /* a command's word */
{
    *o++ = '"';
    for (; *s; s++) {
        if (*s == '"' || *s == '*')
            *o++ = '*';
        *o++ = *s;
    }
    *o++ = '"', *o++ = ' ';
    return o;
}
/* b's last name as the disk has it: "VISOR" is "Visor" there */
static void realname(char *b)
{
    long l = Lock(b);
    char *n = b, *q;
    if (!l)
        return;
    for (q = b; *q; q++)
        if (*q == '/' || *q == ':')
            n = q + 1;
    if (*n && Examine(l, fibs[0]) && len((char *)fibs[0] + 8) == len(n))
        cpy(n, (char *)fibs[0] + 8);
    UnLock(l);
}
/* a name for an Amiga program: all of it. 0: AmigaDOS has no room for it */
static int whole(char *b, int k)
{
    long l, ok = 1;
    if (longp[k]) {
        l = Lock(b);
        ok = l && NameFromLock(l, b, 250);
        if (l)
            UnLock(l);
    }
    return ok && len(b) < 250;
}
static long a_exec(const char *p, const char *a, const char *dir)
{
    U32 t[12];
    JOB *j;
    char *b, *o;
    U8 *d;
    long l = 0, k = 0, type = 0, exe, r = 0, n, docs;
    for (j = jobs; j < jobs + NJOB && j->state; j++)
        ;
    if (j == jobs + NJOB)
        return 8;
    while (*a == ' ')
        a++;
    if ((pcd(p) >= 0 && !pf_has(pcd(p))) || (*a == 1 && pcd(a + 1) >= 0 && !pf_has(pcd(a + 1))))        /* an Amiga program knows nothing of it */
        return 5;
    pflush(0), pflush(1);
    n = len(p);
    if (n > 4 && p[n - 4] == '.' && up(p[n - 3]) == 'A' && up(p[n - 2]) == 'D' && up(p[n - 1]) == 'F')
        return mount(p) < 0 ? 11 : 0;   /* a disk image */
    b = path(p, 0);
    if (!whole(b, 0))
        return 2;
    realname(b);
    n = isinfo(b);
    if (n)
        b[len(b) - 5] = 0;
    exe = hunk(b);
    j->wb = 0, j->nargs = 1, j->stack = 16384;
    docs = *a == 1;
    for (o = j->proj; *a == 1 && j->nargs <= NDOC; ) {
        char one[260], *q;
        for (n = 0, a++; *a && *a != 1; a++)
            if (n < 259)
                one[n++] = *a;
        one[n] = 0;
        q = path(one, 1);
        if (!whole(q, 1))
            return 2;
        realname(q);
        if (o + len(q) + 1 > j->proj + sizeof j->proj)
            break;
        j->doc[j->nargs++ - 1] = o;
        o = cpy(o, q) + 1;
    }
    if (docs)
        a = "";
    d = Icon ? GetDiskObject(b) : 0;
    if (d) {
        type = d[48];
        if ((long)L(d, 74) > j->stack)
            j->stack = L(d, 74);
        if (type == 4 && !docs && !*a && L(d, 50) && *(char *)L(d, 50)) {    /* a project */
            if (findtool((char *)L(d, 50), b, j->tool))
                j->wb = 1, j->nargs = 2, cpy(j->doc[0] = j->proj, b);
            else if (iconx((char *)L(d, 50)))
                j->wb = 2, cpy(j->proj, b), l = lockdir(b);
            else
                r = 2;
        } else if (type == 3 && !*a && exe) {
            j->wb = 1;
            cpy(j->tool, b);
        }
        FreeDiskObject(d);
    }
    if (!j->wb) {
        if (!exe)
            return r ? r : 11;
        o = quote(j->cmd, b);
        for (n = 0; docs && n < j->nargs - 1 && o - j->cmd + 2 * len(j->doc[n]) + 4 < sizeof j->cmd; n++)
            o = quote(o, j->doc[n]);
        while (*a && o < j->cmd + 1200) {       /* "D:\S\FILE" in it: AmigaDOS's name */
            if (a[1] == ':' && a[2] == '\\' && up(*a) >= 'A' && up(*a) <= 'Z' && (o[-1] == ' ' || o[-1] == '"')) {
                char one[260], *q, end = o[-1];
                for (n = 0; *a && *a != end && n < 259; )
                    one[n++] = *a++;
                one[n] = 0;
                q = path(one, 1);
                if (!whole(q, 1))
                    return 2;
                realname(q);
                if (end == ' ')
                    o = quote(o, q) - 1;
                else
                    o = cpy(o, q);
                continue;
            }
            *o++ = *a++;
        }
        *o = 0;
    }
    if (j->stack > 200000L)
        j->stack = 200000L;
    if (!l)
        l = dir && dir[0] && (pcd(dir) < 0 || pf_has(pcd(dir))) ? Lock(path(dir, 1)) : 0;
    t[k++] = 0x800003EBUL, t[k++] = P(launcher);        /* NP_Entry */
    t[k++] = 0x800003F3UL, t[k++] = 12000;
    t[k++] = 0x800003F4UL, t[k++] = P("Windows launcher");
    t[k++] = 0x800003FAUL, t[k++] = 1;                  /* NP_Cli: for the path */
    if (l)
        t[k++] = 0x800003F2UL, t[k++] = l;              /* NP_CurrentDir: its to free */
    t[k] = 0;
    j->dir = j->wb != 1 && l ? L(l << 2, 12) : 0;
    j->state = 1;
    if (!CreateNewProc(t)) {
        j->state = 0;
        if (l)
            UnLock(l);
        return 8;
    }
    return 0;
}

/* ---- the Amiga's programs with an icon, for Program Manager: reading the
   file AMIGA$ makes the list: a line each, kind (T tool, G WHDLoad game),
   name, DOS path of the icon ---- */
#define DEPTH 5
static long scanf_, scann;
static U8 *scanfib;
static volatile U8 scanning, scanstop;
static void *scanme;                    /* our own drawer: not looked into */
static void scan(char *p, char *q, long depth)  /* p AmigaDOS, q DOS: their ends */
{
    static char ap[300], dp[200];
    static const char *const skip[] = { "C", "L", "S", "T", "LIBS", "DEVS", "FONTS", "LOCALE", "CLASSES", "STORAGE", "TRASHCAN", 0 };
    U8 *f = scanfib + depth * 264;
    long l, me, i, n;
    if (!p) {
        p = cpy(ap, drv[depth]), q = cpy(dp, "?:");
        dp[0] = 'A' + depth;
        depth = 0, f = scanfib;
    }
    l = Lock(ap);
    if (!l)
        return;
    me = P(scanme);
    if ((me && SameLock(l, me) == 0) || !Examine(l, f)) {
        UnLock(l);
        return;
    }
    while (scann < 400 && !scanstop && ExNext(l, f)) {
        char *s = (char *)f + 8, *e = p, *g;
        long dirp = (long)L(f, 4) > 0;
        n = len(s);
        if (p - ap + n > 250 || q - dp > 100)
            continue;
        if (p[-1] != ':' && p[-1] != '/')
            *e++ = '/';
        e = cpy(e, s);
        g = q;
        *g++ = '\\';
        dosname(s, g);
        if (dirp) {
            for (i = 0; skip[i]; i++) {
                const char *x = skip[i], *y = s;
                while (*x && *x == up(*y))
                    x++, y++;
                if (!*x && !*y && !depth)
                    break;
            }
            if (!skip[i] && depth < DEPTH - 1)
                scan(e, g + len(g), depth + 1);
        } else if (isinfo(s)) {
            U8 *d;
            long kind = 0;
            e[-5] = 0;
            d = GetDiskObject(ap);
            if (d) {
                if (d[48] == 3 && hunk(ap))
                    kind = 'T';
                if (d[48] == 4 && L(d, 50)) {
                    const char *t = base((char *)L(d, 50));
                    if (up(t[0]) == 'W' && up(t[1]) == 'H' && up(t[2]) == 'D')
                        kind = 'G';
                    else if (iconx(t))
                        kind = 'T';
                }
                FreeDiskObject(d);
            }
            if (kind) {
                char h[2];
                h[0] = kind, h[1] = '\t';
                Write(scanf_, h, 2);
                Write(scanf_, s, n - 5);
                Write(scanf_, "\t", 1);
                Write(scanf_, dp, len(dp));
                Write(scanf_, "\r\n", 2);
                scann++;
            }
        }
    }
    *p = 0, *q = 0;
    UnLock(l);
}
static const char scanout[] = "C:\\TEMP\\AMIGA.LST";
static long scan_begin(void)            /* 0: it cannot be */
{
    scanfib = AllocMem(DEPTH * 264L, 1);
    scanf_ = scanfib ? Open(path(scanout, 0), 1006) : 0;
    scann = scanstop = 0;
    scanme = (void *)GetProgramDir();
    if (!scanf_ && scanfib)
        FreeMem(scanfib, DEPTH * 264L);
    return scanf_ != 0;
}
static void scan_all(void)
{
    long d;
    for (d = 3; d < NDRV && Icon && !scanstop; d++)
        if (d != 4 && drv[d][0])
            scan(0, 0, d);
    Close(scanf_);
    FreeMem(scanfib, DEPTH * 264L);
}
static void scanner(void)
{
    L(FindTask(0), 184) = 0xFFFFFFFFUL;         /* no requesters */
    scan_all();
    Forbid();                           /* until we are gone: our code may go too */
    scanning = 0;
}
static void scan_end(void)              /* it runs in our code */
{
    scanstop = 1;
    while (scanning)
        Delay(5);
}
static long a_scan(long arg)
{
    U32 t[9];
    if (arg == 2)
        scanstop = 1;
    if (arg)
        return scanning ? scann + 1 : 0;
    if (scanning)
        return 0;
    if (!scan_begin())
        return DKE_ERROR;
    t[0] = 0x800003EBUL, t[1] = P(scanner);     /* NP_Entry */
    t[2] = 0x800003F3UL, t[3] = 12000;
    t[4] = 0x800003F4UL, t[5] = P("Windows program search");
    t[6] = 0;
    scanning = 1;
    if (!CreateNewProc(t)) {
        scanning = 0;
        scanstop = 1;
        scan_all();
        return DKE_ERROR;
    }
    return 0;
}
static long amiga_list(void)            /* all of it, while Windows waits */
{
    long d;
    if (scanning)
        while (scanning)
            Delay(5);
    else if (scan_begin())
        scan_all();
    d = Open(path(scanout, 0), 1005);
    return d ? d : -1;
}

/* ---- memory ---- */
static U32 setting(const char *key, long base);
static void *a_pool(U32 *size)
{
    U32 n = AvailMem(4 | 0x20000), f = 4;           /* MEMF_FAST | MEMF_LARGEST */
    if (n < 700000L)
        n = AvailMem(0x20000), f = 0;
    /* some for the Amiga's own programs */
    n = n > 3000000L ? n - n / 4 : n > 1200000L ? n - 300000L : n - 100000L;
    {
        U32 most = setting("Memory=", 10) * 1024;
        if (most < 1000000L)
            most = 3000000L;
        if (n > most)
            n = most;
    }
    n &= ~7UL;
    pool = AllocMem(n, f | 1);
    poolsize = *size = n;
    return pool;
}
/* a program's large pieces (PDF Viewer's) come from outside the pool; the
   ones still there when Windows ends are given back (mem_done) */
typedef struct VMEM { struct VMEM *next, *prev; U32 size, pad; } VMEM;
static VMEM *vmem;
static void *a_alloc(U32 n)
{
    VMEM *v = AllocMem(n + sizeof(VMEM), 0x10001UL);
    if (!v)
        return 0;
    v->size = n + sizeof(VMEM);
    v->next = vmem;
    if (vmem)
        vmem->prev = v;
    vmem = v;
    return v + 1;
}
static void a_free(void *p, U32 n)
{
    VMEM *v = (VMEM *)p - 1;
    if (v->prev)
        v->prev->next = v->next;
    else
        vmem = v->next;
    if (v->next)
        v->next->prev = v->prev;
    FreeMem(v, v->size);
}
static void mem_done(void)
{
    while (vmem)
        a_free(vmem + 1, 0);
}

/* ---- sound: audio.device, two channels (one left, one right), fed by a
   process of its own so that it does not stop while Windows works. The
   device and its channels are ours only while a sound plays: the Amiga's
   programs find them free ---- */
#define SBUF 8192L                      /* a buffer's bytes, one channel */
static struct {
    SYSSOUND s;
    volatile long busy, quit, ended;    /* ended: for SE_SOUND */
    volatile long state;                /* the player's answer: 1 plays, -1 cannot */
    void *task;
    long vol, k, rate;                  /* k frames of the sound make one of ours */
    long at, loops;
    U32 t0;
    long heard;
} snd = { { 0 }, 0, 0, 0, 0, 0, 64 };
static U32 a_ticks(void);

/* the next piece of the sound, signed 8 bits; its frames, 0 at the end */
static long sfill(signed char *l, signed char *r)
{
    const U8 *d = snd.s.data;
    long n = 0, ch = snd.s.chans, b = snd.s.bits / 8, k = snd.k, i, v, w;
    while (n < SBUF && snd.loops >= 0) {
        const U8 *p = d + snd.at * ch * b;
        if (snd.at + k > snd.s.frames) {
            if (snd.loops && !--snd.loops) {
                snd.loops = -1;         /* (0: for ever) */
                break;
            }
            snd.at = 0;
            if (snd.s.frames < k)
                break;
            continue;
        }
        for (v = w = 0, i = 0; i < k; i++) {
            if (b == 1) {
                v += (long)*p++ - 128;
                w += ch == 2 ? (long)*p++ - 128 : 0;
            } else {                    /* the high byte */
                v += (signed char)p[1], p += 2;
                if (ch == 2)
                    w += (signed char)p[1], p += 2;
            }
        }
        snd.at += k;
        l[n] = k == 1 ? v : k == 2 ? v >> 1 : v / k;
        if (ch == 2)
            r[n] = k == 1 ? w : k == 2 ? w >> 1 : w / k;
        n++;
    }
    if (n & 1)                          /* words */
        l[n] = 0, r[n] = 0, n++;
    return n;
}
#define BeginIO(r) call((void *)L(r, 20), -30, 0, 0, 0, 0, 0, P(r), 0)
/* a buffer's two requests waited for; 0: asked to stop before */
static long sdone(void **r, void *port)
{
    long i;
    for (i = 0; i < 2; i++) {
        while (!CheckIO(r[i])) {
            if (snd.quit)
                return 0;
            Wait(1UL << B(port, 15) | 1UL << 12);
        }
        WaitIO(r[i]);
    }
    return 1;
}
static void player(void)
{
    static const U8 pairs[4] = { 3, 5, 10, 12 };
    void *port = CreateMsgPort(), *io[4], *open = 0;
    long going[2] = { 0, 0 };
    signed char *buf = AllocMem(SBUF * 4, 2);
    U32 unit, clock = L(Exec, 568) * 5;         /* ex_EClockFrequency */
    long i, n, b;
    for (i = 0; i < 4; i++)
        io[i] = port ? CreateIORequest(port, 68) : 0;
    if (buf && io[0] && io[1] && io[2] && io[3]) {
        B(io[0], 9) = 0;                /* (any program may have them instead) */
        L(io[0], 34) = P(pairs), L(io[0], 38) = 4;
        if (!OpenDevice("audio.device", 0, io[0]))
            open = io[0];
    }
    if (open) {
        unit = L(io[0], 24);
        for (i = 3; i >= 0; i--) {
            L(io[i], 20) = L(io[0], 20), W(io[i], 32) = W(io[0], 32);
            L(io[i], 24) = i & 1 ? unit & 6 : unit & 9;         /* right 1, 2; left 0, 3 */
        }
        snd.t0 = a_ticks();
        snd.state = 1;
        for (b = 0;; b ^= 1) {
            if (going[b]) {             /* the older buffer's end */
                if (!sdone(io + b * 2, port))
                    break;
                going[b] = 0;
                if (B(io[b * 2], 31))   /* another program took the channels */
                    break;
            }
            if (snd.quit)
                break;
            n = sfill(buf + b * 2 * SBUF, buf + (b * 2 + 1) * SBUF);
            if (!n)
                break;
            for (i = 0; i < 2; i++) {
                void *r = io[b * 2 + i];
                B(r, 8) = 5;            /* NT_MESSAGE: CheckIO's "not answered yet" */
                W(r, 28) = 3;           /* CMD_WRITE */
                B(r, 30) = 16;          /* ADIOF_PERVOL */
                L(r, 34) = P(buf) + (b * 2 + (snd.s.chans == 2 ? i : 0)) * SBUF;
                L(r, 38) = n;
                W(r, 42) = clock / snd.rate, W(r, 44) = snd.vol, W(r, 46) = 1;
                BeginIO(r);
            }
            going[b] = 1;
        }
        /* what still plays: to its end, or stopped */
        for (b = 0; b < 2; b++)
            if (going[b] && !sdone(io + b * 2, port))
                for (i = 0; i < 2; i++) {
                    if (!CheckIO(io[b * 2 + i]))
                        AbortIO(io[b * 2 + i]);
                    WaitIO(io[b * 2 + i]);
                }
        CloseDevice(open);
    } else
        snd.state = -1;
    for (i = 0; i < 4; i++)
        if (io[i])
            DeleteIORequest(io[i]);
    if (port)
        DeleteMsgPort(port);
    if (buf)
        FreeMem(buf, SBUF * 4);
    Forbid();                           /* until we are gone */
    if (!snd.quit && snd.state > 0)
        snd.ended = 1;
    snd.busy = 0;
    call(Exec, -324, 1UL << B(tport, 15), 0, 0, 0, 0, P(self), 0);      /* Signal: a_wait's */
}
static void sstop(void)
{
    if (snd.busy) {
        snd.quit = 1;
        call(Exec, -324, 1UL << 12, 0, 0, 0, 0, P(snd.task), 0);
        while (snd.busy)
            Delay(1);
    }
    snd.ended = 0;
}
static long a_sound(long op, const SYSSOUND *s, long arg)
{
    U32 t[10], k = 0;
    switch (op) {
    case SO_CAPS:
        return 1;
    case SO_PLAY:
        sstop();
        if (s->frames <= 0 || s->rate < 1000 || s->rate > 100000L)
            return 1;
        snd.s = *s;
        snd.heard = 0;
        snd.quit = snd.state = snd.at = 0, snd.loops = s->loops;
        for (snd.k = 1; s->rate / snd.k > 28000; snd.k++)       /* what Paula's DMA can fetch */
            ;
        snd.rate = s->rate / snd.k;
        t[k++] = 0x800003EBUL, t[k++] = P(player);      /* NP_Entry */
        t[k++] = 0x800003F3UL, t[k++] = 6000;           /* NP_StackSize */
        t[k++] = 0x800003F5UL, t[k++] = 5;              /* NP_Priority */
        t[k++] = 0x800003F4UL, t[k++] = P("Windows sound");
        t[k] = 0;
        snd.busy = 1;
        snd.task = (void *)CreateNewProc(t);
        if (!snd.task) {
            snd.busy = 0;
            return 1;
        }
        while (!snd.state)
            Delay(1);
        if (snd.state < 0)
            a_log("sound: no channels\n");
        else
            lognum("sound: frames ", s->frames);
        return snd.state < 0;
    case SO_STOP:
        sstop();
        return 0;
    case SO_POS:
        {
            long ms = a_ticks() - snd.t0, n;
            if (!snd.busy)
                return snd.s.frames;
            /* (32 bits: seconds and the rest apart) */
            n = ms / 1000 * snd.s.rate + ms % 1000 * snd.s.rate / 1000;
            return snd.s.loops == 1 && n > snd.s.frames ? snd.s.frames : n;
        }
    case SO_BUSY:
        return snd.busy;
    case SO_VOLUME:
        snd.vol = arg < 0 ? 0 : arg > 64 ? 64 : arg;
        return 0;
    }
    return 0;
}

/* ---- time ---- */
static U32 a_ticks(void)
{
    U32 tv[2];
    call(Timer, -66, 0, 0, 0, 0, P(tv), 0, 0);      /* GetSysTime */
    if (!basesec)
        basesec = tv[0] - 1;
    return (tv[0] - basesec) * 1000 + tv[1] / 1000;
}
static volatile U16 grabin, grabout;
static void a_wait(long ms)
{
    U32 ws = win ? 1UL << B(L(win, 86), 15) : 0, ts = 1UL << B(tport, 15);
    if (ms <= 0)
        return;
    if (win && L(L(win, 86), 20) != L(win, 86) + 24)    /* messages already there */
        return;
    W(treq, 28) = 9;                    /* TR_ADDREQUEST */
    L(treq, 32) = ms / 1000, L(treq, 36) = (ms % 1000) * 1000;
    SetSignal(0, ts);
    if (snd.ended || grabout != grabin)
        return;
    SendIO(treq);
    Wait(ws | ts | 0x8000);             /* (exposed()'s) */
    if (!CheckIO(treq))
        AbortIO(treq);
    WaitIO(treq);
}

/* ---- the screen ----
   It is the public screen that other programs' windows open on, so that
   they are among Windows' own. A fifth plane says whose colours a pixel
   has: Windows draws in the first four and never touches it; it is set all
   over (colours 16-31, Windows') except where an Amiga window is, as that
   draws with pens 0-15 (Workbench's grey, black, white and blue first).
   Intuition's layers keep an Amiga window under Windows' windows: over it
   each of those has a "cover", an empty window of ours in its place
   (a_cover). Where a layer goes, expose() sets the plane again and
   Windows paints. */
#define NCOV 72
static struct { U32 w; U16 key; short x, y, cx, cy; } cov[NCOV];
static long ncov, covering;             /* covering: our own changes */
static U32 bfhook[5];
static struct { short x, y, x2, y2; } expq[12];
static long nexp;
static U8 *plane5;
static void expose_add(long x, long y, long x2, long y2)        /* Windows is to paint there */
{
    long i;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x2 >= SCRW) x2 = SCRW - 1;
    if (y2 >= SCRH) y2 = SCRH - 1;
    if (x2 < x || y2 < y)
        return;
    Forbid();
    for (i = 0; i < nexp && !(x <= expq[i].x2 && x2 >= expq[i].x - 1 && y <= expq[i].y2 && y2 >= expq[i].y - 1); i++)
        ;
    if (i == nexp && nexp < 12) {
        expq[i].x = x, expq[i].y = y, expq[i].x2 = x2 + 1, expq[i].y2 = y2 + 1;
        nexp++;
    } else {
        if (i == nexp)
            i = 0;
        if (x < expq[i].x) expq[i].x = x;
        if (y < expq[i].y) expq[i].y = y;
        if (x2 >= expq[i].x2) expq[i].x2 = x2 + 1;
        if (y2 >= expq[i].y2) expq[i].y2 = y2 + 1;
    }
    Permit();
}
void exposed(U32 rp, U32 msg)           /* a backfill hook: any process, layers locked */
{
    long x = (long)L(msg, 4) >> 16, y = (short)L(msg, 4), x2 = (long)L(msg, 8) >> 16, y2 = (short)L(msg, 8), i;
    U32 r[15];
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x2 >= SCRW) x2 = SCRW - 1;
    if (y2 >= SCRH) y2 = SCRH - 1;
    if (x2 < x || y2 < y)
        return;
    r[0] = x, r[1] = y, r[2] = x, r[3] = y, r[4] = x2 - x + 1, r[5] = y2 - y + 1, r[6] = 0xFF, r[7] = 0x10;
    r[8] = r[9] = L(rp, 4), r[10] = r[11] = r[12] = r[13] = 0, r[14] = P(Gfx);
    orig(P(Gfx) - 30, r);               /* BltBitMap */
    if (covering && P(FindTask(0)) == P(self))
        return;
    expose_add(x, y, x2, y2);
    call(Exec, -324, 0x8000, 0, 0, 0, 0, P(self), 0);       /* Signal */
}
static U32 rgb32[2 + 48];
static int mixhide(void);
#define BLTCHIP 32768L
static void *bltchip;
static void a_blit_wait(void);
static U8 pal16[48];                    /* the 16 colours, for the printer */
/* ---- interlace without flicker (AGA; the Screen applet's check box) ----
   What flickers is a line unlike the ones above and below, for each field
   shows only every other one. So each line is shown mixed with the next:
   the bitplanes 5 to 8 are the first four from a line further on, and the
   256 colours are the mixes of two of the 16. Nothing drawn changes. The
   Amiga's programs have 16 more colours, on a fifth plane, for which there
   is no room then: while they have windows here the screen is as usual. */
static U8 mixmap[40];
static long mixcan, mixwant, mixon;     /* the screen can; it is asked for; it is so now */
#define MIXSPR 5                        /* the pointer's colours: over purple's mixes with maroon and green */
static U32 mixroot(U32 v)               /* (light adds up, not its numbers) */
{
    U32 r = 0, b;
    for (b = 128; b; b >>= 1)
        if ((r + b) * (r + b) <= v)
            r += b;
    return r;
}
static void mixcolours(void)
{
    static U32 t[2 + 48];
    long n, m, i;
    for (n = 0; n < 16; n++) {          /* the next line's */
        t[0] = 16UL << 16 | n * 16;
        for (m = 0; m < 16; m++)
            for (i = 0; i < 3; i++) {
                U32 a = pal16[m * 3 + i], b = pal16[n * 3 + i];
                t[1 + m * 3 + i] = mixroot((a * a + b * b + 1) / 2) * 0x01010101UL;
            }
        if (n == MIXSPR)
            for (i = 0; i < 3; i++)
                t[1 + 3 + i] = 0, t[1 + 6 + i] = 0xFFFFFFFFUL;
        t[49] = 0;
        call(Gfx, -882, 0, 0, 0, 0, P(scr) + 44, P(t), 0);      /* LoadRGB32 */
    }
}
static void a_palette(const U8 *p, long n);
static void mixset(void)
{
    static U32 own[2 + 48];             /* the Amiga's 16, meanwhile */
    static U32 sp[5];
    long on = mixcan && mixwant && !mixhide();
    if (!scr || on == mixon)
        return;
    sp[0] = 0x8000002CUL, sp[2] = 0x8000002DUL, sp[4] = 0;      /* VTAG_SPEVEN_BASE_SET, SPODD */
    sp[1] = sp[3] = on ? MIXSPR * 16 : 0;
    if (on)
        call(Gfx, -900, 0, 16, 0, 0, L(P(scr) + 44, 4), P(own + 1), 0);        /* GetRGB32 */
    mixon = on;
    call(Gfx, -708, 0, 0, 0, 0, L(P(scr) + 44, 4), P(sp), 0);   /* VideoControl */
    L(L(P(scr) + 44, 36), 4) = on ? P(mixmap) : P(bitmap);      /* RasInfo's BitMap */
    if (on)
        mixcolours();
    else {
        own[0] = 16UL << 16, own[49] = 0;
        call(Gfx, -882, 0, 0, 0, 0, P(scr) + 44, P(own), 0);
        a_palette(pal16, 16);
    }
    call(Int, -378, 0, 0, 0, 0, P(scr), 0, 0);          /* MakeScreen */
    call(Int, -390, 0, 0, 0, 0, 0, 0, 0);               /* RethinkDisplay */
}
static void a_palette(const U8 *p, long n)
{
    long i;
    for (i = 0; n == 16 && i < 48; i++)
        pal16[i] = p[i];
    if (!scr || n > 16)
        return;
    if (mixon) {
        mixcolours();
        return;
    }
    rgb32[0] = (U32)n << 16 | 16;
    for (i = 0; i < n * 3; i++)
        rgb32[1 + i] = p[i] * 0x01010101UL;
    rgb32[1 + n * 3] = 0;
    call(Gfx, -882, 0, 0, 0, 0, P(scr) + 44, P(rgb32), 0);  /* LoadRGB32 */
}
/* the desktop's lines in mode id with Lines=m. A 15 kHz mode without
   interlace (240p) gets a desktop that fits in it, 232 lines in NTSC (of
   its 240 a monitor hides the first), 256 in PAL; Lines= is another height
   (480: the whole one, scrolled with the pointer) */
static long mode_lines(U32 *id, U32 m)
{
    if (m >= 200 && m <= 480) {
        if (m < 350 && !*id)
            *id = 0x8000;
        return m;
    }
    if (*id == 0x8000 || *id == 0x19000 || *id == 0x29000)
        return *id == 0x19000 || (*id == 0x8000 && !(W(Gfx, 206) & 4)) ? 232 : 256;
    return 480;
}
/* NTSC: more lines than from the usual top to the frame's end; the screen
   starts higher (below 0) if so it is all seen */
static long mode_top(U32 id, long h)
{
    static short os[4];                 /* QueryOverscan: OSCAN_MAX */
    long top = 0, i;
    if (call(Int, -474, 3, 0, 0, 0, id ? id : 0x8004UL, P(os), 0) && h <= os[3] - os[1] + 1) {
        top = os[3] + 1 - h;
        if (h <= 232 || h > 240) {      /* (the first lines are not seen) */
            i = os[1] + (h > 350 ? 16 : 8);
            if (top < i)
                top = i;
        }
    }
    return top < 0 ? top : 0;
}
/* a picture in that mode for 8 seconds, or until the left button: what the
   desktop's edges and letters will be like */
static long mode_test(U32 id, U32 m)
{
    static const U32 col[] = { 4UL << 16, 0xC0C0C0C0UL, 0xC0C0C0C0UL, 0xC0C0C0C0UL, 0, 0, 0,
        0xFFFFFFFFUL, 0xFFFFFFFFUL, 0xFFFFFFFFUL, 0, 0, 0x80808080UL, 0 };
    static const char *const say[] = { "This is the screen mode you have chosen.",
        "You should see a black line along all four edges.", "Windows comes back in 8 seconds, or when you click." };
    U32 st[32], rp;
    long h = mode_lines(&id, m), i, n, k = 0;
    void *t;
#define RECT_(x, y, x2, y2, c) call(Gfx, -342, c, 0, 0, 0, 0, rp, 0), call(Gfx, -306, x, y, x2, y2, 0, rp, 0)
    st[k++] = 0x80000023UL, st[k++] = SCRW;
    st[k++] = 0x80000024UL, st[k++] = h;
    st[k++] = 0x80000025UL, st[k++] = 2;
    st[k++] = 0x80000032UL, st[k++] = id ? id : 0x8004UL;
    st[k++] = 0x80000034UL, st[k++] = 3;
    st[k++] = 0x80000036UL, st[k++] = 0;
    st[k++] = 0x80000038UL, st[k++] = 1;
    st[k++] = 0x80000039UL, st[k++] = 1;
    st[k++] = 0x8000002DUL, st[k++] = 0x000F;           /* SA_Type: CUSTOMSCREEN */
    if ((n = mode_top(id, h)) != 0)
        st[k++] = 0x80000022UL, st[k++] = (U32)n;
    st[k] = 0;
    t = (void *)call(Int, -612, 0, 0, 0, 0, 0, P(st), 0);
    if (!t)
        return 1;
    rp = P(t) + 84;
    call(Gfx, -882, 0, 0, 0, 0, P(t) + 44, P(col), 0);
    RECT_(0, 0, SCRW - 1, h - 1, 1);
    RECT_(1, 1, SCRW - 2, h - 2, 2);
    RECT_(8, 8, SCRW - 9, h - 9, 0);
    RECT_(60, h / 2 - 50, 579, h / 2 + 50, 1);
    RECT_(61, h / 2 - 49, 578, h / 2 + 49, 2);
    RECT_(61, h / 2 - 49, 578, h / 2 - 34, 3);
    call(Gfx, -342, 1, 0, 0, 0, 0, rp, 0);
    call(Gfx, -354, 0, 0, 0, 0, 0, rp, 0);              /* SetDrMd: JAM1 */
    for (i = 0; i < 3; i++) {
        n = len(say[i]);
        call(Gfx, -240, 320 - (call(Gfx, -54, n, 0, 0, 0, P(say[i]), rp, 0) & 0xFFFF) / 2, h / 2 - 8 + i * 16, 0, 0, 0, rp, 0);
        call(Gfx, -60, n, 0, 0, 0, P(say[i]), rp, 0);
    }
    for (i = 0; i < 80; i++) {
        Delay(5);
        if (i > 5 && !(*(volatile U8 *)0xBFE001UL & 0x40))
            break;
    }
    call(Int, -66, 0, 0, 0, 0, P(t), 0, 0);
    return 0;
}
static int laced(U32 id) { return !id || id == 0x8004 || id == 0x19004 || id == 0x29004; }
static long a_screen(SYSSCREEN *s)
{
    static U32 st[48], wt[32];
    static const U16 pens[] = { 0, 1, 1, 2, 1, 3, 2, 0, 2, 1, 2, 1, 0xFFFF };
    static const U32 sprbase[] = { 0x8000002CUL, 0, 0x8000002DUL, 0, 0x80000005UL, 1, 0 }; /* VTAG_SPEVEN/SPODD_BASE_SET, BORDERBLANK_SET */
#define C3(r, g, b) r * 0x01010101UL, g * 0x01010101UL, b * 0x01010101UL
    static const U32 amicol[] = { 16UL << 16, C3(0xC0, 0xC0, 0xC0), C3(0, 0, 0), C3(0xFF, 0xFF, 0xFF), C3(0, 0, 0x80),
        C3(0x80, 0x80, 0x80), C3(0xE0, 0xE0, 0xE0), C3(0xBB, 0xAA, 0x99), C3(0xFF, 0xBB, 0xAA),
        C3(0xFF, 0, 0), C3(0, 0x80, 0), C3(0, 0, 0xFF), C3(0xFF, 0xFF, 0), C3(0, 0x80, 0x80), C3(0x80, 0, 0x80),
        C3(0x80, 0x40, 0), C3(0x66, 0x88, 0xBB), 0 };
    U32 id = setting("DisplayID=", 16), port, m;
    int again_ = 0;
    int k = 0, i;
    m = setting("Lines=", 10);
    if (!(*(volatile U16 *)0xDFF016UL & 0x400))
        id = m = 0;                     /* the right mouse button: the usual mode, whatever was chosen */
    scrh = mode_lines(&id, m);
    /* AGA's 64-bit bitplane fetches (SetPatch's work, but it may not have
       run): without them the display takes most of the chip memory's time */
    call(Gfx, -888, 0xFFFFFFFFUL, 0, 0, 0, 0, 0, 0);        /* SetChipRev(SETCHIPREV_BEST) */
    chip = AllocMem(SCRW / 8 * (SCRH + 1) * 4 + 16, 0x10002UL);   /* MEMF_CHIP | MEMF_CLEAR */
    if (B(Gfx, 236) & 1)                /* ChipRevBits0: blits of any size (ECS, AGA) */
        bltchip = AllocMem(BLTCHIP, 2);
    s->chip = bltchip, s->chipsize = bltchip ? BLTCHIP : 0;
    ptrchip = AllocMem(256, 0x10002UL);
    if (!chip || !ptrchip)
        return 0;
    s->planes = (U8 *)((P(chip) + 7) & ~7UL);
    /* (all planes have the same distance between lines) */
    plane5 = AllocMem(SCRW / 8 * 4 * SCRH + 8, 0x10002UL);
    if (!plane5)
        return 0;
    s->width = SCRW, s->height = SCRH, s->rowbytes = SCRW / 8;
    W(bitmap, 0) = SCRW / 8 * 4, W(bitmap, 2) = SCRH, B(bitmap, 5) = 5;
    for (i = 0; i < 4; i++)
        L(bitmap, 8 + 4 * i) = P(s->planes) + i * (SCRW / 8);
    L(bitmap, 24) = (P(plane5) + 7) & ~7UL;
    for (i = 0; i < 40; i++)
        mixmap[i] = bitmap[i];
    B(mixmap, 5) = 8;
    for (i = 0; i < 4; i++)
        L(mixmap, 24 + 4 * i) = L(bitmap, 8 + 4 * i) + SCRW / 8 * 4;
again:
    mixcan = (B(Gfx, 236) & 8) && laced(id);            /* AA Lisa */
    k = 0;
    st[k++] = 0x80000023UL, st[k++] = SCRW;         /* SA_Width */
    st[k++] = 0x80000024UL, st[k++] = SCRH;         /* SA_Height */
    st[k++] = 0x80000025UL, st[k++] = mixcan ? 8 : 5;       /* SA_Depth (8: for its 256 colours only) */
    st[k++] = 0x80000028UL, st[k++] = P("Windows"); /* SA_Title */
    st[k++] = 0x8000002FUL, st[k++] = P("WINDOWS"); /* SA_PubName */
    st[k++] = 0x8000003AUL, st[k++] = P(pens);
    st[k++] = 0x80000044UL, st[k++] = P(sprbase);   /* SA_VideoControl */
    st[k++] = 0x8000002EUL, st[k++] = P(mixcan ? mixmap : bitmap);       /* SA_BitMap */
    st[k++] = 0x80000032UL, st[k++] = id ? id : 0x8004UL;   /* SA_DisplayID: HIRESLACE */
    st[k++] = 0x80000034UL, st[k++] = 3;            /* SA_Overscan: OSCAN_MAX */
    st[k++] = 0x80000036UL, st[k++] = 0;            /* SA_ShowTitle */
    st[k++] = 0x80000038UL, st[k++] = 1;            /* SA_Quiet */
    st[k++] = 0x80000039UL, st[k++] = 1;            /* SA_AutoScroll: a mode of fewer lines follows the pointer */
    {
        long top = mode_top(id, SCRH);
        if (top)
            st[k++] = 0x80000022UL, st[k++] = (U32)top; /* SA_Top */
    }
    st[k] = 0;
    scr = (void *)call(Int, -612, 0, 0, 0, 0, 0, P(st), 0);
    if (!scr && id) {
        id = scrh < 350 ? 0x8000 : 0;
        if (again_)
            return 0;
        again_ = 1;
        goto again;
    }
    if (!scr)
        return 0;
    if (mixcan) {                       /* it is one of 5 planes for whoever draws on it */
        U32 dri = call(Int, -690, 0, 0, 0, 0, P(scr), 0, 0);    /* GetScreenDrawInfo */
        L(P(scr) + 84, 4) = P(bitmap), B(P(scr) + 184, 5) = 5;  /* RastPort's; sc_BitMap */
        if (dri)
            W(dri, 12) = 5, call(Int, -696, 0, 0, 0, 0, P(scr), dri, 0);
        L(L(P(scr) + 44, 36), 4) = P(bitmap);
        call(Int, -378, 0, 0, 0, 0, P(scr), 0, 0);
        call(Int, -390, 0, 0, 0, 0, 0, 0, 0);
    }
    mixwant = setting("Deflicker=", 10) != 0;
    call(Gfx, -882, 0, 0, 0, 0, P(scr) + 44, P(amicol), 0);
    for (i = 16; i < (mixcan ? 256 : 32); i++) {         /* ObtainPen: Windows' are not to be had */
        U32 r[10];
        r[0] = i, r[1] = r[2] = r[3] = 0, r[4] = 3, r[5] = 0, r[6] = L(P(scr) + 44, 4), r[7] = r[8] = r[9] = 0;
        lvo(Gfx, -954, r);
    }
    bfhook[2] = P(expose);
    k = 0;
    wt[k++] = 0x80000064UL, wt[k++] = 0;            /* WA_Left */
    wt[k++] = 0x80000065UL, wt[k++] = 0;
    wt[k++] = 0x80000066UL, wt[k++] = SCRW;
    wt[k++] = 0x80000067UL, wt[k++] = SCRH;
    wt[k++] = 0x8000006AUL, wt[k++] = 8 | 0x10 | 0x400; /* WA_IDCMP: buttons, moves, raw keys */
    /* WA_Flags: BACKDROP, REPORTMOUSE, BORDERLESS, ACTIVATE, RMBTRAP, NOCAREREFRESH, SIMPLE_REFRESH */
    wt[k++] = 0x8000006BUL, wt[k++] = 0x100 | 0x200 | 0x800 | 0x1000 | 0x10000UL | 0x20000UL | 0x40;
    wt[k++] = 0x8000007FUL, wt[k++] = P(bfhook);    /* WA_BackFill */
    wt[k++] = 0x80000070UL, wt[k++] = P(scr);       /* WA_CustomScreen */
    wt[k++] = 0x80000093UL + 0, wt[k++] = 0;
    wt[k - 2] = 0, wt[k] = 0;
    win = (void *)call(Int, -606, 0, 0, 0, 0, 0, P(wt), 0);
    port = win ? L(win, 86) : 0;
    m = port;
    if (m) {
        call(Int, -552, 0, 0, 0, 0, P(scr), 0, 0);          /* PubScreenStatus: open to all */
        call(Int, -540, 0, 0, 0, 0, P("WINDOWS"), 0, 0);    /* SetDefaultPubScreen */
        call(Int, -546, 1, 0, 0, 0, 0, 0, 0);               /* SetPubScreenModes: SHANGHAI */
    }
    if (m)
        mixset();
    return m != 0;
}

/* ---- the pointer: colours 1 black, 2 white (the Amiga pens'); black for what a PC inverts ---- */
static void a_cursor(const U8 *am, const U8 *xm, long hx, long hy)
{
    static U32 t[16], t2[16];
    U8 *d = ptrchip;
    void *old = ptrobj;
    int y, x, k = 0;
    if (!win)
        return;
    for (y = 0; y < 32; y++)
        for (x = 0; x < 4; x++) {
            U8 a = am ? am[y * 4 + x] : 0xFF, o = am ? xm[y * 4 + x] : 0;
            d[y * 4 + x] = ~(a ^ o) & 0xFF;     /* black, or both 1: inverted */
            if (!am) d[y * 4 + x] = 0;
            d[128 + y * 4 + x] = o & ~a;
            /* a=1 o=0 transparent; a=0 o=0 black (1); a=0 o=1 white (2); a=1 o=1 black (1) */
        }
    if (scrh < 350) {                   /* half the lines, of each two the one most unlike the last */
        const U32 *s0 = (const U32 *)(const void *)d;
        for (y = 0; y < 16; y++) {
            U32 a0 = s0[y * 2], a1 = s0[y * 2 + 1], b0 = s0[32 + y * 2], b1 = s0[33 + y * 2];
            int two = y && a0 == ((U32 *)(void *)d)[y - 1] && b0 == t2[y - 1];
            ((U32 *)(void *)d)[y] = two ? a1 : a0;
            t2[y] = two ? b1 : b0;
        }
        for (y = 0; y < 16; y++)
            ((U32 *)(void *)d)[32 + y] = t2[y];
        for (; y < 32; y++)
            ((U32 *)(void *)d)[y] = ((U32 *)(void *)d)[32 + y] = 0;
        hy /= 2;
    }
    W(pbm, 0) = 4, W(pbm, 2) = scrh < 350 ? 16 : 32, B(pbm, 5) = 2;
    L(pbm, 8) = P(d), L(pbm, 12) = P(d) + 128;
    t[k++] = 0x80039001UL, t[k++] = P(pbm);     /* POINTERA_BitMap */
    t[k++] = 0x80039002UL, t[k++] = -hx;        /* XOffset */
    t[k++] = 0x80039003UL, t[k++] = -hy;        /* YOffset */
    t[k++] = 0x80039004UL, t[k++] = 2;          /* WordWidth */
    t[k++] = 0x80039005UL, t[k++] = 6;          /* XResolution: hires */
    t[k++] = 0x80039006UL, t[k++] = 4;          /* YResolution: the screen's */
    t[k] = 0;
    ptrobj = (void *)call(Int, -636, 0, 0, 0, 0, 0, P("pointerclass"), P(t));
    if (!ptrobj) {
        ptrobj = old;
        return;
    }
    k = 0;
    t[k++] = 0x80000097UL, t[k++] = P(ptrobj);  /* WA_Pointer */
    t[k] = 0;
    call(Int, -816, 0, 0, 0, 0, P(win), P(t), 0);       /* SetWindowPointerA */
    for (y = 0; y < ncov; y++)
        call(Int, -816, 0, 0, 0, 0, cov[y].w, P(t), 0);
    if (old)
        call(Int, -642, 0, 0, 0, 0, P(old), 0, 0);      /* DisposeObject */
}
static void a_movecursor(long x, long y) {}
/* ---- the Amiga's windows among Windows' ---- */
static long ours(U32 w)
{
    long i;
    if (w == P(win))
        return 1;
    for (i = 0; i < ncov; i++)
        if (cov[i].w == w)
            return 2;
    return 0;
}
/* the screen's windows from the front, but ours at the back */
static long order(U32 *o, long max)
{
    U32 l, w, lk = call(Int, -414, 0, 0, 0, 0, 0, 0, 0);    /* LockIBase */
    long n = 0, i;
    for (l = L(P(scr) + 224, 0); l && n < max; l = L(l, 4)) {
        w = L(l, 40);
        if (!w || w == P(win))
            continue;
        for (i = 0; i < n && o[i] != w; i++)    /* (GIMMEZEROZERO: two layers) */
            ;
        if (i == n)
            o[n++] = w;
    }
    call(Int, -420, 0, 0, 0, 0, lk, 0, 0);
    return n;
}
#define NWIN 16
static SYSWIN wins[NWIN];
static long nwins, wins_changed;
static int mixhide(void) { return nwins != 0; }
static volatile struct { U32 w, at, size; } covered[NWIN];       /* the last a_cover's */
static volatile long hurry;
static U32 zfirst, zlast;
static long wins_drop(U32 w);
static void wins_poll(void)
{
    static SYSWIN now[NWIN];
    U32 o[100], first = 0, last = 0, lk;
    long n = order(o, 100), i, k = 0, j;
    lk = call(Int, -414, 0, 0, 0, 0, 0, 0, 0);
    for (i = 0; i < n && k < NWIN; i++) {
        SYSWIN *s = &now[k];
        const char *t;
        U32 w;
        long a = ours(o[i]);
        if (!first)
            first = o[i];
        last = o[i];
        if (a)
            continue;
        for (w = L(scr, 4); w && w != o[i]; w = L(w, 0))    /* still there? */
            ;
        if (!w)
            continue;
        for (j = 0; j < (long)sizeof *s; j++)
            ((char *)s)[j] = 0;
        s->serial = w;
        s->x = W(w, 4), s->y = W(w, 6), s->cx = W(w, 8), s->cy = W(w, 10);
        s->active = L(Int, 52) == w;
        s->left = B(w, 54), s->top = B(w, 55), s->right = B(w, 56), s->bottom = B(w, 57);
        s->flags = (L(w, 24) & 2 ? 1 : 0) | (L(w, 24) & 1 ? 2 : 0);     /* DRAGBAR, SIZEGADGET */
        t = (const char *)L(w, 32);
        for (j = 0; t && t[j] && j < 63; j++)
            s->text[j] = t[j];
        s->drop = wins_drop(w);
        k++;
    }
    call(Int, -420, 0, 0, 0, 0, lk, 0, 0);
    for (i = 0; i < k; i++) {
        for (j = 0; j < nwins && wins[j].serial != now[i].serial; j++)
            ;
        now[i].z = j < nwins ? wins[j].z : 1;
        if (now[i].serial == first && zfirst != first)
            now[i].z = 1;
        else if (now[i].serial == last && zlast != last && first != last && j < nwins)
            now[i].z = 2;
    }
    zfirst = first, zlast = last;
    for (i = 0; i < (long)(k * sizeof *now) && ((char *)now)[i] == ((char *)wins)[i]; i++)
        ;
    if (k == nwins && i == (long)(k * sizeof *now))
        return;
    for (i = 0; i < k; i++)
        wins[i] = now[i];
    nwins = k;
    wins_changed = 1;
    mixset();
}
static void cov_close(long i)
{
    U32 w = cov[i].w, m, nx;
    Forbid();                           /* its messages, and the port is win's */
    for (m = L(L(win, 86), 20); (nx = L(m, 0)) != 0; m = nx)
        if (L(m, 44) == w) {
            call(Exec, -252, 0, 0, 0, 0, 0, m, 0);          /* Remove */
            ReplyMsg(m);
        }
    L(w, 86) = 0;
    call(Int, -150, 0, 0, 0, 0, w, 0, 0);                   /* ModifyIDCMP(w, 0) */
    Permit();
    if (L(Int, 52) == w)
        call(Int, -450, 0, 0, 0, 0, P(win), 0, 0);
    call(Int, -72, 0, 0, 0, 0, w, 0, 0);
    cov[i] = cov[--ncov];
}
static void cov_open(const SYSCOVER *c)
{
    U32 t[24];
    long k = 0, x = c->x, y = c->y, x2 = x + c->cx, y2 = y + c->cy;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x2 > SCRW) x2 = SCRW;
    if (y2 > SCRH) y2 = SCRH;
    if (x2 <= x || y2 <= y || ncov == NCOV)
        return;
    t[k++] = 0x80000064UL, t[k++] = x;
    t[k++] = 0x80000065UL, t[k++] = y;
    t[k++] = 0x80000066UL, t[k++] = x2 - x;
    t[k++] = 0x80000067UL, t[k++] = y2 - y;
    t[k++] = 0x8000006AUL, t[k++] = 0;
    /* REPORTMOUSE, BORDERLESS, RMBTRAP, NOCAREREFRESH, SIMPLE_REFRESH */
    t[k++] = 0x8000006BUL, t[k++] = 0x200 | 0x800 | 0x10000UL | 0x20000UL | 0x40;
    t[k++] = 0x80000070UL, t[k++] = P(scr);
    t[k++] = 0x8000007FUL, t[k++] = P(bfhook);
    if (ptrobj)
        t[k++] = 0x80000097UL, t[k++] = P(ptrobj);
    t[k] = 0;
    k = call(Int, -606, 0, 0, 0, 0, 0, P(t), 0);
    if (!k)
        return;
    L(k, 86) = L(win, 86);
    call(Int, -150, 8 | 0x10 | 0x400, 0, 0, 0, k, 0, 0);    /* ModifyIDCMP */
    cov[ncov].w = k, cov[ncov].key = c->key;
    cov[ncov].x = c->x, cov[ncov].y = c->y, cov[ncov].cx = c->cx, cov[ncov].cy = c->cy;
    ncov++;
}
static long cov_find(const SYSCOVER *c)
{
    long i;
    for (i = 0; i < ncov; i++)
        if (cov[i].key == c->key && cov[i].x == c->x && cov[i].y == c->y && cov[i].cx == c->cx && cov[i].cy == c->cy)
            return i;
    return -1;
}
/* c: Windows' order, from the front. Intuition's made the same */
static void a_cover(const SYSCOVER *c, long n)
{
    U32 act[100], o[100], w;
    U16 shut[NCOV];                     /* closed only to open again: painted again too */
    long i, j, k, m, na, nshut = 0;
    if (!win)
        return;
    a_blit_wait();
    covering = 1;
    for (i = ncov - 1; i >= 0; i--) {
        for (k = 0; k < n && (c[k].serial || cov_find(&c[k]) != i); k++)
            ;
        if (k == n)
            cov_close(i);
    }
    m = order(o, 100);
    for (i = na = 0; i < m; i++) {      /* those in the list */
        for (k = 0; k < n && c[k].serial != (long)o[i]; k++)
            ;
        if (k < n || ours(o[i]))
            act[na++] = o[i];
    }
    for (k = n - 1, j = na - 1; k >= 0; k--) {      /* right already, from the back */
        if (c[k].serial) {
            for (i = 0; i < na && act[i] != (U32)c[k].serial; i++)
                ;
            if (i == na)
                continue;               /* gone meanwhile */
            w = c[k].serial;
        } else
            w = (i = cov_find(&c[k])) >= 0 ? cov[i].w : 0;
        if (j < 0 || act[j] != w)
            break;
        j--;
    }
    if (k >= 0) {
        for (; j >= 0; j--)
            for (i = 0; i < ncov; i++)
                if (cov[i].w == act[j]) {
                    shut[nshut++] = cov[i].key;
                    cov_close(i);
                    break;
                }
        for (; k >= 0; k--) {
            if (!c[k].serial) {
                cov_open(&c[k]);
                for (i = 0; i < nshut && shut[i] != c[k].key; i++)
                    ;
                for (j = i < nshut ? k + 1 : n; j < n; j++)     /* over an Amiga window? */
                    if (c[j].serial && c[j].x < c[k].x + c[k].cx && c[k].x < c[j].x + c[j].cx &&
                        c[j].y < c[k].y + c[k].cy && c[k].y < c[j].y + c[j].cy) {
                        expose_add(c[k].x, c[k].y, c[k].x + c[k].cx - 1, c[k].y + c[k].cy - 1);
                        break;
                    }
                continue;
            }
            w = c[k].serial;
            for (i = 0; i < 12; i++) {
                m = order(o, 100);
                for (j = 0; j < m && o[j] != w; j++)
                    ;
                if (j == m || !j)
                    break;
                if (!i)
                    call(Int, -312, 0, 0, 0, 0, w, 0, 0);   /* WindowToFront: soon */
                Delay(1);
            }
        }
    }
    covering = 0;
    for (i = k = 0; i < n; i++)
        if (c[i].serial && k < NWIN)
            covered[k].w = c[i].serial, covered[k].at = (long)c[i].x << 16 | (U16)c[i].y,
            covered[k++].size = (long)c[i].cx << 16 | (U16)c[i].cy;
    for (; k < NWIN; k++)
        covered[k].w = 0;
    m = order(o, 100);                  /* our doing, not the user's */
    zfirst = m ? o[0] : 0, zlast = m ? o[m - 1] : 0;
    for (i = 0; i < nwins; i++)
        wins[i].z = 0;
}
static void a_beep(void) { call(Int, -96, 0, 0, 0, 0, P(scr), 0, 0); }

/* ---- input ---- */
static const U8 vks[128] = {
    0xC0, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', 0xBD, 0xBB, 0xDC, 0, 0x60,
    'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', 0xDB, 0xDD, 0, 0x61, 0x62, 0x63,
    'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', 0xBA, 0xDE, 0xDC, 0, 0x64, 0x65, 0x66,
    0xE2, 'Z', 'X', 'C', 'V', 'B', 'N', 'M', 0xBC, 0xBE, 0xBF, 0, 0x6E, 0x67, 0x68, 0x69,
    0x20, 8, 9, 13, 13, 0x1B, 0x2E, 0, 0, 0, 0x6D, 0, 0x26, 0x28, 0x27, 0x25,
    0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x90, 0x91, 0x6F, 0x6A, 0x6B, 0x2D,
    0x10, 0x10, 0x14, 0x11, 0x12, 0, 0, 0,
};
static U8 ralt, numoff, prev1c, prev1q, prev2c, prev2q;
static long maprk(long code, long qual, long dead)
{
    static U8 ev[24], buf[8];
    long n;
    int i;
    for (i = 0; i < 24; i++)
        ev[i] = 0;
    ev[4] = 1;
    W(ev, 6) = code, W(ev, 8) = qual;
    if (dead)
        ev[10] = prev1c, ev[11] = prev1q, ev[12] = prev2c, ev[13] = prev2q;
    n = call(Key, -42, 0, 6, 0, 0, P(ev), P(buf), 0);       /* MapRawKey */
    return n == 1 ? buf[0] : 0;
}
static long a_tochar(long code, long sh)
{
    long q = (sh & 1 ? 1 : 0) | (sh & 2 ? 8 : 0) | (sh & 8 ? 4 : 0) | (ralt ? 0x20 : 0);
    /* (Del: 7Fh in the Amiga's keymaps, no character in Windows) */
    if (code >= 128 || code == 0x46 || (numoff && vks[code] >= 0x60 && vks[code] <= 0x69))
        return 0;
    return maprk(code, q, 1);
}
static long key(SYSEVENT *e, long code)
{
    static const U8 nav[10] = { 0x2D, 0x23, 0x28, 0x22, 0x25, 0x0C, 0x27, 0x24, 0x26, 0x21 };
    long upk = code & 0x80, v, ext = 0;
    code &= 0x7F;
    if (code == 0x65) {                 /* right Alt: the keymap's characters */
        ralt = !upk;
        return 0;
    }
    v = vks[code];
    if (!v)
        return 0;
    if (code < 0x40 && !(v >= 0x60 && v <= 0x6F)) {     /* the keymap's letters */
        long c = up((int)maprk(code, 0, 0));
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9' && code < 11))
            v = c;
    }
    if (v == 0x90 && !upk)
        numoff ^= 1;
    if (numoff && v >= 0x60 && v <= 0x69)
        v = nav[v - 0x60], ext = 2;
    if (v >= 0x21 && v <= 0x2E)
        ext = 2;
    e->type = SE_KEY, e->a = v, e->b = code, e->c = (upk ? 1 : 0) | ext;
    return 1;
}
/* ---- Alt+Tab, Alt+Esc, Alt+F4 and Ctrl+Esc in an Amiga program's window
   among ours ----
   The keyboard is that program's, so these are taken before Intuition sees
   them (an input.device handler above its own), and with them all the keys
   until our window is the active one: those are read before its messages. */
static volatile U8 grabq[32];           /* raw key codes */
static volatile long grabbing, grabask;
static volatile U16 inputs;             /* counts what comes, whoever it is for */
static U32 lastin;
static U32 grabreq, grabport;
static U8 grabint[24] __attribute__((aligned(4)));
static void *selftask;
static void grab(U32 c)
{
    if ((U16)(grabin - grabout) < 32)
        grabq[grabin++ & 31] = (U8)c;
}
void key_hook(U32 e)
{
    long some = 0;
    for (; e; e = L(e, 0)) {
        U32 a, c = W(e, 6), q = W(e, 8);
        if (B(e, 4) == 1 || B(e, 4) == 2)       /* a key, the mouse: ST_IDLE */
            inputs++;
        if (B(e, 4) == 1 && c == 0x5F && (q & 0x38) > 8 && q & 8)      /* Ctrl+Alt+Help */
            watchask = 1;
        if (B(e, 4) != 1 || !win)               /* IECLASS_RAWKEY */
            continue;
        a = L(Int, 52);
        if (grabbing && a == P(win))
            grabbing = 0;
        if (!grabbing) {
            if (!((q & 0x10) && (c == 0x42 || c == 0x45 || c == 0x53)) && !((q & 8) && c == 0x45))
                continue;
            if (!a || L(a, 46) != P(scr) || ours(a))
                continue;
            grabbing = grabask = 1;
            if (q & 3) grab(0x60);              /* what is down already */
            if (q & 8) grab(0x63);
            if (q & 0x10) grab(0x64);
        }
        if (!(q & 0x200))                       /* not a repeat */
            grab(c);
        B(e, 4) = 0;                            /* IECLASS_NULL */
        some = 1;
    }
    if (some)
        call(Exec, -324, 0x8000, 0, 0, 0, 0, P(selftask), 0);   /* Signal */
}
__asm__(
"	.text\n	.globl keyhook\nkeyhook:	movem.l %d1-%d7/%a0-%a6,-(%sp)\n	move.l %a0,-(%sp)\n"
"	jsr key_hook\n	addq.l #4,%sp\n	movem.l (%sp)+,%d1-%d7/%a0-%a6\n	move.l %a0,%d0\n	rts\n");
extern void keyhook(void);
static void grab_start(void)
{
    selftask = FindTask(0);
    grabport = P(CreateMsgPort());
    grabreq = grabport ? P(CreateIORequest(grabport, 48)) : 0;
    if (!grabreq)
        return;
    if (OpenDevice("input.device", 0, grabreq)) {
        DeleteIORequest(grabreq);
        grabreq = 0;
        return;
    }
    grabint[8] = 2, grabint[9] = 60;            /* NT_INTERRUPT; before Intuition's 50 */
    L(grabint, 10) = P("Windows keys");
    L(grabint, 18) = P(keyhook);
    W(grabreq, 28) = 9, L(grabreq, 40) = P(grabint);        /* IND_ADDHANDLER */
    DoIO(grabreq);
}
static void grab_stop(void)
{
    if (grabreq) {
        W(grabreq, 28) = 10, L(grabreq, 40) = P(grabint);   /* IND_REMHANDLER */
        DoIO(grabreq);
        CloseDevice(grabreq);
        DeleteIORequest(grabreq);
    }
    if (grabport)
        DeleteMsgPort(grabport);
    grabreq = grabport = 0;
}
static long apps_changed;
static void apps_replies(void);
static void apps_poll(void);
static long a_input(SYSEVENT *e)
{
    alive = beat;
    void *m;
    static long px = -1, py = -1;
    static U32 looked, wlook;
    if (a_ticks() - looked > 700) {
        looked = a_ticks();
        volumes_poll();
        apps_poll();
    }
    if (snd.busy && snd.heard < 3) {    /* DEBUG: is Paula fetching? */
        snd.heard++;
        lognum("sound: audio DMA ", *(volatile U16 *)0xDFF002UL & 15);
    }
    if (snd.ended) {
        snd.ended = 0;
        lognum("sound: over, ms ", a_ticks() - snd.t0);
        e->type = SE_SOUND, e->a = e->b = e->c = 0;
        return 1;
    }
    apps_replies();
    if (nexp) {
        Forbid();
        nexp--;
        e->type = SE_EXPOSE, e->c = 0;
        e->a = (long)expq[nexp].y << 16 | (U16)expq[nexp].x;
        e->b = (long)expq[nexp].y2 << 16 | (U16)expq[nexp].x2;
        Permit();
        return 1;
    }
    if (win && (hurry || a_ticks() - wlook > 40)) {
        hurry = 0;
        wlook = a_ticks();
        wins_poll();
    }
    if (wins_changed) {
        wins_changed = 0;
        e->type = SE_WINS, e->a = e->b = e->c = 0;
        return 1;
    }
    if (apps_changed) {
        apps_changed = 0;
        e->type = SE_APPS, e->a = e->b = e->c = 0;
        return 1;
    }
    if (changed) {
        e->type = SE_DISK, e->a = changed, e->b = e->c = 0;
        changed = 0;
        return 1;
    }
    /* our screen in front again (Left Amiga+M) with no window active: the
       keyboard is Windows' again */
    if (win && L(Int, 60) == P(scr) && (!L(Int, 52) || L(L(Int, 52), 46) != P(scr))) {
        static U32 last;
        U32 now = a_ticks();
        if (now - last > 250) {
            last = now;
            call(Int, -450, 0, 0, 0, 0, P(win), 0, 0);      /* ActivateWindow */
        }
    }
    {
        static U16 seen;
        if (seen != inputs || L(Int, 60) != P(scr))         /* another screen: in use */
            seen = inputs, lastin = a_ticks();
    }
    if (grabask) {
        grabask = 0;
        call(Int, -450, 0, 0, 0, 0, P(win), 0, 0);          /* ActivateWindow */
    }
    while (grabout != grabin)
        if (key(e, grabq[grabout++ & 31]))
            return 1;
    while (win && (m = GetMsg(L(win, 86))) != 0) {
        U32 c = L(m, 20);
        long code = W(m, 24), q = W(m, 26), x = (short)W(m, 32), y = (short)W(m, 34);
        if (L(m, 44) != P(win) && L(m, 44))     /* a cover's */
            x += (short)W(L(m, 44), 4), y += (short)W(L(m, 44), 6);
        ReplyMsg(m);
        if (x < 0) x = 0;
        if (y < 0) y = 0;
        if (x >= SCRW) x = SCRW - 1;
        if (y >= SCRH) y = SCRH - 1;
        if (c == 0x10) {                /* moves: the last of those waiting */
            U32 port = L(win, 86), n = L(port, 20);
            if (L(n, 0) && L(n, 20) == 0x10)
                continue;
            if (x == px && y == py)
                continue;
            px = x, py = y;
            e->type = SE_MOUSE, e->a = x, e->b = y, e->c = 0;
            return 1;
        }
        if (c == 8) {
            long b = code == 0x68 ? 2 : code == 0xE8 ? 4 : code == 0x69 ? 8 : code == 0xE9 ? 16 : 0;
            if (!b)
                continue;
            px = x, py = y;
            e->type = SE_MOUSE, e->a = x, e->b = y, e->c = b;
            return 1;
        }
        if (c == 0x400) {
            if (key(e, code)) {
                if (!(code & 0x80) && code < 0x60) {
                    /* two keys back, for dead keys */
                    static U8 lc, lq;
                    prev2c = prev1c, prev2q = prev1q;
                    prev1c = lc, prev1q = lq;
                    lc = (U8)code, lq = (U8)q;
                }
                return 1;
            }
        }
    }
    return 0;
}

static void a_flush(void *p, U32 n) { call(Exec, -642, n, 0x808, 0, 0, P(p), 0, 0); }
/* The blitter's registers directly, between graphics.library's OwnBlitter
   and DisownBlitter, as programs that share it do. */
#define GFX0(off) do { register void *a6 __asm__("a6") = Gfx; \
    __asm__ volatile("jsr %c1(%0)" : : "a"(a6), "i"(off) : "d0", "d1", "a0", "a1", "cc", "memory"); } while (0)
#define CUSTOM(o) (0xDFF000UL + (o))
static void a_blit_wait(void)
{
    (void)*(volatile U8 *)CUSTOM(2);    /* (the first reading can be too early) */
    if (*(volatile U8 *)CUSTOM(2) & 0x40)
        GFX0(-228);                     /* WaitBlit */
}
static void a_blit(const SYSBLIT *b, long n)
{
    GFX0(-456);                         /* OwnBlitter */
    for (; n > 0; n--, b++) {
        a_blit_wait();
        *(volatile U32 *)CUSTOM(0x40) = *(const U32 *)&b->con0;
        *(volatile U32 *)CUSTOM(0x44) = *(const U32 *)&b->afwm;
        *(volatile U32 *)CUSTOM(0x48) = P(b->c);
        *(volatile U32 *)CUSTOM(0x4C) = P(b->b);
        *(volatile U32 *)CUSTOM(0x50) = P(b->a);
        *(volatile U32 *)CUSTOM(0x54) = P(b->d);
        *(volatile U32 *)CUSTOM(0x60) = *(const U32 *)&b->cmod;
        *(volatile U32 *)CUSTOM(0x64) = *(const U32 *)&b->amod;
        *(volatile U32 *)CUSTOM(0x70) = *(const U32 *)&b->cdat;
        *(volatile U16 *)CUSTOM(0x74) = b->adat;
        *(volatile U16 *)CUSTOM(0x5C) = b->h;
        *(volatile U16 *)CUSTOM(0x5E) = b->w;       /* starts it */
    }
    GFX0(-462);                         /* DisownBlitter: it may still run */
}
static long restart;
static void pr_close(void);
static void a_exit(long c) { pr_close(); restart = c == EXIT_RESTART ? 1 : c == EXIT_REBOOT ? 2 : 0; ami_done(); }

/* ---- a floppy drive's own work: trackdisk.device, with AmigaDOS kept
   away from the drive meanwhile ---- */
static U8 *dbuf;
static long dsect;
#define DBUF (22 * 512L * 2)            /* a track and the one read back */
static long td(long cmd, void *b, U32 n, U32 at)
{
    W(dreq, 28) = cmd;
    L(dreq, 36) = n, L(dreq, 40) = P(b), L(dreq, 44) = at;
    return (signed char)DoIO(dreq);
}
static void dclose(void)
{
    if (!dport)
        return;
    if (dreq) {
        if (L(dreq, 20)) {              /* io_Device: it was opened */
            td(4, 0, 0, 0);             /* CMD_UPDATE */
            td(5, 0, 0, 0);             /* CMD_CLEAR */
            td(9, 0, 0, 0);             /* TD_MOTOR: off */
            CloseDevice(dreq);
            Inhibit(ddrive ? "DF1:" : "DF0:", 0);
            if (cross[ddrive])
                Inhibit(ddrive ? "PC1:" : "PC0:", 0);
        }
        DeleteIORequest(dreq);
    }
    if (dbuf)
        FreeMem(dbuf, DBUF);
    DeleteMsgPort(dport);
    dport = 0, dreq = 0, dbuf = 0;
}
static long dopen(long d)
{
    static U32 geo[8];
    dclose();
    dport = CreateMsgPort();
    dreq = dport ? CreateIORequest(dport, 56) : 0;
    dbuf = AllocMem(DBUF, 0x10002UL);
    ddrive = d;
    if (!dreq || !dbuf || OpenDevice("trackdisk.device", d, dreq)) {
        if (dreq)
            L(dreq, 20) = 0;
        dclose();
        return DKE_NODRIVE;
    }
    Inhibit(d ? "DF1:" : "DF0:", -1);
    if (cross[d])
        Inhibit(d ? "PC1:" : "PC0:", -1);
    if (td(14, 0, 0, 0) || L(dreq, 32)) {               /* TD_CHANGESTATE */
        dclose();
        return DKE_NODISK;
    }
    dsect = 11;
    if (!td(22, geo, 32, 0) && geo[5] >= 11 && geo[5] <= 22)   /* TD_GETGEOMETRY: 22 in high density */
        dsect = geo[5];
    return dsect;
}
static long derr(void)
{
    long e = IoErr();
    char t[24], *o = cpy(t, "disk error ");
    *o++ = '0' + e / 100 % 10, *o++ = '0' + e / 10 % 10, *o++ = '0' + e % 10, *o++ = '\n', *o = 0;
    a_log(t);
    return e == 226 ? DKE_NODISK : e == 214 ? DKE_PROTECT : e == 225 || e == 213 ? DKE_NOTDOS : DKE_ERROR;
}
static long protected_(void) { return !td(15, 0, 0, 0) && L(dreq, 32); }        /* TD_PROTSTATUS */
/* is the disk of adfid in a real drive? Two equal ones confuse AmigaDOS */
static long twin(void)
{
    U32 d = LockDosList(8 | 1), e = d;
    long r = 0, i;
    while ((e = NextDosEntry(e, 8)) != 0) {
        const U8 *n = (U8 *)(L(e, 40) << 2), *m = (U8 *)adfid;
        if (!L(e, 8) || L(e, 16) != adfid[8] || L(e, 20) != adfid[9] || L(e, 24) != adfid[10])
            continue;
        for (i = 0; i <= m[0] && i < 31 && n[i] == m[i]; i++)
            ;
        if (i > m[0])
            r = 1;
    }
    UnLockDosList(8 | 1);
    return r;
}
/* an image into a drive: the drive's letter, once the file system has it */
static long mount(const char *p)
{
    char v[8];
    long u, i, k, l;
    if (pcd(p) >= 0 && !pf_has(pcd(p)))
        return DKE_ERROR;
    u = adf(1, path(p, 0), 0);
    if (u < 0)
        return u;
    cpy(v, "ADF0:"), v[3] += (char)u;
    for (k = 5; k < NDRV; k++)
        if (on[k] && image[k] == u + 1)
            return k;                   /* it was in already */
    if (twin()) {
        adf(2, 0, u);
        return DKE_COPY;
    }
    if (L(anode[u], 8))                 /* its file system runs: what DiskChange does */
        Inhibit(v, -1), Inhibit(v, 0);
    for (i = 0; i < 40; i++) {
        l = Lock(v);                    /* the first time it starts the file system */
        if (l)
            UnLock(l), volumes();
        for (k = 5; l && k < NDRV; k++)
            if (on[k] && image[k] == u + 1)
                return k;
        Delay(5);
    }
    adf(2, 0, u);
    return DKE_NOTDOS;
}
static long eject(long d)
{
    long u = image[d] - 1, i, k, r;
    char v[8];
    U32 t = L(anode[u], 8);
    for (i = 0; i < NJOB; i++)
        if (jobs[i].state) {
            if (jobs[i].dir == (long)t)
                return DKE_INUSE;
            for (k = 0; jobs[i].wb == 1 && k < jobs[i].nargs; k++)
                if (jobs[i].arg[k * 2] && L(jobs[i].arg[k * 2] << 2, 12) == t)
                    return DKE_INUSE;
        }
    cpy(v, "ADF0:"), v[3] += (char)u;
    DOS(-240, t, 27, 0);                /* DoPkt ACTION_FLUSH: what it keeps, to the file */
    if (!Inhibit(v, -1))
        return DKE_INUSE;
    r = adf(2, 0, u);
    Inhibit(v, 0);
    for (i = 0; i < 40 && on[d]; i++) {
        Delay(5);
        volumes();
    }
    return r;
}
/* ---- partitions: AmigaDOS's devices that are neither floppies nor ours ---- */
static void bstr(char *o, U32 b, long max)
{
    const U8 *s = (const U8 *)(b << 2);
    long i, n = b ? s[0] : 0;
    for (i = 0; i < n && i < max - 1; i++)
        o[i] = s[1 + i];
    o[i] = 0;
}
/* the n-th, or the one called dev */
static long part(long n, SYSPART *p, const char *dev)
{
    U32 d = LockDosList(4 | 1), e = d, *v, task = 0, st;
    char x[40];
    long r = 0, i;
    while (!r && (e = NextDosEntry(e, 4)) != 0) {
        st = L(e, 28);
        if (st < 64 || st & 0xC0000000UL || !call(Exec, -534, 0, 0, 0, 0, 0, st << 2, 0))       /* TypeOfMem: no FileSysStartupMsg */
            continue;
        if (!L(st << 2, 4) || !L(st << 2, 8))
            continue;
        bstr(x, L(st << 2, 4), 40);
        v = (U32 *)(L(st << 2, 8) << 2);
        if (same_name(x, "trackdisk.device") || same_name(x, "adfdisk.device") || same_name(x, "mfm.device") || same_name(x, "w31pc.device") ||
            v[0] < 16 || v[0] > 64 || !v[1] || !v[3] || !v[5] || v[10] < v[9])
            continue;
        bstr(p->dev, L(e, 40), 31);
        if (dev ? !same_name(dev, p->dev) : n--)
            continue;
        p->kb = (v[10] - v[9] + 1) * v[3] * v[5] / 2 * (v[1] >> 7);     /* (blocks of 512 or more) */
        p->dostype = v[16], p->vol[0] = 0, p->used = 0, p->inuse = 0;
        task = L(e, 8);
        r = 1;
    }
    UnLockDosList(4 | 1);
    if (!r)
        return 0;
    if (task) {
        U32 mine[3];
        for (i = 0; i < 3; i++)
            mine[i] = locktask(i == 0 ? "SYS:" : i == 1 ? "PROGDIR:" : drv[2]);
        for (i = 0; i < 3; i++)
            if (mine[i] == task)
                p->inuse = 1;
        for (d = LockDosList(8 | 1), e = d; (e = NextDosEntry(e, 8)) != 0; )
            if (L(e, 8) == task) {
                bstr(p->vol, L(e, 40), 31);
                if (L(e, 28))           /* its locks and open files */
                    p->inuse = 1;
            }
        UnLockDosList(8 | 1);
        if (p->vol[0]) {
            static U32 info[9] __attribute__((aligned(4)));
            char *o = cpy(x, p->dev);
            o[0] = ':', o[1] = 0;
            i = Lock(x);
            if (i) {
                if (DOS(-114, i, info, 0))      /* Info */
                    p->used = (info[4] + 1) / 2 * (info[5] / 512 ? info[5] / 512 : 1);
                UnLock(i);
            }
        }
    }
    for (i = 0; p->dev[i]; i++)
        ;
    p->dev[i] = ':', p->dev[i + 1] = 0;
    return 1;
}
static long partfmt(long type, SYSPART *p)
{
    static SYSPART now;
    char dev[34];
    long i, e;
    cpy(dev, p->dev);
    for (i = 0; dev[i] && dev[i] != ':'; i++)
        ;
    dev[i] = 0;
    if (!part(0, &now, dev))
        return DKE_NODRIVE;
    if (now.inuse)
        return DKE_INUSE;
    if ((now.dostype ^ type) & 0xFFFFFF00UL)            /* another file system's */
        type = now.dostype;
    dev[i] = ':', dev[i + 1] = 0;
    if (!Inhibit(dev, -1))
        return derr();
    e = DOS(-714, dev, p->vol, type) ? 0 : derr();      /* Format */
    Inhibit(dev, 0);
    if (!e) {
        for (i = 0; i < 20; i++) {      /* it has been read again */
            long l = Lock(dev);
            if (l) {
                UnLock(l);
                break;
            }
            Delay(5);
        }
        e = i < 20 ? 0 : DKE_ERROR;
    }
    volsum = 0;
    volumes_poll();
    return e;
}
static long a_disk1(long op, long d, long arg, void *buf)
{
    static const U32 boot[] = {         /* ours: finds dos.library and starts it */
        0x43FA001AUL,                   /* lea name(pc),a1 */
        0x4EAEFFA0UL,                   /* jsr FindResident(a6) */
        0x4A80670AUL,                   /* tst.l d0; beq.s fail */
        0x20402068UL, 0x00167000UL,     /* movea.l d0,a0; movea.l 22(a0),a0; moveq #0,d0 */
        0x4E7570FFUL,                   /* rts; fail: moveq #-1,d0 */
        0x4E750000UL,                   /* rts */
        0x646F732EUL, 0x6C696272UL, 0x61727900UL };     /* "dos.library" */
    long n, i, e, l;
    U32 *w, s;
    if (op == DK_MOUNT)
        return mount(buf);
    if (op == DK_FIND) {
        l = pcd(buf) >= 0 ? -1 : adf(3, path(buf, 0), 0);
        for (i = 5; l >= 0 && i < NDRV; i++)
            if (on[i] && image[i] == l + 1)
                return i;
        return DKE_NODRIVE;
    }
    if (op == DK_PART)
        return part(arg, buf, 0);
    if (op == DK_PARTFMT)
        return partfmt(arg, buf);
    if (d < 0 || d >= NDRV || !on[d])
        return DKE_NODRIVE;
    if (op == DK_IMAGE)
        return image[d];
    if (op == DK_EJECT)
        return image[d] ? eject(d) : DKE_NODRIVE;
    if (op == DK_STATE && d < 2 && pc[d])
        return 0;
    if (op == DK_LABEL && d < 2 && pc[d]) {
        if (pprot[d])
            return DKE_PROTECT;
        changed |= 1UL << d;
        return fat_label((int)d, buf) ? DKE_ERROR : 0;
    }
    if (op == DK_STATE) {
        l = Lock(drv[d]);
        if (!l)
            return derr();
        UnLock(l);
        return 0;
    }
    if (op == DK_NAME) {
        U32 a, b;
        return a_volume(d, buf, &a, &b) ? 0 : DKE_ERROR;
    }
    if (op == DK_LABEL) {
        char c[64];
        l = d < 2 || d > 4 ? 0 : Lock(drv[d]);  /* C: is a drawer: its volume */
        if (l) {
            n = NameFromLock(l, c, 60);
            UnLock(l);
            if (!n)
                return DKE_ERROR;
            for (i = 0; c[i] && c[i] != ':'; i++)
                ;
            c[i++] = ':', c[i] = 0;
        } else
            cpy(c, drv[d]);
        if (!DOS(-720, c, buf, 0))      /* Relabel */
            return derr();
        if (d > 4 && !image[d]) {       /* the letter goes with it */
            char *o = cpy(drv[d], buf);
            o[0] = ':', o[1] = 0;
        }
        return 0;
    }
    if (d > 1)
        return DKE_NODRIVE;
    if (op == DK_OPEN) {
        int k = (int)d;
        if (!popen_(k))
            return DKE_NODRIVE;
        pflush(k), fat_umount(k), pc[k] = 0, dpc = 0;
        l = dopen(d);
        if (l < 0)
            return l;
        ptd(k, 13, 0, 0, 0), pnum[k] = L(preq[k], 32);
        pprot[k] = protected_() != 0;
        if (arg == 2 && td(2, dbuf, 512, 0) && fat_mount(k))    /* the disk that is in: a PC's */
            dpc = fat_spt(k), fat_umount(k);
        else if (arg > 2)               /* one for a PC, of so many sectors */
            dpc = arg == 18 && dsect < 22 ? 0 : arg;
        if (arg > 2 && !dpc)
            return DKE_ERROR;
        return dpc ? dpc : l;
    }
    if (!dport || d != ddrive)
        return DKE_ERROR;
    n = (dpc ? dpc : dsect) * 512;
    if (dpc)
        switch (op) {
        case DK_READ:
            return fat_rdtrack((int)d, (int)arg, (int)dpc, buf) == (1UL << dpc) - 1 ? 0 : DKE_ERROR;
        case DK_WRITE:
            if (pprot[d])
                return DKE_PROTECT;
            if (!buf)
                for (buf = dbuf, i = 0; i < n / 4; i++)
                    ((U32 *)buf)[i] = 0;
            return fat_wrtrack((int)d, (int)arg, (int)dpc, buf) ? DKE_ERROR : 0;
        case DK_INIT:
            return pprot[d] ? DKE_PROTECT : fat_init((int)d, (int)dpc, buf) ? DKE_ERROR : 0;
        case DK_BOOT:
            return DKE_ERROR;
        }
    switch (op) {
    case DK_READ:
        if (td(2, dbuf, n, arg * n))
            return td(14, 0, 0, 0) || !L(dreq, 32) ? DKE_ERROR : DKE_NODISK;
        for (w = (U32 *)dbuf, i = 0; i < n / 4; i++)
            ((U32 *)buf)[i] = w[i];
        return 0;
    case DK_WRITE:
        if (protected_())
            return DKE_PROTECT;
        for (w = (U32 *)dbuf, i = 0; i < n / 4; i++)
            w[i] = buf ? ((U32 *)buf)[i] : 0;
        for (l = 0, e = 1; e && l < 3; l++) {
            e = td(11, dbuf, n, arg * n);               /* TD_FORMAT */
            if (e == 28 || e == 29)                     /* protected; no disk */
                return e == 28 ? DKE_PROTECT : DKE_NODISK;
            if (!e) {
                td(5, 0, 0, 0);
                e = td(2, dbuf + n, n, arg * n);
                for (i = 0; !e && i < n / 4; i++)
                    if (w[i] != w[n / 4 + i])
                        e = 1;
            }
        }
        return e ? DKE_ERROR : 0;
    case DK_CLOSE:
        dclose();
        if (dpc) {
            if (!cross[d])
                pread((int)d);
            vols[d] = pc[d] ? fat_serial((int)d) | 1 : 0, changed |= 1UL << d;
        } else
            pwait[d] = 4;
        dpc = 0;
        return 0;
    case DK_INIT:
        if (protected_())
            return DKE_PROTECT;
        td(4, 0, 0, 0), td(5, 0, 0, 0);
        return DOS(-714, drv[d], buf, 0x444F5300UL | arg) ? 0 : derr();        /* Format */
    case DK_BOOT:
        if (protected_())
            return DKE_PROTECT;
        td(4, 0, 0, 0), td(5, 0, 0, 0);         /* what AmigaDOS wrote goes to the disk first */
        if (td(2, dbuf, 1024, 0))
            return DKE_ERROR;
        w = (U32 *)dbuf;
        w[1] = 0, w[2] = dsect * 80;           /* its root */
        for (i = 0; i < 253; i++)
            w[3 + i] = i < (long)(sizeof boot / 4) ? boot[i] : 0;
        for (s = 0, i = 0; i < 256; i++) {
            U32 v = s + w[i];
            s = v < s ? v + 1 : v;
        }
        w[1] = ~s;
        return td(3, dbuf, 1024, 0) || td(4, 0, 0, 0) ? DKE_ERROR : 0;
    }
    return DKE_ERROR;
}
#include "ramboot.h"
static long a_disk(long op, long d, long arg, void *buf)
{
    if (op == DK_SCAN)
        return a_scan(arg);
    if (op == DK_RAMBOOT)
        return buf ? rb_ready(buf) : (rb_cancel(), 0);
    if (op <= DK_LABEL && d >= 0 && d < 2)      /* (the others can use a file on a PC disk) */
        return FS(a_disk1(op, d, arg, buf));
    return a_disk1(op, d, arg, buf);
}

/* ---- an icon's settings ---- */
/* a new icon for b, the system's own for what it is: a drawer, a program or
   anything else */
static long new_icon(char *b)
{
    static U32 fib[66] __attribute__((aligned(4)));
    long l = Lock(b), type = 4, f, r, n = len(b);
    U32 head = 0;
    U8 *d;
    if (n > 4 && b[n - 5] == ':')       /* (the "Disk" that a_icon puts) */
        type = 1;
    else {
        if (!l)
            return err(0);
        r = Examine(l, fib);
        UnLock(l);
        if (!r)
            return err(0);
        if ((long)fib[1] > 0)
            type = 2;
        else if ((f = Open(b, 1005)) != 0) {
            if (Read(f, &head, 4) == 4 && head == 0x3F3)
                type = 3;
            Close(f);
        }
    }
    d = (U8 *)call(Icon, -120, type, 0, 0, 0, 0, 0, 0);     /* GetDefDiskObject */
    if (!d)
        return 8;
    L(d, 58) = L(d, 62) = 0x80000000UL;                     /* no place yet */
    r = call(Icon, -84, 0, 0, 0, 0, P(b), P(d), 0) ? 0 : 5;
    FreeDiskObject(d);
    return r;
}

/* d's settings with another icon's picture: that one is written, so that
   what newer icon libraries keep beside the planar picture goes too */
static long other_picture(char *b, U8 *d, const char *from)
{
    static const U8 keep[] = { 50, 54, 58, 62, 66, 70, 74 };
    U32 old[7];
    U8 *s, type, rev;
    char *q = path(from, 1);
    long i, r;
    if (isinfo(q))
        q[len(q) - 5] = 0;
    if (q[len(q) - 1] == ':')
        cpy(q + len(q), "Disk");
    s = GetDiskObject(q);
    if (!s)
        return 2;
    type = s[48], rev = s[47];
    s[48] = d[48], s[47] = d[47];       /* (the revision says how long the drawer's data are) */
    for (i = 0; i < 7; i++)
        old[i] = L(s, keep[i]), L(s, keep[i]) = L(d, keep[i]);
    r = call(Icon, -84, 0, 0, 0, 0, P(b), P(s), 0) ? 0 : 5;
    s[48] = type, s[47] = rev;
    for (i = 0; i < 7; i++)
        L(s, keep[i]) = old[i];
    FreeDiskObject(s);
    return r;
}

static long a_icon(long set, const char *p, SYSICON *ic)
{
    static U32 tt[257];
    static U32 fib[66] __attribute__((aligned(4)));
    char *b, *o;
    U8 *d;
    long i, k, n, l, r = 0;
    U32 *t;
    if (!Icon)
        return 2;
    if (pcd(p) >= 0)                    /* a PC's drawers have none */
        return set == 2 ? 0 : 2;
    b = path(p, 0);
    if (isinfo(b))
        b[len(b) - 5] = 0;
    n = len(b);
    if (b[n - 1] == ':')
        cpy(b + n, "Disk");
    if (set == 2)
        return new_icon(b);
    d = GetDiskObject(b);
    if (!d)
        return 2;
    if (set == 3) {
        r = other_picture(b, d, ic->tool);
        FreeDiskObject(d);
        return r;
    }
    if (!set) {
        ic->type = d[48], ic->stack = L(d, 74);
        ic->tool[0] = ic->types[0] = ic->comment[0] = 0;
        if (L(d, 50) && len((char *)L(d, 50)) < 256)
            cpy(ic->tool, (char *)L(d, 50));
        o = ic->types;
        for (t = (U32 *)L(d, 54); t && *t; t++) {
            if (o - ic->types + len((char *)*t) + 2 > (long)sizeof ic->types) {
                r = 8;                  /* not all of them: not to be written back */
                break;
            }
            o = cpy(o, (char *)*t);
            *o++ = '\n', *o = 0;
        }
        l = Lock(b);
        if (l) {
            if (Examine(l, fib))
                ((U8 *)fib)[144 + 79] = 0, cpy(ic->comment, (char *)fib + 144);
            UnLock(l);
        }
    } else {
        U32 tool = L(d, 50), types = L(d, 54);
        for (k = 0, o = ic->types; *o && k < 256; ) {
            tt[k++] = P(o);
            while (*o && *o != '\n')
                o++;
            if (*o)
                *o++ = 0;
        }
        tt[k] = 0;
        L(d, 74) = ic->stack;
        L(d, 50) = ic->tool[0] ? P(ic->tool) : 0;
        L(d, 54) = k ? P(tt) : 0;
        if (!call(Icon, -84, 0, 0, 0, 0, P(b), P(d), 0))        /* PutDiskObject */
            r = IoErr() ? 5 : 8;
        L(d, 50) = tool, L(d, 54) = types;
        l = r ? 0 : Lock(b);
        if (l) {
            i = Examine(l, fib) && !same_name((char *)fib + 144, ic->comment);
            UnLock(l);
            if (i && !SetComment(b, ic->comment))
                r = 5;
        }
    }
    FreeDiskObject(d);
    return r;
}

/* ---- Workbench's part for other programs ----
   Workbench is not running, so nobody shows the icons (AppIcon), menu items
   (AppMenuItem) and drop windows (AppWindow) that programs give to
   workbench.library, which then refuses them. While Windows runs, its six
   functions for them come here: what the library refuses gets a handle of
   ours (HMAGIC), and Windows shows them all. A program may give a handle
   of ours back after Windows has ended: the stubs then stay, and know it. */
#define NAPP 24
typedef struct {
    long kind, serial;                  /* kind 0: free */
    U32 id, user, port, handle, win;
    U8 *img;
    long nimg;
    char text[64];
} APP;
static APP apps[NAPP];
static long apps_serial, apps_in;
static void *Wb;
#define HMAGIC 0x57333148UL
#define STUBS ((1 + 6 * 10) * 4)
static U32 *stubs, aport;               /* stubs: [0] on, then the code, 10 longs each */
static U32 wborig[6];
static long handles;                    /* ours, given and not back yet */
static long apps_out;                   /* messages not answered yet */
static const short wbf[6] = { -48, -54, -60, -66, -72, -78 };

static void apps_text(char *o, const char *s, long n)
{
    while (n-- > 1 && s && *s)
        *o++ = *s++;
    *o = 0;
}
/* a DiskObject's picture, as the beginning of a .info file */
static U8 *apps_image(U32 d, long *size)
{
    U32 im = d ? L(d, 4 + 18) : 0, data;
    long w, h, dep, n, i;
    U8 *o;
    if (!im || W(d, 0) != 0xE310)
        return 0;
    w = W(im, 4), h = W(im, 6), dep = W(im, 8), data = L(im, 10);
    if (!data || w < 1 || h < 1 || dep < 1 || w > 400 || h > 256 || dep > 8)
        return 0;
    n = (w + 15) / 16 * 2 * h * dep;
    o = AllocMem(98 + n, 0x10001);
    if (!o)
        return 0;
    W(o, 0) = 0xE310;
    for (i = 0; i < 20; i++)
        o[78 + i] = ((U8 *)im)[i];
    for (i = 0; i < n; i++)
        o[98 + i] = ((U8 *)data)[i];
    *size = 98 + n;
    return o;
}
static void apps_title(APP *a, char *o);
/* which: wbf's. r: d0-d7, a0-a6 */
long app_hook(long which, U32 *r)
{
    long i, res;
    APP *a = 0;
    U32 keep[15];
    Forbid();
    apps_in++;
    Permit();
    for (i = 0; i < 15; i++)
        keep[i] = r[i];
    if ((which & 1) && r[8] && L(r[8], 0) == HMAGIC)
        res = 1;
    else
        res = orig(wborig[which], keep);
    if (!(which & 1)) {                 /* Add... */
        U8 *img = 0;
        long nimg = 0;
        if (!res && r[9] && r[8]) {
            res = P(AllocMem(8, 0x10001));
            if (res) {
                L(res, 0) = HMAGIC;
                Forbid();
                handles++;
                Permit();
            }
        }
        if (res) {
            if (which == 2)
                img = apps_image(r[11], &nimg);
            Forbid();
            for (i = 0; i < NAPP && apps[i].kind; i++)
                ;
            if (i < NAPP) {
                a = &apps[i];
                a->id = r[0], a->user = r[1], a->handle = res;
                a->port = r[9], a->win = which ? 0 : r[8];
                if (which)
                    apps_text(a->text, (char *)r[8], sizeof a->text);
                else
                    apps_title(a, a->text);
                a->img = img, a->nimg = nimg, img = 0;
                a->serial = ++apps_serial;
                a->kind = which == 0 ? AK_WINDOW : which == 2 ? AK_ICON : AK_MENU;
                apps_changed = 1;
            }
            Permit();
            if (img)
                FreeMem(img, nimg);
        }
    } else {
        U8 *img = 0;
        long nimg = 0;
        Forbid();
        for (i = 0; i < NAPP; i++)
            if (apps[i].kind && apps[i].handle == r[8]) {
                img = apps[i].img, nimg = apps[i].nimg;
                apps[i].img = 0, apps[i].kind = 0;
                apps_changed = 1;
            }
        Permit();
        if (img)
            FreeMem(img, nimg);
        if (r[8] && L(r[8], 0) == HMAGIC) {
            L(r[8], 0) = 0;
            FreeMem(r[8], 8);
            Forbid();
            handles--;
            Permit();
        }
    }
    Forbid();
    apps_in--;
    Permit();
    return res;
}
/* OpenWindow and OpenWindowTagList, while Windows runs: the program that
   opens a window on our screen goes on when Windows has left the place to
   it. What Windows had painted there meanwhile goes: nothing is in the
   window yet but its frame and gadgets */
/* and LockPubScreen, UnlockPubScreen: the screen "Workbench" is ours */
static const short ofs[4] = { -204, -606, -510, -516 };
#define OSTUBS ((1 + 4 * 8) * 4)
static U32 *ostubs, oorig[4];
static long wblocks;
static long iswbname(const char *s)
{
    static const char x[] = "WORKBENCH";
    long i;
    for (i = 0; s && i < 10 && up(s[i]) == x[i]; i++)
        ;
    return i == 10;
}
static long iscovered(U32 w)
{
    long i;
    for (i = 0; i < NWIN; i++)
        if (covered[i].w == w && covered[i].at == L(w, 4) && covered[i].size == L(w, 8))
            return 1;
    return 0;
}
long open_hook(long which, U32 *r)
{
    U32 keep[15], w, rp;
    long i, x, y, x2, y2;
    Forbid();
    apps_in++;
    Permit();
    for (i = 0; i < 15; i++)
        keep[i] = r[i];
    if (which >= 2) {
        Forbid();
        if (iswbname((const char *)r[8]) && scr && (which == 2 || wblocks > 0)) {
            keep[8] = P("WINDOWS");
            wblocks += which == 2 ? 1 : -1;
        }
        Permit();
    }
    w = orig(oorig[which], keep);
    if (which >= 2)
        goto out;
    /* (a process: Delay needs one) */
    if (w && P(FindTask(0)) != P(self) && B(FindTask(0), 8) == 13 && scr && L(w, 46) == P(scr) && !iscovered(w)) {
        hurry = 1;
        call(Exec, -324, 0x8000, 0, 0, 0, 0, P(self), 0);
        for (i = 0; i < 200 && ostubs[0] && !iscovered(w); i++)
            Delay(1);
        rp = L(w, 50);
        if (L(w, 24) & 0x400)           /* GIMMEZEROZERO */
            x = y = 0, x2 = (short)W(w, 112) - 1, y2 = (short)W(w, 114) - 1;
        else
            x = B(w, 54), y = B(w, 55), x2 = (short)W(w, 8) - B(w, 56) - 1, y2 = (short)W(w, 10) - B(w, 57) - 1;
        if (rp && x2 >= x && y2 >= y)
            call(Gfx, -810, x, y, x2, y2, 0, rp, 0);            /* EraseRect */
        if (L(w, 62)) {
            keep[0] = -1, keep[8] = L(w, 62), keep[9] = w, keep[10] = 0, keep[14] = P(Int);
            orig(P(Int) - 432, keep);                           /* RefreshGList */
        }
        call(Int, -456, 0, 0, 0, 0, w, 0, 0);                   /* RefreshWindowFrame */
    }
out:
    Forbid();
    apps_in--;
    Permit();
    return w;
}
static void open_patch(void)
{
    long i;
    ostubs = AllocMem(OSTUBS, 0x10001);
    if (!ostubs)
        return;
    Forbid();
    for (i = 0; i < 4; i++) {           /* as apps_patch's */
        U16 *w = (U16 *)(ostubs + 1 + i * 8);
        oorig[i] = L(Int, ofs[i] + 2);
        *w++ = 0x4AB9, *w++ = P(ostubs) >> 16, *w++ = P(ostubs);
        *w++ = 0x670A;
        *w++ = 0x4878, *w++ = i;
        *w++ = 0x4EF9, *w++ = P(openhook) >> 16, *w++ = P(openhook);
        *w++ = 0x4EF9, *w++ = oorig[i] >> 16, *w++ = oorig[i];
    }
    a_flush(ostubs, OSTUBS);
    for (i = 0; i < 4; i++)
        call(Exec, -420, P(ostubs + 1 + i * 8), 0, 0, 0, (U32)(long)ofs[i], P(Int), 0);
    ostubs[0] = 1;
    Permit();
}
static void open_unpatch(void)
{
    long i, mine = 1;
    if (!ostubs)
        return;
    Forbid();
    ostubs[0] = 0;
    for (i = 0; i < 4; i++)
        if (L(Int, ofs[i] + 2) != P(ostubs + 1 + i * 8))
            mine = 0;
    for (i = 0; mine && i < 4; i++)
        call(Exec, -420, oorig[i], 0, 0, 0, (U32)(long)ofs[i], P(Int), 0);
    Permit();
    do
        Delay(5);
    while (apps_in);
    if (mine)
        FreeMem(ostubs, OSTUBS);
    ostubs = 0;
}
static void apps_patch(void)
{
    long i;
    Wb = OpenLib("workbench.library", 37);
    if (!Wb)
        return;
    aport = P(CreateMsgPort());
    stubs = AllocMem(STUBS, 0x10001);
    if (!stubs || !aport)
        return;
    Forbid();
    for (i = 0; i < 6; i++) {
        U16 *w = (U16 *)(stubs + 1 + i * 10);
        wborig[i] = L(Wb, wbf[i] + 2);
        *w++ = 0x4AB9, *w++ = P(stubs) >> 16, *w++ = P(stubs);          /* tst.l stubs */
        *w++ = 0x670A;                                                  /* beq.s 1f */
        *w++ = 0x4878, *w++ = i;                                        /* pea i.w */
        *w++ = 0x4EF9, *w++ = P(apphook) >> 16, *w++ = P(apphook);      /* jmp apphook */
        if (i & 1) {                                                    /* 1: a handle of ours? */
            *w++ = 0x0C90, *w++ = HMAGIC >> 16, *w++ = (U16)HMAGIC;     /* cmpi.l #HMAGIC,(a0) */
            *w++ = 0x6604, *w++ = 0x7001, *w++ = 0x4E75;                /* bne.s; moveq #1,d0; rts */
        }
        *w++ = 0x4EF9, *w++ = wborig[i] >> 16, *w++ = wborig[i];        /* jmp the library's */
    }
    a_flush(stubs, STUBS);
    for (i = 0; i < 6; i++)
        call(Exec, -420, P(stubs + 1 + i * 10), 0, 0, 0, (U32)(long)wbf[i], P(Wb), 0);     /* SetFunction */
    stubs[0] = 1;
    Permit();
}
static void apps_free(U32 m)
{
    long i;
    if (W(m, 18) == 52) {               /* AP_WCLOSE's */
        FreeMem(m, 100);
        return;
    }
    U32 *arg = (U32 *)(m + 86);
    for (i = 0; i < (long)L(m, 30); i++)
        if (arg[i * 2])
            UnLock(arg[i * 2]);
    FreeMem(m, L(m, 82));
}
static void apps_replies(void)
{
    U32 m;
    while (aport && apps_out > 0 && (m = P(GetMsg(aport))) != 0)
        apps_free(m), apps_out--;
}
static void apps_unpatch(void)
{
    long i, mine = 1;
    if (stubs) {
        Forbid();
        stubs[0] = 0;
        for (i = 0; i < 6; i++)
            if (handles || L(Wb, wbf[i] + 2) != P(stubs + 1 + i * 10))
                mine = 0;               /* handles out, or another program's over ours: they stay */
        for (i = 0; mine && i < 6; i++)
            call(Exec, -420, wborig[i], 0, 0, 0, (U32)(long)wbf[i], P(Wb), 0);
        Permit();
        do                              /* those already in: handles may change yet */
            Delay(5);
        while (apps_in);
        if (mine)
            FreeMem(stubs, STUBS);
        stubs = 0;
    }
    for (i = 0; i < NAPP; i++)
        if (apps[i].kind && apps[i].img)
            FreeMem(apps[i].img, apps[i].nimg);
    for (i = 0; apps_out > 0 && i < 100; i++) {
        apps_replies();
        if (apps_out > 0)
            Delay(2);
    }
    if (aport) {
        if (apps_out > 0) {             /* a program that does not answer */
            Forbid();
            B(aport, 14) = 2;           /* PA_IGNORE: the port is left to it */
            Permit();
        } else
            DeleteMsgPort(aport);
        aport = 0;
    }
    if (Wb)
        CloseLib(Wb);
    Wb = 0;
}
/* a window's title is as it is now; without one, its program's name */
static void apps_title(APP *a, char *o)
{
    const char *s = a->win ? (const char *)L(a->win, 32) : a->text;
    if (a->win && (!s || !*s))
        s = L(a->port, 16) ? (const char *)L(L(a->port, 16), 10) : 0;
    apps_text(o, s, sizeof a->text);
}
static void apps_poll(void)
{
    char t[64];
    long i, k;
    Forbid();
    for (i = 0; i < NAPP; i++)
        if (apps[i].kind && apps[i].win) {
            apps_title(&apps[i], t);
            for (k = 0; t[k] && t[k] == apps[i].text[k]; k++)
                ;
            if (t[k] != apps[i].text[k])
                cpy(apps[i].text, t), apps_changed = 1;
        }
    Permit();
}
static APP *apps_of(long serial)
{
    long i;
    for (i = 0; i < NAPP; i++)
        if (apps[i].kind && apps[i].serial == serial)
            return &apps[i];
    return 0;
}
static long apps_send(long serial, const char *p, long at)
{
    long n = 0, size, i, k;
    const char *s;
    U32 m, *arg, t[3];
    char *o;
    APP *a;
    if (!aport)
        return 1;
    for (s = p; *s; s++)
        n += *s == 1;
    if (n > 200)
        n = 200;
    if (n && pcd(p + 1) >= 0)
        return 1;
    size = 86 + n * (8 + 110);
    m = P(AllocMem(size, 0x10001));
    if (!m)
        return 1;
    arg = (U32 *)(m + 86), o = (char *)(arg + n * 2);
    for (s = p, i = 0; *s && i < n; i++) {
        char one[260], *q;
        for (k = 0, s++; *s && *s != 1; s++)
            if (k < 259)
                one[k++] = *s;
        one[k] = 0;
        k = a_isdir(one);
        q = path(one, 0);
        realname(q);
        if (k)                          /* a drawer: its lock, no name */
            arg[i * 2] = Lock(q);
        else {
            arg[i * 2] = lockdir(q);
            apps_text(o, base(q), 109);
        }
        arg[i * 2 + 1] = P(o);
        o += 110;
    }
    B(m, 8) = 5;                        /* NT_MESSAGE */
    L(m, 14) = aport, W(m, 18) = 86;
    L(m, 30) = n, L(m, 34) = n ? P(arg) : 0;
    W(m, 38) = 1;                       /* AM_VERSION */
    W(m, 42) = W(m, 44) = 20;
    call(Timer, -66, 0, 0, 0, 0, P(t), 0, 0);           /* GetSysTime */
    L(m, 46) = t[0], L(m, 50) = t[1];
    L(m, 82) = size;                    /* (am_Reserved's last: ours) */
    Forbid();
    a = apps_of(serial);
    if (a) {
        W(m, 20) = a->kind, L(m, 22) = a->user, L(m, 26) = a->id;
        if (a->win)
            W(m, 42) = at ? at >> 16 : W(a->win, 8) / 2, W(m, 44) = at ? (U16)at : W(a->win, 10) / 2;
        apps_out++;
        PutMsg(a->port, m);
    }
    Permit();
    if (!a)
        apps_free(m);
    return !a;
}
static long wins_drop(U32 w)
{
    long i;
    for (i = 0; i < NAPP; i++)
        if (apps[i].kind && apps[i].win == w)
            return apps[i].serial;
    return 0;
}
static long wins_close(U32 w)           /* as its close gadget does */
{
    U32 m = P(AllocMem(100, 0x10001)), s;
    long done = 0;
    if (!m || !aport)
        return 1;
    B(m, 8) = 5, L(m, 14) = aport, W(m, 18) = 52;
    L(m, 20) = 0x200, L(m, 28) = L(m, 44) = w;
    Forbid();
    for (s = L(scr, 4); s && s != w; s = L(s, 0))
        ;
    if (s && L(w, 86) && (L(w, 82) & 0x200)) {
        apps_out++;
        PutMsg(L(w, 86), m);
        done = 1;
    }
    Permit();
    if (!done)
        FreeMem(m, 100);
    return !done;
}
static long wins_box(U32 w, short *b)
{
    long i, lo, hi;
    for (i = 0; i < nwins && wins[i].serial != (long)w; i++)
        ;
    if (i == nwins)
        return 0;
    for (i = 0; i < 2; i++) {
        if (L(w, 24) & 1) {             /* its limits */
            lo = (U16)W(w, 16 + 2 * i), hi = (U16)W(w, 20 + 2 * i);
            if (hi && b[2 + i] > hi) b[2 + i] = hi;
            if (b[2 + i] < lo) b[2 + i] = lo;
        } else
            b[2 + i] = W(w, 8 + 2 * i);
        lo = (i ? SCRH : SCRW) - b[2 + i];
        if (lo < 0) {
            b[2 + i] += lo, lo = 0;
            if (!(L(w, 24) & 1))
                return 0;
        }
        if (b[i] > lo) b[i] = lo;
        if (b[i] < 0) b[i] = 0;
    }
    if (b[0] != (short)W(w, 4) || b[1] != (short)W(w, 6) || b[2] != (short)W(w, 8) || b[3] != (short)W(w, 10)) {
        call(Int, -486, b[0], b[1], b[2], b[3], w, 0, 0);       /* ChangeWindowBox */
        hurry = 1;
    }
    return 1;
}
static long a_apps(long op, long n, void *p, long n2)
{
    long i, r = 0;
    APP *a;
    if (op == AP_SEND)
        return apps_send(n, p, n2);
    if (op == AP_WINS) {
        for (i = 0; i < nwins && i < n; i++)
            ((SYSWIN *)p)[i] = wins[i], wins[i].z = 0;
        return i;
    }
    if (op == AP_WCLOSE)
        return wins_close(n);
    if (op == AP_WBOX)
        return wins_box(n, p);
    if (op == AP_FRONT && !n)           /* the keyboard is Windows' */
        return call(Int, -450, 0, 0, 0, 0, P(win), 0, 0), 1;
    if (op == AP_FRONT && !apps_of(n)) {
        for (i = 0; i < nwins && wins[i].serial != n; i++)
            ;
        if (i < nwins && L(Int, 52) != (U32)n)
            call(Int, -450, 0, 0, 0, 0, n, 0, 0);           /* ActivateWindow */
        return i < nwins;
    }
    Forbid();
    if (op == AP_GET) {
        for (i = 0; i < NAPP; i++)
            if (apps[i].kind && !(apps[i].win && L(apps[i].win, 46) == P(scr)) && !n--) {
                SYSAPP *q = p;
                q->kind = apps[i].kind, q->serial = apps[i].serial;
                cpy(q->text, apps[i].text);
                r = 1;
                break;
            }
    } else if ((a = apps_of(n)) != 0) {
        if (op == AP_IMAGE && a->img && a->nimg <= n2) {
            for (i = 0; i < a->nimg; i++)
                ((U8 *)p)[i] = a->img[i];
            r = a->nimg;
        }
        if (op == AP_FRONT && a->win) {
            call(Int, -252, 0, 0, 0, 0, L(a->win, 46), 0, 0);   /* ScreenToFront */
            call(Int, -312, 0, 0, 0, 0, a->win, 0, 0);          /* WindowToFront */
            call(Int, -450, 0, 0, 0, 0, a->win, 0, 0);          /* ActivateWindow */
            r = 1;
        }
    }
    Permit();
    return r;
}

/* ---- the machine's preferences, as they were again at the end ---- */
static U32 prefs0[58], prefs1[58];
static long prefsset;
static long a_setting(long what, long a, long b)
{
    if (what == ST_MODE)
        return !a || !call(Gfx, -798, a, 0, 0, 0, 0, 0, 0);     /* ModeNotAvailable */
    if (what == ST_MIX) {               /* (now, if the screen is one of those) */
        if (b >= 0)
            mixwant = b, mixset();
        return (B(Gfx, 236) & 8) && laced(a);
    }
    if (what == ST_FREE) {
        U32 f = AvailMem(4 | 0x20000);
        return f > 400000L ? (long)(f - 400000L) & ~15L : 0;     /* some for the Amiga's programs */
    }
    if (what == ST_IDLE)
        return grabreq ? a_ticks() - lastin : 0x7FFFFFFFL;
    if (what == ST_LINES)
        return mode_lines((U32 *)&a, b);
    if (what == ST_TEST)
        return mode_test(a, b);
    if (what == ST_TIME) {
        void *r;
        W(treq, 28) = 11;               /* TR_SETSYSTIME */
        L(treq, 32) = a, L(treq, 36) = 0;
        if (DoIO(treq))
            return 5;
        r = (void *)call(Exec, -498, 0, 0, 0, 0, 0, P("battclock.resource"), 0);        /* OpenResource */
        if (r)
            call(r, -18, a, 0, 0, 0, 0, 0, 0);          /* WriteBattClock */
        return 0;
    }
    if (!prefsset) {
        call(Int, -132, 232, 0, 0, 0, P(prefs0), 0, 0);         /* GetPrefs */
        call(Int, -132, 232, 0, 0, 0, P(prefs1), 0, 0);
        prefsset = 1;
    }
    if (what == ST_KEYS) {
        L(prefs1, 12) = a / 1000, L(prefs1, 16) = a % 1000 * 1000;      /* KeyRptDelay */
        L(prefs1, 4) = b / 1000, L(prefs1, 8) = b % 1000 * 1000;        /* KeyRptSpeed */
    } else if (what == ST_MOUSE) {
        W(prefs1, 108) = a;             /* PointerTicks */
        W(prefs1, 124) = (W(prefs1, 124) & 0x7FFF) | (b ? 0x8000 : 0);  /* MOUSE_ACCEL */
    }
    call(Int, -324, 232, 0, 0, 0, P(prefs1), 0, 0);             /* SetPrefs */
    return 0;
}

/* ---- the printer of the Printer preferences, through printer.device ----

   A strip is copied to chip memory, a piece of a multiple of the printer's
   own rows at a time, and dumped (PRD_DUMPRPORT) without a form feed until
   the page's last. The PostScript driver puts every dump in the same place
   of the page: that one gets PostScript of ours (PRD_RAWWRITE), at 300 dots
   an inch: what is not white, in pieces, each an image. */
static void *prport, *prio, *prcm, *prchip;
static U32 prchipn, prbm[10], prrp[25];
static long prrows, prpiece;
static SYSSTRIP prs;
static U8 prsent;                       /* a request is out */
static U8 prps, prhead;                 /* PostScript; its procedures are sent */
static long pry;                        /* rows of the page so far */
#define PSROWS 24
#define PSBUF  72000L

static void pr_close(void)
{
    if (prsent) {
        AbortIO(prio);
        WaitIO(prio);
        prsent = 0;
    }
    if (prio && L(prio, 20) && L(prio, 20) != ~0UL)
        CloseDevice(prio);
    if (prio)
        DeleteIORequest(prio);
    if (prport)
        DeleteMsgPort(prport);
    if (prcm)
        call(Gfx, -576, 0, 0, 0, 0, P(prcm), 0, 0);             /* FreeColorMap */
    if (prchip)
        FreeMem(prchip, prchipn);
    prio = prport = prcm = prchip = 0;
}

static int is_ps(const U8 *t, long n)
{
    static const char ps[] = "postscript";
    long i, k;
    for (i = 0; t && i + 10 <= n; i++) {
        for (k = 0; k < 10 && (t[i + k] | 32) == ps[k]; k++) ;
        if (k == 10)
            return 1;
    }
    return 0;
}

static long pr_open(void)
{
    long i, e;
    if (prio)
        return PRE_INUSE;
    if (!(prport = CreateMsgPort()) || !(prio = CreateIORequest(prport, 62)) ||
        !(prcm = (void *)call(Gfx, -570, 16, 0, 0, 0, 0, 0, 0))) {              /* GetColorMap */
        pr_close();
        return PRE_NONE;
    }
    if ((e = (signed char)OpenDevice("printer.device", 0, prio)) != 0) {
        L(prio, 20) = 0;
        pr_close();
        return e == -6 ? PRE_INUSE : PRE_NONE;                  /* IOERR_UNITBUSY */
    }
    {
        void *seg = (void *)L((void *)L(prio, 20), 92);
        /* (3.2's has no name: its $VER string tells) */
        prps = seg && (is_ps((const U8 *)L((U8 *)seg + 12, 0), 32) || is_ps(seg, L(seg, -4) < 600 ? L(seg, -4) : 600));
        prhead = 0, pry = 0;
    }
    for (i = 0; i < 16; i++)            /* SetRGB4CM */
        call(Gfx, -630, i, pal16[i * 3] >> 4, pal16[i * 3 + 1] >> 4, pal16[i * 3 + 2] >> 4, P(prcm), 0, 0);
    return 0;
}

static U8 *pstext(U8 *d, const char *t) { while (*t) *d++ = *t++; return d; }
static U8 *psnum(U8 *d, long n)
{
    char t[12];
    int i = 0;
    do t[i++] = '0' + n % 10; while ((n /= 10) != 0);
    while (i) *d++ = t[--i];
    *d++ = ' ';
    return d;
}
static U8 *pshex(U8 *d, U8 v)
{
    static const char h[] = "0123456789ABCDEF";
    *d++ = h[v >> 4], *d++ = h[v & 15];
    return d;
}
/* a row as RunLengthDecode takes it, in hex */
static U8 *psrow(U8 *d, const U8 *s, long n)
{
    long i = 0, k, e;
    while (i < n) {
        for (k = 1; i + k < n && k < 128 && s[i + k] == s[i]; k++) ;
        if (k > 1)
            d = pshex(pshex(d, 257 - k), s[i]);
        else {
            for (k = 1; i + k < n && k < 128 && !(i + k + 1 < n && s[i + k] == s[i + k + 1]); k++) ;
            d = pshex(d, k - 1);
            for (e = 0; e < k; e++) d = pshex(d, s[i + e]);
        }
        i += k;
    }
    *d++ = '\n';
    return d;
}
static long ps_piece(void)
{
    static U8 line[8200];
    long row = prs.rowbytes * 4, w = prs.width, n, k, i, colour;
    U8 *d = prchip, *s;
    while (prrows < prs.rows) {
        n = prs.rows - prrows < PSROWS ? prs.rows - prrows : PSROWS;
        s = (U8 *)prs.bits + prrows * row;
        /* white rows before and after are not sent; a colour is one whose planes differ */
        for (k = 0; k < n * row && s[k] == 0xFF; k++) ;
        if (k == n * row) {
            prrows += n, pry += n;
            continue;
        }
        colour = 0;
        for (k = 0; k < n && !colour; k++)
            for (i = 0; i < prs.rowbytes; i++) {
                U8 *q = s + k * row + i, v = *q;
                if (q[prs.rowbytes] != v || q[prs.rowbytes * 2] != v || q[prs.rowbytes * 3] != v) {
                    colour = 1;
                    break;
                }
            }
        if (!prhead) {
            prhead = 1;
            d = pstext(d, "%!PS-Adobe-3.0\n"
                "/B{/D exch def/H exch def/W exch def/Y exch def save 18 currentpagedevice/PageSize get 1 get 18 sub "
                "Y H add 72 mul D div sub translate W 72 mul D div H 72 mul D div scale}def\n"
                "/I{/S currentfile/ASCIIHexDecode filter def 5 dict begin/ImageType 1 def/Width W def/Height H def"
                "/ImageMatrix[W 0 0 H neg 0 H]def/BitsPerComponent exch def/Decode exch def/DataSource S/RunLengthDecode filter def "
                "currentdict end image S flushfile restore}def\n"
                "/M{/DeviceGray setcolorspace[0 1]1 I}def\n/C{[/Indexed/DeviceRGB 15<");
            for (k = 0; k < 48; k++) d = pshex(d, pal16[k]);
            d = pstext(d, ">]setcolorspace[0 15]4 I}def\n");
        }
        d = psnum(psnum(psnum(psnum(d, pry), w), n), 300);
        d = pstext(d, colour ? "B C\n" : "B M\n");
        for (k = 0; k < n; k++, s += row) {
            if (colour) {
                U8 *o = line;
                for (i = 0; i < (w + 1) / 2; i++) {     /* two dots */
                    U8 *q = s + (i >> 2), v = 0;
                    int sh = 6 - (i & 3) * 2, pl;
                    for (pl = 0; pl < 4; pl++, q += prs.rowbytes) {
                        U8 t = *q >> sh;
                        v |= (t >> 1 & 1) << (pl + 4) | (t & 1) << pl;
                    }
                    *o++ = v;
                }
                d = psrow(d, line, (w + 1) / 2);
            } else
                d = psrow(d, s, (w + 7) / 8);
        }
        d = pstext(d, "80>\n");
        prrows += n, pry += n;
        break;
    }
    if (prs.last && prrows >= prs.rows) {
        if (prhead)
            d = pstext(d, "showpage\n");
        pry = 0;
    }
    if (d == (U8 *)prchip)
        return 0;
    W(prio, 28) = 9;                    /* PRD_RAWWRITE */
    ((U8 *)prio)[30] = 0;
    L(prio, 36) = d - (U8 *)prchip;
    L(prio, 40) = P(prchip);
    SendIO(prio);
    prsent = 1;
    return 0;
}

static void pr_request(long w, long rows, U32 special)
{
    W(prio, 28) = 11;                   /* PRD_DUMPRPORT */
    ((U8 *)prio)[30] = 0;
    L(prio, 32) = P(prrp);
    L(prio, 36) = P(prcm);
    L(prio, 40) = 0x8000;               /* (hires) */
    W(prio, 44) = W(prio, 46) = 0;
    W(prio, 48) = w;
    W(prio, 50) = rows;
    L(prio, 52) = w;
    L(prio, 56) = rows;
    W(prio, 60) = special;
}

static long pr_info(SYSPRINTER *i)
{
    long e = pr_open();
    void *seg, *ped;
    if (e)
        return e;
    seg = (void *)L((void *)L(prio, 20), 92);                   /* pd_SegmentData */
    ped = seg ? (U8 *)seg + 12 : 0;
    if (!ped || !(((U8 *)ped)[20] & 1)) {                       /* ped_PrinterClass: PPCF_GFX */
        pr_close();
        return PRE_NONE;
    }
    if (prps) {
        i->xdpi = i->ydpi = 300, i->maxx = 0, i->rows = 1;
        pr_close();
        return 0;
    }
    /* (the driver sets its dots for the density chosen as a dump begins:
       one that prints nothing, SPECIAL_NOPRINT) */
    if ((prchip = AllocMem(prchipn = 1024, 0x10002UL)) != 0) {
        U8 *b = (U8 *)prbm;
        long k;
        W(b, 0) = 8, W(b, 2) = 16, b[4] = 0, b[5] = 4;
        for (k = 0; k < 4; k++)
            L(b, 8 + k * 4) = P(prchip) + k * 2;
        call(Gfx, -198, 0, 0, 0, 0, 0, P(prrp), 0);             /* InitRastPort */
        L(prrp, 4) = P(prbm);
        pr_request(16, 16, 0x3800);
        DoIO(prio);
    }
    i->xdpi = W(ped, 34);
    i->ydpi = W(ped, 36);
    i->maxx = L(ped, 26);
    i->rows = W(ped, 24);
    pr_close();
    return 0;
}

/* the strip's next piece on its way */
static long pr_piece(void)
{
    long n = prs.rows - prrows, k;
    U8 *b = (U8 *)prbm;
    U32 row = prs.rowbytes * 4;
    if (n > prpiece)
        n = prpiece;
    call(Exec, -624, n * row, 0, 0, 0, P(prs.bits) + prrows * row, P(prchip), 0);       /* CopyMem */
    W(b, 0) = row, W(b, 2) = n, b[4] = 0, b[5] = 4;
    for (k = 0; k < 4; k++)
        L(b, 8 + k * 4) = P(prchip) + k * prs.rowbytes;
    call(Gfx, -198, 0, 0, 0, 0, 0, P(prrp), 0);
    L(prrp, 4) = P(prbm);
    prrows += n;
    pr_request(prs.width, n, prs.last && prrows >= prs.rows ? 0x1000 : 0x1800);         /* TRUSTME, NOFORMFEED */
    SendIO(prio);
    prsent = 1;
    return 0;
}

static long a_printer(long op, void *p)
{
    static long own;                    /* the printer's rows */
    switch (op) {
    case PR_INFO: {
        long e = pr_info(p);
        own = e ? 1 : ((SYSPRINTER *)p)->rows;
        if (own < 1)
            own = 1;
        return e;
    }
    case PR_OPEN:
        return pr_open();
    case PR_STRIP: {
        U32 row;
        if (!prio || prsent)
            return -1;
        prs = *(SYSSTRIP *)p;
        prrows = 0;
        if (prps) {
            if (!prchip && !(prchip = AllocMem(prchipn = PSBUF, 0)))
                return -1;
            return ps_piece();
        }
        row = prs.rowbytes * 4;
        for (prpiece = prs.rows; ; prpiece = (prpiece / 2 + own - 1) / own * own) {
            if (prchip && prchipn >= prpiece * row)
                break;
            if (prchip)
                FreeMem(prchip, prchipn);
            prchipn = prpiece * row;
            if ((prchip = AllocMem(prchipn, 2)) != 0)
                break;
            if (prpiece <= own)
                return -1;
        }
        return pr_piece();
    }
    case PR_BUSY:
        if (!prsent)
            return 0;
        if (!CheckIO(prio))
            return 1;
        WaitIO(prio);
        prsent = 0;
        if (((U8 *)prio)[31])
            return -1;
        if (prrows >= prs.rows)
            return 0;
        if (prps)
            ps_piece();
        else
            pr_piece();
        return 1;
    case PR_ABORT:
        prrows = prs.rows;
        if (prsent)
            AbortIO(prio);
        return 0;
    case PR_CLOSE:
        pr_close();
        return 0;
    }
    return -1;
}

static struct sysif S = { a_pool, a_alloc, a_free, a_log, a_ticks, a_wait, a_input, a_tochar, a_screen,
    a_palette, a_cursor, a_movecursor, a_beep, a_open, a_close, a_read, a_write, a_seek, a_unlink,
    a_rename, a_mkdir, a_rmdir, a_isdir, a_findfirst, a_findnext, a_findclose, a_gettime, a_drivetype,
    a_volume, a_exec, a_exit, a_flush, a_blit, a_blit_wait,
    a_disk, a_icon, a_setting, a_stat, a_likeness, a_setattr, a_sound, a_apps, a_cover, a_printer };
#include "watch.h"
extern void kernel_main(struct sysif *s, const char *shell);
void ami_run(void) { watch_start(); grab_start(); apps_patch(); open_patch(); kernel_main(&S, 0); }

static char again_name[140] = "PROGDIR:";
U32 ami_init(void)
{
    long l;
    Exec = (void *)L(0, 4);
    self = FindTask(0);
    if (!L(self, 172)) {                /* pr_CLI: none, from the Workbench */
        WaitPort(P(self) + 92);
        wbmsg = GetMsg(P(self) + 92);
    }
    /* started at boot with the left mouse button held: not wanted now */
    if (L(self, 172) && !(*(volatile U8 *)0xBFE001UL & 0x40))
        return 0;
    Dos = OpenLib("dos.library", 39);
    Int = OpenLib("intuition.library", 39);
    Gfx = OpenLib("graphics.library", 39);
    Key = OpenLib("keymap.library", 37);
    if (!Dos || !Int || !Gfx || !Key)
        return 0;
    {   /* our file's name, to start again */
        char n[108], *b = n, *c = n;
        n[0] = 0;
        if (wbmsg)
            cpy(n, (char *)L(L(wbmsg, 36), 4));         /* sm_ArgList->wa_Name */
        else
            DOS(-576, n, 107, 0);                       /* GetProgramName */
        for (; *c; c++)
            if (*c == '/' || *c == ':')
                b = c + 1;
        cpy(again_name + 8, *b ? b : "Win");
    }
    oldwp = L(self, 184);
    L(self, 184) = 0xFFFFFFFFUL;        /* no "Please insert" requesters */
    Icon = OpenLib("icon.library", 37);      /* (on the disk, not in the ROM, since 3.1.4) */
    tport = CreateMsgPort();
    treq = tport ? CreateIORequest(tport, 40) : 0;
    if (!treq || OpenDevice("timer.device", 1, treq))
        return 0;
    Timer = (void *)L(treq, 20);
    drives();
    l = Lock(path("C:\\DEBUG", 0));
    if (l)
        UnLock(l), logging = 1;
    stack = AllocMem(STACK, 1);
    return stack ? P(stack) + STACK - 16 : 0;
}
/* the program loaded once more, for whoever unloads us: what jumps to it */
extern U32 again_code[], again_data[];
static U32 load_again(int stay)
{
    U32 cli = L(self, 172) << 2, *where, *t, seg, i;
    t = AllocMem(64, 1);                /* (stays: it cannot free itself) */
    seg = t ? LoadSeg(again_name) : 0;
    if (!seg)
        return 0;
    where = wbmsg ? (U32 *)(P(wbmsg) + 24) : (U32 *)(cli + 60);        /* sm_Segment, cli_Module */
    for (i = 0; i < 16; i++)
        t[i] = again_code[i];
    i = again_data - again_code;
    t[i] = P(Dos), t[i + 1] = stay ? 0 : *where, t[i + 2] = (seg << 2) + 4;
    *where = seg;
    call(Exec, -636, 0, 0, 0, 0, 0, 0, 0);      /* CacheClearU */
    return P(t);
}
U32 ami_close(void)
{
    int i, stay;
    U32 next = 0;
    if (Dos) {
        scan_end();
        unlong(0), unlong(1);
        watch_stop();
        sstop();
        open_unpatch();
        grab_stop();
        apps_unpatch();
    }
    dclose();
    stay = pcclose();
    if (restart == 2 && Dos) {
        Delay(125);                     /* the file systems write what they keep */
        rb_set();
        call(Exec, -726, 0, 0, 0, 0, 0, 0, 0);  /* ColdReboot */
    }
    rb_cancel();
    if (prefsset)
        call(Int, -324, 232, 0, 0, 0, P(prefs0), 0, 0);
    for (i = 0; i < NFIND; i++)
        if (fnd[i].lock)
            UnLock(fnd[i].lock);
    if (bltchip) {
        a_blit_wait();
        FreeMem(bltchip, BLTCHIP);
    }
    if (win) {                          /* other programs' windows first */
        covering = 1;
        while (ncov)
            cov_close(0);
        call(Int, -540, 0, 0, 0, 0, 0, 0, 0);
        call(Int, -546, 0, 0, 0, 0, 0, 0, 0);
        while (!(call(Int, -552, 1, 0, 0, 0, P(scr), 0, 0) & 1))    /* PSNF_PRIVATE */
            Delay(10);
    }
    if (win) {
        call(Int, -60, 0, 0, 0, 0, P(win), 0, 0);       /* ClearPointer */
        call(Int, -72, 0, 0, 0, 0, P(win), 0, 0);       /* CloseWindow */
    }
    if (ptrobj)
        call(Int, -642, 0, 0, 0, 0, P(ptrobj), 0, 0);
    if (scr) {
        void *s = scr;
        Forbid();                       /* the launchers' back() */
        scr = 0;
        Permit();
        call(Int, -66, 0, 0, 0, 0, P(s), 0, 0);         /* CloseScreen */
    }
    if (chip)
        FreeMem(chip, SCRW / 8 * (SCRH + 1) * 4 + 16);
    if (plane5)
        FreeMem(plane5, SCRW / 8 * 4 * SCRH + 8);
    if (ptrchip)
        FreeMem(ptrchip, 256);
    mem_done();
    if (pool)
        FreeMem(pool, poolsize);
    if (stack)
        FreeMem(stack, STACK);
    if (Timer)
        CloseDevice(treq);
    if (treq)
        DeleteIORequest(treq);
    if (tport)
        DeleteMsgPort(tport);
    for (i = 0; i < NJOB; i++)          /* the launchers run in our code */
        while (jobs[i].state)
            Delay(10);
    if (Icon) CloseLib(Icon);
    if (Dos && oldwp != 1)
        L(self, 184) = oldwp;
    if (Key) CloseLib(Key);
    if (Gfx) CloseLib(Gfx);
    if (Int) CloseLib(Int);
    if (restart && Dos)
        next = load_again(stay);
    if (next) {
        if (wbmsg)
            PutMsg(P(self) + 92, wbmsg);        /* the next one's */
        return next;
    }
    if (stay)                           /* pcfs.h: what is loaded of us is not taken away */
        L(wbmsg ? P(wbmsg) + 24 : (L(self, 172) << 2) + 60, 0) = 0;
    if (Dos) CloseLib(Dos);
    if (wbmsg) {
        call(Exec, -132, 0, 0, 0, 0, 0, 0, 0);          /* Forbid: until we are gone */
        ReplyMsg(wbmsg);
    }
    return 0;
}
