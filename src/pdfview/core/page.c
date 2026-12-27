/* page.c - a page's drawing: its operators, the graphics state, colours,
   functions, strokes, text, patterns and gradients */
#include "core.h"

struct Gs {
    float m[6];
    Clip clip;
    int ownmask;
    CS *fcs, *scs;
    u8 frgb[3], srgb[3];
    const Obj *fpat, *spat;
    float fa, sa;
    float lw, miter;
    int cap, join;
    float dash[8], dphase; int ndash;
    /* text */
    float tc, tw, tz, tl, ts, fs;
    int tr;
    Font *font;
};
static Gs *gs, *gstack;
static int ngs;
static Arena ops;
static Path path, tpath, stroke_;
static float tm[6], tlm[6];
static Paint fpaint, spaint;
static float curx, cury, sx0, sy0;
static int level;
static float base_m[6];                 /* the page's or the form's own space: patterns' */
static Path textclip;
int missing, cs_level;
const Obj *inherit(const Obj *page, const char *k);

/* ---- small mathematics ---- */
static float fabsf_(float v) { return v < 0 ? -v : v; }
static float sqrtf_(float v)
{
    union { float f; u32 i; } u;
    float r;
    if (v <= 0) return 0;
    u.f = v;
    u.i = (u.i >> 1) + 0x1FBD1DF5;
    r = u.f;
    r = (r + v / r) * .5f, r = (r + v / r) * .5f;
    return (r + v / r) * .5f;
}
static float sinf_(float x)
{
    float s;
    while (x > 3.14159265f) x -= 6.2831853f;
    while (x < -3.14159265f) x += 6.2831853f;
    if (x > 1.5707963f) x = 3.14159265f - x;
    if (x < -1.5707963f) x = -3.14159265f - x;
    s = x * x;
    return x * (1 - s / 6 * (1 - s / 20 * (1 - s / 42 * (1 - s / 72))));
}
static float log2_(float v)
{
    union { float f; u32 i; } u;
    float m, r;
    int e;
    if (v <= 0) return -100;
    u.f = v;
    e = (u.i >> 23) - 127;
    u.i = (u.i & 0x7FFFFF) | 0x3F800000;
    m = (u.f - 1) / (u.f + 1), r = m * m;
    return e + 2.885390f * m * (1 + r * (1 / 3.f + r * (.2f + r * (1 / 7.f + r / 9))));
}
static float pow_(float b, float e)
{
    union { float f; u32 i; } u;
    float x, r;
    int k;
    if (e == 1) return b;
    if (b <= 0) return e == 0 ? 1 : 0;
    x = log2_(b) * e;
    if (x < -60) return 0;
    if (x > 60) x = 60;
    k = (int)x;
    if (x < k) k--;
    r = (x - k) * .6931472f;
    u.i = (u32)(k + 127) << 23;
    return u.f * (1 + r * (1 + r / 2 * (1 + r / 3 * (1 + r / 4 * (1 + r / 5)))));
}
static void mul(float d[6], const float a[6], const float b[6])         /* a, then b */
{
    float r[6];
    r[0] = a[0] * b[0] + a[1] * b[2], r[1] = a[0] * b[1] + a[1] * b[3];
    r[2] = a[2] * b[0] + a[3] * b[2], r[3] = a[2] * b[1] + a[3] * b[3];
    r[4] = a[4] * b[0] + a[5] * b[2] + b[4], r[5] = a[4] * b[1] + a[5] * b[3] + b[5];
    memcpy(d, r, sizeof r);
}
static int invert(float d[6], const float m[6])
{
    float k = m[0] * m[3] - m[1] * m[2];
    if (k == 0) return 0;
    d[0] = m[3] / k, d[1] = -m[1] / k, d[2] = -m[2] / k, d[3] = m[0] / k;
    d[4] = -(m[4] * d[0] + m[5] * d[2]), d[5] = -(m[4] * d[1] + m[5] * d[3]);
    return 1;
}
static i32 fx(float v) { v *= 256; return v > 6e7f ? 60000000 : v < -6e7f ? -60000000 : (i32)(v < 0 ? v - .5f : v + .5f); }
static Pt at(float x, float y)
{
    Pt p;
    p.x = fx(x * gs->m[0] + y * gs->m[2] + gs->m[4]);
    p.y = fx(x * gs->m[1] + y * gs->m[3] + gs->m[5]);
    return p;
}

/* ---- functions ---- */
static int ps_run(const u8 **p, const u8 *e, float *s, int n, int run);
static const Obj *fwas;                 /* the last samples used */
static Data fdt;
void sink_reset(void);
void func_reset(void) { fwas = NULL, fdt.p = NULL, cs_level = 0, sink_reset(); }
static int func(const Obj *f, const float *in, int nin, float *out)     /* how many */
{
    const Obj *d = dget(f, "Domain"), *r = dget(f, "Range");
    float x = nin ? in[0] : 0, lo = num(aget(d, 0)), hi = num(aget(d, 1));
    int i, n = 1;
    if (f->t == T_ARR) {
        for (i = 0; i < f->n && i < 32; i++) func(aget(f, i), in, nin, out + i);
        return i;
    }
    if (x < lo) x = lo;
    if (x > hi) x = hi;
    switch (inum(dget(f, "FunctionType"), -1)) {
    case 2: {
        const Obj *a = dget(f, "C0"), *b = dget(f, "C1");
        float t = pow_(x, num(dget(f, "N")));
        n = a->t == T_ARR ? a->n : b->t == T_ARR ? b->n : 1;
        for (i = 0; i < n && i < 32; i++) {
            float p = a->t == T_ARR ? num(aget(a, i)) : 0, q = b->t == T_ARR ? num(aget(b, i)) : 1;
            out[i] = p + t * (q - p);
        }
        break;
    }
    case 3: {
        const Obj *b = dget(f, "Bounds"), *c = dget(f, "Encode"), *fs = dget(f, "Functions");
        float p, q, u, v;
        if (cs_level > 6) return 1;
        for (i = 0; i < b->n && x >= num(aget(b, i)); i++) ;
        p = i ? num(aget(b, i - 1)) : lo, q = i < b->n ? num(aget(b, i)) : hi;
        u = num(aget(c, i * 2)), v = num(aget(c, i * 2 + 1));
        x = q > p ? u + (x - p) * (v - u) / (q - p) : u;
        cs_level++;
        n = func(aget(fs, i), &x, 1, out);
        cs_level--;
        break;
    }
    case 0: {                           /* samples: the first input only between two, others nearest */
        const Obj *sz = dget(f, "Size"), *en = dget(f, "Encode"), *de = dget(f, "Decode");
        i32 bps = inum(dget(f, "BitsPerSample"), 8), idx = 0, st = 1, k, s0 = 1;
        float fr = 0;
        n = r->n / 2;
        if (fwas != f || !fdt.p) {
            if (!stream_get(f, &pg, &fdt)) return 1;
            fwas = f;
        }
        for (i = 0; i < nin && i < sz->n; i++) {
            float a = num(aget(d, i * 2)), b = num(aget(d, i * 2 + 1)), v = in[i];
            i32 S = inum(aget(sz, i), 1), at;
            float e0 = en->t == T_ARR ? num(aget(en, i * 2)) : 0, e1 = en->t == T_ARR ? num(aget(en, i * 2 + 1)) : S - 1;
            v = v < a ? a : v > b ? b : v;
            v = b > a ? e0 + (v - a) * (e1 - e0) / (b - a) : e0;
            if (v < 0) v = 0;
            if (v > S - 1) v = S - 1;
            at = (i32)v;
            if (!i) { fr = v - at; if (at >= S - 1) fr = 0; s0 = st; }
            else if (v - at > .5f) at++;
            idx += at * st, st *= S;
        }
        for (i = 0; i < n && i < 32; i++) {
            float v[2], a = de->t == T_ARR ? num(aget(de, i * 2)) : num(aget(r, i * 2)), b = de->t == T_ARR ? num(aget(de, i * 2 + 1)) : num(aget(r, i * 2 + 1));
            for (k = 0; k < (fr > 0 ? 2 : 1); k++) {
                i32 bit = ((idx + k * s0) * n + i) * bps;
                u32 w = 0;
                int q;
                for (q = 0; q < 5; q++) if ((bit >> 3) + q < fdt.n && q < 4) w |= (u32)fdt.p[(bit >> 3) + q] << (24 - q * 8);
                w = w << (bit & 7) >> (32 - bps);
                v[k] = (float)w / (float)(bps == 32 ? 0xFFFFFFFF : (1UL << bps) - 1);
            }
            out[i] = a + (fr > 0 ? v[0] + (v[1] - v[0]) * fr : v[0]) * (b - a);
        }
        break;
    }
    case 4: {
        Data dt;
        float st[64];
        const u8 *p;
        n = r->n / 2;
        if (!stream_get(f, &pg, &dt)) return 1;
        for (i = 0; i < nin && i < 32; i++) st[i] = in[i];
        for (p = dt.p; p < dt.p + dt.n && *p != '{'; p++) ;
        p++;
        i = ps_run(&p, dt.p + dt.n, st, nin, 1);
        pool_free(&pg, dt.p);
        for (nin = 0; nin < n; nin++) out[nin] = i - n + nin >= 0 ? st[i - n + nin] : 0;
        break;
    }
    default:
        out[0] = x;
    }
    if (r->t == T_ARR)
        for (i = 0; i < n && i * 2 + 1 < r->n; i++) {
            float a = num(aget(r, i * 2)), b = num(aget(r, i * 2 + 1));
            out[i] = out[i] < a ? a : out[i] > b ? b : out[i];
        }
    return n;
}
/* a calculator function's { }: the stack's new height */
static int ps_run(const u8 **pp, const u8 *e, float *s, int n, int run)
{
    static const char *const w[] = { "add", "sub", "mul", "div", "exch", "dup", "pop", "copy", "index", "roll", "neg", "abs", "sqrt", "sin", "cos",
        "exp", "ln", "log", "cvi", "cvr", "eq", "ne", "gt", "ge", "lt", "le", "and", "or", "xor", "not", "truncate", "round", "floor", "ceiling",
        "true", "false", "idiv", "mod", "atan", 0 };
    const u8 *b1 = 0, *b2 = 0;
    Lex l;
    l.e = e, l.ar = &ops, l.num = -1;
    for (l.p = *pp; ; ) {
        Obj o;
        int k, i;
        lex(&l, &o);
        if (o.t == T_END || is_name(&o, "}")) break;
        if (is_name(&o, "{")) {
            b1 = b2, b2 = l.p;
            ps_run(&l.p, e, s, n, 0);
            continue;
        }
        if (!run) continue;
        if (n > 60) n = 60;
        if (o.t == T_INT || o.t == T_REAL) { s[n++] = num(&o); continue; }
        if (o.t == T_BOOL) { s[n++] = o.u.i; continue; }
        if (o.t != T_KW) continue;
        if (is_name(&o, "if")) { const u8 *q = b2; if (n && s[--n] != 0) n = ps_run(&q, e, s, n, 1); continue; }
        if (is_name(&o, "ifelse")) { const u8 *q; if (n) { q = s[--n] != 0 ? b1 : b2; n = ps_run(&q, e, s, n, 1); } continue; }
        for (k = 0; w[k] && !streq(o.u.s, w[k]); k++) ;
        if (k == 5) { if (n) s[n] = s[n - 1], n++; continue; }
        if (k == 6) { if (n) n--; continue; }
        if (k == 7) { i = n ? (int)s[--n] : 0; if (i > 0 && i <= n && n + i < 60) { int j; for (j = 0; j < i; j++) s[n + j] = s[n - i + j]; n += i; } continue; }
        if (k == 8) { i = n ? (int)s[n - 1] : 0; if (i >= 0 && n - 2 - i >= 0) s[n - 1] = s[n - 2 - i]; continue; }
        if (k == 9) {
            int j, c;
            if (n < 2) continue;
            j = (int)s[n - 1], c = (int)s[n - 2], n -= 2;
            if (c < 1 || c > n) continue;
            j %= c;
            if (j < 0) j += c;
            while (j--) { float t = s[n - 1]; for (i = n - 1; i > n - c; i--) s[i] = s[i - 1]; s[n - c] = t; }
            continue;
        }
        if (k == 34 || k == 35) { s[n++] = k == 34; continue; }
        if ((k >= 10 && k <= 14) || (k >= 16 && k <= 19) || (k >= 29 && k <= 33)) {
            float v;
            if (!n) continue;
            v = s[n - 1];
            switch (k) {
            case 10: v = -v; break; case 11: v = fabsf_(v); break; case 12: v = sqrtf_(v); break;
            case 13: v = sinf_(v * .01745329f); break; case 14: v = sinf_((v + 90) * .01745329f); break;
            case 16: v = log2_(v) * .6931472f; break; case 17: v = log2_(v) * .30103f; break;
            case 18: case 30: v = (i32)v; break; case 29: v = v == 0; break;
            case 31: v = (i32)(v < 0 ? v - .5f : v + .5f); break;
            case 32: { i32 t = (i32)v; v = t > v ? t - 1 : t; break; } case 33: { i32 t = (i32)v; v = t < v ? t + 1 : t; break; }
            }
            s[n - 1] = v;
            continue;
        }
        if (n < 2 || !w[k]) continue;
        {
            float a = s[n - 2], b = s[n - 1];
            n--;
            switch (k) {
            case 0: a += b; break; case 1: a -= b; break; case 2: a *= b; break; case 3: a = b != 0 ? a / b : 0; break;
            case 4: s[n] = a, a = b, n++; s[n - 2] = b; continue;
            case 15: a = pow_(a, b); break;
            case 20: a = a == b; break; case 21: a = a != b; break; case 22: a = a > b; break; case 23: a = a >= b; break;
            case 24: a = a < b; break; case 25: a = a <= b; break;
            case 26: a = (i32)a & (i32)b; break; case 27: a = (i32)a | (i32)b; break; case 28: a = (i32)a ^ (i32)b; break;
            case 36: a = (i32)b ? (i32)a / (i32)b : 0; break; case 37: a = (i32)b ? (i32)a % (i32)b : 0; break;
            }
            s[n - 1] = a;
        }
    }
    *pp = l.p;
    return n;
}

