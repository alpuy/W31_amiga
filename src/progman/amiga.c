/*
 * amiga.c - the Amiga's own programs in Program Manager: the groups "Amiga"
 * and "Amiga Games", made from the icons found on its disks (reading the
 * file AMIGA$ gives the list: kind, name, the icon's path; kernel/amiga.c).
 * At the first start, and with File > Find Amiga Programs. The search is a
 * process of the Amiga's (DK_SCAN), and the icons are added one by one.
 */
#include "progman.h"
#include "sysif.h"
struct sysif *k_sys(void);
#include "dlgmem.h"
void leftout_again(void);

void group_write_batch(void);
extern BOOL g_batch;                    /* group.c: files written at the end */
#define PER_GROUP 40

static BOOL add(HWND g, LPSTR name, LPSTR cmd, LPSTR icon, WORD index)
{
    itemprops ip;
    BOOL ok;
    ip.cmd = s_dup(cmd);
    ip.desc = s_dup(name);
    ip.dir = s_dup("");
    ip.iconpath = s_dup(icon);
    ip.iconindex = index;
    ip.has_pos = FALSE;
    ip.x = ip.y = 0;
    ip.hotkey = 0;
    ip.minimized = FALSE;
    ip.icon = NULL;
    ip.dde = TRUE;
    g_batch = TRUE;                     /* (only here: what the user does is written at once) */
    ok = ip.cmd && ip.desc && ip.dir && ip.iconpath && group_add_item(g, &ip);
    g_batch = FALSE;
    itemprops_free(&ip);
    return ok;
}

static void group_title(char *t, char kind, int n)
{
    s_cpy(t, kind == 'G' ? "Amiga Games" : "Amiga", 32);
    if (n > 1) {
        s_cat(t, " ", 32);
        s_utoa(t + s_len(t), n);
    }
}

static HWND new_group_of(char kind, int n)
{
    char t[32], f[24];
    group_title(t, kind, n);
    s_cpy(f, kind == 'G' ? "AMGAME" : "AMIGA", sizeof f);
    s_utoa(f + s_len(f), n);
    s_cat(f, ".GRP", sizeof f);
    return create_group_named(t, f);
}

/* reading the first makes the list, while all else waits; the second is what
   DK_SCAN left */
static const char s_all[] = "C:\\TEMP\\AMIGA$", s_done[] = "C:\\TEMP\\AMIGA.LST";

/* the list of programs, read. mem_free it */
static LPSTR read_list(LPCSTR name)
{
    OFSTRUCT of;
    LONG size, n = 0;
    LPSTR text = NULL;
    HFILE f = OpenFile(name, &of, OF_READ);
    if (f == HFILE_ERROR)
        return NULL;
    size = _llseek(f, 0, 2);
    _llseek(f, 0, 0);
    text = mem_alloc(size + 1);
    while (text && n < size) {
        int r = _lread(f, text + n, size - n > 16384 ? 16384 : (WORD)(size - n));
        if (r <= 0)
            break;
        n += r;
    }
    _lclose(f);
    if (text)
        text[n] = 0;
    return text;
}

static LPCSTR last_name(LPCSTR p)
{
    LPCSTR b = p;
    for (; *p; p++)
        if (*p == '\\' || *p == ':')
            b = p + 1;
    return b;
}

/* an Amiga program that is no longer at path: one of the same name
   elsewhere on the disks. @return whether there is, now its path */
BOOL amiga_find(LPCSTR path, LPSTR now, int size)
{
    HCURSOR old = SetCursor(LoadCursor(NULL, IDC_WAIT));
    LPSTR text = read_list(s_all), p = text;
    BOOL ok = FALSE;
    while (p && *p && !ok) {
        LPSTR s = NULL, e = p;
        for (; *e && *e != '\r' && *e != '\n'; e++)
            if (*e == '\t')
                s = e + 1;
        while (*e == '\r' || *e == '\n')
            *e++ = 0;
        if (s && !lstrcmpi(last_name(s), last_name(path))) {
            s_cpy(now, s, size);
            ok = TRUE;
        }
        p = e;
    }
    mem_free(text);
    SetCursor(old);
    return ok;
}

/* ---- the groups made, a program at a time from a timer, with the rest of
   Windows going on. WM_TIMER comes after all else that waits ---- */
HWND g_finding;                         /* the box that says how far it is */
#define ID_WHAT 101
#define ID_BAR  102
static struct {
    LPSTR text;
    LPSTR FAR *line;
    int lines, at, in, made, done;
    char kind;                          /* 0: still looking */
    HWND g;
} fd;

