/*
 * iconcach.c - the icons made from Workbench's (icon.c), kept in
 * AMIICONS.DAT in Windows' directory: working one out takes an A1200 a good
 * part of a second. They go by what is in the .info file, not by its name or
 * date: one that is changed is another one. A file that is damaged, full or of
 * another version is begun again; deleting it does no harm.
 *
 * The file: MAGIC, VERSION, the NENT entries, then the icons' blocks. New ones
 * wait in memory and are written together, some seconds later.
 */
#include "shell.h"
#include "low.h"

#define MAGIC   0x57334943UL            /* W3IC */
#define VERSION 1UL                     /* of what icon.c makes of a picture */
#define NENT    400
#define DATA    (8L + (long)sizeof ent)
#define MOST    1500000L                /* the file's length */
#define NWAIT   24

typedef struct { DWORD h1, h2, len, at, sum; WORD size, low; } ENT;     /* size 0: free */
static ENT ent[NENT];
static int loaded, nent;
static long fend;                       /* where the next one goes */
static struct { ENT e; HGLOBAL g; } waits[NWAIT];
static int nwait;
static UINT timer;
static DWORD since;

static HFILE file(int make)
{
    char p[160];
    int n = GetWindowsDirectory(p, 140);
    if (n && p[n - 1] != '\\')
        lstrcat(p, "\\");
    lstrcat(p, "AMIICONS.DAT");
    return make ? _lcreat(p, 0) : _lopen(p, OF_READWRITE);
}

static DWORD sum_of(const BYTE *p, long n)
{
    DWORD s = 1;
    for (; n > 0; n--)
        s = (s << 3 | s >> 29) + *p++;
    return s;
}

static void key(ENT *e, const BYTE *f, long n)
{
    const DWORD *p = (const DWORD *)f;
    DWORD a = 0x9E3779B9UL, b = (DWORD)n;
    long i;
    for (i = n / 4; i > 0; i--) {
        a = (a << 5 | a >> 27) ^ *p;
        b += (b << 5) + *p++;
    }
    for (f = (const BYTE *)p, i = n & 3; i > 0; i--)
        a = (a << 5 | a >> 27) ^ *f, b += (b << 5) + *f++;
    e->h1 = a, e->h2 = b, e->len = (DWORD)n, e->low = LOWSCR ? 1 : 0;
}
static int is(const ENT *a, const ENT *b)
{
    return a->h1 == b->h1 && a->h2 == b->h2 && a->len == b->len && a->low == b->low;
}

static void anew(void)
{
    sh_fill(ent, 0, (WORD)sizeof ent);
    nent = 0, fend = DATA;
}
static void load(void)
{
    DWORD h[2];
    HFILE f;
    long n;
    if (loaded)
        return;
    loaded = 1;
    anew();
    f = file(0);
    if (f == HFILE_ERROR)
        return;
    n = _llseek(f, 0, 2);
    _llseek(f, 0, 0);
    if (_lread(f, (LPSTR)h, 8) != 8 || h[0] != MAGIC || h[1] != VERSION ||
        _lread(f, (LPSTR)ent, (WORD)sizeof ent) != (WORD)sizeof ent)
        anew();
    else
        for (; nent < NENT && ent[nent].size; nent++) {
            if ((long)ent[nent].at < DATA || (long)ent[nent].at + ent[nent].size > n) {
                anew();
                break;
            }
            fend = (long)ent[nent].at + ent[nent].size;
        }
    _lclose(f);
}

static HICON copy_of(HINSTANCE inst, const BYTE *p, HFILE f, const ENT *e)
{
    HGLOBAL g = DirectResAlloc(inst, 3, e->size);
    BYTE *q = g ? (BYTE *)GlobalLock(g) : NULL;
    BOOL ok = q != NULL;
    if (ok && p)
        sh_move(q, p, e->size);
    else if (ok)
        ok = _llseek(f, (LONG)e->at, 0) == (LONG)e->at && _lread(f, (LPSTR)q, e->size) == e->size &&
             sum_of(q, e->size) == e->sum;
    if (q)
        GlobalUnlock(g);
    if (!ok && g)
        GlobalFree(g), g = 0;
    return (HICON)g;
}

