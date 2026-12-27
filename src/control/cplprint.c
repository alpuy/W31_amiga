/* cplprint.c - the Printers applet: which printer is used when a program
   does not ask (WIN.INI [windows] device=), and each one's own Setup */
#include "maincpl.h"
#include "dlgmem.h"
#include <drivinit.h>

#define ID_LIST  101
#define ID_NOW   102
#define ID_SETUP 103
#define ID_SET   104
#define ID_HELP  105

typedef int (WINAPI *DEVMODEFN)(HWND, HANDLE, LPSTR, LPSTR);
static BOOL running;

/* the chosen printer's three parts, in t */
static BOOL chosen(HWND dlg, LPSTR t, LPSTR *drv, LPSTR *port)
{
    char dev[80];
    int i = (int)SendDlgItemMessage(dlg, ID_LIST, LB_GETCURSEL, 0, 0), n;
    LPSTR p;
    if (i < 0)
        return FALSE;
    SendDlgItemMessage(dlg, ID_LIST, LB_GETTEXT, i, (LPARAM)(LPSTR)t);
    GetProfileString("devices", t, "", dev, sizeof dev);
    for (p = dev; *p && *p != ','; p++) ;
    if (!*p)
        return FALSE;
    *p++ = 0;
    n = lstrlen(t) + 1;
    *drv = t + n;
    lstrcpy(*drv, dev);
    *port = *drv + lstrlen(*drv) + 1;
    lstrcpy(*port, p);
    return TRUE;
}

static void show_now(HWND dlg)
{
    char v[160], t[200];
    LPSTR p;
    GetProfileString("windows", "device", "", v, sizeof v);
    for (p = v; *p && *p != ','; p++) ;
    *p = 0;
    wsprintf(t, "Default printer: %s", *v ? (LPSTR)v : (LPSTR)"(none)");
    SetDlgItemText(dlg, ID_NOW, t);
}

static void setup(HWND dlg)
{
    char t[200], lib[100];
    LPSTR drv, port;
    HINSTANCE h;
    DEVMODEFN f;
    if (!chosen(dlg, t, &drv, &port))
        return;
    wsprintf(lib, "%s.DRV", drv);
    h = LoadLibrary(lib);
    if ((UINT)h < 32) {
        MessageBox(dlg, "This printer's driver cannot be started.", "Printers", MB_OK | MB_ICONEXCLAMATION);
        return;
    }
    f = (DEVMODEFN)GetProcAddress(h, "DeviceMode");
    if (f)
        f(dlg, h, t, port);
    FreeLibrary(h);
}

static BOOL FAR PASCAL __loadds PrintersProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp)
{
    char t[600], v[200];
    LPSTR drv, port, p;
    switch (msg) {
    case WM_INITDIALOG:
        GetProfileString("devices", NULL, "", t, sizeof t);
        for (p = t; *p; p += lstrlen(p) + 1)
            SendDlgItemMessage(dlg, ID_LIST, LB_ADDSTRING, 0, (LPARAM)p);
        GetProfileString("windows", "device", "", v, sizeof v);
        for (p = v; *p && *p != ','; p++) ;
        *p = 0;
        if (SendDlgItemMessage(dlg, ID_LIST, LB_SELECTSTRING, -1, (LPARAM)(LPSTR)v) == LB_ERR)
            SendDlgItemMessage(dlg, ID_LIST, LB_SETCURSEL, 0, 0);
        show_now(dlg);
        return TRUE;
    case WM_COMMAND:
        switch (wp) {
        case ID_LIST:
            if (HIWORD(lp) != LBN_DBLCLK)
                return TRUE;            /* two clicks: as the button */
        case ID_SET:
            if (chosen(dlg, t, &drv, &port)) {
                wsprintf(v, "%s,%s,%s", (LPSTR)t, drv, port);
                if (!WriteProfileString("windows", "device", v))
                    MessageBox(dlg, "WIN.INI cannot be changed.\n\nMake sure the disk is not full or write-protected.",
                               "Printers", MB_OK | MB_ICONSTOP);
                SendMessage(HWND_BROADCAST, WM_WININICHANGE, 0, (LPARAM)(LPSTR)"windows");
                show_now(dlg);
            }
            return TRUE;
        case ID_SETUP:
            setup(dlg);
            return TRUE;
        case ID_HELP:
            WinHelp(dlg, "control.hlp", HELP_CONTEXT, HC_COLOR + 1);
            return TRUE;
        case IDOK:
        case IDCANCEL:
            EndDialog(dlg, IDOK);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

void printers_applet(HWND parent)
{
    HGLOBAL t;
    if (running)
        return;
    dm_begin("Printers", 216, 100);
    dm_item(0x82, "", ID_NOW, SS_LEFT | SS_NOPREFIX, 6, 6, 136, 10);
    DM_LABEL("Installed &Printers:", 6, 20, 100);
    dm_item(0x83, "", ID_LIST, WS_BORDER | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY, 6, 31, 130, 34);
    dm_item(0x82, "PDF Writer makes a .PDF file. Amiga Printer is the one of the Amiga's Printer preferences.",
            -1, SS_LEFT | SS_NOPREFIX, 6, 75, 204, 20);
    dm_item(0x80, "Close", IDOK, BS_DEFPUSHBUTTON | WS_TABSTOP, 146, 6, 64, 14);
    dm_item(0x80, "&Setup...", ID_SETUP, BS_PUSHBUTTON | WS_TABSTOP, 146, 23, 64, 14);
    dm_item(0x80, "S&et As Default", ID_SET, BS_PUSHBUTTON | WS_TABSTOP, 146, 40, 64, 14);
    dm_item(0x80, "&Help", ID_HELP, BS_PUSHBUTTON | WS_TABSTOP, 146, 57, 64, 14);
    t = GlobalAlloc(GMEM_MOVEABLE, sizeof dm_buf);
    if (!t)
        return;
    hmemcpy(GlobalLock(t), dm_buf, sizeof dm_buf);
    GlobalUnlock(t);
    running = TRUE;
    DialogBoxIndirect(g_hinst, t, parent, (DLGPROC)PrintersProc);
    running = FALSE;
    GlobalFree(t);
}
