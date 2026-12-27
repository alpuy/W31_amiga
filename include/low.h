/* low.h - a screen of 240 lines or so (240p): the pixels are twice as high
   as wide, so what was made for square ones is drawn at half the height */
#ifndef LOW_H
#define LOW_H
#ifndef LOWSCR
#define LOWSCR (GetSystemMetrics(SM_CYSCREEN) < 350)
#define LOWH(n) (LOWSCR ? ((n) + 1) / 2 : (n))
#endif
/* lengths that go with the system font's lines (16 pixels, 9 here) */
#define LOWL(n) (LOWSCR ? ((n) * 9 + 8) / 16 : (n))
/* places kept in files and settings: always the 480-line screen's */
#define LOWIN(n) (LOWSCR && (n) != -1 ? (n) / 2 : (n))
#define LOWOUT(n) (LOWSCR && (n) != -1 ? (n) * 2 : (n))

/* An icon in Program Manager, File Manager, the Control Panel or as a
   minimised window. In 240p its 32 x 32 points are drawn as they are, each
   twice as wide (nothing is lost, as it would be at half the height); a
   Workbench icon has its real size there. The box is this big */
#define DESKICW (LOWSCR ? 64 : 32)
#define DESKICH 32
/* The box where Workbench icons stand too (Program Manager's groups with
   any, File Manager, the desktop's icons): in 480 lines theirs are twice as
   many as in the file, as the points are square here; Windows' icons are in
   the middle of its last 32 */
#define BIGICW 64
#define BIGICH (LOWSCR ? 32 : 52)
#define BIG_ICON(dc, x, y, h) desk_icon(dc, (x) + (BIGICW - DESKICW) / 2, (y) + BIGICH - DESKICH, h)
#define DESK_MARK 0x5265616CUL
extern void desk_icon(HDC dc, int x, int y, HICON h);  /* USER's icon.c */

/* n rows of STRIDE bytes made m, in place: again and again the row most
   like the one before it goes */
__attribute__((unused)) static void low_rows(unsigned char *p, int stride, int n, int m)
{
    static const unsigned char bits[16] = { 0, 1, 1, 2, 1, 2, 2, 3, 1, 2, 2, 3, 2, 3, 3, 4 };
    short d[128];
    int i, j, at;
    if (n > 128)
        return;
#define LOW_DIST(i) do { unsigned char *a = p + (long)(i) * stride, *b = a - stride; int c = 0; \
        for (j = 0; j < stride; j++) if (a[j] != b[j]) { unsigned char v = a[j] ^ b[j]; c += bits[v & 15] + bits[v >> 4]; } \
        d[i] = c + ((i) == 1 || (i) == n - 1 ? 8 : 0); } while (0)
    for (i = 1; i < n; i++)
        LOW_DIST(i);
    while (n > m) {
        long k, e;
        for (at = 1, i = 2; i < n; i++)
            if (d[i] < d[at] || (d[i] == d[at] && i * 2 <= n))
                at = i;
        if (at == n - 1 && n > 2)
            at--;                       /* (the last row is a frame) */
        e = (long)(n - 1) * stride;
        for (k = (long)at * stride; k < e; k++)
            p[k] = p[k + stride];
        for (i = at; i < n - 1; i++)
            d[i] = d[i + 1];
        n--;
        if (at < n)
            LOW_DIST(at);
    }
}

/* a bitmap of CELLS pictures one above the other, each made M rows high;
   the old one goes */
__attribute__((unused)) static HBITMAP low_bitmap(HBITMAP h, int cells, int m)
{
    BITMAP bm;
    HGLOBAL g;
    HBITMAP r = 0;
    int st, ch, i;
    long k;
    if (!h || !GetObject(h, sizeof bm, (LPSTR)&bm))
        return h;
    st = bm.bmWidthBytes * bm.bmPlanes, ch = bm.bmHeight / cells;
    if (ch <= m)
        return h;
    g = GlobalAlloc(GMEM_MOVEABLE, (long)st * bm.bmHeight);
    if (g) {
        unsigned char *p = (unsigned char *)GlobalLock(g);
        GetBitmapBits(h, (long)st * bm.bmHeight, (LPSTR)p);
        for (i = 0; i < cells; i++) {
            unsigned char *s = p + (long)i * ch * st, *t = p + (long)i * m * st;
            low_rows(s, st, ch, m);
            for (k = 0; k < (long)m * st; k++)
                t[k] = s[k];
        }
        r = CreateBitmap(bm.bmWidth, m * cells, bm.bmPlanes, bm.bmBitsPixel, (LPSTR)p);
        GlobalUnlock(g);
        GlobalFree(g);
    }
    if (!r)
        return h;
    DeleteObject(h);
    return r;
}
#endif
