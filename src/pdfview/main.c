/* main.c - PDF Viewer: the window. A page is drawn once, a byte a dot, at
   the size it is seen, and shown in the screen's 16 colours by mixing dots
   (dither.h). While it is being drawn the window goes on working: px_tick
   looks for messages, and what they change (dirty) starts it again. */
#include "pdfview.h"
#include "dither.h"
#include "low.h"

#define IDM_OPEN 101
#define IDM_PRINT 102
#define IDM_SETUP 103
#define IDM_EXIT 104
#define IDM_FITPAGE 201
#define IDM_FITWIDTH 202
#define IDM_ACTUAL 203
#define IDM_IN 204
#define IDM_OUT 205
#define IDM_NEXT 301
#define IDM_PREV 302
#define IDM_FIRST 303
#define IDM_LAST 304
#define IDM_GOTO 305
#define IDM_HELPIDX 401
#define IDM_ABOUT 402

HINSTANCE hinst;
HWND hmain;
char docname[DOS_PATH];
long page, docpages;
BOOL (*tick_hook)(long percent);

static BYTE *gfile;                   /* the document, whole */
static HMENU menu;
static int fit = IDM_FITWIDTH;
static int zoom = 100;                  /* percent, with fit 0 */
static long cw, ch;                     /* the page, dots */
static long sx, sy;                     /* its dot at the view's corner */
static int vw, vh, stat, lh;            /* the view; the status line's height */
static PDCANVAS can;                    /* p: NULL none */
static long canpage = -1;
static BOOL dirty, drawing, quit, stopped, askstop, ready;
static long percent;
static char msg[80];                    /* in the status line */
static HFONT small;
static BOOL dragging;
static int dragx, dragy;
static const int steps[] = { 25, 33, 50, 67, 75, 100, 125, 150, 200, 300, 400, 600 };

LPSTR basename(LPSTR p)
{
    LPSTR b = p;
    for (; *p; p++) if (*p == '\\' || *p == ':' || *p == '/') b = p + 1;
    return b;
}
int say(LPCSTR text, int flags) { return MessageBox(hmain, text, APP, flags); }
LPCSTR why(long e)
{
    switch (e) {
    case PDE_NOTPDF: return "This is not a PDF document.";
    case PDE_LOCKED: return "This document is protected with a password, or in a way PDF Viewer does not know.";
    case PDE_MEMORY: return "There is not enough memory. Close some programs and try again.";
    }
    return "This document is damaged and cannot be shown.";
}

/* ---- status line ---- */
static void status(void)
{
    RECT r;
    SetRect(&r, 0, vh, 32000, vh + stat);
    InvalidateRect(hmain, &r, FALSE);
}
static void draw_status(HDC dc)
{
    RECT r, c;
    char t[160];
    HFONT was;
    GetClientRect(hmain, &c);
    SetRect(&r, 0, vh, c.right, vh + stat);
    FillRect(dc, &r, GetStockObject(LTGRAY_BRUSH));
    MoveTo(dc, 0, vh);
    LineTo(dc, c.right, vh);
    was = SelectObject(dc, small ? small : GetStockObject(ANSI_VAR_FONT));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, 0);
    if (docpages) {
        int z = fit && cw ? 0 : zoom;
        if (!z && ready) {
            long w, h;
            pd_size(page, &w, &h);
            z = w ? (int)(cw * 7500 / w) : 0;
        }
        wsprintf(t, "Page %ld of %ld     %d%%", page + 1, docpages, z);
        TextOut(dc, 6, vh + 2, t, lstrlen(t));
    }
    if (drawing) wsprintf(t, "Drawing... %ld%%  (Esc stops)", percent); else lstrcpy(t, msg);
    if (*t) {
        r.right -= 6;
        DrawText(dc, t, -1, &r, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }
    SelectObject(dc, was);
}

