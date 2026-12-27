/* rast.c - filling shapes with smooth edges, on a canvas of a byte a dot.
 *
 * The colours: 0-215 a cube of 6 levels each, 216-255 greys. Edges add
 * the area they leave to their right (1/65536 dot) to a row's cells; the
 * running sum is each dot's coverage. */
#include "core.h"

PDCANVAS cv;
static u8 pal[768];
static u8 lev6[256], grey40[256];
#define CELLS 24000
static i32 *cell;

const u8 *pd_palette(void)
{
    int i;
    if (!pal[215 * 3]) {
        for (i = 0; i < 216; i++) pal[i * 3] = i / 36 * 51, pal[i * 3 + 1] = i / 6 % 6 * 51, pal[i * 3 + 2] = i % 6 * 51;
        for (i = 0; i < 40; i++) pal[(216 + i) * 3] = pal[(216 + i) * 3 + 1] = pal[(216 + i) * 3 + 2] = (i * 255 + 19) / 39;
        /* (two of Windows' own greys exactly) */
        pal[(216 + 20) * 3] = pal[(216 + 20) * 3 + 1] = pal[(216 + 20) * 3 + 2] = 128;
        pal[(216 + 29) * 3] = pal[(216 + 29) * 3 + 1] = pal[(216 + 29) * 3 + 2] = 192;
        for (i = 0; i < 256; i++) lev6[i] = (i + 25) / 51, grey40[i] = 216 + (i * 39 + 127) / 255;
    }
    return pal;
}
u8 rgb_idx(int r, int g, int b)
{
    int d = r - g, e = g - b;
    if (d < 6 && d > -6 && e < 6 && e > -6) return grey40[g];
    return lev6[r] * 36 + lev6[g] * 6 + lev6[b];
}
/* an edge's: greys as the screen has them, not dithered */
u8 rgb_idx_soft(int r, int g, int b)
{
    int d = r - g, e = g - b;
    if (d < 6 && d > -6 && e < 6 && e > -6) return g < 64 ? 216 : g < 160 ? 236 : g < 226 ? 245 : 255;
    return lev6[r] * 36 + lev6[g] * 6 + lev6[b];
}

/* for pictures and gradients: between two of the cube's levels */
static u8 lo6[256], re6[256];
u8 rgb_idx_dither(int r, int g, int b, i32 x, i32 y)
{
    static const u8 bay[16] = { 2, 26, 8, 32, 39, 14, 45, 20, 11, 36, 5, 29, 48, 23, 42, 17 };
    int d = r - g, e = g - b, t = bay[(x & 3) | (y & 3) << 2];
    if (d < 6 && d > -6 && e < 6 && e > -6) return grey40[g];
    return (lo6[r] + (re6[r] > t)) * 36 + (lo6[g] + (re6[g] > t)) * 6 + lo6[b] + (re6[b] > t);
}

void ras_begin(const PDCANVAS *c)
{
    int i;
    cv = *c;
    pd_palette();
    for (i = 0; i < 256; i++) lo6[i] = i / 51, re6[i] = i % 51;
    cell = pool_alloc(&pg, (CELLS + 4) * sizeof(i32));
    memset(cv.p, 255, cv.rowbytes * cv.h);
}

void paint_set(Paint *p, int r, int g, int b, int alpha)
{
    int i;
    p->r = r, p->g = g, p->b = b, p->alpha = alpha;
    p->idx = rgb_idx(r, g, b);
    p->fn = NULL;
    for (i = 0; i < 17; i++) {
        int a = i * 16 * alpha / 255;
        if (a > 255) a = 255;
        p->lut[i] = rgb_idx_soft(255 + (r - 255) * a / 256, 255 + (g - 255) * a / 256, 255 + (b - 255) * a / 256);
    }
    p->lut[0] = 255;
    if (alpha == 255) p->lut[16] = p->idx;
}

static void mix(u8 *d, int r, int g, int b, int a, int soft)
{
    const u8 *q = pal + *d * 3;
    a += a >> 7;
    r = q[0] + (((r - q[0]) * a) >> 8), g = q[1] + (((g - q[1]) * a) >> 8), b = q[2] + (((b - q[2]) * a) >> 8);
    *d = soft ? rgb_idx_soft(r, g, b) : rgb_idx(r, g, b);
}

static u8 *row(i32 y) { return cv.p + (y - cv.y0) * cv.rowbytes; }

