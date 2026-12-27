/* setup.c - the printer drivers' settings: a DEVMODE (paper, orientation,
   copies) kept in WIN.INI's [<device>,<port>], and the entries that read
   and change it: ExtDeviceMode, DeviceMode (the Setup box) and
   DeviceCapabilities. PDFWRITE's; AMIGAPRN's with AMIPRN defined. After
   w16's drivers/pscript/devmode.c. */
#include <windows.h>
#include <drivinit.h>
/* (SDK; drivinit.h has only the entries') */
#define DM_ORIENTATION 0x0001L
#define DM_PAPERSIZE 0x0002L
#define DM_COPIES 0x0100L
#define DMORIENT_PORTRAIT 1
#define DMORIENT_LANDSCAPE 2
#define DMPAPER_LETTER 1
#define DMPAPER_LEGAL 5
#define DMPAPER_EXECUTIVE 7
#define DMPAPER_A4 9
#define DMPAPER_A5 11
#define DMPAPER_B5 13
#ifndef DC_FIELDS
#define DC_FIELDS 1
#define DC_PAPERS 2
#define DC_PAPERSIZE 3
#define DC_MINEXTENT 4
#define DC_MAXEXTENT 5
#define DC_BINS 6
#define DC_DUPLEX 7
#define DC_SIZE 8
#define DC_EXTRA 9
#define DC_VERSION 10
#define DC_DRIVER 11
#define DC_BINNAMES 12
#define DC_ENUMRESOLUTIONS 13
#define DC_FILEDEPENDENCIES 14
#define DC_COPIES 18
#endif
#include <commdlg.h>
#include <shellapi.h>
#include "dosapi.h"
#include "sysif.h"
#include "dlgmem.h"

#define NPAPERS 6
typedef struct {
    short id;
    const char *name;
    short w, h;                         /* points */
} PAPER;
const PAPER papers[NPAPERS] = {
    { DMPAPER_A4, "A4", 595, 842 }, { DMPAPER_A5, "A5", 420, 595 }, { DMPAPER_B5, "B5", 516, 729 },
    { DMPAPER_LETTER, "Letter", 612, 792 }, { DMPAPER_LEGAL, "Legal", 612, 1008 },
    { DMPAPER_EXECUTIVE, "Executive", 522, 756 } };
#ifdef AMIPRN
#define DEVICE "Amiga Printer"
void prn_res(LPINT x, LPINT y);
#else
#define DEVICE "PDF Writer"
#endif

const PAPER *paper_of(short id)
{
    int i;
    for (i = 0; i < NPAPERS; i++)
        if (papers[i].id == id)
            return &papers[i];
    return &papers[0];
}

static void section(char *sec, LPCSTR device, LPCSTR port)
{
    int n;
    lstrcpyn(sec, device && *device ? device : DEVICE, 40);
    lstrcat(sec, ",");
    n = lstrlen(sec);
    lstrcpyn(sec + n, port ? port : "", 60 - n);
    if (lstrlen(sec) > n && sec[lstrlen(sec) - 1] == ':')
        sec[lstrlen(sec) - 1] = 0;
}