/* ---- the page's size and place ---- */
static void bars(void)
{
    long mx = cw > vw ? cw - vw : 0, my = ch > vh ? ch - vh : 0;
    if (sx > mx) sx = mx;
    if (sy > my) sy = my;
    if (sx < 0) sx = 0;
    if (sy < 0) sy = 0;
    SetScrollRange(hmain, SB_HORZ, 0, (int)mx, FALSE);
    SetScrollPos(hmain, SB_HORZ, (int)sx, TRUE);
    SetScrollRange(hmain, SB_VERT, 0, docpages && fit != IDM_FITPAGE ? (int)(my ? my : 1) : (int)my, FALSE);
    SetScrollPos(hmain, SB_VERT, (int)sy, TRUE);
}
static void sizes(void)
{
    RECT r;
    GetClientRect(hmain, &r);
    vw = r.right;
    vh = r.bottom - stat;
    if (vh < 1) vh = 1;
    if (vw < 1) vw = 1;
}
static void layout(void)
{
    static int inside;
    long w, h, ow = cw, oh = ch, ph;
    int i;
    if (!ready || inside || IsIconic(hmain))
        return;
    inside = TRUE;
    pd_size(page, &w, &h);
    if (w < 100) w = 100;
    if (h < 100) h = 100;
    if (fit) {                          /* (a bar coming or going changes the view) */
        for (i = 0; i < 3; i++) {
            int was = vw, was2 = vh;
            sizes();
            cw = vw - 16 > 60 ? vw - 16 : 60;
            ph = MulDiv((int)(cw > 30000 ? 30000 : cw), (int)(h * 100 / w > 32000 ? 32000 : h * 100 / w), 100);
            if (fit == IDM_FITPAGE) {
                long lim = LOWSCR ? (vh - 6) * 2L : vh - 8;
                if (lim < 60) lim = 60;
                if (ph > lim) cw = cw * lim / ph, ph = lim;
            }
            ch = LOWSCR ? ph / 2 : ph;
            bars();
            if (i && vw == was && vh == was2) break;
        }
    } else {
        cw = w * zoom / 100 * 96 / 7200;
        ch = h * zoom / 100 * 96 / 7200;
        if (LOWSCR) ch /= 2;
    }
    if (ch > 30000) ch = 30000;
    if (cw > 30000) cw = 30000;
    if (ow > 0 && oh > 0 && (ow != cw || oh != ch)) {   /* the same place in the middle */
        sy = MulDiv((int)sy + vh / 2, (int)ch, (int)oh) - vh / 2;
        sx = MulDiv((int)sx + vw / 2, (int)cw, (int)ow) - vw / 2;
    }
    bars();
    sizes();
    bars();
    if (ow != cw || oh != ch || canpage != page) {
        dirty = TRUE;
        stopped = FALSE;
        InvalidateRect(hmain, NULL, FALSE);
    }
    inside = FALSE;
}
static void canvas_free(void)
{
    if (can.p) px_free(can.p);
    can.p = NULL, canpage = -1;
}
static BOOL covered(void)               /* what is seen is in the canvas */
{
    return can.p && canpage == page && can.w == cw && can.full == ch && sy >= can.y0 && (sy + vh <= can.y0 + can.h || can.y0 + can.h == ch);
}

/* ---- dots to the screen ---- */
static BYTE strip[(1032 / 2) * 32];
static struct { BITMAPINFOHEADER h; RGBQUAD c[16]; } bmi;
static void bmi_init(void)
{
    static const BYTE v[16][3] = { {0,0,0},{128,0,0},{0,128,0},{128,128,0},{0,0,128},{128,0,128},{0,128,128},{192,192,192},
        {128,128,128},{255,0,0},{0,255,0},{255,255,0},{0,0,255},{255,0,255},{0,255,255},{255,255,255} };
    int i;
    bmi.h.biSize = sizeof bmi.h;
    bmi.h.biPlanes = 1;
    bmi.h.biBitCount = 4;
    for (i = 0; i < 16; i++) bmi.c[i].rgbRed = v[i][0], bmi.c[i].rgbGreen = v[i][1], bmi.c[i].rgbBlue = v[i][2];
}
/* the page's dots x to x1, y to y1 at ox, oy of the window */
static void show(HDC dc, long x, long y, long x1, long y1, int ox, int oy)
{
    long rb, i;
    int n, k;
    x &= ~7L;
    x1 = (x1 + 7) & ~7L;
    if (x1 - x > 1024) x1 = x + 1024;
    rb = (x1 - x) / 2;
    bmi.h.biWidth = x1 - x;
    for (; y < y1; y += n) {
        n = y1 - y > 32 ? 32 : (int)(y1 - y);
        for (k = 0; k < n; k++) {
            const BYTE *s = can.p + (y + k - can.y0) * can.rowbytes + x;
            BYTE *d = strip + (n - 1 - k) * rb;
            int row = (int)((y + k) & 3) << 2;
            for (i = x1 - x; i > 0; i -= 8, s += 8, d += 4) {
                if (*(DWORD *)s == 0xFFFFFFFFUL && ((DWORD *)s)[1] == 0xFFFFFFFFUL) {
                    *(DWORD *)d = 0xFFFFFFFFUL;
                    continue;
                }
                d[0] = dith[s[0]][row] << 4 | dith[s[1]][row + 1];
                d[1] = dith[s[2]][row + 2] << 4 | dith[s[3]][row + 3];
                d[2] = dith[s[4]][row] << 4 | dith[s[5]][row + 1];
                d[3] = dith[s[6]][row + 2] << 4 | dith[s[7]][row + 3];
            }
        }
        bmi.h.biHeight = n;
        SetDIBitsToDevice(dc, (int)(ox + x), (int)(oy + y), (int)(x1 - x), n, 0, 0, 0, n, (LPSTR)strip, (LPBITMAPINFO)&bmi, DIB_RGB_COLORS);
    }
}
static int left_of(void) { return cw < vw ? (int)(vw - cw) / 2 : (int)-sx; }
static int top_of(void) { return ch < vh ? (int)(vh - ch) / 2 : (int)-sy; }

