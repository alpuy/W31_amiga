/* mem.c - global and local memory, atoms. */
#include "kern.h"
#undef GlobalLock
struct sysif *sys;

#define NG 4096
GENT *gtab;
static WORD ghint = 1;

/* The pool: a list of blocks in address order, each with a header. A block
   of up to 64K never crosses a 64K address boundary: its bytes then share
   one high word, as in one segment, and the segmented pointer arithmetic
   of the code above stays right. */
typedef struct BLK { struct BLK *next, *prev; DWORD size; DWORD used; } BLK;
static BLK *pool;
static DWORD pool_free;

void *mk_fp(WORD sel, WORD off)
{
    if (sel & 0x8000)
        return gtab[H_IDX(sel)].p ? gtab[H_IDX(sel)].p + off : (void *)0;
    return (void *)(((DWORD)sel << 16) | off);
}

#define D8(b, v) do { DWORD *q_ = (DWORD *)(b); *q_++ = (v); *q_++ = (v); *q_++ = (v); *q_++ = (v); \
    *q_++ = (v); *q_++ = (v); *q_++ = (v); *q_ = (v); } while (0)
void bcopy_(const void *s, void *d, DWORD n)
{
    const unsigned char *a = s;
    unsigned char *b = d;
    if (b > a && b < a + n) {
        a += n, b += n;
        if (!(((DWORD)a | (DWORD)b) & 1))
            for (; n >= 4; n -= 4)
                a -= 4, b -= 4, *(DWORD *)b = *(const DWORD *)a;
        while (n--)
            *--b = *--a;
        return;
    }
    if (n >= 16) {
        while ((DWORD)b & 3)
            *b++ = *a++, n--;
        for (; n >= 16; n -= 16) {
            *((DWORD *)b) = *((const DWORD *)a);
            *((DWORD *)b + 1) = *((const DWORD *)a + 1);
            *((DWORD *)b + 2) = *((const DWORD *)a + 2);
            *((DWORD *)b + 3) = *((const DWORD *)a + 3);
            a += 16, b += 16;
        }
    }
    while (n--)
        *b++ = *a++;
}
void bzero_(void *d, DWORD n)
{
    unsigned char *b = d;
    while (n && ((DWORD)b & 3))
        *b++ = 0, n--;
    for (; n >= 32; n -= 32, b += 32)
        D8(b, 0);
    for (; n >= 4; n -= 4, b += 4)
        *(DWORD *)b = 0;
    while (n--)
        *b++ = 0;
}
/* gcc's own calls */
void *memcpy(void *d, const void *s, unsigned long n) { bcopy_(s, d, n); return d; }
void *memmove(void *d, const void *s, unsigned long n) { bcopy_(s, d, n); return d; }
void *memset(void *d, int c, unsigned long n)
{
    unsigned char *b = d;
    DWORD v = (BYTE)c;
    v |= v << 8, v |= v << 16;
    while (n && ((DWORD)b & 3))
        *b++ = c, n--;
    for (; n >= 32; n -= 32, b += 32)
        D8(b, v);
    for (; n >= 4; n -= 4, b += 4)
        *(DWORD *)b = v;
    while (n--)
        *b++ = c;
    return d;
}

void mem_init(void)
{
    DWORD size;
    unsigned char *p = sys->mem_pool(&size), *e;
    if (!p)
        k_fatal("not enough memory");
    e = p + size;
    p = (unsigned char *)(((DWORD)p + 15) & ~15L);
    gtab = (GENT *)p;
    bzero_(gtab, NG * (DWORD)sizeof(GENT));
    p += (NG * (DWORD)sizeof(GENT) + 15) & ~15L;
    pool = (BLK *)p;
    pool->next = pool->prev = 0;
    pool->used = 0;
    pool->size = ((e - p) & ~15L);
    pool_free = pool->size;
}