static void fd_say(void)
{
    char t[80];
    RECT r;
    if (!fd.kind)
        wsprintf(t, "Looking on your disks: %d found", fd.done);
    else
        wsprintf(t, "Adding: %d of %d", fd.done, fd.lines);
    SetDlgItemText(g_finding, ID_WHAT, t);
    GetWindowRect(GetDlgItem(g_finding, ID_BAR), &r);
    ScreenToClient(g_finding, (POINT FAR *)&r.left);
    ScreenToClient(g_finding, (POINT FAR *)&r.right);
    InvalidateRect(g_finding, &r, FALSE);
    UpdateWindow(g_finding);
}

static void fd_paint(HWND h)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    HBRUSH b = CreateSolidBrush(GetSysColor(COLOR_HIGHLIGHT)), old;
    RECT r;
    int w;
    GetWindowRect(GetDlgItem(h, ID_BAR), &r);
    ScreenToClient(h, (POINT FAR *)&r.left);
    ScreenToClient(h, (POINT FAR *)&r.right);
    FrameRect(dc, &r, GetStockObject(BLACK_BRUSH));
    InflateRect(&r, -1, -1);
    w = fd.kind && fd.lines ? (int)((long)(r.right - r.left) * fd.done / fd.lines) : 0;
    if (b) {
        old = SelectObject(dc, b);
        PatBlt(dc, r.left, r.top, w, r.bottom - r.top, PATCOPY);
        SelectObject(dc, old);
        DeleteObject(b);
    }
    PatBlt(dc, r.left + w, r.top, r.right - r.left - w, r.bottom - r.top, WHITENESS);
    EndPaint(h, &ps);
}

/* the list in the order of its names; the groups of before go */
static void fd_sort(LPCSTR name)
{
    LPSTR p;
    int i, j, k, n = 0;
    char t[32];
    HWND g;
    fd.text = read_list(name);
    fd.lines = fd.done = fd.at = fd.made = 0;
    if (fd.text) {
        for (p = fd.text; *p; p++)
            n += *p == '\n';
        fd.line = (LPSTR FAR *)mem_alloc((n + 1UL) * sizeof(LPSTR));
    }
    if (fd.line)
        for (p = fd.text; *p && fd.lines < n;) {
            LPSTR e = p;
            int lo = 0, hi = fd.lines;
            while (*e && *e != '\r')
                e++;
            if (*e)
                *e = 0, e += 2;
            while (lo < hi) {
                k = (lo + hi) / 2;
                if (lstrcmpi(fd.line[k] + 2, p + 2) > 0)
                    hi = k;
                else
                    lo = k + 1;
            }
            for (j = fd.lines++; j > lo; j--)
                fd.line[j] = fd.line[j - 1];
            fd.line[lo] = p;
            p = e;
        }
    for (i = 0; i < fd.lines; i++)      /* the names' ends */
        for (p = fd.line[i] + 2; *p; p++)
            if (*p == '\t') {
                *p = 0;
                break;
            }
    for (k = 0; k < 2; k++)
        for (i = 1; i < 12; i++) {
            group_title(t, k ? 'G' : 'T', i);
            if ((g = group_find(t)) != NULL)
                delete_group(g);
        }
    fd.g = NULL;
    fd.kind = 'G';
}

/* the four that are always there */
static void fd_ours(void)
{
    if ((fd.g = new_group_of('T', ++fd.made)) != NULL) {
        add(fd.g, "Amiga Shell", "AMISHELL.EXE", "PROGMAN.EXE", 1);
        add(fd.g, "Boot Setup", "C:\\ARRANQUE", "PROGMAN.EXE", 10);
        add(fd.g, "Restart Amiga", "RESTART.EXE", "PROGMAN.EXE", 38);
        add(fd.g, "Trash Can", "TRASH.EXE", "C:\\WINDOWS\\TRASHCAN.INF", 0);
    }
    fd.in = 4;
}

/* a program more. @return FALSE: there are none left */
static BOOL fd_add(void)
{
    LPSTR name, path;
    while (fd.at < fd.lines && fd.line[fd.at][0] != fd.kind)
        fd.at++;
    if (fd.at >= fd.lines) {
        if (fd.kind == 'T')
            return FALSE;
        fd.kind = 'T', fd.at = fd.made = 0;
        fd_ours();
        return TRUE;
    }
    if (fd.g && !IsWindow(fd.g))        /* deleted meanwhile: no more of these */
        fd.at = fd.lines;
    else {
        name = fd.line[fd.at++] + 2;
        path = name + s_len(name) + 1;
        fd.done++;
        if (!fd.g || fd.in == PER_GROUP)
            fd.g = new_group_of(fd.kind, ++fd.made), fd.in = 0;
        if (!fd.g)
            fd.at = fd.lines;
        else if (add(fd.g, name, path, path, 0))
            fd.in++;
    }
    return TRUE;
}