static void paint(HDC dc, const RECT *u)
{
    RECT v, r, g;
    int ox = left_of(), oy = top_of();
    HBRUSH grey = GetStockObject(docpages ? GRAY_BRUSH : WHITE_BRUSH);
    SetRect(&v, 0, 0, vw, vh);
    if (u->bottom > vh)
        draw_status(dc);
    if (!IntersectRect(&r, &v, u))
        return;
    if (!docpages) {
        FillRect(dc, &r, grey);
        return;
    }
    SaveDC(dc);
    IntersectClipRect(dc, r.left, r.top, r.right, r.bottom);
    /* around it */
    SetRect(&g, 0, 0, vw, oy);
    if (oy > 0) FillRect(dc, &g, grey);
    SetRect(&g, 0, (int)(oy + ch), vw, vh);
    if (g.top < vh) FillRect(dc, &g, grey);
    SetRect(&g, 0, 0, ox, vh);
    if (ox > 0) FillRect(dc, &g, grey);
    SetRect(&g, (int)(ox + cw), 0, vw, vh);
    if (g.left < vw) FillRect(dc, &g, grey);
    SetRect(&g, ox, oy, (int)(ox + cw), (int)(oy + ch));
    if (IntersectRect(&g, &g, &r)) {
        IntersectClipRect(dc, g.left, g.top, g.right, g.bottom);
        if (can.p && canpage == page && can.w == cw && can.full == ch) {
            long y0 = g.top - oy, y1 = g.bottom - oy;
            if (y0 < can.y0) y0 = can.y0;
            if (y1 > can.y0 + can.h) y1 = can.y0 + can.h;
            if (y0 < y1)
                show(dc, g.left - ox, y0, g.right - ox, y1, ox, oy);
            else
                FillRect(dc, &g, GetStockObject(WHITE_BRUSH));
        } else
            FillRect(dc, &g, GetStockObject(WHITE_BRUSH));
    }
    RestoreDC(dc, -1);
}

