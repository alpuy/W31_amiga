/*
 * leftout.c - files, programs and drawers left on the desktop, Workbench's
 * Leave Out. They stay where they are on their disk: the icon only stands for
 * them. File Manager's files are dropped on the desktop itself (USER's
 * DragObject asks our hidden window W31AmigaDesk for it), or its File, Leave
 * Out sends them. A double click opens one; files dropped on a program are
 * opened with it, on a drawer copied there; its menu puts it away.
 *
 * PROGMAN.INI, [AmigaDesktop]: Disk:\DOS\PATH=x y - by the disk's name, as
 * the drives' letters change. While its disk is out an icon is not shown.
 */
#include "progman.h"
#include "low.h"
#include "sysif.h"
#include "shellapi.h"
#include "openwith.h"

extern struct sysif *k_sys(void);
extern HWND file_manager(int drive);
HICON WINAPI ExtractAssociatedIcon(HINSTANCE, LPSTR, LPWORD);
DWORD FAR PASCAL DragObject(HWND, HWND, WORD, WORD, WORD, HCURSOR);
void drop_in_trash(HWND owner, HDROP h, UINT n);
void trash_open(void);

#define WM_DROPOBJECT      0x022A
#define WM_QUERYDROPOBJECT 0x022B
#define WM_DRAGLOOP        0x022D
#define DRAG_FILE          0x454C4946L  /* "FILE" */
typedef struct {                        /* USER's (winfile/dnd.c) */
    HWND hwndSource, hwndSink;
    WORD wFlags, list;
    HGLOBAL hOfstruct;
    POINT pt;
    DWORD unknown;
} DRAGINFO;

#define LEFT_MAX 40
#define PATHMAX  260
#define ID_OPEN  0x10
#define ID_SHOW  0x20
#define ID_AWAY  0x30

static char cls_left[] = "W31AmigaLeft", cls_desk[] = "W31AmigaDesk", sect[] = "AmigaDesktop";
static struct { HWND h; HICON icon; int kind; BOOL dir; char key[PATHMAX], path[PATHMAX]; } lo[LEFT_MAX];
static BOOL placing;

static int index_of(HWND h)
{
    int i;
    for (i = 0; i < LEFT_MAX && lo[i].h != h; i++)
        ;
    return i;
}

/* a disk's name, if it can stand in PROGMAN.INI */
static BOOL disk_name(int d, LPSTR t)
{
    static char label[64];
    unsigned long a, b;
    LPCSTR p;
    if (d == 2 || !k_sys()->drivetype(d) || !k_sys()->volume(d, label, &a, &b))
        return FALSE;                   /* (C: is a drawer of another's) */
    label[sizeof label - 1] = 0;
    if (!label[0] || !label[1] || label[0] == '[' || label[0] == ';' || label[0] == ' ')
        return FALSE;
    for (p = label; *p; p++)
        if (*p == '=')
            return FALSE;
    lstrcpy(t, label);
    return TRUE;
}

static BOOL key_of(LPCSTR path, LPSTR key)
{
    char t[64];
    int d = (path[0] | 0x20) - 'a';
    if (d < 0 || d > 25 || path[1] != ':' || s_len(path) < 4 || s_len(path) + 64 > PATHMAX)
        return FALSE;
    lstrcpy(key, path);
    if (disk_name(d, t)) {
        lstrcpy(key, t);
        lstrcat(key, path + 1);
    }
    return TRUE;
}

/* 0: its disk is not there; 1 it is, not the file; 2 both */
static int path_of(LPCSTR key, LPSTR path, SYSFIND *f)
{
    char t[64];
    int d, n, r = 0;
    if (key[1] == ':') {
        s_cpy(path, key, PATHMAX);
        d = (key[0] | 0x20) - 'a';
        if (d < 0 || d > 25 || !k_sys()->drivetype(d))
            return 0;
        return k_sys()->stat(path, f) ? 2 : d < 2 ? 0 : 1;
    }
    for (n = 0; key[n] && key[n] != ':'; n++)
        ;
    if (!key[n] || n >= (int)sizeof t)
        return 0;
    for (d = 0; d < 26; d++)
        if (disk_name(d, t) && s_len(t) == n) {
            char k[64];
            s_cpy(k, key, n + 1);
            if (lstrcmpi(k, t))
                continue;
            path[0] = (char)('A' + d);
            s_cpy(path + 1, key + n, PATHMAX - 1);
            if (k_sys()->stat(path, f))
                return 2;
            if (d >= 2)                 /* (a floppy may not be ready) */
                r = 1;
        }
    return r;
}