#define HDR ((DWORD)sizeof(BLK))
static BLK *split(BLK *b, DWORD at)     /* b's first `at` bytes stay, the rest a new free block */
{
    BLK *n = (BLK *)((unsigned char *)b + at);
    n->size = b->size - at;
    n->used = 0;
    n->prev = b;
    n->next = b->next;
    if (n->next)
        n->next->prev = n;
    b->next = n;
    b->size = at;
    return n;
}

static void *pool_alloc(DWORD size, int align64)
{
    DWORD need = ((size + 15) & ~15L) + HDR;
    BLK *b;
    if (need < size)
        return 0;
    for (b = pool; b; b = b->next) {
        DWORD a = (DWORD)b, d = a + HDR, skip = 0;
        if (b->used || b->size < need)
            continue;
        if (align64)
            skip = ((d + 0xFFFFL) & 0xFFFF0000L) - d;
        else if (size <= 0x10000L && (d >> 16) != ((d + size - 1) >> 16))
            skip = ((d + 0xFFFFL) & 0xFFFF0000L) - d;
        if (skip && skip < HDR + 16)
            skip += 0;                  /* a small gap still makes a block below */
        if (b->size < need + skip)
            continue;
        if (skip) {
            if (skip < HDR)
                continue;
            b = split(b, skip);
        }
        if (b->size >= need + HDR + 32)
            split(b, need);
        b->used = 1;
        pool_free -= b->size;
        return (unsigned char *)b + HDR;
    }
    return 0;
}

static void pool_release(void *p)
{
    BLK *b = (BLK *)((unsigned char *)p - HDR), *n;
    b->used = 0;
    pool_free += b->size;
    if ((n = b->next) && !n->used) {
        b->size += n->size;
        b->next = n->next;
        if (b->next)
            b->next->prev = b;
    }
    if ((n = b->prev) && !n->used) {
        n->size += b->size;
        n->next = b->next;
        if (n->next)
            n->next->prev = n;
    }
}

GENT *g_ent(HGLOBAL h)
{
    WORD i = H_IDX(h);
    if (!IS_H(h) || i >= NG || !gtab[i].p)
        return 0;
    return &gtab[i];
}

static HGLOBAL g_new(void)
{
    WORD i, n;
    for (i = ghint, n = 1; n < NG; n++, i++) {
        if (i >= NG)
            i = 1;
        if (!gtab[i].p) {
            ghint = i + 1;
            return 0x8000 | (i << 2);
        }
    }
    return 0;
}

static HGLOBAL g_alloc(WORD flags, DWORD size, int a64)
{
    HGLOBAL h = g_new();
    GENT *g;
    if (!h)
        return 0;
    g = &gtab[H_IDX(h)];
    if (!size)
        size = 1;
    g->p = pool_alloc(size, a64);
    if (!g->p)
        return 0;
    g->size = (size + 15) & ~15L;
    g->flags = flags;
    g->lock = 0;
    g->res = 0;
    g->owner = cur ? (HANDLE)cur->h : 0;
    if (flags & GMEM_ZEROINIT)
        bzero_(g->p, g->size);
    return h;
}

HGLOBAL WINAPI GlobalAlloc(UINT flags, DWORD size) { return g_alloc(flags, size, 0); }
HGLOBAL g_alloc64(DWORD size) { return g_alloc(GMEM_ZEROINIT, size, 1); }

HGLOBAL WINAPI GlobalReAlloc(HGLOBAL h, DWORD size, UINT flags)
{
    GENT *g = g_ent(h);
    unsigned char *n;
    if (!g)
        return 0;
    if (flags & GMEM_MODIFY) {
        g->flags = flags & ~GMEM_MODIFY;
        return h;
    }
    if (!size)
        size = 1;
    size = (size + 15) & ~15L;
    if (size == g->size)
        return h;
    if (size < g->size) {
        BLK *b = (BLK *)(g->p - HDR);
        if (b->size >= size + HDR + HDR + 64) {
            BLK *r = split(b, size + HDR);
            r->used = 1;
            pool_release((unsigned char *)r + HDR);
        }
        g->size = size;
        return h;
    }
    n = pool_alloc(size, 0);
    if (!n)
        return 0;
    bcopy_(g->p, n, g->size);
    if (flags & GMEM_ZEROINIT)
        bzero_(n + g->size, size - g->size);
    pool_release(g->p);
    g->p = n;
    g->size = size;
    return h;
}

