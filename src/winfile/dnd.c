/*
 * dnd.c - w16 File Manager: dragging files and directories.
 *
 * The source side is USER's DragObject (USER.464; Schulman, Undocumented
 * Windows ch. 6, and w16's user/drag.c for what 3.1's does): the list of
 * names in our data segment ("NAME " for files, the full path for
 * directories, each followed by a blank), its kind (1 program, 2 other
 * file, 3 directory, 4 several) with 8000h so that other programs are
 * asked too, an OFSTRUCT for a single file. A window of another program
 * that takes files (WS_EX_ACCEPTFILES: DefWindowProc answers "FILE") gets
 * WM_DROPFILES posted with the block ARCHITECTURE.md 13.3 describes, as
 * 3.1's File Manager sends it (Program Manager makes items of them).
 *
 * Our own panes, the drive bar and minimised directory windows take
 * drops: a directory line of the file list or the tree, a drive, a
 * window's directory. Between drives the files are copied, on one drive
 * moved; Ctrl copies, Alt moves (3.1's rules). The lists are subclassed
 * to start a drag when the pointer leaves the pressed line with the
 * button down, and to answer the drop messages.
 *
 * Files dropped on a program in the list are opened with it (3.1 has it
 * too; here also the Amiga's programs: openwith.h).
 */
#include "winfile.h"
#include "sysif.h"
extern struct sysif *k_sys(void);
#include "openwith.h"

#define WM_DROPOBJECT       0x022A
struct tagDRAGINFO;
static BOOL from_desktop(struct tagDRAGINFO FAR *di);
static BOOL desktop_target(HWND w, POINT pt, BOOL files, LPSTR dest);
#define WM_QUERYDROPOBJECT  0x022B
#define WM_DRAGLOOP         0x022D
#define WM_DRAGSELECT       0x022E
#define WM_DRAGMOVE         0x022F
#define DOF_EXECUTABLE      0x0001
#define DOF_DOCUMENT        0x0002
#define DOF_DIRECTORY       0x0003
#define DOF_MULTIPLE        0x0004
#define DOF_EXTERNAL        0x8000
#define DRAG_FILE           0x454C4946L     /* "FILE" */

typedef struct tagDRAGINFO {
    HWND hwndSource, hwndSink;
    WORD wFlags;
    WORD list;                          /* near pointer in the source's DS */
    HGLOBAL hOfstruct;
    POINT pt;
    DWORD unknown;
} DRAGINFO, FAR *LPDRAGINFO;

DWORD FAR PASCAL DragObject(HWND, HWND, WORD, HANDLE, WORD, HCURSOR);

static WNDPROC lb_proc;                 /* USER's list box procedure */
static HWND press_lb;
static POINT press_pt;
static HWND drag_sink;                  /* the last window that took it */
static POINT drag_pt;
static BOOL drag_ours;                  /* the sink is one of our windows */
static int drag_kind;
static int drag_drive;                  /* the source's drive */
static LPDIRWIN drag_from;
static int hit_item;                    /* target_of's line, -1 none */
static BOOL hit_free;                   /* a free place among the icons dragged from */
static int hit_prog;                    /* that line is a program: OW_*, else 0 */
static BOOL drag_files;                 /* only files are dragged, no directories */
static POINT drag_at;                   /* where it was pressed */
static HWND press_from;                 /* the list dragged from */
static HWND drag_lb;                    /* the file list dragged from */
static BOOL drag_hidden;                /* its dragged lines without pictures */

/* Over one of our windows the dragged lines lose their pictures, over
   another program's they have them; after the drop they stay as they
   were (obs WF11: NOTES.TXT blank during and after; WF12: CALC.HLP with
   its picture over Program Manager) */
static void hide_dragged(BOOL hide)
{
    int n, i;
    if (!drag_lb || hide == drag_hidden)
        return;
    drag_hidden = hide;
    n = (int)SendMessage(drag_lb, LB_GETCOUNT, 0, 0);
    for (i = 0; i < n; i++)
        if (SendMessage(drag_lb, LB_GETSEL, i, 0) > 0) {
            LPDENTRY e = dir_item(drag_from, i);
            RECT r;
            if (e)
                e->sel = (BYTE)hide;
            SendMessage(drag_lb, LB_GETITEMRECT, i, (LPARAM)(RECT FAR *)&r);
            InvalidateRect(drag_lb, &r, FALSE);
        }
    UpdateWindow(drag_lb);
}

