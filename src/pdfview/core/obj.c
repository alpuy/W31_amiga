/* obj.c - a PDF file's objects: the lexer, the cross-reference (tables,
   streams, or made anew from a broken file), object streams, the pages */
#include "core.h"

const Obj nul;
const u8 *file;
i32 filen;
i32 npages, *pagenum;
Pool pg;
static Pool doc;
static Arena objs;
static struct Xr { u32 off; u16 gen; u8 type; } *xr;    /* 1 at off, 2 number gen of stream off */
static i32 nxr;
static const Obj **cache;
static Obj trailer;
static Arena keep;                      /* the trailer's */
static void *jb[8];
static int jcode, jset;
void page_done(void);
static struct { i32 num, n; Data d; i32 used; } ostm[3];
static i32 stamp;
static int depth;

void fail(int code)
{
    jcode = code;
    if (!jset)
        for (;;) ;
    __builtin_longjmp(jb, 1);
}

int streq(const char *a, const char *b)
{
    while (*a && *a == *b) a++, b++;
    return *a == *b;
}
int is_name(const Obj *o, const char *s) { return (o->t == T_NAME || o->t == T_KW) && streq(o->u.s, s); }

/* ---- the lexer ---- */
static const u8 cls[256] = {            /* 1 space 2 delimiter */
    1,0,0,0,0,0,0,0,0,1,1,0,1,1,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    1,0,0,0,0,2,0,0,2,2,0,0,0,0,0,2, 0,0,0,0,0,0,0,0,0,0,0,0,2,0,2,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,2,0,2,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,2,0,2,0,0 };

static void skip(Lex *l)
{
    while (l->p < l->e) {
        if (cls[*l->p] == 1)
            l->p++;
        else if (*l->p == '%')
            while (l->p < l->e && *l->p != 10 && *l->p != 13)
                l->p++;
        else
            return;
    }
}
static int hexv(int c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 87 : c >= 'A' && c <= 'F' ? c - 55 : -1;
}

static int number(Lex *l, Obj *o)
{
    const u8 *p = l->p;
    int neg = 0, dig = 0, dot = 0;
    i32 v = 0, div = 1;
    float big = 0;
    int isbig = 0, tiny = 0;
    while (p < l->e && (*p == '+' || *p == '-'))
        neg |= *p++ == '-';
    for (; p < l->e; p++) {
        if (*p >= '0' && *p <= '9') {
            dig++;
            if (dot) {
                if (v < 20000000) {
                    v = v * 10 + *p - '0';
                    if (div < 1000000000) div *= 10; else tiny++;
                }
            } else if (v < 200000000)
                v = v * 10 + *p - '0';
            else
                big = (isbig ? big : (float)v) * 10 + (*p - '0'), isbig = 1;
        } else if (*p == '.' && !dot)
            dot = 1;
        else if (*p == '-')             /* (12-34: some write that) */
            ;
        else
            break;
    }
    if (!dig && !dot)
        return 0;
    if (p < l->e && !cls[*p])
        return 0;
    l->p = p;
    if (isbig) {
        o->t = T_REAL, o->u.f = neg ? -big : big;
        if (!dot && big < 4.3e9f && big > 2.1e9f)
            o->t = T_INT, o->u.i = 0x7FFFFFFF;
    } else if (dot && div > 1) {
        o->t = T_REAL;
        o->u.f = (float)(neg ? -v : v) / (float)div;
        while (tiny--) o->u.f /= 10;
    } else
        o->t = T_INT, o->u.i = neg ? -v : v;
    return 1;
}

static void string(Lex *l, Obj *o)
{
    const u8 *p = l->p + 1, *q;
    int lev = 1;
    i32 n = 0;
    u8 *d;
    for (q = p; q < l->e; q++) {        /* its end */
        if (*q == '\\') q++;
        else if (*q == '(') lev++;
        else if (*q == ')' && !--lev) break;
    }
    if (q > l->e) q = l->e;
    d = ar_alloc(l->ar, q - p + 2);
    while (p < q) {
        int c = *p++;
        if (c == '\\' && p < q) {
            c = *p++;
            if (c >= '0' && c <= '7') {
                int k, v = c - '0';
                for (k = 0; k < 2 && p < q && *p >= '0' && *p <= '7'; k++)
                    v = v * 8 + *p++ - '0';
                c = v;
            } else if (c == 13 || c == 10) {
                if (c == 13 && p < q && *p == 10) p++;
                continue;
            } else
                c = c == 'n' ? 10 : c == 'r' ? 13 : c == 't' ? 9 : c == 'b' ? 8 : c == 'f' ? 12 : c;
        } else if (c == 13) {
            if (p < q && *p == 10) p++;
            c = 10;
        }
        d[n++] = c;
    }
    l->p = q < l->e ? q + 1 : l->e;
    d[n] = 0;
    o->t = T_STR, o->n = n, o->u.s = (char *)d;
}

