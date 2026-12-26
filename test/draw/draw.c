/* draw.c - random drawing (DRAW.EXE, tools/drawtest.sh): the same with the
   blitter and without must leave the same screen; and, with [Bench] Time=1
   in SYSTEM.INI, how long the usual operations take, into C:\BENCH.TXT */
#include <windows.h>
static DWORD seed;
static int rnd(int n) { seed = seed * 1103515245L + 12345; return (int)((seed >> 16) % (unsigned)n); }
static const DWORD rops[] = { SRCCOPY, SRCCOPY, SRCCOPY, SRCAND, SRCINVERT, SRCPAINT, NOTSRCCOPY, SRCERASE,
    MERGECOPY, 0x00B8074AL, 0x00E20746L, 0x00BB0226L, 0x00FB0A09L };
static const DWORD prop[] = { PATCOPY, PATCOPY, PATINVERT, DSTINVERT, BLACKNESS, WHITENESS, 0x00A000C9L, 0x00FA0089L };
static const COLORREF col[] = { RGB(0,0,0), RGB(255,255,255), RGB(192,192,192), RGB(0,128,128), RGB(0,0,128),
    RGB(255,0,0), RGB(128,128,128), RGB(90,140,200), RGB(255,255,0) };
static HDC s, mc, mm;
static HBRUSH br[14];
static void setup(HINSTANCE hi)
{
    int i;
    HBITMAP c, m;
    static WORD pat[8] = { 0x11, 0x22, 0x44, 0x88, 0xF0, 0x0F, 0xCC, 0x33 };
    s = GetDC(0);
    mc = CreateCompatibleDC(s), mm = CreateCompatibleDC(s);
    c = CreateCompatibleBitmap(s, 400, 200), m = CreateBitmap(400, 200, 1, 1, NULL);
    SelectObject(mc, c), SelectObject(mm, m);
    for (i = 0; i < 9; i++) br[i] = CreateSolidBrush(col[i]);
    br[9] = CreatePatternBrush(CreateBitmap(8, 8, 1, 1, pat));
    for (i = 10; i < 14; i++) br[i] = CreateHatchBrush(i - 10, col[i - 5]);
    for (i = 0; i < 60; i++) {
        int x = rnd(380), y = rnd(190);
        SelectObject(mc, br[i % 9]);
        PatBlt(mc, x, y, rnd(90) + 1, rnd(60) + 1, PATCOPY);
        PatBlt(mm, x, y, rnd(90) + 1, rnd(60) + 1, i & 1 ? WHITENESS : BLACKNESS);
        TextOut(mc, y, x / 2, "Memory bitmap", 13), TextOut(mm, y, x / 2, "Mono bitmap", 11);
    }
}
static void clip(void)
{
    if (rnd(4)) SelectClipRgn(s, NULL);
    else {
        int x = rnd(500), y = rnd(400);
        HRGN r = CreateRectRgn(x, y, x + 40 + rnd(400), y + 20 + rnd(300));
        SelectClipRgn(s, r), DeleteObject(r);
    }
}
static void one(void)
{
    int w = rnd(3) ? rnd(200) + 1 : rnd(700) + 1, h = rnd(3) ? rnd(40) + 1 : rnd(480) + 1;
    int x = rnd(5) ? rnd(680) - 30 : 0, y = rnd(500) - 20;
    static const char t[] = "The quick brown fox jumps over the lazy dog 0123456789 - blitter and processor";
    SetTextColor(s, col[rnd(9)]), SetBkColor(s, col[rnd(9)]), SetBkMode(s, rnd(2) + 1);
    SelectObject(s, br[rnd(14)]);
    switch (rnd(8)) {
    case 0: case 1: PatBlt(s, x, y, w, h, prop[rnd(8)]); break;
    case 2: BitBlt(s, x, y, w, h, s, x + rnd(41) - 20, y + rnd(41) - 20, rops[rnd(13)]); break;
    case 3: BitBlt(s, x, y, w, h, s, rnd(640), rnd(480), rops[rnd(13)]); break;
    case 4: BitBlt(s, x, y, w, h, mc, rnd(400), rnd(200), rops[rnd(13)]); break;
    case 5: BitBlt(s, x, y, w, h, mm, rnd(400), rnd(200), rops[rnd(13)]); break;
    case 6: SelectObject(s, GetStockObject(rnd(8) + 10)); TextOut(s, x, y, t, rnd(76) + 1); break;
    case 7: if (rnd(2)) Rectangle(s, x, y, x + w, y + h); else Ellipse(s, x, y, x + w, y + h);
            BitBlt(mc, rnd(300), rnd(100), 90, 50, s, x, y, SRCCOPY);
            BitBlt(mm, rnd(300), rnd(100), 90, 50, s, x, y, SRCCOPY); break;
    }
}
static HFILE out;
static int only, tn;
#define T(name, count, ...) if (++tn == only || !only) do { DWORD t0 = GetTickCount(), t1; long i, n = only ? 40 : count; char b[80]; \
    for (i = 0; i < n; i++) { __VA_ARGS__; } GetPixel(s, 0, 0); t1 = GetTickCount() - t0; \
    wsprintf(b, "%-22s %6lu us\r\n", (LPSTR)name, t1 * 1000 / n); _lwrite(out, b, lstrlen(b)); } while (0)