static void forget(LPCSTR key) { WritePrivateProfileString(sect, key, NULL, g_ini); }

static void take_down(int i)
{
    HWND h = lo[i].h;
    lo[i].h = NULL;
    if (IsWindow(h))
        DestroyWindow(h);
    if ((UINT)lo[i].icon > 1)
        DestroyIcon(lo[i].icon);
    lo[i].icon = NULL;
}

static HICON picture(LPCSTR path, BOOL dir, int kind)
{
    char t[PATHMAX + 8];
    HICON c;
    UINT n = 0;
    int k = s_len(path);
    s_cpy(t, path, sizeof t);
    if (k < 6 || lstrcmpi(path + k - 5, ".info")) {
        SYSFIND f;                      /* X's icon: X.info, by its long name */
        for (; k && t[k - 1] != '\\'; k--)
            ;
        if (k_sys()->stat(path, &f) && k + s_len(f.real) + 6 < (int)sizeof t) {
            lstrcpy(t + k, f.real);
            lstrcat(t, ".info");
        }
    }
    c = ExtractIcon(g_hinst, t, 0);
    if ((UINT)c > 1)
        return c;
    if (!dir && kind != OW_AMIGA) {
        s_cpy(t, path, sizeof t);
        c = ExtractAssociatedIcon(g_hinst, t, (LPWORD)&n);
        if ((UINT)c > 1)
            return c;
    }
    c = ExtractIcon(g_hinst, dir ? "DRAWER.ICO" : kind == OW_AMIGA ? "TOOL.ICO" : "PROJECT.ICO", 0);
    return (UINT)c > 1 ? c : CopyIcon(g_hinst, LoadIcon(NULL, IDI_APPLICATION));
}

/* File Manager shows drawer dir, or copies h's files there */
static void to_drawer(LPCSTR dir, HDROP h)
{
    UINT n = h ? DragQueryFile(h, (UINT)-1, NULL, 0) : 0, k;
    DWORD size = s_len(dir) + 2;
    HGLOBAL g;
    HWND w;
    LPSTR o;
    for (k = 0; k < n; k++)
        size += DragQueryFile(h, k, NULL, 0) + 2;
    g = GlobalAlloc(GMEM_MOVEABLE | GMEM_SHARE, size);
    if (!g)
        return;
    o = GlobalLock(g);
    lstrcpy(o, dir);
    o += s_len(o) + 1;
    for (k = 0; k < n; k++) {
        DragQueryFile(h, k, o, 260);
        o += s_len(o) + 1;
    }
    *o = 0;
    GlobalUnlock(g);
    w = file_manager(-1);
    if (!w || !PostMessage(w, RegisterWindowMessage("W31AmigaOpen"), 0x100, (LPARAM)(DWORD)(UINT)g))
        GlobalFree(g);
}

static void drawer_of(LPCSTR path, LPSTR dir)
{
    int k;
    s_cpy(dir, path, PATHMAX);
    for (k = s_len(dir); k && dir[k - 1] != '\\'; k--)
        ;
    dir[k > 3 ? k - 1 : k] = 0;
}

static void open_it(int i)
{
    char path[PATHMAX], dir[PATHMAX];
    lstrcpy(path, lo[i].path);
    if (lo[i].dir) {
        to_drawer(path, NULL);
        return;
    }
    drawer_of(path, dir);
    pm_exec(g_frame, path, dir, FALSE, FALSE);
}

static void dropped_on(int i, HDROP h)
{
    char path[PATHMAX];
    lstrcpy(path, lo[i].path);
    if (lo[i].dir) {
        to_drawer(path, h);
    } else {
        UINT n = DragQueryFile(h, (UINT)-1, NULL, 0), k;
        int kind = lo[i].kind;
        DWORD size = 1;
        LPSTR list, o;
        for (k = 0; k < n; k++)
            size += DragQueryFile(h, k, NULL, 0) + 2;
        list = o = mem_alloc(size);
        for (k = 0; list && k < n; k++) {
            DragQueryFile(h, k, o, (UINT)(size - (o - list)));
            if (openwith_kind(o) != OW_NO)
                break;                  /* a program is no document */
            o += s_len(o);
            *o++ = 0x1C, *o = 0;
        }
        if (list && k < n)
            MessageBeep(0);
        else if (list)
            openwith_start(NULL, path, kind, list, TRUE);
        mem_free(list);
    }
    DragFinish(h);
}

