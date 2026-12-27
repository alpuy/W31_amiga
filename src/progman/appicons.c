/*
 * appicons.c - the icons that Amiga programs put on Workbench's screen
 * (AppIcon), and the windows of theirs that take files (AppWindow), on
 * Windows' desktop: a minimised window for each. A double click on an icon
 * tells its program, on a window's shows it; files dropped there go to the
 * program (sysif.h's apps()).
 */
#include "progman.h"
#include "low.h"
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
            desk_icon(dc, 2, 2, it[i].icon);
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
        it[k].h = CreateWindowEx(WS_EX_DESKICON, cls_app, a.text[0] ? a.text : "Amiga", WS_OVERLAPPEDWINDOW | WS_MINIMIZE,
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

/* ---- the disks: an icon for each on the desktop, as Workbench has them. A
   double click opens File Manager there; files dropped on it are copied.
   Where it was put is kept in PROGMAN.INI, by the disk's name */
#define SC_EJECT 0x0E10
static char cls_disk[] = "W31AmigaDisk";
static struct { HWND h; HICON icon; char name[40]; } dk[26];
static BOOL placing;

HWND file_manager(int drive)
{
    char t[24];
    HWND w = FindWindow("WFS_Frame", NULL);
    if (w) {
        if (IsIconic(w))
            ShowWindow(w, SW_RESTORE);
        BringWindowToTop(w);
        if (drive >= 0)
            PostMessage(w, RegisterWindowMessage("W31AmigaOpen"), drive, 0);
        return w;
    }
    wsprintf(t, drive < 0 ? "WINFILE.EXE" : "WINFILE.EXE %c:\\", drive + 'A');
    if (WinExec(t, SW_SHOWNORMAL) < 32)
        MessageBeep(0);
    return FindWindow("WFS_Frame", NULL);
}

static void copy_there(int d, HDROP h)
{
    UINT n = DragQueryFile(h, (UINT)-1, NULL, 0), k;
    DWORD size = 1;
    HGLOBAL g;
    HWND w;
    for (k = 0; k < n; k++)
        size += DragQueryFile(h, k, NULL, 0) + 2;
    g = GlobalAlloc(GMEM_MOVEABLE | GMEM_SHARE, size);
    if (g) {
        LPSTR o = GlobalLock(g);
        for (k = 0; k < n; k++) {
            DragQueryFile(h, k, o, 260);
            o += s_len(o) + 1;
        }
        *o = 0;                         /* names, each with its 0, and one more */
        GlobalUnlock(g);
        w = file_manager(-1);
        if (!w || !PostMessage(w, RegisterWindowMessage("W31AmigaOpen"), d, (LPARAM)(DWORD)(UINT)g))
            GlobalFree(g);
    }
    DragFinish(h);
}

LRESULT CALLBACK __export DiskIconProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    int i;
    for (i = 0; i < 26 && dk[i].h != h; i++)
        ;
    if (i < 26)
        switch (msg) {
        case WM_QUERYOPEN:
            return FALSE;
        case WM_SYSCOMMAND:
            if ((wp & 0xFFF0) == SC_RESTORE || (wp & 0xFFF0) == SC_MAXIMIZE) {
                file_manager(i);
                return 0;
            }
            if ((wp & 0xFFF0) == SC_EJECT) {
                if (k_sys()->disk(DK_EJECT, i, 0, NULL) == DKE_INUSE)
                    MessageBox(NULL, "Close the Amiga programs started from this disk image first.", "Eject Disk Image",
                               MB_OK | MB_ICONEXCLAMATION);
                return 0;
            }
            if ((wp & 0xFFF0) == SC_CLOSE)
                return 0;
            break;
        case WM_CLOSE:
            return 0;
        case WM_QUERYDRAGICON:
            return (LRESULT)(DWORD)(WORD)dk[i].icon;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            DefWindowProc(h, WM_ICONERASEBKGND, (WPARAM)dc, 0);
            desk_icon(dc, 2, 2, dk[i].icon);
            EndPaint(h, &ps);
            return 0;
        }
        case WM_WINDOWPOSCHANGED:
            if (!placing && !(((WINDOWPOS FAR *)lp)->flags & SWP_NOMOVE)) {
                char t[24];
                RECT r;
                GetWindowRect(h, &r);
                wsprintf(t, "%d %d", r.left, LOWOUT(r.top));
                WritePrivateProfileString("AmigaDisks", dk[i].name, t, g_ini);
            }
            break;
        case WM_DROPFILES:
            copy_there(i, (HDROP)wp);
            return 0;
        }
    return DefWindowProc(h, msg, wp, lp);
}