/* ---- colours ---- */
enum { C_GRAY, C_RGB, C_CMYK, C_LAB, C_INDEX, C_TINT, C_PATTERN };
CS *cs_get(const Obj *o, const Obj *rd)
{
    CS *c = pool_alloc(&pg, sizeof *c);
    const Obj *k = o;
    int i;
    c->n = 1;
    if (++cs_level > 8) { cs_level--; return c; }
    if (o->t == T_NAME) {
        const Obj *r = dget(dget(rd, "ColorSpace"), o->u.s);
        if (r->t != T_NULL && r != o) {
            c = cs_get(r, rd);
            cs_level--;
            return c;
        }
    } else
        k = aget(o, 0);
    if (is_name(k, "DeviceRGB") || is_name(k, "RGB") || is_name(k, "CalRGB")) c->kind = C_RGB, c->n = 3;
    else if (is_name(k, "DeviceCMYK") || is_name(k, "CMYK")) c->kind = C_CMYK, c->n = 4;
    else if (is_name(k, "Lab")) {
        const Obj *r = dget(aget(o, 1), "Range");
        c->kind = C_LAB, c->n = 3;
        for (i = 0; i < 4; i++) c->range[i] = r->t == T_ARR ? num(aget(r, i)) : i & 1 ? 100 : -100;
    } else if (is_name(k, "ICCBased")) {
        i = inum(dget(aget(o, 1), "N"), 3);
        c->n = i, c->kind = i == 1 ? C_GRAY : i == 4 ? C_CMYK : C_RGB;
    } else if (is_name(k, "Indexed") || is_name(k, "I")) {
        const Obj *t = aget(o, 3);
        Data d;
        i32 v;
        c->kind = C_INDEX;
        c->alt = cs_get(aget(o, 1), rd);
        c->hival = inum(aget(o, 2), 0);
        if (c->hival < 0 || c->hival > 255) c->hival = 255;
        c->pal = pool_alloc(&pg, 768);
        d.p = NULL, d.n = 0;
        if (t->t == T_STREAM) stream_get(t, &pg, &d);
        else if (t->t == T_STR) d.p = (u8 *)t->u.s, d.n = t->n;
        for (v = 0; v <= c->hival; v++) {
            float f[32];
            for (i = 0; i < c->alt->n && i < 32; i++) {
                f[i] = v * c->alt->n + i < d.n ? d.p[v * c->alt->n + i] / 255.f : 0;
                if (c->alt->kind == C_LAB) f[i] = i ? c->alt->range[i * 2 - 2] + f[i] * (c->alt->range[i * 2 - 1] - c->alt->range[i * 2 - 2]) : f[i] * 100;
            }
            cs_rgb(c->alt, f, c->pal + v * 3);
        }
    } else if (is_name(k, "Separation") || is_name(k, "DeviceN")) {
        c->kind = C_TINT;
        c->n = k->u.s[0] == 'D' ? MIN(aget(o, 1)->n, 32) : 1;
        c->alt = cs_get(aget(o, 2), rd);
        c->fn = aget(o, 3);
    } else if (is_name(k, "Pattern")) {
        c->kind = C_PATTERN;
        c->n = 0;
        if (o->t == T_ARR && o->n > 1) c->alt = cs_get(aget(o, 1), rd), c->n = c->alt->n;
    }
    cs_level--;
    return c;
}
static u8 lvl(float v) { return v <= 0 ? 0 : v >= 1 ? 255 : (u8)(v * 255 + .5f); }
void cs_rgb(const CS *c, const float *v, u8 q[3])
{
    switch (c->kind) {
    case C_RGB: q[0] = lvl(v[0]), q[1] = lvl(v[1]), q[2] = lvl(v[2]); break;
    case C_CMYK: {
        int k = 255 - lvl(v[3]), i;
        for (i = 0; i < 3; i++) q[i] = (255 - lvl(v[i])) * k / 255;
        break;
    }
    case C_LAB: {
        float l = (v[0] + 16) / 116, x = l + v[1] / 500, z = l - v[2] / 200, w[3];
        int i;
#define G(t) ((t) >= 6 / 29.f ? (t) * (t) * (t) : 108 / 841.f * ((t) - 4 / 29.f))
        x = G(x) * .9505f, l = G(l), z = G(z) * 1.089f;
        w[0] = 3.2406f * x - 1.5372f * l - .4986f * z, w[1] = -.9689f * x + 1.8758f * l + .0415f * z, w[2] = .0557f * x - .204f * l + 1.057f * z;
        for (i = 0; i < 3; i++) q[i] = lvl(w[i] <= .0031f ? 12.92f * w[i] : 1.055f * pow_(w[i], 1 / 2.4f) - .055f);
        break;
    }
    case C_INDEX: {
        i32 i = (i32)v[0];
        i = i < 0 ? 0 : i > c->hival ? c->hival : i;
        memcpy(q, c->pal + i * 3, 3);
        break;
    }
    case C_TINT: {
        float o[32];
        memset(o, 0, sizeof o);
        func(c->fn, v, c->n, o);
        cs_rgb(c->alt, o, q);
        break;
    }
    case C_PATTERN: if (c->alt) { cs_rgb(c->alt, v, q); break; }
        q[0] = q[1] = q[2] = 128; break;
    default: q[0] = q[1] = q[2] = lvl(v[0]);
    }
}
static void refresh(void)
{
    paint_set(&fpaint, gs->frgb[0], gs->frgb[1], gs->frgb[2], lvl(gs->fa));
    paint_set(&spaint, gs->srgb[0], gs->srgb[1], gs->srgb[2], lvl(gs->sa));
}
static void set_color(int st, CS *c, const float *v)
{
    if (st) gs->scs = c, gs->spat = NULL, cs_rgb(c, v, gs->srgb);
    else gs->fcs = c, gs->fpat = NULL, cs_rgb(c, v, gs->frgb);
    refresh();
}
static CS dev[3];
static CS *device(int n)
{
    CS *c = dev + (n == 1 ? 0 : n == 3 ? 1 : 2);
    c->kind = n == 1 ? C_GRAY : n == 3 ? C_RGB : C_CMYK, c->n = n;
    return c;
}