/* the settings of in; what it leaves out from WIN.INI */
void dm_take(DEVMODE *dm, LPCSTR device, LPCSTR port, const DEVMODE *in)
{
    char sec[64];
    memset(dm, 0, sizeof *dm);
    lstrcpyn(dm->dmDeviceName, device ? device : DEVICE, sizeof dm->dmDeviceName);
    section(sec, device, port);
    dm->dmSpecVersion = 0x030A;
    dm->dmDriverVersion = 0x0100;
    dm->dmSize = sizeof *dm;
    dm->dmFields = DM_ORIENTATION | DM_PAPERSIZE | DM_COPIES;
    dm->dmPaperSize = paper_of(GetProfileInt(sec, "paper", DMPAPER_A4))->id;
    dm->dmOrientation = GetProfileInt(sec, "orient", DMORIENT_PORTRAIT);
    dm->dmCopies = GetProfileInt(sec, "copies", 1);
    dm->dmScale = 100;
    dm->dmColor = 2;
    dm->dmDuplex = 1;
    dm->dmPrintQuality = 300;
    if (in && in->dmSpecVersion >= 0x0300) {
        if (in->dmFields & DM_ORIENTATION)
            dm->dmOrientation = in->dmOrientation;
        if (in->dmFields & DM_PAPERSIZE)
            dm->dmPaperSize = paper_of(in->dmPaperSize)->id;
        if (in->dmFields & DM_COPIES)
            dm->dmCopies = in->dmCopies;
    }
    if (dm->dmOrientation != DMORIENT_LANDSCAPE)
        dm->dmOrientation = DMORIENT_PORTRAIT;
    if (dm->dmCopies < 1 || dm->dmCopies > 99)
        dm->dmCopies = 1;
}

static void write_int(LPCSTR sec, LPCSTR key, int v)
{
    char t[8];
    wsprintf(t, "%d", v);
    WriteProfileString(sec, key, t);
}

/* ---- the Setup box ---- */

#define ID_PAPER    100
#define ID_PORTRAIT 101
#define ID_LAND     102
#define ID_COPIES   103
#define ID_VIEW     104

static DEVMODE *dlg_dm;

BOOL CALLBACK SetupProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    int i;
    if (m == WM_INITDIALOG) {
        for (i = 0; i < NPAPERS; i++) {
            SendDlgItemMessage(h, ID_PAPER, CB_ADDSTRING, 0, (LPARAM)(LPCSTR)papers[i].name);
            if (papers[i].id == dlg_dm->dmPaperSize)
                SendDlgItemMessage(h, ID_PAPER, CB_SETCURSEL, i, 0);
        }
        CheckRadioButton(h, ID_PORTRAIT, ID_LAND, dlg_dm->dmOrientation == DMORIENT_LANDSCAPE ? ID_LAND : ID_PORTRAIT);
        SetDlgItemInt(h, ID_COPIES, dlg_dm->dmCopies, FALSE);
#ifndef AMIPRN
        CheckDlgButton(h, ID_VIEW, GetProfileInt(DEVICE, "view", 1) != 0);
#endif
        return TRUE;
    }
    if (m == WM_COMMAND && w == IDOK) {
        BOOL ok;
        int n = GetDlgItemInt(h, ID_COPIES, &ok, FALSE);
        if (!ok || n < 1 || n > 99) {
            MessageBox(h, "Type a number of copies from 1 to 99.", DEVICE, MB_OK | MB_ICONEXCLAMATION);
            SetFocus(GetDlgItem(h, ID_COPIES));
            SendDlgItemMessage(h, ID_COPIES, EM_SETSEL, 0, 0x7FFF);
            return TRUE;
        }
        i = (int)SendDlgItemMessage(h, ID_PAPER, CB_GETCURSEL, 0, 0);
        if (i >= 0 && i < NPAPERS)
            dlg_dm->dmPaperSize = papers[i].id;
        dlg_dm->dmOrientation = IsDlgButtonChecked(h, ID_LAND) ? DMORIENT_LANDSCAPE : DMORIENT_PORTRAIT;
        dlg_dm->dmCopies = n;
#ifndef AMIPRN
        write_int(DEVICE, "view", IsDlgButtonChecked(h, ID_VIEW));
#endif
        EndDialog(h, IDOK);
        return TRUE;
    }
    if (m == WM_COMMAND && w == IDCANCEL) {
        EndDialog(h, IDCANCEL);
        return TRUE;
    }
    return FALSE;
}