/* ---- an icon dragged: to another place on the desktop, or on something
   that takes files. A disk copies it, File Manager copies or moves it, the
   Trash Can throws it away, a program opens it ---- */
static UINT own_drag;
static HWND dragged, drag_sink;
static POINT drag_pt;

static void post_file(HWND sink, POINT pt, LPCSTR path)
{
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT | GMEM_SHARE, 8 + s_len(path) + 2);
    LPBYTE b;
    RECT r;
    if (!h)
        return;
    b = (LPBYTE)GlobalLock(h);          /* (the block: winfile/dnd.c) */
    GetClientRect(sink, &r);
    *(WORD FAR *)b = 8;
    *(int FAR *)(b + 2) = pt.x;
    *(int FAR *)(b + 4) = pt.y;
    *(WORD FAR *)(b + 6) = !PtInRect(&r, pt);
    lstrcpy((LPSTR)(b + 8), path);
    GlobalUnlock(h);
    if (!PostMessage(sink, WM_DROPFILES, (WPARAM)h, 0))
        GlobalFree(h);
}

static void drag(HWND h, int i)
{
    char path[PATHMAX], cls[16];
    HICON c = CopyIcon(g_hinst, lo[i].icon);
    WORD kind = lo[i].dir ? 3 : lo[i].kind != OW_NO ? 1 : 2;
    DWORD r;
    POINT p;
    lstrcpy(path, lo[i].path);
    dragged = h;
    drag_sink = NULL;
    r = DragObject(GetDesktopWindow(), h, (WORD)(kind | 0x8000), 0, 0, c);
    dragged = NULL;
    if (c)
        DestroyIcon(c);
    if (r != DRAG_FILE || !drag_sink || !IsWindow(drag_sink) || !IsWindow(h))
        return;
    GetClassName(drag_sink, cls, sizeof cls);
    if (drag_sink == h || !lstrcmp(cls, cls_desk)) {
        GetCursorPos(&p);
        p.x -= BIGICW / 2 + 2;
        p.y -= BIGICH / 2 + 2;
        SetWindowPos(h, NULL, p.x < 0 ? 0 : p.x, p.y < 0 ? 0 : p.y, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    } else {
        post_file(drag_sink, drag_pt, path);
    }
}

static void put_away(int i)
{
    forget(lo[i].key);
    take_down(i);
}

LRESULT CALLBACK __export LeftProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    int i = index_of(h);
    if (msg == own_drag && msg && i < LEFT_MAX) {   /* (USER's track.c) */
        drag(h, i);
        return 1;
    }
    if (i < LEFT_MAX)
        switch (msg) {
        case WM_QUERYOPEN:
            return FALSE;
        case WM_SYSCOMMAND:
            switch (wp & 0xFFF0) {
            case SC_RESTORE:
            case SC_MAXIMIZE:
            case ID_OPEN:
                open_it(i);
                return 0;
            case ID_SHOW: {
                char dir[PATHMAX];
                drawer_of(lo[i].path, dir);
                to_drawer(dir, NULL);
                return 0;
            }
            case ID_AWAY: {
                HWND w = h;             /* the window below, not ours, is next */
                while ((w = GetWindow(w, GW_HWNDNEXT)) != NULL &&
                       (!IsWindowVisible(w) || IsIconic(w) || !IsWindowEnabled(w)))
                    ;
                put_away(i);
                if (w)
                    BringWindowToTop(w);
                return 0;
            }
            case SC_CLOSE:
                return 0;
            }
            break;
        case WM_CLOSE:
            return 0;
        case WM_QUERYDRAGICON:
            return (LRESULT)(DWORD)(WORD)lo[i].icon;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            DefWindowProc(h, WM_ICONERASEBKGND, (WPARAM)dc, 0);
            BIG_ICON(dc, 2, 2, lo[i].icon);
            EndPaint(h, &ps);
            return 0;
        }
        case WM_WINDOWPOSCHANGED:
            if (!placing && !(((WINDOWPOS FAR *)lp)->flags & SWP_NOMOVE)) {
                char t[24];
                RECT r;
                GetWindowRect(h, &r);
                wsprintf(t, "%d %d", r.left, LOWOUT(r.top));
                WritePrivateProfileString(sect, lo[i].key, t, g_ini);
            }
            break;
        case WM_DROPFILES:
            dropped_on(i, (HDROP)wp);
            return 0;
        case WM_DRAGLOOP:               /* where our drag is */
            drag_sink = wp ? ((DRAGINFO FAR *)lp)->hwndSink : NULL;
            drag_pt = ((DRAGINFO FAR *)lp)->pt;
            return 0;
        case WM_QUERYDROPOBJECT:
            if (h == dragged)
                return 1;
            break;
        case WM_DROPOBJECT:
            if (h == dragged)
                return DRAG_FILE;
            break;
        }
    return DefWindowProc(h, msg, wp, lp);
}

