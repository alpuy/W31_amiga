/*
 * deskpap.c - the desktop's pattern and wallpaper: WIN.INI [desktop]
 * Pattern (eight numbers, a line each, or "(None)"), Wallpaper (a .BMP
 * file, "(None)") and TileWallPaper; 3.1 SDK, SystemParametersInfo's
 * SPI_SETDESKPATTERN and SPI_SETDESKWALLPAPER.
 *
 * The wallpaper is kept as a bitmap of the screen's kind, so a repaint is
 * one blit. A picture too large for the memory there is, or no picture, is
 * no wallpaper; one not tiled is in the middle.
 */
#include "user.h"

static BOOL loaded;
static HBITMAP pat_bm, wall;
static int wcx, wcy;
static BOOL tile;

static void set_pattern(LPCSTR s)
{
    WORD bits[8];
    int i, v;
    if (pat_bm)
        DeleteObject(pat_bm);
    pat_bm = 0;
    for (i = 0; i < 8; i++) {
        while (*s == ' ' || *s == ',')
            s++;
        if (*s < '0' || *s > '9')
            break;
        for (v = 0; *s >= '0' && *s <= '9'; s++)
            v = v * 10 + *s - '0';
        bits[i] = (WORD)(v << 8);       /* a line is a word, its first byte the picture's */
    }
    if (i < 8)
        return;
    pat_bm = CreateBitmap(8, 8, 1, 1, bits);
    if (pat_bm)
        G_MAKEOBJECTPRIVATE(pat_bm, TRUE);
}

/* the .BMP file as a bitmap for the screen */
static HBITMAP load_bmp(LPCSTR name)
{
    OFSTRUCT of;
    HFILE f = OpenFile(name, &of, OF_READ | OF_SHARE_DENY_NONE);
    BYTE head[14];
    HGLOBAL g = 0;
    BYTE *p;
    LPBITMAPINFOHEADER bi;
    HBITMAP bm = 0;
    HDC dc;
    long size, at, off, n;
    if (f == HFILE_ERROR)
        return 0;
    size = _llseek(f, 0, 2) - 14;
    _llseek(f, 0, 0);
    if (size > 40 && _lread(f, head, 14) == 14 && head[0] == 'B' && head[1] == 'M')
        g = GlobalAlloc(GMEM_MOVEABLE, size);
    p = g ? (BYTE *)GlobalLock(g) : NULL;
    for (at = 0; p && at < size; at += n) {
        n = size - at > 0x4000 ? 0x4000 : size - at;
        if (_lread(f, p + at, (UINT)n) != (UINT)n) {
            GlobalUnlock(g);
            p = NULL;
        }
    }
    _lclose(f);
    if (!p) {
        if (g)
            GlobalFree(g);
        return 0;
    }
    bi = (LPBITMAPINFOHEADER)p;
    LE32S(p, 1);
    off = ((long)head[13] << 24 | (long)head[12] << 16 | head[11] << 8 | head[10]) - 14;
    if (bi->biSize >= 40 && bi->biSize < (DWORD)size && off >= 40 && off < size) {
        LE32S(p, 1);
        LE_BMIH(p);
        n = ((bi->biWidth * bi->biPlanes * bi->biBitCount + 31) >> 5 << 2) * bi->biHeight;
        if (bi->biWidth > 0 && bi->biHeight > 0 && bi->biWidth <= 2048 && bi->biHeight <= 2048 &&
            (bi->biCompression || n <= size - off) && (dc = GetDC(NULL)) != 0) {
            bm = CreateCompatibleBitmap(dc, (int)bi->biWidth, (int)bi->biHeight);
            if (bm && !SetDIBits(dc, bm, 0, (UINT)bi->biHeight, p + off, (LPBITMAPINFO)bi, DIB_RGB_COLORS)) {
                DeleteObject(bm);
                bm = 0;
            }
            if (bm) {
                wcx = (int)bi->biWidth, wcy = (int)bi->biHeight;
                G_MAKEOBJECTPRIVATE(bm, TRUE);
            }
            ReleaseDC(NULL, dc);
        }
    }
    GlobalUnlock(g);
    GlobalFree(g);
    return bm;
}