/* ---- strokes: each piece a shape turned the same way round, all filled at once ---- */
static void quad4(Path *o, const float *q, int n)      /* a convex shape in user space */
{
    Pt p[24];
    i64 a = 0;
    int i;
    for (i = 0; i < n; i++) p[i] = at(q[i * 2], q[i * 2 + 1]);
    for (i = 0; i < n; i++) a += (i64)p[i].x * p[(i + 1) % n].y - (i64)p[(i + 1) % n].x * p[i].y;
    for (i = 0; i < n; i++) {
        Pt t = p[a < 0 ? n - 1 - i : i];
        if (i) path_line(o, t.x, t.y); else path_move(o, t.x, t.y);
    }
}
static void disc(Path *o, float x, float y, float r)
{
    static const float c[12] = { 1, .8660254f, .5f, 0, -.5f, -.8660254f, -1, -.8660254f, -.5f, 0, .5f, .8660254f };
    float q[24];
    int i;
    for (i = 0; i < 12; i++) q[i * 2] = x + r * c[i], q[i * 2 + 1] = y + r * c[(i + 9) % 12];
    quad4(o, q, 12);
}
typedef struct { float x, y; } Fp;
static struct { Fp *p; i32 n, cap; i32 *sub; i32 ns, scap; } up;        /* the path in user space, flat */
static void up_add(float x, float y, int move)
{
    if (move) {
        if (up.ns + 1 >= up.scap) up.sub = pool_grow(&pg, up.sub, up.ns * 4, (up.scap + 32) * 8), up.scap = (up.scap + 32) * 2;
        up.sub[up.ns++] = up.n;
    }
    if (up.n >= up.cap) up.p = pool_grow(&pg, up.p, up.n * sizeof(Fp), (up.cap + 128) * 2 * sizeof(Fp)), up.cap = (up.cap + 128) * 2;
    up.p[up.n].x = x, up.p[up.n++].y = y;
}
static void seg(Path *o, Fp a, Fp b, float hw, int cap0, int cap1)
{
    float dx = b.x - a.x, dy = b.y - a.y, l = sqrtf_(dx * dx + dy * dy), nx, ny, q[8];
    if (l == 0) {
        if (gs->cap == 1) disc(o, a.x, a.y, hw);
        return;
    }
    dx = dx * hw / l, dy = dy * hw / l, nx = -dy, ny = dx;
    if (cap0 && gs->cap == 2) a.x -= dx, a.y -= dy;
    if (cap1 && gs->cap == 2) b.x += dx, b.y += dy;
    q[0] = a.x + nx, q[1] = a.y + ny, q[2] = b.x + nx, q[3] = b.y + ny;
    q[4] = b.x - nx, q[5] = b.y - ny, q[6] = a.x - nx, q[7] = a.y - ny;
    quad4(o, q, 4);
    if (cap0 && gs->cap == 1) disc(o, a.x, a.y, hw);
    if (cap1 && gs->cap == 1) disc(o, b.x, b.y, hw);
}
static void joint(Path *o, Fp a, Fp b, Fp c, float hw)
{
    float x1 = b.x - a.x, y1 = b.y - a.y, x2 = c.x - b.x, y2 = c.y - b.y, l1 = sqrtf_(x1 * x1 + y1 * y1), l2 = sqrtf_(x2 * x2 + y2 * y2), k, s, q[8];
    if (l1 == 0 || l2 == 0) return;
    x1 /= l1, y1 /= l1, x2 /= l2, y2 /= l2;
    k = x1 * y2 - y1 * x2;
    if (fabsf_(k) < .02f && x1 * x2 + y1 * y2 > 0) return;
    if (gs->join == 1) { disc(o, b.x, b.y, hw); return; }
    s = k > 0 ? -hw : hw;
    q[0] = b.x, q[1] = b.y;
    q[2] = b.x - y1 * s, q[3] = b.y + x1 * s;
    q[4] = b.x - y2 * s, q[5] = b.y + x2 * s;
    if (!gs->join) {                    /* a miter: where the outer sides meet */
        float mx = -y1 - y2, my = x1 + x2, m2 = mx * mx + my * my;
        if (m2 > .0001f && 4 / m2 <= gs->miter * gs->miter) {
            q[6] = q[4], q[7] = q[5];
            q[4] = b.x + mx * 2 * s / m2, q[5] = b.y + my * 2 * s / m2;
            quad4(o, q, 4);
            return;
        }
    }
    quad4(o, q, 3);
}
static float scale_of(const float *m) { return sqrtf_(fabsf_(m[0] * m[3] - m[1] * m[2])); }

static void area_pattern(const Obj *pat, const Path *p, int eo, int st);
static void fill_it(const Path *p, int eo, int st)
{
    const Obj *pat = st ? gs->spat : gs->fpat;
    if (pat) area_pattern(pat, p, eo, st);
    else fill(p, eo, st ? &spaint : &fpaint, &gs->clip);
}

static void stroke(void)
{
    float sc = scale_of(gs->m), w = gs->lw, hw;
    i32 s, i;
    int thin;
    if (sc <= 0) return;
    if (w * sc < 1) w = 1 / sc;
    thin = w * sc < 1.6f;
    hw = w / 2;
    path_reset(&stroke_);
    for (s = 0; s < up.ns; s++) {
        i32 a = up.sub[s], b = s + 1 < up.ns ? up.sub[s + 1] : up.n, n = b - a;
        Fp *p = up.p + a;
        int closed = n > 2 && p[0].x == p[n - 1].x && p[0].y == p[n - 1].y;
        if (n == 1) { if (gs->cap == 1) disc(&stroke_, p->x, p->y, hw); continue; }
        if (gs->ndash) {
            float left, L;
            int k = 0, on = 1, tot = 0;
            float ph = gs->dphase;
            while (ph >= gs->dash[k] && tot++ < 1000) ph -= gs->dash[k], k = (k + 1) % gs->ndash, on ^= 1;
            left = gs->dash[k] - ph;
            tot = 0;
            for (i = 0; i + 1 < n; i++) {
                Fp q = p[i], e = p[i + 1];
                float dx = e.x - q.x, dy = e.y - q.y;
                L = sqrtf_(dx * dx + dy * dy);
                if (L == 0) continue;
                dx /= L, dy /= L;
                while (L > 0 && tot++ < 20000) {
                    float t = MIN(L, left);
                    Fp r;
                    r.x = q.x + dx * t, r.y = q.y + dy * t;
                    if (on) seg(&stroke_, q, r, hw, 1, 1);
                    q = r, L -= t, left -= t;
                    if (left <= 0) k = (k + 1) % gs->ndash, left = gs->dash[k], on ^= 1;
                }
            }
            continue;
        }
        for (i = 0; i + 1 < n; i++) {
            if (thin) {                 /* upright: whole dots, no smoothing */
                Pt q = at(p[i].x, p[i].y), r = at(p[i + 1].x, p[i + 1].y);
                Paint *pt = &spaint;
                if (!gs->spat && (q.x == r.x || q.y == r.y)) {
                    i32 x0 = MIN(q.x, r.x) >> 8, y0 = MIN(q.y, r.y) >> 8;
                    fill_rect(x0, y0, (MAX(q.x, r.x) >> 8) + 1, (MAX(q.y, r.y) >> 8) + 1, pt, &gs->clip);
                    continue;
                }
            }
            seg(&stroke_, p[i], p[i + 1], hw, !closed && !i, !closed && i + 2 == n);
            if (!thin) {
                if (i + 2 < n) joint(&stroke_, p[i], p[i + 1], p[i + 2], hw);
                else if (closed) joint(&stroke_, p[i], p[0], p[1], hw);
            }
        }
    }
    if (stroke_.n) fill_it(&stroke_, 0, 1);
}