void leftout_update(void);
static void own_menu(HWND h);
static void put_icon(HWND h, LPCSTR t);

static BOOL number(LPCSTR *p, int *n)
{
    LPCSTR q = *p;
    while (*q == ' ')
        q++;
    if (*q < '0' || *q > '9')
        return FALSE;
    for (*n = 0; *q >= '0' && *q <= '9' && *n < 3000; q++)
        *n = *n * 10 + *q - '0';
    *p = q;
    return TRUE;
}

static BOOL show(LPCSTR key, LPCSTR path, const SYSFIND *f)
{
    char t[112];
    HMENU m;
    int i, n;
    for (i = 0; i < LEFT_MAX && lo[i].h; i++)
        ;
    if (i == LEFT_MAX)
        return FALSE;
    lstrcpy(lo[i].key, key);
    lstrcpy(lo[i].path, path);
    lo[i].dir = (f->attr & 0x10) != 0;
    s_cpy(t, f->real, sizeof t);
    n = s_len(t);
    lo[i].kind = lo[i].dir ? OW_NO : openwith_kind(path);
    if (n > 5 && !lstrcmpi(t + n - 5, ".info")) {
        t[n - 5] = 0;                   /* an icon: its program's name */
        if (!lo[i].dir)
            lo[i].kind = OW_AMIGA;
    }
    lo[i].icon = picture(path, lo[i].dir, lo[i].kind);
    placing = TRUE;
    lo[i].h = CreateWindowEx(WS_EX_DESKICON, cls_left, t, WS_OVERLAPPEDWINDOW | WS_MINIMIZE,
                           CW_USEDEFAULT, 0, CW_USEDEFAULT, 0, NULL, NULL, g_hinst, NULL);
    if (!lo[i].h) {
        placing = FALSE;
        DestroyIcon(lo[i].icon);
        return FALSE;
    }
    own_menu(lo[i].h);
    m = GetSystemMenu(lo[i].h, FALSE);
    AppendMenu(m, MF_STRING, ID_SHOW, "&Show Its Directory");
    AppendMenu(m, MF_SEPARATOR, 0, NULL);
    AppendMenu(m, MF_STRING, ID_AWAY, "&Put Away");
    DragAcceptFiles(lo[i].h, lo[i].dir || lo[i].kind != OW_NO);
    GetPrivateProfileString(sect, key, "", t, sizeof t, g_ini);
    put_icon(lo[i].h, t);
    placing = FALSE;
    return TRUE;
}

/* ---- the Trash Can: a double click shows what is in it, files dropped
   there go to their disk's. [Settings] AmigaTrash=0: none ---- */
static char cls_can[] = "W31AmigaTrash", can_key[] = "Trash Can";
static HICON can_icon;