/* ---- where a drop at (x, y) of window w would go: a full path, or
   FALSE when nowhere ---- */
static BOOL target_of(HWND w, int x, int y, LPSTR out)
{
    HWND p = GetParent(w);
    LPDIRWIN d;
    char cls[16];
    hit_item = -1;
    hit_free = FALSE;
    hit_prog = 0;
    GetClassName(w, cls, sizeof cls);
    if (!lstrcmp(cls, "WFS_Drives")) {
        int i = x < 0 ? -1 : x / g_dxdrive;
        d = dirwin_of(g_wfw ? active_dirwin() : p);
        if (!d || i < 0 || i >= g_ndrives)
            return FALSE;
        drive_dir(g_drivelist[i], out);
        return TRUE;
    }
    d = dirwin_of(p ? GetParent(p) : NULL);
    if (d && w == d->treelb) {
        int top = (int)SendMessage(w, LB_GETTOPINDEX, 0, 0);
        int i = top + y / g_dyitem;
        LPTNODE n = (LPTNODE)SendMessage(w, LB_GETITEMDATA, i, 0);
        if (i >= (int)SendMessage(w, LB_GETCOUNT, 0, 0) || (LONG)n == LB_ERR || !n)
            return FALSE;
        hit_item = i;
        tree_path_of(n, out, d->drive);
        return TRUE;
    }
    if (d && w == d->dirlb) {
        RECT r;
        int top = (int)SendMessage(w, LB_GETTOPINDEX, 0, 0), i;
        LPDENTRY e;
        GetClientRect(w, &r);
        if (d->view & VIEW_ICONS) {
            i = icons_hit(w, x, y);
            if (w == press_from && i >= 0 && SendMessage(w, LB_GETSEL, i, 0) > 0)
                i = -1;                 /* on themselves: moved a little */
            hit_free = w == press_from && i < 0;
            if (i < 0)
                i = 0x7FFF;
        } else if ((d->view & VIEW_DETAILMASK) == VIEW_NAMEONLY) {
            int rows = r.bottom / g_dyitem;
            if (rows < 1)
                rows = 1;
            /* below a column's last whole line no item (it was the next
               column's first) */
            i = (x < 0 || y < 0 || y / g_dyitem >= rows) ? 0x7FFF :
                top + (x / d->colw) * rows + y / g_dyitem;
        } else {
            i = top + y / g_dyitem;
        }
        s_cpy(out, d->path, PATHLEN);
        if (i < (int)SendMessage(w, LB_GETCOUNT, 0, 0) && (e = dir_item(d, i)) != NULL) {
            if (e->pic == BM_PARENT) {
                path_strip(out);
                hit_item = i;
            } else if (e->attr & ATTR_DIR) {
                path_add(out, e->name, PATHLEN);
                hit_item = i;
            } else if (drag_files && !(w == press_from && SendMessage(w, LB_GETSEL, i, 0) > 0)) {
                char full[PATHLEN];
                s_cpy(full, out, sizeof full);
                path_add(full, e->name, sizeof full);
                if (!e->opens)          /* (looked at once: floppies) */
                    e->opens = (BYTE)openwith_kind(full);
                if (e->opens != OW_NO) {
                    s_cpy(out, full, PATHLEN);
                    hit_item = i;
                    hit_prog = e->opens;
                }
            }
        }
        return TRUE;
    }
    d = dirwin_of(w);
    if (d && IsIconic(w)) {
        s_cpy(out, d->path, PATHLEN);
        return TRUE;
    }
    return FALSE;
}

/* ---- the line under the pointer is framed while a drag is over it
   (obs WF11 L02: a 1-pixel frame round the whole line, inverted so that
   it goes again) ---- */
static HWND frame_lb;
static int frame_item = -1;

static void invert_frame(HWND lb, int i)
{
    RECT r;
    HDC dc;
    if (SendMessage(lb, LB_GETITEMRECT, i, (LPARAM)(RECT FAR *)&r) == LB_ERR)
        return;
    dc = GetDC(lb);
    {
        /* a list box's DC is its parent's area (CS_PARENTDC, as on 3.1):
           the frame kept inside the list */
        RECT c;
        GetClientRect(lb, &c);
        IntersectClipRect(dc, 0, 0, c.right, c.bottom);
    }
    PatBlt(dc, r.left, r.top, r.right - r.left, 1, DSTINVERT);
    PatBlt(dc, r.left, r.bottom - 1, r.right - r.left, 1, DSTINVERT);
    PatBlt(dc, r.left, r.top + 1, 1, r.bottom - r.top - 2, DSTINVERT);
    PatBlt(dc, r.right - 1, r.top + 1, 1, r.bottom - r.top - 2, DSTINVERT);
    ReleaseDC(lb, dc);
}