/* the path as it is built, in device space (to fill) and user space (to stroke) */
static void p_move(float x, float y)
{
    Pt p = at(x, y);
    path_move(&path, p.x, p.y);
    up_add(x, y, 1);
    curx = sx0 = x, cury = sy0 = y;
}
static void p_line(float x, float y)
{
    Pt p = at(x, y);
    if (!path.nsub) { p_move(x, y); return; }
    path_line(&path, p.x, p.y);
    up_add(x, y, 0);
    curx = x, cury = y;
}
static void p_curve(float a, float b, float c, float d, float e, float f)
{
    Pt p = at(a, b), q = at(c, d), r = at(e, f);
    i32 was = path.n, n, i;
    float x0 = curx, y0 = cury;
    if (!path.nsub) p_move(a, b), x0 = a, y0 = b, was = path.n;
    path_cubic(&path, p.x, p.y, q.x, q.y, r.x, r.y);
    n = path.n - was;
    for (i = 1; i <= n; i++) {
        float t = (float)i / n, s = 1 - t, k0 = s * s * s, k1 = 3 * s * s * t, k2 = 3 * s * t * t, k3 = t * t * t;
        up_add(k0 * x0 + k1 * a + k2 * c + k3 * e, k0 * y0 + k1 * b + k2 * d + k3 * f, 0);
    }
    curx = e, cury = f;
}
static void p_close(void)
{
    if (!path.nsub) return;
    if (up.n && (up.p[up.n - 1].x != sx0 || up.p[up.n - 1].y != sy0)) p_line(sx0, sy0);
    curx = sx0, cury = sy0;
}
static void p_reset(void) { path_reset(&path), up.n = up.ns = 0; }

/* ---- the state's stack ---- */
static void clip_with(const Path *p, int eo)
{
    Mask *was = gs->clip.m;
    clip_path(&gs->clip, p, eo);
    if (gs->clip.m != was) {
        if (gs->ownmask) pool_free(&pg, was);
        gs->ownmask = 1;
    }
}
#define GSMAX 64
static void push(void)
{
    if (ngs >= GSMAX - 1) { ngs++; return; }
    gstack[ngs + 1] = gstack[ngs];
    ngs++;
    gs = gstack + ngs;
    gs->ownmask = 0;
}
static void pop(int base)
{
    if (ngs <= base) return;
    if (ngs-- >= GSMAX) return;
    if (gs->ownmask) pool_free(&pg, gs->clip.m);
    gs = gstack + ngs;
    refresh();
}

static void run(const u8 *s, i32 n, const Obj *rd);
static void form(const Obj *x, const Obj *rd, const float *pre)
{
    const Obj *m = dget(x, "Matrix"), *b = dget(x, "BBox"), *r = dget(x, "Resources");
    Data d;
    int base = ngs, i;
    float save[12], bm[6];
    if (level > 12 || !stream_get(x, &pg, &d)) return;
    push();
    memcpy(save, tm, 24), memcpy(save + 6, tlm, 24);
    if (pre) memcpy(gs->m, pre, 24);
    if (m->t == T_ARR) {
        float f[6];
        for (i = 0; i < 6; i++) f[i] = num(aget(m, i));
        mul(gs->m, f, gs->m);
    }
    if (b->t == T_ARR) {
        float x0 = num(aget(b, 0)), y0 = num(aget(b, 1)), x1 = num(aget(b, 2)), y1 = num(aget(b, 3));
        p_reset();
        p_move(x0, y0), p_line(x1, y0), p_line(x1, y1), p_line(x0, y1);
        clip_with(&path, 0);
    }
    p_reset();
    memcpy(bm, base_m, 24), memcpy(base_m, gs->m, 24);
    level++;
    if (gs->clip.x0 < gs->clip.x1 && gs->clip.y0 < gs->clip.y1) run(d.p, d.n, r->t == T_DICT ? r : rd);
    level--;
    memcpy(base_m, bm, 24);
    while (ngs > base) pop(base);
    memcpy(tm, save, 24), memcpy(tlm, save + 6, 24);
    p_reset();
    pool_free(&pg, d.p);
}

/* ---- gradients ---- */
typedef struct { int radial; i32 t0, dx, dy; float x0, y0, r0, x1, y1, r1, inv[6]; int e0, e1; u8 rgb[65][3]; } Shade;
static void shade_span(Paint *p, i32 x, i32 y, i32 n)
{
    Shade *s = p->arg;
    i32 i;
    for (i = 0; i < n; i++) {
        i32 t;
        if (!s->radial) t = s->t0 + (x + i) * s->dx + y * s->dy;
        else {
            float X = x + i + .5f, Y = y + .5f, a = X * s->inv[0] + Y * s->inv[2] + s->inv[4] - s->x0, b = X * s->inv[1] + Y * s->inv[3] + s->inv[5] - s->y0;
            float dx = s->x1 - s->x0, dy = s->y1 - s->y0, dr = s->r1 - s->r0, A = dx * dx + dy * dy - dr * dr, B = a * dx + b * dy + s->r0 * dr, C = a * a + b * b - s->r0 * s->r0, u;
            if (fabsf_(A) < 1e-6f) u = B != 0 ? C / (2 * B) : 0;
            else {
                float D = B * B - A * C;
                if (D < 0) { p->span[i] = cv.p[(y - cv.y0) * cv.rowbytes + x + i]; continue; }
                D = sqrtf_(D);
                u = A > 0 ? (B + D) / A : (B - D) / A;
                if ((u > 1 && !s->e1) || s->r0 + u * dr < 0) u = A > 0 ? (B - D) / A : (B + D) / A;
            }
            t = u > 100 ? 100 << 16 : u < -100 ? -(100 << 16) : (i32)(u * 65536);
        }
        if ((t < 0 && !s->e0) || (t > 65536 && !s->e1)) { p->span[i] = cv.p[(y - cv.y0) * cv.rowbytes + x + i]; continue; }
        t = t < 0 ? 0 : t > 65535 ? 65535 : t;
        t = (t + 512) >> 10;
        p->span[i] = rgb_idx_dither(s->rgb[t][0], s->rgb[t][1], s->rgb[t][2], x + i, y);
    }
}
/* meshes: small pieces of one colour each, no smoothing between them */
typedef struct { float x, y, c[3]; } Vx;
static void piece(const Vx *v, int n)
{
    int c[3], i, k;
    for (k = 0; k < 3; k++) {
        float t = 0;
        for (i = 0; i < n; i++) t += v[i].c[k];
        c[k] = (int)(t / n);
    }
    path_reset(&tpath);
    for (i = 0; i < n; i++) if (i) path_line(&tpath, fx(v[i].x), fx(v[i].y)); else path_move(&tpath, fx(v[i].x), fx(v[i].y));
    paint_set(&fpaint, c[0], c[1], c[2], fpaint.alpha);
    fill(&tpath, 0, &fpaint, &gs->clip);
}
static void mid(Vx *o, const Vx *a, const Vx *b)
{
    int k;
    o->x = (a->x + b->x) / 2, o->y = (a->y + b->y) / 2;
    for (k = 0; k < 3; k++) o->c[k] = (a->c[k] + b->c[k]) / 2;
}
static void tri(const Vx *v, int lev)
{
    float d = 0;
    int k;
    for (k = 0; k < 3; k++) d = MAX(d, MAX(fabsf_(v[0].c[k] - v[1].c[k]), MAX(fabsf_(v[1].c[k] - v[2].c[k]), fabsf_(v[0].c[k] - v[2].c[k]))));
    if (lev < 5 && d > 16 && fabsf_((v[1].x - v[0].x) * (v[2].y - v[0].y) - (v[2].x - v[0].x) * (v[1].y - v[0].y)) > 24) {
        Vx m[3], t[3];
        mid(m, v, v + 1), mid(m + 1, v + 1, v + 2), mid(m + 2, v + 2, v);
        t[0] = v[0], t[1] = m[0], t[2] = m[2], tri(t, lev + 1);
        t[0] = m[0], t[1] = v[1], t[2] = m[1], tri(t, lev + 1);
        t[0] = m[2], t[1] = m[1], t[2] = v[2], tri(t, lev + 1);
        tri(m, lev + 1);
    } else
        piece(v, 3);
}
typedef struct { const u8 *p, *e; int bit; const float *m; CS *cs; const Obj *fn, *dec; i32 bc, bv, nc; } Mr;
static float mbits(Mr *r, int n)        /* 0 to 1 */
{
    u32 v = 0;
    int i;
    for (i = 0; i < n; i++) {
        v = v << 1 | (r->p < r->e ? *r->p >> (7 - r->bit) & 1 : 0);
        if (++r->bit == 8) r->bit = 0, r->p++;
    }
    return (float)v / (n >= 32 ? 4294967295.f : (float)((1UL << n) - 1));
}
static float mdec(Mr *r, int i, int n) { float a = num(aget(r->dec, i * 2)); return a + mbits(r, n) * (num(aget(r->dec, i * 2 + 1)) - a); }
static void mpt(Mr *r, Vx *v)
{
    float x = mdec(r, 0, r->bv), y = mdec(r, 1, r->bv);
    v->x = x * r->m[0] + y * r->m[2] + r->m[4], v->y = x * r->m[1] + y * r->m[3] + r->m[5];
}
static void mcol(Mr *r, Vx *v)
{
    float c[33], o[33];
    u8 q[3];
    int i;
    memset(o, 0, sizeof o);
    for (i = 0; i < r->nc && i < 32; i++) c[i] = mdec(r, 2 + i, r->bc);
    if (r->fn->t != T_NULL) func(r->fn, c, 1, o), cs_rgb(r->cs, o, q); else cs_rgb(r->cs, c, q);
    for (i = 0; i < 3; i++) v->c[i] = q[i];
}
static void mesh(const Obj *sh, int ty, const float *m, CS *cs, const Obj *fn)
{
    Mr r;
    Data d;
    long mono = cv.mono;
    Vx v[3], *a, *b, t;
    i32 bf = inum(dget(sh, "BitsPerFlag"), 8), i, j, k, n = 0;
    if (!stream_get(sh, &pg, &d)) return;
    r.p = d.p, r.e = d.p + d.n, r.bit = 0, r.m = m, r.cs = cs, r.fn = fn, r.dec = dget(sh, "Decode");
    r.bc = inum(dget(sh, "BitsPerComponent"), 8), r.bv = inum(dget(sh, "BitsPerCoordinate"), 16), r.nc = fn->t != T_NULL ? 1 : cs->n;
    if (r.bv < 1 || r.bv > 32 || r.bc < 1 || r.bc > 16) return;
    cv.mono = 1;
#define PAD if (r.bit) r.bit = 0, r.p++
    if (ty == 4)
        while (r.p < r.e) {
            int f = (int)(mbits(&r, bf) * ((1 << MIN(bf, 16)) - 1) + .5f) & 3;
            mpt(&r, &t), mcol(&r, &t);
            PAD;
            if (n < 3) f = 0;
            if (!f) { if (n >= 3) n = 0; v[n++] = t; if (n < 3) continue; }
            else { if (f == 1) v[0] = v[1]; v[1] = v[2], v[2] = t; }
            tri(v, 0);
        }
    else if (ty == 5) {
        i32 w = inum(dget(sh, "VerticesPerRow"), 2);
        if (w < 2 || w > 20000) w = 2;
        a = pool_alloc(&pg, w * sizeof(Vx)), b = pool_alloc(&pg, w * sizeof(Vx));
        for (j = 0; r.p < r.e; j++) {
            Vx *x;
            for (i = 0; i < w && r.p < r.e; i++) { mpt(&r, b + i), mcol(&r, b + i); PAD; }
            if (i < w) break;
            for (i = 0; j && i + 1 < w; i++) {
                v[0] = a[i], v[1] = a[i + 1], v[2] = b[i], tri(v, 0);
                v[0] = b[i + 1], tri(v, 0);
            }
            x = a, a = b, b = x;
        }
        pool_free(&pg, a), pool_free(&pg, b);
    } else {
        static const u8 ro[16] = { 0, 1, 2, 3, 7, 11, 15, 14, 13, 12, 8, 4, 5, 6, 10, 9 };
        Vx p[16], c[4];                 /* p[row * 4 + column] */
        int have = 0;
        while (r.p < r.e) {
            int f = (int)(mbits(&r, bf) * ((1 << MIN(bf, 16)) - 1) + .5f) & 3, N;
            Vx g[13], was[13];
            float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
            if (!have) f = 0;
            if (f) {
                Vx o[4];
                for (i = 0; i < 4; i++) o[i] = p[ro[(f * 3 + i) % 12]];
                for (i = 0; i < 4; i++) p[ro[i]] = o[i];
                o[0] = c[f], o[1] = c[(f + 1) & 3], c[0] = o[0], c[1] = o[1];
            }
            for (i = f ? 4 : 0; i < (ty == 7 ? 16 : 12); i++) mpt(&r, p + ro[i]);
            for (i = f ? 2 : 0; i < 4; i++) mcol(&r, c + i);
            PAD;
            if (r.p > r.e) break;
            have = 1;
            if (ty == 6)                /* the four within, as the sides ask */
                for (i = 0; i < 2; i++)
#define Q(R, C, F) p[(i ? 3 - (R) : (R)) * 4 + (j ? 3 - (C) : (C))].F
#define IN(F) (-4 * Q(0, 0, F) + 6 * (Q(0, 1, F) + Q(1, 0, F)) - 2 * (Q(0, 3, F) + Q(3, 0, F)) + 3 * (Q(3, 1, F) + Q(1, 3, F)) - Q(3, 3, F)) / 9
                    for (j = 0; j < 2; j++) Q(1, 1, x) = IN(x), Q(1, 1, y) = IN(y);
            for (i = 0; i < 16; i++) x0 = MIN(x0, p[i].x), x1 = MAX(x1, p[i].x), y0 = MIN(y0, p[i].y), y1 = MAX(y1, p[i].y);
            if (x1 < gs->clip.x0 || y1 < gs->clip.y0 || x0 > gs->clip.x1 || y0 > gs->clip.y1) continue;
            x0 = MAX(x1 - x0, y1 - y0);
            N = x0 < 8 ? 2 : x0 < 30 ? 4 : x0 < 100 ? 8 : 12;
            for (j = 0; j <= N; j++) {
                float w = (float)j / N, z = 1 - w, B[4], G[4];
                B[0] = z * z * z, B[1] = 3 * z * z * w, B[2] = 3 * z * w * w, B[3] = w * w * w;
                for (i = 0; i <= N; i++) {
                    float u = (float)i / N, s = 1 - u;
                    int q, h;
                    G[0] = s * s * s, G[1] = 3 * s * s * u, G[2] = 3 * s * u * u, G[3] = u * u * u;
                    g[i].x = g[i].y = 0;
                    for (q = 0; q < 4; q++) for (h = 0; h < 4; h++) g[i].x += B[q] * G[h] * p[q * 4 + h].x, g[i].y += B[q] * G[h] * p[q * 4 + h].y;
                    for (k = 0; k < 3; k++) g[i].c[k] = z * (s * c[0].c[k] + u * c[1].c[k]) + w * (s * c[3].c[k] + u * c[2].c[k]);
                }
                for (i = 0; j && i < N; i++) {
                    Vx q[4];
                    q[0] = was[i], q[1] = was[i + 1], q[2] = g[i + 1], q[3] = g[i];
                    piece(q, 4);
                }
                memcpy(was, g, sizeof g);
            }
            if (px_tick(-1)) fail(PDE_STOPPED);
        }
    }
    cv.mono = mono;
    pool_free(&pg, d.p);
}