HGLOBAL WINAPI GlobalFree(HGLOBAL h)
{
    GENT *g = g_ent(h);
    if (!g)
        return h;
    pool_release(g->p);
    g->p = 0;
    if (H_IDX(h) < ghint)
        ghint = H_IDX(h);
    return 0;
}
void FAR *WINAPI GlobalLock(HGLOBAL h)
{
    GENT *g = g_ent(h);
    if (!g)
        return 0;
    g->lock++;
    return g->p;
}
BOOL WINAPI GlobalUnlock(HGLOBAL h)
{
    GENT *g = g_ent(h);
    if (!g)
        return FALSE;
    if (g->lock)
        g->lock--;
    return g->lock != 0;
}
DWORD WINAPI GlobalSize(HGLOBAL h) { GENT *g = g_ent(h); return g ? g->size : 0; }
UINT WINAPI GlobalFlags(HGLOBAL h)
{
    GENT *g = g_ent(h);
    return g ? (g->flags & 0xFF00) | (g->lock > 255 ? 255 : g->lock) : 0;
}
/* the "selector" of a handle is the handle itself; that of a real address
   finds its block only when the address says which (GlobalHandlePtr) */
DWORD WINAPI GlobalHandle(UINT sel)
{
    return g_ent(sel) ? MAKELONG(sel, sel) : 0;
}
HGLOBAL GlobalHandlePtr(const void *p)
{
    WORD i;
    const unsigned char *q = p;
    for (i = 1; i < NG; i++)
        if (gtab[i].p && q >= gtab[i].p && q < gtab[i].p + gtab[i].size)
            return 0x8000 | (i << 2);
    return 0;
}
DWORD WINAPI GlobalCompact(DWORD n)
{
    BLK *b;
    DWORD m = 0;
    for (b = pool; b; b = b->next)
        if (!b->used && b->size > m)
            m = b->size;
    return m > HDR ? m - HDR : 0;
}
DWORD WINAPI GetFreeSpace(UINT f) { return pool_free; }
UINT WINAPI GlobalGetAtomFlags_(void) { return 0; }
void WINAPI GlobalFix(HGLOBAL h) {}
void WINAPI GlobalUnfix(HGLOBAL h) {}
BOOL WINAPI GlobalUnWire(HGLOBAL h) { return GlobalUnlock(h); }
char FAR *WINAPI GlobalWire(HGLOBAL h) { return GlobalLock(h); }
HGLOBAL WINAPI GlobalLRUNewest(HGLOBAL h) { return h; }
HGLOBAL WINAPI GlobalLRUOldest(HGLOBAL h) { return h; }
void WINAPI K_FARSETOWNER(HANDLE h, HANDLE o) { GENT *g = g_ent(h); if (g) g->owner = o; }
WORD WINAPI FarSetOwner(HANDLE h, HANDLE o) { K_FARSETOWNER(h, o); return 1; }

/* a task has ended: what it did not free (GMEM_SHARE stays) */
void g_task_gone(HTASK t)
{
    WORD i;
    for (i = 1; i < NG; i++)
        if (gtab[i].p && gtab[i].owner == (HANDLE)t && !(gtab[i].flags & GMEM_SHARE))
            GlobalFree(0x8000 | (i << 2));
}

