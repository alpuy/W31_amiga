/*
 * fat.c - PC floppies: the FAT12 file system of MS-DOS disks, with the long
 * names Windows 95 keeps beside the 8.3 ones. From the published
 * description of the format.
 *
 * Everything goes by a cache of whole tracks, as a track is what the drive
 * reads and writes. What is changed is written by fat_flush, which the
 * caller does soon after.
 */
#include "fat.h"
#include "dosname.h"

#define NVOL 2
#define NTRK 14
#define NOPEN 12
#define NSCAN 8
#define EOC 0xFFF

static struct {
    int on, spt, heads, spc, nfat, gen;
    FU rootn, fatsz, total, fat0, root0, data0, nclus, hint, serial;
    long nfree;
} vol[NVOL];
static struct { int d, t, dirty; FU good, used; FB *b; } trk[NTRK];
static FU tick;
static struct { int used, d, gen, w; FU start, size, pos, cur, curn, lba, off; } fil[NOPEN];
typedef struct { int d; FU start, idx, clus, cidx; } DIRP;
static struct { int used, gen; DIRP p; } scn[NSCAN];
typedef struct {
    char name[14], real[108];
    FU attr, date, time, clus, size, lba, off, first, last;     /* first..last: its slots */
} ENT;

#define G2(p) ((FU)(p)[0] | (FU)(p)[1] << 8)
#define G4(p) (G2(p) | G2((p) + 2) << 16)
static void P2(FB *p, FU v) { p[0] = (FB)v, p[1] = (FB)(v >> 8); }
static void P4(FB *p, FU v) { P2(p, v), P2(p + 2, v >> 16); }
static void cp(void *d, const void *s, FU n) { FB *a = d; const FB *b = s; while (n--) *a++ = *b++; }
static void zero(void *d, FU n) { FB *a = d; while (n--) *a++ = 0; }

/* code page 850's upper half in Latin-1; 0: not in it */
static const FB lat[128] = {
    0xC7,0xFC,0xE9,0xE2,0xE4,0xE0,0xE5,0xE7,0xEA,0xEB,0xE8,0xEF,0xEE,0xEC,0xC4,0xC5,
    0xC9,0xE6,0xC6,0xF4,0xF6,0xF2,0xFB,0xF9,0xFF,0xD6,0xDC,0xF8,0xA3,0xD8,0xD7,0,
    0xE1,0xED,0xF3,0xFA,0xF1,0xD1,0xAA,0xBA,0xBF,0xAE,0xAC,0xBD,0xBC,0xA1,0xAB,0xBB,
    0,0,0,0,0,0xC1,0xC2,0xC0,0xA9,0,0,0,0,0xA2,0xA5,0,
    0,0,0,0,0,0,0xE3,0xC3,0,0,0,0,0,0,0,0xA4,
    0xF0,0xD0,0xCA,0xCB,0xC8,0,0xCD,0xCE,0xCF,0,0,0,0,0xA6,0xCC,0,
    0xD3,0xDF,0xD4,0xD2,0xF5,0xD5,0xB5,0xFE,0xDE,0xDA,0xDB,0xD9,0xFD,0xDD,0xAF,0xB4,
    0xAD,0xB1,0,0xBE,0xB6,0xA7,0xF7,0xB8,0xB0,0xA8,0xB7,0xB9,0xB3,0xB2,0,0xA0 };
static int fromoem(int c) { return c < 128 ? c : lat[c - 128] ? lat[c - 128] : '_'; }
static int upl(int c) { return (c >= 'a' && c <= 'z') || (c >= 0xE0 && c <= 0xFE && c != 0xF7) ? c - 32 : c; }
static int tooem(int c)
{
    int i;
    c = upl(c);
    if (c < 128)
        return c;
    for (i = 0; i < 128; i++)
        if (lat[i] == c)
            return 128 + i;
    return '_';
}
static int same(const char *a, const char *b, int n)    /* a, b's n characters */
{
    while (n-- > 0)
        if (upl((FB)*a++) != upl((FB)*b++))
            return 0;
    return !*a;
}

/* ---- tracks ---- */
static int put(int i)
{
    int e;
    if (!trk[i].dirty)
        return 0;
    e = fat_wrtrack(trk[i].d, trk[i].t, vol[trk[i].d].spt, trk[i].b);
    if (!e)
        trk[i].dirty = 0;
    return e;
}
static int track(int d, int t)
{
    int i, k = 0;
    if (!trk[0].b) {
        FB *m = fat_mem((FU)NTRK * FAT_SPT * 512);
        if (!m)
            return -1;
        for (i = 0; i < NTRK; i++)
            trk[i].b = m + (FU)i * FAT_SPT * 512, trk[i].d = -1;
    }
    for (i = 0; i < NTRK; i++)
        if (trk[i].d == d && trk[i].t == t)
            return trk[i].used = ++tick, i;
    for (i = 1; i < NTRK; i++)
        if (trk[i].d < 0 ? trk[k].d >= 0 : trk[k].d >= 0 && trk[i].used < trk[k].used)
            k = i;
    if (trk[k].d >= 0 && put(k))
        return -1;
    trk[k].d = -1, trk[k].dirty = 0;
    trk[k].good = fat_rdtrack(d, t, vol[d].spt, trk[k].b);
    if (!trk[k].good)
        return -1;
    trk[k].d = d, trk[k].t = t, trk[k].used = ++tick;
    return k;
}
/* sector n, w: to change it (0: it cannot be read, or its track not written
   again: another of its sectors is bad) */
