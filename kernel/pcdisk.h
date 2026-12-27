/* pcdisk.h - a part of amiga.c: PC floppies in A: and B:. The tracks go
   raw by trackdisk.device (mfm.c), the files by fat.c. A disk that
   AmigaDOS makes nothing of is tried as a PC's; with CrossDOS mounted
   (PC0:, PC1:) it is CrossDOS's instead. */
#include "fat.h"
#include "mfm.h"
#define PRAW 29000L
static U32 a_ticks(void);
static void *pport;
static U32 *preq[2];
static U8 *pbuf, *pchk;
static U8 pwait[2], pmotor[2], pprot[2], plost[2];
static U32 pnum[2], pused, dpc;

/* fat.c and the drives' requests are used by turns: Windows, and the process
   that answers the Amiga's programs (pcfs.h) */
static U32 fsem[12];
static U8 psig;
static void fsget(void)
{
    if (!B(fsem, 8))
        call(Exec, -558, 0, 0, 0, 0, P(fsem), 0, 0);    /* InitSemaphore */
    call(Exec, -564, 0, 0, 0, 0, P(fsem), 0, 0);        /* ObtainSemaphore */
}
static void fsput(void) { call(Exec, -570, 0, 0, 0, 0, P(fsem), 0, 0); }
static long fsval(long r) { fsput(); return r; }
#define FS(x) (fsget(), fsval((long)(x)))

static long ptd(int d, long cmd, void *b, U32 n, U32 at)
{
    long r;
    L(pport, 16) = P(FindTask(0)), B(pport, 15) = 4;    /* whoever asks now waits: SIGB_SINGLE */
    W(preq[d], 28) = cmd;
    L(preq[d], 36) = n, L(preq[d], 40) = P(b), L(preq[d], 44) = at;
    r = (signed char)DoIO(preq[d]);
    call(Exec, -306, 0, 16, 0, 0, 0, 0, 0);             /* SetSignal */
    return r;
}
static int popen_(int d)
{
    if (preq[d])
        return 1;
    if (!pport)
        if ((pport = CreateMsgPort()) != 0)
            psig = B(pport, 15);
    if (!pbuf)
        pbuf = AllocMem(PRAW, 2);
    if (!pchk)
        pchk = AllocMem(FAT_SPT * 512L, 0);
    preq[d] = pport && pbuf && pchk ? CreateIORequest(pport, 56) : 0;
    if (preq[d] && OpenDevice("trackdisk.device", d, preq[d]))
        DeleteIORequest(preq[d]), preq[d] = 0;
    return preq[d] != 0;
}
FU fat_rdtrack(int d, int t, int spt, FB *b)
{
    FU good = 0, all = (1UL << spt) - 1;
    int i;
    pused = a_ticks();
    for (i = 0; i < 4 && good != all; i++) {
        if (i == 2)                     /* let the head come again */
            ptd(d, 10, 0, 0, (t < 80 ? t + 20 : t - 20) * 5632UL);     /* TD_SEEK */
        pmotor[d] = 1;
        if (ptd(d, 16, pbuf, spt > 11 ? 28800 : 14400, t))              /* TD_RAWREAD */
            break;
        good |= mfm_decode(pbuf, spt > 11 ? 28800 : 14400, t >> 1, spt, b);
        if (!good && i)                 /* nothing at all: not such a disk */
            break;
    }
    return good;
}
int fat_wrtrack(int d, int t, int spt, const FB *b)
{
    FU n = spt > 11 ? 25400 : 12700, all = (1UL << spt) - 1;
    long i, k, m = spt * 512L / 4;
    pused = a_ticks();
    if (ptd(d, 13, 0, 0, 0) || L(preq[d], 32) != pnum[d])               /* TD_CHANGENUM: another disk */
        return 1;
    for (i = 0; i < 3; i++) {
        mfm_encode(pbuf, n, t >> 1, t & 1, spt, b);
        pmotor[d] = 1;
        if (ptd(d, 17, pbuf, n, t))     /* TD_RAWWRITE */
            return 1;
        if (fat_rdtrack(d, t, spt, pchk) != all)
            continue;
        for (k = 0; k < m && ((U32 *)pchk)[k] == ((const U32 *)b)[k]; k++)
            ;
        if (k == m)
            return 0;
    }
    return 1;
}
int fat_canwrite(int d) { return !pprot[d]; }
static void a_gettime(long *t);
void fat_now(FU *date, FU *time)
{
    long t[7];
    a_gettime(t);
    *date = t[0] < 1980 ? 0x21 : (t[0] - 1980) << 9 | t[1] << 5 | t[2];
    *time = t[3] << 11 | t[4] << 5 | t[5] / 2;
}
FB *fat_mem(FU n) { return AllocMem(n, 0); }