static void frame_off(void)
{
    if (frame_lb && frame_item >= 0)
        invert_frame(frame_lb, frame_item);
    frame_lb = NULL;
    frame_item = -1;
}

static void frame_on(HWND lb, int i)
{
    if (lb == frame_lb && i == frame_item)
        return;
    frame_off();
    if (i < 0)
        return;
    frame_lb = lb;
    frame_item = i;
    invert_frame(lb, i);
}


static BOOL copying(int destdrive)
{
    if (GetKeyState(VK_CONTROL) < 0)
        return TRUE;
    if (GetKeyState(VK_MENU) < 0)
        return FALSE;
    return destdrive != drag_drive;
}

static HCURSOR drag_cursor(BOOL copy)
{
    int id;
    switch (drag_kind) {
    case DOF_DIRECTORY:
        id = copy ? IDC_COPYDIR : IDC_DRAGDIR;
        break;
    case DOF_MULTIPLE:
        id = copy ? IDC_COPYFILES : IDC_DRAGFILES;
        break;
    default:
        id = copy ? IDC_COPYFILE : IDC_DRAGFILE;
        break;
    }
    return LoadCursor(g_hinst, MAKEINTRESOURCE(id));
}

/* the dragged files opened with a program */
static void open_with(LPCSTR prog, int kind, LPCSTR names)
{
    char name[PATHLEN], path[PATHLEN], p[PATHLEN];
    LPCSTR s;
    LPSTR o;
    DWORD n = 1;
    HGLOBAL h;
    for (s = names; next_name(&s, name, sizeof name); ) {
        full_path(drag_from, name, path);
        n += s_len(path) + 14;
    }
    if (n > 0xFFF0L || (h = GlobalAlloc(GMEM_MOVEABLE, n)) == NULL)
        return;
    o = (LPSTR)GlobalLock(h);
    for (s = names; next_name(&s, name, sizeof name); ) {
        full_path(drag_from, name, path);
        alias_path(path, path);
        lstrcpy(o, path);
        o += s_len(o);
        *o++ = 0x1C;
    }
    *o = 0;
    if (openwith_start(g_frame, alias_path(prog, p), kind, (LPCSTR)GlobalLock(h), g_confmouse) && g_minonrun)
        ShowWindow(g_frame, SW_MINIMIZE);
    GlobalUnlock(h);
    GlobalFree(h);
}

/* a drop on one of our windows: copy or move there */
static LRESULT drop_here(HWND w, LPDRAGINFO di)
{
    char dest[PATHLEN], t[PATHLEN + 120];
    LPSTR list;
    BOOL copy;
    if (!drag_from || !target_of(w, di->pt.x, di->pt.y, dest))
        return 0;
    if (hit_prog) {
        open_with(dest, hit_prog, (LPCSTR)NP0(di->list));
        return 1;
    }
    if (hit_free && is_icons(w)) {      /* the icons put elsewhere */
        icons_moved(w, di->pt.x - drag_at.x, di->pt.y - drag_at.y);
        return 1;
    }
    if (!lstrcmpi(dest, drag_from->path) && dirwin_of(GetParent(GetParent(w))) == drag_from)
        return 0;
    copy = copying((dest[0] | 0x20) - 'a');
    list = (LPSTR)NP0(di->list);
    if (g_confmouse) {
        /* "Confirm Mouse Operation", "Are you sure you want to move the
           selected files or directories to C:\WFTEST\ALPHA?" (obs WF11) */
        wsprintf(t, load_str(copy ? IDS_MOUSECOPY : IDS_MOUSEMOVE), (LPSTR)dest);
        if (MessageBox(g_frame, t, load_str(IDS_CONFMOUSE), MB_YESNO | MB_ICONEXCLAMATION) != IDYES)
            return 1;
    }
    file_transfer(drag_from, list, dest, copy ? IDM_COPY : IDM_MOVE);
    return 1;
}