/* ---- local heaps ----
   In one segment (a selector: a handle or an address's high word). The word
   at 6 is the heap header's offset, as Windows'. An arena: WORD size with
   header, WORD tag (0 free, 1 fixed, else the handle entry); data follow at
   +4. Fixed handles are offsets (multiples of 4); moveable ones point at a
   handle entry { WORD address; BYTE flags; BYTE locks } (2 mod 4). */
/* bin: free arenas by their size / 4, one each: what was just given back is
   asked for again at once (GDI's regions and brushes), without the walk
   from the first hole. An entry is always a free arena of that size */
#define NBIN 65
typedef struct { WORD first, end, hfree, atoms, hint, bin[NBIN]; } LHEAP;
#define SEG(sel) ((sel) & 0x8000 ? gtab[H_IDX(sel)].p : (unsigned char *)((DWORD)(sel) << 16))
#define W(b, o)  (*(WORD *)((b) + (WORD)(o)))
#define LH(b)    ((LHEAP *)((b) + W(b, 6)))
#define ASZ(b, a) W(b, a)
#define ATAG(b, a) W(b, (a) + 2)
#define UNBIN(b, h, a) do { WORD z_ = ASZ(b, a) >> 2; if (z_ < NBIN && (h)->bin[z_] == (a)) (h)->bin[z_] = 0; } while (0)

BOOL lh_init(WORD sel, WORD start, WORD end)
{
    unsigned char *b = SEG(sel);
    LHEAP *h;
    if (!b)
        return FALSE;
    if (!start) {
        start = 16;
        if (IS_H(sel) && end + 1L > g_ent(sel)->size)
            end = (WORD)(g_ent(sel)->size - 1);
    }
    start = (start + 3) & ~3;
    W(b, 6) = start;
    h = LH(b);
    h->first = (start + sizeof(LHEAP) + 3) & ~3;
    bzero_(h->bin, sizeof h->bin);
    h->end = (WORD)(end + 1L > 0xFFFCL ? 0xFFFC : (end + 1) & ~3);
    h->hfree = h->atoms = 0;
    h->hint = h->first;
    ASZ(b, h->first) = h->end - h->first;
    ATAG(b, h->first) = 0;
    return TRUE;
}

static BOOL lh_grow(WORD sel, WORD need)
{
    unsigned char *b = SEG(sel);
    LHEAP *h = LH(b);
    DWORD size, want;
    WORD a, old = h->end;
    if (!IS_H(sel) || old >= 0xFFF0)
        return FALSE;
    size = GlobalSize(sel);
    want = (DWORD)old + need + 1024;
    if (want > 0xFFFCL)
        want = 0xFFFCL;
    if (want <= old + 16L)
        return FALSE;
    if (want > size) {
        if (!GlobalReAlloc(sel, want, 0))
            return FALSE;
        b = SEG(sel);
        h = LH(b);
    }
    h->end = (WORD)want & ~3;
    ASZ(b, old) = h->end - old;
    ATAG(b, old) = 0;
    for (a = h->first; a != old && a + ASZ(b, a) != old; a += ASZ(b, a))
        ;
    if (a != old && !ATAG(b, a)) {
        UNBIN(b, h, a);
        ASZ(b, a) += ASZ(b, old);
    }
    return TRUE;
}