#define MASKED(m, x, y) (!((m)->b[((y) - (m)->y0) * (m)->wb + (((x) - (m)->x0) >> 3)] & 0x80 >> (((x) - (m)->x0) & 7)))
int clip_has(const Clip *c, i32 x, i32 y)
{
    return x >= c->x0 && x < c->x1 && y >= c->y0 && y < c->y1 && y >= cv.y0 && y < cv.y0 + cv.h && !(c->m && MASKED(c->m, x, y));
}
void put_dot(i32 x, i32 y, int r, int g, int b, int a, const Clip *c)
{
    u8 *d;
    if (!a || !clip_has(c, x, y)) return;
    d = row(y) + x;
    if (a >= 250) *d = rgb_idx_dither(r, g, b, x, y);
    else mix(d, r, g, b, a, 0);
}

/* n dots of a row covered whole */
static void span(i32 x, i32 y, i32 n, Paint *p, const Mask *m)
{
    u8 *d = row(y) + x;
    i32 i;
    if (p->fn) {
        p->fn(p, x, y, n);
        for (i = 0; i < n; i++)
            if (!(m && MASKED(m, x + i, y))) d[i] = p->span[i];
    } else if (p->alpha == 255 && !m)
        memset(d, p->idx, n);
    else
        for (i = 0; i < n; i++) {
            if (m && MASKED(m, x + i, y)) continue;
            if (p->alpha == 255) d[i] = p->idx;
            else mix(d + i, p->r, p->g, p->b, p->alpha, 0);
        }
}
static void part(i32 x, i32 y, int cov, Paint *p, const Mask *m)
{
    u8 *d = row(y) + x;
    if (cv.mono) {
        if (cov >= 110) span(x, y, 1, p, m);
        return;
    }
    if (m && MASKED(m, x, y)) return;
    if (p->fn) {
        p->fn(p, x, y, 1);
        mix(d, pal[p->span[0] * 3], pal[p->span[0] * 3 + 1], pal[p->span[0] * 3 + 2], cov, 0);
    } else if (*d == 255)
        *d = p->lut[(cov + 7) >> 4];
    else
        mix(d, p->r, p->g, p->b, cov * p->alpha / 255, 1);
}

void fill_rect(i32 x0, i32 y0, i32 x1, i32 y1, Paint *p, const Clip *c)
{
    x0 = MAX(x0, c->x0), y0 = MAX(MAX(y0, c->y0), cv.y0), x1 = MIN(x1, c->x1), y1 = MIN(MIN(y1, c->y1), cv.y0 + cv.h);
    if (x0 >= x1) return;
    for (; y0 < y1; y0++) span(x0, y0, x1 - x0, p, c->m);
}

/* ---- paths ---- */
void path_reset(Path *p) { p->n = p->nsub = 0; }
void path_line(Path *p, i32 x, i32 y)
{
    if (p->n >= p->cap) {
        i32 c = MAX(p->cap * 2, 256);
        p->p = pool_grow(p->pool, p->p, p->n * sizeof(Pt), c * sizeof(Pt));
        p->cap = c;
    }
    /* (kept where sums cannot overflow) */
    p->p[p->n].x = x > 0x3FFFFFF ? 0x3FFFFFF : x < -0x3FFFFFF ? -0x3FFFFFF : x;
    p->p[p->n++].y = y > 0x3FFFFFF ? 0x3FFFFFF : y < -0x3FFFFFF ? -0x3FFFFFF : y;
}
void path_move(Path *p, i32 x, i32 y)
{
    if (p->nsub && p->sub[p->nsub - 1] == p->n) p->nsub--;
    if (p->nsub + 1 >= p->scap) {
        i32 c = MAX(p->scap * 2, 64);
        p->sub = pool_grow(p->pool, p->sub, p->nsub * 4, c * 4);
        p->scap = c;
    }
    p->sub[p->nsub++] = p->n;
    path_line(p, x, y);
}
static i32 iabs(i32 v) { return v < 0 ? -v : v; }
static int steps(i32 d)                 /* for a curve that far (1/256 dot) from straight */
{
    int n = 1;
    while (n < 32 && n * n * 64 < d) n++;
    return n;
}
void path_quad(Path *p, i32 x1, i32 y1, i32 x2, i32 y2)
{
    i32 x0 = p->p[p->n - 1].x, y0 = p->p[p->n - 1].y;
    int n = steps(iabs(x0 - 2 * x1 + x2) / 4 + iabs(y0 - 2 * y1 + y2) / 4), i;
    for (i = 1; i < n; i++) {
        i32 t = i * 256 / n, s = 256 - t;
        path_line(p, (i32)(((i64)x0 * s * s + (i64)x1 * 2 * s * t + (i64)x2 * t * t) >> 16),
                  (i32)(((i64)y0 * s * s + (i64)y1 * 2 * s * t + (i64)y2 * t * t) >> 16));
    }
    path_line(p, x2, y2);
}
void path_cubic(Path *p, i32 x1, i32 y1, i32 x2, i32 y2, i32 x3, i32 y3)
{
    i32 x0 = p->p[p->n - 1].x, y0 = p->p[p->n - 1].y;
    i32 a = iabs(x0 - 2 * x1 + x2) + iabs(y0 - 2 * y1 + y2), b = iabs(x1 - 2 * x2 + x3) + iabs(y1 - 2 * y2 + y3);
    int n = steps(MAX(a, b)), i;
    for (i = 1; i < n; i++) {
        i32 t = i * 128 / n, s = 128 - t;
        i32 k0 = s * s * s, k1 = 3 * s * s * t, k2 = 3 * s * t * t, k3 = t * t * t;
        path_line(p, (i32)(((i64)x0 * k0 + (i64)x1 * k1 + (i64)x2 * k2 + (i64)x3 * k3) >> 21),
                  (i32)(((i64)y0 * k0 + (i64)y1 * k1 + (i64)y2 * k2 + (i64)y3 * k3) >> 21));
    }
    path_line(p, x3, y3);
}

