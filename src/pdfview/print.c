/* print.c - to paper: each page in bands, black and white by an 8 by 8
   pattern, at the printer's dots or 300 an inch */
#include "pdfview.h"
#include "dlgmem.h"

#define ID_WHAT 110
static BOOL cancel;
static HWND box;

static BOOL CALLBACK box_proc(HWND dlg, UINT m, WPARAM wp, LPARAM lp)
{
    (void)lp;
    if (m == WM_COMMAND && wp == IDCANCEL) {
        cancel = TRUE;
        return TRUE;
    }
    return m == WM_INITDIALOG;
}
static void pump(void)
{
    MSG m;
    while (!cancel && PeekMessage(&m, NULL, 0, 0, PM_REMOVE))
        if (!box || !IsDialogMessage(box, &m)) {
            TranslateMessage(&m);
            DispatchMessage(&m);
        }
}
static BOOL hook(long percent) { (void)percent; pump(); return cancel; }
static BOOL CALLBACK abort_proc(HDC dc, int code) { (void)dc, (void)code; pump(); return !cancel; }

static const BYTE bay8[64] = { 0,32,8,40,2,34,10,42, 48,16,56,24,50,18,58,26, 12,44,4,36,14,46,6,38, 60,28,52,20,62,30,54,22,
    3,35,11,43,1,33,9,41, 51,19,59,27,49,17,57,25, 15,47,7,39,13,45,5,37, 63,31,55,23,61,29,53,21 };

/* a page in the w by h dots at x, y */
static long print_page(HDC dc, long p, int x, int y, long w, long h, int dw, int dh)
{
    static BYTE lum[256];
    struct { BITMAPINFOHEADER h; RGBQUAD c[2]; } bi;
    const BYTE *pal = pd_palette();
    PDCANVAS c;
    BYTE *bits;
    long band, rb = (w + 31) / 32 * 4, y0, i, k, r = PDE_OK, room = px_room(600000L);
    for (i = 0; i < 256; i++) lum[i] = (BYTE)((pal[i * 3] * 77L + pal[i * 3 + 1] * 151L + pal[i * 3 + 2] * 28L) >> 10);      /* 0-63 */
    band = room / (w + rb);
    if (band < 48) return PDE_MEMORY;
    if (band > h) band = h;
    if (band < h) band &= ~7L;
    c.p = px_alloc(w * band);
    bits = px_alloc(rb * band);
    if (!c.p || !bits) {
        if (c.p) px_free(c.p);
        if (bits) px_free(bits);
        return PDE_MEMORY;
    }
    c.w = c.rowbytes = w, c.full = h, c.mono = 1;
    memset(&bi, 0, sizeof bi);
    bi.h.biSize = sizeof bi.h, bi.h.biWidth = w, bi.h.biPlanes = 1, bi.h.biBitCount = 1;
    bi.c[1].rgbRed = bi.c[1].rgbGreen = bi.c[1].rgbBlue = 255;
    for (y0 = 0; y0 < h && !cancel; y0 += band) {
        long n = h - y0 < band ? h - y0 : band;
        c.y0 = y0, c.h = n;
        r = pd_render(p, &c);
        if (r == PDE_STOPPED || r == PDE_MEMORY) break;
        r = PDE_OK;
        for (k = 0; k < n; k++) {
            const BYTE *s = c.p + k * w, *b = bay8 + ((y0 + k) & 7) * 8;
            BYTE *d = bits + (n - 1 - k) * rb;
            for (i = 0; i < w; i += 8, s += 8) {
                int v = 0, q, e = w - i < 8 ? (int)(w - i) : 8;
                for (q = 0; q < e; q++)
                    if (s[q] == 255 || lum[s[q]] > b[q]) v |= 0x80 >> q;
                if (e < 8) v |= 0xFF >> e;
                *d++ = (BYTE)v;
            }
        }
        bi.h.biHeight = n;
        if (n < 32000)
            StretchDIBits(dc, x, y + MulDiv((int)y0, dh, (int)h), dw, MulDiv((int)(y0 + n), dh, (int)h) - MulDiv((int)y0, dh, (int)h),
                          0, 0, (int)w, (int)n, (LPSTR)bits, (LPBITMAPINFO)&bi, DIB_RGB_COLORS, SRCCOPY);
        pump();
    }
    px_free(c.p);
    px_free(bits);
    return cancel ? PDE_STOPPED : r;
}