static void shading(const Obj *sh, const float *m, const Path *p, int eo, const Obj *rd)
{
    const Obj *co = dget(sh, "Coords"), *dm = dget(sh, "Domain"), *ex = dget(sh, "Extend"), *fn = dget(sh, "Function");
    Shade *s = pool_alloc(&pg, sizeof *s);
    i32 ty = inum(dget(sh, "ShadingType"), 0);
    CS *cs = cs_get(dget2(sh, "ColorSpace", "CS"), rd);
    float d0 = dm->t == T_ARR ? num(aget(dm, 0)) : 0, d1 = dm->t == T_ARR ? num(aget(dm, 1)) : 1, v[32];
    Paint pt = fpaint;
    int i;
    if (ty >= 4 && ty <= 7) {
        int base = ngs;
        push();
        if (p) clip_with(p, eo);
        if (gs->clip.x0 < gs->clip.x1 && gs->clip.y0 < gs->clip.y1) mesh(sh, ty, m, cs, fn);
        while (ngs > base) pop(base);
        pool_free(&pg, s);
        return;
    }
    if ((ty == 2 || ty == 3) && fn->t != T_NULL && invert(s->inv, m)) {
        for (i = 0; i < 65; i++) {
            float t = d0 + (d1 - d0) * i / 64;
            memset(v, 0, sizeof v);
            func(fn, &t, 1, v);
            cs_rgb(cs, v, s->rgb[i]);
        }
        s->e0 = aget(ex, 0)->u.i && aget(ex, 0)->t == T_BOOL, s->e1 = aget(ex, 1)->u.i && aget(ex, 1)->t == T_BOOL;
        s->x0 = num(aget(co, 0)), s->y0 = num(aget(co, 1));
        if (ty == 2) {
            float dx = num(aget(co, 2)) - s->x0, dy = num(aget(co, 3)) - s->y0, l = dx * dx + dy * dy;
            if (l == 0) return;
            dx /= l, dy /= l;
            s->dx = (i32)((s->inv[0] * dx + s->inv[1] * dy) * 65536), s->dy = (i32)((s->inv[2] * dx + s->inv[3] * dy) * 65536);
            s->t0 = (i32)(((s->inv[4] - s->x0) * dx + (s->inv[5] - s->y0) * dy) * 65536);
        } else
            s->radial = 1, s->r0 = num(aget(co, 2)), s->x1 = num(aget(co, 3)), s->y1 = num(aget(co, 4)), s->r1 = num(aget(co, 5));
        pt.fn = shade_span, pt.arg = s, pt.span = pool_alloc(&pg, cv.w + 1);
    } else {                            /* (others: one colour) */
        float t = (d0 + d1) / 2;
        u8 q[3];
        memset(v, 0, sizeof v);
        if (fn->t != T_NULL && ty != 1) func(fn, &t, 1, v), cs_rgb(cs, v, q);
        else q[0] = q[1] = q[2] = 192;
        paint_set(&pt, q[0], q[1], q[2], fpaint.alpha);
        if (ty != 1 || !p) missing++;
    }
    if (p) fill(p, eo, &pt, &gs->clip);
    else fill_rect(gs->clip.x0, gs->clip.y0, gs->clip.x1, gs->clip.y1, &pt, &gs->clip);
    if (pt.fn) pool_free(&pg, pt.span);
    pool_free(&pg, s);
}