/* ---- drawing the page ---- */
static DWORD t_msg, t_show;
static void view_now(void)
{
    RECT r;
    SetRect(&r, 0, 0, vw, vh);
    InvalidateRect(hmain, &r, FALSE);
    UpdateWindow(hmain);
}
long px_tick(long pc)
{
    static int skip;
    MSG m;
    DWORD t;
    if (pc >= 0) percent = pc > 99 ? 99 : pc;
    if (!drawing && !tick_hook)
        return 0;
    if (++skip & 3)
        return dirty && drawing;
    t = GetTickCount();
    if (t - t_msg < 110)
        return dirty && drawing;
    t_msg = t;
    if (tick_hook)
        return tick_hook(pc);
    while (!quit && !dirty && !askstop && PeekMessage(&m, NULL, 0, 0, PM_REMOVE)) {
        if (m.message == WM_QUIT) {
            quit = TRUE;
            break;
        }
        TranslateMessage(&m);
        DispatchMessage(&m);
    }
    if (quit || dirty || askstop)
        return 1;
    if (t - t_show > 3000) {            /* what there is of it so far */
        view_now();
        status();
        t_show = GetTickCount();
    }
    return 0;
}
static void draw_page(void)
{
    long r = PDE_OK, h, rb, avail, m;
    dirty = FALSE;
    if (!ready)
        return;
    canvas_free();
    rb = (cw + 15) & ~7L;
    avail = px_room(700000L);
    h = ch;
    if (rb * h > avail) h = avail / rb;
    if (h < vh + 64) h = vh + 64;
    if (h > ch) h = ch;
    while (!(can.p = px_alloc(rb * h)) && h > vh + 64) h = h - h / 4 > vh + 64 ? h - h / 4 : vh + 64;
    if (!can.p) {
        lstrcpy(msg, "Not enough memory for this size");
        status();
        return;
    }
    can.w = cw, can.full = ch, can.h = h, can.rowbytes = rb, can.mono = 0;
    can.y0 = h == ch ? 0 : sy - (h - vh) / 2;
    if (can.y0 + h > ch) can.y0 = ch - h;
    if (can.y0 < 0) can.y0 = 0;
    {
        DWORD *q = (DWORD *)can.p;
        long n;
        for (n = rb * h / 4; n > 0; n--) *q++ = 0xFFFFFFFFUL;     /* white */
    }
    canpage = page;
    msg[0] = 0;
    percent = 0;
    drawing = TRUE, askstop = FALSE;
    t_msg = t_show = GetTickCount();
    status();
    UpdateWindow(hmain);
    r = pd_render(page, &can);
    drawing = FALSE;
    if (quit || dirty)
        return;
    m = pd_missing();
    if (r == PDE_STOPPED) lstrcpy(msg, "Stopped"), stopped = TRUE;
    else if (r == PDE_MEMORY) lstrcpy(msg, "Not enough memory to draw it all");
    else if (r) lstrcpy(msg, "Part of the page is damaged");
    else if (m) wsprintf(msg, m == 1 ? (LPSTR)"%ld picture cannot be shown" : (LPSTR)"%ld pictures cannot be shown", m);
    view_now();
    status();
}

