/*
 * appicons.c - the icons that Amiga programs put on Workbench's screen
 * (AppIcon), and the windows of theirs that take files (AppWindow), on
 * Windows' desktop: a minimised window for each. A double click on an icon
 * tells its program, on a window's shows it; files dropped there go to the
 * program (sysif.h's apps()).
 */
#include "progman.h"
#include "sysif.h"
#include "apps.h"
#include "shellapi.h"

extern struct sysif *k_sys(void);
extern HICON amiga_icon_mem(HINSTANCE inst, const BYTE *f, DWORD size);

static char cls_app[] = "W31AppIcon";
static struct { HWND h; long serial, kind; HICON icon; BOOL seen; } it[APPS_MAX];

static int index_of(HWND h)
{
    int i;
    for (i = 0; i < APPS_MAX; i++)
        if (it[i].h == h)
            return i;
    return -1;
}

static void opened(int i)
{
    if (it[i].kind == AK_WINDOW)
        k_sys()->apps(AP_FRONT, it[i].serial, NULL, 0);
    else
        k_sys()->apps(AP_SEND, it[i].serial, "", 0);
}

static void dropped(long serial, long at, HDROP h)
{
    UINT n = DragQueryFile(h, (UINT)-1, NULL, 0), k, size = 1;
    LPSTR list, o;
    for (k = 0; k < n; k++)
        size += DragQueryFile(h, k, NULL, 0) + 2;
    list = o = mem_alloc(size);
    if (list) {
        for (k = 0; k < n; k++) {
            *o++ = 1;
            DragQueryFile(h, k, o, size - (UINT)(o - list));
            o += s_len(o);
        }
        *o = 0;
        if (k_sys()->apps(AP_SEND, serial, list, at))
            MessageBeep(0);
        mem_free(list);
    }
    DragFinish(h);
}

LRESULT CALLBACK __export AppIconProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    int i = index_of(h);
    if (i >= 0)
        switch (msg) {
        case WM_QUERYOPEN:
            return FALSE;
        case WM_SYSCOMMAND:
            if ((wp & 0xFFF0) == SC_RESTORE || (wp & 0xFFF0) == SC_MAXIMIZE) {
                opened(i);
                return 0;
            }
            if ((wp & 0xFFF0) == SC_CLOSE)
                return 0;
            break;
        case WM_CLOSE:
            return 0;
        case WM_QUERYDRAGICON:
            return (LRESULT)(DWORD)(WORD)it[i].icon;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            DefWindowProc(h, WM_ICONERASEBKGND, (WPARAM)dc, 0);
            DrawIcon(dc, 0, 0, it[i].icon);
            EndPaint(h, &ps);
            return 0;
        }
        case WM_DROPFILES:
            dropped(it[i].serial, 0, (HDROP)wp);
            return 0;
        }
    return DefWindowProc(h, msg, wp, lp);
}

static HICON picture(long serial, long kind)
{
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, 40000L);
    HICON r = NULL;
    if (g) {
        BYTE *p = (BYTE *)GlobalLock(g);
        long n = k_sys()->apps(AP_IMAGE, serial, p, 40000L);
        if (n > 0)
            r = amiga_icon_mem(g_hinst, p, n);
        GlobalUnlock(g);
        GlobalFree(g);
    }
    if (!r)
        r = ExtractIcon(g_hinst, kind == AK_WINDOW ? "TOOL.ICO" : "PROJECT.ICO", 0);
    return (UINT)r > 1 ? r : CopyIcon(g_hinst, LoadIcon(NULL, IDI_APPLICATION));
}

/* the desktop as the list says */
void appicons_update(void)
{
    static BOOL reg;
    SYSAPP a;
    long n;
    int i, k;
    if (!reg) {
        WNDCLASS wc;
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = AppIconProc;
        wc.cbClsExtra = wc.cbWndExtra = 0;
        wc.hInstance = g_hinst;
        wc.hIcon = NULL;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        wc.lpszMenuName = NULL;
        wc.lpszClassName = cls_app;
        reg = RegisterClass(&wc) != 0;
    }
    for (i = 0; i < APPS_MAX; i++)
        it[i].seen = FALSE;
    for (n = 0; k_sys()->apps(AP_GET, n, &a, 0); n++) {
        if (a.kind == AK_MENU)
            continue;
        for (i = 0, k = -1; i < APPS_MAX; i++) {
            if (it[i].h && it[i].serial == a.serial)
                break;
            if (!it[i].h && k < 0)
                k = i;
        }
        if (i < APPS_MAX) {
            char t[64];
            it[i].seen = TRUE;
            GetWindowText(it[i].h, t, sizeof t);
            if (a.text[0] && lstrcmp(t, a.text)) {
                SetWindowText(it[i].h, a.text);
            }
            continue;
        }
        if (k < 0)
            break;
        it[k].serial = a.serial, it[k].kind = a.kind, it[k].seen = TRUE;
        it[k].icon = picture(a.serial, a.kind);
        it[k].h = CreateWindow(cls_app, a.text[0] ? a.text : "Amiga", WS_OVERLAPPEDWINDOW | WS_MINIMIZE,
                               CW_USEDEFAULT, 0, CW_USEDEFAULT, 0, NULL, NULL, g_hinst, NULL);
        if (!it[k].h) {
            DestroyIcon(it[k].icon);
            break;
        }
        EnableMenuItem(GetSystemMenu(it[k].h, FALSE), SC_CLOSE, MF_BYCOMMAND | MF_GRAYED);
        DragAcceptFiles(it[k].h, TRUE);
        ShowWindow(it[k].h, SW_SHOWMINNOACTIVE);
    }
    for (i = 0; i < APPS_MAX; i++)
        if (it[i].h && !it[i].seen) {
            HWND h = it[i].h;
            HICON c = it[i].icon;
            it[i].h = NULL;
            DestroyWindow(h);
            DestroyIcon(c);
        }
}