/* ---- edges into cells: a row is wide + 1; coordinates from the box ---- */
/* dy (1/256) of an edge from x to x2 in one row */
static void bit(i32 *r, i32 wide, i32 x, i32 x2, i32 dy)
{
    i32 a, b;
    if (x > x2) a = x, x = x2, x2 = a;
    if (x2 <= 0) { r[0] += dy << 8; return; }
    if (x >= wide << 8) return;
    if (x < 0) {                        /* cut at the left */
        i32 k = (i32)((i64)dy * -x / (x2 - x));
        r[0] += k << 8;
        dy -= k, x = 0;
    }
    if (x2 > wide << 8) {
        i32 k = (i32)((i64)dy * (x2 - (wide << 8)) / (x2 - x));
        dy -= k, x2 = wide << 8;
    }
    a = x >> 8, b = x2 >> 8;
    if (a == b || x2 == (a + 1) << 8) {
        i32 f = ((x & 255) + (x2 - (a << 8))) * dy >> 1;        /* what is left of it in the dot */
        r[a] += (dy << 8) - f;
        r[a + 1] += f;
        return;
    }
    {
        i32 w = x2 - x, done = 0, at = x, c;
        for (c = a; at < x2; c++) {
            i32 to = MIN((c + 1) << 8, x2), k = to == x2 ? dy - done : (i32)((i64)dy * (to - x) / w) - done, f;
            f = ((at - (c << 8)) + (to - (c << 8))) * k >> 1;
            r[c] += (k << 8) - f;
            r[c + 1] += f;
            done += k, at = to;
        }
    }
}
static void edge(i32 x0, i32 y0, i32 x1, i32 y1, i32 wide, i32 rows)
{
    int sg = 1;
    i32 y, *r;
    if (y0 == y1) return;
    if (y0 > y1) { i32 t = x0; x0 = x1, x1 = t, t = y0, y0 = y1, y1 = t, sg = -1; }
    if (y1 <= 0 || y0 >= rows << 8) return;
    if (x0 <= 0 && x1 <= 0) x0 = x1 = 0;
    if (x0 >= wide << 8 && x1 >= wide << 8) return;
    if (y0 < 0) x0 += (i32)((i64)(x1 - x0) * -y0 / (y1 - y0)), y0 = 0;
    if (y1 > rows << 8) x1 = x0 + (i32)((i64)(x1 - x0) * ((rows << 8) - y0) / (y1 - y0)), y1 = rows << 8;
    y = y0 >> 8;
    r = cell + y * (wide + 1);
    if (y1 <= (y + 1) << 8) {
        bit(r, wide, x0, x1, (y1 - y0) * sg);
        return;
    }
    if (x0 == x1) {
        i32 a = x0 >> 8, f = x0 & 255, k = ((y + 1) << 8) - y0;
        for (;;) {
            k *= sg;
            r[a] += k * (256 - f), r[a + 1] += k * f;
            y0 = ++y << 8;
            r += wide + 1;
            if (y0 >= y1) return;
            k = MIN(256, y1 - y0);
        }
    }
    {
        i32 h = y1 - y0, x = x0;
        i32 st = (i32)(((i64)(x1 - x0) << 16) / h);     /* x's step for 1/256, 16.16 */
        i64 X = (i64)x0 << 16;
        while (y0 < y1) {
            i32 to = MIN((y + 1) << 8, y1), nx;
            X += (i64)st * (to - y0);
            nx = to == y1 ? x1 : (i32)(X >> 16);
            bit(r, wide, x, nx, (to - y0) * sg);
            x = nx, y0 = to, y++, r += wide + 1;
        }
    }
}
static void edges(const Path *p, i32 ox, i32 oy, i32 wide, i32 rows)
{
    i32 s, i;
    for (s = 0; s < p->nsub; s++) {
        i32 a = p->sub[s], b = s + 1 < p->nsub ? p->sub[s + 1] : p->n;
        const Pt *q = p->p;
        if (b - a < 2) continue;
        for (i = a; i + 1 < b; i++)
            edge(q[i].x - ox, q[i].y - oy, q[i + 1].x - ox, q[i + 1].y - oy, wide, rows);
        edge(q[b - 1].x - ox, q[b - 1].y - oy, q[a].x - ox, q[a].y - oy, wide, rows);
    }
}
static int cover(i32 v, int eo)         /* a sum's 0-255 */
{
    if (v < 0) v = -v;
    v >>= 8;
    if (eo) {
        v &= 511;
        if (v > 256) v = 512 - v;
    }
    return v > 255 ? 255 : v;
}
static int bounds(const Path *p, i32 b[4])
{
    i32 i;
    if (p->n < 2) return 0;
    b[0] = b[1] = 0x7FFFFFFF, b[2] = b[3] = -0x7FFFFFFF;
    for (i = 0; i < p->n; i++) {
        i32 x = p->p[i].x, y = p->p[i].y;
        if (x < b[0]) b[0] = x;
        if (x > b[2]) b[2] = x;
        if (y < b[1]) b[1] = y;
        if (y > b[3]) b[3] = y;
    }
    return 1;
}
/* a path that is one upright rectangle */
static int is_rect(const Path *p)
{
    const Pt *q = p->p;
    if (p->nsub != 1 || p->n < 4 || p->n > 5) return 0;
    if (p->n == 5 && (q[4].x != q[0].x || q[4].y != q[0].y)) return 0;
    return (q[0].x == q[1].x && q[1].y == q[2].y && q[2].x == q[3].x && q[3].y == q[0].y) ||
           (q[0].y == q[1].y && q[1].x == q[2].x && q[2].y == q[3].y && q[3].x == q[0].x);
}
/* a side pair to whole dots: near ones rounded, never nothing */
static void snap(i32 a, i32 b, i32 *x0, i32 *x1)
{
    *x0 = (a + 100) >> 8, *x1 = (b + 128) >> 8;
    if (*x1 <= *x0) *x0 = (a + b) >> 9, *x1 = *x0 + 1;
}

