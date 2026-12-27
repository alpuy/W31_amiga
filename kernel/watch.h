/* watch.h - part of amiga.c: a process that looks whether Windows goes on.
   If it has not asked for input for 30 seconds, or at Ctrl+Alt+Help, it
   writes to HANG.TXT, in Windows' own directory, what each one was doing;
   tools/hangmap.py gives the addresses their names. When Windows goes on
   after all it says so: it was only busy. */
extern char _start[];
extern const char *k_task_at(long n, unsigned long *o);
#define WTASKS 40
#define WDEPTH 56                       /* longs of each one's stack */
#define WMAIN 900                       /* and of Windows' */
#define WLIMIT 150                      /* beats */
typedef struct { U32 at, sig, got, sp, low, up; char name[28]; U8 state, type; short pri; U32 st[WDEPTH]; } WTASK;
typedef struct {
    U32 msp, n, nt, stop, gfx[8], ib, nest, dma, wt;
    U32 st[WMAIN];
    TRACE tr[NTRACE];
    WTASK t[WTASKS];
} WATCH;
static WATCH *wa;
static volatile U8 watchon, watchend;
static char wfile[300];
static long wf;
static char wbuf[512];
static long wn;
static void wput(const char *s)
{
    for (; *s; s++) {
        if (wn == sizeof wbuf)
            Write(wf, wbuf, wn), wn = 0;
        wbuf[wn++] = *s;
    }
}
static void whex(U32 v)
{
    char t[10];
    long i;
    for (i = 7; i >= 0; i--, v >>= 4)
        t[i] = "0123456789ABCDEF"[v & 15];
    t[8] = ' ', t[9] = 0;
    wput(t);
}
static void wline(const char *s, const U32 *v, long n)
{
    long i;
    wput(s);
    for (i = 0; i < n; i++) {
        if (i && !(i & 7))
            wput("\n  ");
        whex(v[i]);
    }
    wput("\n");
}
static long wok(U32 a)                  /* memory that can be read */
{
    return a > 0x400 && !(a & 1) && call(Exec, -534, 0, 0, 0, 0, 0, a, 0);      /* TypeOfMem */
}
static void wtask(U32 t)
{
    WTASK *w = &wa->t[wa->nt];
    const char *s = (const char *)L(t, 10);
    long i;
    if (wa->nt == WTASKS)
        return;
    wa->nt++;
    w->at = t, w->sig = L(t, 22), w->got = L(t, 26), w->sp = L(t, 54), w->low = L(t, 58), w->up = L(t, 62);
    w->type = B(t, 8), w->state = B(t, 15), w->pri = (signed char)B(t, 9);
    for (i = 0; i < 27 && s && s[i]; i++)
        w->name[i] = s[i] < ' ' ? '?' : s[i];
    w->name[i] = 0;
    for (i = 0; i < WDEPTH; i++)
        w->st[i] = !(w->sp & 1) && (t == traced || w->sp + i * 4 < w->up) && w->sp > 0x400 ? L(w->sp, i * 4) : 0;
}
/* all as it is at one moment: interrupts off, and no longer than that */
static void wsnap(void)
{
    U32 t, sp;
    long i;
    call(Exec, -120, 0, 0, 0, 0, 0, 0, 0);              /* Disable */
    wa->nt = 0, wa->ib = L(Exec, 276);
    for (t = L(Exec, 406); L(t, 0); t = L(t, 0))
        wtask(t);
    for (t = L(Exec, 420); L(t, 0); t = L(t, 0))
        wtask(t);
    wa->msp = sp = L(traced, 54);
    for (i = 0; i < WMAIN; i++)
        wa->st[i] = (i & 31) || wok(sp + i * 4) ? sp & 1 ? 0 : L(sp, i * 4) : 0;
    wa->n = ntrace;
    for (i = 0; i < NTRACE; i++)
        wa->tr[i] = trace[i];
    wa->gfx[0] = W(Gfx, 170), wa->gfx[1] = W(Gfx, 172), wa->gfx[2] = L(Gfx, 188);       /* BlitLock, Nest, Owner */
    wa->gfx[3] = L(Gfx, 174), wa->gfx[4] = L(Gfx, 58), wa->gfx[5] = L(Gfx, 66);         /* those that wait, queues */
    wa->dma = (U32)*(volatile U16 *)0xDFF002UL << 16 | *(volatile U16 *)0xDFF01CUL;     /* DMACONR, INTENAR */
    call(Exec, -126, 0, 0, 0, 0, 0, 0, 0);              /* Enable */
}
static void wopen(void)
{
    wn = 0;
    wf = Open(wfile, 1004);                             /* as it is, or new */
    if (wf && Seek(wf, 0, 1) >= 0 && Seek(wf, 0, 0) > 150000L)
        Close(wf), wf = Open(wfile, 1006);
}
static void wclose(void)
{
    if (wn)
        Write(wf, wbuf, wn);
    Close(wf);
}
static void wreport(long asked)
{
    U32 v[8];
    long i;
    const char *s;
    wsnap();
    wopen();
    if (!wf)
        return;
    wput(asked ? "\n==== asked for\n" : "\n==== Windows does not go on\n");
    v[0] = P(_start), v[1] = traced, v[2] = beat, v[3] = alive, v[4] = W(Exec, 20), v[5] = W(Int, 20);
    v[6] = AvailMem(2), v[7] = AvailMem(4);
    wline("base task beat alive exec int chip fast ", v, 8);
    v[0] = P(Exec), v[1] = P(Dos), v[2] = P(Int), v[3] = P(Gfx), v[4] = P(Icon), v[5] = P(Timer);
    wline("libs ", v, 6);
    wline("blitter lock nest owner waiting q1 q2 ", wa->gfx, 6);
    wline("dma/int ", &wa->dma, 1);
    v[0] = P(stack), v[1] = P(pool), v[2] = poolsize, v[3] = snd.busy, v[4] = snd.state, v[5] = nexp;
    wline("stack pool size sound state expose ", v, 6);
    wput("paths "), wput(pb[0]), wput(" | "), wput(pb[1]), wput("\n");
    Forbid();
    for (i = 0; i < 8 && (s = k_task_at(i, v)) != 0; i++) {
        Permit();                       /* (writing breaks it anyway) */
        wput("program "), wput(s), wline(" ", v, 6);
        Forbid();
    }
    Permit();
    wput("calls: from base offset d1 a0 beat times done, the last one last\n");
    for (i = wa->n > NTRACE ? wa->n - NTRACE : 0; i < (long)wa->n; i++) {
        TRACE *t = &wa->tr[i & (NTRACE - 1)];
        v[0] = t->from, v[1] = t->base, v[2] = -(long)t->off, v[3] = t->d1, v[4] = t->a0, v[5] = t->beat;
        v[6] = t->times, v[7] = t->done;
        wline("c ", v, 8);
    }
    for (i = 0; i < (long)wa->nt; i++) {
        WTASK *t = &wa->t[i];
        wput("task "), wput(t->name);
        v[0] = t->at, v[1] = t->state, v[2] = t->pri, v[3] = t->sig, v[4] = t->got, v[5] = t->sp, v[6] = t->low, v[7] = t->up;
        wline(" : ", v, 8);
        wline("  ", t->st, WDEPTH);
    }
    wline("Windows' stack\n  ", &wa->msp, 1);
    wline("  ", wa->st, WMAIN);
    wput("==== end\n");
    wclose();
}
static void watch(void)
{
    U16 told = 0, last = 0;
    long n = 0;
    L(FindTask(0), 184) = 0xFFFFFFFFUL;         /* no requesters */
    while (!watchend) {
        Delay(10);
        beat++;
        if (watchask) {
            wreport(1);
            watchask = 0;
            if (scr)
                call(Int, -96, 0, 0, 0, 0, P(scr), 0, 0);       /* DisplayBeep: written */
        }
        if (told && alive != last) {
            wopen();
            if (wf)
                wput("---- it went on, after beats "), whex((U16)(beat - last)), wput("\n"), wclose();
            told = 0;
        } else if (!told && (U16)(beat - alive) > WLIMIT && n < 6) {
            n++, told = 1, last = alive;
            wreport(0);
        }
    }
    Forbid();                           /* until we are gone */
    watchon = 0;
}
static void watch_start(void)
{
    U32 t[12];
    long k = 0;
    wa = AllocMem(sizeof(WATCH), 0x10001);
    if (!wa)
        return;
    cpy(wfile, path("C:\\HANG.TXT", 0));
    t[k++] = 0x800003EBUL, t[k++] = P(watch);           /* NP_Entry */
    t[k++] = 0x800003F3UL, t[k++] = 5000;
    t[k++] = 0x800003F5UL, t[k++] = 6;                  /* NP_Priority: above the sound's */
    t[k++] = 0x800003F4UL, t[k++] = P("Windows watch");
    t[k] = 0;
    alive = beat;
    traced = P(self);
    watchon = 1;
    if (!CreateNewProc(t))
        watchon = 0;
}
static void watch_stop(void)
{
    traced = 0;
    watchend = 1;
    while (watchon)
        Delay(5);
    if (wa)
        FreeMem(wa, sizeof(WATCH));
    wa = 0;
}