/* ---- the windows of Amiga programs on Windows' screen: a window of ours in
   the place of each, which paints nothing. Where it is, Windows does not
   draw; its place in the order is what USER tells the machine (dc.c) */
static char cls_win[] = "W31AmigaWindow";
static struct { HWND h; SYSWIN w; BOOL seen; } aw[16];
static BOOL placing;

int appwins_count(void)
{
    int i, n = 0;
    for (i = 0; i < 16; i++)
        n += aw[i].h != NULL;
    return n;
}

LRESULT CALLBACK __export AmigaWinProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    int i;
    for (i = 0; i < 16 && aw[i].h != h; i++)
        ;
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_NCPAINT:
    case WM_NCACTIVATE:
        return msg == WM_NCACTIVATE;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(h, &ps);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_WINDOWPOSCHANGING:          /* it is where the Amiga's is (Tile, Cascade) */
        if (!placing)
            ((WINDOWPOS FAR *)lp)->flags |= SWP_NOMOVE | SWP_NOSIZE;
        return 0;
    case WM_ACTIVATE:
        if (wp && i < 16 && !placing)
            k_sys()->apps(AP_FRONT, aw[i].w.serial, NULL, 0);
        return 0;
    case WM_SYSCOMMAND:
        if ((wp & 0xFFF0) != SC_CLOSE)
            return 0;
    case WM_CLOSE:
        if (i < 16 && k_sys()->apps(AP_WCLOSE, aw[i].w.serial, NULL, 0))
            MessageBeep(0);
        return 0;
    case WM_DROPFILES:
        if (i < 16 && aw[i].w.drop) {
            POINT pt;
            DragQueryPoint((HDROP)wp, &pt);
            dropped(aw[i].w.drop, (long)pt.x << 16 | (WORD)pt.y, (HDROP)wp);
        } else
            DragFinish((HDROP)wp);
        return 0;
    }
    return DefWindowProc(h, msg, wp, lp);
}

void appwins_update(void)
{
    static BOOL reg;
    static SYSWIN w[16];
    int n = (int)k_sys()->apps(AP_WINS, 16, w, 0), i, k;
    if (!reg) {
        WNDCLASS wc;
        wc.style = 0;
        wc.lpfnWndProc = AmigaWinProc;
        wc.cbClsExtra = 0;
        wc.cbWndExtra = 4;
        wc.hInstance = g_hinst;
        wc.hIcon = NULL;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hbrBackground = NULL;
        wc.lpszMenuName = NULL;
        wc.lpszClassName = cls_win;
        reg = RegisterClass(&wc) != 0;
    }
    placing = TRUE;
    for (i = 0; i < 16; i++)
        aw[i].seen = FALSE;
    for (k = 0; k < n; k++)
        for (i = 0; i < 16; i++)
            if (aw[i].h && aw[i].w.serial == w[k].serial)
                aw[i].seen = TRUE;
    for (i = 0; i < 16; i++)
        if (aw[i].h && !aw[i].seen) {
            HWND h = aw[i].h;
            aw[i].h = NULL;
            DestroyWindow(h);
        }
    for (k = n - 1; k >= 0; k--) {      /* the first last: it ends in front */
        SYSWIN *s = &w[k];
        HWND h;
        BOOL was = FALSE;
        for (i = 0; i < 16 && !(aw[i].h && aw[i].w.serial == s->serial); i++)
            ;
        if (i == 16) {
            for (i = 0; i < 16 && aw[i].h; i++)
                ;
            if (i == 16)
                break;
            h = CreateWindowEx(WS_EX_AMIGA, cls_win, s->text[0] ? s->text : "Amiga", WS_POPUP | WS_SYSMENU,
                               s->x, s->y, s->cx, s->cy, NULL, NULL, g_hinst, NULL);
            if (!h)
                break;
            SetWindowLong(h, 0, s->serial);
            aw[i].h = h;
            aw[i].w = *s;
            DragAcceptFiles(h, s->drop != 0);
            SetWindowPos(h, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        } else {
            h = aw[i].h;
            was = aw[i].w.active != 0;
            if (s->x != aw[i].w.x || s->y != aw[i].w.y || s->cx != aw[i].w.cx || s->cy != aw[i].w.cy)
                SetWindowPos(h, 0, s->x, s->y, s->cx, s->cy, SWP_NOZORDER | SWP_NOACTIVATE);
            if (s->z)
                SetWindowPos(h, s->z == 1 ? HWND_TOP : HWND_BOTTOM, 0, 0, 0, 0,
                             SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            if (lstrcmp(aw[i].w.text, s->text))
                SetWindowText(h, s->text[0] ? s->text : "Amiga");
            if (!s->drop != !aw[i].w.drop)
                DragAcceptFiles(h, s->drop != 0);
            aw[i].w = *s;
        }
        if (s->active && !was && GetActiveWindow() != h)
            BringWindowToTop(h);
    }
    placing = FALSE;
}
