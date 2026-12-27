/* img.c - pictures: samples of any depth and colours, masks, JPEG (by
   stb_image). Shrunk, a dot is the average of what falls on it; enlarged
   or turned, the nearest sample */
#include "core.h"

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_NO_SIMD
#define STBI_NO_THREAD_LOCALS
#define STBI_NO_FAILURE_STRINGS
#define STBI_ASSERT(x) ((void)0)
#define STBI_MALLOC(n) pool_try(&pg, n)
#define STBI_FREE(p) pool_free(&pg, p)
#define STBI_REALLOC_SIZED(p, o, n) pool_grow(&pg, p, o, n)
#define STBI_REALLOC(p, n) NULL
#define W31_TICK if (px_tick(-1)) fail(PDE_STOPPED)
#include "stb_image.h"

/* 4-bit groups of CCITT Group 4 and 3 faxes */
#include "fax.h"

typedef struct { u8 *p; i32 w, h, rb, bpc, n; CS *cs; float dec[8]; int hasdec; int rgb; } Im;

static int sample(const Im *m, i32 x, i32 y, int c);
static void make_lut(const Im *m, u8 *lut);
static void color(const Im *m, const u8 *lut, i32 x, i32 y, u8 q[3]);
/* rows as they come, f by f samples to one */
typedef struct { Im m; u8 lut[768]; i32 f, st, y, ow, oh, n; u8 *o; i32 *sum; i32 cnt; } Red;
static void red_row(void *arg, const u8 *s)
{
    Red *r = arg;
    i32 y = r->y++, oy = y / r->f, i, x, k;
    if (oy >= r->oh) return;
    if (!(y & 15) && px_tick(-1)) fail(PDE_STOPPED);
    if (!((y % r->f) % r->st)) {
        i32 *t = r->sum;
        r->m.p = (u8 *)s;
        for (i = x = 0; i < r->ow; i++, t += r->n) {
            for (k = 0; k < r->f; k += r->st, r->cnt += !i) {
                u8 q[3];
                color(&r->m, r->lut, x + k, 0, q);
                t[0] += q[0];
                if (r->n == 3) t[1] += q[1], t[2] += q[2];
            }
            x += r->f;
        }
    }
    if (y % r->f == r->f - 1) {
        u8 *o = r->o + oy * r->ow * r->n;
        for (i = 0; i < r->ow * r->n; i++) o[i] = r->sum[i] / r->cnt, r->sum[i] = 0;
        r->cnt = 0;
    }
}

