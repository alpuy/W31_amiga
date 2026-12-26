/*
 * ablit.c - the screen drawn with the Amiga's blitter.
 *
 * The screen is one bitmap in chip memory, its four planes interleaved line
 * by line, so one blit of 4 h lines moves a rectangle in all its planes.
 * Every function here returns 0 when it leaves the work to the processor:
 * no blitter, a case it cannot do, or one too small to be worth it.
 *
 * Blits run while the processor goes on (from fast memory). bl_sync() waits
 * for the last one; it comes before the processor touches the screen.
 *
 * Channels: A is the mask of the rectangle's edges (or, with no edges to
 * keep, the source), B the source or a constant pattern, C the screen as it
 * was, D the screen. (Amiga Hardware Reference Manual, "Blitter Hardware".)
 */
#include "vga.h"

int bl_mode;                            /* 0 off, 1 when it is faster, 2 whenever possible */
static BYTE pending;
static long ring;                       /* the next free byte of scr.chip */

#define UA 0x800
#define UB 0x400
#define UC 0x200
#define UD 0x100

void bl_init(void)
{
    bl_mode = scr.chipsize ? GetPrivateProfileInt("Amiga", "Blitter", 1, "system.ini") : 0;
}

void bl_sync(void)
{
    if (pending) {
        sys->blit_wait();
        pending = 0;
    }
}

static void go(SYSBLIT *b, long n)
{
    if (n) {
        sys->blit(b, n);
        pending = 1;
    }
}

/* scr.chip is used round and round. room(): the next n bytes, and the masks
   of the four blits that may go with them, will be free ones; chip(): takes
   n of them, long aligned */
#define MASKS 400
static void room(long n)
{
    if (ring + n + MASKS > scr.chipsize) {
        bl_sync();
        ring = 0;
    }
}
static BYTE *chip(long n)
{
    BYTE *p = scr.chip + ring;
    ring += (n + 3) & ~3L;
    return p;
}

/* the logic function: outside the mask (A 0) the screen, inside it rop of
   the pattern bit p, the source and the screen; s1, s0: what a source's
   1 and 0 stand for */
static BYTE minterm(BYTE rop, int p, int s1, int s0)
{
    int i, r = 0;
    for (i = 0; i < 8; i++) {
        int c = i & 1, s = i & 2 ? s1 : s0;
        if (i & 4 ? (rop >> (p << 2 | s << 1 | c)) & 1 : c)
            r |= 1 << i;
    }
    return (BYTE)r;
}

#define USES_C(m) (((m) >> 4 & 5) != ((m) >> 5 & 5))    /* inside the mask */

/* the words of [x, x + w) and the masks of the first and the last */
typedef struct { int w0, w1, n; WORD fm, lm; } SPAN;
static void span(SPAN *s, int x, int w)
{
    int e = x + w - 1;
    s->w0 = x >> 4, s->w1 = e >> 4, s->n = s->w1 - s->w0 + 1;
    s->fm = (WORD)(0xFFFFU >> (x & 15));
    s->lm = (WORD)(0xFFFFU << (15 - (e & 15)));
}

/* a rectangle through rop with a pattern (pat[plane][row], NULL: 0) */
int bl_fill(int x, int y, int w, int h, BYTE rop, BYTE pat[4][8])
{
    static SYSBLIT q[32];
    SPAN s;
    int p, k, per = 1, n = 0, same = 1;
    BYTE m0, m1;
    WORD con0;
    BYTE *d;
    if (!bl_mode)
        return 0;
    if (pat)
        for (p = 0; p < 4; p++) {
            /* the rows as two long words: after how many they repeat */
            DWORD u = ((DWORD *)pat[p])[0], v = ((DWORD *)pat[p])[1];
            int q = u != v ? 8 : (u >> 16) != (u & 0xFFFF) ? 4 : (BYTE)(u >> 8) != (BYTE)u ? 2 : 1;
            if (q > per)
                per = q;
            if (u != *(DWORD *)pat[0] || q > 1)
                same = 0;
        }
    span(&s, x, w);
    if (bl_mode == 1 && (long)s.n * h < BL_FILL * per)
        return 0;
    if (h < per)
        per = 8;                        /* (some rows' blits are empty) */
    /* B's bit is the pattern's */
    m0 = minterm(rop, 0, 0, 0), m1 = minterm(rop, 1, 0, 0);
    con0 = (WORD)((m1 & 0xCC) | (m0 & 0x33));
    if (con0 == 0xAA)
        return 1;                       /* leaves the screen as it is */
    con0 |= UD;
    if (s.fm != 0xFFFF || s.lm != 0xFFFF || USES_C(m0) || USES_C(m1))
        con0 |= UC;
    d = scr.planes + (long)y * 4 * scr.rowbytes + s.w0 * 2;
    /* one blit for all the planes when they are alike */
    for (p = 0; p < (same ? 1 : 4); p++)
        for (k = 0; k < per && k < h; k++) {
            BYTE v = pat ? pat[p][(y + k) & 7] : 0;
            SYSBLIT *b = &q[n];
            b->con0 = con0;
            b->con1 = 0;
            b->afwm = s.fm, b->alwm = s.lm;
            b->adat = 0xFFFF, b->bdat = (WORD)(v << 8 | v), b->cdat = 0;
            b->a = b->b = 0;
            b->c = b->d = d + (k * 4 + p) * (int)scr.rowbytes;
            b->amod = b->bmod = 0;
            b->cmod = b->dmod = (short)(scr.rowbytes * (same ? 1 : 4 * per) - s.n * 2);
            b->w = s.n;
            b->h = same ? h * 4 : per == 1 ? h : (h - k + per - 1) / per;
            n++;
        }
    go(q, n);
    return 1;
}

