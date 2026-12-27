/*
 * bitmap.c - w16 File Manager: the strip of small pictures (resource 100,
 * w16's own art from tools/mkwfbmp.py; layout there).
 *
 * The pictures stand on pure blue (rows 0-15, for selected lines) and pure
 * magenta (rows 16-31); those two colours of the bitmap's colour table are
 * replaced, when it is loaded, by the nearest solid colours to the
 * highlight and window colours (observed: the pictures take those colours
 * on 3.1, WF1; the original imports GetNearestColor and CreateDIBitmap).
 * It is loaded again when the system colours change.
 */
#include "winfile.h"

HBITMAP g_strip;
static HDC strip_dc;
static HBITMAP strip_old;

static DWORD rgbq(COLORREF c)
{
    /* COLORREF 00BBGGRR to RGBQUAD bytes B, G, R, 0 */
    return ((DWORD)GetBValue(c) << 24) | ((DWORD)GetGValue(c) << 16) | ((DWORD)GetRValue(c) << 8);
}

/* the strip at half the height: lines, selected lines, drives */
static HBITMAP low_strip(HDC dc, HBITMAP h)
{
    static const int from[3][2] = { { 0, 16 }, { 16, 16 }, { 32, 14 } };
    BITMAP bm;
    HBITMAP all, part, o1, o2;
    HDC a, b;
    int i, y = 0;
    if (!h || !GetObject(h, sizeof bm, (LPSTR)&bm) || bm.bmHeight < 46)
        return h;
    all = CreateCompatibleBitmap(dc, bm.bmWidth, 2 * CY_BM + CY_DRIVEBM);
    a = CreateCompatibleDC(dc), b = CreateCompatibleDC(dc);
    o1 = SelectObject(b, all);
    for (i = 0; i < 3; i++) {
        int x, w, n = i == 2 ? CX_DRIVEBM : CX_BM, m = i == 2 ? CY_DRIVEBM : CY_BM;
        /* each picture its own rows */
        for (x = 0; x < bm.bmWidth; x += n) {
            HDC c = CreateCompatibleDC(dc);
            w = x + n > bm.bmWidth ? bm.bmWidth - x : n;
            part = CreateCompatibleBitmap(dc, w, from[i][1]);
            o2 = SelectObject(c, part);
            SelectObject(a, h);
            BitBlt(c, 0, 0, w, from[i][1], a, x, from[i][0], SRCCOPY);
            SelectObject(c, o2);
            part = low_bitmap(part, 1, m);
            o2 = SelectObject(c, part);
            BitBlt(b, x, y, w, m, c, 0, 0, SRCCOPY);
            SelectObject(c, o2);
            DeleteObject(part);
            DeleteDC(c);
        }
        y += m;
    }
    SelectObject(b, o1);
    DeleteDC(a);
    DeleteDC(b);
    DeleteObject(h);
    return all;
}

void bm_load(void)
{
    HRSRC r;
    HGLOBAL h;
    LPBITMAPINFOHEADER src;
    HGLOBAL copy;
    LPBITMAPINFOHEADER bi;
    DWORD FAR *pal;
    DWORD size;
    int ncol, i;
    HDC dc;
    COLORREF hi, win;

    bm_free();
    r = FindResource(g_hinst, MAKEINTRESOURCE(IDB_STRIP), RT_BITMAP);
    if (!r)
        return;
    h = LoadResource(g_hinst, r);
    src = (LPBITMAPINFOHEADER)LockResource(h);
    if (!src)
        return;
    size = SizeofResource(g_hinst, r);
    copy = GlobalAlloc(GMEM_MOVEABLE, size);
    bi = copy ? (LPBITMAPINFOHEADER)GlobalLock(copy) : NULL;
    if (bi)
        hmemcpy(bi, src, size);
    UnlockResource(h);
    FreeResource(h);
    if (!bi) {                          /* no memory: no pictures */
        if (copy)
            GlobalFree(copy);
        return;
    }

    dc = GetDC(NULL);
    hi = GetNearestColor(dc, GetSysColor(COLOR_HIGHLIGHT));
    win = GetNearestColor(dc, GetSysColor(COLOR_WINDOW));
    ncol = bi->biClrUsed ? (int)bi->biClrUsed : 1 << bi->biBitCount;
    pal = (DWORD FAR *)((LPBYTE)bi + bi->biSize);
    for (i = 0; i < ncol; i++) {
        DWORD c = pal[i] & 0xFFFFFF00L;  /* bytes B, G, R, 0 */
        if (c == 0xFF000000L)               /* pure blue */
            pal[i] = rgbq(hi);
        else if (c == 0xFF00FF00L)          /* pure magenta */
            pal[i] = rgbq(win);
    }
    g_strip = CreateDIBitmap(dc, bi, CBM_INIT, (LPBYTE)(pal + ncol),
                             (LPBITMAPINFO)bi, DIB_RGB_COLORS);
    if (LOWSCR)
        g_strip = low_strip(dc, g_strip);
    if (g_strip) {
        strip_dc = CreateCompatibleDC(dc);
        if (strip_dc) {
            strip_old = SelectObject(strip_dc, g_strip);
        } else {
            DeleteObject(g_strip);
            g_strip = NULL;
        }
    }
    ReleaseDC(NULL, dc);
    GlobalUnlock(copy);
    GlobalFree(copy);
}

void bm_free(void)
{
    if (strip_dc) {
        SelectObject(strip_dc, strip_old);
        DeleteDC(strip_dc);
        strip_dc = NULL;
    }
    if (g_strip) {
        DeleteObject(g_strip);
        g_strip = NULL;
    }
}

void bm_draw(HDC dc, int x, int y, int pic, BOOL hilite)
{
    if (strip_dc)
        BitBlt(dc, x, y, CX_BM, CY_BM, strip_dc, pic * CX_BM, hilite ? 0 : CY_BM, SRCCOPY);
}

void bm_draw_drive(HDC dc, int x, int y, int pic)
{
    if (strip_dc)
        BitBlt(dc, x, y, CX_DRIVEBM, CY_DRIVEBM, strip_dc, pic * CX_DRIVEBM, 2 * CY_BM, SRCCOPY);
}