/* tw, th: the dots it will have */
static int load(const Obj *d, const u8 *inl, i32 inln, const Obj *rd, Im *m, int mask, i32 tw, i32 th)
{
    Data dt;
    const Obj *cs = dget2(d, "ColorSpace", "CS"), *de = dget2(d, "Decode", "D");
    int i;
    memset(m, 0, sizeof *m);
    m->w = inum(dget2(d, "Width", "W"), 0), m->h = inum(dget2(d, "Height", "H"), 0);
    m->bpc = mask ? 1 : inum(dget2(d, "BitsPerComponent", "BPC"), 8);
    if (m->w < 1 || m->h < 1 || m->w > 30000 || m->h > 30000) return 0;
    if (!mask && cs->t != T_NULL) m->cs = cs_get(cs, rd);
    m->n = m->cs ? m->cs->n : 1;
    m->rb = (m->w * m->n * m->bpc + 7) / 8;
    if (de->t == T_ARR && de->n >= m->n * 2 && m->n <= 4)
        for (m->hasdec = 1, i = 0; i < m->n * 2; i++) m->dec[i] = num(aget(de, i));
    i = MIN(m->w / MAX(tw, 1), m->h / MAX(th, 1));
    if (!inl && !mask && dget(d, "Mask")->t != T_ARR && i >= 2 && m->rb * m->h > 200000) {
        Red *r = pool_alloc(&pg, sizeof *r);
        int ok;
        r->m = *m, r->f = i, r->st = MAX(1, i / 2);
        r->ow = m->w / i, r->oh = m->h / i, r->n = m->n == 1 && (!m->cs || m->cs->kind == 0) ? 1 : 3;
        if (m->n == 1) make_lut(m, r->lut);
        r->o = pool_alloc(&pg, r->ow * r->oh * r->n), r->sum = pool_alloc(&pg, r->ow * r->n * 4);
        ok = stream_rows(d, m->rb, red_row, r);
        if (ok) {
            m->p = r->o, m->w = r->ow, m->h = r->oh, m->bpc = 8, m->n = r->n, m->hasdec = 0;
            m->rgb = m->n == 3, m->rb = m->w * m->n, m->cs = NULL;
        } else
            pool_free(&pg, r->o);
        pool_free(&pg, r->sum), pool_free(&pg, r);
        if (ok) return 1;
    }
    inflate_hint = (m->rb + 1) * m->h;
    if (inl) {
        dt.p = (u8 *)inl, dt.n = inln;
        run_filters(d, &pg, &dt);
    } else if (!stream_get(d, &pg, &dt))
        return 0;
    inflate_hint = 0;
    m->p = dt.p;
    if (dt.img) {
        if (streq(dt.img, "DCTDecode") || streq(dt.img, "DCT")) {
            int w, h, n;
            for (w31_shift = 0; w31_shift < 3 && i >= 2 << w31_shift; ) w31_shift++;
            u8 *q = stbi_load_from_memory(dt.p, dt.n, &w, &h, &n, n = m->cs && m->cs->n == 1 ? 1 : 3);
            pool_free(&pg, dt.p);
            m->p = q;
            if (!q) return 0;
            m->w = w, m->h = h, m->bpc = 8;
            if (m->cs && m->cs->n == 1) m->n = 1;
            else m->n = 3, m->rgb = 1, m->cs = NULL;
        } else if (streq(dt.img, "CCITTFaxDecode") || streq(dt.img, "CCF")) {
            u8 *q = fax(dt.p, dt.n, dt.parms, m->w, m->h);
            pool_free(&pg, dt.p);
            m->p = q;
            m->bpc = 1;
        } else {                        /* JPX, JBIG2 */
            pool_free(&pg, dt.p);
            m->p = NULL;
            return 0;
        }
    }
    m->rb = (m->w * m->n * m->bpc + 7) / 8;
    if (m->p && !dt.img && dt.n < m->rb * m->h) {       /* short: the rows it has */
        m->p = pool_grow(&pg, m->p, dt.n, m->rb * m->h);
        memset(m->p + dt.n, mask ? 255 : 0, m->rb * m->h - dt.n);
    }
    return m->p != NULL;
}
typedef struct { const Obj *d, *rd; const u8 *inl; i32 inln, tw, th; Im *m; int mask, ok; } Lj;
static void job(void *a) { Lj *j = a; j->ok = load(j->d, j->inl, j->inln, j->rd, j->m, j->mask, j->tw, j->th); }
static int load1(const Obj *d, const u8 *inl, i32 inln, const Obj *rd, Im *m, int mask, i32 tw, i32 th)
{
    Lj j;
    j.d = d, j.rd = rd, j.inl = inl, j.inln = inln, j.m = m, j.mask = mask, j.tw = tw, j.th = th, j.ok = 0;
    if (guard(job, &j)) { memset(m, 0, sizeof *m); return 0; }
    return j.ok;
}
static int sample(const Im *m, i32 x, i32 y, int c)
{
    const u8 *r = m->p + y * m->rb;
    i32 i = x * m->n + c;
    switch (m->bpc) {
    case 8: return r[i];
    case 1: return r[i >> 3] >> (7 - (i & 7)) & 1;
    case 2: return r[i >> 2] >> (6 - (i & 3) * 2) & 3;
    case 4: return r[i >> 1] >> (i & 1 ? 0 : 4) & 15;
    default: return r[i * 2];
    }
}
/* the colours of one-component pictures, once */
static void make_lut(const Im *m, u8 *lut)
{
    int max = m->bpc >= 8 ? 255 : (1 << m->bpc) - 1, i;
    for (i = 0; i <= max; i++) {
        float v = m->cs && m->cs->kind == 4 ? i : (float)i / max;       /* (indexed: the number) */
        if (m->hasdec) v = m->dec[0] + (float)i / max * (m->dec[1] - m->dec[0]);
        if (m->cs) cs_rgb(m->cs, &v, lut + i * 3);
        else lut[i * 3] = lut[i * 3 + 1] = lut[i * 3 + 2] = v <= 0 ? 0 : v >= 1 ? 255 : (u8)(v * 255 + .5f);
    }
}
static void color(const Im *m, const u8 *lut, i32 x, i32 y, u8 q[3])
{
    if (m->n == 1) {
        const u8 *l = lut + sample(m, x, y, 0) * 3;
        q[0] = l[0], q[1] = l[1], q[2] = l[2];
    } else if (m->bpc == 8 && !m->hasdec && (m->rgb || m->cs->kind == 1)) {
        const u8 *l = m->p + y * m->rb + x * 3;
        q[0] = l[0], q[1] = l[1], q[2] = l[2];
    } else if (m->bpc == 8 && !m->hasdec && m->cs->kind == 2) {
        const u8 *l = m->p + y * m->rb + x * 4;
        int k = 255 - l[3];
        q[0] = (255 - l[0]) * k / 255, q[1] = (255 - l[1]) * k / 255, q[2] = (255 - l[2]) * k / 255;
    } else {
        float v[32];
        int i, max = m->bpc >= 8 ? 255 : (1 << m->bpc) - 1;
        for (i = 0; i < m->n && i < 32; i++) {
            v[i] = (float)sample(m, x, y, i) / max;
            if (m->hasdec) v[i] = m->dec[i * 2] + v[i] * (m->dec[i * 2 + 1] - m->dec[i * 2]);
            else if (m->cs && m->cs->kind == 3) v[i] = i ? m->cs->range[i * 2 - 2] + v[i] * (m->cs->range[i * 2 - 1] - m->cs->range[i * 2 - 2]) : v[i] * 100;
        }
        if (m->rgb) q[0] = v[0] * 255, q[1] = v[1] * 255, q[2] = v[2] * 255;
        else cs_rgb(m->cs, v, q);
    }
}

