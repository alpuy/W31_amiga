/* trash.c - the Trashcan: Workbench's own drawer in each hard disk's root
   ("SYS:Trashcan"), so that either empties the other's. Beside the files is
   an index with the places they came from, a line each: name in the
   Trashcan, tab, path. */
#include <windows.h>
#include "dosapi.h"
#include "dlgmem.h"
#include "trash.h"

#define PLEN 260
#define INDEX "w31trash.idx"
#define ICONFILE "C:\\WINDOWS\\TRASHCAN.INF"
#define RAMDRIVE 4                      /* E: is RAM: */
#define ID_LIST 101
#define ID_BACK 102
#define ID_DEL  103
#define ID_EMPTY 104
#define ID_NOTE 105

static BOOL there(LPCSTR p) { SYSFIND f; return k_sys()->stat(p, &f) != 0; }
static LPCSTR last(LPCSTR p)
{
    LPCSTR b = p;
    for (; *p; p++)
        if (*p == '\\' || *p == ':')
            b = p + 1;
    return b;
}
static BOOL join(LPSTR out, LPCSTR dir, LPCSTR name)
{
    int n = lstrlen(dir);
    if (n + lstrlen(name) + 2 > PLEN)
        return FALSE;
    if (out != dir)
        lstrcpy(out, dir);
    if (n && out[n - 1] != '\\')
        out[n++] = '\\';
    lstrcpy(out + n, name);
    return TRUE;
}

/* C: is a drawer: its Trashcan is its disk's, by the disk's name and size */
static int disk_of(int d)
{
    char a[40], b[40];
    DWORD ta, tb, f;
    int i;
    if (d != 2 || !k_sys()->volume(2, a, &ta, &f))
        return d;
    for (i = 3; i < 26; i++)
        if (i != RAMDRIVE && k_sys()->drivetype(i) == 3 && k_sys()->volume(i, b, &tb, &f) &&
            tb == ta && !lstrcmpi(a, b))
            return i;
    return d;
}

BOOL trash_for(LPCSTR path, LPSTR root)
{
    int d = (path[0] | 32) - 'a', n;
    if (d < 2 || d > 25 || d == RAMDRIVE || path[1] != ':' || k_sys()->drivetype(d) != 3)
        return FALSE;
    wsprintf(root, "%c:\\Trashcan", 'A' + disk_of(d));
    n = lstrlen(root);
    if (lstrlen(path) >= n) {           /* the Trashcan, or in it */
        char t[16];
        lstrcpyn(t, path, n + 1);
        if (!lstrcmpi(t, root) && (!path[n] || path[n] == '\\' || !lstrcmpi(path + n, ".info")))
            return FALSE;
    }
    return TRUE;
}

/* ---- the index ---- */

static HGLOBAL idx_read(LPCSTR root, LPSTR *text)
{
    char p[PLEN];
    HGLOBAL g = 0;
    long h, n = 0;
    *text = NULL;
    if (!join(p, root, INDEX) || (h = k_sys()->open(p, 0)) == -1)
        return 0;
    n = k_sys()->seek(h, 0, 2);
    if (n > 0 && (g = GlobalAlloc(GMEM_MOVEABLE, n + 1)) != 0) {
        *text = (LPSTR)GlobalLock(g);
        k_sys()->seek(h, 0, 0);
        n = k_sys()->read(h, *text, n);
        (*text)[n > 0 ? n : 0] = 0;
    }
    k_sys()->close(h);
    return g;
}
static void idx_free(HGLOBAL g)
{
    if (g) {
        GlobalUnlock(g);
        GlobalFree(g);
    }
}

/* the next line, its two halves ended by a 0; p after it */
static BOOL idx_line(LPSTR *p, LPSTR *name, LPSTR *from)
{
    while (**p) {
        LPSTR s = *p, t = NULL;
        for (; **p && **p != '\n'; (*p)++) {
            if (**p == '\t' && !t)
                **p = 0, t = *p + 1;
            if (**p == '\r')
                **p = 0;
        }
        if (**p)
            *(*p)++ = 0;
        if (t && *s) {
            *name = s, *from = t;
            return TRUE;
        }
    }
    return FALSE;
}

