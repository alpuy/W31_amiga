/* font.c - fonts: TrueType, CFF (Type 1C, CIDFontType0C) and Type 1
   programs' outlines; codes to glyphs and widths; the program's own fonts
   (PDFVIEW.FNT) in place of those a file only names */
#include "core.h"
#include "names.h"

static Font *fonts;
static i32 stampf;
static const char *npool[NNAMES];
static u16 nhash[2048], nnext[NNAMES];

static u32 hash(const char *s) { u32 h = 0; while (*s) h = h * 31 + (u8)*s++; return (h ^ h >> 11) & 2047; }
static void names_init(void)
{
    const char *s = pool;
    int i;
    if (npool[0]) return;
    for (i = 0; i < NNAMES; i++) {
        u32 h = hash(s);
        npool[i] = s;
        nnext[i] = nhash[h], nhash[h] = i + 1;
        while (*s++) ;
    }
}
static int name_idx(const char *n)      /* -1 none */
{
    int i;
    names_init();
    for (i = nhash[hash(n)]; i; i = nnext[i - 1])
        if (streq(npool[i - 1], n)) return i - 1;
    return -1;
}
const char *enc_name(int e, int c)
{
    names_init();
    return encs[e][c & 255] ? npool[encs[e][c & 255] - 1] : NULL;
}
static int hx(const char *s, int n)
{
    int v = 0;
    while (n--) {
        int c = *s++;
        v = v << 4 | (c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 55 : c >= 'a' && c <= 'f' ? c - 87 : 0);
    }
    return v;
}
i32 name_uni(const char *n)
{
    int i, L = 0;
    char b[40];
    if ((i = name_idx(n)) >= 0) return nuni[i];
    while (n[L]) L++;
    if (n[0] == 'u' && n[1] == 'n' && n[2] == 'i' && L >= 7) return hx(n + 3, 4);
    if (n[0] == 'u' && L >= 5 && L <= 7 && n[1] <= 'F') return hx(n + 1, L - 1) & 0xFFFF;
    for (i = 0; i < 39 && n[i] && n[i] != '.'; i++) b[i] = n[i];        /* a.sc: a */
    b[i] = 0;
    if (n[i] == '.' && i && (i = name_idx(b)) >= 0) return nuni[i];
    return 0;
}

static int U8(Font *f, i32 at) { return at >= 0 && at < f->n ? f->d[at] : 0; }
static int U16(Font *f, i32 at) { return at >= 0 && at + 1 < f->n ? f->d[at] << 8 | f->d[at + 1] : 0; }
static int S16(Font *f, i32 at) { return (i16)U16(f, at); }
static u32 U32(Font *f, i32 at) { return (u32)U16(f, at) << 16 | U16(f, at + 2); }

/* ---- TrueType ---- */
static i32 tt_table(Font *f, i32 base, const char *tag, i32 *len)
{
    int n = U16(f, base + 4), i;
    for (i = 0; i < n && base + 28 + i * 16 <= f->n; i++)
        if (!memcmp(f->d + base + 12 + i * 16, tag, 4)) {
            if (len) *len = U32(f, base + 12 + i * 16 + 12);
            return U32(f, base + 12 + i * 16 + 8);
        }
    return 0;
}
static int cff_open(Font *f, i32 at);
static int tt_open(Font *f)
{
    i32 b = 0, head, hhea, L;
    if (f->n < 12) return 0;
    if (!memcmp(f->d, "ttcf", 4)) b = U32(f, 12);
    f->cmap = tt_table(f, b, "cmap", NULL);
    f->hmtx = tt_table(f, b, "hmtx", NULL);
    hhea = tt_table(f, b, "hhea", NULL);
    f->nhm = hhea ? U16(f, hhea + 34) : 0;
    f->maxp = tt_table(f, b, "maxp", NULL);
    f->ng = f->maxp ? U16(f, f->maxp + 4) : 0;
    head = tt_table(f, b, "head", NULL);
    f->em = head ? U16(f, head + 18) : 1000;
    if (f->em < 16) f->em = 1000;
    if ((L = tt_table(f, b, "CFF ", NULL)) != 0) return cff_open(f, L);
    f->loca = tt_table(f, b, "loca", &f->loctop);
    f->glyf = tt_table(f, b, "glyf", &f->glytop);
    if (!f->loca || !f->glyf || !head) return 0;
    f->longloca = U16(f, head + 50);
    f->kind = F_TT;
    return 1;
}
/* a character in a cmap subtable */
static i32 tt_map(Font *f, i32 t, u32 c)
{
    switch (U16(f, t)) {
    case 0: return c < 256 ? U8(f, t + 6 + c) : 0;
    case 6: {
        u32 a = U16(f, t + 6), n = U16(f, t + 8);
        return c >= a && c < a + n ? U16(f, t + 10 + (c - a) * 2) : 0;
    }
    case 4: {
        int n = U16(f, t + 6) / 2, lo = 0, hi = n - 1;
        if (c > 0xFFFF) return 0;
        while (lo < hi) {
            int m = (lo + hi) / 2;
            if (U16(f, t + 14 + m * 2) < c) lo = m + 1; else hi = m;
        }
        if (lo < n) {
            u32 s = U16(f, t + 16 + n * 2 + lo * 2), d = U16(f, t + 16 + n * 4 + lo * 2);
            i32 rp = t + 16 + n * 6 + lo * 2;
            u32 r = U16(f, rp);
            if (c < s || c > (u32)U16(f, t + 14 + lo * 2)) return 0;
            if (!r) return (c + d) & 0xFFFF;
            r = U16(f, rp + r + (c - s) * 2);
            return r ? (r + d) & 0xFFFF : 0;
        }
        return 0;
    }
    case 12: {
        u32 n = U32(f, t + 12), i;
        for (i = 0; i < n && (i32)(t + 28 + i * 12) <= f->n; i++)
            if (c >= U32(f, t + 16 + i * 12) && c <= U32(f, t + 20 + i * 12))
                return U32(f, t + 24 + i * 12) + c - U32(f, t + 16 + i * 12);
    }
    }
    return 0;
}
static i32 tt_cmap(Font *f, int plat, int enc)  /* a subtable; enc -1: any */
{
    int n, i;
    if (!f->cmap) return 0;
    n = U16(f, f->cmap + 2);
    for (i = 0; i < n; i++)
        if (U16(f, f->cmap + 4 + i * 8) == plat && (enc < 0 || U16(f, f->cmap + 6 + i * 8) == enc))
            return f->cmap + U32(f, f->cmap + 8 + i * 8);
    return 0;
}
static i32 tt_unicode(Font *f, u32 c)
{
    i32 t = tt_cmap(f, 3, 1);
    if (!t) t = tt_cmap(f, 3, 10);
    if (!t) t = tt_cmap(f, 0, -1);
    return t ? tt_map(f, t, c) : 0;
}