void draw_image(const Obj *d, const u8 *inl, i32 inln, const Obj *rd, const float *ctm, Paint *pt, const Clip *clip)
{
    int mask = dget2(d, "ImageMask", "IM")->t == T_BOOL && dget2(d, "ImageMask", "IM")->u.i, inv = 0, have, i;
    Im m, a;
    const Obj *sm = dget(d, "SMask"), *mk = dget(d, "Mask");
    int soft = 0, ck = 0, ckv[8];
    u8 *lut = NULL, *alut = NULL;
    float x[4], y[4], x0, y0, x1, y1;
    i32 X0, Y0, X1, Y1, px, py, tw, th;
    x[0] = ctm[4], x[1] = x[0] + ctm[0], x[2] = x[0] + ctm[2], x[3] = x[1] + ctm[2];
    y[0] = ctm[5], y[1] = y[0] + ctm[1], y[2] = y[0] + ctm[3], y[3] = y[1] + ctm[3];
    x0 = x1 = x[0], y0 = y1 = y[0];
    for (i = 1; i < 4; i++) x0 = MIN(x0, x[i]), x1 = MAX(x1, x[i]), y0 = MIN(y0, y[i]), y1 = MAX(y1, y[i]);
    if (x1 < 0 || y1 < cv.y0 || x0 > cv.w || y0 > cv.y0 + cv.h || x1 - x0 > 30000 || y1 - y0 > 30000 || x0 < -30000 || y0 < -30000) return;
    X0 = (i32)(x0 + 1000000.5f) - 1000000, X1 = (i32)(x1 + 1000000.5f) - 1000000, Y0 = (i32)(y0 + 1000000.5f) - 1000000, Y1 = (i32)(y1 + 1000000.5f) - 1000000;
    if (X1 <= X0) X1 = X0 + 1;
    if (Y1 <= Y0) Y1 = Y0 + 1;
    if (X0 >= clip->x1 || X1 <= clip->x0 || Y0 >= clip->y1 || Y1 <= clip->y0) return;
    {                                   /* its sides, in dots */
        float a = MAX(ctm[0] < 0 ? -ctm[0] : ctm[0], ctm[1] < 0 ? -ctm[1] : ctm[1]), b = MAX(ctm[2] < 0 ? -ctm[2] : ctm[2], ctm[3] < 0 ? -ctm[3] : ctm[3]);
        tw = (i32)a + 1, th = (i32)b + 1;
    }
    have = load1(d, inl, inln, rd, &m, mask, tw, th);
    memset(&a, 0, sizeof a);
    if (!have) {                        /* its place, with a cross */
        Paint q;
        Path p;
        missing++;
        paint_set(&q, 224, 224, 224, 255);
        fill_rect(X0, Y0, X1, Y1, &q, clip);
        paint_set(&q, 128, 128, 128, 255);
        memset(&p, 0, sizeof p), p.pool = &pg;
        path_move(&p, X0 << 8, Y0 << 8), path_line(&p, (X0 + 1) << 8, Y0 << 8), path_line(&p, X1 << 8, Y1 << 8), path_line(&p, (X1 - 1) << 8, Y1 << 8);
        path_move(&p, (X1 - 1) << 8, Y0 << 8), path_line(&p, X1 << 8, Y0 << 8), path_line(&p, (X0 + 1) << 8, Y1 << 8), path_line(&p, X0 << 8, Y1 << 8);
        fill(&p, 0, &q, clip);
        pool_free(&pg, p.p), pool_free(&pg, p.sub);
        return;
    }
    if (mask) inv = m.hasdec && m.dec[0] == 1;
    else if (m.n == 1) lut = pool_alloc(&pg, 768), make_lut(&m, lut);
    if (!mask && (sm->t == T_STREAM || mk->t == T_STREAM)) {
        soft = sm->t == T_STREAM ? 1 : 2;
        if (!load1(soft == 1 ? sm : mk, NULL, 0, rd, &a, soft == 2, tw, th)) soft = 0;
        else if (a.n != 1) soft = 0;
        else alut = pool_alloc(&pg, 768), make_lut(&a, alut);
    } else if (!mask && mk->t == T_ARR && mk->n >= m.n * 2 && m.n <= 4)
        for (ck = 1, i = 0; i < m.n * 2; i++) ckv[i] = inum(aget(mk, i), 0);
    {
        /* back from a dot to the samples, 16.16 (64-bit sums) */
        float k = ctm[0] * ctm[3] - ctm[1] * ctm[2], I[6];
        i64 ux, uy, vx, vy, u0, v0;
        int upright = (ctm[1] == 0 && ctm[2] == 0);
        i32 *sum = NULL;
        i32 cx0 = MAX(MAX(X0, clip->x0), 0), cx1 = MIN(MIN(X1, clip->x1), cv.w), cy0 = MAX(MAX(Y0, clip->y0), cv.y0), cy1 = MIN(MIN(Y1, clip->y1), cv.y0 + cv.h);
        if (k == 0) goto out;
        if (upright) {                  /* (to whole dots) */
            I[0] = ctm[0] > 0 ? 1.f / (X1 - X0) : -1.f / (X1 - X0), I[4] = ctm[0] > 0 ? -X0 * I[0] : -X1 * I[0];
            I[3] = ctm[3] > 0 ? 1.f / (Y1 - Y0) : -1.f / (Y1 - Y0), I[5] = ctm[3] > 0 ? -Y0 * I[3] : -Y1 * I[3];
            I[1] = I[2] = 0;
        } else {
            I[0] = ctm[3] / k, I[1] = -ctm[1] / k, I[2] = -ctm[2] / k, I[3] = ctm[0] / k;
            I[4] = -(ctm[4] * I[0] + ctm[5] * I[2]), I[5] = -(ctm[4] * I[1] + ctm[5] * I[3]);
        }
        ux = (i64)(I[0] * m.w * 65536), vx = (i64)(-I[1] * m.h * 65536), uy = (i64)(I[2] * m.w * 65536), vy = (i64)(-I[3] * m.h * 65536);
        u0 = (i64)(I[4] * m.w * 65536) + (ux + uy) / 2, v0 = (i64)((1 - I[5]) * m.h * 65536) + (vx + vy) / 2;
        (void)sum;
        for (py = cy0; py < cy1; py++) {
            i64 u = u0 + uy * py + ux * cx0, v = v0 + vy * py + vx * cx0;
            if (!(py & 7) && px_tick(-1)) fail(PDE_STOPPED);
            for (px = cx0; px < cx1; px++, u += ux, v += vx) {
                i32 sx = (i32)(u >> 16), sy = (i32)(v >> 16);
                u8 q[3];
                int al = 255;
                if (upright) {          /* the samples from this dot's sides */
                    i32 ha = (i32)((ux < 0 ? -ux : ux) >> 1), hb = (i32)((vy < 0 ? -vy : vy) >> 1);
                    if (ha > 50000 || hb > 50000) {
                        i32 a0 = (i32)((u - ha) >> 16), a1 = (i32)((u + ha - 1) >> 16), b0 = (i32)((v - hb) >> 16), b1 = (i32)((v + hb - 1) >> 16), n = 0, r = 0, g = 0, b = 0, aa = 0, sa, sb, X, Y;
                        a0 = MAX(a0, 0), b0 = MAX(b0, 0), a1 = MIN(a1, m.w - 1), b1 = MIN(b1, m.h - 1);
                        sa = (a1 - a0) / 6 + 1, sb = (b1 - b0) / 6 + 1;
                        for (Y = b0; Y <= b1; Y += sb) for (X = a0; X <= a1; X += sa) {
                            n++;
                            if (mask) aa += sample(&m, X, Y, 0) == inv;
                            else {
                                color(&m, lut, X, Y, q), r += q[0], g += q[1], b += q[2];
                                if (soft) {
                                    i = alut[sample(&a, X * a.w / m.w, Y * a.h / m.h, 0) * 3];
                                    aa += soft == 1 ? i : 255 - i;
                                }
                            }
                        }
                        if (!n) continue;
                        if (mask) al = aa * 255 / n; else q[0] = r / n, q[1] = g / n, q[2] = b / n, al = soft ? aa / n : 255;
                        goto put;
                    }
                }
                if (sx < 0 || sy < 0 || sx >= m.w || sy >= m.h) {
                    if (!upright) continue;
                    sx = sx < 0 ? 0 : MIN(sx, m.w - 1), sy = sy < 0 ? 0 : MIN(sy, m.h - 1);
                }
                if (mask) al = sample(&m, sx, sy, 0) == inv ? 255 : 0;
                else {
                    color(&m, lut, sx, sy, q);
                    if (soft) {
                        i = alut[sample(&a, sx * a.w / m.w, sy * a.h / m.h, 0) * 3];
                        al = soft == 1 ? i : 255 - i;
                    } else if (ck) {
                        for (i = 0; i < m.n; i++) { int z = sample(&m, sx, sy, i); if (z < ckv[i * 2] || z > ckv[i * 2 + 1]) break; }
                        if (i == m.n) continue;
                    }
                }
            put:
                if (mask) {
                    if (cv.mono) al = al >= 110 ? 255 : 0;
                    q[0] = pt->r, q[1] = pt->g, q[2] = pt->b;
                }
                if (pt->alpha != 255) al = al * pt->alpha / 255;
                put_dot(px, py, q[0], q[1], q[2], al, clip);
            }
        }
    }
out:
    pool_free(&pg, m.p), pool_free(&pg, a.p), pool_free(&pg, lut), pool_free(&pg, alut);
}