static WORD lh_block(WORD sel, WORD n, WORD tag)      /* data offset */
{
    unsigned char *b = SEG(sel);
    LHEAP *h = LH(b);
    WORD need, a, z, tries;
    if (n > 0xFFE0)
        return 0;
    need = ((n + 3) & ~3) + 4;
    if (need < 8)
        need = 8;
    for (tries = 0; tries < 2; tries++) {
        int seen = 0;
        if ((need >> 2) < NBIN && (a = h->bin[need >> 2]) != 0) {
            h->bin[need >> 2] = 0;
            ATAG(b, a) = tag;
            return a + 4;
        }
        for (a = h->hint; a < h->end; a += z) {
            z = ASZ(b, a);
            if (!z)
                k_fatal("local heap damaged");
            if (ATAG(b, a))
                continue;
            if (a + (DWORD)z < h->end && !ATAG(b, a + z)) {
                UNBIN(b, h, a);
                do {
                    UNBIN(b, h, a + z);
                    z += ASZ(b, a + z);
                } while (a + (DWORD)z < h->end && !ATAG(b, a + z));
                ASZ(b, a) = z;
            }
            if (!seen)
                seen = 1, h->hint = a;
            if (z >= need) {
                UNBIN(b, h, a);
                if (z >= need + 12) {
                    ASZ(b, a + need) = z - need;
                    ATAG(b, a + need) = 0;
                    ASZ(b, a) = need;
                }
                ATAG(b, a) = tag;
                return a + 4;
            }
        }
        if (!lh_grow(sel, need))
            return 0;
        b = SEG(sel);
        h = LH(b);
    }
    return 0;
}

static WORD lh_handle(WORD sel)
{
    unsigned char *b = SEG(sel);
    WORD t, i, h;
    if (!LH(b)->hfree) {
        t = lh_block(sel, 2 + 32 * 4, 1);
        if (!t)
            return 0;
        b = SEG(sel);
        for (i = 0; i < 32; i++) {
            W(b, t + 2 + i * 4) = i < 31 ? t + 2 + (i + 1) * 4 : 0;
            W(b, t + 4 + i * 4) = 0xFFFF;
        }
        LH(b)->hfree = t + 2;
    }
    h = LH(b)->hfree;
    LH(b)->hfree = W(b, h);
    W(b, h) = 0;
    W(b, h + 2) = 0;
    return h;
}

WORD lh_deref(WORD sel, WORD h) { return h & 2 ? W(SEG(sel), h) : h; }