typedef struct { const i32 *m; i32 ox, oy; Path *p; } Xf;       /* m: 16.16, units to 1/256 dot */
static Pt xf(const Xf *t, i32 x, i32 y)
{
    Pt q;
    q.x = t->ox + (i32)(((i64)x * t->m[0] + (i64)y * t->m[2]) >> 16);
    q.y = t->oy + (i32)(((i64)x * t->m[1] + (i64)y * t->m[3]) >> 16);
    return q;
}
static void tt_glyph(Font *f, i32 g, const Xf *t, int lev)
{
    i32 a, b, at, np, i, k;
    int nc;
    if (g < 0 || g >= f->ng || lev > 6 || t->p->n > 20000) return;
    if (f->longloca) a = U32(f, f->loca + g * 4), b = U32(f, f->loca + g * 4 + 4);
    else a = U16(f, f->loca + g * 2) * 2, b = U16(f, f->loca + g * 2 + 2) * 2;
    if (b <= a || a < 0) return;
    at = f->glyf + a;
    nc = S16(f, at);
    at += 10;
    if (nc >= 0) {
        static u8 *fl;
        static Pt *pt;
        i32 e = at, x = 0, y = 0, s = 0;
        np = nc ? U16(f, at + nc * 2 - 2) + 1 : 0;
        if (!np || np > 20000) return;
        fl = pool_alloc(&pg, np), pt = pool_alloc(&pg, np * sizeof(Pt));
        at += nc * 2;
        at += 2 + U16(f, at);
        for (i = 0; i < np; ) {
            int v = U8(f, at++), r = v & 8 ? U8(f, at++) + 1 : 1;
            while (r-- && i < np) fl[i++] = v;
        }
        for (i = 0; i < np; i++) {
            if (fl[i] & 2) k = U8(f, at++), x += fl[i] & 16 ? k : -k;
            else if (!(fl[i] & 16)) x += S16(f, at), at += 2;
            pt[i].x = x;
        }
        for (i = 0; i < np; i++) {
            if (fl[i] & 4) k = U8(f, at++), y += fl[i] & 32 ? k : -k;
            else if (!(fl[i] & 32)) y += S16(f, at), at += 2;
            pt[i].y = y;
        }
        for (i = 0; i < np; i++) pt[i] = xf(t, pt[i].x, pt[i].y);
        for (i = 0; i < nc; i++) {
            i32 en = U16(f, e + i * 2), n = en - s + 1, j;
            Pt st, c;
            int have = 0;
            if (en >= np || n < 2) { s = en + 1; continue; }
            if (fl[s] & 1) st = pt[s], j = 1;
            else if (fl[en] & 1) st = pt[en], j = 0;
            else st.x = (pt[s].x + pt[en].x) >> 1, st.y = (pt[s].y + pt[en].y) >> 1, j = 0;
            path_move(t->p, st.x, st.y);
            for (; j < n; j++) {
                Pt q = pt[s + j];
                if (fl[s + j] & 1) {
                    if (have) path_quad(t->p, c.x, c.y, q.x, q.y); else path_line(t->p, q.x, q.y);
                    have = 0;
                } else {
                    if (have) path_quad(t->p, c.x, c.y, (c.x + q.x) >> 1, (c.y + q.y) >> 1);
                    c = q, have = 1;
                }
            }
            if (have) path_quad(t->p, c.x, c.y, st.x, st.y);
            s = en + 1;
        }
        pool_free(&pg, fl), pool_free(&pg, pt);
        return;
    }
    for (;;) {                          /* made of others */
        int v = U16(f, at), g2 = U16(f, at + 2), w;
        i32 dx, dy, m[4] = { 16384, 0, 0, 16384 }, n[4];
        Xf u = *t;
        Pt o;
        at += 4;
        if (v & 1) dx = S16(f, at), dy = S16(f, at + 2), at += 4;
        else dx = (signed char)U8(f, at), dy = (signed char)U8(f, at + 1), at += 2;
        if (!(v & 2)) dx = dy = 0;
        if (v & 8) m[0] = m[3] = S16(f, at), at += 2;
        else if (v & 0x40) m[0] = S16(f, at), m[3] = S16(f, at + 2), at += 4;
        else if (v & 0x80) for (w = 0; w < 4; w++) m[w] = S16(f, at), at += 2;
        o = xf(t, dx, dy);
        u.ox = o.x, u.oy = o.y;
        for (w = 0; w < 2; w++) {
            n[w * 2] = (i32)(((i64)m[w * 2] * t->m[0] + (i64)m[w * 2 + 1] * t->m[2]) >> 14);
            n[w * 2 + 1] = (i32)(((i64)m[w * 2] * t->m[1] + (i64)m[w * 2 + 1] * t->m[3]) >> 14);
        }
        u.m = n;
        tt_glyph(f, g2, &u, lev + 1);
        if (!(v & 0x20)) break;
    }
}

/* ---- charstrings: Type 1 and Type 2, numbers 16.16 ---- */
typedef struct {
    Font *f; const Xf *t; int ty, fd;
    i32 st[52]; int n, hints, open, done, first;
    i32 x, y, w;
    i32 ps[32]; int nps, flex, nfx; Pt fx[8];
    i32 trans[32];
    int left;
} Ci;
static Pt cpt(const Ci *c, i32 x, i32 y)
{
    Pt q;
    q.x = c->t->ox + (i32)(((i64)(x >> 4) * c->t->m[0] + (i64)(y >> 4) * c->t->m[2]) >> 28);
    q.y = c->t->oy + (i32)(((i64)(x >> 4) * c->t->m[1] + (i64)(y >> 4) * c->t->m[3]) >> 28);
    return q;
}
static void c_move(Ci *c, i32 dx, i32 dy)
{
    Pt q;
    c->x += dx, c->y += dy;
    if (c->flex) {
        if (c->nfx < 7) c->fx[c->nfx].x = c->x, c->fx[c->nfx++].y = c->y;
        return;
    }
    q = cpt(c, c->x, c->y);
    path_move(c->t->p, q.x, q.y);
    c->open = 1;
}
static void c_line(Ci *c, i32 dx, i32 dy)
{
    Pt q;
    c->x += dx, c->y += dy;
    q = cpt(c, c->x, c->y);
    if (!c->open) path_move(c->t->p, q.x, q.y), c->open = 1;
    else path_line(c->t->p, q.x, q.y);
}
static void c_curve(Ci *c, i32 a, i32 b, i32 d, i32 e, i32 f, i32 g)
{
    Pt p, q, r;
    if (!c->open) c_line(c, 0, 0);
    p = cpt(c, c->x += a, c->y += b);
    q = cpt(c, c->x += d, c->y += e);
    r = cpt(c, c->x += f, c->y += g);
    path_cubic(c->t->p, p.x, p.y, q.x, q.y, r.x, r.y);
}
static i32 fxdiv(i32 a, i32 b) { return b ? (i32)(((i64)a << 16) / b) : 0; }
static void t1_seac(Ci *c, i32 adx, i32 ady, int bch, int ach);