static FB *sec(int d, FU n, int w)
{
    FU t = n / vol[d].spt, s = n % vol[d].spt;
    int i;
    if (n >= vol[d].total)
        return 0;
    i = track(d, (int)(vol[d].heads == 2 ? t : t * 2));
    if (i < 0 || !(trk[i].good >> s & 1))
        return 0;
    if (w) {
        if (trk[i].good != ((FU)1 << vol[d].spt) - 1)
            return 0;
        trk[i].dirty = 1;
    }
    return trk[i].b + s * 512;
}
int fat_dirty(int d)
{
    int i;
    for (i = 0; i < NTRK; i++)
        if (trk[i].d == d && trk[i].dirty)
            return 1;
    return 0;
}
int fat_flush(int d)                    /* in the tracks' order */
{
    int i, k, e = 0;
    for (;;) {
        for (i = 0, k = -1; i < NTRK; i++)
            if (trk[i].d == d && trk[i].dirty && (k < 0 || trk[i].t < trk[k].t))
                k = i;
        if (k < 0)
            return e;
        if (put(k))
            e = 1, trk[k].dirty = 0, trk[k].d = -1;
    }
}

/* ---- the table of clusters ---- */
static FU getf(int d, FU c)
{
    FU o = c * 3 / 2, v;
    FB *a = sec(d, vol[d].fat0 + o / 512, 0);
    if (!a || c < 2 || c >= vol[d].nclus + 2)
        return EOC;
    v = a[o % 512];
    if (o % 512 == 511 && !(a = sec(d, vol[d].fat0 + o / 512 + 1, 0)))
        return EOC;
    v |= (FU)a[(o + 1) % 512] << 8;
    return c & 1 ? v >> 4 : v & 0xFFF;
}
static int setf(int d, FU c, FU v)
{
    FU o = c * 3 / 2, k;
    int i;
    for (i = 0; i < vol[d].nfat; i++)
        for (k = o; k <= o + 1; k++) {
            FB *a = sec(d, vol[d].fat0 + i * vol[d].fatsz + k / 512, 1), *p;
            if (!a)
                return 5;
            p = a + k % 512;
            if (k == o)
                *p = (FB)(c & 1 ? (*p & 0x0F) | (v & 15) << 4 : v);
            else
                *p = (FB)(c & 1 ? v >> 4 : (*p & 0xF0) | (v >> 8 & 15));
        }
    return 0;
}
static void count(int d)
{
    FU c;
    if (vol[d].nfree >= 0)
        return;
    vol[d].nfree = 0;
    for (c = 2; c < vol[d].nclus + 2; c++)
        if (!getf(d, c))
            vol[d].nfree++;
}
/* a free cluster, the last after prev (0: a file's first); 0: none */
static FU grow(int d, FU prev)
{
    FU n, c = vol[d].hint;
    for (n = 0; n < vol[d].nclus; n++, c++) {
        if (c >= vol[d].nclus + 2)
            c = 2;
        if (!getf(d, c)) {
            if (setf(d, c, EOC) || (prev && setf(d, prev, c)))
                return 0;
            vol[d].hint = c + 1;
            if (vol[d].nfree > 0)
                vol[d].nfree--;
            return c;
        }
    }
    return 0;
}
static int chop(int d, FU c)            /* the chain from c is free */
{
    FU n, k;
    for (k = 0; c >= 2 && c < 0xFF0 && k <= vol[d].nclus; k++, c = n) {
        n = getf(d, c);
        if (setf(d, c, 0))
            return 5;
        if (vol[d].nfree >= 0)
            vol[d].nfree++;
    }
    return 0;
}
static FU clus(int d, FU c) { return vol[d].data0 + (c - 2) * vol[d].spc; }