void fill(const Path *p, int eo, Paint *pt, const Clip *c)
{
    i32 b[4], x0, y0, x1, y1, wide, rows, y;
    if (!bounds(p, b)) return;
    if (is_rect(p)) {
        snap(b[0], b[2], &x0, &x1), snap(b[1], b[3], &y0, &y1);
        fill_rect(x0, y0, x1, y1, pt, c);
        return;
    }
    x0 = MAX(b[0] >> 8, c->x0), x1 = MIN((b[2] >> 8) + 1, c->x1);
    y0 = MAX(MAX(b[1] >> 8, c->y0), cv.y0), y1 = MIN(MIN((b[3] >> 8) + 1, c->y1), cv.y0 + cv.h);
    if (x0 >= x1 || y0 >= y1) return;
    wide = x1 - x0;
    rows = CELLS / (wide + 1);
    if (rows < 1) return;
    for (; y0 < y1; y0 += rows) {
        i32 n = MIN(rows, y1 - y0), *r = cell;
        edges(p, x0 << 8, y0 << 8, wide, n);
        for (y = y0; y < y0 + n; y++) {
            i32 s = 0, x = 0;
            while (x < wide) {
                i32 e;
                int v;
                s += r[x], r[x] = 0;
                v = cover(s, eo);
                for (e = x + 1; e < wide && !r[e]; e++) ;
                if (v >= 250) span(x0 + x, y, e - x, pt, c->m);
                else if (v > 5) for (; x < e; x++) part(x0 + x, y, v, pt, c->m);
                x = e;
            }
            r[wide] = 0;
            r += wide + 1;
        }
    }
}