/* ---- the document ---- */
static void enable(void)
{
    static const int id[] = { IDM_PRINT, IDM_FITPAGE, IDM_FITWIDTH, IDM_ACTUAL, IDM_IN, IDM_OUT, IDM_GOTO, 0 };
    int i;
    for (i = 0; id[i]; i++) EnableMenuItem(menu, id[i], docpages ? MF_ENABLED : MF_GRAYED);
    EnableMenuItem(menu, IDM_NEXT, page + 1 < docpages ? MF_ENABLED : MF_GRAYED);
    EnableMenuItem(menu, IDM_LAST, page + 1 < docpages ? MF_ENABLED : MF_GRAYED);
    EnableMenuItem(menu, IDM_PREV, page > 0 ? MF_ENABLED : MF_GRAYED);
    EnableMenuItem(menu, IDM_FIRST, page > 0 ? MF_ENABLED : MF_GRAYED);
    CheckMenuItem(menu, IDM_FITPAGE, fit == IDM_FITPAGE ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(menu, IDM_FITWIDTH, fit == IDM_FITWIDTH ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(menu, IDM_ACTUAL, !fit && zoom == 100 ? MF_CHECKED : MF_UNCHECKED);
}
static void close_doc(void)
{
    ready = FALSE;
    canvas_free();
    pd_close();
    fonts_free();
    if (gfile) px_free(gfile);
    gfile = 0, docpages = page = 0, cw = ch = sx = sy = 0;
    docname[0] = msg[0] = 0;
    SetWindowText(hmain, APP);
}
/* (only from the main loop: the engine is not in use) */
static char next_file[DOS_PATH];
static void open_doc(void)
{
    HFILE f;
    OFSTRUCT of;
    LONG n;
    long e;
    char t[DOS_PATH + 40];
    HCURSOR was;
    f = OpenFile(next_file, &of, OF_READ);
    if (f == HFILE_ERROR) {
        wsprintf(t, "Cannot open %s.", (LPSTR)basename(next_file));
        next_file[0] = 0;
        say(t, MB_OK | MB_ICONEXCLAMATION);
        return;
    }
    close_doc();
    lstrcpy(docname, next_file);
    next_file[0] = 0;
    was = SetCursor(LoadCursor(NULL, IDC_WAIT));
    n = _llseek(f, 0, 2);
    _llseek(f, 0, 0);
    e = PDE_NOTPDF;
    if (n > 0) {
        e = PDE_MEMORY;
        if ((gfile = px_alloc(n + 4)) != 0) {
            BYTE *p = gfile;
            e = PDE_BROKEN;
            if (_hread(f, p, n) == n)
                e = pd_open(p, n);
        }
    }
    _lclose(f);
    SetCursor(was);
    if (e) {
        char nm[DOS_PATH];
        lstrcpy(nm, basename(docname));
        close_doc();
        InvalidateRect(hmain, NULL, TRUE);
        wsprintf(t, "%s\n\n", (LPSTR)nm);
        lstrcat(t, why(e));
        say(t, MB_OK | MB_ICONEXCLAMATION);
        enable();
        return;
    }
    docpages = pd_pages();
    ready = TRUE;
    wsprintf(t, "%s - %s", (LPSTR)APP, (LPSTR)basename(docname));
    SetWindowText(hmain, t);
    sizes();
    layout();
    enable();
    dirty = TRUE;
}
static void ask_open(void)
{
    OPENFILENAME o;
    static char name[DOS_PATH];
    name[0] = 0;
    memset(&o, 0, sizeof o);
    o.lStructSize = sizeof o;
    o.hwndOwner = hmain;
    o.lpstrFilter = "PDF Documents (*.PDF)\0*.PDF\0All Files (*.*)\0*.*\0";
    o.lpstrFile = name;
    o.nMaxFile = sizeof name;
    o.lpstrDefExt = "PDF";
    o.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY;
    if (GetOpenFileName(&o))
        lstrcpy(next_file, name), dirty = TRUE;
}

static void go(long p, BOOL end)
{
    if (!docpages) return;
    if (p >= docpages) p = docpages - 1;
    if (p < 0) p = 0;
    if (p == page) return;
    page = p;
    sx = 0;
    sy = 0;
    canpage = -1;
    cw = ch = 0;
    layout();
    if (end) sy = ch, bars();
    dirty = TRUE, stopped = FALSE;
    msg[0] = 0;
    enable();
    InvalidateRect(hmain, NULL, FALSE);
}
static void set_zoom(int f, int z)
{
    fit = f, zoom = z;
    layout();
    enable();
    status();
}
static void zoom_by(int d)
{
    int z = zoom, i, n = sizeof steps / sizeof *steps;
    if (fit && ready) {
        long w, h;
        pd_size(page, &w, &h);
        z = w ? (int)(cw * 7500 / w) : 100;
    }
    if (d > 0) { for (i = 0; i < n - 1 && steps[i] <= z; i++) ; }
    else for (i = n - 1; i > 0 && steps[i] >= z; i--) ;
    set_zoom(0, steps[i]);
}
static void scroll_to(long x, long y)
{
    long ox = sx, oy = sy;
    RECT r;
    sx = x, sy = y;
    bars();
    if (sx == ox && sy == oy) return;
    SetRect(&r, 0, 0, vw, vh);
    ScrollWindow(hmain, (int)(ox - sx), (int)(oy - sy), &r, &r);
    UpdateWindow(hmain);
    if (!covered()) dirty = TRUE;
}

/* ---- Go To ---- */
#include "dlgmem.h"
#define ID_NUM 110
static BOOL CALLBACK goto_proc(HWND dlg, UINT m, WPARAM wp, LPARAM lp)
{
    char t[60];
    (void)lp;
    if (m == WM_INITDIALOG) {
        wsprintf(t, "&Page (1 to %ld):", docpages);
        SetDlgItemText(dlg, 111, t);
        SetDlgItemInt(dlg, ID_NUM, (UINT)(page + 1), FALSE);
        SendDlgItemMessage(dlg, ID_NUM, EM_SETSEL, 0, MAKELONG(0, -1));
        return TRUE;
    }
    if (m == WM_COMMAND && wp == IDOK) {
        BOOL ok;
        UINT n = GetDlgItemInt(dlg, ID_NUM, &ok, FALSE);
        if (!ok || !n || n > docpages) {
            MessageBeep(0);
            SetFocus(GetDlgItem(dlg, ID_NUM));
            SendDlgItemMessage(dlg, ID_NUM, EM_SETSEL, 0, MAKELONG(0, -1));
            return TRUE;
        }
        EndDialog(dlg, n);
        return TRUE;
    }
    if (m == WM_COMMAND && wp == IDCANCEL) {
        EndDialog(dlg, 0);
        return TRUE;
    }
    return FALSE;
}
static void ask_page(void)
{
    HGLOBAL g;
    int n;
    dm_begin("Go To Page", 150, 50);
    dm_item(0x82, "", 111, SS_LEFT, 8, 11, 76, 10);
    DM_EDIT(ID_NUM, 86, 9, 24);
    dm_item(0x80, "OK", IDOK, BS_DEFPUSHBUTTON | WS_TABSTOP, 30, 30, 40, 14);
    dm_item(0x80, "Cancel", IDCANCEL, BS_PUSHBUTTON | WS_TABSTOP, 80, 30, 40, 14);
    g = GlobalAlloc(GMEM_MOVEABLE, sizeof dm_buf);
    if (!g) return;
    memcpy(GlobalLock(g), dm_buf, sizeof dm_buf);
    GlobalUnlock(g);
    n = DialogBoxIndirect(hinst, g, hmain, (DLGPROC)goto_proc);
    GlobalFree(g);
    if (n > 0) go(n - 1, FALSE);
}

static BOOL want_print;
int FAR PASCAL ShellAbout(HWND, LPCSTR, LPCSTR, HICON);
static void command(int id)
{
    switch (id) {
    case IDM_OPEN: ask_open(); break;
    case IDM_PRINT: want_print = TRUE, dirty = TRUE; break;     /* (after the engine stops) */
    case IDM_SETUP: {
        PRINTDLG p;
        memset(&p, 0, sizeof p);
        p.lStructSize = sizeof p;
        p.hwndOwner = hmain;
        p.Flags = PD_PRINTSETUP;
        PrintDlg(&p);
        if (p.hDevMode) GlobalFree(p.hDevMode);
        if (p.hDevNames) GlobalFree(p.hDevNames);
        break;
    }
    case IDM_EXIT: DestroyWindow(hmain); break;
    case IDM_FITPAGE: case IDM_FITWIDTH: set_zoom(id, zoom); break;
    case IDM_ACTUAL: set_zoom(0, 100); break;
    case IDM_IN: zoom_by(1); break;
    case IDM_OUT: zoom_by(-1); break;
    case IDM_NEXT: go(page + 1, FALSE); break;
    case IDM_PREV: go(page - 1, FALSE); break;
    case IDM_FIRST: go(0, FALSE); break;
    case IDM_LAST: go(docpages - 1, FALSE); break;
    case IDM_GOTO: ask_page(); break;
    case IDM_HELPIDX: WinHelp(hmain, "PDFVIEW.HLP", HELP_INDEX, 0); break;
    case IDM_ABOUT: ShellAbout(hmain, APP, "", LoadIcon(hinst, MAKEINTRESOURCE(1))); break;
    }
}
static void key(WPARAM k)
{
    BOOL c = GetKeyState(VK_CONTROL) < 0;
    long step = vh - 20 > 20 ? vh - 20 : 20;
    if (k == 'O' && c) { command(IDM_OPEN); return; }
    if (k == VK_F1) { command(IDM_HELPIDX); return; }
    if (!docpages) return;
    switch (k) {
    case VK_NEXT: case VK_SPACE:
        if (!c && sy + vh < ch) scroll_to(sx, sy + step); else go(page + 1, FALSE);
        break;
    case VK_PRIOR: case VK_BACK:
        if (!c && sy > 0) scroll_to(sx, sy - step); else go(page - 1, !c);
        break;
    case VK_DOWN: scroll_to(sx, sy + 32); break;
    case VK_UP: scroll_to(sx, sy - 32); break;
    case VK_RIGHT: if (cw > vw) scroll_to(sx + 32, sy); else go(page + 1, FALSE); break;
    case VK_LEFT: if (cw > vw) scroll_to(sx - 32, sy); else go(page - 1, FALSE); break;
    case VK_HOME: if (c) go(0, FALSE); else scroll_to(sx, 0); break;
    case VK_END: if (c) go(docpages - 1, FALSE); else scroll_to(sx, ch); break;
    case 'N': go(page + 1, FALSE); break;           /* (an Amiga's keyboard has no Page Down) */
    case 'P': if (c) command(IDM_PRINT); else go(page - 1, FALSE); break;
    case VK_ESCAPE: if (drawing) askstop = TRUE; break;
    case 'G': if (c) command(IDM_GOTO); break;
    }
}
static long bar(WPARAM what, LPARAM lp, long pos, int size)
{
    switch (what) {
    case SB_LINEUP: return pos - 24;
    case SB_LINEDOWN: return pos + 24;
    case SB_PAGEUP: return pos - (size - 20);
    case SB_PAGEDOWN: return pos + size - 20;
    case SB_THUMBPOSITION: case SB_THUMBTRACK: return LOWORD(lp);
    }
    return pos;
}

LRESULT CALLBACK __export wnd_proc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    PAINTSTRUCT ps;
    switch (m) {
    case WM_CREATE:
        hmain = w;
        DragAcceptFiles(w, TRUE);
        return 0;
    case WM_SIZE:
        if (wp == SIZE_MINIMIZED) return 0;
        sizes();
        layout();
        if (!ready) bars();
        InvalidateRect(w, NULL, FALSE);
        if (ready && !covered() && !stopped) dirty = TRUE;
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT:
        BeginPaint(w, &ps);
        if (IsIconic(w)) desk_icon(ps.hdc, 0, 0, LoadIcon(hinst, MAKEINTRESOURCE(1)));
        else paint(ps.hdc, &ps.rcPaint);
        EndPaint(w, &ps);
        return 0;
    case WM_VSCROLL:
        if (docpages) scroll_to(sx, bar(wp, lp, sy, vh));
        return 0;
    case WM_HSCROLL:
        if (docpages) scroll_to(bar(wp, lp, sx, vw), sy);
        return 0;
    case WM_KEYDOWN: key(wp); return 0;
    case WM_CHAR:
        if (wp == '+' && docpages) zoom_by(1);
        else if (wp == '-' && docpages) zoom_by(-1);
        return 0;
    case WM_LBUTTONDOWN:
        if (docpages && (cw > vw || ch > vh)) {
            dragging = TRUE;
            dragx = LOWORD(lp), dragy = HIWORD(lp);
            SetCapture(w);
            SetCursor(LoadCursor(NULL, IDC_SIZE));
        }
        return 0;
    case WM_MOUSEMOVE:
        if (dragging) {
            int x = (int)LOWORD(lp), y = (int)HIWORD(lp);
            scroll_to(sx + dragx - x, sy + dragy - y);
            dragx = x, dragy = y;
        }
        return 0;
    case WM_LBUTTONUP:
        if (dragging) ReleaseCapture();
        dragging = FALSE;
        return 0;
    case WM_DROPFILES:
        DragQueryFile((HDROP)wp, 0, next_file, sizeof next_file);
        DragFinish((HDROP)wp);
        dirty = TRUE;
        return 0;
    case WM_TIMER:
        KillTimer(w, 1);
        if (IsWindowEnabled(w)) BringWindowToTop(w);
        return 0;
    case WM_COMMAND: command((int)wp); return 0;
    case WM_DESTROY:
        DragAcceptFiles(w, FALSE);
        WinHelp(w, "PDFVIEW.HLP", HELP_QUIT, 0);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(w, m, wp, lp);
}
static void menus(void)
{
    HMENU p;
    menu = CreateMenu();
    p = CreatePopupMenu();
    AppendMenu(p, MF_STRING, IDM_OPEN, "&Open...\tCtrl+O");
    AppendMenu(p, MF_STRING, IDM_PRINT, "&Print...\tCtrl+P");
    AppendMenu(p, MF_STRING, IDM_SETUP, "P&rint Setup...");
    AppendMenu(p, MF_SEPARATOR, 0, NULL);
    AppendMenu(p, MF_STRING, IDM_EXIT, "E&xit");
    AppendMenu(menu, MF_POPUP, (UINT)p, "&File");
    p = CreatePopupMenu();
    AppendMenu(p, MF_STRING, IDM_FITPAGE, "Fit &Page");
    AppendMenu(p, MF_STRING, IDM_FITWIDTH, "Fit &Width");
    AppendMenu(p, MF_STRING, IDM_ACTUAL, "&Actual Size");
    AppendMenu(p, MF_SEPARATOR, 0, NULL);
    AppendMenu(p, MF_STRING, IDM_IN, "Zoom &In\t+");
    AppendMenu(p, MF_STRING, IDM_OUT, "Zoom &Out\t-");
    AppendMenu(menu, MF_POPUP, (UINT)p, "&View");
    p = CreatePopupMenu();
    AppendMenu(p, MF_STRING, IDM_NEXT, "&Next Page\tN");
    AppendMenu(p, MF_STRING, IDM_PREV, "&Previous Page\tP");
    AppendMenu(p, MF_STRING, IDM_FIRST, "&First Page");
    AppendMenu(p, MF_STRING, IDM_LAST, "&Last Page");
    AppendMenu(p, MF_SEPARATOR, 0, NULL);
    AppendMenu(p, MF_STRING, IDM_GOTO, "&Go To Page...\tCtrl+G");
    AppendMenu(menu, MF_POPUP, (UINT)p, "&Go");
    p = CreatePopupMenu();
    AppendMenu(p, MF_STRING, IDM_HELPIDX, "&Contents\tF1");
    AppendMenu(p, MF_SEPARATOR, 0, NULL);
    AppendMenu(p, MF_STRING, IDM_ABOUT, "&About PDF Viewer...");
    AppendMenu(menu, MF_POPUP, (UINT)p, "&Help");
}

int PASCAL WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int how)
{
    WNDCLASS wc;
    MSG m;
    TEXTMETRIC tm;
    HDC dc;
    int i = 0, sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    hinst = inst;
    if (!prev) {
        memset(&wc, 0, sizeof wc);
        wc.lpfnWndProc = wnd_proc;
        wc.hInstance = inst;
        wc.hIcon = LoadIcon(inst, MAKEINTRESOURCE(1));
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.lpszClassName = "W31PdfViewer";
        if (!RegisterClass(&wc)) return 1;
    }
    bmi_init();
    dc = GetDC(NULL);
    small = CreateFont(-MulDiv(8, GetDeviceCaps(dc, LOGPIXELSY), 72), 0, 0, 0, 400, 0, 0, 0, 0, 0, 0, 0, FF_SWISS, "Helv");
    SelectObject(dc, small ? small : GetStockObject(ANSI_VAR_FONT));
    GetTextMetrics(dc, &tm);
    SelectObject(dc, GetStockObject(SYSTEM_FONT));
    ReleaseDC(NULL, dc);
    stat = tm.tmHeight + 5;
    menus();
    if (!CreateWindow("W31PdfViewer", APP, WS_OVERLAPPEDWINDOW | WS_VSCROLL | WS_HSCROLL, sw / 20 + (prev ? 16 : 0), sh / 24 + (prev ? 16 : 0), sw - sw / 10, sh - sh / 7, NULL, menu, inst, NULL))
        return 1;
    sizes();
    bars();
    enable();
    ShowWindow(hmain, how);
    UpdateWindow(hmain);
    while (*cmd == ' ') cmd++;
    if (cmd[0] == '/' && (cmd[1] | 32) == 'p') {        /* from PDF Writer: over the program that printed, */
        SetTimer(hmain, 1, 700, NULL);                  /* which comes to the front as its box goes */
        cmd += 2;
    }
    while (*cmd == ' ' || *cmd == '"') cmd++;
    while (*cmd && *cmd != '"' && i < DOS_PATH - 1) next_file[i++] = *cmd++;
    while (i && next_file[i - 1] == ' ') i--;
    next_file[i] = 0;
    while (!quit) {
        if (next_file[0]) open_doc();
        if (want_print) {
            want_print = FALSE;
            if (docpages) print_doc();
        }
        if (dirty) {
            if (covered() && !IsWindowVisible(hmain)) dirty = FALSE;
            else draw_page();
            if (dirty || quit) continue;
        }
        if (!GetMessage(&m, NULL, 0, 0)) break;
        TranslateMessage(&m);
        DispatchMessage(&m);
    }
    close_doc();
    if (small) DeleteObject(small);
    return 0;
}