static void hexstring(Lex *l, Obj *o)
{
    const u8 *p = l->p + 1, *q = p;
    u8 *d;
    i32 n = 0;
    int hi = -1, v;
    while (q < l->e && *q != '>') q++;
    d = ar_alloc(l->ar, (q - p) / 2 + 2);
    for (; p < q; p++)
        if ((v = hexv(*p)) >= 0) {
            if (hi < 0) hi = v;
            else d[n++] = hi << 4 | v, hi = -1;
        }
    if (hi >= 0) d[n++] = hi << 4;
    d[n] = 0;
    l->p = q < l->e ? q + 1 : l->e;
    o->t = T_STR, o->n = n, o->u.s = (char *)d;
}

/* one object; keywords as T_KW. ] and >> come as T_CLOSE */
void lex(Lex *l, Obj *o)
{
    int c;
    o->t = T_NULL, o->n = 0, o->u.i = 0;
    skip(l);
    if (l->p >= l->e) {
        o->t = T_END;
        return;
    }
    c = *l->p;
    if ((c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.') {
        if (number(l, o)) {
            if (o->t == T_INT && l->num >= 0 && c >= '0' && c <= '9') {         /* "12 0 R" */
                const u8 *q = l->p;
                i32 g = 0;
                while (q < l->e && cls[*q] == 1) q++;
                if (q < l->e && *q >= '0' && *q <= '9') {
                    while (q < l->e && *q >= '0' && *q <= '9') g = (i32)((u32)g * 10 + *q++ - '0');
                    if (q < l->e && cls[*q] == 1) {
                        while (q < l->e && cls[*q] == 1) q++;
                        if (q < l->e && *q == 'R' && (q + 1 == l->e || cls[q[1]])) {
                            l->p = q + 1;
                            o->t = T_REF, o->n = g;
                        }
                    }
                }
            }
            return;
        }
    } else if (c == '/') {
        const u8 *q = ++l->p;
        u8 *d;
        i32 n = 0;
        while (q < l->e && !cls[*q]) q++;
        d = ar_alloc(l->ar, q - l->p + 1);
        while (l->p < q) {
            if (*l->p == '#' && l->p + 2 < q && hexv(l->p[1]) >= 0 && hexv(l->p[2]) >= 0) {
                d[n++] = hexv(l->p[1]) << 4 | hexv(l->p[2]);
                l->p += 3;
            } else
                d[n++] = *l->p++;
        }
        d[n] = 0;
        o->t = T_NAME, o->n = n, o->u.s = (char *)d;
        return;
    } else if (c == '(' || (c == '<' && !(l->p + 1 < l->e && l->p[1] == '<'))) {
        if (c == '(') string(l, o); else hexstring(l, o);
        if (l->num > 0 && crypted) {
            u8 *d = ar_alloc(l->ar, o->n + 1);
            o->n = crypt_do(1, l->num, l->gen, (const u8 *)o->u.s, o->n, d);
            d[o->n] = 0;
            o->u.s = (char *)d;
        }
        return;
    } else if (c == '[' || c == '<') {
        Obj tmp[24], *a = tmp;
        i32 n = 0, cap = 24;
        l->p += c == '[' ? 1 : 2;
        if (++depth > 60)
            fail(PDE_BROKEN);
        for (;;) {
            Obj v;
            lex(l, &v);
            if (v.t == T_CLOSE || v.t == T_END)
                break;
            if (v.t == T_KW) {
                if (is_name(&v, "endobj") || is_name(&v, "stream") || is_name(&v, "ID")) {
                    l->p -= v.n;
                    break;
                }
                continue;
            }
            if (n == cap) {
                Obj *b = ar_alloc(l->ar, cap * 2 * sizeof(Obj));
                memcpy(b, a, n * sizeof(Obj));
                a = b, cap *= 2;
            }
            a[n++] = v;
        }
        depth--;
        if (c == '<') n &= ~1;
        o->t = c == '[' ? T_ARR : T_DICT;
        o->n = c == '[' ? n : n / 2;
        if (a == tmp) {
            a = ar_alloc(l->ar, (n + 1) * sizeof(Obj));
            memcpy(a, tmp, n * sizeof(Obj));
        }
        o->u.a = a;
        return;
    } else if (c == ']' || c == '>') {
        l->p += c == '>' && l->p + 1 < l->e && l->p[1] == '>' ? 2 : 1;
        o->t = T_CLOSE;
        return;
    }
    {   /* a keyword */
        const u8 *q = l->p;
        char *d;
        if (cls[c] == 2) q++;           /* { } ) */
        else while (q < l->e && !cls[*q]) q++;
        d = ar_alloc(l->ar, q - l->p + 1);
        o->n = q - l->p;
        memcpy(d, l->p, o->n);
        d[o->n] = 0;
        l->p = q;
        o->t = T_KW, o->u.s = d;
        if (streq(d, "true") || streq(d, "false"))
            o->t = T_BOOL, o->u.i = *d == 't';
        else if (streq(d, "null"))
            o->t = T_NULL;
    }
}

/* ---- objects by number ---- */
static void indirect(i32 at, i32 num, Obj *o)
{
    Lex l;
    Obj a, b, c;
    if (at < 0 || at >= filen) return;
    l.p = file + at, l.e = file + filen, l.ar = &objs, l.num = -1, l.gen = 0;
    lex(&l, &a), lex(&l, &b), lex(&l, &c);
    *o = nul;
    if (a.t != T_INT || b.t != T_INT || !is_name(&c, "obj") || (num && a.u.i != num))
        return;
    l.num = num ? num : 0, l.gen = b.u.i;
    lex(&l, o);
    if (o->t == T_DICT) {
        const u8 *p = l.p;
        lex(&l, &c);
        if (is_name(&c, "stream")) {
            Obj *s = ar_alloc(&objs, (o->n * 2 + 1) * sizeof(Obj));
            p = l.p;
            if (p < l.e && *p == 13) p++;
            if (p < l.e && *p == 10) p++;
            memcpy(s + 1, o->u.a, o->n * 2 * sizeof(Obj));
            s->t = b.u.i, s->n = a.u.i, s->u.i = p - file;
            o->t = T_STREAM, o->u.a = s;
        }
    }
}

const Obj *obj_get(i32 num)
{
    static int nest;
    Obj *o;
    if (num <= 0 || num >= nxr || !xr[num].type)
        return &nul;
    if (cache[num])
        return cache[num];
    if (nest > 20)
        return &nul;
    nest++;
    o = ar_alloc(&objs, sizeof *o);
    *o = nul;
    if (xr[num].type == 1)
        indirect(xr[num].off, num, o);
    else {
        int i, k = 0;
        i32 s = xr[num].off;
        for (i = 0; i < 3; i++) {
            if (ostm[i].num == s && ostm[i].d.p) break;
            if (ostm[i].used < ostm[k].used) k = i;
        }
        if (i == 3 && s < nxr && xr[s].type == 1) {
            const Obj *so = obj_get(s);
            i = k;
            if (ostm[i].d.p)
                pool_free(&doc, ostm[i].d.p);
            ostm[i].d.p = NULL;
            ostm[i].num = 0;
            if (so->t == T_STREAM && stream_get(so, &doc, &ostm[i].d))
                ostm[i].num = s;
        }
        if (i < 3 && ostm[i].num == s) {
            const Obj *so = obj_get(s);
            i32 n = inum(dget(so, "N"), 0), first = inum(dget(so, "First"), 0), j;
            Lex l;
            Obj a, b;
            ostm[i].used = ++stamp;
            l.p = ostm[i].d.p, l.e = l.p + ostm[i].d.n, l.ar = &objs, l.num = -1, l.gen = 0;
            for (j = 0; j < n; j++) {
                lex(&l, &a), lex(&l, &b);
                if (a.t != T_INT || b.t != T_INT) break;
                if (a.u.i == num && b.u.i >= 0 && first + b.u.i < ostm[i].d.n) {
                    if (b.u.i < 0 || first < 0 || b.u.i > ostm[i].d.n - first) break;
                    l.p = ostm[i].d.p + first + b.u.i;
                    l.num = 0;
                    lex(&l, o);
                    break;
                }
            }
        }
    }
    nest--;
    if (o->t >= T_KW) *o = nul;
    cache[num] = o;
    return o;
}

const Obj *res(const Obj *o)
{
    int k = 0;
    while (o && o->t == T_REF && k++ < 10)
        o = obj_get(o->u.i);
    return o ? o : &nul;
}
const Obj *dget(const Obj *d, const char *k)
{
    i32 i;
    const Obj *a = d->u.a;
    if (d->t == T_STREAM) a++;
    else if (d->t != T_DICT) return &nul;
    for (i = 0; i < d->n; i++, a += 2)
        if (a->t == T_NAME && streq(a->u.s, k))
            return res(a + 1);
    return &nul;
}
const Obj *dget2(const Obj *d, const char *k, const char *k2)
{
    const Obj *o = dget(d, k);
    return o->t == T_NULL ? dget(d, k2) : o;
}
const Obj *aget(const Obj *a, i32 i) { return a->t == T_ARR && i >= 0 && i < a->n ? res(a->u.a + i) : &nul; }
float num(const Obj *o) { return o->t == T_INT ? (float)o->u.i : o->t == T_REAL ? o->u.f : 0; }
i32 inum(const Obj *o, i32 def) { return o->t == T_INT ? o->u.i : o->t == T_REAL ? (i32)o->u.f : def; }

/* ---- the cross-reference ---- */
static void need(i32 n)
{
    if (n <= nxr)
        return;
    if (n > 1000000)
        fail(PDE_BROKEN);
    n = MAX(n, nxr * 2);
    xr = pool_grow(&doc, xr, nxr * sizeof *xr, n * sizeof *xr);
    memset(xr + nxr, 0, (n - nxr) * sizeof *xr);
    cache = pool_grow(&doc, cache, nxr * sizeof *cache, n * sizeof *cache);
    memset(cache + nxr, 0, (n - nxr) * sizeof *cache);
    nxr = n;
}

static void take_trailer(const Obj *t)
{
    static const char *const keys[] = { "Root", "Encrypt", "ID" };
    Obj *a = trailer.u.a;
    int i;
    i32 k;
    const Obj *b = t->u.a + (t->t == T_STREAM);
    if (!a)
        a = trailer.u.a = ar_alloc(&keep, 6 * sizeof(Obj)), trailer.t = T_DICT, trailer.n = 3, memset(a, 0, 6 * sizeof(Obj));
    for (i = 0; i < 3; i++) {
        a[i * 2].t = T_NAME, a[i * 2].u.s = keys[i];
        for (k = 0; k < t->n; k++)
            if (a[i * 2 + 1].t == T_NULL && is_name(b + k * 2, keys[i]))
                a[i * 2 + 1] = b[k * 2 + 1];
    }
}

static i32 be(const u8 *p, int n) { u32 v = 0; while (n--) v = v << 8 | *p++; return v; }

static int xref_at(i32 at, int lev)
{
    Lex l;
    Obj a, b;
    const Obj *t;
    if (at < 0 || at >= filen || lev > 60)
        return 0;
    l.p = file + at, l.e = file + filen, l.ar = &keep, l.num = 0, l.gen = 0;
    skip(&l);
    if (l.p + 4 < l.e && !memcmp(l.p, "xref", 4)) {
        l.p += 4;
        l.num = -1;
        for (;;) {
            i32 i;
            lex(&l, &a);
            if (is_name(&a, "trailer")) break;
            lex(&l, &b);
            if (a.t != T_INT || b.t != T_INT || a.u.i < 0 || b.u.i < 0) return 0;
            need(a.u.i + b.u.i);
            for (i = a.u.i; i < a.u.i + b.u.i; i++) {
                u32 off = 0;
                i32 g = 0;
                skip(&l);
                while (l.p < l.e && *l.p >= '0' && *l.p <= '9') off = off * 10 + *l.p++ - '0';
                skip(&l);
                while (l.p < l.e && *l.p >= '0' && *l.p <= '9') g = g * 10 + *l.p++ - '0';
                skip(&l);
                if (l.p >= l.e || (*l.p != 'n' && *l.p != 'f')) return 0;
                if (!xr[i].type)
                    xr[i].type = *l.p == 'n' && off ? 1 : 3, xr[i].off = off, xr[i].gen = g;
                l.p++;
            }
        }
        l.num = 0;
        lex(&l, &a);
        if (a.t != T_DICT) return 0;
        t = ar_alloc(&keep, sizeof(Obj));
        *(Obj *)t = a;
        take_trailer(t);
        if (dget(t, "XRefStm")->t == T_INT)
            xref_at(dget(t, "XRefStm")->u.i, lev + 1);
    } else {
        Obj *s = ar_alloc(&keep, sizeof(Obj));
        Data d;
        i32 w[3], i, k = 0, n;
        const Obj *ix;
        const u8 *p;
        indirect(l.p - file, 0, s);
        if (s->t != T_STREAM || !is_name(dget(s, "Type"), "XRef")) return 0;
        t = s;
        s->u.a[0].n = 0;                /* (never encrypted) */
        take_trailer(t);
        if (!stream_get(s, &doc, &d)) return 0;
        for (i = 0; i < 3; i++)
            if ((w[i] = inum(aget(dget(s, "W"), i), 0)) < 0 || w[i] > 8) return 0;
        ix = dget(s, "Index");
        n = w[0] + w[1] + w[2];
        p = d.p;
        do {
            i32 a0 = ix->t == T_ARR ? inum(aget(ix, k), 0) : 0;
            i32 c = ix->t == T_ARR ? inum(aget(ix, k + 1), 0) : inum(dget(s, "Size"), 0);
            if (a0 < 0 || c < 0 || c > 1000000) return 0;
            need(a0 + c);
            for (i = a0; i < a0 + c && n && p + n <= d.p + d.n; i++, p += n) {
                int ty = w[0] ? be(p, w[0]) : 1;
                if (xr[i].type) continue;
                xr[i].type = ty == 1 || ty == 2 ? ty : 3;
                xr[i].off = be(p + w[0], w[1]);
                xr[i].gen = be(p + w[0] + w[1], w[2]);
            }
            k += 2;
        } while (ix->t == T_ARR && k + 1 < ix->n);
        pool_free(&doc, d.p);
    }
    if (dget(t, "Prev")->t == T_INT)
        xref_at(dget(t, "Prev")->u.i, lev + 1);
    return 1;
}

/* each "n g obj" of the file */
static void rebuild(void)
{
    const u8 *p, *e = file + filen;
    i32 i;
    memset(&trailer, 0, sizeof trailer);
    for (i = 0; i < nxr; i++) xr[i].type = 0, cache[i] = NULL;
    for (p = file + 3; p + 3 < e; p++) {
        if (*p == 'o' && p[1] == 'b' && p[2] == 'j' && cls[p[3]] | (p[3] >= '0' && p[3] <= '9') && p[-1] != 'd') {
            const u8 *q = p - 1;
            i32 n = 0, m = 1;
            while (q > file && cls[*q] == 1) q--;
            if (*q < '0' || *q > '9') continue;
            while (q > file && *q >= '0' && *q <= '9') q--;
            if (cls[*q] != 1) continue;
            while (q > file && cls[*q] == 1) q--;
            while (q >= file && *q >= '0' && *q <= '9' && m < 10000000) n += (*q-- - '0') * m, m *= 10;
            if (n <= 0 || n >= 1000000) continue;
            need(n + 1);
            xr[n].type = 1, xr[n].off = q + 1 - file, xr[n].gen = 0;
        } else if (*p == 't' && p + 7 < e && !memcmp(p, "trailer", 7)) {
            Lex l;
            Obj *t = ar_alloc(&keep, sizeof(Obj));
            l.p = p + 7, l.e = e, l.ar = &keep, l.num = 0, l.gen = 0;
            lex(&l, t);
            if (t->t == T_DICT) {
                if (dget(t, "Root")->t != T_NULL || trailer.t == T_NULL) {
                    trailer.u.a = NULL;
                    take_trailer(t);
                }
            }
        }
    }
    /* the numbers inside object streams, and a Root when no trailer has one */
    for (i = 1; i < nxr; i++) {
        const Obj *o, *ty;
        if (xr[i].type != 1) continue;
        o = obj_get(i);
        if (!ISDICT(o)) continue;
        ty = dget(o, "Type");
        if (is_name(ty, "ObjStm")) {
            Data d;
            Lex l;
            Obj a, b;
            i32 j, n = inum(dget(o, "N"), 0);
            if (!stream_get(o, &pg, &d)) continue;
            l.p = d.p, l.e = d.p + d.n, l.ar = &keep, l.num = -1, l.gen = 0;
            for (j = 0; j < n; j++) {
                lex(&l, &a), lex(&l, &b);
                if (a.t != T_INT || a.u.i <= 0) break;
                need(a.u.i + 1);
                if (a.u.i < nxr && xr[a.u.i].type != 1) xr[a.u.i].type = 2, xr[a.u.i].off = i, xr[a.u.i].gen = j;
            }
            pool_free(&pg, d.p);
        } else if (is_name(ty, "XRef"))
            take_trailer(o);
        else if (is_name(ty, "Catalog") && dget(&trailer, "Root")->t == T_NULL) {
            Obj *a;
            if (!trailer.u.a) take_trailer(&(Obj){ T_DICT, 0, { 0 } });
            a = trailer.u.a;
            a[1].t = T_REF, a[1].u.i = i, a[1].n = 0;
        }
    }
}

/* ---- the pages ---- */
static void walk(const Obj *ref, int lev)
{
    const Obj *o = res(ref), *k = dget(o, "Kids");
    i32 i;
    static i32 cap;
    if (!lev) cap = 0;
    if (!ISDICT(o) || lev > 40 || npages > 60000) return;
    if (k->t == T_ARR) {
        for (i = 0; i < k->n; i++)
            walk(k->u.a + i, lev + 1);
        return;
    }
    if (ref->t != T_REF) return;
    if (npages >= cap) {
        pagenum = pool_grow(&doc, pagenum, npages * 4, (npages + 200) * 8);
        cap = (npages + 200) * 2;
    }
    pagenum[npages++] = ref->u.i;
}

/* what a page has of its own or from the nodes over it */
const Obj *inherit(const Obj *page, const char *k)
{
    int i;
    for (i = 0; i < 40 && ISDICT(page); i++) {
        const Obj *o = dget(page, k);
        if (o->t != T_NULL) return o;
        page = dget(page, "Parent");
    }
    return &nul;
}

static int try_open(void)
{
    const u8 *p, *e = file + filen;
    i32 at = 0, i;
    for (p = e - 9; p > file && p > e - 2048; p--)
        if (!memcmp(p, "startxref", 9)) {
            p += 9;
            while (p < e && cls[*p] == 1) p++;
            while (p < e && *p >= '0' && *p <= '9') at = at * 10 + *p++ - '0';
            break;
        }
    if (!at || !xref_at(at, 0))
        return 0;
    for (i = 0; i < nxr; i++)
        if (xr[i].type == 3) xr[i].type = 0;
    return dget(&trailer, "Root")->t == T_DICT && dget(dget(&trailer, "Root"), "Pages")->t == T_DICT;
}

static int lock(void)
{
    const Obj *enc = dget(&trailer, "Encrypt");
    crypted = 0;
    if (enc->t != T_DICT) return 1;
    i32 i;
    if (!crypt_open(enc, dget(&trailer, "ID"))) return 0;
    for (i = 0; i < nxr; i++)           /* (strings read before the key was known) */
        cache[i] = NULL;
    return 1;
}

static long open2(void)
{
    const u8 *p;
    int ok;
    for (p = file; p < file + filen - 5 && p < file + 1100; p++)
        if (!memcmp(p, "%PDF-", 5)) break;
    if (p >= file + filen - 5 || p >= file + 1100) return PDE_NOTPDF;
    filen -= p - file, file = p;
    need(100);
    ok = try_open();
    if (ok) {
        if (!lock()) return PDE_LOCKED;
        {
            const Obj *r = dget(&trailer, "Root");
            i32 i;
            for (i = 0; i < r->n; i++)
                if (is_name(r->u.a + i * 2, "Pages")) walk(r->u.a + i * 2 + 1, 0);
        }
    }
    if (!npages) {
        const Obj *r;
        i32 i;
        crypted = 0;
        rebuild();
        if (!lock()) return PDE_LOCKED;
        r = dget(&trailer, "Root");
        for (i = 0; r->t == T_DICT && i < r->n; i++)
            if (is_name(r->u.a + i * 2, "Pages")) walk(r->u.a + i * 2 + 1, 0);
        if (!npages)                    /* any page there is */
            for (i = 1; i < nxr; i++)
                if (is_name(dget(obj_get(i), "Type"), "Page")) {
                    Obj f;
                    f.t = T_REF, f.n = 0, f.u.i = i;
                    walk(&f, npages ? 1 : 0);
                }
    }
    return npages ? PDE_OK : PDE_BROKEN;
}

long pd_open(const u8 *data, long n)
{
    long r;
    pd_close();
    if (n < 20) return PDE_NOTPDF;
    file = data, filen = n;
    depth = 0;
    jset = 1;
    if (__builtin_setjmp(jb))
        r = jcode;
    else
        r = open2();
    jset = 0;
    pool_empty(&pg);
    if (r) pd_close();
    return r;
}
void pd_close(void)
{
    fonts_close();
    pool_empty(&pg);
    pool_empty(&doc);
    ar_free(&objs), ar_free(&keep);
    xr = NULL, cache = NULL, nxr = 0, pagenum = NULL, npages = 0, crypted = 0;
    memset(ostm, 0, sizeof ostm);
    memset(&trailer, 0, sizeof trailer);
}
long pd_pages(void) { return npages; }

int render_page(const Obj *page, float *box, int rot);

static int page_box(const Obj *page, float b[4])
{
    const Obj *m = inherit(page, "CropBox");
    int i;
    float t;
    if (m->t != T_ARR || m->n < 4) m = inherit(page, "MediaBox");
    if (m->t == T_ARR && m->n >= 4)
        for (i = 0; i < 4; i++) b[i] = num(aget(m, i));
    else
        b[0] = b[1] = 0, b[2] = 612, b[3] = 792;
    if (b[0] > b[2]) t = b[0], b[0] = b[2], b[2] = t;
    if (b[1] > b[3]) t = b[1], b[1] = b[3], b[3] = t;
    if (b[2] - b[0] < 1 || b[3] - b[1] < 1 || b[2] - b[0] > 20000 || b[3] - b[1] > 20000)
        b[0] = b[1] = 0, b[2] = 612, b[3] = 792;
    i = inum(inherit(page, "Rotate"), 0) % 360;
    return (i < 0 ? i + 360 : i) / 90;
}

void pd_size(long page, long *w, long *h)
{
    float b[4] = { 0, 0, 612, 792 };
    int rot = 0;
    jset = 1;
    depth = 0;
    if (page >= 0 && page < npages && !__builtin_setjmp(jb))
        rot = page_box(obj_get(pagenum[page]), b);
    jset = 0;
    *w = (long)((b[2] - b[0]) * 100), *h = (long)((b[3] - b[1]) * 100);
    if (rot & 1) {
        long t = *w;
        *w = *h, *h = t;
    }
}

/* fn(arg), its failure (no memory for a picture) not the page's: what it had is freed */
int guard(void (*fn)(void *), void *arg)
{
    void *keep[5];
    volatile int was = depth, r = 0;
    Blk *volatile mark = pg.first;
    memcpy(keep, jb, sizeof keep);
    if (__builtin_setjmp(jb)) {
        r = jcode, depth = was;
        while (pg.first && pg.first != mark) pool_free(&pg, pg.first + 1);
        func_reset();
    } else
        fn(arg);
    memcpy(jb, keep, sizeof keep);
    if (r == PDE_STOPPED) fail(r);
    return r;
}

long pd_render(long page, const PDCANVAS *c)
{
    volatile long r = PDE_OK;
    if (page < 0 || page >= npages) return PDE_BROKEN;
    if (objs.used > 500000) {
        ar_reset(&objs);
        memset(cache, 0, nxr * sizeof *cache);
        fonts_close();                  /* (they point into it) */
    }
    jset = 1;
    depth = 0;
    missing = 0;
    if (__builtin_setjmp(jb))
        r = jcode;
    else {
        const Obj *o = obj_get(pagenum[page]);
        float b[4];
        int rot = page_box(o, b);
        ras_begin(c);
        render_page(o, b, rot);
    }
    jset = 0;
    page_done();
    pool_empty(&pg);
    return r;
}
long pd_missing(void) { return missing; }