/* ---- directories ---- */
static void rewind_(DIRP *p, int d, FU start) { p->d = d, p->start = p->clus = start, p->idx = p->cidx = 0; }
/* slot idx's sector and place; 0: past the end */
static FB *slot(DIRP *p, FU idx, int w, FU *lba, FU *off)
{
    int d = p->d;
    FU n;
    if (!p->start) {
        if (idx >= vol[d].rootn)
            return 0;
        *lba = vol[d].root0 + idx / 16;
    } else {
        n = idx / 16 / vol[d].spc;
        if (n < p->cidx)
            p->cidx = 0, p->clus = p->start;
        while (p->cidx < n) {
            FU c = getf(d, p->clus);
            if (c < 2 || c >= 0xFF0)
                return 0;
            p->clus = c, p->cidx++;
        }
        *lba = clus(d, p->clus) + idx / 16 % vol[d].spc;
    }
    *off = idx % 16 * 32;
    {
        FB *s = sec(d, *lba, w);
        return s ? s + *off : 0;
    }
}
static int sum(const FB *s)
{
    int i, v = 0;
    for (i = 0; i < 11; i++)
        v = (((v & 1) << 7) + (v >> 1) + s[i]) & 255;
    return v;
}
static const FB lpos[13] = { 1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30 };
static int next(DIRP *p, ENT *e, int label)
{
    static char lng[264];
    int want = 0, chk = 0, i, k;
    FU first = 0;
    FB *s;
    for (;; p->idx++) {
        s = slot(p, p->idx, 0, &e->lba, &e->off);
        if (!s || !s[0])
            return 0;
        if (s[0] == 0xE5) {
            want = 0;
            continue;
        }
        if ((s[11] & 0x3F) == 0x0F) {   /* a piece of a long name, the last first */
            k = s[0] & 0x3F;
            if (s[0] & 0x40) {
                zero(lng, sizeof lng);
                want = k, chk = s[13], first = p->idx;
            }
            if (!k || k > 20 || k != want || s[13] != chk) {
                want = 0;
                continue;
            }
            for (i = 0; i < 13; i++) {
                FU c = G2(s + lpos[i]);
                lng[(k - 1) * 13 + i] = c == 0xFFFF ? 0 : c > 255 ? '_' : (char)c;
            }
            if (!--want)
                want = -1;
            continue;
        }
        if (s[11] & 8 ? !label : label) {
            want = 0;
            continue;
        }
        break;
    }
    for (i = k = 0; i < 8; i++)
        if (s[i] != ' ')
            for (; k <= i; k++)
                e->name[k] = (char)fromoem(k == 0 && s[0] == 5 ? 0xE5 : s[k]);
    if (label) {                        /* no point in it */
        for (i = 0; i < 11; i++)
            e->name[i] = (char)fromoem(s[i]);
        for (k = 11; k && e->name[k - 1] == ' '; k--)
            ;
    } else if (s[8] != ' ') {
        e->name[k++] = '.';
        for (i = 8; i < 11 && s[i] != ' '; i++)
            e->name[k++] = (char)fromoem(s[i]);
    }
    e->name[k] = 0;
    e->first = e->last = p->idx;
    if (want < 0 && sum(s) == chk) {
        lng[107] = 0;
        cp(e->real, lng, 108);
        e->first = first;
    } else {
        cp(e->real, e->name, 14);
        for (i = k = 0; e->real[i]; i++) {      /* Windows NT's: small letters, before the point or after */
            if (e->real[i] == '.')
                k = 1;
            else if (!label && s[12] & (k ? 0x10 : 8) && upl((FB)e->real[i]) == (FB)e->real[i] && ((FB)e->real[i] | 32) != (FB)e->real[i])
                if ((e->real[i] >= 'A' && e->real[i] <= 'Z') || (FB)e->real[i] >= 0xC0)
                    e->real[i] |= 32;
        }
    }
    e->attr = s[11] & 0x3F, e->time = G2(s + 22), e->date = G2(s + 24);
    e->clus = G2(s + 26), e->size = G4(s + 28);
    p->idx++;
    return 1;
}
static const char *piece(const char **p, int *n)
{
    const char *s = *p;
    while (*s == '\\' || *s == '/')
        s++;
    for (*n = 0; s[*n] && s[*n] != '\\' && s[*n] != '/'; ++*n)
        ;
    *p = s + *n;
    return s;
}
/* p's entry. 0; 2 not there, though its directory is; 3. dir: that one's
   first cluster; the root has no entry: e->attr 0x10, clus 0, lba 0 */
static int find(int d, const char *p, ENT *e, FU *dir)
{
    static ENT t;
    DIRP q;
    const char *s;
    int n;
    FU at = 0;
    if (d < 0 || d >= NVOL || !vol[d].on)
        return 3;
    zero(&t, sizeof t);
    t.attr = 0x10;
    *dir = 0;
    for (;;) {
        s = piece(&p, &n);
        if (!n)
            break;
        if (!(t.attr & 0x10))
            return 3;
        *dir = at = t.clus;
        rewind_(&q, d, at);
        for (;;) {
            if (!next(&q, &t, 0)) {
                piece(&p, &n);
                return n ? 3 : 2;
            }
            if (same(t.name, s, n) || same(t.real, s, n))
                break;
        }
    }
    cp(e, &t, sizeof t);
    return 0;
}
static const char *last(const char *p)
{
    const char *b = p;
    for (; *p; p++)
        if ((*p == '\\' || *p == '/') && p[1])
            b = p + 1;
    return b;
}
static int there(int d, FU dir, const char *n)
{
    DIRP q;
    static ENT t;
    int k;
    for (k = 0; n[k]; k++)
        ;
    rewind_(&q, d, dir);
    while (next(&q, &t, 0))
        if (same(t.name, n, k) || same(t.real, n, k))
            return 1;
    return 0;
}
/* a new entry in dir, its long name before it when name is not 8.3; the
   rest of it as raw's bytes 11 to 31. e: where it is */