static void cs_run(Ci *c, i32 at, i32 len, int lev)
{
    const u8 *p, *e;
    Font *f = c->f;
    i32 *s = c->st;
    if (lev > 11 || at < 0 || len < 0 || at + len > f->n || c->done) return;
    p = f->d + at, e = p + len;
    while (p < e && !c->done) {
        int v = *p++, i, n = c->n;
        if (--c->left < 0) { c->done = 1; break; }
        if (v >= 32 || v == 28) {
            i32 x;
            if (v == 28 && c->ty == 2) x = (i16)(p[0] << 8 | p[1]) * 65536, p += 2;
            else if (v < 32) continue;
            else if (v < 247) x = (v - 139) * 65536;
            else if (v < 251) x = ((v - 247) * 256 + *p++ + 108) * 65536;
            else if (v < 255) x = (-(v - 251) * 256 - *p++ - 108) * 65536;
            else {
                x = (u32)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3], p += 4;
                if (c->ty == 1) {               /* (a large one is for a div: kept small) */
                    if (x > 32000 || x < -32000) {
                        i32 q;
                        if (p < e && (q = *p) >= 32 && q < 247 && p + 2 < e && p[1] == 12 && p[2] == 12) x = (i32)(((i64)x << 16) / (q - 139 ? q - 139 : 1)), p += 3;
                        else x = 0;
                    } else
                        x *= 65536;
                }
            }
            if (n < 48) s[c->n++] = x;
            continue;
        }
#define CLR c->n = 0
#define T2W(k) if (c->ty == 2 && c->first) { c->first = 0; if (n > (k)) { for (i = 1; i < n; i++) s[i - 1] = s[i]; n--; } }
        switch (v) {
        case 1: case 3: case 18: case 23:
            if (c->ty == 2) c->first = 0, c->hints += n / 2;
            CLR; break;
        case 19: case 20:
            c->first = 0, c->hints += n / 2;
            p += (c->hints + 7) / 8;
            CLR; break;
        case 21: T2W(2) if (n >= 2) c_move(c, s[n - 2], s[n - 1]); CLR; break;
        case 22: T2W(1) if (n >= 1) c_move(c, s[n - 1], 0); CLR; break;
        case 4: T2W(1) if (n >= 1) c_move(c, 0, s[n - 1]); CLR; break;
        case 5: for (i = 0; i + 1 < n; i += 2) c_line(c, s[i], s[i + 1]); CLR; break;
        case 6: case 7:
            for (i = 0; i < n; i++)
                if ((v == 6) ^ (i & 1)) c_line(c, s[i], 0); else c_line(c, 0, s[i]);
            CLR; break;
        case 8: for (i = 0; i + 5 < n; i += 6) c_curve(c, s[i], s[i + 1], s[i + 2], s[i + 3], s[i + 4], s[i + 5]); CLR; break;
        case 24:
            for (i = 0; i + 7 < n; i += 6) c_curve(c, s[i], s[i + 1], s[i + 2], s[i + 3], s[i + 4], s[i + 5]);
            if (i + 1 < n) c_line(c, s[i], s[i + 1]);
            CLR; break;
        case 25:
            for (i = 0; i + 7 < n; i += 2) c_line(c, s[i], s[i + 1]);
            if (i + 5 < n) c_curve(c, s[i], s[i + 1], s[i + 2], s[i + 3], s[i + 4], s[i + 5]);
            CLR; break;
        case 26:
            i = n & 1;
            for (; i + 3 < n; i += 4) c_curve(c, i == 1 ? s[0] : 0, s[i], s[i + 1], s[i + 2], 0, s[i + 3]);
            CLR; break;
        case 27:
            i = n & 1;
            for (; i + 3 < n; i += 4) c_curve(c, s[i], i == 1 ? s[0] : 0, s[i + 1], s[i + 2], s[i + 3], 0);
            CLR; break;
        case 30: case 31: {
            int h = v == 31;
            if (c->ty == 1) {
                if (n >= 4) {
                    if (h) c_curve(c, s[0], 0, s[1], s[2], 0, s[3]); else c_curve(c, 0, s[0], s[1], s[2], s[3], 0);
                }
                CLR; break;
            }
            for (i = 0; i + 3 < n; i += 4, h ^= 1) {
                i32 l = n - i == 5 ? s[i + 4] : 0;
                if (h) c_curve(c, s[i], 0, s[i + 1], s[i + 2], l, s[i + 3]);
                else c_curve(c, 0, s[i], s[i + 1], s[i + 2], s[i + 3], l);
            }
            CLR; break;
        }
        case 9: if (c->ty == 1) c->open = 0; CLR; break;
        case 13: if (n >= 2) c->x = s[0], c->w = s[1]; CLR; break;      /* hsbw */
        case 10: case 29: {
            i32 k, ns, *sb;
            if (n < 1) break;
            k = s[--c->n] >> 16;
            if (v == 29) sb = f->gsubr, ns = f->ngsubr;
            else if (f->fdsubr) sb = f->fdsubr[c->fd], ns = f->nfdsubr[c->fd];
            else sb = f->subr, ns = f->nsubr;
            if (c->ty == 2) k += ns < 1240 ? 107 : ns < 33900 ? 1131 : 32768;
            if (k >= 0 && k < ns && sb) cs_run(c, sb[k * 2], sb[k * 2 + 1], lev + 1);
            break;
        }
        case 11: return;
        case 14:
            T2W(n == 5 ? 4 : 0)
            if (c->ty == 2 && n >= 4) t1_seac(c, s[0], s[1], s[2] >> 16, s[3] >> 16);
            c->done = 1; return;
        case 12:
            v = *p++;
            if (c->ty == 1) {
                if (v == 6 && n >= 5) { t1_seac(c, s[1] - s[0] + c->x, s[2], s[3] >> 16, s[4] >> 16); c->done = 1; return; }
                if (v == 7) { if (n >= 4) c->x = s[0], c->y = s[1], c->w = s[2]; CLR; }
                else if (v == 12 && n >= 2) s[n - 2] = fxdiv(s[n - 2], s[n - 1]), c->n--;
                else if (v == 16 && n >= 2) {   /* callothersubr */
                    int o = s[n - 1] >> 16, k = s[n - 2] >> 16;
                    n -= 2;
                    c->nps = 0;
                    if (o == 1) c->flex = 1, c->nfx = 0;
                    else if (o == 0 && c->flex) {
                        Pt *q = c->fx, a, b, d;
                        c->flex = 0;
                        if (c->nfx == 7) {
                            a = cpt(c, q[1].x, q[1].y), b = cpt(c, q[2].x, q[2].y), d = cpt(c, q[3].x, q[3].y);
                            path_cubic(c->t->p, a.x, a.y, b.x, b.y, d.x, d.y);
                            a = cpt(c, q[4].x, q[4].y), b = cpt(c, q[5].x, q[5].y), d = cpt(c, q[6].x, q[6].y);
                            path_cubic(c->t->p, a.x, a.y, b.x, b.y, d.x, d.y);
                        }
                        c->ps[0] = c->y, c->ps[1] = c->x, c->nps = 2;
                    } else if (o == 3) c->ps[0] = 3 << 16, c->nps = 1;
                    else for (i = 0; i < k && i < 30 && n - 1 - i >= 0; i++) c->ps[c->nps++] = s[n - 1 - i];
                    c->n = MAX(0, n - k);
                } else if (v == 17) { if (n < 48) s[c->n++] = c->nps ? c->ps[--c->nps] : 0; }
                else if (v == 33) { if (n >= 2 && !c->nfx) c->x = s[0], c->y = s[1]; c->nfx = 0; CLR; }
                else CLR;
                break;
            }
            switch (v) {
            case 34: if (n >= 7) c_curve(c, s[0], 0, s[1], s[2], s[3], 0), c_curve(c, s[4], 0, s[5], -s[2], s[6], 0); CLR; break;
            case 35: if (n >= 12) c_curve(c, s[0], s[1], s[2], s[3], s[4], s[5]), c_curve(c, s[6], s[7], s[8], s[9], s[10], s[11]); CLR; break;
            case 36: if (n >= 9) c_curve(c, s[0], s[1], s[2], s[3], s[4], 0), c_curve(c, s[5], 0, s[6], s[7], s[8], -(s[1] + s[3] + s[7])); CLR; break;
            case 37:
                if (n >= 11) {
                    i32 dx = s[0] + s[2] + s[4] + s[6] + s[8], dy = s[1] + s[3] + s[5] + s[7] + s[9];
                    int h = (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy);
                    c_curve(c, s[0], s[1], s[2], s[3], s[4], s[5]);
                    c_curve(c, s[6], s[7], s[8], s[9], h ? s[10] : -dx, h ? -dy : s[10]);
                }
                CLR; break;
            case 9: if (n && s[n - 1] < 0) s[n - 1] = -s[n - 1]; break;
            case 10: if (n > 1) s[n - 2] += s[n - 1], c->n--; break;
            case 11: if (n > 1) s[n - 2] -= s[n - 1], c->n--; break;
            case 12: if (n > 1) s[n - 2] = fxdiv(s[n - 2], s[n - 1]), c->n--; break;
            case 14: if (n) s[n - 1] = -s[n - 1]; break;
            case 18: if (n) c->n--; break;
            case 20: if (n > 1) { i = s[n - 1] >> 16; if (i >= 0 && i < 32) c->trans[i] = s[n - 2]; c->n -= 2; } break;
            case 21: if (n) { i = s[n - 1] >> 16; s[n - 1] = i >= 0 && i < 32 ? c->trans[i] : 0; } break;
            case 22: if (n > 3) { if (s[n - 2] > s[n - 1]) s[n - 4] = s[n - 3]; c->n -= 3; } break;
            case 24: if (n > 1) s[n - 2] = (i32)(((i64)s[n - 2] * s[n - 1]) >> 16), c->n--; break;
            case 27: if (n && n < 48) s[n] = s[n - 1], c->n++; break;
            case 28: if (n > 1) { i32 z = s[n - 1]; s[n - 1] = s[n - 2], s[n - 2] = z; } break;
            default: CLR;
            }
            break;
        default: CLR;
        }
    }
}
static i32 gid_name(Font *f, const char *n)
{
    i32 i;
    if (f->names)
        for (i = 0; i < f->ncs; i++)
            if (f->names[i] && streq(f->names[i], n)) return i;
    return -1;
}
static void ps_glyph(Font *f, i32 g, const Xf *t, int lev)
{
    Ci c;
    if (g < 0 || g >= f->ncs || lev > 1) return;
    memset(&c, 0, sizeof c);
    c.f = f, c.t = t, c.ty = f->kind == F_CFF ? 2 : 1, c.first = 1, c.left = 60000;
    c.fd = f->fdsel ? f->fdsel[g] : 0;
    c.trans[31] = lev;
    cs_run(&c, f->cs[g * 2], f->cs[g * 2 + 1], 0);
}
static void t1_seac(Ci *c, i32 adx, i32 ady, int bch, int ach)
{
    const char *b = enc_name(0, bch), *a = enc_name(0, ach);
    Xf u = *c->t;
    Pt o = cpt(c, adx, ady);
    if (c->trans[31] || !a || !b) return;
    ps_glyph(c->f, gid_name(c->f, b), c->t, 1);
    u.ox = o.x, u.oy = o.y;
    ps_glyph(c->f, gid_name(c->f, a), &u, 1);
}