static BOOL set_wallpaper(LPCSTR name)
{
    if (wall)
        DeleteObject(wall);
    wall = 0;
    tile = GetProfileInt("desktop", "TileWallPaper", 0) != 0;
    if (!name[0] || !lstrcmpi(name, "(None)"))
        return TRUE;
    wall = load_bmp(name);
    return wall != 0;
}

static void load(void)
{
    char s[160];
    if (loaded)
        return;
    loaded = TRUE;
    GetProfileString("desktop", "Pattern", "(None)", s, sizeof s);
    set_pattern(s);
    GetProfileString("desktop", "Wallpaper", "(None)", s, sizeof s);
    set_wallpaper(s);
}

/* SPI_SETDESKPATTERN (ini TRUE: WIN.INI's) and SPI_SETDESKWALLPAPER */
BOOL deskpap_set(BOOL paper, BOOL ini, LPCSTR s)
{
    char b[160];
    BOOL r = TRUE;
    load();
    if (ini || !s) {
        GetProfileString("desktop", paper ? "Wallpaper" : "Pattern", "(None)", b, sizeof b);
        s = b;
    }
    if (paper)
        r = set_wallpaper(s);
    else
        set_pattern(s);
    RedrawWindow(hwndDesktop, NULL, 0, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
    return r;
}

/* the desktop's WM_ERASEBKGND: the pattern, or the colour, and the
   wallpaper over it. dc's brush origin is the screen's corner. */
void deskpap_paint(HDC dc, const RECT *rc)
{
    RECT c;
    HBRUSH br, old;
    int x, y, x0, y0, x1, y1;
    load();
    if (GetClipBox(dc, &c) == NULLREGION)
        return;
    if (!wall || !tile) {
        br = pat_bm ? CreatePatternBrush(pat_bm) : 0;
        if (br) {                       /* its 1 bits black, 0 the desktop's colour */
            COLORREF t = SetTextColor(dc, GetSysColor(COLOR_BACKGROUND));
            COLORREF b = SetBkColor(dc, GetSysColor(COLOR_WINDOWTEXT));
            old = SelectObject(dc, br);
            PatBlt(dc, rc->left, rc->top, rc->right - rc->left, rc->bottom - rc->top, PATCOPY);
            SelectObject(dc, old);
            SetTextColor(dc, t);
            SetBkColor(dc, b);
            DeleteObject(br);
        } else {
            old = SelectObject(dc, sysbrush[COLOR_BACKGROUND]);
            PatBlt(dc, rc->left, rc->top, rc->right - rc->left, rc->bottom - rc->top, PATCOPY);
            SelectObject(dc, old);
        }
    }
    if (wall) {
        HDC m = CreateCompatibleDC(dc);
        HBITMAP o;
        if (!m)
            return;
        o = SelectObject(m, wall);
        if (tile)
            x0 = c.left - c.left % wcx, y0 = c.top - c.top % wcy, x1 = c.right, y1 = c.bottom;
        else {
            x0 = (rc->right - wcx) / 2, y0 = (rc->bottom - wcy) / 2;
            x1 = x0 + 1, y1 = y0 + 1;
        }
        for (y = y0; y < y1; y += wcy)
            for (x = x0; x < x1; x += wcx) {
                /* only what shows */
                int l = max(x, c.left), t = max(y, c.top), r = min(x + wcx, c.right), b = min(y + wcy, c.bottom);
                if (l < r && t < b)
                    BitBlt(dc, l, t, r - l, b - t, m, l - x, t - y, SRCCOPY);
            }
        SelectObject(m, o);
        DeleteDC(m);
    }
}