static int make(int d, FU dir, const char *name, const FB *raw, ENT *e)
{
    static char full[108];
    char dos[14];
    FB s11[11], *s;
    DIRP q;
    FU idx, run = 0, lba, off;
    int n, i, k, lfn = 0, need, nt = 0, sm[2] = { 0, 0 }, cap[2] = { 0, 0 };
    for (n = 0; name[n] && name[n] != '\\' && name[n] != '/' && n < 107; n++)
        full[n] = name[n];
    while (n && (full[n - 1] == ' ' || full[n - 1] == '.'))     /* (Windows takes these off) */
        n--;
    full[n] = 0;
    if (!n || (full[0] == '.' && n < 3))
        return 5;
    for (i = 0; i < n; i++)
        for (k = 0; k < 6; k++)
            if ((FB)full[i] < 32 || full[i] == "\"*<>?|"[k])
                return 5;
    dosname(full, dos);
    for (i = k = 0; i < n; i++) {       /* its letters' case: NT's way, or as a long name */
        if (full[i] == '.')
            k = 1;
        else if (upl((FB)full[i]) != (FB)full[i])
            sm[k] = 1;
        else if (((FB)full[i] >= 'A' && (FB)full[i] <= 'Z') || ((FB)full[i] >= 0xC0 && (FB)full[i] <= 0xDE))
            cap[k] = 1;
    }
    nt = (sm[0] ? 8 : 0) | (sm[1] ? 0x10 : 0);
    if (!same(dos, full, n) || (sm[0] && cap[0]) || (sm[1] && cap[1])) {
        nt = 0;
        lfn = (n + 12) / 13;
        for (k = 0; there(d, dir, dos) && k < 256; k++) {
            for (i = 0; dos[i] && dos[i] != '~'; i++)
                ;
            if (dos[i])
                dos[i + 1] = "0123456789ABCDEF"[k >> 4], dos[i + 2] = "0123456789ABCDEF"[k & 15];
        }
    }
    for (i = 0; i < 11; i++)
        s11[i] = ' ';
    for (i = k = 0; dos[i]; i++) {
        if (dos[i] == '.')
            k = 8;
        else if (k < 11)
            s11[k++] = (FB)tooem((FB)dos[i]);
    }
    if (s11[0] == 0xE5)
        s11[0] = 5;
    need = lfn + 1;
    rewind_(&q, d, dir);
    for (idx = 0; run < (FU)need; idx++) {
        s = slot(&q, idx, 0, &lba, &off);
        if (!s) {                       /* one cluster more, all free */
            FU c;
            if (!dir)
                return idx < vol[d].rootn ? 5 : 112;
            if (idx % (16 * vol[d].spc))
                return 5;
            c = idx < 0x8000 ? grow(d, q.clus) : 0;
            if (!c)
                return 112;
            for (i = 0; i < vol[d].spc; i++)
                if ((s = sec(d, clus(d, c) + i, 1)) == 0)
                    return 5;
                else
                    zero(s, 512);
            idx--;
            continue;
        }
        if (s[0] && s[0] != 0xE5)
            run = 0;
        else
            run++;
    }
    idx -= need;
    e->first = idx;
    for (k = lfn; k > 0; k--, idx++) {
        s = slot(&q, idx, 1, &lba, &off);
        if (!s)
            return 5;
        zero(s, 32);
        s[0] = (FB)(k == lfn ? k | 0x40 : k), s[11] = 0x0F, s[13] = (FB)sum(s11);
        for (i = 0; i < 13; i++) {
            int c = (k - 1) * 13 + i;
            P2(s + lpos[i], c < n ? (FB)full[c] : c == n ? 0 : 0xFFFF);
        }
    }
    s = slot(&q, idx, 1, &e->lba, &e->off);
    if (!s)
        return 5;
    e->last = idx;
    cp(s, s11, 11);
    cp(s + 11, raw, 21);
    s[12] = (FB)nt;
    return 0;
}
static int erase(int d, FU dir, const ENT *e)
{
    DIRP q;
    FU i, lba, off;
    FB *s;
    rewind_(&q, d, dir);
    for (i = e->first; i <= e->last; i++) {
        s = slot(&q, i, 1, &lba, &off);
        if (!s)
            return 5;
        s[0] = 0xE5;
    }
    return 0;
}
static int busy(int d, const ENT *e)
{
    int i;
    for (i = 0; i < NOPEN; i++)
        if (fil[i].used && fil[i].d == d && fil[i].gen == vol[d].gen && fil[i].lba == e->lba && fil[i].off == e->off)
            return 1;
    return 0;
}