/* ---- CFF ---- */
/* an INDEX: offset and length of each; where it ends */
static i32 cff_index(Font *f, i32 at, i32 **v, i32 *n)
{
    i32 c = U16(f, at), os = U8(f, at + 2), i, k, base, prev = 0;
    *n = 0, *v = NULL;
    if (!c) return at + 2;
    if (os < 1 || os > 4 || at + 3 + (c + 1) * os > f->n) return f->n;
    *v = pool_alloc(&f->pool, c * 8);
    base = at + 2 + (c + 1) * os;
    for (i = 0; i <= c; i++) {
        i32 o = 0;
        for (k = 0; k < os; k++) o = o << 8 | U8(f, at + 3 + i * os + k);
        if (i) (*v)[i * 2 - 2] = base + prev, (*v)[i * 2 - 1] = o - prev;
        if (o < prev || base + o > f->n) { *n = i ? i - 1 : 0; return f->n; }
        prev = o;
    }
    *n = c;
    return base + prev;
}
/* an operator's numbers in a DICT; how many (0: not there) */
static int cff_dict(Font *f, i32 at, i32 len, int op, float *v, int max)
{
    i32 e = at + len;
    float st[48];
    int n = 0, i;
    while (at < e) {
        int b = U8(f, at++);
        if (b < 22) {
            if (b == 12) b = 1200 + U8(f, at++);
            if (b == op) {
                for (i = 0; i < n && i < max; i++) v[i] = st[i];
                return n ? i : 0;
            }
            n = 0;
            continue;
        }
        if (n >= 48) n = 47;
        if (b == 28) st[n++] = S16(f, at), at += 2;
        else if (b == 29) st[n++] = (i32)U32(f, at), at += 4;
        else if (b == 30) {
            i32 m = 0;
            int neg = 0, dot = 0, ex = 0, en = 0, d = 0, end = 0;
            float r;
            while (!end && at < e) {
                int c = U8(f, at++), k;
                for (k = 4; k >= 0; k -= 4) {
                    int h = c >> k & 15;
                    if (h == 15) { end = 1; break; }
                    if (h < 10) {
                        if (en) ex = ex * 10 + h;
                        else if (m < 100000000) m = m * 10 + h, d += dot;
                        else d -= !dot;
                    } else if (h == 10) dot = 1;
                    else if (h == 11) en = 1;
                    else if (h == 12) en = -1;
                    else if (h == 14) neg = 1;
                }
            }
            r = neg ? -m : m;
            d = (en < 0 ? -ex : ex) - d;
            while (d > 0 && d < 40) r *= 10, d--;
            while (d < 0 && d > -60) r /= 10, d++;
            st[n++] = r;
        } else if (b >= 32 && b <= 246) st[n++] = b - 139;
        else if (b >= 247 && b <= 250) st[n++] = (b - 247) * 256 + U8(f, at++) + 108;
        else if (b >= 251 && b <= 254) st[n++] = -(b - 251) * 256 - U8(f, at++) - 108;
    }
    return 0;
}
static void cff_private(Font *f, i32 base, i32 at, i32 len, i32 **sb, i32 *ns)
{
    float v[2], o;
    *sb = NULL, *ns = 0;
    if (cff_dict(f, at, len, 18, v, 2) == 2) {
        i32 p = base + (i32)v[1];
        if (cff_dict(f, p, (i32)v[0], 19, &o, 1)) cff_index(f, p + (i32)o, sb, ns);
    }
}
static int cff_open(Font *f, i32 at)
{
    i32 *ix, n, *top, nt, *str, nstr, p, i, L;
    float v[6];
    f->kind = F_CFF;
    if (f->n < at + 8) return 0;
    p = cff_index(f, at + U8(f, at + 2), &ix, &n);
    p = cff_index(f, p, &top, &nt);
    if (!nt) return 0;
    p = cff_index(f, p, &str, &nstr);
    cff_index(f, p, &f->gsubr, &f->ngsubr);
    p = top[0], L = top[1];
    if (cff_dict(f, p, L, 1207, v, 6) == 6) for (i = 0; i < 6; i++) f->fm[i] = v[i];
    if (!cff_dict(f, p, L, 17, v, 1)) return 0;
    cff_index(f, at + (i32)v[0], &f->cs, &f->ncs);
    if (!f->ncs) return 0;
    f->iscid = cff_dict(f, p, L, 1230, v, 3) > 0;
    /* charset */
    f->cids = pool_alloc(&f->pool, f->ncs * 2);
    i = cff_dict(f, p, L, 15, v, 1) ? (i32)v[0] : 0;
    if (i > 2) {
        i32 c = at + i, g = 1;
        int ty = U8(f, c++);
        while (g < f->ncs && c < f->n) {
            i32 s = U16(f, c), k = 0;
            c += 2;
            if (ty == 1) k = U8(f, c++);
            else if (ty == 2) k = U16(f, c), c += 2;
            for (; k >= 0 && g < f->ncs; k--) f->cids[g++] = s++;
        }
    } else
        for (i = 0; i < f->ncs; i++) f->cids[i] = i;
    if (f->iscid) {
        i32 *fd, nfd;
        if (cff_dict(f, p, L, 1236, v, 1)) {
            cff_index(f, at + (i32)v[0], &fd, &nfd);
            if (nfd > 0 && nfd <= 256) {
                f->fdsubr = pool_alloc(&f->pool, nfd * sizeof *f->fdsubr), f->nfdsubr = pool_alloc(&f->pool, nfd * 4);
                for (i = 0; i < nfd; i++) cff_private(f, at, fd[i * 2], fd[i * 2 + 1], f->fdsubr + i, f->nfdsubr + i);
                if (cff_dict(f, fd[0], fd[1], 1207, v, 6) == 6 && f->fm[0] == 0.001f && v[0] < .5f)
                    for (i = 0; i < 6; i++) f->fm[i] = v[i];
                f->fdsel = pool_alloc(&f->pool, f->ncs);
                if (cff_dict(f, p, L, 1237, v, 1)) {
                    i32 q = at + (i32)v[0];
                    if (U8(f, q) == 0) for (i = 0; i < f->ncs; i++) f->fdsel[i] = U8(f, q + 1 + i);
                    else if (U8(f, q) == 3) {
                        int r = U16(f, q + 1), k;
                        for (k = 0; k < r; k++)
                            for (i = U16(f, q + 3 + k * 3); i < U16(f, q + 6 + k * 3) && i < f->ncs; i++) f->fdsel[i] = U8(f, q + 5 + k * 3);
                    }
                    for (i = 0; i < f->ncs; i++) if (f->fdsel[i] >= nfd) f->fdsel[i] = 0;
                }
            }
        }
        return 1;
    }
    cff_private(f, at, p, L, &f->subr, &f->nsubr);
    names_init();
    f->names = pool_alloc(&f->pool, f->ncs * sizeof(char *));
    for (i = 0; i < f->ncs; i++) {
        i32 s = f->cids[i];
        if (s < NSTD) f->names[i] = npool[s];
        else if (s - NSTD < nstr) {
            i32 k = s - NSTD, l = str[k * 2 + 1];
            char *t = pool_alloc(&f->pool, l + 1);
            memcpy(t, f->d + str[k * 2], l);
            f->names[i] = t;
        }
    }
    /* its own encoding: kept in gid until the PDF's is known */
    i = cff_dict(f, p, L, 16, v, 1) ? (i32)v[0] : 0;
    if (i > 1) {
        i32 q = at + i, g = 1;
        int ty = U8(f, q++), c = U8(f, q++), k;
        while (c-- > 0) {
            if (!(ty & 127)) f->gid[U8(f, q++)] = g++;
            else {
                int a = U8(f, q++), l = U8(f, q++);
                for (k = 0; k <= l && a + k < 256; k++) f->gid[a + k] = g++;
            }
        }
    } else
        for (i = 0; i < 256; i++) {
            const char *s = enc_name(0, i);
            n = s ? gid_name(f, s) : -1;
            f->gid[i] = n > 0 ? n : 0;
        }
    return 1;
}