/* WM_DROPFILES for another program's window, the block as 3.1 builds it */
static void post_dropfiles(HWND sink, POINT pt, LPCSTR list)
{
    char name[PATHLEN], path[PATHLEN];
    LPCSTR p = list;
    DWORD n = 8 + 1;
    HGLOBAL h;
    LPBYTE b;
    WORD at = 8;
    RECT r;
    while (next_name(&p, name, sizeof name)) {
        full_path(drag_from, name, path);
        alias_path(path, path);         /* (as Windows' programs take them) */
        n += s_len(path) + 1;
    }
    if (n > 0xFFF0L)                    /* one segment: the offsets are words */
        return;
    h = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT | GMEM_SHARE, n);
    if (!h)
        return;
    b = (LPBYTE)GlobalLock(h);
    *(WORD FAR *)b = 8;
    GetClientRect(sink, &r);
    *(int FAR *)(b + 2) = pt.x;
    *(int FAR *)(b + 4) = pt.y;
    *(WORD FAR *)(b + 6) = !PtInRect(&r, pt);
    p = list;
    while (next_name(&p, name, sizeof name)) {
        full_path(drag_from, name, path);
        alias_path(path, path);
        lstrcpy((LPSTR)(b + at), path);
        at += s_len(path) + 1;
    }
    b[at] = 0;
    GlobalUnlock(h);
    if (!PostMessage(sink, WM_DROPFILES, (WPARAM)h, 0))
        GlobalFree(h);                  /* nobody will */
}

/* File, Leave Out: to Program Manager's desktop (progman/leftout.c), at no
   place of theirs */
void leave_out(LPDIRWIN d, LPCSTR list)
{
    HWND w = FindWindow("W31AmigaDesk", NULL);
    LPDIRWIN before = drag_from;
    POINT pt;
    if (!w) {
        MessageBeep(0);
        return;
    }
    pt.x = pt.y = -1;
    drag_from = d;
    post_dropfiles(w, pt, list);
    drag_from = before;
}

static void start_drag(HWND lb)
{
    LPDIRWIN d = dirwin_of(GetParent(GetParent(lb)));
    HGLOBAL hl;
    LPSTR text;
    HLOCAL local;
    NPSTR np;
    char name[PATHLEN];
    LPCSTR p;
    int count = 0, kind = 0;
    BOOL files = TRUE;
    HGLOBAL hof = NULL;
    DWORD r;
    if (!d)
        return;
    hl = selected_text(d, lb == d->treelb);
    if (!hl)
        return;
    text = (LPSTR)GlobalLock(hl);
    if (!text[0]) {
        GlobalUnlock(hl);
        GlobalFree(hl);
        return;
    }
    for (p = text; next_name(&p, name, sizeof name); count++) {
        char full[PATHLEN];
        int a;
        full_path(d, name, full);
        a = fs_getattr(full);
        if (a < 0 || (a & ATTR_DIR))
            files = FALSE;
        kind = (a >= 0 && (a & ATTR_DIR)) ? DOF_DIRECTORY :
               is_program(name) ? DOF_EXECUTABLE : DOF_DOCUMENT;
    }
    if (count > 1)
        kind = DOF_MULTIPLE;
    local = LocalAlloc(LMEM_FIXED, s_len(text) + 1);
    if (!local) {
        GlobalUnlock(hl);
        GlobalFree(hl);
        return;
    }
    np = (NPSTR)NP0(local);
    lstrcpy((LPSTR)np, text);
    if (count == 1 && kind != DOF_DIRECTORY) {
        OFSTRUCT FAR *of;
        char full[PATHLEN];
        p = text;
        next_name(&p, name, sizeof name);
        full_path(d, name, full);
        hof = GlobalAlloc(GMEM_MOVEABLE | GMEM_SHARE, sizeof(OFSTRUCT));
        if (hof) {
            of = (OFSTRUCT FAR *)GlobalLock(hof);
            alias_path(full, full);
            OpenFile(full, of, OF_PARSE);
            GlobalUnlock(hof);
        }
    }
    GlobalUnlock(hl);
    GlobalFree(hl);
    drag_lb = lb == d->dirlb ? lb : NULL;
    drag_hidden = FALSE;
    drag_files = files;
    press_from = lb;
    drag_kind = kind;
    drag_drive = d->drive;
    drag_from = d;
    drag_sink = NULL;
    drag_ours = FALSE;
    r = DragObject(GetDesktopWindow(), lb, (WORD)(kind | DOF_EXTERNAL), hof, (WORD)np,
                   drag_cursor(FALSE));
    if (r == DRAG_FILE && drag_sink && !drag_ours)
        post_dropfiles(drag_sink, drag_pt, (LPCSTR)np);
    if (drag_lb && is_icons(drag_lb))
        hide_dragged(FALSE);
    drag_from = NULL;
    if (hof)
        GlobalFree(hof);
    LocalFree(local);
}

