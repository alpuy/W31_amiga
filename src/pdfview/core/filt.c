/* filt.c - streams: Flate, LZW, RunLength, ASCII85, ASCIIHex, predictors */
#include "core.h"

typedef struct { Pool *l; u8 *p; i32 n, cap; } Out;
/* where the bytes go as they come (then only the last 32K stay) */
static struct { void (*fn)(const u8 *, i32); i32 done; } sink;
i32 inflate_hint;
static void room(Out *o, i32 n)
{
    i32 c;
    if (o->n + n <= o->cap) return;
    if (sink.fn) {
        i32 k = o->n - 32768;
        sink.fn(o->p + sink.done, o->n - sink.done);
        memmove(o->p, o->p + k, 32768);
        o->n = sink.done = 32768;
        return;
    }
    c = MAX(o->cap * 2, o->n + n + 1024);
    o->p = pool_grow(o->l, o->p, o->n, c);
    o->cap = c;
}

/* ---- Flate ---- */
typedef struct { const u8 *p, *e; u32 bits; int n; int over; } In;
typedef struct { u16 fast[512]; u16 count[16], sym[288]; } Huff;        /* fast: length << 12 | symbol */

static int build(Huff *h, const u8 *len, int n)
{
    u16 offs[16], code = 0, next[16];
    int i, k;
    memset(h->fast, 0, sizeof h->fast);
    memset(h->count, 0, sizeof h->count);
    for (i = 0; i < n; i++) h->count[len[i]]++;
    h->count[0] = 0;
    offs[1] = 0;
    for (i = 1; i < 15; i++) offs[i + 1] = offs[i] + h->count[i];
    for (i = 1; i < 16; i++) next[i] = code, code = (code + h->count[i]) << 1;
    for (i = 0; i < n; i++) {
        int L = len[i], c, r = 0;
        if (!L) continue;
        h->sym[offs[L]++] = i;
        c = next[L]++;
        if (L > 9) continue;
        for (k = 0; k < L; k++) r |= (c >> k & 1) << (L - 1 - k);
        for (; r < 512; r += 1 << L) h->fast[r] = L << 12 | i;
    }
    return 1;
}
#define NEED(k) while (b->n < (k)) { if (b->p < b->e) b->bits |= (u32)*b->p++ << b->n; else if (++b->over > 8) return -1; b->n += 8; }
static int bits(In *b, int k)
{
    int v;
    NEED(k);
    v = b->bits & ((1UL << k) - 1);
    b->bits >>= k, b->n -= k;
    return v;
}
static int sym(In *b, const Huff *h)
{
    int k, code = 0, first = 0, idx = 0;
    u32 v;
    NEED(15);
    k = h->fast[b->bits & 511];
    if (k) {
        b->bits >>= k >> 12, b->n -= k >> 12;
        return k & 0xFFF;
    }
    v = b->bits;
    for (k = 1; k < 16; k++) {
        code |= v & 1, v >>= 1;
        if (code - h->count[k] < first) {
            b->bits >>= k, b->n -= k;
            return h->sym[idx + code - first];
        }
        idx += h->count[k], first = (first + h->count[k]) << 1, code <<= 1;
    }
    return -1;
}