static BOOL idx_add(LPCSTR root, LPCSTR name, LPCSTR from)
{
    char p[PLEN], t[PLEN + 120];
    long h, n;
    BOOL ok;
    if (!join(p, root, INDEX))
        return FALSE;
    h = k_sys()->open(p, 2);
    if (h == -1)
        h = k_sys()->open(p, 3);
    if (h == -1)
        return FALSE;
    k_sys()->seek(h, 0, 2);
    lstrcpy(t, name), lstrcat(t, "\t"), lstrcat(t, from), lstrcat(t, "\r\n");
    n = lstrlen(t);
    ok = k_sys()->write(h, t, n) == n;
    k_sys()->close(h);
    return ok;
}

/* the lines of what is no longer there go */
static void idx_tidy(LPCSTR root)
{
    char p[PLEN], q[PLEN];
    LPSTR text, s, name, from;
    HGLOBAL g = idx_read(root, &text);
    if (!g)
        return;
    join(p, root, INDEX);
    k_sys()->unlink(p);
    for (s = text; idx_line(&s, &name, &from);)
        if (join(q, root, name) && there(q))
            idx_add(root, name, from);
    idx_free(g);
}

/* ---- in and out ---- */

static void with_info(LPSTR p) { if (lstrlen(p) + 6 <= PLEN) lstrcat(p, ".info"); }

/* the drawer, with Workbench's icon for it */
static BOOL make_can(LPCSTR root)
{
    char p[PLEN], b[512];
    long in, out, n;
    if (k_sys()->isdir(root))
        return TRUE;
    if (k_sys()->mkdir(root))
        return FALSE;
    lstrcpy(p, root);
    with_info(p);
    if (!there(p) && (in = k_sys()->open(ICONFILE, 0)) != -1) {
        if ((out = k_sys()->open(p, 3)) != -1) {
            while ((n = k_sys()->read(in, b, sizeof b)) > 0)
                k_sys()->write(out, b, n);
            k_sys()->close(out);
        }
        k_sys()->close(in);
    }
    return TRUE;
}

int trash_put(LPCSTR path, LPSTR to)
{
    static SYSFIND f;
    char root[PLEN], t[PLEN], from[PLEN], num[8];
    int i, n, most;
    long e;
    if (!trash_for(path, root) || !k_sys()->stat(path, &f) || !make_can(root))
        return 5;
    lstrcpyn(t, path, PLEN);
    with_info(t);
    /* a disk's names have 30 letters, an icon's 5 of them */
    most = there(t) ? 25 : 30;
    for (i = 1; i < 1000; i++) {
        char name[112];
        lstrcpyn(name, f.real, sizeof name);
        if (i > 1) {
            wsprintf(num, " %d", i);
            n = most - lstrlen(num);
            if (lstrlen(name) > n)
                name[n] = 0;
            lstrcat(name, num);
        }
        if (!join(to, root, name))
            return 3;
        lstrcpy(t, to);
        with_info(t);
        if (!there(to) && !there(t) && lstrcmpi(name, INDEX))
            break;
    }
    lstrcpyn(from, path, PLEN);
    from[last(from) - (LPCSTR)from] = 0;
    if (!join(from, from, f.real))
        lstrcpyn(from, path, PLEN);
    /* the place first: without it nothing goes */
    if (!idx_add(root, last(to), from))
        return 5;
    e = k_sys()->rename(path, to);
    if (e)
        idx_tidy(root);
    return (int)e;
}

static char wipe_at[PLEN];
static int kept;
static void wipe(void)
{
    SYSFIND f;
    int n = lstrlen(wipe_at);
    long h;
    if (!k_sys()->isdir(wipe_at)) {
        if (k_sys()->unlink(wipe_at))
            kept++;
        return;
    }
    h = k_sys()->findfirst(wipe_at, &f);
    while (h) {
        if (lstrcmp(f.real, ".") && lstrcmp(f.real, "..") && join(wipe_at, wipe_at, f.real)) {
            wipe();
            wipe_at[n] = 0;
        }
        if (!k_sys()->findnext(h, &f))
            break;
    }
    if (k_sys()->rmdir(wipe_at))
        kept++;
}

/* the directories a path goes through */
static void make_way(LPCSTR path)
{
    char p[PLEN];
    int i;
    lstrcpyn(p, path, PLEN);
    for (i = 3; p[i]; i++)
        if (p[i] == '\\') {
            p[i] = 0;
            if (!k_sys()->isdir(p))
                k_sys()->mkdir(p);
            p[i] = '\\';
        }
}

