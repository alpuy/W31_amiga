/* cplscreen.c - the Screen applet: the Amiga's screen mode for Windows.
   SYSTEM.INI [Amiga] DisplayID= and Lines= (kernel/amiga.c, a_screen). The
   modes offered are the ones this Amiga has now; Test shows one; the new
   one is used when Windows starts again, which the applet offers. */
#include "maincpl.h"
#include "dosapi.h"
#include "dlgmem.h"
#include <shellapi.h>

#define ID_LIST 101
#define ID_NOTE 102
#define ID_TEST 103
#define ID_MIX  104

static const struct { DWORD id; int lines; LPCSTR name, note; } mode[] = {
    { 0, 0, "Interlaced", "For any TV or 15 kHz monitor. It flickers a little." },
    { 0x8000UL, 0, "240p", "15 kHz, no flicker. Letters and icons at half the height, so that the desktop fits." },
    { 0x8000UL, 480, "240p, large desktop", "15 kHz, no flicker. The desktop scrolls as you move the pointer up or down." },
    { 0x29004UL, 0, "PAL interlaced", "PAL (50 Hz) whatever the Amiga starts in." },
    { 0x29000UL, 0, "PAL 240p", "PAL (50 Hz) whatever the Amiga starts in. No flicker, half-height letters." },
    { 0x19004UL, 0, "NTSC interlaced", "NTSC (60 Hz) whatever the Amiga starts in." },
    { 0x19000UL, 0, "NTSC 240p", "NTSC (60 Hz) whatever the Amiga starts in. No flicker, half-height letters." },
    { 0x39024UL, 0, "Multiscan Productivity", "31 kHz, for a VGA monitor. No flicker." },
    { 0xA9004UL, 0, "DblPAL", "27 kHz: only for multisync monitors. No flicker." },
    { 0x99004UL, 0, "DblNTSC", "27 kHz: only for multisync monitors. No flicker. The desktop scrolls." },
};
#define NMODES (sizeof mode / sizeof mode[0])
static const char s_ini[] = "SYSTEM.INI", s_amiga[] = "Amiga", s_title[] = "Screen";
static DWORD id0;                       /* as SYSTEM.INI has it */
static int lines0, mix0;
static BOOL running;

static DWORD hex(LPCSTR p)
{
    DWORD v = 0;
    for (; *p > ' '; p++) {
        int c = *p | 32;
        if (c == 'x')
            v = 0;
        else if (c >= '0' && c <= '9')
            v = v * 16 + c - '0';
        else if (c >= 'a' && c <= 'f')
            v = v * 16 + c - 'a' + 10;
    }
    return v;
}

/* the mode chosen; FALSE: none, or the one SYSTEM.INI has that is not here */
static BOOL chosen(HWND dlg, DWORD *id, int *lines)
{
    int i = (int)SendDlgItemMessage(dlg, ID_LIST, LB_GETCURSEL, 0, 0), k;
    k = i < 0 ? -1 : (int)SendDlgItemMessage(dlg, ID_LIST, LB_GETITEMDATA, i, 0);
    if (k < 0) {
        *id = id0, *lines = lines0;
        return FALSE;
    }
    *id = mode[k].id, *lines = mode[k].lines;
    return TRUE;
}

static void note(HWND dlg)
{
    DWORD id;
    int lines, i = (int)SendDlgItemMessage(dlg, ID_LIST, LB_GETCURSEL, 0, 0);
    if (i < 0)
        return;
    i = (int)SendDlgItemMessage(dlg, ID_LIST, LB_GETITEMDATA, i, 0);
    chosen(dlg, &id, &lines);
    EnableWindow(GetDlgItem(dlg, ID_MIX), k_sys()->setting(ST_MIX, id, -1) != 0);
    SetDlgItemText(dlg, ID_NOTE, i < 0 ? (LPCSTR)"The mode SYSTEM.INI has now." : mode[i].note);
}

static void fill_list(HWND dlg)
{
    char t[80];
    int i, k, at = -1;
    for (i = 0; i < (int)NMODES; i++) {
        BOOL now = mode[i].id == id0 && mode[i].lines == lines0;
        if (!k_sys()->setting(ST_MODE, mode[i].id, 0) && !now)
            continue;
        wsprintf(t, "%s, 640 x %d", mode[i].name, (int)k_sys()->setting(ST_LINES, mode[i].id, mode[i].lines));
        k = (int)SendDlgItemMessage(dlg, ID_LIST, LB_ADDSTRING, 0, (LPARAM)(LPSTR)t);
        SendDlgItemMessage(dlg, ID_LIST, LB_SETITEMDATA, k, i);
        if (now)
            at = k;
    }
    if (at < 0) {                       /* one of the user's own */
        wsprintf(t, "DisplayID 0x%08lX, 640 x %d", id0, (int)k_sys()->setting(ST_LINES, id0, lines0));
        at = (int)SendDlgItemMessage(dlg, ID_LIST, LB_ADDSTRING, 0, (LPARAM)(LPSTR)t);
        SendDlgItemMessage(dlg, ID_LIST, LB_SETITEMDATA, at, -1L);
    }
    SendDlgItemMessage(dlg, ID_LIST, LB_SETCURSEL, at, 0);
    note(dlg);
}