static int setup_box(HWND owner, DEVMODE *dm)
{
    HGLOBAL g;
    int r;
    dm_begin(DEVICE " Setup", 206, 104);
    DM_LABEL("&Paper:", 8, 9, 34);
    dm_item(0x85, "", ID_PAPER, CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 44, 7, 96, 70);
    dm_item(0x80, "Orientation", -1, BS_GROUPBOX, 8, 24, 132, 38);
    dm_item(0x80, "P&ortrait", ID_PORTRAIT, BS_AUTORADIOBUTTON | WS_TABSTOP | WS_GROUP, 16, 35, 70, 10);
    dm_item(0x80, "&Landscape", ID_LAND, BS_AUTORADIOBUTTON, 16, 48, 70, 10);
    dm_item(0x82, "&Copies:", -1, SS_LEFT | WS_GROUP, 8, 71, 34, 10);
    dm_item(0x81, "", ID_COPIES, WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, 44, 69, 28, 12);
#ifdef AMIPRN
    dm_item(0x82, "The model is chosen in the Amiga's Printer preferences.", -1, SS_LEFT, 8, 88, 190, 10);
#else
    dm_item(0x80, "&Show the file when it is ready", ID_VIEW, BS_AUTOCHECKBOX | WS_TABSTOP, 8, 88, 132, 10);
#endif
    dm_item(0x80, "OK", IDOK, BS_DEFPUSHBUTTON | WS_TABSTOP | WS_GROUP, 152, 7, 46, 14);
    dm_item(0x80, "Cancel", IDCANCEL, BS_PUSHBUTTON | WS_TABSTOP, 152, 25, 46, 14);
    g = GlobalAlloc(GMEM_MOVEABLE, sizeof dm_buf);
    if (!g)
        return IDCANCEL;
    hmemcpy(GlobalLock(g), dm_buf, sizeof dm_buf);
    GlobalUnlock(g);
    dlg_dm = dm;
    r = DialogBoxIndirectParam(GetModuleHandle("USER"), g, owner, (DLGPROC)SetupProc, 0);
    GlobalFree(g);
    return r == IDOK ? IDOK : IDCANCEL;
}

/* ---- the entries ---- */

int WINAPI ExtDeviceMode(HWND owner, HANDLE hdrv, LPDEVMODE out, LPSTR device, LPSTR port, LPDEVMODE in,
                         LPSTR profile, WORD mode)
{
    DEVMODE dm;
    int r = IDOK;
    if (!mode)
        return sizeof(DEVMODE);
    dm_take(&dm, device, port, mode & DM_MODIFY ? in : NULL);
    if (mode & DM_PROMPT)
        r = setup_box(owner, &dm);
    if (r == IDOK && (mode & DM_UPDATE)) {
        char sec[64];
        section(sec, device, port);
        write_int(sec, "paper", dm.dmPaperSize);
        write_int(sec, "orient", dm.dmOrientation);
        write_int(sec, "copies", dm.dmCopies);
    }
    if (r == IDOK && (mode & DM_COPY) && out)
        *out = dm;
    return r;
}

int WINAPI DeviceMode(HWND owner, HANDLE hdrv, LPSTR device, LPSTR port)
{
    return ExtDeviceMode(owner, hdrv, NULL, device, port, NULL, NULL, DM_PROMPT | DM_UPDATE) == IDOK;
}

