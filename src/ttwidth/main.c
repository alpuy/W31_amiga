/* ttwidth - run on the PC when the package is made (tools/ttw.sh): asks for
   each size of the TrueType fonts there are, so that GDI writes their .TTW
   files (gdi/ttfont.c). Argument: one face, or none for all three. */
#include <windows.h>
int PASCAL WinMain(HINSTANCE i, HINSTANCE p, LPSTR c, int s)
{
    HDC dc = GetDC(0); int st, z; TEXTMETRIC tm;
    for (st = 0; st < 4; st++)
        for (z = 4; z < 128; z++) {
            HFONT f = CreateFont(-z, 0, 0, 0, st & 1 ? 700 : 400, st & 2, 0, 0, 0, 0, 0, 0, 0, c), o = SelectObject(dc, f);
            GetTextMetrics(dc, &tm);
            SelectObject(dc, o); DeleteObject(f);
        }
    ReleaseDC(0, dc);
    WriteProfileString("ttwidth", "done", "1");
    ExitWindows(0, 0);
    return 0;
}