/* ---- the disk ---- */
int fat_mount(int d)
{
    FB *b;
    FU bps, rsv, n;
    int gen = vol[d].gen + 1;
    fat_umount(d);
    zero(&vol[d], sizeof vol[d]);
    vol[d].gen = gen, vol[d].spt = 9, vol[d].heads = 2, vol[d].total = 1;
    b = sec(d, 0, 0);
    if (!b)
        return 0;
    bps = G2(b + 11), rsv = G2(b + 14);
    vol[d].spc = b[13], vol[d].nfat = b[16], vol[d].rootn = G2(b + 17);
    vol[d].total = G2(b + 19), vol[d].fatsz = G2(b + 22);
    vol[d].heads = (int)G2(b + 26);
    n = G2(b + 24);
    vol[d].serial = b[38] == 0x29 ? G4(b + 39) : G4(b + 8);
    if (bps != 512 || !rsv || !vol[d].spc || vol[d].spc & (vol[d].spc - 1) || vol[d].nfat < 1 || vol[d].nfat > 2 ||
        !vol[d].rootn || vol[d].rootn & 15 || !vol[d].fatsz || n < 8 || n > FAT_SPT ||
        vol[d].heads < 1 || vol[d].heads > 2 || vol[d].total < 300 || vol[d].total > n * vol[d].heads * 84) {
        fat_umount(d);
        return 0;
    }
    vol[d].fat0 = rsv;
    vol[d].root0 = rsv + vol[d].nfat * vol[d].fatsz;
    vol[d].data0 = vol[d].root0 + vol[d].rootn / 16;
    vol[d].nclus = (vol[d].total - vol[d].data0) / vol[d].spc;
    if (vol[d].data0 >= vol[d].total || vol[d].nclus > 4084 || (vol[d].nclus + 2) * 3 / 2 > vol[d].fatsz * 512) {
        fat_umount(d);
        return 0;
    }
    if (n != 9) {                       /* that track again, with all it has */
        fat_umount(d);
        vol[d].gen++;
        vol[d].spt = (int)n;
    }
    vol[d].on = 1, vol[d].hint = 2, vol[d].nfree = -1;
    return 1;
}
void fat_umount(int d)
{
    int i;
    for (i = 0; i < NTRK; i++)
        if (trk[i].d == d)
            trk[i].d = -1, trk[i].dirty = 0;
    vol[d].on = 0, vol[d].gen++;
}
int fat_spt(int d) { return vol[d].on ? vol[d].spt : 0; }
int fat_heads(int d) { return vol[d].heads; }
int fat_gen(int d) { return vol[d].gen; }
FU fat_serial(int d) { return vol[d].serial; }

static void boot(FB *b, int spt, const char *label)
{
    static const FB code[] = {          /* print the text, wait for a key, start again */
        0xFA, 0x31, 0xC0, 0x8E, 0xD8, 0x8E, 0xD0, 0xBC, 0x00, 0x7C, 0xFB, 0xFC, 0xBE, 0x5E, 0x7C, 0xAC,
        0x08, 0xC0, 0x74, 0x09, 0xB4, 0x0E, 0xBB, 0x07, 0x00, 0xCD, 0x10, 0xEB, 0xF2, 0x30, 0xE4, 0xCD,
        0x16, 0xCD, 0x19 };
    static const char text[] = "This disk cannot start a PC.\r\nTake it out and press a key.\r\n";
    FU date, time;
    int i;
    zero(b, 512);
    fat_now(&date, &time);
    b[0] = 0xEB, b[1] = 0x3C, b[2] = 0x90;
    cp(b + 3, "MSDOS5.0", 8);
    P2(b + 11, 512), b[13] = spt == 18 ? 1 : 2, P2(b + 14, 1), b[16] = 2, P2(b + 17, spt == 18 ? 224 : 112);
    P2(b + 19, 160 * spt), b[21] = spt == 18 ? 0xF0 : 0xF9, P2(b + 22, spt == 18 ? 9 : 3);
    P2(b + 24, spt), P2(b + 26, 2);
    b[38] = 0x29, P4(b + 39, date << 16 ^ time * 40503u);
    cp(b + 43, "NO NAME    FAT12   ", 19);
    for (i = 0; i < 11 && label && label[0]; i++)
        b[43 + i] = *label ? (FB)tooem((FB)*label++) : ' ';
    cp(b + 62, code, sizeof code);
    b[62 + 13] = 62 + sizeof code;      /* mov si: the text's place */
    cp(b + 62 + sizeof code, text, sizeof text);
    b[510] = 0x55, b[511] = 0xAA;
}
int fat_init(int d, int spt, const char *label)
{
    FB *b;
    int i, t, e2;
    fat_umount(d);
    i = vol[d].gen;
    zero(&vol[d], sizeof vol[d]);
    vol[d].gen = i, vol[d].spt = spt, vol[d].heads = 2, vol[d].total = 160 * spt;
    for (t = 0; t < 2; t++) {         /* these are all written anew */
        i = track(d, t);
        if (i < 0)
            return 5;
        trk[i].good = ((FU)1 << spt) - 1;
        zero(trk[i].b, (FU)spt * 512);
        trk[i].dirty = 1;
    }
    boot(sec(d, 0, 1), spt, label);
    for (i = 0; i < 2; i++) {
        b = sec(d, 1 + i * (spt == 18 ? 9 : 3), 1);
        b[0] = spt == 18 ? 0xF0 : 0xF9, b[1] = b[2] = 0xFF;
    }
    e2 = fat_flush(d);
    if (e2 || !fat_mount(d))
        return 5;
    if (label && label[0]) {
        e2 = fat_label(d, label);
        if (!e2)
            e2 = fat_flush(d);
    }
    return e2;
}