DWORD WINAPI DeviceCapabilities(LPSTR device, LPSTR port, WORD index, LPSTR out, LPDEVMODE dm)
{
    int i, x = 300, y = 300;
    switch (index) {
    case DC_FIELDS:
        return DM_ORIENTATION | DM_PAPERSIZE | DM_COPIES;
    case DC_PAPERS:
        for (i = 0; out && i < NPAPERS; i++)
            ((WORD *)out)[i] = papers[i].id;
        return NPAPERS;
    case DC_PAPERSIZE:                  /* tenths of a millimetre */
        for (i = 0; out && i < NPAPERS; i++) {
            ((POINT *)out)[i].x = (int)(papers[i].w * 254L / 72);
            ((POINT *)out)[i].y = (int)(papers[i].h * 254L / 72);
        }
        return NPAPERS;
    case 16:                            /* DC_PAPERNAMES */
        for (i = 0; out && i < NPAPERS; i++)
            lstrcpy(out + i * 64, papers[i].name);
        return NPAPERS;
    case DC_MINEXTENT:
        return MAKELONG(1480, 2100);
    case DC_MAXEXTENT:
        return MAKELONG(2159, 3556);
    case DC_BINS:
    case DC_BINNAMES:
    case DC_DUPLEX:
    case DC_EXTRA:
    case DC_FILEDEPENDENCIES:
        return 0;
    case DC_SIZE:
        return sizeof(DEVMODE);
    case DC_VERSION:
        return 0x030A;
    case DC_DRIVER:
        return 0x0100;
    case DC_ENUMRESOLUTIONS:
#ifdef AMIPRN
        prn_res(&x, &y);
#endif
        if (out)
            ((LONG *)out)[0] = x, ((LONG *)out)[1] = y;
        return 1;
    case 17:                            /* DC_ORIENTATION */
        return 90;
    case DC_COPIES:
        return 99;
    }
    return (DWORD)-1L;
}

#ifndef AMIPRN
/* ---- the file ---- */

/* a name for the file from the document's title: "Notepad - C:\TEXTS\LIST.TXT" is LIST.PDF */
static void propose(char *d, LPCSTR title)
{
    LPCSTR p, from = title, dot = NULL;
    int n = 0;
    for (p = title; *p; p++)
        if (*p == '\\' || *p == '/' || *p == ':' || (p > title && p[-1] == '-' && *p == ' '))
            from = p + 1;
    for (p = from; *p; p++)
        if (*p == '.')
            dot = p;
    if (dot && (lstrlen(dot) > 5 || dot == from))
        dot = NULL;
    for (p = from; *p && p != dot && n < 24; p++)
        if ((BYTE)*p > ' ' || (*p == ' ' && n))
            if (*p != '"' && *p != '*' && *p != '?' && *p != '<' && *p != '>' && *p != '|' && *p != '(' && *p != ')')
                d[n++] = *p;
    while (n && d[n - 1] == ' ')
        n--;
    d[n] = 0;
    lstrcpy(n ? d + n : d, n ? ".pdf" : "document.pdf");
}

BOOL pdf_ask(char *path, LPCSTR title)
{
    static const char filt[] = "PDF Files (*.PDF)\0*.PDF\0All Files (*.*)\0*.*\0";
    OPENFILENAME of;
    char dir[130];
    int i, k;
    memset(&of, 0, sizeof of);
    propose(path, title);
    GetProfileString(DEVICE, "dir", "", dir, sizeof dir);
    of.lStructSize = sizeof of;
    of.hwndOwner = GetActiveWindow();
    of.lpstrFilter = filt;
    of.nFilterIndex = 1;
    of.lpstrFile = path;
    of.nMaxFile = 130;
    of.lpstrTitle = "Save as a PDF File";
    of.lpstrDefExt = "pdf";
    of.lpstrInitialDir = dir[0] ? dir : NULL;
    of.Flags = OFN_HIDEREADONLY | OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetSaveFileName(&of))
        return FALSE;
    for (i = k = 0; path[i]; i++)
        if (path[i] == '\\')
            k = i;
    if (k) {
        lstrcpyn(dir, path, k + 1 < 4 ? 4 : k + 1);
        WriteProfileString(DEVICE, "dir", dir);
    }
    return TRUE;
}

/* the job has ended: a file cut short is no use; a good one is shown */
void pdf_done(LPCSTR path, BOOL ok)
{
    char t[180];
    OFSTRUCT of;
    if (!ok) {
        OpenFile(path, &of, OF_DELETE);
        return;
    }
    if (GetProfileInt(DEVICE, "view", 1)) {
        wsprintf(t, "PDFVIEW.EXE /p %s", path);
        WinExec(t, SW_SHOWNORMAL);
    }
}
#endif