void disks_update(void)
{
    static BOOL reg;
    static char label[64];
    unsigned long t, f;
    int d;
    if (!GetPrivateProfileInt("Settings", "AmigaDisks", 1, g_ini))
        return;
    if (!reg) {
        WNDCLASS wc;
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = DiskIconProc;
        wc.cbClsExtra = wc.cbWndExtra = 0;
        wc.hInstance = g_hinst;
        wc.hIcon = NULL;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        wc.lpszMenuName = NULL;
        wc.lpszClassName = cls_disk;
        reg = RegisterClass(&wc) != 0;
    }
    placing = TRUE;
    for (d = 0; d < 26; d++) {
        /* (C: is a drawer of another's) */
        BOOL there = d != 2 && k_sys()->drivetype(d) && k_sys()->volume(d, label, &t, &f);
        char path[16], at[24];
        HICON c;
        LPCSTR p;
        POINT pt;
        if (there && !label[0])
            wsprintf(label, "%c:", d + 'A');
        label[sizeof dk[d].name - 1] = 0;
        if (dk[d].h && (!there || lstrcmp(label, dk[d].name))) {
            HWND h = dk[d].h;
            dk[d].h = NULL;
            DestroyWindow(h);
            DestroyIcon(dk[d].icon);
        }
        if (!there || dk[d].h)
            continue;
        lstrcpy(dk[d].name, label);
        wsprintf(path, "%c:\\Disk.info", d + 'A');
        c = ExtractIcon(g_hinst, path, 0);
        if ((UINT)c <= 1)
            c = ExtractIcon(g_hinst, k_sys()->drivetype(d) == 2 ? "FLOPPY.ICO" : "DISK.ICO", 0);
        if ((UINT)c <= 1)
            c = CopyIcon(g_hinst, LoadIcon(NULL, IDI_APPLICATION));
        dk[d].icon = c;
        dk[d].h = CreateWindowEx(WS_EX_DESKICON, cls_disk, label, WS_OVERLAPPEDWINDOW | WS_MINIMIZE,
                               CW_USEDEFAULT, 0, CW_USEDEFAULT, 0, NULL, NULL, g_hinst, NULL);
        if (!dk[d].h) {
            DestroyIcon(c);
            break;
        }
        EnableMenuItem(GetSystemMenu(dk[d].h, FALSE), SC_CLOSE, MF_BYCOMMAND | MF_GRAYED);
        if (k_sys()->disk(DK_IMAGE, d, 0, NULL) > 0) {
            AppendMenu(GetSystemMenu(dk[d].h, FALSE), MF_SEPARATOR, 0, NULL);
            AppendMenu(GetSystemMenu(dk[d].h, FALSE), MF_STRING, SC_EJECT, "&Eject Disk Image");
        }
        DragAcceptFiles(dk[d].h, TRUE);
        if (GetPrivateProfileString("AmigaDisks", label, "", at, sizeof at, g_ini)) {
            for (p = at, pt.x = 0; *p >= '0' && *p <= '9'; p++)
                pt.x = pt.x * 10 + *p - '0';
            while (*p == ' ')
                p++;
            for (pt.y = 0; *p >= '0' && *p <= '9'; p++)
                pt.y = pt.y * 10 + *p - '0';
            pt.y = LOWIN(pt.y);
            if (pt.x < GetSystemMetrics(SM_CXSCREEN) - 16 && pt.y < GetSystemMetrics(SM_CYSCREEN) - 16)
                SetWindowPos(dk[d].h, 0, pt.x, pt.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
        ShowWindow(dk[d].h, SW_SHOWMINNOACTIVE);
        SetWindowPos(dk[d].h, HWND_BOTTOM, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); /* under the others */
    }
    placing = FALSE;
}

/* ---- the windows of Amiga programs on Windows' screen: a window of ours for
   each. Its frame hides the Amiga's title bar and thin borders; its client
   area, what is left of the Amiga's window, is not painted by Windows. Its
   place in the order is what USER tells the machine (dc.c). Windows moves
   and sizes nothing itself: the Amiga's window is asked to, and ours follows
   it. One that cannot be moved, or with no room for a caption, keeps the
   frame it has */
static char cls_win[] = "W31AmigaWindow";
static struct {
    HWND h;
    SYSWIN w;
    BOOL seen, framed, asked;
    int askx, asky;
    short back[4];                      /* before it was maximised */
} aw[16];
#define FRAMED (WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_MINIMIZEBOX)

int appwins_count(void)
{
    int i, n = 0;
    for (i = 0; i < 16; i++)
        n += aw[i].h != NULL;
    return n;
}

/* our window for the Amiga's at x, y */
static void frame_rect(const SYSWIN *s, RECT *r)
{
    int fx = GetSystemMetrics(SM_CXFRAME), fy = GetSystemMetrics(SM_CYFRAME);
    r->left = s->x + (s->left <= fx ? s->left : 0);
    r->top = s->y + s->top;
    r->right = s->x + s->cx - (s->right <= fx ? s->right : 0);
    r->bottom = s->y + s->cy - (s->bottom <= fy ? s->bottom : 0);
    AdjustWindowRect(r, FRAMED, FALSE);
}

static BOOL box(int i, int x, int y, int cx, int cy)
{
    short b[4];
    b[0] = x, b[1] = y, b[2] = cx, b[3] = cy;
    if (!k_sys()->apps(AP_WBOX, aw[i].w.serial, b, 0))
        return FALSE;
    return b[0] != aw[i].w.x || b[1] != aw[i].w.y || b[2] != aw[i].w.cx || b[3] != aw[i].w.cy;
}

/* where our window goes; the Amiga's down if the caption has no room */
static void place(int i, RECT *r)
{
    SYSWIN *s = &aw[i].w;
    if ((s->flags & 1) && s->top >= 8) {
        frame_rect(s, r);
        aw[i].framed = TRUE;
        if (r->top >= 0)
            return;
        if (aw[i].asked && aw[i].askx == s->x && aw[i].asky == s->y) {
            aw[i].framed = FALSE;       /* it did not go */
        } else {
            int down = -r->top, cy = s->cy, most = GetSystemMetrics(SM_CYSCREEN) - s->y - down;
            if (cy > most && (s->flags & 2))
                cy = most;
            aw[i].asked = TRUE, aw[i].askx = s->x, aw[i].asky = s->y;
            if (cy <= most && box(i, s->x, s->y + down, s->cx, cy))
                return;
            aw[i].framed = FALSE;
        }
    } else
        aw[i].framed = FALSE;
    if (!aw[i].framed)
        SetRect(r, s->x, s->y, s->x + s->cx, s->y + s->cy);
}

static void tell(int i)                 /* dc.c's */
{
    SYSWIN *s = &aw[i].w;
    SetWindowLong(aw[i].h, 4, MAKELONG(s->y, s->x));
    SetWindowLong(aw[i].h, 8, MAKELONG(s->cy, s->cx));
    SetWindowLong(aw[i].h, 12, aw[i].framed);
    SetWindowLong(aw[i].h, 0, s->serial);
}

static DWORD style_of(int i)
{
    return !aw[i].framed ? WS_POPUP | WS_SYSMENU : (aw[i].w.flags & 2) ? FRAMED | WS_MAXIMIZEBOX : FRAMED;
}

static void put(int i)
{
    HWND h = aw[i].h;
    RECT r;
    DWORD st = GetWindowLong(h, GWL_STYLE), want;
    BOOL was = placing;
    place(i, &r);
    tell(i);
    want = (st & ~(WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX)) | style_of(i);
    placing = TRUE;
    if (want != st)
        SetWindowLong(h, GWL_STYLE, want);
    if (IsIconic(h)) {
        WINDOWPLACEMENT p;
        p.length = sizeof p;
        GetWindowPlacement(h, &p);
        p.rcNormalPosition = r;
        p.flags = 0;
        p.showCmd = SW_SHOWMINNOACTIVE;
        SetWindowPlacement(h, &p);
        SetWindowPos(h, 0, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    } else
        SetWindowPos(h, 0, r.left, r.top, r.right - r.left, r.bottom - r.top,
                     SWP_NOZORDER | SWP_NOACTIVATE | (want != st ? SWP_FRAMECHANGED : 0));
    placing = was;
}

/* the keyboard to the Amiga's window, when ours is the active one */
static void hand_over(HWND h, int i)
{
    if (IsWindow(h) && aw[i].h == h && GetActiveWindow() == h && !IsIconic(h))
        k_sys()->apps(AP_FRONT, aw[i].w.serial, NULL, 0);
}

static void maximise(int i)
{
    SYSWIN *s = &aw[i].w;
    RECT r;
    int y;
    frame_rect(s, &r);
    y = s->y - r.top;
    if (box(i, 0, y, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) - y))
        aw[i].back[0] = s->x, aw[i].back[1] = s->y, aw[i].back[2] = s->cx, aw[i].back[3] = s->cy;
    else if (aw[i].back[2])
        box(i, aw[i].back[0], aw[i].back[1], aw[i].back[2], aw[i].back[3]);
}

LRESULT CALLBACK __export AmigaWinProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    int i;
    for (i = 0; i < 16 && aw[i].h != h; i++)
        ;
    if (i == 16)
        return DefWindowProc(h, msg, wp, lp);
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_NCPAINT:
    case WM_NCACTIVATE:
        if (aw[i].framed || IsIconic(h))
            break;
        return msg == WM_NCACTIVATE;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        if (IsIconic(h))
            break;
        BeginPaint(h, &ps);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_WINDOWPOSCHANGING:          /* the Amiga's first (a move, Tile, Cascade) */
        if (!placing && !IsIconic(h)) {
            WINDOWPOS FAR *p = (WINDOWPOS FAR *)lp;
            SYSWIN *s = &aw[i].w;
            RECT r;
            int x = s->x, y = s->y, cx = s->cx, cy = s->cy;
            GetWindowRect(h, &r);
            if (!(p->flags & SWP_NOMOVE))
                x += p->x - r.left, y += max(p->y, 0) - r.top;
            if (!(p->flags & SWP_NOSIZE))
                cx += p->cx - (r.right - r.left), cy += p->cy - (r.bottom - r.top);
            if (aw[i].framed && (x != s->x || y != s->y || cx != s->cx || cy != s->cy))
                box(i, x, y, cx, cy);
            p->flags |= SWP_NOMOVE | SWP_NOSIZE;
        }
        return 0;
    case WM_NCHITTEST: {
        LRESULT r = DefWindowProc(h, msg, wp, lp);
        return r >= HTLEFT && r <= HTBOTTOMRIGHT && !(aw[i].w.flags & 2) ? HTBORDER : r;
    }
    case WM_ACTIVATE:                   /* (by the mouse: when it is done, below) */
        if (wp && !placing && !HIWORD(lp) && GetKeyState(VK_LBUTTON) >= 0)
            k_sys()->apps(AP_FRONT, aw[i].w.serial, NULL, 0);
        break;
    case WM_NCLBUTTONDOWN:
    case WM_NCLBUTTONDBLCLK: {
        LRESULT r = DefWindowProc(h, msg, wp, lp);
        hand_over(h, i);
        return r;
    }
    case WM_SYSCOMMAND: {
        LRESULT r = 0;
        switch (wp & 0xFFF0) {
        case SC_MAXIMIZE:
            if (!IsIconic(h)) {
                maximise(i);
                break;
            }
        case SC_RESTORE:
            if (IsIconic(h)) {
                placing = TRUE;
                ShowWindow(h, SW_RESTORE);
                placing = FALSE;
                put(i);
                BringWindowToTop(h);
            }
            break;
        case SC_MINIMIZE:
            placing = TRUE;
            r = DefWindowProc(h, msg, wp, lp);
            placing = FALSE;
            k_sys()->apps(AP_FRONT, 0, NULL, 0);
            return r;
        case SC_TASKLIST:               /* another's window is about to come */
        case SC_SCREENSAVE:
            k_sys()->apps(AP_FRONT, 0, NULL, 0);
            return DefWindowProc(h, msg, wp, lp);
        case SC_SIZE:
            if (!(aw[i].w.flags & 2))
                break;
        default:
            r = DefWindowProc(h, msg, wp, lp);
        }
        hand_over(h, i);
        return r;
    }
    case WM_CLOSE:
        if (k_sys()->apps(AP_WCLOSE, aw[i].w.serial, NULL, 0))
            MessageBeep(0);
        return 0;
    case WM_DROPFILES:
        if (aw[i].w.drop) {
            POINT pt;
            RECT r;
            DragQueryPoint((HDROP)wp, &pt);
            ClientToScreen(h, &pt);
            GetWindowRect(h, &r);
            dropped(aw[i].w.drop, (long)(pt.x - aw[i].w.x) << 16 | (WORD)(pt.y - aw[i].w.y), (HDROP)wp);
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
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = AmigaWinProc;
        wc.cbClsExtra = 0;
        wc.cbWndExtra = sizeof(SYSPLACE);
        wc.hInstance = g_hinst;
        wc.hIcon = ExtractIcon(g_hinst, "TOOL.ICO", 0);
        if ((UINT)wc.hIcon <= 1)
            wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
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
        SYSWIN *s = &w[k], old;
        HWND h;
        BOOL was = FALSE;
        for (i = 0; i < 16 && !(aw[i].h && aw[i].w.serial == s->serial); i++)
            ;
        if (i == 16) {
            RECT r;
            for (i = 0; i < 16 && aw[i].h; i++)
                ;
            if (i == 16)
                break;
            aw[i].w = *s;
            aw[i].asked = FALSE, aw[i].back[2] = 0;
            place(i, &r);
            h = CreateWindowEx(WS_EX_AMIGA, cls_win, s->text[0] ? s->text : "Amiga", style_of(i),
                               r.left, r.top, r.right - r.left, r.bottom - r.top, NULL, NULL, g_hinst, NULL);
            if (!h)
                break;
            aw[i].h = h;
            tell(i);
            if (!(s->flags & 2))
                EnableMenuItem(GetSystemMenu(h, FALSE), SC_SIZE, MF_BYCOMMAND | MF_GRAYED);
            DragAcceptFiles(h, s->drop != 0);
            SetWindowPos(h, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        } else {
            h = aw[i].h;
            old = aw[i].w;
            was = old.active != 0;
            aw[i].w = *s;
            if (s->z == 1 && IsIconic(h))       /* its program wants it seen */
                ShowWindow(h, SW_SHOWNOACTIVATE), put(i);
            else if (s->x != old.x || s->y != old.y || s->cx != old.cx || s->cy != old.cy ||
                     s->top != old.top || s->right != old.right || s->bottom != old.bottom || s->left != old.left)
                put(i);
            if (s->z)
                SetWindowPos(h, s->z == 1 ? HWND_TOP : HWND_BOTTOM, 0, 0, 0, 0,
                             SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            if (lstrcmp(old.text, s->text))
                SetWindowText(h, s->text[0] ? s->text : "Amiga");
            if (!s->drop != !old.drop)
                DragAcceptFiles(h, s->drop != 0);
        }
        if (s->active && !was && GetActiveWindow() != h && !IsIconic(h))
            BringWindowToTop(h);
    }
    placing = FALSE;
}