WORD lh_alloc(WORD sel, UINT flags, UINT size)
{
    WORD h = 0, o;
    unsigned char *b;
    if (!SEG(sel) || !W(SEG(sel), 6))
        return 0;
    if (flags & LMEM_MOVEABLE) {
        h = lh_handle(sel);
        if (!h)
            return 0;
    }
    o = lh_block(sel, size, h ? h : 1);
    b = SEG(sel);
    if (!o) {
        if (h) {
            W(b, h) = LH(b)->hfree;
            W(b, h + 2) = 0xFFFF;
            LH(b)->hfree = h;
        }
        return 0;
    }
    if (flags & LMEM_ZEROINIT)
        bzero_(b + o, ASZ(b, o - 4) - 4);
    if (h) {
        W(b, h) = o;
        W(b, h + 2) = flags & 0xF00;
        return h;
    }
    return o;
}
static void lh_drop(unsigned char *b, WORD o)
{
    WORD z = ASZ(b, o - 4) >> 2;
    ATAG(b, o - 4) = 0;
    if (z < NBIN)
        LH(b)->bin[z] = o - 4;
    if (o - 4 < LH(b)->hint)
        LH(b)->hint = o - 4;
}
WORD lh_free(WORD sel, WORD h)
{
    unsigned char *b = SEG(sel);
    WORD o;
    if (!b || !h)
        return h;
    o = lh_deref(sel, h);
    if (o) {
        if (!ATAG(b, o - 4)) {
            k_logx("LocalFree of a free block ", h);
            return h;
        }
        lh_drop(b, o);
    }
    if (h & 2) {
        W(b, h) = LH(b)->hfree;
        W(b, h + 2) = 0xFFFF;
        LH(b)->hfree = h;
    }
    return 0;
}
UINT lh_size(WORD sel, WORD h)
{
    unsigned char *b;
    if (!h)
        return 0;
    b = SEG(sel);
    if (h & 2)
        h = W(b, h);
    return h ? ASZ(b, h - 4) - 4 : 0;
}
WORD lh_realloc(WORD sel, WORD h, UINT size, UINT flags)
{
    unsigned char *b = SEG(sel);
    WORD o, n, old, tag, need;
    if (!h)
        return 0;
    if (flags & LMEM_MODIFY)
        return h;
    o = lh_deref(sel, h);
    if (!o) {
        o = lh_block(sel, size, h);
        if (!o)
            return 0;
        W(SEG(sel), h) = o;
        return h;
    }
    old = ASZ(b, o - 4) - 4;
    tag = ATAG(b, o - 4);
    if (size <= old) {
        need = ((size + 3) & ~3) + 4;
        if (need < 8)
            need = 8;
        if (old + 4 >= need + 12) {
            ASZ(b, o - 4) = need;
            ASZ(b, o - 4 + need) = old + 4 - need;
            ATAG(b, o - 4 + need) = 1;
            lh_drop(b, o + need);
        }
        return h;
    }
    n = lh_block(sel, size, tag);
    if (!n)
        return 0;
    b = SEG(sel);
    bcopy_(b + o, b + n, old);
    if (flags & LMEM_ZEROINIT)
        bzero_(b + n + old, ASZ(b, n - 4) - 4 - old);
    lh_drop(b, o);
    if (h & 2) {
        W(b, h) = n;
        return h;
    }
    return n;
}
WORD lh_lock(WORD sel, WORD h)
{
    if (h & 2)
        SEG(sel)[h + 3]++;
    return lh_deref(sel, h);
}
BOOL lh_unlock(WORD sel, WORD h)
{
    if (h & 2) {
        unsigned char *p = SEG(sel) + h + 3;
        if (*p)
            --*p;
        return *p != 0;
    }
    return FALSE;
}
UINT lh_flags(WORD sel, WORD h) { return h & 2 ? W(SEG(sel), h + 2) : 0; }
WORD lh_handleof(WORD sel, WORD o)
{
    WORD t = o >= 4 ? ATAG(SEG(sel), o - 4) : 0;
    return t > 1 ? t : o;
}
UINT lh_countfree(WORD sel)
{
    unsigned char *b = SEG(sel);
    WORD a, n = 0;
    if (!b || !W(b, 6))
        return 0;
    for (a = LH(b)->first; a < LH(b)->end; a += ASZ(b, a))
        if (!ATAG(b, a))
            n += ASZ(b, a);
    return n;
}
UINT lh_heapsize(WORD sel) { unsigned char *b = SEG(sel); return b && W(b, 6) ? LH(b)->end - LH(b)->first : 0; }
DWORD WINAPI K_GETHEAPSPACES(WORD sel)
{
    MOD *m = mod_of(sel);
    extern WORD mod_ds(MOD *);
    WORD s = m ? mod_ds(m) : sel, f;
    unsigned char *b = SEG(s);
    if (!b || !W(b, 6))
        return MAKELONG(0xF000, 0xF000);
    f = lh_countfree(s) + (0xFFFC - LH(b)->end);
    return MAKELONG(f, 0xFFFC);
}
WORD seg_limit(WORD sel)
{
    DWORD n;
    if (!IS_H(sel))
        return sel ? 0xFFFF : 0;
    n = GlobalSize(sel);
    return n > 0x10000L ? 0xFFFF : n ? (WORD)(n - 1) : 0;
}
DWORD WINAPI GetSelectorLimit(UINT sel) { return 0xFFFFL; }

/* ---- atoms: entries { next, uses, length, name } in the segment's heap;
   an atom is C000h + offset / 4 ---- */