LRESULT CALLBACK __export CanProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_QUERYOPEN:
        return FALSE;
    case WM_SYSCOMMAND:
        switch (wp & 0xFFF0) {
        case SC_RESTORE:
        case SC_MAXIMIZE:
        case ID_OPEN:
            trash_open();
            leftout_update();
            return 0;
        case SC_CLOSE:
            return 0;
        }
        break;
    case WM_CLOSE:
        return 0;
    case WM_QUERYDRAGICON:
        return (LRESULT)(DWORD)(WORD)can_icon;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        DefWindowProc(h, WM_ICONERASEBKGND, (WPARAM)dc, 0);
        if (LOWSCR)
            BIG_ICON(dc, 2, 2, can_icon);
        else                            /* (as big as the disks beside it) */
            DrawIcon(dc, 2 + (BIGICW - DESKICW) / 2, 2 + BIGICH - DESKICH, can_icon);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_WINDOWPOSCHANGED:
        if (!placing && !(((WINDOWPOS FAR *)lp)->flags & SWP_NOMOVE)) {
            char t[24];
            RECT r;
            GetWindowRect(h, &r);
            wsprintf(t, "%d %d", r.left, LOWOUT(r.top));
            WritePrivateProfileString("AmigaDisks", can_key, t, g_ini);
        }
        break;
    case WM_DROPFILES:
        drop_in_trash(NULL, (HDROP)wp, DragQueryFile((HDROP)wp, (UINT)-1, NULL, 0));
        DragFinish((HDROP)wp);
        leftout_update();
        return 0;
    }
    return DefWindowProc(h, msg, wp, lp);
}

static void own_menu(HWND h)
{
    HMENU m = GetSystemMenu(h, FALSE);
    while (GetMenuItemCount(m) > 0 && DeleteMenu(m, 0, MF_BYPOSITION))
        ;
    AppendMenu(m, MF_STRING, ID_OPEN, "&Open");
}