static BOOL is_ours(HWND w)
{
    return w && GetWindowTask(w) == GetCurrentTask();
}

static HWND held_lb;                    /* a press on one of several selected files:
                                           kept from the list until the button is up
                                           (it would leave that one alone selected) */
static LPARAM held_at;

static BOOL one_of_many(HWND h, int x, int y)
{
    int i, n = (int)SendMessage(h, LB_GETCOUNT, 0, 0);
    POINT p;
    RECT r, c;
    if (is_icons(h))
        return (int)SendMessage(h, LB_GETSELCOUNT, 0, 0) > 1 && (i = icons_hit(h, x, y)) >= 0 &&
               SendMessage(h, LB_GETSEL, i, 0) > 0;
    if (!(GetWindowLong(h, GWL_STYLE) & LBS_EXTENDEDSEL) || (int)SendMessage(h, LB_GETSELCOUNT, 0, 0) < 2)
        return FALSE;
    p.x = x, p.y = y;
    GetClientRect(h, &c);
    for (i = (int)SendMessage(h, LB_GETTOPINDEX, 0, 0); i >= 0 && i < n; i++) {
        SendMessage(h, LB_GETITEMRECT, i, (LPARAM)(LPRECT)&r);
        if (PtInRect(&r, p))
            return SendMessage(h, LB_GETSEL, i, 0) > 0;
        if (r.left > c.right)
            break;
    }
    return FALSE;
}

LRESULT CALLBACK _export ListSubProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    WNDPROC own = is_icons(h) ? (WNDPROC)IconsWndProc : lb_proc;
    switch (msg) {
    case WM_LBUTTONDOWN:
        if (own != lb_proc && icons_hit(h, (short)LOWORD(lp), (short)HIWORD(lp)) < 0) {
            press_lb = held_lb = NULL;  /* (a band) */
            break;
        }
        press_lb = h;
        press_pt.x = (short)LOWORD(lp);
        press_pt.y = (short)HIWORD(lp);
        held_lb = NULL;
        if (!(wp & (MK_SHIFT | MK_CONTROL)) && one_of_many(h, press_pt.x, press_pt.y)) {
            held_lb = h;
            held_at = lp;
            SetFocus(h);
            SetCapture(h);
            return 0;
        }
        break;
    case WM_LBUTTONUP:
        press_lb = NULL;
        if (held_lb == h) {             /* only a click: the list's now */
            held_lb = NULL;
            ReleaseCapture();
            CallWindowProc((FARPROC)own, h, WM_LBUTTONDOWN, MK_LBUTTON, held_at);
        }
        break;
    case WM_MOUSEMOVE:
        if (press_lb == h && (wp & MK_LBUTTON)) {
            long dx = (short)LOWORD(lp) - press_pt.x, dy = (short)HIWORD(lp) - press_pt.y;
            if (dx * dx + dy * dy > 4) {
                press_lb = held_lb = NULL;
                ReleaseCapture();
                drag_at = press_pt;
                start_drag(h);
                return 0;
            }
            return 0;
        }
        break;
    case WM_QUERYDROPOBJECT: {
        char dest[PATHLEN];
        LPDRAGINFO di = (LPDRAGINFO)lp;
        BOOL ok;
        if (!wp && from_desktop(di)) {
            ok = desktop_target(h, di->pt, (di->wFlags & 0xF) != DOF_DIRECTORY, dest);
            frame_on(h, ok ? hit_item : -1);
            return ok;
        }
        if (wp || !is_ours(di->hwndSource)) {
            if (frame_lb == h)
                frame_off();
            return 0;
        }
        ok = target_of(h, di->pt.x, di->pt.y, dest);
        frame_on(h, ok ? hit_item : -1);
        return ok;
    }
    case WM_DROPFILES:
        desktop_drop(h, (HDROP)wp);
        return 0;
    case WM_DROPOBJECT:
        if (from_desktop((LPDRAGINFO)lp)) {
            frame_off();
            return DRAG_FILE;
        }
        /* 3.1 leaves the frame where it is (obs WF11) */
        frame_lb = NULL;
        frame_item = -1;
        return drop_here(h, (LPDRAGINFO)lp);
    case WM_DRAGLOOP:
        /* the source: the sink and the point for WM_DROPFILES, and the
           cursor for a copy or a move */
        if (drag_from) {
            LPDRAGINFO di = (LPDRAGINFO)lp;
            if (wp && di->hwndSink) {
                char dest[PATHLEN];
                drag_sink = di->hwndSink;
                drag_pt = di->pt;
                drag_ours = is_ours(drag_sink);
                hide_dragged(drag_ours);
                if (drag_ours && target_of(drag_sink, di->pt.x, di->pt.y, dest))
                    SetCursor(drag_cursor(!hit_prog && copying((dest[0] | 0x20) - 'a')));
            } else if (!wp) {
                drag_sink = NULL;
            }
        }
        return 0;
    case WM_DRAGSELECT:
        if (!wp && frame_lb == h)
            frame_off();
        return 0;
    case WM_DRAGMOVE:
        return 0;
    }
    return CallWindowProc((FARPROC)own, h, msg, wp, lp);
}