static void fd_end(void)
{
    HWND h = g_finding, a = GetActiveWindow();
    KillTimer(h, 1);
    k_sys()->disk(DK_SCAN, 0, 2, NULL);
    if (fd.kind != 'T' || !fd.made) {   /* stopped early: ours at least */
        fd.made = 0;
        group_title((char *)dm_buf, 'T', 1);
        if (!group_find((char *)dm_buf))
            fd_ours();
    }
    group_write_batch();
    ini_groups_changed();
    WritePrivateProfileString("Settings", "AmigaPrograms", "1", g_ini);
    mem_free((LPSTR)fd.line);
    mem_free(fd.text);
    fd.line = NULL, fd.text = NULL;
    g_finding = NULL;
    DestroyWindow(h);
    if (a == h)
        SetActiveWindow(g_frame);
}

BOOL CALLBACK FindingProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    static BOOL busy;
    (void)lp;
    switch (msg) {
    case WM_INITDIALOG:
        return FALSE;                   /* the focus stays where it is */
    case WM_PAINT:
        fd_paint(h);
        return TRUE;
    case WM_COMMAND:
        if (wp == IDCANCEL && !busy)
            fd_end();
        return TRUE;
    case WM_TIMER:
        if (busy)
            return TRUE;
        busy = TRUE;
        if (!fd.kind) {
            long n = k_sys()->disk(DK_SCAN, 0, 1, NULL);
            if (n > 0 && fd.done != (int)n - 1)
                fd.done = (int)n - 1, fd_say();
            if (n <= 0) {
                fd_sort(s_done);
                SetTimer(h, 1, 10, NULL);
            }
        } else if (!fd_add()) {
            busy = FALSE;
            fd_end();
            return TRUE;
        } else
            fd_say();
        busy = FALSE;
        return TRUE;
    }
    return FALSE;
}

void amiga_programs(HWND frame)
{
    HGLOBAL t;
    long e;
    if (g_finding) {
        SetActiveWindow(g_finding);
        return;
    }
    dm_begin("Find Amiga Programs", 150, 52);
    *(DWORD *)dm_buf &= ~WS_VISIBLE;
    dm_item(0x82, "", ID_WHAT, SS_LEFT, 6, 6, 138, 10);
    dm_item(0x82, "", ID_BAR, SS_LEFT, 6, 18, 138, 9);
    *(DWORD *)(dm_p - 7) &= ~WS_VISIBLE;        /* only its place */
    dm_item(0x80, "Stop", IDCANCEL, BS_PUSHBUTTON | WS_TABSTOP, 55, 33, 40, 14);
    t = GlobalAlloc(GMEM_MOVEABLE, sizeof dm_buf);
    if (!t)
        return;
    hmemcpy(GlobalLock(t), dm_buf, sizeof dm_buf);
    g_finding = CreateDialogIndirect(g_hinst, GlobalLock(t), frame, (DLGPROC)FindingProc);
    GlobalUnlock(t);
    GlobalUnlock(t);
    GlobalFree(t);
    if (!g_finding)
        return;
    fd.kind = 0, fd.done = fd.lines = fd.made = 0;
    fd.text = NULL, fd.line = NULL;
    e = k_sys()->disk(DK_SCAN, 0, 0, NULL);
    fd_say();
    {
        RECT r, d;                      /* at the bottom right of ours, and the focus not taken */
        GetWindowRect(frame, &r);
        GetWindowRect(g_finding, &d);
        SetWindowPos(g_finding, NULL, max(0, r.right - (d.right - d.left) - 8), max(0, r.bottom - (d.bottom - d.top) - 8),
                     0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    if (e < 0)
        fd_sort(s_all);
    SetTimer(g_finding, 1, e < 0 ? 10 : 200, NULL);
}

/* File > Amiga Icon Information: the selected item's program */
void cmd_amigaicon(HWND frame)
{
    HWND g = (HWND)(WORD)SendMessage(g_client, WM_MDIGETACTIVE, 0, 0);
    itemprops ip;
    char p[160];
    int n = 0;
    if (!g || IsIconic(g) || !group_selected_name(g) || !group_get_props(g, &ip)) {
        MessageBox(frame, "Choose a program first.", "Icon Information", MB_OK | MB_ICONINFORMATION);
        return;
    }
    if (ip.cmd) {
        LPSTR s = ip.cmd;
        char end = ' ';
        if (*s == '"')
            end = *s++;
        while (*s && *s != end && n < (int)sizeof p - 1)
            p[n++] = *s++;
    }
    p[n] = 0;
    itemprops_free(&ip);
    if (amiga_icon_info(frame, g_hinst, p))
        leftout_again();
}