/* What moves: nl lines of a source src (its line of the first one), bits
   sx on, smod bytes from line to line, to the screen's lines from d0, dmod
   bytes apart. cop: the blit's logic function; dir: 1 forwards, -1
   backwards, 0 either. Fills in b; 0 if it cannot be one blit. */
static int plan(SYSBLIT *b, BYTE *d0, int dx, long dstep, BYTE *src, int sx, long sstep, int w, int nl,
                BYTE cop, int dir)
{
    SPAN s;
    int off = sx - (dx & 15), sw = off >> 4, sh = off & 15, desc, ext = 0, n, i, try;
    long di, si;
    span(&s, dx, w);
    for (try = 0;; try++) {
        desc = dir ? dir < 0 : try & 1;
        /* a shifted source needs the word before its first (backwards:
           after its last) unless the first word's pixels have no part of
           it; then the blit is a word wider, which the mask leaves out */
        ext = sh && (desc ? (((dx + w - 1) & 15) + sh >= 16) : ((dx & 15) + sh < 16));
        if (!ext)
            break;
        /* never past the line's end: the blitter reads the next line's
           word before the last one of this is written */
        if ((dir || try > 1) && (desc ? s.w1 + 1 < scr.rowbytes / 2 : s.w0 > 0))
            break;
        if (dir || try > 2)
            return 0;
    }
    n = s.n + ext;
    if (desc) {
        di = s.w1 + ext;
        si = sw + s.n - 1 + ext;
        b->con1 = (WORD)(sh << 12 | 2);
        dstep = -dstep, sstep = -sstep;
        d0 -= dstep * (nl - 1), src -= sstep * (nl - 1);
    } else {
        di = s.w0 - ext;
        si = sw + (sh && !ext ? 1 : 0);
        b->con1 = (WORD)(((16 - sh) & 15) << 12);
    }
    b->c = b->d = d0 + di * 2;
    b->b = src + si * 2;
    /* backwards, the modulo is subtracted too */
    b->dmod = b->cmod = (short)((desc ? -dstep : dstep) - n * 2);
    b->bmod = (short)((desc ? -sstep : sstep) - n * 2);
    b->a = 0, b->amod = 0;
    b->adat = 0xFFFF, b->bdat = b->cdat = 0;
    b->w = n, b->h = nl;
    b->con0 = (WORD)(cop | UB | UC | UD);
    b->afwm = desc ? s.lm : s.fm, b->alwm = desc ? s.fm : s.lm;
    if (ext) {
        WORD *m = (WORD *)chip(n * 2L);
        b->a = desc ? m + n - 1 : m;
        b->amod = (short)(-n * 2);
        b->con0 |= UA;
        b->afwm = b->alwm = 0xFFFF;
        for (i = 0; i < n; i++)
            m[i] = 0xFFFF;
        if (desc)
            m[n - 1] = 0, m[n - 2] = s.lm, m[0] &= s.fm;
        else
            m[0] = 0, m[1] = s.fm, m[n - 1] &= s.lm;
    } else if (!USES_C(cop) && s.fm == 0xFFFF && s.lm == 0xFFFF) {
        /* whole words, copied: the source on A, two cycles a word less */
        b->a = b->b, b->amod = b->bmod, b->b = 0, b->bmod = 0;
        b->con0 = (WORD)((b->con1 & 0xF000) | UA | UD | ((cop & 0x40) ? 0xF0 : 0) | ((cop & 0x10) ? 0x0F : 0));
        b->con1 &= 0x0FFF;
    }
    return 1;
}

/* the pattern's bit in each plane, if it is one colour */
static int solid(BYTE pat[4][8], int *idx)
{
    int p, k, c = 0;
    if (pat)
        for (p = 0; p < 4; p++) {
            for (k = 0; k < 8; k++)
                if (pat[p][k] != pat[p][0])
                    return 0;
            if (pat[p][0] == 0xFF)
                c |= 1 << p;
            else if (pat[p][0])
                return 0;
        }
    *idx = c;
    return 1;
}

