/* mem.c - memory, and what the C library would have */
#include "core.h"
#ifdef __m68k__
void *memcpy(void *d, const void *s, unsigned long n)
{
    u8 *a = d; const u8 *b = s;
    if (!(((unsigned long)a | (unsigned long)b) & 1))
        for (; n >= 16; n -= 16, a += 16, b += 16)
            ((u32 *)a)[0] = ((u32 *)b)[0], ((u32 *)a)[1] = ((u32 *)b)[1], ((u32 *)a)[2] = ((u32 *)b)[2], ((u32 *)a)[3] = ((u32 *)b)[3];
    while (n--) *a++ = *b++;
    return d;
}
void *memset(void *d, int v, unsigned long n)
{
    u8 *a = d; u32 w = (v & 255) * 0x01010101UL;
    while (n && (unsigned long)a & 3) *a++ = v, n--;
    for (; n >= 16; n -= 16, a += 16)
        ((u32 *)a)[0] = w, ((u32 *)a)[1] = w, ((u32 *)a)[2] = w, ((u32 *)a)[3] = w;
    while (n--) *a++ = v;
    return d;
}
void *memmove(void *d, const void *s, unsigned long n)
{
    u8 *a = d; const u8 *b = s;
    if (a <= b) return memcpy(d, s, n);
    while (n--) a[n] = b[n];
    return d;
}
int memcmp(const void *x, const void *y, unsigned long n)
{
    const u8 *a = x, *b = y;
    for (; n--; a++, b++) if (*a != *b) return *a - *b;
    return 0;
}
#endif

void *pool_try(Pool *l, i32 n)
{
    Blk *b;
    if (n < 0 || n > 0x3000000)
        return NULL;
    b = px_alloc(n + sizeof(Blk) + 8);
    if (!b)
        return NULL;
    b->prev = NULL;
    b->next = l->first;
    if (l->first)
        l->first->prev = b;
    l->first = b;
    return b + 1;
}
void *pool_alloc(Pool *l, i32 n)
{
    void *p = pool_try(l, n);
    if (!p)
        fail(PDE_MEMORY);
    memset(p, 0, n);
    return p;
}
void pool_free(Pool *l, void *p)
{
    Blk *b = p;
    if (!p)
        return;
    b--;
    if (b->prev)
        b->prev->next = b->next;
    else
        l->first = b->next;
    if (b->next)
        b->next->prev = b->prev;
    px_free(b);
}
void *pool_grow(Pool *l, void *p, i32 old, i32 n)
{
    void *q = pool_try(l, n);
    if (!q)
        fail(PDE_MEMORY);
    if (p)
        memcpy(q, p, old);
    pool_free(l, p);
    return q;
}
void pool_empty(Pool *l)
{
    while (l->first)
        pool_free(l, l->first + 1);
}

void *ar_alloc(Arena *a, i32 n)
{
    Chunk *c = a->c;
    void *p;
    n = (n + 7) & ~7;
    if (n < 0)
        fail(PDE_MEMORY);
    if (!c || c->at + n > c->size) {
        i32 size = MAX(n, 16000);
        c = px_alloc(size + sizeof(Chunk) + 8);
        if (!c)
            fail(PDE_MEMORY);
        c->next = a->c, c->at = 0, c->size = size;
        a->c = c;
        a->used += size;
    }
    p = (u8 *)(c + 1) + c->at;
    c->at += n;
    return p;
}
void ar_free(Arena *a)
{
    while (a->c) {
        Chunk *c = a->c;
        a->c = c->next;
        px_free(c);
    }
    a->used = 0;
}
void ar_reset(Arena *a)
{
    while (a->c && a->c->next) {
        Chunk *c = a->c;
        a->c = c->next;
        a->used -= c->size;
        px_free(c);
    }
    if (a->c)
        a->c->at = 0;
}