/* ---- Type 1: the private part decrypted, then its charstrings ---- */
static void decrypt(u8 *p, i32 n, u16 r)
{
    while (n-- > 0) {
        u8 c = *p;
        *p++ = c ^ r >> 8;
        r = (u16)((u32)(c + r) * 52845 + 22719);
    }
}
static i32 find(const u8 *d, i32 at, i32 n, const char *s)
{
    i32 L = 0;
    while (s[L]) L++;
    for (; at + L <= n; at++)
        if (d[at] == (u8)*s && !memcmp(d + at, s, L)) return at;
    return -1;
}
static i32 t1num(const u8 *d, i32 *at, i32 n)
{
    i32 v = 0;
    while (*at < n && d[*at] <= 32) ++*at;
    while (*at < n && d[*at] >= '0' && d[*at] <= '9') v = v * 10 + d[(*at)++] - '0';
    return v;
}
static int t1_open(Font *f)
{
    u8 *d = (u8 *)f->d;                 /* (its own copy) */
    i32 n = f->n, a, i, k, e, len4 = 4;
    names_init();
    if (n > 6 && d[0] == 128) {         /* a .PFB's segments joined */
        i32 at = 0, o = 0;
        while (at + 6 <= n && d[at] == 128 && d[at + 1] != 3) {
            i32 l = d[at + 2] | d[at + 3] << 8 | d[at + 4] << 16;
            l = MIN(l, n - at - 6);
            memmove(d + o, d + at + 6, l);
            o += l, at += 6 + l;
        }
        f->n = n = o;
    }
    e = find(d, 0, n, "eexec");
    if (e < 0) return 0;
    if ((a = find(d, 0, e, "/FontMatrix")) >= 0) {
        Lex l;
        Obj o;
        Arena ar = { 0 };
        l.p = d + a + 11, l.e = d + e, l.ar = &ar, l.num = -1;
        lex(&l, &o);
        if (o.t == T_ARR && o.n == 6 && num(o.u.a) != 0) for (i = 0; i < 6; i++) f->fm[i] = num(o.u.a + i);
        ar_free(&ar);
    }
    if ((a = find(d, 0, e, "/Encoding")) >= 0 && find(d, a, MIN(a + 40, e), "StandardEncoding") < 0) {
        i32 end = find(d, a, e, "readonly");
        if (end < 0) end = e;
        for (i = a; (i = find(d, i, end, "dup ")) >= 0; ) {
            i += 4;
            k = t1num(d, &i, end);
            while (i < end && d[i] == 32) i++;
            if (i < end && d[i] == '/' && k < 256) {
                i32 s = ++i;
                while (i < end && d[i] > 32) i++;
                f->gid[k] = s;          /* (the name's place; a glyph below) */
                f->w[k] = i - s;
            }
        }
    }
    e += 5;
    while (e < n && (d[e] == 32 || d[e] == 9)) e++;
    if (e < n && d[e] == 13) e++;
    if (e < n && d[e] == 10) e++;
    for (i = 0, k = 1; i < 4 && e + i < n; i++)
        if (!((d[e + i] >= '0' && d[e + i] <= '9') || ((d[e + i] | 32) >= 'a' && (d[e + i] | 32) <= 'f'))) k = 0;
    if (k) {                            /* in hexadecimal */
        i32 o = e;
        int hi = -1;
        for (i = e; i < n; i++) {
            int c = d[i], h = c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 87 : -1;
            if (h < 0) continue;
            if (hi < 0) hi = h; else d[o++] = hi << 4 | h, hi = -1;
        }
        f->n = n = o;
    }
    decrypt(d + e, n - e, 55665);
    e += 4;
    if ((a = find(d, e, n, "/lenIV")) >= 0) a += 6, len4 = t1num(d, &a, n);
    if ((a = find(d, e, n, "/Subrs")) >= 0) {
        i32 cs = find(d, e, n, "/CharStrings");
        i = a + 6;
        f->nsubr = t1num(d, &i, n);
        f->nsubr = MIN(f->nsubr, 8000);
        f->subr = pool_alloc(&f->pool, f->nsubr * 8 + 8);
        for (;;) {
            i32 nx = find(d, i, n, "dup "), l;
            if (nx < 0 || (cs > a && nx > cs) || nx - i > 200) break;
            i = nx + 4;
            k = t1num(d, &i, n), l = t1num(d, &i, n);
            while (i < n && d[i] == 32) i++;
            while (i < n && d[i] > 32) i++;     /* RD */
            i++;
            if (l < 0 || i + l > n) break;
            decrypt(d + i, l, 4330);
            if (k < f->nsubr) f->subr[k * 2] = i + len4, f->subr[k * 2 + 1] = l - len4;
            i += l;
        }
    }
    if ((a = find(d, e, n, "/CharStrings")) < 0) return 0;
    i = a + 12;
    k = t1num(d, &i, n);
    k = MIN(k, 20000);
    f->cs = pool_alloc(&f->pool, k * 8 + 8), f->names = pool_alloc(&f->pool, (k + 1) * sizeof(char *));
    while (f->ncs < k) {
        i32 s, l;
        char *t;
        while (i < n && d[i] != '/') {
            if (d[i] == 'e' && i + 3 < n && !memcmp(d + i, "end", 3) && f->ncs) goto done;
            i++;
        }
        if (i >= n) break;
        s = ++i;
        while (i < n && d[i] > 32) i++;
        t = pool_alloc(&f->pool, i - s + 1);
        memcpy(t, d + s, i - s);
        l = t1num(d, &i, n);
        while (i < n && d[i] == 32) i++;
        while (i < n && d[i] > 32) i++;
        i++;
        if (l < 0 || i + l > n) break;
        decrypt(d + i, l, 4330);
        f->names[f->ncs] = t;
        f->cs[f->ncs * 2] = i + len4, f->cs[f->ncs * 2 + 1] = l - len4, f->ncs++;
        i += l;
    }
done:
    for (i = 0; i < 256; i++) {
        const char *s = enc_name(0, i);
        if (f->gid[i]) {
            char b[64];
            i32 l = MIN(f->w[i], 63);
            memcpy(b, d + f->gid[i], l), b[l] = 0;
            a = gid_name(f, b);
        } else
            a = find(d, 0, e, "StandardEncoding") >= 0 && s ? gid_name(f, s) : -1;
        f->gid[i] = a >= 0 ? a : 0xFFFF;
        f->w[i] = 0;
    }
    f->kind = F_T1;
    return f->ncs > 0;
}