u8 *inflate(Pool *l, const u8 *s, i32 n, i32 *out)
{
    static const u16 lb[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
    static const u8 lx[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
    static const u16 db[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
    static const u8 ord[19] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };
    Huff *H = pool_alloc(l, 2 * sizeof(Huff));
    Out o;
    In in, *b = &in;
    int last = 0, tick = 0;
    o.l = l, o.n = 0, o.cap = sink.fn ? 131072 : inflate_hint > n ? inflate_hint + 1024 : MIN(n * 4 + 1024, 4000000);
    inflate_hint = 0;
    o.p = pool_try(l, o.cap);
    if (!o.p) o.p = pool_alloc(l, o.cap = n + 1024);
    in.p = s, in.e = s + n, in.bits = 0, in.n = 0, in.over = 0;
    if (n > 2 && (s[0] & 15) == 8 && (s[0] << 8 | s[1]) % 31 == 0) in.p += 2;
    while (!last && !in.over) {
        int ty;
        last = bits(b, 1);
        ty = bits(b, 2);
        if (ty == 0) {
            i32 k;
            in.p -= in.n >> 3;
            in.bits = 0, in.n = 0;
            if (in.p + 4 > in.e) break;
            k = in.p[0] | in.p[1] << 8;
            in.p += 4;
            if (k > in.e - in.p) k = in.e - in.p;
            if (sink.fn && k > 60000) {
                room(&o, 131072);
                memcpy(o.p + o.n, in.p, 60000), o.n += 60000, in.p += 60000, k -= 60000;
            }
            room(&o, k);
            memcpy(o.p + o.n, in.p, k);
            o.n += k, in.p += k;
            continue;
        }
        if (ty == 1) {
            u8 len[288];
            int i;
            for (i = 0; i < 288; i++) len[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            build(H, len, 288);
            for (i = 0; i < 30; i++) len[i] = 5;
            build(H + 1, len, 30);
        } else if (ty == 2) {
            u8 len[320];
            int nl = bits(b, 5) + 257, nd = bits(b, 5) + 1, nc = bits(b, 4) + 4, i;
            memset(len, 0, 19);
            for (i = 0; i < nc; i++) len[ord[i]] = bits(b, 3);
            build(H, len, 19);
            for (i = 0; i < nl + nd; ) {
                int c = sym(b, H), k, v = 0;
                if (c < 0) goto end;
                if (c < 16) { len[i++] = c; continue; }
                if (c == 16) v = i ? len[i - 1] : 0, k = 3 + bits(b, 2);
                else k = c == 17 ? 3 + bits(b, 3) : 11 + bits(b, 7);
                while (k-- > 0 && i < nl + nd) len[i++] = v;
            }
            build(H + 1, len + nl, nd);
            build(H, len, nl);
        } else
            break;
        for (;;) {
            int c = sym(b, H), k;
            i32 d;
            u8 *q;
            if (c < 256) {
                if (c < 0) goto end;
                if (o.n >= o.cap) room(&o, 1);
                o.p[o.n++] = c;
                continue;
            }
            if (c == 256) break;
            if ((c -= 257) > 28) goto end;
            k = lb[c] + (lx[c] ? bits(b, lx[c]) : 0);
            if ((c = sym(b, H + 1)) < 0 || c > 29) goto end;
            d = db[c] + (c > 3 ? bits(b, (c >> 1) - 1) : 0);
            if (d > o.n) goto end;
            if (o.n + k > o.cap) room(&o, k);
            q = o.p + o.n;
            o.n += k;
            for (; k; k--, q++) *q = q[-d];
            if (!(++tick & 4095) && px_tick(-1)) fail(PDE_STOPPED);
        }
    }
end:
    if (sink.fn) sink.fn(o.p + sink.done, o.n - sink.done);
    pool_free(l, H);
    *out = o.n;
    return o.p;
}

/* ---- the others ---- */
static void lzw(Out *o, const u8 *s, i32 n, int early)
{
    typedef struct { u16 prev; u8 last, first; u16 len; } E;
    E *t = pool_alloc(o->l, 4097 * sizeof(E));
    u32 bitsv = 0;
    int nb = 0, w = 9, next = 258, prev = -1, i;
    for (i = 0; i < 256; i++) t[i].last = t[i].first = i, t[i].len = 1;
    while (n > 0 || nb >= w) {
        int c;
        while (nb < w && n > 0) bitsv = bitsv << 8 | *s++, nb += 8, n--;
        if (nb < w) break;
        c = bitsv >> (nb - w) & ((1 << w) - 1);
        nb -= w;
        if (c == 257) break;
        if (c == 256) { w = 9, next = 258, prev = -1; continue; }
        if (prev >= 0 && next < 4097) {
            t[next].prev = prev, t[next].first = t[prev].first, t[next].len = t[prev].len + 1;
            t[next].last = c == next ? t[prev].first : c < next ? t[c].first : 0;
            next++;
        }
        if (c >= next) break;
        room(o, t[c].len);
        {
            u8 *q = o->p + o->n + t[c].len;
            int k = c;
            o->n += t[c].len;
            for (i = t[c].len; i > 0; i--) *--q = t[k].last, k = t[k].prev;
        }
        prev = c;
        if (next + early > 2047) w = 12;
        else if (next + early > 1023) w = 11;
        else if (next + early > 511) w = 10;
    }
    pool_free(o->l, t);
}
static void runlen(Out *o, const u8 *s, i32 n)
{
    const u8 *e = s + n;
    while (s < e && *s != 128) {
        int k = *s++;
        if (k < 128) {
            k = MIN(k + 1, e - s);
            room(o, k), memcpy(o->p + o->n, s, k), s += k;
        } else {
            k = 257 - k;
            if (s >= e) break;
            room(o, k), memset(o->p + o->n, *s++, k);
        }
        o->n += k;
    }
}
static void a85(Out *o, const u8 *s, i32 n)
{
    const u8 *e = s + n;
    u32 v = 0;
    int k = 0, i;
    room(o, n + 8);
    for (; s < e && *s != '~'; s++) {
        if (*s == 'z' && !k) { room(o, 4), memset(o->p + o->n, 0, 4), o->n += 4; continue; }
        if (*s < '!' || *s > 'u') continue;
        v = v * 85 + *s - '!';
        if (++k == 5) {
            room(o, 4);
            for (i = 0; i < 4; i++) o->p[o->n++] = v >> (24 - i * 8);
            k = 0, v = 0;
        }
    }
    if (k > 1) {
        for (i = k; i < 5; i++) v = v * 85 + 84;
        room(o, 4);
        for (i = 0; i < k - 1; i++) o->p[o->n++] = v >> (24 - i * 8);
    }
}
static void ahex(Out *o, const u8 *s, i32 n)
{
    int hi = -1, v;
    room(o, n / 2 + 1);
    for (; n > 0 && *s != '>'; n--, s++) {
        v = *s >= '0' && *s <= '9' ? *s - '0' : (*s | 32) >= 'a' && (*s | 32) <= 'f' ? (*s | 32) - 87 : -1;
        if (v < 0) continue;
        if (hi < 0) hi = v; else o->p[o->n++] = hi << 4 | v, hi = -1;
    }
    if (hi >= 0) o->p[o->n++] = hi << 4;
}

static void undo(u8 *o, const u8 *s, const u8 *up, i32 k, i32 bpp, int f)
{
    i32 i;
    if (f == 0 || f > 4 || (f == 2 && !up)) { if (o != s) memmove(o, s, k); return; }
    if (f == 1) {
        for (i = 0; i < bpp && i < k; i++) o[i] = s[i];
        for (; i < k; i++) o[i] = s[i] + o[i - bpp];
        return;
    }
    if (f == 2) {
        for (i = 0; i < k; i++) o[i] = s[i] + up[i];
        return;
    }
    for (i = 0; i < k; i++) {
        int a = i >= bpp ? o[i - bpp] : 0, b = up ? up[i] : 0, c = up && i >= bpp ? up[i - bpp] : 0;
        if (f == 3) a = (a + b) >> 1;
        else {
            int pa = b - c, pb = a - c, pc = pa + pb;
            if (pa < 0) pa = -pa;
            if (pb < 0) pb = -pb;
            if (pc < 0) pc = -pc;
            a = pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
        }
        o[i] = s[i] + a;
    }
}
static void predict(Data *d, const Obj *pm)
{
    i32 pr = inum(dget(pm, "Predictor"), 1), col = inum(dget(pm, "Columns"), 1), ch = inum(dget(pm, "Colors"), 1),
        bpc = inum(dget(pm, "BitsPerComponent"), 8), bpp, rb, r, i;
    u8 *s = d->p, *o = d->p, *up = NULL;
    if (pr < 2 || col < 1 || ch < 1 || ch > 32 || bpc < 1 || bpc > 16 || col > 100000) return;
    bpp = MAX(1, ch * bpc / 8), rb = (col * ch * bpc + 7) / 8;
    if (pr == 2) {
        if (bpc != 8) return;
        for (r = 0; r + rb <= d->n; r += rb)
            for (i = bpp; i < rb; i++) s[r + i] += s[r + i - bpp];
        return;
    }
    for (; s < d->p + d->n; ) {
        int f = *s++;
        i32 k = MIN(rb, d->p + d->n - s);
        undo(o, s, up, k, bpp, f);
        up = o, o += k, s += k;
    }
    d->n = o - d->p;
}

/* d's bytes (not the pool's if raw) through the dictionary's filters */
static void filters(const Obj *dict, Pool *l, Data *d, int raw)
{
    const Obj *f = dget2(dict, "Filter", "F"), *pm = dget2(dict, "DecodeParms", "DP");
    int i, n = f->t == T_ARR ? f->n : f->t == T_NAME;
    d->img = NULL, d->parms = &nul;
    for (i = 0; i < n; i++) {
        const Obj *k = f->t == T_ARR ? aget(f, i) : f, *q = pm->t == T_ARR ? aget(pm, i) : i ? &nul : pm;
        Out o;
        u8 *was = d->p;
        if (k->t != T_NAME) continue;
        o.l = l, o.p = NULL, o.n = o.cap = 0;
        if (is_name(k, "FlateDecode") || is_name(k, "Fl")) {
            d->p = inflate(l, was, d->n, &d->n);
            predict(d, q);
        } else if (is_name(k, "LZWDecode") || is_name(k, "LZW") || is_name(k, "RunLengthDecode") || is_name(k, "RL") ||
                   is_name(k, "ASCII85Decode") || is_name(k, "A85") || is_name(k, "ASCIIHexDecode") || is_name(k, "AHx")) {
            room(&o, 16);
            if (k->u.s[0] == 'L') lzw(&o, was, d->n, inum(dget(q, "EarlyChange"), 1));
            else if (k->u.s[0] == 'R') runlen(&o, was, d->n);
            else if (k->u.s[1] == 'H' || k->u.s[5] == 'H') ahex(&o, was, d->n);
            else a85(&o, was, d->n);
            d->p = o.p, d->n = o.n;
            if (k->u.s[0] == 'L') predict(d, q);
        } else if (is_name(k, "Crypt"))
            continue;
        else {
            d->img = k->u.s, d->parms = q;
            break;
        }
        if (!raw) pool_free(l, was);
        raw = 0;
    }
    if (raw) {                          /* a copy of its own */
        u8 *c = pool_alloc(l, d->n + 1);
        memcpy(c, d->p, d->n);
        d->p = c;
    }
}
void run_filters(const Obj *dict, Pool *l, Data *d) { filters(dict, l, d, 1); }

/* its bytes as they are in the file (decrypted): 2 if not the pool's */
static int raw_get(const Obj *s, Pool *l, Data *d)
{
    i32 at, n, i;
    int raw = 1;
    d->p = NULL, d->n = 0, d->img = NULL;
    if (s->t != T_STREAM) return 0;
    at = s->u.a[0].u.i;
    n = inum(dget(s, "Length"), -1);
    if (n >= 0 && n <= filen - at) {
        i = at + n;
        while (i < filen && i < at + n + 4 && (file[i] == 10 || file[i] == 13 || file[i] == 32)) i++;
        if (i + 9 > filen || memcmp(file + i, "endstream", 9)) n = -1;
    } else
        n = -1;
    if (n < 0) {
        for (i = at; i + 9 <= filen && (file[i] != 'e' || memcmp(file + i, "endstream", 9)); i++) ;
        n = MIN(i, filen) - at;
        if (n > 0 && file[at + n - 1] == 10) n--;
        if (n > 0 && file[at + n - 1] == 13) n--;
    }
    if (n < 0) n = 0;
    d->p = (u8 *)file + at, d->n = n;
    if (crypted && s->u.a[0].n && !is_name(dget(s, "Type"), "XRef")) {
        u8 *c = pool_alloc(l, n + 16);
        d->n = crypt_do(0, s->u.a[0].n, s->u.a[0].t, d->p, n, c);
        d->p = c, raw = 0;
    }
    return raw + 1;
}
int stream_get(const Obj *s, Pool *l, Data *d)
{
    int r = raw_get(s, l, d);
    if (!r) return 0;
    filters(s, l, d, r == 2);
    return 1;
}

static struct { void (*fn)(void *, const u8 *); void *arg; u8 *row, *up; i32 rb, len, at, bpp; int pr; } rw;
static void row_sink(const u8 *s, i32 n)
{
    while (n > 0) {
        i32 k = MIN(n, rw.len - rw.at);
        memcpy(rw.row + rw.at, s, k);
        s += k, n -= k, rw.at += k;
        if (rw.at < rw.len) break;
        rw.at = 0;
        if (rw.pr >= 10) {
            u8 *t = rw.row;
            undo(t + 1, t + 1, rw.up + 1, rw.rb, rw.bpp, t[0]);
            rw.fn(rw.arg, t + 1);
            rw.row = rw.up, rw.up = t;
        } else {
            if (rw.pr == 2) undo(rw.row, rw.row, NULL, rw.rb, rw.bpp, 1);
            rw.fn(rw.arg, rw.row);
        }
    }
}
int stream_rows(const Obj *s, i32 rb, void (*fn)(void *, const u8 *), void *arg)
{
    const Obj *f = dget2(s, "Filter", "F"), *pm = dget2(s, "DecodeParms", "DP");
    Data d;
    i32 n;
    if (f->t == T_ARR && f->n == 1) f = aget(f, 0);
    if (pm->t == T_ARR) pm = aget(pm, 0);
    if (!is_name(f, "FlateDecode") && !is_name(f, "Fl")) return 0;
    rw.pr = inum(dget(pm, "Predictor"), 1);
    if (rw.pr > 1) {
        i32 ch = inum(dget(pm, "Colors"), 1), b = inum(dget(pm, "BitsPerComponent"), 8);
        if ((inum(dget(pm, "Columns"), 1) * ch * b + 7) / 8 != rb || (rw.pr == 2 && b != 8)) return 0;
        rw.bpp = MAX(1, ch * b / 8);
    }
    if (!raw_get(s, &pg, &d)) return 0;
    rw.fn = fn, rw.arg = arg, rw.rb = rb, rw.at = 0, rw.len = rb + (rw.pr >= 10);
    rw.row = pool_alloc(&pg, rb + 1), rw.up = pool_alloc(&pg, rb + 1);
    sink.fn = row_sink, sink.done = 0;
    pool_free(&pg, inflate(&pg, d.p, d.n, &n));
    sink.fn = NULL;
    pool_free(&pg, rw.row), pool_free(&pg, rw.up);
    if (d.p < file || d.p >= file + filen) pool_free(&pg, d.p);
    return 1;
}
void sink_reset(void) { sink.fn = NULL, inflate_hint = 0; }
