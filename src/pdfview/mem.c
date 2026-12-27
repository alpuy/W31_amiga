/* mem.c - the engine's memory: small pieces from 32K blocks by sizes,
   large ones Windows' own. Some is always left for the rest */
#include "pdfview.h"

#define KEEP 200000L
typedef struct Sm { struct Sm *next; } Sm;
typedef struct Bk { struct Bk *next; } Bk;
static Sm *freed[8];                    /* 16 << n bytes */
static Bk *blocks;
static BYTE *at;
static long left, live;

/* from the machine's memory first: Windows' own is small and everyone's.
   The 8 bytes before a piece say where it is from */
static long *big(long n)
{
    long *p;
    HGLOBAL g;
    if (n <= k_sys()->setting(ST_FREE, 0, 0) && (p = k_sys()->mem_alloc(n)) != 0) {
        p[0] = -2, p[1] = n;
        return p + 2;
    }
    if (GetFreeSpace(0) < (DWORD)(n + KEEP) || !(g = GlobalAlloc(GMEM_MOVEABLE, n)))
        return NULL;
    p = (long *)GlobalLock(g);
    p[0] = -1, p[1] = (long)(DWORD)(UINT)g;
    return p + 2;
}
static void big_free(long *p)
{
    p -= 2;
    if (p[0] == -2)
        k_sys()->mem_free(p, p[1]);
    else {
        HGLOBAL g = (HGLOBAL)(UINT)p[1];
        GlobalUnlock(g);
        GlobalFree(g);
    }
}
/* how large a piece there can be, with more left for the drawing */
long px_room(long more)
{
    long a = k_sys()->setting(ST_FREE, 0, 0), b = (long)GetFreeSpace(0) - KEEP;
    if (b < 0) b = 0;
    if (a >= more || b < more) return a > b ? (a - more > b - 60000L ? a - more : b - 60000L) : b - more;
    return b > a ? (b - more > a ? b - more : a) : a;       /* the drawing in one, the piece in the other */
}
void *px_alloc(long n)
{
    long *p;
    int k = 0;
    n += 8;
    if (n > 2048)
        return big(n);
    while ((16L << k) < n) k++;
    n = 16L << k;
    if (freed[k]) {
        p = (long *)freed[k];
        freed[k] = freed[k]->next;
    } else {
        if (left < n) {
            Bk *q;
            if (!(q = (Bk *)big(32760L)))
                return NULL;
            q->next = blocks, blocks = q;
            at = (BYTE *)q + 8, left = 32760L - 16;
        }
        p = (long *)at;
        at += n, left -= n;
    }
    live++;
    p[0] = k;
    return p + 2;
}
void px_free(void *v)
{
    long *p = (long *)v - 2, k = p[0];
    if (!v)
        return;
    if (k < 0) {
        big_free(p + 2);
        return;
    }
    ((Sm *)p)->next = freed[k];
    freed[k] = (Sm *)p;
    if (--live)
        return;
    while (blocks) {                    /* none in use: all back */
        Bk *q = blocks;
        blocks = q->next;
        big_free((long *)q);
    }
    for (k = 0; k < 8; k++) freed[k] = NULL;
    left = 0;
}

/* ---- the fonts file: each font read when it is first asked for ---- */
static struct { BYTE *p; long n; } fnt[13];
const unsigned char *px_font(long i, long *n)
{
    char name[DOS_PATH];
    HFILE f;
    DWORD e[2];
    BYTE *b;
    if (i < 0 || i > 12)
        return NULL;
    if (!fnt[i].p) {
        GetWindowsDirectory(name, sizeof name - 14);
        lstrcat(name, "\\PDFVIEW.FNT");
        if ((f = _lopen(name, OF_READ)) == HFILE_ERROR)
            return NULL;
        _llseek(f, 8 + i * 8, 0);
        if (_lread(f, e, 8) == 8 && e[1] < 200000L && (b = (BYTE *)big(e[1] + 8)) != 0) {
            _llseek(f, e[0], 0);
            if (_hread(f, b, e[1]) == (LONG)e[1])
                fnt[i].p = b, fnt[i].n = e[1];
            else
                big_free((long *)b);
        }
        _lclose(f);
    }
    *n = fnt[i].n;
    return fnt[i].p;
}
void fonts_free(void)
{
    int i;
    for (i = 0; i < 13; i++)
        if (fnt[i].p) big_free((long *)fnt[i].p), fnt[i].p = NULL;
}
