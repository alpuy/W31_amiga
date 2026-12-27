/* pcfs.h - a part of amiga.c: the PC floppies as AmigaDOS's PC0: and PC1:,
   for the Amiga's own programs. A process of ours answers the packets with
   the same fat.c as Windows uses, by turns (fsem). When CrossDOS has the
   names it is not needed. pcpoll() mounts and unmounts the disks. */
typedef struct { U32 node; long refs; int gen; } PVOL;
typedef struct PREC {                   /* a lock, or an open file */
    U32 lk[5];                          /* AmigaDOS's FileLock */
    struct PREC *next;
    PVOL *v;
    long h, d, file;
    char p[260];                        /* "\DIR\FILE"; "" the root */
} PREC;
static struct {
    long state, quit;                   /* 0 not yet, 1 here, -1 cannot be */
    U32 dev[2], port[2];                /* its DosList entries, its ports */
    PVOL *v[2];                         /* the disks that are in */
    char name[2][32];
    PREC *recs;
    long left;                          /* Windows goes, it must stay: something is open */
    void *task;
} pf;

/* the disk that is in is the one its volume was made for */
static int pf_ok(int d) { return pc[d] && pf.v[d] && pf.v[d]->gen == fat_gen(d); }
static int pf_has(int d) { return pf.state == 1 && pf.dev[d]; }
static U32 pf_days(FU date)             /* since 1978 */
{
    static const U16 mon[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
    U32 y = (date >> 9) + 1980, m = date >> 5 & 15, day = date & 31;
    if (!m || m > 12)
        m = 1;
    return (y - 1978) * 365 + (y - 1977) / 4 + mon[m - 1] + (day ? day - 1 : 0) + (m > 2 && !(y & 3));
}
static int pf_same(const char *a, const char *b, int under)
{
    while (*a && up((U8)*a) == up((U8)*b))
        a++, b++;
    return !*a && (!*b || (under && *b == '\\'));
}
static void pf_unref(PVOL *v)
{
    if (!--v->refs) {
        DOS(-702, v->node, 0, 0);       /* FreeDosEntry */
        FreeMem(v, sizeof *v);
    }
}
static PREC *pf_new(int d, const char *p, long access)
{
    PREC *r = AllocMem(sizeof *r, 0x10001UL);
    if (!r)
        return 0;
    cpy(r->p, p);
    r->d = d, r->v = pf.v[d], r->v->refs++;
    r->lk[1] = P(r), r->lk[2] = access, r->lk[3] = pf.port[d], r->lk[4] = r->v->node >> 2;
    r->next = pf.recs, pf.recs = r;
    return r;
}
static void pf_free(PREC *r)
{
    PREC **q;
    for (q = &pf.recs; *q && *q != r; q = &(*q)->next)
        ;
    if (*q)
        *q = r->next;
    pf_unref(r->v);
    FreeMem(r, sizeof *r);
}
/* is p in use? excl: by any; else by one that wants it for itself. under: or something in it */
static int pf_used(int d, const char *p, int excl, int under)
{
    PREC *r;
    for (r = pf.recs; r; r = r->next)
        if (r->v == pf.v[d] && (excl || r->lk[2] == (U32)-1) && pf_same(p, r->p, under))
            return 1;
    return 0;
}
/* an AmigaDOS name from a lock: o has 260 */
static long pf_path(int d, U32 lock, U32 name, char *o)
{
    const U8 *s = (const U8 *)(name << 2);
    PREC *r = lock ? (PREC *)L(lock << 2, 4) : 0;
    long n = name ? s[0] : 0, i, k = 0, c;
    if (!pf_ok(d))
        return 226;                     /* no disk */
    if (r && r->v != pf.v[d])
        return 218;                     /* it was another's */
    o[0] = 0;
    for (i = 0; i < n; i++)
        if (s[1 + i] == ':')
            k = i + 1;
    if (r && !(k == 1))
        cpy(o, r->p);
    c = len(o);
    for (i = k; i < n; ) {
        if (s[1 + i] == '/') {          /* nothing before it: the parent */
            if (!c)
                return 205;
            while (c && o[--c] != '\\')
                ;
            o[c] = 0, i++;
            continue;
        }
        if (c > 256)
            return 205;
        o[c++] = '\\';
        for (; i < n && s[1 + i] != '/'; i++) {
            if (c > 256 || s[1 + i] == '\\')
                return 205;
            o[c++] = s[1 + i];
        }
        o[c] = 0;
        i++;                            /* that '/' */
    }
    return 0;
}
static void pf_real(char *p, const FATENT *e)   /* its last name as the disk has it */
{
    long c = len(p);
    while (c && p[c - 1] != '\\')
        c--;
    if (c && c + len(e->real) < 259)
        cpy(p + c, e->real);
}
static void pf_fib(int d, U8 *f, const char *p, const FATENT *e, long key)
{
    const char *n = *p || key > 1 ? e->real : pf.name[d];
    long i, dir = e->attr & 0x10 ? (*p || key > 1 ? 2 : 1) : -3;
    for (i = 0; n[i] && i < 106; i++)
        f[9 + i] = n[i];
    f[8] = (U8)i, f[9 + i] = 0;
    L(f, 0) = key, L(f, 4) = L(f, 120) = dir;
    L(f, 116) = (e->attr & 1 ? 5 : 0) | (e->attr & 0x20 ? 0 : 0x10);
    L(f, 124) = e->size, L(f, 128) = (e->size + 511) / 512;
    L(f, 132) = pf_days(e->date), L(f, 136) = (e->time >> 11) * 60 + (e->time >> 5 & 63), L(f, 140) = (e->time & 31) * 100;
    f[144] = f[145] = 0;
    L(f, 224) = 0;
}
static long pf_why(int d, long r, const char *p)        /* fat.c's error is AmigaDOS's */
{
    FATENT e;
    if (r == 112)
        return 221;
    if (r == 2 || r == 3)
        return 205;
    if (pprot[d])
        return 214;
    if (fat_stat(d, p, &e))
        return e.attr & 1 ? 222 : e.attr & 0x10 ? 216 : 202;
    return 210;                         /* not such a name */
}
static long pf_open(int d, long type, U32 fh, char *p, long *err)
{
    FATENT e;
    PREC *r;
    long h, there = fat_stat(d, p, &e);
    if (there && e.attr & 0x10)
        return *err = 212, 0;
    if (!there && type == 1005)
        return *err = 205, 0;
    if (there && pf_used(d, p, type == 1006, 0))
        return *err = 202, 0;
    h = fat_open(d, p, type == 1006 || !there);
    if (h < 0)
        return *err = pf_why(d, there ? 5 : 210, p), 0;
    if (there)
        pf_real(p, &e);
    r = pf_new(d, p, type == 1006 ? (U32)-1 : (U32)-2);
    if (!r) {
        fat_close(h);
        return *err = 103, 0;
    }
    r->file = 1, r->h = h;
    L(fh << 2, 36) = P(r);
    return -1;
}
/* one packet: its answer, *err the error */
static long pf_do(int d, U32 *k, long *err)
{
    static char p[262], q[262];
    static FATENT e;
    U32 *a = k + 5, *o;
    long type = k[2], r = 0, n, m;
    PREC *f, *g;
    *err = 0;
    switch (type) {
    case 1027: return -1;               /* a file system? Yes */
    case 15:                            /* free a lock */
        if (a[0])
            pf_free((PREC *)L(a[0] << 2, 4));
        return -1;
    case 1007:                          /* close */
        f = (PREC *)a[0];
        fat_close(f->h);
        pf_free(f);
        return -1;
    case 25: case 26:                   /* the disk */
        o = (U32 *)(a[type == 26] << 2);
        for (n = 0; n < 9; n++)
            o[n] = 0;
        o[1] = d, o[2] = pprot[d] ? 80 : 82, o[5] = 512, o[6] = 0xFFFFFFFFUL;
        if (pf_ok(d)) {
            FU t, fr;
            fat_volume(d, q, &t, &fr);
            o[3] = t / 512, o[4] = (t - fr) / 512, o[6] = 0x4D534400UL, o[7] = pf.v[d]->node >> 2;     /* MSD */
            o[8] = pf.v[d]->refs > 1;
        }
        return -1;
    case 27: case 31:                   /* flush; inhibit */
        pflush(d);
        return -1;
    case 18: return 0;
    }
    if (pf.left)
        return *err = 218, 0;
    if (!pf_ok(d))
        return *err = 226, 0;
    switch (type) {
    case 7: return pf.v[d]->node >> 2;
    case 8:                             /* lock */
        if ((r = pf_path(d, a[0], a[1], p)) != 0)
            return *err = r, 0;
        if (!fat_stat(d, p, &e))
            return *err = 205, 0;
        pf_real(p, &e);
        n = a[2] == (U32)-1;
        if (pf_used(d, p, n, 0))
            return *err = 202, 0;
        f = pf_new(d, p, n ? -1 : -2);
        return f ? (long)(P(f) >> 2) : (*err = 103, 0);
    case 19: case 29: case 1030: case 1031:     /* the same; its parent; a file's */
        g = type >= 1030 ? (PREC *)a[0] : a[0] ? (PREC *)L(a[0] << 2, 4) : 0;
        if (g && g->v != pf.v[d])
            return *err = 218, 0;
        cpy(p, g ? g->p : "");
        if (type == 29 || type == 1031) {
            if (!p[0])
                return 0;
            for (n = len(p); n && p[--n] != '\\'; )
                ;
            p[n] = 0;
        } else if (g && g->lk[2] == (U32)-1)
            return *err = 202, 0;
        f = pf_new(d, p, -2);
        return f ? (long)(P(f) >> 2) : (*err = 103, 0);
    case 40:
        f = a[0] ? (PREC *)L(a[0] << 2, 4) : 0, g = a[1] ? (PREC *)L(a[1] << 2, 4) : 0;
        return f && g && f->v == g->v && pf_same(f->p, g->p, 0) ? -1 : 0;
    case 23: case 1034:                 /* examine */
        f = type == 1034 ? (PREC *)a[0] : a[0] ? (PREC *)L(a[0] << 2, 4) : 0;
        if (f && f->v != pf.v[d])
            return *err = 218, 0;
        if (!fat_stat(d, f ? f->p : "", &e))
            return *err = 205, 0;
        if (f && f->file) {             /* as long as it is now */
            n = fat_seek(f->h, 0, 1), e.size = fat_seek(f->h, 0, 2), fat_seek(f->h, n, 0);
        }
        pf_fib(d, (U8 *)(a[1] << 2), f ? f->p : "", &e, 1);
        return -1;
    case 24:                            /* the next one in it: fib_DiskKey is where, + 1 */
        f = a[0] ? (PREC *)L(a[0] << 2, 4) : 0;
        if (f && f->v != pf.v[d])
            return *err = 218, 0;
        {
            FU at = L(a[1] << 2, 0) ? L(a[1] << 2, 0) - 1 : 0;
            if (!fat_dirnext(d, f ? f->p : "", &at, &e))
                return *err = 232, 0;
            pf_fib(d, (U8 *)(a[1] << 2), "x", &e, at + 1);
        }
        return -1;
    case 1004: case 1005: case 1006:    /* open */
        if ((r = pf_path(d, a[1], a[2], p)) != 0)
            return *err = r, 0;
        return pf_open(d, type, a[0], p, err);
    case 1026:                          /* a file from its lock */
        f = (PREC *)L(a[1] << 2, 4);
        if (f->v != pf.v[d])
            return *err = 218, 0;
        cpy(p, f->p), n = f->lk[2], f->lk[2] = -2;
        r = pf_open(d, 1005, a[0], p, err);
        if (r)
            pf_free(f);
        else
            f->lk[2] = n;
        return r;
    }
    if (type == 82 || type == 87 || type == 1008 || type == 1022) {
        f = (PREC *)a[0];
        if (f->v != pf.v[d])
            return *err = 218, -1;
        switch (type) {
        case 82:
            n = fat_read(f->h, (void *)a[1], a[2]);
            if (n < 0)
                *err = 219;
            return n;
        case 87:
            if (pprot[d])
                return *err = 214, -1;
            n = fat_write(f->h, (void *)a[1], a[2]);
            if (n != (long)a[2])
                return *err = 221, -1;
            return n;
        }
        r = fat_seek(f->h, 0, 1), m = fat_seek(f->h, 0, 2);
        n = (long)a[1] + ((long)a[2] < 0 ? 0 : a[2] ? m : r);
        fat_seek(f->h, r, 0);
        if (n < 0 || (type == 1008 && n > m))
            return *err = 219, -1;
        if (type == 1008) {
            fat_seek(f->h, n, 0);
            return r;
        }
        if (pprot[d])
            return *err = 214, -1;
        return fat_setsize(f->h, n) ? (*err = 221, -1) : n;
    }
    /* what changes the disk */
    if (type != 16 && type != 17 && type != 21 && type != 22 && type != 28 && type != 34 && type != 9)
        return *err = 209, 0;
    if (pprot[d])
        return *err = 214, 0;
    if (type == 9) {                    /* its name */
        U8 *s = (U8 *)(a[0] << 2);
        for (n = 0; n < s[0] && n < 11; n++)
            q[n] = s[1 + n];
        q[n] = 0;
        if (fat_label(d, q))
            return *err = 221, 0;
        return -1;                      /* (pf_volume sees it) */
    }
    n = type == 21 || type == 28 || type == 34;
    if ((r = pf_path(d, a[n], a[n + 1], p)) != 0)
        return *err = r, 0;
    m = fat_stat(d, p, &e);
    if (type == 22) {
        if (m)
            return *err = 203, 0;
        r = fat_mkdir(d, p);
        if (r)
            return *err = pf_why(d, r, p), 0;
        f = pf_new(d, p, -2);
        return f ? (long)(P(f) >> 2) : (*err = 103, 0);
    }
    if (!m)
        return *err = 205, 0;
    pf_real(p, &e);
    switch (type) {
    case 16:
        if (!p[0] || pf_used(d, p, 1, 1))
            return *err = 202, 0;
        r = e.attr & 0x10 ? fat_rmdir(d, p) : fat_unlink(d, p);
        break;
    case 17:
        if ((r = pf_path(d, a[2], a[3], q)) != 0)
            return *err = r, 0;
        if (!p[0] || !q[0] || pf_used(d, p, 1, 1))
            return *err = 202, 0;
        if (fat_stat(d, q, &e) && !pf_same(p, q, 0))
            return *err = 203, 0;
        r = fat_rename(d, p, q);
        if (r)
            return *err = r == 5 ? 210 : pf_why(d, r, p), 0;
        break;
    case 21:                            /* its protection */
        r = p[0] ? fat_setattr(d, p, (e.attr & 6) | (a[3] & 5 ? 1 : 0) | (a[3] & 0x10 ? 0 : 0x20)) : 0;
        break;
    case 28:                            /* there are no comments */
        return a[3] && *(U8 *)(a[3] << 2) ? (*err = 209, 0) : -1;
    case 34: {
        long y, mo, da;
        o = (U32 *)a[3];
        civil(o[0], &y, &mo, &da);
        if (y < 1980)
            y = 1980, mo = da = 1;
        r = p[0] ? fat_setdate(d, p, (y - 1980) << 9 | mo << 5 | da, o[1] / 60 << 11 | o[1] % 60 << 5 | o[2] / 100) : 0;
        }
        break;
    }
    if (r)
        return *err = pf_why(d, r, p), 0;
    return -1;
}
static void pf_run(void)                /* the process */
{
    U32 port[2], sig = 0, m;
    long d, e, r;
    for (d = 0; d < 2; d++) {
        port[d] = P(CreateMsgPort());
        if (port[d])
            sig |= 1UL << B(port[d], 15);
    }
    L(FindTask(0), 184) = (U32)-1;
    pf.port[0] = port[0], pf.port[1] = port[1];
    pf.state = port[0] && port[1] ? 1 : -1;
    while (pf.state == 1) {
        for (d = 0; d < 2; d++)
            while ((m = P(GetMsg(port[d]))) != 0) {
                U32 *k = (U32 *)L(m, 10), to = k[1];
                fsget();
                pused = a_ticks();
                r = pf_do(d, k, &e);
                fsput();
                k[3] = r, k[4] = e, k[1] = port[d];
                PutMsg(to, k[0]);
            }
        fsget();
        r = pf.quit && !pf.recs;
        fsput();
        if (r)
            break;
        Wait(sig | 0x1000);
    }
    for (d = 0; d < 2; d++)
        if (port[d])
            DeleteMsgPort(port[d]);
    Forbid();                           /* until we are gone */
    pf.state = -1;
    pf.task = 0;
}
static void pf_start(void)
{
    U32 t[12];
    long i, k = 0;
    if (pf.state || pf.task)
        return;
    t[k++] = 0x800003EBUL, t[k++] = P(pf_run);          /* NP_Entry */
    t[k++] = 0x800003F3UL, t[k++] = 8192;
    t[k++] = 0x800003F5UL, t[k++] = 5;
    t[k++] = 0x800003F4UL, t[k++] = P("Windows PC disks");
    t[k] = 0;
    pf.task = (void *)CreateNewProc(t);
    if (!pf.task) {
        pf.state = -1;
        return;
    }
    while (!pf.state)
        Delay(1);
}
static void pf_entry(U32 e, int add)
{
    LockDosList(2 | 4 | 8);
    DOS(add ? -678 : -672, e, 0, 0);    /* AddDosEntry, RemDosEntry */
    UnLockDosList(2 | 4 | 8);
}
/* its name: MakeDosEntry was given one of 30 letters, so that any fits */
static void pf_name(U32 e, const char *n)
{
    U8 *b = (U8 *)(L(e, 40) << 2);
    long i;
    for (i = 0; n[i] && i < 30; i++)
        b[1 + i] = n[i];
    b[0] = (U8)i, b[1 + i] = 0;
}
/* the drive's volume is as pc[d] says. Not with fsem: who has the list may be waiting for us */
static void pf_volume(int d)
{
    char n[32];
    FU t, f;
    PVOL *v;
    if (!on[d] || cross[d] || pf.state < 0)
        return;
    if (!pf.dev[d]) {
        U32 e;
        if (!pc[d])
            return;                     /* the first PC disk brings it */
        pf_start();
        if (pf.state != 1)
            return;
        e = DOS(-696, d ? "PC1" : "PC0", 0, 0);         /* MakeDosEntry: a device */
        if (!e)
            return;
        L(e, 8) = pf.port[d];
        pf.dev[d] = e;
        pf_entry(e, 1);
    }
    n[0] = 0;
    if (pc[d]) {
        fsget();
        fat_volume(d, n, &t, &f);
        fsput();
        if (!n[0])
            cpy(n, "PC Disk");
    }
    v = pf.v[d];
    if (v && !pf_ok(d)) {
        pf_entry(v->node, 0);
        fsget();
        L(v->node, 8) = 0;
        pf.v[d] = 0;
        pf_unref(v);
        fsput();
        v = 0;
    }
    if (v && !same_name(n, pf.name[d])) {       /* another name */
        LockDosList(2 | 8);
        pf_name(v->node, n);
        UnLockDosList(2 | 8);
        cpy(pf.name[d], n);
    }
    if (!v && pc[d] && (v = AllocMem(sizeof *v, 0x10001UL)) != 0) {
        v->node = DOS(-696, "123456789012345678901234567890", 2, 0);
        if (!v->node) {
            FreeMem(v, sizeof *v);
            return;
        }
        v->refs = 1, v->gen = fat_gen(d);
        pf_name(v->node, n);
        L(v->node, 8) = pf.port[d];
        L(v->node, 16) = fat_serial(d) >> 16, L(v->node, 20) = (fat_serial(d) & 0xFFFF) % 1440, L(v->node, 24) = pnum[d] & 0xFF;
        L(v->node, 32) = 0x4D534400UL;
        cpy(pf.name[d], n);
        fsget();
        pf.v[d] = v;
        fsput();
        pf_entry(v->node, 1);
    }
}
/* Windows ends. 1: programs have files or drawers of a PC disk still: what
   is loaded of us has to stay, to tell them that it is gone */
static int pf_end(void)
{
    int d, i;
    if (pf.state != 1)
        return 0;
    for (d = 0; d < 2; d++) {
        PVOL *v = pf.v[d];
        if (v) {
            pf_entry(v->node, 0);
            fsget();
            L(v->node, 8) = 0, pf.v[d] = 0;
            pf_unref(v);
            fsput();
        }
        if (pf.dev[d]) {
            pf_entry(pf.dev[d], 0);
            DOS(-702, pf.dev[d], 0, 0);
            pf.dev[d] = 0;
        }
    }
    pf.left = 1, pf.quit = 1;
    call(Exec, -324, 0x1000, 0, 0, 0, 0, P(pf.task), 0);        /* Signal */
    for (i = 0; i < 50 && pf.state == 1; i++)
        Delay(2);
    return pf.state == 1;
}