/* an icon left out on the desktop (progman/leftout.c) dragged over one of
   our windows: it posts its name when we take it */
static BOOL from_desktop(LPDRAGINFO di)
{
    char c[16];
    return IsWindow(di->hwndSource) && GetClassName(di->hwndSource, c, sizeof c) &&
           !lstrcmp(c, "W31AmigaLeft");
}

static BOOL desktop_target(HWND w, POINT pt, BOOL files, LPSTR dest)
{
    drag_files = files;
    press_from = NULL;
    return target_of(w, pt.x, pt.y, dest);
}

/* ... and here it is */
void desktop_drop(HWND w, HDROP h)
{
    char path[PATHLEN], dest[PATHLEN], t[PATHLEN + 120], list[PATHLEN + 4];
    LPDIRWIN d = dirwin_of(active_dirwin()), before = drag_from;
    int drive = drag_drive, k;
    SYSFIND f;
    POINT pt;
    BOOL copy;
    DragQueryPoint(h, &pt);
    k = DragQueryFile(h, 0, path, sizeof path);
    DragFinish(h);
    if (!d || !k || !k_sys()->stat(path, &f) || !desktop_target(w, pt, !(f.attr & ATTR_DIR), dest))
        return;
    for (k = s_len(path); k && path[k - 1] != '\\'; k--)
        ;
    if (k + s_len(f.real) < PATHLEN)    /* (it comes with short names) */
        lstrcpy(path + k, f.real);
    wsprintf(list, "\"%s\"", (LPSTR)path);
    drag_from = d;
    drag_drive = (path[0] | 0x20) - 'a';
    if (hit_prog) {
        open_with(dest, hit_prog, list);
    } else {
        char a[PATHLEN], b[PATHLEN];
        alias_path(path, a);
        for (k = s_len(a); k && a[k - 1] != '\\'; k--)
            ;
        a[k > 3 ? k - 1 : k] = 0;
        alias_path(dest, b);
        copy = copying((dest[0] | 0x20) - 'a');
        if (!lstrcmpi(a, b)) {
            MessageBeep(0);             /* it is there */
        } else {
            wsprintf(t, load_str(copy ? IDS_MOUSECOPY : IDS_MOUSEMOVE), (LPSTR)dest);
            if (!g_confmouse || MessageBox(g_frame, t, load_str(IDS_CONFMOUSE),
                                           MB_YESNO | MB_ICONEXCLAMATION) == IDYES)
                file_transfer(d, list, dest, copy ? IDM_COPY : IDM_MOVE);
        }
    }
    drag_from = before;
    drag_drive = drive;
}

/* the drive bar and minimised windows answer through these */
LRESULT dnd_query(HWND w, LPARAM lp)
{
    char dest[PATHLEN];
    LPDRAGINFO di = (LPDRAGINFO)lp;
    if (from_desktop(di))
        return desktop_target(w, di->pt, (di->wFlags & 0xF) != DOF_DIRECTORY, dest);
    if (!is_ours(di->hwndSource))
        return 0;
    return target_of(w, di->pt.x, di->pt.y, dest);
}

LRESULT dnd_drop(HWND w, LPARAM lp)
{
    return from_desktop((LPDRAGINFO)lp) ? DRAG_FILE : drop_here(w, (LPDRAGINFO)lp);
}

void dnd_subclass(HWND lb)
{
    static FARPROC thunk;
    if (!thunk)
        thunk = MakeProcInstance((FARPROC)ListSubProc, g_hinst);
    if (!lb_proc && !is_icons(lb))
        lb_proc = (WNDPROC)GetWindowLong(lb, GWL_WNDPROC);
    SetWindowLong(lb, GWL_WNDPROC, (LONG)thunk);
}