/* the icon made before from the .info file f, n bytes; NULL: none */
HICON icon_kept(HINSTANCE inst, const BYTE *f, long n)
{
    ENT e;
    HICON r = NULL;
    HFILE h;
    int i;
    load();
    key(&e, f, n);
    for (i = 0; i < nwait; i++)
        if (is(&waits[i].e, &e)) {
            r = copy_of(inst, (const BYTE *)GlobalLock(waits[i].g), 0, &waits[i].e);
            GlobalUnlock(waits[i].g);
            return r;
        }
    for (i = 0; i < nent && !is(&ent[i], &e); i++)
        ;
    if (i == nent || (h = file(0)) == HFILE_ERROR)
        return NULL;
    r = copy_of(inst, NULL, h, &ent[i]);
    _lclose(h);
    if (!r)
        anew();                         /* not what was written: begun again */
    return r;
}

static void flush(void)
{
    DWORD h[2];
    HFILE f = HFILE_ERROR;
    int i;
    BOOL ok;
    if (nent + nwait > NENT || fend > MOST)
        anew();
    if (nent)
        f = file(0);
    if (f != HFILE_ERROR && _llseek(f, 0, 2) < fend)
        _lclose(f), f = HFILE_ERROR;
    if (f == HFILE_ERROR) {
        anew();
        f = file(1);
    }
    ok = f != HFILE_ERROR;
    if (ok && !nent) {                  /* (the entries last: until then it is not one of ours) */
        h[0] = h[1] = 0;
        ok = _lwrite(f, (LPSTR)h, 8) == 8 && _lwrite(f, (LPSTR)ent, (WORD)sizeof ent) == (WORD)sizeof ent;
    }
    if (ok)
        ok = _llseek(f, fend, 0) == fend;
    for (i = 0; i < nwait; i++) {
        ENT *e = &waits[i].e;
        if (ok && _lwrite(f, (LPSTR)GlobalLock(waits[i].g), e->size) == e->size) {
            e->at = (DWORD)fend, fend += e->size;
            ent[nent++] = *e;
        } else
            ok = FALSE;
        GlobalFree(waits[i].g);
    }
    nwait = 0;
    if (ok) {
        h[0] = MAGIC, h[1] = VERSION;
        ok = _llseek(f, 0, 0) == 0 && _lwrite(f, (LPSTR)h, 8) == 8 &&
             _lwrite(f, (LPSTR)ent, (WORD)sizeof ent) == (WORD)sizeof ent;
    }
    if (f != HFILE_ERROR)
        _lclose(f);
    if (!ok)                            /* no room, or it cannot be written */
        anew();
}

static void CALLBACK later(HWND w, UINT m, UINT id, DWORD t)
{
    (void)w, (void)m, (void)t;
    KillTimer(NULL, id);
    if (id == timer)
        timer = 0;
    if (nwait)
        flush();
}

void icon_keep(HICON icon, const BYTE *f, long n)
{
    DWORD size = GlobalSize((HGLOBAL)icon), now = GetTickCount();
    ENT *e = &waits[nwait].e;
    HGLOBAL g;
    if (size < 12 || size > 0x7FF0L || !(g = GlobalAlloc(GMEM_MOVEABLE | GMEM_SHARE, size)))
        return;
    key(e, f, n);
    e->size = (WORD)size;
    sh_move(GlobalLock(g), GlobalLock((HGLOBAL)icon), (WORD)size);
    e->sum = sum_of((const BYTE *)GlobalLock(g), (long)size);
    GlobalUnlock((HGLOBAL)icon);
    GlobalUnlock(g);
    waits[nwait].g = g;
    if (!nwait++) {
        since = now;
        timer = SetTimer(NULL, 0, 3000, (TIMERPROC)later);
    }
    /* (a timer goes with the program that asked for it) */
    if (nwait == NWAIT || !timer || now - since > 10000)
        flush();
}
