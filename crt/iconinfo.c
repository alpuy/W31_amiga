/* iconinfo.c - the settings of a Workbench icon: File Manager's and Program
   Manager's File > Amiga Icon Information. Tool types, default tool, stack
   and comment, as Workbench's own Information box has them. */
#include <windows.h>
#include "dosapi.h"
#include "dlgmem.h"

#define ID_STACK 101
#define ID_TOOL  102
#define ID_NOTE  103
#define ID_TYPES 104

static SYSICON *ii;
static LPCSTR ii_path;

static LPSTR to_crlf(LPSTR o, const char *s)
{
    for (; *s; s++) {
        if (*s == '\n')
            *o++ = '\r';
        *o++ = *s;
    }
    *o = 0;
    return o;
}

BOOL CALLBACK IconInfoProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    (void)lp;
    if (msg == WM_INITDIALOG) {
        HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, 2 * sizeof ii->types);
        char t[16];
        BOOL tool = ii->type == 3 || ii->type == 4;
        wsprintf(t, "%ld", ii->stack);
        SetDlgItemText(h, ID_STACK, t);
        SetDlgItemText(h, ID_TOOL, ii->tool);
        SetDlgItemText(h, ID_NOTE, ii->comment);
        SendDlgItemMessage(h, ID_STACK, EM_LIMITTEXT, 7, 0);
        SendDlgItemMessage(h, ID_TOOL, EM_LIMITTEXT, 254, 0);
        SendDlgItemMessage(h, ID_NOTE, EM_LIMITTEXT, 78, 0);
        SendDlgItemMessage(h, ID_TYPES, EM_LIMITTEXT, sizeof ii->types - 2, 0);
        EnableWindow(GetDlgItem(h, ID_STACK), tool);
        EnableWindow(GetDlgItem(h, ID_TOOL), ii->type == 4 || ii->type == 1);
        if (g) {
            LPSTR p = (LPSTR)GlobalLock(g);
            to_crlf(p, ii->types);
            SetDlgItemText(h, ID_TYPES, p);
            GlobalUnlock(g);
            GlobalFree(g);
        }
        return TRUE;
    }
    if (msg != WM_COMMAND)
        return FALSE;
    if (wp == IDCANCEL) {
        EndDialog(h, 0);
        return TRUE;
    }
    if (wp == IDOK) {
        char t[16], *s, *o;
        long v = 0;
        BOOL blank = TRUE;
        GetDlgItemText(h, ID_STACK, t, sizeof t);
        for (s = t; *s >= '0' && *s <= '9'; s++)
            v = v * 10 + *s - '0';
        if (*s || (v && v < 1024)) {
            MessageBox(h, "The stack must be a number of bytes, at least 1024.", "Icon Information",
                       MB_OK | MB_ICONEXCLAMATION);
            SetFocus(GetDlgItem(h, ID_STACK));
            return TRUE;
        }
        ii->stack = v;
        GetDlgItemText(h, ID_TOOL, ii->tool, sizeof ii->tool);
        GetDlgItemText(h, ID_NOTE, ii->comment, sizeof ii->comment);
        GetDlgItemText(h, ID_TYPES, ii->types, sizeof ii->types);
        /* a line each, the empty ones left out */
        for (s = o = ii->types; *s; s++) {
            if (*s == '\r')
                continue;
            if (*s == '\n') {
                if (!blank)
                    *o++ = '\n';
                blank = TRUE;
            } else if ((BYTE)*s >= ' ')
                *o++ = *s, blank = FALSE;
        }
        *o = 0;
        if (k_sys()->icon(1, ii_path, ii)) {
            MessageBox(h, "The icon cannot be saved.\n\nMake sure the disk is not full or write-protected.",
                       "Icon Information", MB_OK | MB_ICONSTOP);
            return TRUE;
        }
        EndDialog(h, 1);
        return TRUE;
    }
    return FALSE;
}

/* path: a DOS path, of the icon or of what it is of */
void amiga_icon_info(HWND owner, HINSTANCE inst, LPCSTR path)
{
    static const char *const kind[] = { "Disk", "Drawer", "Tool", "Project", "Trashcan", "Device", "Kickstart", "Application" };
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, sizeof(SYSICON)), t;
    char title[120], n[40];
    LPCSTR b = path, p;
    long e;
    if (!g)
        return;
    ii = (SYSICON *)GlobalLock(g);
    ii_path = path;
    e = k_sys()->icon(0, path, ii);
    if (e) {
        MessageBox(owner, e == 2 ? "This item has no Amiga icon." : "This icon has too many tool types to be edited here.",
                   "Icon Information", MB_OK | MB_ICONINFORMATION);
    } else {
        for (p = path; *p; p++)
            if ((*p == '\\' || *p == ':') && p[1])
                b = p + 1;
        lstrcpyn(n, b, sizeof n);
        wsprintf(title, "Icon Information - %s (%s)", (LPSTR)n, (LPSTR)(ii->type >= 1 && ii->type <= 8 ? kind[ii->type - 1] : "?"));
        dm_begin(title, 236, 146);
        DM_LABEL("&Stack:", 6, 8, 50);
        DM_EDIT(ID_STACK, 58, 6, 44);
        DM_LABEL("&Default Tool:", 6, 24, 50);
        DM_EDIT(ID_TOOL, 58, 22, 126);
        DM_LABEL("Co&mment:", 6, 40, 50);
        DM_EDIT(ID_NOTE, 58, 38, 126);
        DM_LABEL("&Tool Types:", 6, 56, 50);
        dm_item(0x81, "", ID_TYPES, WS_BORDER | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL |
                ES_AUTOHSCROLL | 0x1000L, 6, 67, 224, 73);      /* ES_WANTRETURN */
        dm_item(0x80, "OK", IDOK, BS_DEFPUSHBUTTON | WS_TABSTOP, 190, 6, 40, 14);
        dm_item(0x80, "Cancel", IDCANCEL, BS_PUSHBUTTON | WS_TABSTOP, 190, 23, 40, 14);
        t = GlobalAlloc(GMEM_MOVEABLE, sizeof dm_buf);
        if (t) {
            hmemcpy(GlobalLock(t), dm_buf, sizeof dm_buf);
            GlobalUnlock(t);
            DialogBoxIndirect(inst, t, owner, (DLGPROC)IconInfoProc);
            GlobalFree(t);
        }
    }
    GlobalUnlock(g);
    GlobalFree(g);
}