void glyph_path(Font *f, i32 g, const i32 m[4], i32 ox, i32 oy, Path *p)
{
    Xf t;
    t.m = m, t.ox = ox, t.oy = oy, t.p = p;
    if (f->kind == F_TT) tt_glyph(f, g, &t, 0);
    else if (f->kind == F_CFF || f->kind == F_T1) ps_glyph(f, g, &t, 0);
}

/* ---- a PDF's font ---- */
static int has(const char *s, const char *w)    /* w (small letters) anywhere in s */
{
    for (; *s; s++) {
        int i = 0;
        while (w[i] && (s[i] | 32) == w[i]) i++;
        if (!w[i]) return 1;
    }
    return 0;
}
/* one of ours for a name and flags */
static void own_font(Font *f, const char *n, i32 flags, int multi)
{
    int fam, b = has(n, "bold") || has(n, "black") || has(n, "heavy") || has(n, "demi") || flags & 1 << 18, i;
    long L;
    int it = has(n, "ital") || has(n, "obli") || flags & 64;
    if (has(n, "symbol") && !multi) fam = 12, b = it = 0;
    else if (has(n, "dingbat") || has(n, "wingd")) fam = 13, b = it = 0;
    else if (has(n, "cour") || has(n, "mono") || has(n, "consol") || flags & 1) fam = 8;
    else if (has(n, "helv") || has(n, "arial") || has(n, "sans") || has(n, "verdana") || has(n, "calibri") || has(n, "tahoma")) fam = 0;
    else if (has(n, "times") || has(n, "serif") || has(n, "roman") || has(n, "georgia") || has(n, "garamond") || has(n, "book") || flags & 2) fam = 4;
    else fam = 0;
    i = fam > 11 ? 12 : fam + (b ? 1 : 0) + (it ? 2 : 0);
    f->d = px_font(i, &L);
    f->n = f->d ? L : 0;
    f->embold = fam;                    /* (which it is: font_get asks) */
    if (!f->d || !tt_open(f)) f->kind = F_NONE;
}