/* ---- files ---- */
static int isopen(FL h)
{
    FL i = h - FAT_H0;
    return i >= 0 && i < NOPEN && fil[i].used && vol[fil[i].d].on && fil[i].gen == vol[fil[i].d].gen ? (int)i : -1;
}
FL fat_open(int d, const char *p, int create)
{
    ENT e;
    FU dir, date, time;
    FB raw[21], *s;
    int i, r = find(d, p, &e, &dir);
    for (i = 0; i < NOPEN && fil[i].used && vol[fil[i].d].on && fil[i].gen == vol[fil[i].d].gen; i++)
        ;
    if (i == NOPEN || r == 3 || (!r && e.attr & 0x10) || (r && !create))
        return -1;
    if (create) {
        if (!fat_canwrite(d))
            return -1;
        fat_now(&date, &time);
        if (!r) {
            if (e.attr & 1 || busy(d, &e) || !(s = sec(d, e.lba, 1)))
                return -1;
            s += e.off;
            P2(s + 26, 0), P4(s + 28, 0), P2(s + 22, time), P2(s + 24, date), s[11] |= 0x20;
            if (chop(d, e.clus))
                return -1;
        } else {
            zero(raw, 21);
            raw[0] = 0x20, P2(raw + 3, time), P2(raw + 5, date), P2(raw + 7, date), P2(raw + 11, time), P2(raw + 13, date);
            if (make(d, dir, last(p), raw, &e))
                return -1;
        }
        e.clus = e.size = 0;
    }
    zero(&fil[i], sizeof fil[i]);
    fil[i].used = 1, fil[i].d = d, fil[i].gen = vol[d].gen;
    fil[i].start = e.clus, fil[i].size = e.size, fil[i].lba = e.lba, fil[i].off = e.off;
    return FAT_H0 + i;
}
/* the entry says what the file is now */
static int settle(int i)
{
    FU date, time;
    FB *s;
    if (!fil[i].w)
        return 0;
    s = sec(fil[i].d, fil[i].lba, 1);
    if (!s)
        return -1;
    s += fil[i].off;
    fat_now(&date, &time);
    P2(s + 26, fil[i].start), P4(s + 28, fil[i].size), P2(s + 22, time), P2(s + 24, date), s[11] |= 0x20;
    fil[i].w = 0;
    return 0;
}
FL fat_close(FL h)
{
    int i = isopen(h), r;
    if (i < 0) {
        if (h >= FAT_H0 && h < FAT_H0 + NOPEN)
            fil[h - FAT_H0].used = 0;
        return -1;
    }
    r = settle(i);
    fil[i].used = 0;
    return r;
}
/* the cluster with byte pos; more: they are added */
static FU at(int i, FU pos, int more)
{
    int d = fil[i].d;
    FU n = pos / 512 / vol[d].spc, c;
    if (!fil[i].start) {
        if (!more || !(c = grow(d, 0)))
            return 0;
        fil[i].start = c, fil[i].w = 1;
        fil[i].cur = 0;
    }
    if (!fil[i].cur || n < fil[i].curn)
        fil[i].cur = fil[i].start, fil[i].curn = 0;
    while (fil[i].curn < n) {
        c = getf(d, fil[i].cur);
        if (c < 2 || c >= 0xFF0)
            if (!more || !(c = grow(d, fil[i].cur)))
                return 0;
        fil[i].cur = c, fil[i].curn++;
    }
    return fil[i].cur;
}
FL fat_read(FL h, void *b, FL n)
{
    int i = isopen(h), d;
    FL got = 0;
    if (i < 0 || n < 0)
        return -1;
    d = fil[i].d;
    if (fil[i].pos >= fil[i].size)
        return 0;
    if ((FU)n > fil[i].size - fil[i].pos)
        n = (FL)(fil[i].size - fil[i].pos);
    while (got < n) {
        FU c = at(i, fil[i].pos, 0), o = fil[i].pos % 512, k = 512 - o;
        FB *s = c ? sec(d, clus(d, c) + fil[i].pos / 512 % vol[d].spc, 0) : 0;
        if (!s)
            return got ? got : -1;
        if (k > (FU)(n - got))
            k = (FU)(n - got);
        cp((FB *)b + got, s + o, k);
        got += k, fil[i].pos += k;
    }
    return got;
}
FL fat_write(FL h, const void *b, FL n)
{
    int i = isopen(h), d;
    FL got = 0;
    if (i < 0 || n < 0)
        return -1;
    d = fil[i].d;
    if (!fat_canwrite(d))
        return -1;
    while (got < n) {
        FU c = at(i, fil[i].pos, 1), o = fil[i].pos % 512, k = 512 - o;
        FB *s = c ? sec(d, clus(d, c) + fil[i].pos / 512 % vol[d].spc, 1) : 0;
        if (!s)
            break;
        if (k > (FU)(n - got))
            k = (FU)(n - got);
        cp(s + o, (const FB *)b + got, k);
        got += k, fil[i].pos += k;
        fil[i].w = 1;
        if (fil[i].pos > fil[i].size)
            fil[i].size = fil[i].pos;
    }
    return got || !n ? got : -1;
}
FL fat_seek(FL h, FL o, int how)
{
    int i = isopen(h);
    FL p;
    if (i < 0)
        return -1;
    p = how == 0 ? o : how == 1 ? (FL)fil[i].pos + o : (FL)fil[i].size + o;
    if (p < 0)
        return -1;
    fil[i].pos = (FU)p;
    return p;
}
int fat_setsize(FL h, FL n)
{
    int i = isopen(h), d;
    FU c, nx, pos;
    if (i < 0 || n < 0 || !fat_canwrite(d = fil[i].d))
        return 5;
    pos = fil[i].pos;
    if ((FU)n > fil[i].size) {
        static const FB nul[64];
        FU was = fil[i].size;
        fil[i].pos = was;
        while (fil[i].pos < (FU)n) {
            FL k = n - (FL)fil[i].pos < 64 ? n - (FL)fil[i].pos : 64;
            if (fat_write(h, nul, k) != k) {
                fat_setsize(h, (FL)was);
                fil[i].pos = pos;
                return 112;
            }
        }
    } else {
        c = n ? at(i, (FU)n - 1, 0) : fil[i].start;
        if (c) {
            nx = n ? getf(d, c) : c;
            if (n && setf(d, c, EOC))
                return 5;
            if (chop(d, nx))
                return 5;
        }
        if (!n)
            fil[i].start = 0;
        fil[i].cur = 0, fil[i].size = (FU)n, fil[i].w = 1;
        if (pos > (FU)n)
            pos = (FU)n;
    }
    fil[i].pos = pos;
    return 0;
}
int fat_unlink(int d, const char *p)
{
    ENT e;
    FU dir;
    int r = find(d, p, &e, &dir);
    if (r)
        return r;
    if (e.attr & 0x11 || busy(d, &e) || !fat_canwrite(d))
        return 5;
    r = erase(d, dir, &e);
    return r ? r : chop(d, e.clus);
}
int fat_mkdir(int d, const char *p)
{
    ENT e;
    FU dir, c, date, time;
    FB raw[21], *s;
    int i, k, r = find(d, p, &e, &dir);
    if (r != 2)
        return r ? r : 5;
    if (!fat_canwrite(d))
        return 5;
    c = grow(d, 0);
    if (!c)
        return 112;
    fat_now(&date, &time);
    for (i = 0; i < vol[d].spc; i++) {
        s = sec(d, clus(d, c) + i, 1);
        if (!s)
            return 5;
        zero(s, 512);
        for (k = 0; !i && k < 2; k++, s += 32) {
            FB *b = s;
            int j;
            for (j = 0; j < 11; j++)
                b[j] = j <= k ? '.' : ' ';
            b[11] = 0x10, P2(b + 22, time), P2(b + 24, date), P2(b + 26, k ? dir : c);
        }
    }
    zero(raw, 21);
    raw[0] = 0x10, P2(raw + 11, time), P2(raw + 13, date), P2(raw + 15, c);
    r = make(d, dir, last(p), raw, &e);
    if (r)
        chop(d, c);
    return r;
}
static int dots(const ENT *e) { return e->name[0] == '.'; }
int fat_rmdir(int d, const char *p)
{
    ENT e;
    static ENT t;
    DIRP q;
    FU dir;
    int r = find(d, p, &e, &dir);
    if (r)
        return r;
    if (!(e.attr & 0x10) || !e.lba || e.attr & 1 || !fat_canwrite(d))
        return 5;
    rewind_(&q, d, e.clus);
    while (next(&q, &t, 0))
        if (!dots(&t))
            return 5;
    r = erase(d, dir, &e);
    return r ? r : chop(d, e.clus);
}
int fat_rename(int d, const char *a, const char *b)
{
    ENT e, f;
    FU da, db;
    FB raw[21], *s;
    int r = find(d, a, &e, &da), r2;
    const char *u = a, *v = b;
    if (r)
        return r;
    r2 = find(d, b, &f, &db);
    if (r2 == 3)
        return 3;
    if ((!r2 && !(f.lba == e.lba && f.off == e.off)) || !e.lba || busy(d, &e) || !fat_canwrite(d))
        return 5;
    if (e.attr & 0x10) {                /* not into itself */
        while (*u && upl((FB)*u) == upl((FB)*v))
            u++, v++;
        if (!*u && (*v == '\\' || *v == '/'))
            return 5;
    }
    s = sec(d, e.lba, 0);
    if (!s)
        return 5;
    cp(raw, s + e.off + 11, 21);
    if (!r2)                            /* only its letters' case, or its long name */
        if ((r = erase(d, da, &e)) != 0)
            return r;
    r = make(d, db, last(b), raw, &f);
    if (r)
        return r;
    if (e.attr & 0x10 && da != db) {    /* ".." is another */
        s = sec(d, clus(d, e.clus), 1);
        if (!s)
            return 5;
        if (s[32] == '.' && s[33] == '.')
            P2(s + 32 + 26, db);
    }
    return r2 ? erase(d, da, &e) : 0;
}
static void out(const ENT *e, FATENT *o)
{
    cp(o->name, e->name, 14), cp(o->real, e->real, 108);
    o->size = e->attr & 0x10 ? 0 : e->size, o->attr = e->attr, o->date = e->date, o->time = e->time;
}
int fat_stat(int d, const char *p, FATENT *o)
{
    ENT e;
    FU dir;
    if (find(d, p, &e, &dir))
        return 0;
    if (!e.lba)
        e.date = 0x21;
    out(&e, o);
    return 1;
}
FL fat_findfirst(int d, const char *p, FATENT *o)
{
    ENT e;
    FU dir;
    int i;
    if (find(d, p, &e, &dir) || !(e.attr & 0x10))
        return 0;
    for (i = 0; i < NSCAN && scn[i].used; i++)
        ;
    if (i == NSCAN)
        i = NSCAN - 1;
    rewind_(&scn[i].p, d, e.clus);
    scn[i].used = 1, scn[i].gen = vol[d].gen;
    return fat_findnext(FAT_F0 + i, o) ? FAT_F0 + i : 0;
}
int fat_findnext(FL h, FATENT *o)
{
    static ENT e;
    int i = (int)(h - FAT_F0);
    if (!scn[i].used)
        return 0;
    if (vol[scn[i].p.d].on && vol[scn[i].p.d].gen == scn[i].gen)
        while (next(&scn[i].p, &e, 0))
            if (!dots(&e)) {
                out(&e, o);
                return 1;
            }
    scn[i].used = 0;
    return 0;
}
int fat_dirnext(int d, const char *p, FU *at, FATENT *o)
{
    static ENT e;
    DIRP q;
    FU dir;
    if (find(d, p, &e, &dir) || !(e.attr & 0x10))
        return 0;
    rewind_(&q, d, e.clus);
    q.idx = *at;
    while (next(&q, &e, 0))
        if (!dots(&e)) {
            out(&e, o);
            *at = q.idx;
            return 1;
        }
    return 0;
}
void fat_findclose(FL h) { scn[h - FAT_F0].used = 0; }
static FB *entry(int d, const char *p)
{
    ENT e;
    FU dir;
    FB *s;
    if (find(d, p, &e, &dir) || !e.lba || !fat_canwrite(d) || !(s = sec(d, e.lba, 1)))
        return 0;
    return s + e.off;
}
int fat_setattr(int d, const char *p, FU a)
{
    FB *s = entry(d, p);
    if (!s)
        return 5;
    s[11] = (FB)((s[11] & 0x18) | (a & 0x27));
    return 0;
}
int fat_setdate(int d, const char *p, FU date, FU time)
{
    FB *s = entry(d, p);
    if (!s)
        return 5;
    P2(s + 22, time), P2(s + 24, date);
    return 0;
}
void fat_volume(int d, char *label, FU *total, FU *fr)
{
    static ENT e;
    DIRP q;
    rewind_(&q, d, 0);
    if (next(&q, &e, 1))
        cp(label, e.name, 14);
    else
        label[0] = 0;
    count(d);
    *total = vol[d].nclus * vol[d].spc * 512;
    *fr = (FU)vol[d].nfree * vol[d].spc * 512;
}
int fat_label(int d, const char *l)
{
    static ENT e;
    DIRP q;
    FB n[11], *s, *b;
    FU date, time, i, lba, off;
    int k, any = 0;
    if (!vol[d].on || !fat_canwrite(d))
        return 5;
    for (k = 0; k < 11; k++) {
        n[k] = *l ? (FB)tooem((FB)*l++) : ' ';
        if (n[k] < 32 || n[k] == '.' || n[k] == '/' || n[k] == '\\' || n[k] == ':' || n[k] == '*' || n[k] == '?')
            n[k] = '_';
        if (n[k] != ' ')
            any = 1;
    }
    rewind_(&q, d, 0);
    if (next(&q, &e, 1))
        i = e.last;
    else {
        if (!any)
            return 0;
        for (i = 0; ; i++) {
            s = slot(&q, i, 0, &lba, &off);
            if (!s)
                return 112;
            if (!s[0] || s[0] == 0xE5)
                break;
        }
    }
    s = slot(&q, i, 1, &lba, &off);
    if (!s)
        return 5;
    zero(s, 32);
    if (!any)
        s[0] = 0xE5;
    else {
        fat_now(&date, &time);
        cp(s, n, 11);
        s[11] = 8, P2(s + 22, time), P2(s + 24, date);
    }
    b = sec(d, 0, 1);
    if (b && b[38] == 0x29)
        cp(b + 43, any ? (const char *)n : "NO NAME    ", 11);
    return 0;
}