/* ---- the box ---- */

static BOOL changed;

static BOOL can_of(int d, LPSTR root)
{
    if (k_sys()->drivetype(d) != 3 || d == RAMDRIVE || (d == 2 && disk_of(2) != 2))
        return FALSE;
    wsprintf(root, "%c:\\Trashcan", 'A' + d);
    return k_sys()->isdir(root) != 0;
}

static void fill(HWND h)
{
    static SYSFIND f;
    HWND lb = GetDlgItem(h, ID_LIST);
    char root[16], t[PLEN + 120];
    int d, i, n;
    long k;
    SendMessage(lb, WM_SETREDRAW, FALSE, 0);
    SendMessage(lb, LB_RESETCONTENT, 0, 0);
    for (d = 2; d < 26; d++) {
        LPSTR text, s;
        HGLOBAL g;
        if (!can_of(d, root))
            continue;
        g = idx_read(root, &text);
        for (k = k_sys()->findfirst(root, &f); k;) {
            /* (a file's icon goes with it) */
            if (lstrcmp(f.real, ".") && lstrcmp(f.real, "..") && lstrcmpi(f.real, INDEX) && !(f.attr & 2)) {
                wsprintf(t, "%s\t%c:\\", (LPSTR)f.real, 'A' + d);
                n = lstrlen(f.real) + 1;
                if (g)
                    for (s = text; *s;) {       /* the last of its lines */
                        for (i = 0; s[i] && s[i] == t[i]; i++)
                            ;
                        if (i == n) {
                            int o = n;
                            for (i = n; s[i] && s[i] != '\r' && s[i] != '\n' && o < PLEN + 110;)
                                t[o++] = s[i++];
                            t[o] = 0;
                            if ((t[n] | 32) != 'c')     /* (letters may change) */
                                t[n] = 'A' + d;
                        }
                        while (*s && *s++ != '\n')
                            ;
                    }
                i = (int)SendMessage(lb, LB_ADDSTRING, 0, (LPARAM)(LPSTR)t);
                SendMessage(lb, LB_SETITEMDATA, i, d);
            }
            if (!k_sys()->findnext(k, &f))
                break;
        }
        idx_free(g);
    }
    SendMessage(lb, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(lb, NULL, TRUE);
    n = (int)SendMessage(lb, LB_GETCOUNT, 0, 0);
    if (n)
        SendMessage(lb, LB_SETSEL, TRUE, 0);
    EnableWindow(GetDlgItem(h, ID_BACK), n > 0);
    EnableWindow(GetDlgItem(h, ID_DEL), n > 0);
    EnableWindow(GetDlgItem(h, ID_EMPTY), n > 0);
    if (!n) {
        SetDlgItemText(h, ID_NOTE, "The Trash Can is empty.");
        SetFocus(GetDlgItem(h, IDCANCEL));
    } else {
        wsprintf(t, n == 1 ? "%d item. Files deleted from floppies and the RAM disk do not come here."
                           : "%d items. Files deleted from floppies and the RAM disk do not come here.", n);
        SetDlgItemText(h, ID_NOTE, t);
    }
}

static void work(HWND h, int what)
{
    HWND lb = GetDlgItem(h, ID_LIST);
    char t[PLEN + 120], p[PLEN], q[PLEN], root[16];
    int i, n = (int)SendMessage(lb, LB_GETCOUNT, 0, 0), sel = (int)SendMessage(lb, LB_GETSELCOUNT, 0, 0), d;
    HCURSOR oc;
    if (what == ID_EMPTY)
        sel = n;
    if (!sel)
        return;
    if (what != ID_BACK) {
        wsprintf(t, sel == 1 ? "Delete %d item for good? It cannot be restored afterwards."
                             : "Delete %d items for good? They cannot be restored afterwards.", sel);
        if (MessageBox(h, t, "Trash Can", MB_YESNO | MB_ICONEXCLAMATION | MB_DEFBUTTON2) != IDYES)
            return;
    }
    kept = 0;
    oc = SetCursor(LoadCursor(NULL, IDC_WAIT));
    for (i = 0; i < n; i++) {
        LPSTR from;
        if (what != ID_EMPTY && SendMessage(lb, LB_GETSEL, i, 0) <= 0)
            continue;
        SendMessage(lb, LB_GETTEXT, i, (LPARAM)(LPSTR)t);
        d = (int)SendMessage(lb, LB_GETITEMDATA, i, 0);
        for (from = t; *from && *from != '\t'; from++)
            ;
        if (*from)
            *from++ = 0;
        wsprintf(root, "%c:\\Trashcan", 'A' + d);
        if (!join(p, root, t) || !there(p))     /* (an icon goes with its file) */
            continue;
        changed = TRUE;
        if (what == ID_BACK) {
            if (!from[3] && !join(from, from, t))       /* place unknown: the disk's root */
                continue;
            if (there(from)) {
                wsprintf(q, "\"%s\" cannot be restored: there is another one at its place.", (LPSTR)last(from));
                MessageBox(h, q, "Trash Can", MB_OK | MB_ICONEXCLAMATION);
                continue;
            }
            make_way(from);
            if (k_sys()->rename(p, from)) {
                wsprintf(q, "\"%s\" cannot be restored to its place.", (LPSTR)last(from));
                MessageBox(h, q, "Trash Can", MB_OK | MB_ICONSTOP);
                continue;
            }
            with_info(p);
            lstrcpyn(q, from, PLEN);
            with_info(q);
            if (there(p) && !there(q))
                k_sys()->rename(p, q);
        } else {
            lstrcpy(wipe_at, p);
            wipe();
            if (!there(p)) {
                with_info(p);
                k_sys()->unlink(p);
            }
        }
    }
    for (d = 2; d < 26; d++)
        if (can_of(d, root))
            idx_tidy(root);
    SetCursor(oc);
    fill(h);
    if (kept) {
        wsprintf(t, "Protected files are still in the Trash Can. To delete them, clear Read Only in "
                    "File Manager's Properties.");
        MessageBox(h, t, "Trash Can", MB_OK | MB_ICONINFORMATION);
    }
}

BOOL CALLBACK TrashProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_INITDIALOG) {
        int tab = 92;
        SendDlgItemMessage(h, ID_LIST, LB_SETTABSTOPS, 1, (LPARAM)(LPINT)&tab);
        fill(h);
        return FALSE;
    }
    if (msg != WM_COMMAND)
        return FALSE;
    switch (wp) {
    case ID_LIST:
        if (HIWORD(lp) != LBN_DBLCLK)
            return TRUE;
        wp = ID_BACK;
        /* fall through */
    case ID_BACK:
    case ID_DEL:
    case ID_EMPTY:
        work(h, (int)wp);
        return TRUE;
    case IDOK:
    case IDCANCEL:
        EndDialog(h, 0);
        return TRUE;
    }
    return FALSE;
}