static const Obj *cur_rd;
static void area_pattern(const Obj *pat, const Path *p, int eo, int st)
{
    const Obj *m = dget(pat, "Matrix");
    float f[6] = { 1, 0, 0, 1, 0, 0 };
    int i, base = ngs;
    if (m->t == T_ARR) for (i = 0; i < 6; i++) f[i] = num(aget(m, i));
    mul(f, f, base_m);
    if (inum(dget(pat, "PatternType"), 1) == 2) {
        shading(dget(pat, "Shading"), f, p, eo, cur_rd);
        return;
    }
    {
        const Obj *b = dget(pat, "BBox"), *r = dget(pat, "Resources");
        float xs = fabsf_(num(dget(pat, "XStep"))), ys = fabsf_(num(dget(pat, "YStep"))), inv[6];
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        i32 a, c, a0, a1, c0, c1;
        Data d;
        Path mine = path;
        u8 rgb[3];
        if (level > 4 || xs == 0 || ys == 0 || !invert(inv, f) || !stream_get(pat, &pg, &d)) return;
        push();
        memcpy(rgb, st ? gs->srgb : gs->frgb, 3);
        clip_with(p, eo);
        memset(&path, 0, sizeof path), path.pool = &pg;
        for (i = 0; i < 4; i++) {
            float X = i & 1 ? gs->clip.x1 : gs->clip.x0, Y = i & 2 ? gs->clip.y1 : gs->clip.y0, u = X * inv[0] + Y * inv[2] + inv[4], v = X * inv[1] + Y * inv[3] + inv[5];
            x0 = MIN(x0, u), x1 = MAX(x1, u), y0 = MIN(y0, v), y1 = MAX(y1, v);
        }
        a0 = (i32)((x0 - num(aget(b, 2))) / xs) - 1, a1 = (i32)((x1 - num(aget(b, 0))) / xs) + 1;
        c0 = (i32)((y0 - num(aget(b, 3))) / ys) - 1, c1 = (i32)((y1 - num(aget(b, 1))) / ys) + 1;
        gs->fpat = gs->spat = NULL;
        if (inum(dget(pat, "PaintType"), 1) == 2) memcpy(gs->frgb, rgb, 3), memcpy(gs->srgb, rgb, 3);
        else gs->fcs = gs->scs = device(1), memset(gs->frgb, 0, 3), memset(gs->srgb, 0, 3);
        refresh();
        if (gs->clip.x0 < gs->clip.x1 && gs->clip.y0 < gs->clip.y1) {
            if ((float)(a1 - a0) * (c1 - c0) > 3000) {         /* (too fine to see: a grey of it) */
                fpaint.alpha /= 2;
                fill_rect(gs->clip.x0, gs->clip.y0, gs->clip.x1, gs->clip.y1, &fpaint, &gs->clip);
            } else
                for (c = c0; c <= c1; c++)
                    for (a = a0; a <= a1; a++) {
                        float t[6];
                        int bs = ngs;
                        push();
                        memcpy(t, f, 24);
                        t[4] += a * xs * f[0] + c * ys * f[2], t[5] += a * xs * f[1] + c * ys * f[3];
                        memcpy(gs->m, t, 24);
                        p_reset();
                        p_move(num(aget(b, 0)), num(aget(b, 1))), p_line(num(aget(b, 2)), num(aget(b, 1))), p_line(num(aget(b, 2)), num(aget(b, 3))), p_line(num(aget(b, 0)), num(aget(b, 3)));
                        clip_with(&path, 0);
                        p_reset();
                        if (gs->clip.x0 < gs->clip.x1 && gs->clip.y0 < gs->clip.y1) level++, run(d.p, d.n, r->t == T_DICT ? r : cur_rd), level--;
                        while (ngs > bs) pop(bs);
                    }
        }
        pool_free(&pg, path.p), pool_free(&pg, path.sub);
        path = mine;
        while (ngs > base) pop(base);
        pool_free(&pg, d.p);
    }
}

/* ---- text ---- */
#define GHASH 256
static Glyph *gh[GHASH];
static i32 gcm[4], gused, gcached;
static const void *gcf;
static void glyphs_drop(void)
{
    int i;
    for (i = 0; i < GHASH; i++)
        while (gh[i]) {
            Glyph *g = gh[i];
            gh[i] = g->next;
            pool_free(&pg, g);
        }
    gused = 0;
    (void)gcached, (void)gcf;
}
static u8 cvb[8192];
/* a glyph at a quarter dot across, from the cache or made */
static const Glyph *glyph(Font *f, i32 g, const i32 *m, int sub)
{
    i32 id = (g << 2 | sub) ^ (m[0] * 31 + m[1] * 17 + m[2] * 7 + m[3]) << 8;
    u32 h = (u32)(id ^ id >> 9 ^ (i32)((unsigned long)f >> 4)) & (GHASH - 1);
    Glyph *q;
    i32 n;
    i16 box[4];
    for (q = gh[h]; q; q = q->next)
        if (q->id == id && q->font == f) return q;
    path_reset(&tpath);
    glyph_path(f, g, m, sub * 64 + 32, 0, &tpath);
    n = ras_cover(&tpath, box, cvb, sizeof cvb);
    if (n > (i32)sizeof cvb) return NULL;
    if (gused > 250000) glyphs_drop();
    q = pool_try(&pg, sizeof *q + n);
    if (!q) return NULL;
    gused += n + sizeof *q + 32;
    q->font = f, q->id = id, q->b = (u8 *)(q + 1);
    q->x = q->y = q->w = q->h = 0;
    if (n) q->x = box[0], q->y = box[1], q->w = box[2], q->h = box[3], memcpy(q->b, cvb, n);
    q->next = gh[h], gh[h] = q;
    return q;
}

static void show3(Font *f, i32 c, const float *trm)
{
    const Obj *p = f->gid[c] != 0xFFFF && f->names[c] ? dget(dget(f->t3, "CharProcs"), f->names[c]) : &nul, *r = dget(f->t3, "Resources");
    Data d;
    int base = ngs;
    float save[12];
    if (p->t != T_STREAM || level > 5 || !stream_get(p, &pg, &d)) return;
    push();
    memcpy(save, tm, 24), memcpy(save + 6, tlm, 24);
    mul(gs->m, f->fm, trm);
    level++;
    p_reset();
    run(d.p, d.n, r->t == T_DICT ? r : cur_rd);
    level--;
    p_reset();
    while (ngs > base) pop(base);
    memcpy(tm, save, 24), memcpy(tlm, save + 6, 24);
    pool_free(&pg, d.p);
}

static void show(const char *str, i32 n)
{
    Font *f = gs->font;
    const u8 *s = (const u8 *)str, *e = s + n;
    float trm[6], t[6], us, adv = 0;
    i32 m[4], i, px, py, kx, ky, cx, cy, wx, wy;
    int vis = gs->tr != 3 && gs->tr != 7;
    if (!f || !n) return;
    t[0] = gs->fs * gs->tz, t[1] = 0, t[2] = 0, t[3] = gs->fs, t[4] = 0, t[5] = gs->ts;
    mul(trm, t, tm);
    mul(trm, trm, gs->m);
    /* glyph space to 1/256 dot, 16.16 */
    us = f->kind == F_TT ? 1.f / f->em : 1;
    if (f->kind == F_TT) t[0] = us, t[1] = t[2] = 0, t[3] = us;
    else memcpy(t, f->fm, 16);
    {
        float a = t[0] * trm[0] + t[1] * trm[2], b = t[0] * trm[1] + t[1] * trm[3], c = t[2] * trm[0] + t[3] * trm[2], d = t[2] * trm[1] + t[3] * trm[3];
        float big = MAX(MAX(fabsf_(a), fabsf_(b)), MAX(fabsf_(c), fabsf_(d)));
        if (big > 100 || fabsf_(trm[4]) > 30000 || fabsf_(trm[5]) > 30000) vis = 0;
        else m[0] = (i32)(a * 16777216), m[1] = (i32)(b * 16777216), m[2] = (i32)(c * 16777216), m[3] = (i32)(d * 16777216);
    }
    if (fabsf_(trm[0]) + fabsf_(trm[1]) > 30000) vis = 0;
    if (vis) {
        float u = gs->tz * (tm[0] * gs->m[0] + tm[1] * gs->m[2]), v = gs->tz * (tm[0] * gs->m[1] + tm[1] * gs->m[3]);
        px = (i32)(trm[4] * 65536), py = (i32)(trm[5] * 65536);
        kx = (i32)(trm[0] * 65.536f * 16), ky = (i32)(trm[1] * 65.536f * 16);   /* 1/1000 em, 12.20 */
        cx = (i32)(gs->tc * u * 65536), cy = (i32)(gs->tc * v * 65536);
        wx = (i32)(gs->tw * u * 65536), wy = (i32)(gs->tw * v * 65536);
    }
    {
        i32 sumw = 0, nc = 0, nw = 0;
        while (s < e) {
            const u8 *was = s;
            i32 g, w, c = font_code(f, &s, e, &g, &w);
            int sp = s - was == 1 && c == 32;
            sumw += w, nc++, nw += sp;
            if (vis && (px >> 16) < 32000 && (px >> 16) > -32000) {
                if (f->kind == F_T3) {
                    float q[6];
                    memcpy(q, trm, 24);
                    q[4] = px / 65536.f, q[5] = py / 65536.f;
                    show3(f, c, q);
                } else if (g >= 0 && f->kind) {
                    const Glyph *b = NULL;
                    i32 y = py + 0x8000, x = px;
                    if (gs->tr == 0 && !gs->fpat) b = glyph(f, g, m, (x >> 14) & 3);
                    if (b) put_glyph(b, x >> 16, y >> 16, &fpaint, &gs->clip);
                    else {
                        path_reset(&tpath);
                        glyph_path(f, g, m, px >> 8, py >> 8, &tpath);
                        if (gs->tr == 0 || gs->tr == 2 || gs->tr == 4 || gs->tr == 6) fill_it(&tpath, 0, 0);
                        if (gs->tr == 1 || gs->tr == 2 || gs->tr == 5 || gs->tr == 6) {
                            /* its line: the outline, a dot or more wide */
                            Gs *me = gs;
                            float inv[6], keepm[6];
                            i32 a, k;
                            up.n = up.ns = 0;
                            if (invert(inv, me->m)) {
                                for (a = 0; a < tpath.nsub; a++) {
                                    i32 z = a + 1 < tpath.nsub ? tpath.sub[a + 1] : tpath.n;
                                    for (k = tpath.sub[a]; k <= z; k++) {
                                        Pt o = tpath.p[k == z ? tpath.sub[a] : k];
                                        float X = o.x / 256.f, Y = o.y / 256.f;
                                        up_add(X * inv[0] + Y * inv[2] + inv[4], X * inv[1] + Y * inv[3] + inv[5], k == tpath.sub[a]);
                                    }
                                }
                                (void)keepm;
                                stroke();
                            }
                            up.n = up.ns = 0;
                        }
                        if (gs->tr >= 4) {
                            i32 a, k;
                            for (a = 0; a < tpath.nsub; a++) {
                                i32 z = a + 1 < tpath.nsub ? tpath.sub[a + 1] : tpath.n;
                                for (k = tpath.sub[a]; k < z; k++)
                                    if (k == tpath.sub[a]) path_move(&textclip, tpath.p[k].x, tpath.p[k].y); else path_line(&textclip, tpath.p[k].x, tpath.p[k].y);
                            }
                        }
                    }
                }
            }
            if (vis) {
                px += (i32)(((i64)w * kx) >> 4) + cx, py += (i32)(((i64)w * ky) >> 4) + cy;
                if (sp) px += wx, py += wy;
            }
        }
        adv = (sumw * gs->fs / 1000 + nc * gs->tc + nw * gs->tw) * gs->tz;
    }
    tm[4] += adv * tm[0], tm[5] += adv * tm[1];
}