/* an icon's window shown: at t's place ("x y"), or the next free one */
static void put_icon(HWND h, LPCSTR t)
{
    int x, y;
    if (number(&t, &x) && number(&t, &y) && (y = LOWIN(y), TRUE) &&
        x < GetSystemMetrics(SM_CXSCREEN) - 16 && y < GetSystemMetrics(SM_CYSCREEN) - 16)
        SetWindowPos(h, 0, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    ShowWindow(h, SW_SHOWMINNOACTIVE);
    SetWindowPos(h, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

static void can_make(void)
{
    static BOOL done;
    char t[24];
    HWND h;
    if (done || !GetPrivateProfileInt("Settings", "AmigaTrash", 1, g_ini))
        return;
    done = TRUE;
    can_icon = ExtractIcon(g_hinst, "TRASHCAN.INF", 0);
    if ((UINT)can_icon <= 1)
        can_icon = CopyIcon(g_hinst, LoadIcon(NULL, IDI_APPLICATION));
    placing = TRUE;
    h = CreateWindowEx(WS_EX_DESKICON, cls_can, can_key, WS_OVERLAPPEDWINDOW | WS_MINIMIZE,
                     CW_USEDEFAULT, 0, CW_USEDEFAULT, 0, NULL, NULL, g_hinst, NULL);
    if (h) {
        own_menu(h);
        DragAcceptFiles(h, TRUE);
        GetPrivateProfileString("AmigaDisks", can_key, "", t, sizeof t, g_ini);
        put_icon(h, t);
    }
    placing = FALSE;
}

/* the desktop as PROGMAN.INI and the disks say */
/* every icon afresh: one of them has another picture */
void leftout_again(void)
{
    int i;
    for (i = 0; i < LEFT_MAX; i++)
        if (lo[i].h)
            take_down(i);
    leftout_update();
}

void leftout_update(void)
{
    char path[PATHMAX];
    SYSFIND f;
    LPSTR all, p;
    int i, r;
    can_make();
    for (i = 0; i < LEFT_MAX; i++)
        if (lo[i].h) {
            r = path_of(lo[i].key, path, &f);
            if (r == 1)
                forget(lo[i].key);      /* deleted */
            if (r != 2 || lstrcmpi(path, lo[i].path))
                take_down(i);
        }
    all = mem_alloc(9000);
    if (!all)
        return;
    GetPrivateProfileString(sect, NULL, "", all, 9000, g_ini);
    for (p = all; *p; p += s_len(p) + 1) {
        if (s_len(p) >= PATHMAX)
            continue;
        for (i = 0; i < LEFT_MAX && !(lo[i].h && !lstrcmpi(lo[i].key, p)); i++)
            ;
        if (i < LEFT_MAX)
            continue;
        r = path_of(p, path, &f);
        if (r == 1)
            forget(p);
        else if (r == 2 && !show(p, path, &f))
            break;
    }
    mem_free(all);
}

/* files dropped on the desktop, at pt; from Leave Out: anywhere */
static void leave_out(HDROP h)
{
    UINT n = DragQueryFile(h, (UINT)-1, NULL, 0), k;
    char path[PATHMAX], key[PATHMAX], t[24];
    POINT pt;
    SYSFIND f;
    int i, used = 0, wide = GetSystemMetrics(SM_CXSCREEN);
    BOOL full = FALSE;
    DragQueryPoint(h, &pt);
    for (k = 0; k < n; k++) {
        if (DragQueryFile(h, k, NULL, 0) >= PATHMAX)
            continue;
        DragQueryFile(h, k, path, sizeof path);
        if (!key_of(path, key) || !k_sys()->stat(path, &f)) {
            MessageBeep(0);             /* (a whole disk has its icon) */
            continue;
        }
        t[0] = 0;
        if (pt.x >= 0) {
            int x = pt.x - BIGICW / 2 + used++ * GetSystemMetrics(SM_CXICONSPACING), y = pt.y - BIGICH / 2;
            while (x > wide - BIGICW - 8 && x >= wide / 2)
                x -= wide - 60, y += 12;
            wsprintf(t, "%d %d", x < 0 ? 0 : x, y < 0 ? 0 : LOWOUT(y));
        }
        for (i = 0; i < LEFT_MAX && !(lo[i].h && !lstrcmpi(lo[i].key, key)); i++)
            ;
        if (i < LEFT_MAX) {             /* there already: only moved */
            if (!t[0])
                continue;
            take_down(i);
        }
        WritePrivateProfileString(sect, key, t[0] ? (LPCSTR)t : "-", g_ini);
        if (!show(key, path, &f)) {
            forget(key);
            full = TRUE;
        } else if (!t[0]) {             /* its place, kept from now on */
            for (i = 0; i < LEFT_MAX && !(lo[i].h && !lstrcmpi(lo[i].key, key)); i++)
                ;
            if (i < LEFT_MAX) {
                RECT r;
                GetWindowRect(lo[i].h, &r);
                wsprintf(t, "%d %d", r.left, LOWOUT(r.top));
                WritePrivateProfileString(sect, key, t, g_ini);
            }
        }
    }
    DragFinish(h);
    if (full)
        MessageBox(g_frame, "There is no room for more icons on the desktop.", "Leave Out",
                   MB_OK | MB_ICONEXCLAMATION);
}

LRESULT CALLBACK __export DeskProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_DROPFILES) {
        leave_out((HDROP)wp);
        return 0;
    }
    return DefWindowProc(h, msg, wp, lp);
}

/* a file or directory has gone elsewhere: old is it, or a directory it is in */
void leftout_moved(LPCSTR real, LPCSTR dos, LPCSTR now)
{
    char k[PATHMAX], key[PATHMAX], at[24];
    int i, j, n;
    for (i = 0; i < LEFT_MAX; i++) {
        if (!lo[i].h)
            continue;
        for (j = 0; j < 2; j++) {
            LPCSTR old = j ? real : dos;
            n = s_len(old);
            if (n >= PATHMAX || s_len(lo[i].path) < n || (lo[i].path[n] && lo[i].path[n] != '\\'))
                continue;
            s_cpy(k, lo[i].path, n + 1);
            if (!lstrcmpi(k, old))
                break;
        }
        if (j == 2 || s_len(now) + s_len(lo[i].path + n) >= PATHMAX)
            continue;
        lstrcpy(k, now);
        lstrcat(k, lo[i].path + n);
        GetPrivateProfileString(sect, lo[i].key, "-", at, sizeof at, g_ini);
        put_away(i);
        if (key_of(k, key))
            WritePrivateProfileString(sect, key, at, g_ini);
    }
    leftout_update();
}

void leftout_init(void)
{
    WNDCLASS wc;
    HWND w;
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = LeftProc;
    wc.cbClsExtra = wc.cbWndExtra = 0;
    wc.hInstance = g_hinst;
    wc.hIcon = NULL;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszMenuName = NULL;
    wc.lpszClassName = cls_left;
    RegisterClass(&wc);
    own_drag = RegisterWindowMessage("W31AmigaIconDrag");
    wc.lpfnWndProc = CanProc;
    wc.lpszClassName = cls_can;
    RegisterClass(&wc);
    wc.lpfnWndProc = DeskProc;
    wc.lpszClassName = cls_desk;
    RegisterClass(&wc);
    w = CreateWindow(cls_desk, NULL, WS_POPUP, 0, 0, 0, 0, NULL, NULL, g_hinst, NULL);
    if (w)
        DragAcceptFiles(w, TRUE);
}