BOOL trash_box(HWND owner, HINSTANCE inst)
{
    HGLOBAL t;
    changed = FALSE;
    dm_begin("Trash Can", 290, 140);
    DM_LABEL("&Name", 6, 5, 80);
    DM_LABEL("Deleted from", 99, 5, 80);
    dm_item(0x83, "", ID_LIST, WS_BORDER | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_SORT | LBS_USETABSTOPS |
            LBS_EXTENDEDSEL | LBS_NOINTEGRALHEIGHT, 6, 16, 228, 104);
    dm_item(0x82, "", ID_NOTE, SS_LEFT, 6, 126, 278, 10);
    dm_item(0x80, "&Restore", ID_BACK, BS_DEFPUSHBUTTON | WS_TABSTOP, 240, 16, 44, 14);
    dm_item(0x80, "&Delete", ID_DEL, BS_PUSHBUTTON | WS_TABSTOP, 240, 33, 44, 14);
    dm_item(0x80, "&Empty", ID_EMPTY, BS_PUSHBUTTON | WS_TABSTOP, 240, 50, 44, 14);
    dm_item(0x80, "Close", IDCANCEL, BS_PUSHBUTTON | WS_TABSTOP, 240, 74, 44, 14);
    t = GlobalAlloc(GMEM_MOVEABLE, sizeof dm_buf);
    if (t) {
        hmemcpy(GlobalLock(t), dm_buf, sizeof dm_buf);
        GlobalUnlock(t);
        DialogBoxIndirect(inst, t, owner, (DLGPROC)TrashProc);
        GlobalFree(t);
    }
    return changed;
}