static int up(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
static BOOL int_atom(LPCSTR s, ATOM *a)
{
    DWORD v = 0;
    if (!HIWORD(s)) {
        *a = LOWORD(s);
        return TRUE;
    }
    if (*s != '#')
        return FALSE;
    for (s++; *s; s++) {
        if (*s < '0' || *s > '9')
            return FALSE;
        v = v * 10 + *s - '0';
    }
    *a = v && v < 0xC000 ? (ATOM)v : 0;
    return TRUE;
}
static WORD at_look(unsigned char *b, LPCSTR s)
{
    WORD e;
    for (e = LH(b)->atoms; e; e = W(b, e)) {
        const char *p = (const char *)b + e + 5, *q = s;
        while (*p && up(*p) == up(*q))
            p++, q++;
        if (!*p && !*q)
            return e;
    }
    return 0;
}
BOOL at_init(WORD sel, int n) { return SEG(sel) && W(SEG(sel), 6); }
ATOM at_find(WORD sel, LPCSTR s)
{
    ATOM a;
    WORD e;
    if (int_atom(s, &a))
        return a;
    if (!SEG(sel) || !W(SEG(sel), 6))
        return 0;
    e = at_look(SEG(sel), s);
    return e ? 0xC000 | (e >> 2) : 0;
}
ATOM at_add(WORD sel, LPCSTR s)
{
    ATOM a;
    WORD e, n;
    unsigned char *b;
    if (int_atom(s, &a))
        return a;
    if (!SEG(sel) || !W(SEG(sel), 6))
        return 0;
    e = at_look(SEG(sel), s);
    if (e) {
        W(SEG(sel), e + 2)++;
        return 0xC000 | (e >> 2);
    }
    for (n = 0; s[n]; n++)
        ;
    if (!n || n > 255)
        return 0;
    e = lh_alloc(sel, LMEM_FIXED, n + 6);
    if (!e)
        return 0;
    b = SEG(sel);
    W(b, e) = LH(b)->atoms;
    W(b, e + 2) = 1;
    b[e + 4] = n;
    bcopy_(s, b + e + 5, n + 1);
    LH(b)->atoms = e;
    return 0xC000 | (e >> 2);
}
static WORD at_ent(unsigned char *b, ATOM a)
{
    WORD e, w = a << 2;
    if (a < 0xC000 || !b || !W(b, 6))
        return 0;
    for (e = LH(b)->atoms; e; e = W(b, e))
        if (e == w)
            return e;
    return 0;
}
ATOM at_delete(WORD sel, ATOM a)
{
    unsigned char *b = SEG(sel);
    WORD e, *l;
    if (a < 0xC000)
        return 0;
    e = at_ent(b, a);
    if (!e)
        return a;
    if (--W(b, e + 2))
        return 0;
    for (l = &LH(b)->atoms; *l != e; l = &W(b, *l))
        ;
    *l = W(b, e);
    lh_free(sel, e);
    return 0;
}
UINT at_name(WORD sel, ATOM a, LPSTR buf, int n)
{
    unsigned char *b = SEG(sel);
    WORD e, i;
    if (n <= 0)
        return 0;
    buf[0] = 0;
    if (a && a < 0xC000) {
        char t[8];
        int k = 0;
        i = 0;
        do t[k++] = '0' + a % 10; while (a /= 10);
        if (n > 1)
            buf[i++] = '#';
        while (k && i < n - 1)
            buf[i++] = t[--k];
        buf[i] = 0;
        return i;
    }
    e = at_ent(b, a);
    if (!e)
        return 0;
    for (i = 0; i < n - 1 && b[e + 5 + i]; i++)
        buf[i] = b[e + 5 + i];
    buf[i] = 0;
    return i;
}
HLOCAL at_handle(WORD sel, ATOM a) { return at_ent(SEG(sel), a); }

/* the size of a fixed block, 0 if p is none (USER checks window handles) */
UINT lh_fixed_size(WORD sel, WORD p)
{
    unsigned char *b = SEG(sel);
    WORD a = p - 4;
    if (a <= LH(b)->first || a >= LH(b)->end || ATAG(b, a) != 1 ||
        ASZ(b, a) < 8 || a + (DWORD)ASZ(b, a) > LH(b)->end)
        return 0;
    return ASZ(b, a) - 4;
}