/* a CMap: ranges of codes. uni: ToUnicode, its values are strings */
Arena cmar;
static void cmap_read(Font *f, const u8 *s, i32 n, struct Range **out, i32 *nout, int uni)
{
    Lex l;
    Obj o, st[3];
    int k = 0, mode = 0;
    i32 cap = 0, c = 0;
    struct Range *r = NULL;
    l.p = s, l.e = s + n, l.ar = &cmar, l.num = -1, l.gen = 0;
    for (;;) {
        if (cmar.used > 60000) ar_reset(&cmar), k = 0;
        lex(&l, &o);
        if (o.t == T_END) break;
        if (o.t == T_KW) {
            mode = is_name(&o, "beginbfchar") || is_name(&o, "begincidchar") ? 1 : is_name(&o, "beginbfrange") || is_name(&o, "begincidrange") ? 2 : 0;
            k = 0;
            continue;
        }
        if (!mode) continue;
        st[k++] = o;
        if (k == mode + 1) {
            struct Range q;
            i32 i;
            k = 0;
            if (st[0].t != T_STR) continue;
#define SV(o, m) ({ u32 v_ = 0; i32 i_; for (i_ = 0; i_ < (o).n && i_ < (m); i_++) v_ = v_ << 8 | (u8)(o).u.s[i_]; v_; })
            q.len = st[0].n, q.lo = SV(st[0], 4), q.hi = mode == 2 && st[1].t == T_STR ? SV(st[1], 4) : q.lo;
            o = st[mode];
            for (i = 0; ; i++) {
                if (c >= cap) {
                    r = pool_grow(&f->pool, r, c * sizeof *r, (cap + 200) * 2 * sizeof *r);
                    cap = (cap + 200) * 2;
                }
                if (o.t == T_ARR) {
                    if (i >= o.n || q.lo + i > q.hi) break;
                    r[c].lo = r[c].hi = q.lo + i, r[c].len = q.len;
                    r[c++].to = o.u.a[i].t == T_STR ? SV(o.u.a[i], 2) : 0;
                } else {
                    r[c] = q;
                    r[c++].to = o.t == T_STR ? SV(o, 2) : o.t == T_INT ? o.u.i : 0;
                    break;
                }
            }
        }
    }
    ar_free(&cmar);
    (void)uni;
    *out = r, *nout = c;
}
static i32 range_of(const struct Range *r, i32 n, u32 c, int len)
{
    for (; n > 0; n--, r++)
        if (c >= r->lo && c <= r->hi && (!len || r->len == len)) return r->to + (c - r->lo);
    return -1;
}

static void widths0(Font *f, const Obj *w)
{
    i32 i, n = 0;
    if (w->t != T_ARR) return;
    f->wr = pool_alloc(&f->pool, 16);
    for (i = 0; i < w->n; ) {
        i32 a = inum(aget(w, i), 0), k;
        const Obj *b = aget(w, i + 1);
        i32 m = b->t == T_ARR ? b->n : 1;
        f->wr = pool_grow(&f->pool, f->wr, n * sizeof *f->wr, (n + m) * sizeof *f->wr);
        if (b->t == T_ARR) {
            for (k = 0; k < m; k++) {
                i32 v = inum(aget(b, k), 0);
                if (n && f->wr[n - 1].w == v && f->wr[n - 1].hi == a + k - 1) f->wr[n - 1].hi++;
                else f->wr[n].lo = f->wr[n].hi = a + k, f->wr[n++].w = v;
            }
            i += 2;
        } else
            f->wr[n].lo = a, f->wr[n].hi = inum(b, 0), f->wr[n++].w = inum(aget(w, i + 2), 0), i += 3;
    }
    f->nwr = n;
}

static int program(Font *f, const Obj *fd)
{
    static const char *const keys[] = { "FontFile2", "FontFile3", "FontFile" };
    Data d;
    int i;
    for (i = 0; i < 3; i++) {
        const Obj *o = dget(fd, keys[i]);
        if (o->t != T_STREAM || !stream_get(o, &f->pool, &d) || d.n < 8) continue;
        f->d = d.p, f->n = d.n;
        if (d.p[0] == 1 && d.p[1] == 0 && d.p[2] && cff_open(f, 0)) return 1;
        if ((d.p[0] == '%' && d.p[1] == '!') || d.p[0] == 128) return t1_open(f);
        if (tt_open(f)) return 1;
        if (i == 2 && t1_open(f)) return 1;
    }
    f->kind = F_NONE;
    return 0;
}