/* a glyph's coverage: box is its place; the size it needs, 0 none */
i32 ras_cover(const Path *p, i16 box[4], u8 *d, i32 max)
{
    i32 b[4], wide, rows, y, x, *r = cell;
    if (!bounds(p, b)) return 0;
    if (b[0] < -0x7F0000 || b[2] > 0x7F0000 || b[1] < -0x7F0000 || b[3] > 0x7F0000) return 0;
    box[0] = b[0] >> 8, box[1] = b[1] >> 8;
    wide = (b[2] >> 8) + 1 - box[0], rows = (b[3] >> 8) + 1 - box[1];
    box[2] = wide, box[3] = rows;
    if (wide * rows > max || (wide + 1) * rows > CELLS) return wide * rows;
    edges(p, box[0] * 256, box[1] * 256, wide, rows);
    for (y = 0; y < rows; y++) {
        i32 s = 0;
        for (x = 0; x < wide; x++) s += r[x], r[x] = 0, *d++ = cover(s, 0);
        r[wide] = 0;
        r += wide + 1;
    }
    return wide * rows;
}
void put_glyph(const Glyph *g, i32 x, i32 y, Paint *pt, const Clip *c)
{
    i32 x0 = x + g->x, y0 = y + g->y, i, k, a = MAX(0, c->x0 - x0), b = MIN(g->w, c->x1 - x0);
    i32 t = MAX(0, MAX(c->y0, cv.y0) - y0), e = MIN(g->h, MIN(c->y1, cv.y0 + cv.h) - y0);
    int fast = !c->m && !cv.mono && !pt->fn;
    for (k = t; k < e; k++) {
        const u8 *s = g->b + k * g->w;
        u8 *d = row(y0 + k) + x0;
        for (i = a; i < b; i++) {
            int v = s[i];
            if (v < 6) continue;
            if (fast && d[i] == 255) d[i] = pt->lut[v > 249 ? 16 : (v + 7) >> 4];
            else if (v > 249) span(x0 + i, y0 + k, 1, pt, c->m);
            else part(x0 + i, y0 + k, v, pt, c->m);
        }
    }
}

/* the clip cut by a path */
void clip_path(Clip *c, const Path *p, int eo)
{
    i32 b[4], x0, y0, x1, y1, wide, rows, y;
    Mask *m;
    if (!bounds(p, b)) {
        c->x1 = c->x0;
        return;
    }
    if (is_rect(p)) {
        snap(b[0], b[2], &x0, &x1), snap(b[1], b[3], &y0, &y1);
        c->x0 = MAX(c->x0, x0), c->y0 = MAX(c->y0, y0), c->x1 = MIN(c->x1, x1), c->y1 = MIN(c->y1, y1);
        return;
    }
    c->x0 = x0 = MAX(b[0] >> 8, c->x0), c->x1 = x1 = MIN((b[2] >> 8) + 1, c->x1);
    c->y0 = y0 = MAX(MAX(b[1] >> 8, c->y0), cv.y0), c->y1 = y1 = MIN(MIN((b[3] >> 8) + 1, c->y1), cv.y0 + cv.h);
    if (x0 >= x1 || y0 >= y1) return;
    wide = x1 - x0, rows = CELLS / (wide + 1);
    if (rows < 1) return;
    m = pool_alloc(&pg, sizeof *m + (wide + 7) / 8 * (y1 - y0));
    m->refs = 1, m->x0 = x0, m->y0 = y0, m->x1 = x1, m->y1 = y1, m->wb = (wide + 7) / 8;
    for (; y0 < y1; y0 += rows) {
        i32 n = MIN(rows, y1 - y0), *r = cell, x;
        edges(p, x0 << 8, y0 << 8, wide, n);
        for (y = y0; y < y0 + n; y++) {
            u8 *d = m->b + (y - m->y0) * m->wb;
            i32 s = 0;
            for (x = 0; x < wide; x++) {
                s += r[x], r[x] = 0;
                if (cover(s, eo) >= 100 && !(c->m && MASKED(c->m, x0 + x, y))) d[x >> 3] |= 0x80 >> (x & 7);
            }
            r[wide] = 0;
            r += wide + 1;
        }
    }
    c->m = m;                           /* (the old one is its saver's) */
}