/* four planes from src: at once, or one by one when the pattern differs */
static int planes4(BYTE *src, long sline, int sx, int dx, int dy, int w, int h, BYTE rop,
                   BYTE pat[4][8], int dir)
{
    static SYSBLIT q[4];
    int c, p, n = 0;
    BYTE *d = scr.planes + (long)dy * 4 * scr.rowbytes;
    if (!solid(pat, &c))
        return 0;
    if (c == 0 || c == 15) {
        if (!plan(&q[0], d, dx, scr.rowbytes, src, sx, sline, w, h * 4, minterm(rop, c & 1, 1, 0), dir))
            return 0;
        go(q, 1);
        return 1;
    }
    for (p = 0; p < 4; p++, n++)
        if (!plan(&q[n], d + p * scr.rowbytes, dx, 4 * scr.rowbytes, src + p * sline, sx, 4 * sline, w, h,
                  minterm(rop, (c >> p) & 1, 1, 0), dir))
            return 0;
    go(q, n);
    return 1;
}

/* screen to screen */
int bl_copy(int dx, int dy, int sx, int sy, int w, int h, BYTE rop, BYTE pat[4][8])
{
    int dir = 0;
    if (!bl_mode || (bl_mode == 1 && (long)((w >> 4) + 1) * h < BL_COPY))
        return 0;
    room(0);
    /* one over the other: from the end that is not overwritten first */
    if (dy < sy + h && sy < dy + h && dx < sx + w + 32 && sx < dx + w + 32)
        dir = dy > sy || (dy == sy && dx > sx) ? -1 : 1;
    return planes4(scr.planes + (long)sy * 4 * scr.rowbytes, scr.rowbytes, sx, dx, dy, w, h, rop, pat, dir);
}

/* a colour bitmap in any memory to the screen */
int bl_color(SURF *S, int sx, int sy, int dx, int dy, int w, int h, BYTE rop, BYTE pat[4][8])
{
    int c, p, y, n, b0 = (sx >> 4) * 2, nb = (((sx + w - 1) >> 4) + 1) * 2 - b0;
    long max;
    if (!bl_mode || !solid(pat, &c) || (bl_mode == 1 && (long)(nb >> 1) * h < BL_COLOR))
        return 0;
    for (max = (scr.chipsize / 2) / (nb * 4L); h > 0; h -= n, sy += n, dy += n) {
        BYTE *m, *q;
        n = h < max ? h : (int)max;
        room(nb * 4L * n);
        q = m = chip(nb * 4L * n);
        for (y = 0; y < n; y++)
            for (p = 0; p < 4; p++, q += nb)
                memcpyf(q, surf_line(S, sy + y, p) + b0, nb);
        if (!planes4(m, nb, sx & 15, dx, dy, w, n, rop, pat, 0))
            return 0;                   /* (the first piece: the others are like it) */
    }
    return 1;
}

/* one plane, already in chip memory (chip lines of nb bytes, the first
   pixel sx bits in): its 1 bits c1, its 0 bits c0 (-1: the screen as is) */
static int mono(BYTE *m, int nb, int sx, int dx, int dy, int w, int h, BYTE rop, int pc, int c1, int c0)
{
    static SYSBLIT q[4];
    int p, n = 0;
    BYTE t;
    for (p = 0; p < 4; p++) {
        int pb = (pc >> p) & 1;
        t = minterm(rop, pb, (c1 >> p) & 1, (c0 >> p) & 1);
        if (c0 < 0)
            t = (BYTE)((t & 0xCF) | 0x20);      /* where B is 0, C */
        if (t == 0xAA)
            continue;
        if (!plan(&q[n], scr.planes + ((long)dy * 4 + p) * scr.rowbytes, dx, 4 * scr.rowbytes,
                  m, sx, nb, w, h, t, 0))
            return 0;
        n++;
    }
    go(q, n);
    return 1;
}

/* a monochrome bitmap in any memory: 1 bits bg, 0 bits fg */
int bl_mono(SURF *S, int sx, int sy, int dx, int dy, int w, int h, BYTE rop, BYTE pat[4][8], int fg, int bg)
{
    int c, y, n, b0 = (sx >> 4) * 2, nb = (((sx + w - 1) >> 4) + 1) * 2 - b0;
    long max;
    if (!bl_mode || !solid(pat, &c) || (bl_mode == 1 && (long)(nb >> 1) * h < BL_MONO))
        return 0;
    for (max = (scr.chipsize / 2) / nb; h > 0; h -= n, sy += n, dy += n) {
        BYTE *m, *q;
        n = h < max ? h : (int)max;
        room((long)nb * n);
        q = m = chip((long)nb * n);
        for (y = 0; y < n; y++, q += nb)
            memcpyf(q, surf_line(S, sy + y, 0) + b0, nb);
        if (!mono(m, nb, sx & 15, dx, dy, w, n, rop, c, bg, fg))
            return 0;
    }
    return 1;
}

/* text: a buffer for h lines of nb bytes (even), or NULL; then its 1 bits
   in fg, the others in bg (-1: transparent) */
BYTE *bl_textbuf(int nb, int h)
{
    if (!bl_mode || (long)nb * h > scr.chipsize / 2 || (bl_mode == 1 && (long)(nb >> 1) * h < BL_TEXT))
        return 0;
    room((long)nb * h);
    return chip((long)nb * h);
}
int bl_text(BYTE *m, int nb, int sx, int dx, int dy, int w, int h, int fg, int bg)
{
    return mono(m, nb, sx, dx, dy, w, h, 0xCC, 0, fg, bg);
}