void print_doc(void)
{
    PRINTDLG pd;
    DOCINFO di;
    HDC dc;
    long from = 0, to = docpages - 1, p, err = 0;
    int copy, copies, e = 1;
    HGLOBAL g;
    memset(&pd, 0, sizeof pd);
    pd.lStructSize = sizeof pd;
    pd.hwndOwner = hmain;
    pd.Flags = PD_RETURNDC | PD_NOSELECTION | PD_ALLPAGES;
    pd.nFromPage = pd.nToPage = (UINT)(page + 1);
    pd.nMinPage = 1, pd.nMaxPage = (UINT)docpages;
    pd.nCopies = 1;
    if (!PrintDlg(&pd)) return;
    if (pd.hDevMode) GlobalFree(pd.hDevMode);
    if (pd.hDevNames) GlobalFree(pd.hDevNames);
    dc = pd.hDC;
    if (!dc) return;
    if (pd.Flags & PD_PAGENUMS) from = pd.nFromPage - 1, to = pd.nToPage - 1;
    copies = pd.nCopies ? pd.nCopies : 1;
    cancel = FALSE;
    dm_begin(APP, 140, 52);
    dm_item(0x82, "Printing...", ID_WHAT, SS_CENTER, 4, 10, 132, 10);
    dm_item(0x80, "Cancel", IDCANCEL, BS_PUSHBUTTON | WS_TABSTOP, 50, 30, 40, 14);
    g = GlobalAlloc(GMEM_MOVEABLE, sizeof dm_buf);
    if (g) {
        memcpy(GlobalLock(g), dm_buf, sizeof dm_buf);
        box = CreateDialogIndirect(hinst, GlobalLock(g), hmain, (DLGPROC)box_proc);
        GlobalUnlock(g), GlobalUnlock(g);
    }
    EnableWindow(hmain, FALSE);
    tick_hook = hook;
    SetAbortProc(dc, (FARPROC)abort_proc);
    di.cbSize = sizeof di;
    di.lpszDocName = basename(docname);
    di.lpszOutput = NULL;
    if (StartDoc(dc, &di) > 0) {
        int hr = GetDeviceCaps(dc, HORZRES), vr = GetDeviceCaps(dc, VERTRES), lx = GetDeviceCaps(dc, LOGPIXELSX), ly = GetDeviceCaps(dc, LOGPIXELSY);
        POINT off, paper;
        off.x = off.y = 0, paper.x = hr, paper.y = vr;
        Escape(dc, GETPRINTINGOFFSET, 0, NULL, &off);
        Escape(dc, GETPHYSPAGESIZE, 0, NULL, &paper);
        for (copy = 0; copy < copies && e > 0 && !cancel && !err; copy++)
            for (p = from; p <= to && e > 0 && !cancel; p++) {
                long w, h, dw, dh, rw, rh;
                int x, y;
                char t[60];
                wsprintf(t, "Printing page %ld of %ld", p + 1, docpages);
                if (box) SetDlgItemText(box, ID_WHAT, t);
                pump();
                pd_size(p, &w, &h);
                dw = w * lx / 7200, dh = h * ly / 7200;
                if (dw > paper.x + 8 || dh > paper.y + 8) {     /* made smaller to fit */
                    if (dw * vr / dh > hr) dh = dh * hr / dw, dw = hr; else dw = dw * vr / dh, dh = vr;
                }
                x = (int)(paper.x - dw) / 2 - off.x, y = (int)(paper.y - dh) / 2 - off.y;
                rw = dw, rh = dh;
                while (rw * 72 / (dw * 72 / lx) > 320 && rw > 2) rw /= 2;
                while (rh * 72 / (dh * 72 / ly) > 320 && rh > 2) rh /= 2;
                if ((e = StartPage(dc)) <= 0) break;
                err = print_page(dc, p, x, y, rw, rh, (int)dw, (int)dh);
                if (err) break;
                e = EndPage(dc);
            }
        if (cancel || err) AbortDoc(dc);
        else if (e > 0) EndDoc(dc);
    } else if (!cancel)
        e = 1;
    tick_hook = NULL;
    EnableWindow(hmain, TRUE);
    if (box) DestroyWindow(box);
    box = 0;
    if (g) GlobalFree(g);
    DeleteDC(dc);
    SetFocus(hmain);
    if (err && err != PDE_STOPPED) say(why(err), MB_OK | MB_ICONEXCLAMATION);
    else if (e <= 0 && !cancel) say("The document could not be printed.", MB_OK | MB_ICONEXCLAMATION);
}