static void fill(int x, int y, int w, int h, int b) { SelectObject(s, br[b]); PatBlt(s, x, y, w, h, PATCOPY); }
static void bench(void)
{
    static const char t[] = "The quick brown fox jumps over the lazy dog.";
    HICON ic = LoadIcon(0, IDI_EXCLAMATION);
    only = GetPrivateProfileInt("Bench", "Only", 0, "system.ini");
    out = _lcreat("C:\\BENCH.TXT", 0);
    {
        char b[80];
        wsprintf(b, "code %lx memory %lx\r\n", (DWORD)bench, (DWORD)GlobalLock(GlobalAlloc(GPTR, 40000L)));
        _lwrite(out, b, lstrlen(b));
    }
    T("100000 register loops", 3, { register long k; for (k = 0; k < 100000L; k++) __asm__ volatile("add.l %%d0,%%d0" : : : "d0", "cc"); });
    T("read 200 KB memory", 5, { static DWORD m[1000]; register long k; register long j; register DWORD v; for (j = 0; j < 50; j++) for (k = 0; k < 1000; k++) v = ((volatile DWORD *)m)[k]; });
    SelectClipRgn(s, NULL);
    SetTextColor(s, 0), SetBkColor(s, RGB(255,255,255)), SetBkMode(s, OPAQUE);
    T("fill screen white", 10, fill(0, 0, 640, 480, 1));
    T("fill screen gray", 10, fill(0, 0, 640, 480, 2));
    T("fill screen dither", 5, fill(0, 0, 640, 480, 7));
    T("fill 300x200 gray", 30, fill(33, 40, 300, 200, 2));
    T("fill 100x20 gray", 100, fill(33, 40, 100, 20, 2));
    T("fill 100x60 gray", 60, fill(33, 40, 100, 60, 2));
    T("fill 60x18 gray", 100, fill(33, 40, 60, 18, 2));
    T("fill 16x16 gray", 200, fill(33, 40, 16, 16, 2));
    T("fill 100x1 gray", 200, fill(33, 40, 100, 1, 2));
    T("fill 100x2 gray", 200, fill(33, 40, 100, 2, 2));
    T("fill 1x100 gray", 200, fill(33, 40, 1, 100, 2));
    T("fill 2x10 gray", 200, fill(33, 40, 2, 10, 2));
    T("copy 8x8", 100, BitBlt(s, 65, 43, 8, 8, s, 260, 140, SRCCOPY));
    T("invert 200x16", 100, PatBlt(s, 37, 40, 200, 16, DSTINVERT));
    T("scroll 600x400 by 16", 10, BitBlt(s, 8, 8, 600, 400, s, 8, 24, SRCCOPY));
    T("move 400x300 by 5,3", 10, BitBlt(s, 65, 43, 400, 300, s, 60, 40, SRCCOPY));
    T("copy 100x20 shifted", 60, BitBlt(s, 65, 43, 100, 20, s, 260, 140, SRCCOPY));
    T("copy 32x32 shifted", 60, BitBlt(s, 65, 43, 32, 32, s, 260, 140, SRCCOPY));
    T("bitmap 300x150", 20, BitBlt(s, 65, 43, 300, 150, mc, 7, 5, SRCCOPY));
    T("bitmap 300x150 xor", 20, BitBlt(s, 65, 43, 300, 150, mc, 7, 5, SRCINVERT));
    T("bitmap 32x32 xor", 60, BitBlt(s, 65, 43, 32, 32, mc, 7, 5, SRCINVERT));
    T("mono 300x150", 20, BitBlt(s, 65, 43, 300, 150, mm, 7, 5, SRCCOPY));
    T("mono 32x32 and", 60, BitBlt(s, 65, 43, 32, 32, mm, 7, 5, SRCAND));
    T("mono 16x14", 100, BitBlt(s, 65, 43, 16, 14, mm, 7, 5, SRCCOPY));
    T("text 44 opaque", 60, TextOut(s, 33, 50, t, 44));
    T("text 8 opaque", 100, TextOut(s, 33, 50, t, 8));
    SetBkMode(s, TRANSPARENT);
    T("text 44 transparent", 60, TextOut(s, 33, 50, t, 44));
    T("text 8 transparent", 100, TextOut(s, 33, 50, t, 8));
    T("icon", 60, DrawIcon(s, 71, 60, ic));
    T("text 44 + own work", 60, { long k; volatile long v = 0; TextOut(s, 33, 50, t, 44); for (k = 0; k < 400; k++) v += k; });
    _lclose(out);
}
int PASCAL WinMain(HINSTANCE hi, HINSTANCE hp, LPSTR cmd, int show)
{
    long i, n = GetPrivateProfileInt("Bench", "Count", 3000, "system.ini");
    seed = GetPrivateProfileInt("Bench", "Seed", 1, "system.ini");
    setup(hi);
    if (GetPrivateProfileInt("Bench", "Time", 0, "system.ini"))
        bench();
    else
        for (i = 0; i < n; i++) { if (i % 16 == 0) clip(); one(); }
    if (!only && (out = _lcreat("C:\\DONE.TXT", 0)) >= 0) _lclose(out);
    MessageBeep(0);
    for (;;) { MSG m; if (!GetMessage(&m, 0, 0, 0)) break; DispatchMessage(&m); }
    return 0;
}