/* ---- the operators ---- */
static void ext_gs(const Obj *g, const Obj *rd)
{
    i32 i;
    for (i = 0; ISDICT(g) && i < g->n; i++) {
        const Obj *k = g->u.a + i * 2 + (g->t == T_STREAM), *v = res(k + 1);
        if (is_name(k, "LW")) gs->lw = num(v);
        else if (is_name(k, "LC")) gs->cap = inum(v, 0);
        else if (is_name(k, "LJ")) gs->join = inum(v, 0);
        else if (is_name(k, "ML")) gs->miter = num(v);
        else if (is_name(k, "ca")) gs->fa = num(v);
        else if (is_name(k, "CA")) gs->sa = num(v);
        else if (is_name(k, "Font") && v->t == T_ARR) {
            const Obj *r = v->u.a;
            gs->font = font_get(aget(v, 0), r->t == T_REF ? r->u.i : 0), gs->fs = num(aget(v, 1));
        } else if (is_name(k, "D") && v->t == T_ARR && aget(v, 0)->t == T_ARR) {
            const Obj *d = aget(v, 0);
            int j;
            for (j = 0; j < d->n && j < 8; j++) gs->dash[j] = num(aget(d, j));
            gs->ndash = j, gs->dphase = num(aget(v, 1));
        }
    }
    refresh();
}
static void fix_dash(void)
{
    int i;
    float s = 0;
    for (i = 0; i < gs->ndash; i++) s += gs->dash[i];
    if (s <= 0 || s * scale_of(gs->m) < 1) gs->ndash = 0;
    if (gs->ndash & 1 && gs->ndash <= 4) {
        for (i = 0; i < gs->ndash; i++) gs->dash[gs->ndash + i] = gs->dash[i];
        gs->ndash *= 2;
    }
    if (gs->dphase < 0) gs->dphase = 0;
}

#define OP(a, b, c) ((a) | (b) << 8 | (c) << 16)
static i32 percent, total;
static void run(const u8 *s, i32 n, const Obj *rd)
{
    Obj st[40];
    int na = 0, base = ngs, clipw = 0, count = 0;
    Lex l;
    float v[33];
    const Obj *was_rd = cur_rd;
    int i;
    cur_rd = rd;
    l.p = s, l.e = s + n, l.ar = &ops, l.num = -1, l.gen = 0;
    if (level < 2) ar_reset(&ops);
#define N(k) v[k]
#define WANT(k) if (na < (k)) break
    for (;;) {
        Obj o;
        i32 op;
        if (!na && level < 2 && ops.used > 40000) ar_reset(&ops);
        else if (!na && level < 2 && ops.c && ops.c->at > 14000) ops.c->at = 0;
        lex(&l, &o);
        if (o.t == T_END) break;
        if (o.t != T_KW) {
            if (o.t == T_CLOSE) continue;
            if (na < 40) st[na++] = o;
            else { memmove(st, st + 1, 39 * sizeof(Obj)); st[39] = o; }
            continue;
        }
        if (!(++count & 63)) {
            if (level == 0) percent = total ? (i32)((l.p - s) / (total / 100 + 1)) : 0;
            if (px_tick(percent)) fail(PDE_STOPPED);
        }
        if (na > 33) { memmove(st, st + na - 33, 33 * sizeof(Obj)); na = 33; }
        for (i = 0; i < na; i++) v[i] = st[i].t == T_INT ? (float)st[i].u.i : st[i].t == T_REAL ? st[i].u.f : 0;
        op = (u8)o.u.s[0] | (o.n > 1 ? (u8)o.u.s[1] << 8 : 0) | (o.n > 2 ? (u8)o.u.s[2] << 16 : 0);
        switch (op) {
        case 'q': push(); break;
        case 'Q': pop(base); break;
        case OP('c', 'm', 0): WANT(6); mul(gs->m, v, gs->m); break;
        case 'w': WANT(1); gs->lw = fabsf_(N(0)); break;
        case 'J': WANT(1); gs->cap = (int)N(0); break;
        case 'j': WANT(1); gs->join = (int)N(0); break;
        case 'M': WANT(1); gs->miter = N(0); break;
        case 'd':
            WANT(2);
            for (i = 0; st[0].t == T_ARR && i < st[0].n && i < 8; i++) gs->dash[i] = fabsf_(num(st[0].u.a + i));
            gs->ndash = i, gs->dphase = N(1);
            fix_dash();
            break;
        case OP('g', 's', 0): WANT(1); if (st[0].t == T_NAME) ext_gs(dget(dget(rd, "ExtGState"), st[0].u.s), rd), fix_dash(); break;
        case 'm': WANT(2); p_move(N(0), N(1)); break;
        case 'l': WANT(2); p_line(N(0), N(1)); break;
        case 'c': WANT(6); p_curve(N(0), N(1), N(2), N(3), N(4), N(5)); break;
        case 'v': WANT(4); p_curve(curx, cury, N(0), N(1), N(2), N(3)); break;
        case 'y': WANT(4); p_curve(N(0), N(1), N(2), N(3), N(2), N(3)); break;
        case 'h': p_close(); break;
        case OP('r', 'e', 0):
            WANT(4);
            p_move(N(0), N(1)), p_line(N(0) + N(2), N(1)), p_line(N(0) + N(2), N(1) + N(3)), p_line(N(0), N(1) + N(3)), p_line(N(0), N(1));
            break;
        case 'W': clipw = 1; break;
        case OP('W', '*', 0): clipw = 2; break;
        case 's': case 'b': case OP('b', '*', 0): p_close();
        case 'S': case 'f': case 'F': case OP('f', '*', 0): case 'B': case OP('B', '*', 0): case 'n':
            if (op != 'n' && op != 's' && op != 'S') fill_it(&path, o.n > 1 && o.u.s[1] == '*', 0);
            if (op == 's' || op == 'S' || (op & 0xFF) == 'b' || (op & 0xFF) == 'B') stroke();
            if (clipw) clip_with(&path, clipw == 2);
            clipw = 0;
            p_reset();
            break;
        /* colours */
        case 'g': case 'G': WANT(1); set_color(op == 'G', device(1), v); break;
        case OP('r', 'g', 0): case OP('R', 'G', 0): WANT(3); set_color(op == OP('R', 'G', 0), device(3), v); break;
        case 'k': case 'K': WANT(4); set_color(op == 'K', device(4), v); break;
        case OP('c', 's', 0): case OP('C', 'S', 0): {
            CS *c;
            WANT(1);
            c = cs_get(st, rd);
            memset(v, 0, sizeof v);
            if (c->kind == C_CMYK) v[3] = 1;
            if (c->kind == C_TINT) for (i = 0; i < c->n; i++) v[i] = 1;
            set_color(op == OP('C', 'S', 0), c, v);
            break;
        }
        case OP('s', 'c', 0): case OP('s', 'c', 'n'): case OP('S', 'C', 0): case OP('S', 'C', 'N'): {
            int k = o.u.s[0] == 'S';
            CS *c = k ? gs->scs : gs->fcs;
            if (na && st[na - 1].t == T_NAME) {
                const Obj *p = dget(dget(rd, "Pattern"), st[na - 1].u.s);
                if (c->kind == C_PATTERN && c->alt && na > 1) set_color(k, c, v);
                if (k) gs->spat = p; else gs->fpat = p;
                if (!ISDICT(p)) gs->spat = gs->fpat = NULL;
            } else if (na >= c->n)
                set_color(k, c, v);
            break;
        }
        /* text */
        case OP('B', 'T', 0):
            memset(tm, 0, sizeof tm), tm[0] = tm[3] = 1, memcpy(tlm, tm, sizeof tm);
            path_reset(&textclip);
            break;
        case OP('E', 'T', 0):
            if (gs->tr >= 4 && textclip.n) clip_with(&textclip, 0);
            path_reset(&textclip);
            break;
        case OP('T', 'c', 0): WANT(1); gs->tc = N(0); break;
        case OP('T', 'w', 0): WANT(1); gs->tw = N(0); break;
        case OP('T', 'z', 0): WANT(1); gs->tz = N(0) / 100; break;
        case OP('T', 'L', 0): WANT(1); gs->tl = N(0); break;
        case OP('T', 's', 0): WANT(1); gs->ts = N(0); break;
        case OP('T', 'r', 0): WANT(1); gs->tr = (int)N(0); break;
        case OP('T', 'f', 0): {
            const Obj *fs = dget(rd, "Font"), *f;
            i32 key = 0, k;
            WANT(2);
            gs->fs = N(1);
            if (st[0].t != T_NAME) break;
            f = dget(fs, st[0].u.s);
            for (k = 0; ISDICT(fs) && k < fs->n; k++) {
                const Obj *q = fs->u.a + k * 2 + (fs->t == T_STREAM);
                if (is_name(q, st[0].u.s) && q[1].t == T_REF) key = q[1].u.i;
            }
            if (!key) for (k = 0; k < 8 && st[0].u.s[k]; k++) key = (i32)((u32)key * 37 - (u8)st[0].u.s[k] - 1000) | (i32)0x80000000;
            gs->font = ISDICT(f) ? font_get(f, key) : NULL;
            break;
        }
        case OP('T', 'D', 0): WANT(2); gs->tl = -N(1);
        case OP('T', 'd', 0):
            WANT(2);
            tlm[4] += N(0) * tlm[0] + N(1) * tlm[2], tlm[5] += N(0) * tlm[1] + N(1) * tlm[3];
            memcpy(tm, tlm, sizeof tm);
            break;
        case OP('T', 'm', 0): WANT(6); memcpy(tm, v, sizeof tm), memcpy(tlm, v, sizeof tm); break;
        case '"': WANT(3); gs->tw = N(0), gs->tc = N(1);
        case '\'': case OP('T', '*', 0):
            tlm[4] += -gs->tl * tlm[2], tlm[5] += -gs->tl * tlm[3];
            memcpy(tm, tlm, sizeof tm);
            if (op == OP('T', '*', 0)) break;
        case OP('T', 'j', 0): WANT(1); if (st[na - 1].t == T_STR) show(st[na - 1].u.s, st[na - 1].n); break;
        case OP('T', 'J', 0):
            WANT(1);
            for (i = 0; st[0].t == T_ARR && i < st[0].n; i++) {
                const Obj *q = st[0].u.a + i;
                if (q->t == T_STR) show(q->u.s, q->n);
                else {
                    float a = -num(q) * gs->fs * gs->tz / 1000;
                    tm[4] += a * tm[0], tm[5] += a * tm[1];
                }
            }
            break;
        /* pictures, forms, gradients */
        case OP('D', 'o', 0): {
            const Obj *x;
            WANT(1);
            if (st[0].t != T_NAME) break;
            x = dget(dget(rd, "XObject"), st[0].u.s);
            if (is_name(dget(x, "Subtype"), "Form")) form(x, rd, NULL);
            else if (is_name(dget(x, "Subtype"), "Image")) draw_image(x, NULL, 0, rd, gs->m, &fpaint, &gs->clip);
            break;
        }
        case OP('s', 'h', 0):
            WANT(1);
            if (st[0].t == T_NAME) shading(dget(dget(rd, "Shading"), st[0].u.s), gs->m, NULL, 0, rd);
            break;
        case OP('B', 'I', 0): {
            Obj d;
            const u8 *p;
            i32 k = 0;
            Obj *a = pool_alloc(&pg, 60 * sizeof(Obj));
            for (;;) {
                lex(&l, &o);
                if (o.t == T_END || is_name(&o, "ID")) break;
                if (k < 59) a[k++] = o;
            }
            d.t = T_DICT, d.n = k / 2, d.u.a = a;
            p = l.p < l.e ? l.p + 1 : l.p;
            {                           /* to an EI between spaces (after as many bytes as it must have) */
                const u8 *q = p;
                i32 w = inum(dget2(&d, "Width", "W"), 0), h = inum(dget2(&d, "Height", "H"), 0), b = inum(dget2(&d, "BitsPerComponent", "BPC"), 1);
                if (dget2(&d, "Filter", "F")->t == T_NULL && w > 0 && h > 0) {
                    CS *c = dget2(&d, "ColorSpace", "CS")->t != T_NULL ? cs_get(dget2(&d, "ColorSpace", "CS"), rd) : NULL;
                    i32 len = (w * b * (c ? c->n : 1) + 7) / 8 * h;
                    if (len <= l.e - p) q = p + len;
                }
                for (; q + 2 <= l.e; q++)
                    if (q[0] == 'E' && q[1] == 'I' && (q == p || q[-1] <= 32 || q == p) && (q + 2 == l.e || q[2] <= 32)) break;
                draw_image(&d, p, q - p, rd, gs->m, &fpaint, &gs->clip);
                l.p = q + 2 <= l.e ? q + 2 : l.e;
            }
            pool_free(&pg, a);
            break;
        }
        case OP('d', '1', 0): break;
        }
        na = 0;
    }
    while (ngs > base) pop(base);
    cur_rd = was_rd;
}