static void plostmsg(int d)
{
    static const char *es[5];
    U32 r[10], arg = P(d ? "B" : "A");
    int i;
    es[0] = (const char *)20, es[1] = 0, es[2] = "Windows";
    es[3] = "The disk in drive %s: could not be written.\nSome of the last files on it may be damaged.";
    es[4] = "OK";
    for (i = 0; i < 10; i++)
        r[i] = 0;
    a_log("PC disk: not written\n");
    r[7] = P(es), r[9] = P(&arg);
    lvo(Int, -588, r);                  /* EasyRequestArgs */
}
static void pflush(int d)
{
    fsget();
    if (pc[d] && fat_dirty(d) && fat_flush(d))
        plost[d] = 1;
    if (preq[d] && pmotor[d])
        ptd(d, 9, 0, 0, 0), pmotor[d] = 0;
    fsput();
}
static void pcross(int d)
{
    fsget();
    pflush(d), fat_umount(d);
    pc[d] = 0, vols[d] = 0;
    fsput();
}
static void pread(int d)                /* is it a PC's? */
{
    pprot[d] = ptd(d, 15, 0, 0, 0) || L(preq[d], 32);
    pc[d] = fat_mount(d);
    lognum(pc[d] ? "PC disk, sectors " : "no PC disk ", fat_spt(d));
}
#include "pcfs.h"
static void pcpoll1(int d)
{
    if (!popen_(d))
        return;
    if (ptd(d, 13, 0, 0, 0))
        return;
    if (L(preq[d], 32) != pnum[d]) {
        pnum[d] = L(preq[d], 32);
        if (pc[d]) {
            if (fat_dirty(d))
                plost[d] = 1;
            fat_umount(d), pc[d] = 0;
            vols[d] = 0, changed |= 1UL << d, volsum = 0;
        }
        pwait[d] = 4;               /* AmigaDOS first */
    } else if (pwait[d]) {
        if (vols[d])
            pwait[d] = 0;
        else if (!--pwait[d] && !cross[d] && !ptd(d, 14, 0, 0, 0) && !L(preq[d], 32)) {
            pread(d);
            if (pc[d])
                vols[d] = fat_serial(d) | 1, changed |= 1UL << d;
        }
    }
    if (a_ticks() - pused > 1200)
        pflush(d);
}
/* every now and then: another disk? is there something to write? */
static void pcpoll(void)
{
    int d;
    static U8 busy;
    if (busy)
        return;
    if (!B(fsem, 8))
        fsget(), fsput();
    for (d = 0; d < 2; d++) {
        if (!on[d] || (dport && ddrive == d))
            continue;
        if (!call(Exec, -576, 0, 0, 0, 0, P(fsem), 0, 0))       /* AttemptSemaphore */
            break;
        pcpoll1(d);
        fsput();
        busy = 1;
        pf_volume(d);
        if (plost[d])
            plost[d] = 0, plostmsg(d);
        busy = 0;
    }
}
static int pcclose(void)                /* 1: our code has to stay */
{
    int d, stay = Dos ? pf_end() : 0;
    if (Dos)
        fsget();
    for (d = 0; d < 2; d++) {
        if (!preq[d])
            continue;
        pflush(d);
        CloseDevice(preq[d]);
        DeleteIORequest(preq[d]);
        preq[d] = 0;
    }
    if (pbuf) FreeMem(pbuf, PRAW);
    if (pchk) FreeMem(pchk, FAT_SPT * 512L);
    if (pport) L(pport, 16) = P(self), B(pport, 15) = psig, DeleteMsgPort(pport);
    pbuf = pchk = 0, pport = 0;
    if (Dos)
        fsput();
    return stay;
}
/* the drive of a path on a PC disk; -1 */
static int pcd(const char *p)
{
    int d = up(*p) - 'A';
    if (d < 0 || d > 1 || !pc[d])
        return -1;
    pused = a_ticks();
    return d;
}
static void pcentry(const FATENT *e, SYSFIND *f)
{
    cpy(f->name, e->name), cpy(f->real, e->real);
    f->size = e->size, f->attr = e->attr, f->date = e->date, f->time = e->time;
    f->prot = (e->attr & 1 ? SP_DELETE | SP_WRITE : 0) | (e->attr & 0x20 ? 0 : SP_ARCHIVE);
}