static BOOL save(HWND dlg, DWORD id, int lines)
{
    char t[16];
    BOOL ok;
    wsprintf(t, "0x%08lX", id);
    ok = WritePrivateProfileString(s_amiga, "DisplayID", id ? (LPCSTR)t : NULL, s_ini);
    wsprintf(t, "%d", lines);
    ok &= WritePrivateProfileString(s_amiga, "Lines", lines ? (LPCSTR)t : NULL, s_ini);
    WritePrivateProfileString(NULL, NULL, NULL, s_ini);
    if (!ok)
        MessageBox(dlg, "SYSTEM.INI cannot be changed.\n\nMake sure the disk is not full or write-protected.",
                   s_title, MB_OK | MB_ICONSTOP);
    return ok;
}

static void restart(HWND dlg)
{
    static SYSWIN w;
    if (MessageBox(dlg, "The new screen mode is used when Windows starts again.\n\n"
                   "If you then see no picture, start Windows with the right mouse button held down: it uses the interlaced mode.\n\n"
                   "Restart Windows now?", s_title, MB_YESNO | MB_ICONQUESTION) != IDYES)
        return;
    if (k_sys()->apps(AP_WINS, 1, &w, 0) > 0) {
        MessageBox(dlg, "Amiga programs are still open. Close them, then leave Windows and start it again.",
                   s_title, MB_OK | MB_ICONEXCLAMATION);
        return;
    }
    ExitWindows(EXIT_RESTART, 0);       /* returns if a program refuses */
}

BOOL FAR PASCAL __loadds ScreenProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp)
{
    DWORD id;
    int lines;
    switch (msg) {
    case WM_INITDIALOG:
        CheckDlgButton(dlg, ID_MIX, mix0);
        fill_list(dlg);
        return TRUE;
    case WM_COMMAND:
        switch (wp) {
        case ID_LIST:
            if (HIWORD(lp) == LBN_SELCHANGE)
                note(dlg);
            return TRUE;
        case ID_TEST:
            chosen(dlg, &id, &lines);
            if (k_sys()->setting(ST_TEST, id, lines))
                MessageBox(dlg, "This mode cannot be shown now.", s_title, MB_OK | MB_ICONEXCLAMATION);
            return TRUE;
        case IDOK:
            chosen(dlg, &id, &lines);
            if (IsDlgButtonChecked(dlg, ID_MIX) != mix0) {      /* at once */
                mix0 = !mix0;
                WritePrivateProfileString(s_amiga, "Deflicker", mix0 ? (LPCSTR)"1" : NULL, s_ini);
                WritePrivateProfileString(NULL, NULL, NULL, s_ini);
                k_sys()->setting(ST_MIX, id0, mix0);
            }
            if (id == id0 && lines == lines0)
                EndDialog(dlg, IDCANCEL);
            else if (save(dlg, id, lines)) {
                id0 = id, lines0 = lines;
                restart(dlg);
                EndDialog(dlg, IDOK);
            }
            return TRUE;
        case IDCANCEL:
            EndDialog(dlg, IDCANCEL);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

void screen_applet(HWND parent)
{
    HGLOBAL t;
    char v[24];
    if (running)
        return;
    GetPrivateProfileString(s_amiga, "DisplayID", "", v, sizeof v, s_ini);
    id0 = hex(v);
    lines0 = GetPrivateProfileInt(s_amiga, "Lines", 0, s_ini);
    mix0 = GetPrivateProfileInt(s_amiga, "Deflicker", 0, s_ini) != 0;
    dm_begin(s_title, 232, 142);
    DM_LABEL("Screen &Mode:", 6, 6, 80);
    dm_item(0x83, "", ID_LIST, WS_BORDER | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY, 6, 17, 168, 58);
    dm_item(0x82, "", ID_NOTE, SS_LEFT | SS_NOPREFIX, 6, 78, 168, 18);
    dm_item(0x80, "&Reduce flicker (AGA; mixes each line with the next)", ID_MIX, BS_AUTOCHECKBOX | WS_TABSTOP, 6, 98, 220, 12);
    dm_item(0x82, "Test shows the mode for 8 seconds. More modes are listed when their monitor files are in DEVS:Monitors.",
            -1, SS_LEFT | SS_NOPREFIX, 6, 116, 220, 18);
    dm_item(0x80, "OK", IDOK, BS_DEFPUSHBUTTON | WS_TABSTOP, 184, 6, 42, 14);
    dm_item(0x80, "Cancel", IDCANCEL, BS_PUSHBUTTON | WS_TABSTOP, 184, 23, 42, 14);
    dm_item(0x80, "&Test", ID_TEST, BS_PUSHBUTTON | WS_TABSTOP, 184, 44, 42, 14);
    t = GlobalAlloc(GMEM_MOVEABLE, sizeof dm_buf);
    if (!t)
        return;
    hmemcpy(GlobalLock(t), dm_buf, sizeof dm_buf);
    GlobalUnlock(t);
    running = TRUE;
    DialogBoxIndirect(g_hinst, t, parent, (DLGPROC)ScreenProc);
    running = FALSE;
    GlobalFree(t);
}

/* what Control Panel shows (cplmain.c) */
void screen_inquire(LPNEWCPLINFO p)
{
    p->hIcon = ExtractIcon(g_hinst, "SCREEN.ICO", 0);
    if ((UINT)p->hIcon <= 1)
        p->hIcon = LoadIcon(g_hinst, MAKEINTRESOURCE(IDI_DESKTOP));
    lstrcpy(p->szName, "Sc&reen");
    lstrcpy(p->szInfo, "Changes the Amiga's screen mode");
}