int render_page(const Obj *page, float *b, int rot)
{
    const Obj *c = dget(page, "Contents"), *rd = inherit(page, "Resources");
    float w = b[2] - b[0], h = b[3] - b[1], sx, sy, m[6];
    Data d;
    u8 *all = NULL;
    i32 n = 0, i;
    func_reset();
    gstack = pool_alloc(&pg, GSMAX * sizeof(Gs));
    gs = gstack, ngs = 0, level = 0;
    memset(gh, 0, sizeof gh), gused = 0;
    memset(&path, 0, sizeof path), memset(&tpath, 0, sizeof tpath), memset(&stroke_, 0, sizeof stroke_), memset(&textclip, 0, sizeof textclip), memset(&up, 0, sizeof up);
    path.pool = tpath.pool = stroke_.pool = textclip.pool = &pg;
    if (rot & 1) sx = cv.w / h, sy = cv.full / w; else sx = cv.w / w, sy = cv.full / h;
    switch (rot) {
    case 1: m[0] = 0, m[1] = sy, m[2] = sx, m[3] = 0, m[4] = -b[1] * sx, m[5] = -b[0] * sy; break;
    case 2: m[0] = -sx, m[1] = 0, m[2] = 0, m[3] = sy, m[4] = b[2] * sx, m[5] = -b[1] * sy; break;
    case 3: m[0] = 0, m[1] = -sy, m[2] = -sx, m[3] = 0, m[4] = b[3] * sx, m[5] = b[2] * sy; break;
    default: m[0] = sx, m[1] = 0, m[2] = 0, m[3] = -sy, m[4] = -b[0] * sx, m[5] = b[3] * sy;
    }
    memcpy(gs->m, m, sizeof m), memcpy(base_m, m, sizeof m);
    gs->clip.x1 = cv.w, gs->clip.y1 = cv.full;
    gs->fcs = gs->scs = device(1);
    gs->fa = gs->sa = 1, gs->lw = 1, gs->miter = 10, gs->tz = 1;
    refresh();
    if (c->t == T_ARR) {
        for (i = 0; i < c->n; i++)
            if (stream_get(aget(c, i), &pg, &d)) {
                all = pool_grow(&pg, all, n, n + d.n + 1);
                memcpy(all + n, d.p, d.n);
                n += d.n;
                all[n++] = 10;
                pool_free(&pg, d.p);
            }
    } else if (stream_get(c, &pg, &d))
        all = d.p, n = d.n;
    total = n, percent = 0;
    if (all) run(all, n, rd);
    /* what is drawn over it: forms' fields and notes */
    c = dget(page, "Annots");
    for (i = 0; c->t == T_ARR && i < c->n; i++) {
        const Obj *a = aget(c, i), *ap = dget(dget(a, "AP"), "N"), *r = dget(a, "Rect"), *bb, *mt;
        i32 fl = inum(dget(a, "F"), 0);
        float f[6] = { 1, 0, 0, 1, 0, 0 }, x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f, rx0, ry0, rx1, ry1;
        int k;
        if (fl & 2 || is_name(dget(a, "Subtype"), "Popup")) continue;
        if (ap->t == T_DICT) {
            const Obj *as = dget(a, "AS");
            ap = as->t == T_NAME ? dget(ap, as->u.s) : &nul;
        }
        if (ap->t != T_STREAM || r->t != T_ARR) continue;
        bb = dget(ap, "BBox"), mt = dget(ap, "Matrix");
        if (mt->t == T_ARR) for (k = 0; k < 6; k++) f[k] = num(aget(mt, k));
        for (k = 0; k < 4; k++) {
            float X = num(aget(bb, k & 1 ? 2 : 0)), Y = num(aget(bb, k & 2 ? 3 : 1)), u = X * f[0] + Y * f[2] + f[4], v = X * f[1] + Y * f[3] + f[5];
            x0 = MIN(x0, u), x1 = MAX(x1, u), y0 = MIN(y0, v), y1 = MAX(y1, v);
        }
        rx0 = MIN(num(aget(r, 0)), num(aget(r, 2))), rx1 = MAX(num(aget(r, 0)), num(aget(r, 2)));
        ry0 = MIN(num(aget(r, 1)), num(aget(r, 3))), ry1 = MAX(num(aget(r, 1)), num(aget(r, 3)));
        if (x1 <= x0 || y1 <= y0) continue;
        f[0] = (rx1 - rx0) / (x1 - x0), f[3] = (ry1 - ry0) / (y1 - y0), f[1] = f[2] = 0;
        f[4] = rx0 - x0 * f[0], f[5] = ry0 - y0 * f[3];
        mul(f, f, base_m);
        form(ap, rd, f);
    }
    ar_free(&ops);
    return 0;
}

/* what is not the page's pool's, after a failure too */
extern Arena cmar;
void page_done(void) { ar_free(&ops), ar_free(&cmar); }