static void font_load(Font *f, const Obj *o)
{
    const Obj *sub = dget(o, "Subtype"), *enc = dget(o, "Encoding"), *fd = dget(o, "FontDescriptor"), *w = dget(o, "Widths");
    const Obj *base = dget(o, "BaseFont");
    const char *bn = base->t == T_NAME ? base->u.s : "";
    i32 flags = inum(dget(fd, "Flags"), 0), i;
    const char *diff[256];
    int e = -1, emb;
    f->em = 1000;
    f->fm[0] = f->fm[3] = 0.001f;
    memset(diff, 0, sizeof diff);
    if (is_name(sub, "Type0")) {
        const Obj *d = aget(dget(o, "DescendantFonts"), 0), *cg;
        Data dt;
        f->multi = 1;
        fd = dget(d, "FontDescriptor");
        flags = inum(dget(fd, "Flags"), 0);
        f->dw = inum(dget(d, "DW"), 1000);
        widths0(f, dget(d, "W"));
        if (enc->t == T_STREAM && stream_get(enc, &f->pool, &dt)) {
            cmap_read(f, dt.p, dt.n, &f->cm, &f->ncm, 0);
            pool_free(&f->pool, dt.p);
        }
        if (!program(f, fd)) {
            const Obj *tu = dget(o, "ToUnicode");
            own_font(f, bn, flags, 1);
            f->embold = 0;
            if (tu->t == T_STREAM && stream_get(tu, &f->pool, &dt)) {
                cmap_read(f, dt.p, dt.n, &f->tu, &f->ntu, 1);
                pool_free(&f->pool, dt.p);
            }
            f->iscid = -1;
        } else {
            cg = dget(d, "CIDToGIDMap");
            if (cg->t == T_STREAM && stream_get(cg, &f->pool, &dt)) f->c2g = dt.p, f->nc2g = dt.n / 2;
        }
        return;
    }
    if (is_name(sub, "Type3")) {
        const Obj *m = dget(o, "FontMatrix");
        f->kind = F_T3, f->t3 = o;
        if (m->t == T_ARR) for (i = 0; i < 6; i++) f->fm[i] = num(aget(m, i));
    }
    emb = f->kind != F_T3 && program(f, fd);
    if (!emb && f->kind != F_T3) own_font(f, bn, flags, 0);
    /* the encoding's names */
    if (enc->t == T_DICT) {
        const Obj *b = dget(enc, "BaseEncoding"), *df = dget(enc, "Differences");
        i32 c = 0;
        if (b->t == T_NAME) enc = b;
        for (i = 0; i < df->n && df->t == T_ARR; i++) {
            const Obj *q = aget(df, i);
            if (q->t == T_NAME) { if (c >= 0 && c < 256) diff[c++] = q->u.s; }
            else c = inum(q, 0);
        }
    }
    if (is_name(enc, "WinAnsiEncoding")) e = 1;
    else if (is_name(enc, "MacRomanEncoding")) e = 2;
    else if (is_name(enc, "StandardEncoding")) e = 0;
    if (!emb && f->kind != F_T3) {
        int fam = f->embold;
        f->embold = 0;
        if (e < 0) e = fam == 12 ? 3 : fam == 13 ? 4 : 0;
    }
    for (i = 0; i < 256; i++) {
        const char *nm = diff[i] ? diff[i] : e >= 0 ? enc_name(e, i) : NULL;
        i32 g = -1;
        if (f->kind == F_TT) {
            int sym = emb && (flags & 4) && !(flags & 32);
            i32 t30 = tt_cmap(f, 3, 0), t10 = tt_cmap(f, 1, 0);
            g = 0;
            if (nm && (!sym || diff[i])) {
                i32 u = name_uni(nm);
                if (u) g = tt_unicode(f, u);
                if (!g && u == 0x2126) g = tt_unicode(f, 0x3A9);
                if (!g && t10) {
                    int k;
                    for (k = 0; k < 256 && !g; k++) {
                        const char *mn = enc_name(2, k);
                        if (mn && streq(mn, nm)) g = tt_map(f, t10, k);
                    }
                }
                if (!g && nm[0] == 'g' && nm[1] >= '0' && nm[1] <= '9') {
                    const char *q = nm + 1;
                    for (g = 0; *q >= '0' && *q <= '9'; q++) g = g * 10 + *q - '0';
                }
            }
            if (!g && t30) {
                g = tt_map(f, t30, 0xF000 + i);
                if (!g) g = tt_map(f, t30, i);
            }
            if (!g && t10) g = tt_map(f, t10, i);
            if (!g && sym) g = tt_unicode(f, i);
            if (!g && emb && !f->cmap) g = i;
        } else if (f->kind == F_CFF || f->kind == F_T1) {
            if (nm) g = gid_name(f, nm);
            if (g < 0 && nm && f->names) {      /* (another name of the character) */
                i32 u = name_uni(nm), k;
                for (k = 0; u && k < f->ncs && g < 0; k++)
                    if (f->names[k] && name_uni(f->names[k]) == u) g = k;
            }
            if (g < 0 && !diff[i] && (e < 0 || !nm)) g = f->gid[i];
        } else if (f->kind == F_T3)
            g = i;
        f->gid[i] = g < 0 ? 0xFFFF : g;
    }
    {
        i32 a = inum(dget(o, "FirstChar"), 0), mw = inum(dget(fd, "MissingWidth"), 0);
        for (i = 0; i < 256; i++) {
            if (w->t == T_ARR && i >= a && i - a < w->n) {
                float x = num(aget(w, i - a));
                if (f->kind == F_T3) x *= f->fm[0] * 1000;
                f->w[i] = x < 0 ? 0 : (i32)(x + .5f);
            } else if (w->t != T_ARR && f->hmtx && f->nhm) {
                i32 g = MIN(f->gid[i], f->nhm - 1);
                f->w[i] = f->gid[i] == 0xFFFF ? 0 : U16(f, f->hmtx + g * 4) * 1000 / f->em;
            } else
                f->w[i] = mw;
        }
    }
    if (f->kind == F_T3) {              /* the glyphs' procedures, by code */
        for (i = 0; i < 256; i++) f->gid[i] = diff[i] ? i : 0xFFFF;
        f->names = pool_alloc(&f->pool, 256 * sizeof(char *));
        for (i = 0; i < 256; i++) f->names[i] = diff[i];
    }
}

Font *font_get(const Obj *o, i32 key)
{
    Font *f, *old = NULL;
    int n = 0;
    for (f = fonts; f; f = f->next, n++) {
        if (f->key == key && key) {
            f->used = ++stampf;
            return f;
        }
        if (!old || f->used < old->used) old = f;
    }
    if (n >= 24 && old->used < stampf - 6) {
        Font **q = &fonts;
        while (*q != old) q = &(*q)->next;
        *q = old->next;
        pool_empty(&old->pool);
        old->key = -1;                  /* (its glyphs in the cache are no one's) */
        f = old;
        memset(f, 0, sizeof *f);
    } else {
        f = px_alloc(sizeof *f);
        if (!f) fail(PDE_MEMORY);
        memset(f, 0, sizeof *f);
    }
    f->next = fonts, fonts = f;
    f->key = -2;
    font_load(f, o);
    f->key = key;
    f->used = ++stampf;
    return f;
}
void fonts_close(void)
{
    while (fonts) {
        Font *f = fonts;
        fonts = f->next;
        pool_empty(&f->pool);
        px_free(f);
    }
}

i32 font_code(Font *f, const u8 **sp, const u8 *e, i32 *gid, i32 *w)
{
    const u8 *s = *sp;
    i32 c, cid, i;
    int len = 2;
    if (!f->multi) {
        c = *s;
        *sp = s + 1;
        *gid = f->gid[c] == 0xFFFF ? -1 : f->gid[c];
        *w = f->w[c];
        return c;
    }
    if (f->ncm) {
        cid = -1;
        for (len = 1; len <= 4 && s + len <= e; len++) {
            u32 v = 0;
            for (i = 0; i < len; i++) v = v << 8 | s[i];
            if ((cid = range_of(f->cm, f->ncm, v, len)) >= 0) break;
        }
        if (cid < 0) cid = 0, len = f->cm[0].len ? f->cm[0].len : 2;
    } else
        cid = s + 1 < e ? s[0] << 8 | s[1] : s[0];
    c = 0;
    for (i = 0; i < len && s < e; i++) c = c << 8 | *s++;
    *sp = s;
    *w = f->dw;
    for (i = 0; i < f->nwr; i++)
        if (cid >= f->wr[i].lo && cid <= f->wr[i].hi) { *w = f->wr[i].w; break; }
    *gid = cid;
    if (f->iscid < 0) {
        i32 u = range_of(f->tu, f->ntu, c, 0);
        *gid = f->kind == F_TT && u > 0 ? tt_unicode(f, u) : -1;
        if (*gid == 0) *gid = -1;
    } else if (f->c2g)
        *gid = cid < f->nc2g ? f->c2g[cid * 2] << 8 | f->c2g[cid * 2 + 1] : 0;
    else if (f->kind == F_CFF && f->iscid) {
        if (cid >= f->ncs || f->cids[cid] != cid) {
            for (i = 0; i < f->ncs && f->cids[i] != cid; i++) ;
            *gid = i < f->ncs ? i : 0;
        }
    }
    return c;
}
