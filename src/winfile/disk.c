/*
 * disk.c - w16 File Manager on the Amiga (its floppies, by way of
 * kernel/amiga.c, where w16 has the PC BIOS): the Disk menu: Copy Disk, Label Disk,
 * Format Disk, Make System Disk, Select Drive.
 *
 * The boxes and messages are the original's as observed (obs WF3, WF13,
 * WF14): the confirmations ("Confirm Copy Disk", "Confirm Format Disk";
 * with Disk Commands confirmation on), "Insert source disk." /
 * "Insert destination disk.", the error boxes ("Copy Disk Error", "Format
 * Disk Error", "System Disk Error", "Label Disk") with their texts; the
 * Label Disk, Format Disk and Select Drive dialogs' layouts.
 *
 * The work: floppies through the BIOS (INT 13h in real mode through
 * DPMI's simulate-interrupt, with a buffer from GlobalDosAlloc): Copy
 * Disk reads every track of the source into memory, asks for the
 * destination and writes them; Format Disk formats each track (or, Quick
 * Format, only clears the FATs and the root directory) and writes a boot
 * sector, the FATs and the root directory of w16's own making for the
 * capacity chosen (its boot code only says the disk is not a system
 * disk); Make System Disk copies the start-up drive's IO.SYS, MSDOS.SYS
 * and COMMAND.COM. Labels go through DOS (extended FCBs, attribute 8).
 * Only the paths without a disk were checked against 3.1 (DOSBox has no
 * floppy here): with a disk the work is UNVERIFIED.
 */
#include "winfile.h"
#include "sysif.h"
struct sysif *k_sys(void);
#include "dlgmem.h"

#define IDD_LABEL       201
#define IDD_DISKIN      222
#define IDD_CAPACITY    241
#define IDD_SYSTEM      242
#define IDD_QUICK       244
#define IDD_DRIVES      222
#define IDD_HELP        254


static int disk_drive;                  /* the floppy worked on, 0 = A: */

/* the boxes belong to the dialog that asked (obs WF14: Format Disk stays,
   disabled, under its error and comes back after it) */
static HWND owner(void)
{
    HWND a = GetActiveWindow();
    return a ? a : g_frame;
}

static int box(UINT text, UINT title, UINT flags)
{
    char t[400], c[64];
    LoadString(g_hinst, text, t, sizeof t);
    LoadString(g_hinst, title, c, sizeof c);
    if (s_len(t) < (int)sizeof t - 2) {
        /* "%c" in the text is the drive */
        char u[400];
        wsprintf(u, t, 'A' + disk_drive);
        return MessageBox(owner(), u, c, flags);
    }
    return MessageBox(owner(), t, c, flags);
}

/* (an image's drive is one for Windows, not for the work on its tracks) */
static BOOL real_floppy(int d) { return d < 2 && GetDriveType(d) == DRIVE_REMOVABLE; }

/* the first floppy drive, or the active window's when it is one */
static int floppy(void)
{
    LPDIRWIN d = dirwin_of(active_dirwin());
    int i;
    if (d && real_floppy(d->drive))
        return d->drive;
    for (i = 0; i < g_ndrives; i++)
        if (real_floppy(g_drivelist[i]))
            return g_drivelist[i];
    return 0;
}

static long dk(int op, long arg, void *buf) { return k_sys()->disk(op, disk_drive, arg, buf); }

static int say(LPCSTR text, LPCSTR title, UINT flags)
{
    char u[300];
    wsprintf(u, text, 'A' + disk_drive);
    return MessageBox(owner(), u, title, flags);
}

/* what went wrong: the drive's own reason, or 3.1's general text */
static void failed(long e, UINT text, UINT title)
{
    char c[64];
    if (e > 0)                          /* cancelled */
        return;
    LoadString(g_hinst, title, c, sizeof c);
    if (e == DKE_NODISK)
        say("There is no disk in drive %c.", c, MB_OK | MB_ICONSTOP);
    else if (e == DKE_PROTECT)
        say("The disk in drive %c is write-protected.\n\nMove its tab to close the hole, and then try again.", c, MB_OK | MB_ICONSTOP);
    else if (e)
        box(text, title, MB_OK | MB_ICONSTOP);
}

/* ---- the box that says how far it is ---- */
#define ID_DONE 101
static HWND prog_box;
static BOOL prog_cancel;

BOOL CALLBACK ProgressProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    (void)lp;
    (void)h;
    if (msg == WM_INITDIALOG)
        return TRUE;
    if (msg == WM_COMMAND && wp == IDCANCEL) {
        prog_cancel = TRUE;
        return TRUE;
    }
    return FALSE;
}
static HWND prog_owner;
static void prog_open(LPCSTR title)
{
    HGLOBAL t = GlobalAlloc(GMEM_MOVEABLE, sizeof dm_buf);
    prog_cancel = FALSE;
    prog_owner = owner();
    dm_begin(title, 140, 46);
    dm_item(0x82, "", ID_DONE, SS_CENTER, 5, 9, 130, 10);
    dm_item(0x80, "Cancel", IDCANCEL, BS_DEFPUSHBUTTON | WS_TABSTOP, 50, 26, 40, 14);
    prog_box = NULL;
    if (!t)
        return;
    hmemcpy(GlobalLock(t), dm_buf, sizeof dm_buf);
    GlobalUnlock(t);
    prog_box = CreateDialogIndirect(g_hinst, GlobalLock(t), prog_owner, (DLGPROC)ProgressProc);
    GlobalUnlock(t);
    GlobalFree(t);
    EnableWindow(prog_owner, FALSE);
    if (prog_owner != g_frame)
        EnableWindow(g_frame, FALSE);
}
/* FALSE: Cancel. The other programs go on between two tracks */
static BOOL prog_step(LPCSTR what, int n, int of)
{
    static int last = -1;
    int pc = (int)((long)n * 100 / of);
    MSG m;
    if (prog_box && (pc != last || !n)) {
        char t[60];
        wsprintf(t, "%s: %d%% completed", what, pc);
        SetDlgItemText(prog_box, ID_DONE, t);
        last = pc;
    }
    while (PeekMessage(&m, NULL, 0, 0, PM_REMOVE))
        if (!prog_box || !IsDialogMessage(prog_box, &m)) {
            TranslateMessage(&m);
            DispatchMessage(&m);
        }
    return !prog_cancel;
}
static void prog_close(void)
{
    if (prog_owner != g_frame)
        EnableWindow(g_frame, TRUE);
    EnableWindow(prog_owner, TRUE);
    if (prog_box)
        DestroyWindow(prog_box);
    prog_box = NULL;
    SetActiveWindow(prog_owner);
}

/* ---- Copy Disk: as many tracks as memory holds at a time ---- */

void disk_copy(void)
{
    static HGLOBAL track[DKTRACKS];
    int from, to, at = 0, n, i, sect = 0;
    long e = 0;
    disk_drive = from = to = floppy();
    if (GetDriveType(0) == DRIVE_REMOVABLE && GetDriveType(1) == DRIVE_REMOVABLE) {
        i = MessageBox(owner(), "Copy the disk in drive A to the one in drive B?\n\nChoose No to use one drive, changing the disks.",
                       "Copy Disk", MB_YESNOCANCEL | MB_ICONQUESTION);
        if (i == IDCANCEL)
            return;
        if (i == IDYES)
            from = 0, to = 1;
    }
    if (g_confdisk && box(IDS_COPYDISKCONF, IDS_COPYDISKCONFT,
                          MB_YESNO | MB_ICONEXCLAMATION) != IDYES)
        return;
    while (at < DKTRACKS && !e) {
        if (from == to || !at)
            if (box(IDS_INSERTSRC, IDS_COPYDISK, MB_OKCANCEL) != IDOK)
                break;
        disk_drive = from;
        e = dk(DK_OPEN, 2, NULL);
        if (e > 0 && sect && e != sect)
            e = DKE_ERROR;
        if (e < 0) {
            dk(DK_CLOSE, 0, NULL);
            break;
        }
        sect = (int)e, e = 0;
        prog_open("Copy Disk");
        for (n = 0; at + n < DKTRACKS && !e; n++) {
            /* some memory is left for the rest of Windows */
            if (GetFreeSpace(0) < 200000L && n)
                break;
            track[n] = GlobalAlloc(GMEM_MOVEABLE, sect * 512L);
            if (!track[n]) {
                if (!n)
                    e = DKE_ERROR;
                break;
            }
            e = prog_step("Reading", at + n, DKTRACKS) ? dk(DK_READ, at + n, GlobalLock(track[n])) : 1;
            GlobalUnlock(track[n]);
        }
        dk(DK_CLOSE, 0, NULL);
        prog_close();
        if (!e) {
            disk_drive = to;
            if (from == to && box(IDS_INSERTDST, IDS_COPYDISK, MB_OKCANCEL) != IDOK)
                e = 1;
        }
        if (!e) {
            e = dk(DK_OPEN, sect == 9 || sect == 18 ? sect : 0, NULL);
            if (e > 0)
                e = e == sect ? 0 : DKE_ERROR;
            if (!e) {
                prog_open("Copy Disk");
                for (i = 0; i < n && !e; i++) {
                    e = prog_step("Writing", at + i, DKTRACKS) ? dk(DK_WRITE, at + i, GlobalLock(track[i])) : 1;
                    if (e != 1)
                        GlobalUnlock(track[i]);
                }
                prog_close();
            }
            dk(DK_CLOSE, 0, NULL);
        }
        for (i = 0; i < n; i++)
            if (track[i])
                GlobalFree(track[i]);
        at += n;
    }
    if (e < 0)
        failed(e, IDS_COPYDISKERR, IDS_COPYDISKERRT);
    refresh_all();
}

/* ---- labels ---- */

#define NAMELEN 30                      /* of an AmigaDOS volume */

static BOOL good_name(LPCSTR n)
{
    for (; *n; n++)
        if (*n == ':' || *n == '/' || (BYTE)*n < ' ')
            return FALSE;
    return TRUE;
}

static void bad_name(void)
{
    say("A disk's name can have up to 30 characters, but not : or /", "Label Disk", MB_OK | MB_ICONSTOP);
}

static void current_label(int d, LPSTR out, int n)
{
    volume_label(d, out, n);
}

BOOL CALLBACK _export LabelDlgProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    char t[NAMELEN + 2];
    long e;
    (void)lp;
    switch (msg) {
    case WM_INITDIALOG:
        drive_forget(disk_drive);
        current_label(disk_drive, t, sizeof t);
        SendDlgItemMessage(h, IDD_LABEL, EM_LIMITTEXT, NAMELEN, 0);
        SetDlgItemText(h, IDD_LABEL, t);
        return TRUE;
    case WM_COMMAND:
        switch (wp) {
        case IDOK:
            GetDlgItemText(h, IDD_LABEL, t, sizeof t);
            EnableWindow(h, FALSE);
            e = t[0] && good_name(t) ? dk(DK_LABEL, 0, t) : 1;
            if (e) {
                if (e == 1)
                    bad_name();
                else if (e == DKE_NODISK || e == DKE_PROTECT)
                    failed(e, 0, IDS_LABELDISK);
                else
                    say("The disk in drive %c cannot be renamed.", "Label Disk", MB_OK | MB_ICONSTOP);
                EnableWindow(h, TRUE);
                return TRUE;
            }
            EnableWindow(h, TRUE);
            EndDialog(h, 1);
            drive_forget(disk_drive);
            refresh_all();
            {
                HWND w;
                for (w = GetWindow(g_mdi, GW_CHILD); w; w = GetWindow(w, GW_HWNDNEXT)) {
                    LPDIRWIN e = dirwin_of(w);
                    if (e)
                        InvalidateRect(e->drives, NULL, TRUE);
                    if (e && g_wfw)
                        treewin_title(e);
                }
                bars_drives();
            }
            return TRUE;
        case IDCANCEL:
            EndDialog(h, 0);
            return TRUE;
        case IDD_HELP:
            WinHelp(g_frame, load_str(IDS_HELPFILE), HELP_CONTEXT, 5000L + IDM_LABEL);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

void disk_label(void)
{
    LPDIRWIN d = dirwin_of(active_dirwin());
    disk_drive = d ? d->drive : 2;
    run_dialog("DLG_LABEL", (FARPROC)LabelDlgProc);
}

/* ---- Format Disk ---- */

static int fmt_ffs, fmt_pc;             /* a PC's: its sectors a track */
static char fmt_label[NAMELEN + 2];
static BOOL fmt_quick, fmt_system;

/* 0, DKE_*, or 1: cancelled */
static long do_format(void)
{
    int t;
    long e = dk(DK_OPEN, fmt_pc, NULL);
    if (e > 0) {
        e = 0;
        if (!fmt_quick) {
            prog_open("Format Disk");
            for (t = 0; t < DKTRACKS && !e; t++)
                e = prog_step("Formatting", t, DKTRACKS) ? dk(DK_WRITE, t, NULL) : 1;
            prog_close();
        }
        if (!e)
            e = dk(DK_INIT, fmt_ffs, fmt_label);
        if (!e && fmt_system && !fmt_pc)
            e = dk(DK_BOOT, 0, NULL);
    }
    dk(DK_CLOSE, 0, NULL);
    return e ? e : dk(DK_STATE, 0, NULL);       /* AmigaDOS reads it? */
}

/* the Amiga's two file systems (a high density disk is known by itself) */
static void fill_caps(HWND h)
{
    SendDlgItemMessage(h, IDD_CAPACITY, CB_RESETCONTENT, 0, 0);
    SendDlgItemMessage(h, IDD_CAPACITY, CB_ADDSTRING, 0, (LPARAM)(LPSTR)"Amiga (FFS)");
    SendDlgItemMessage(h, IDD_CAPACITY, CB_ADDSTRING, 0, (LPARAM)(LPSTR)"Amiga (OFS, 1.3)");
    SendDlgItemMessage(h, IDD_CAPACITY, CB_ADDSTRING, 0, (LPARAM)(LPSTR)"Amiga (International)");
    SendDlgItemMessage(h, IDD_CAPACITY, CB_ADDSTRING, 0, (LPARAM)(LPSTR)"Amiga (Dir Cache)");
    SendDlgItemMessage(h, IDD_CAPACITY, CB_ADDSTRING, 0, (LPARAM)(LPSTR)"PC (720 KB)");
    SendDlgItemMessage(h, IDD_CAPACITY, CB_ADDSTRING, 0, (LPARAM)(LPSTR)"PC (1.44 MB)");
    SendDlgItemMessage(h, IDD_CAPACITY, CB_SETCURSEL, 0, 0);
}

BOOL CALLBACK _export FormatDlgProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    char t[40];
    unsigned i;
    (void)lp;
    switch (msg) {
    case WM_INITDIALOG:
        for (i = 0; i < (unsigned)g_ndrives; i++)
            if (real_floppy(g_drivelist[i])) {
                int k;
                wsprintf(t, load_str(IDS_DRIVEIN), 'A' + g_drivelist[i]);
                k = (int)SendDlgItemMessage(h, IDD_DISKIN, CB_ADDSTRING, 0, (LPARAM)(LPSTR)t);
                SendDlgItemMessage(h, IDD_DISKIN, CB_SETITEMDATA, k, g_drivelist[i]);
            }
        /* the drive worked on is the one shown */
        SendDlgItemMessage(h, IDD_DISKIN, CB_SETCURSEL, 0, 0);
        for (i = 0; i < (unsigned)SendDlgItemMessage(h, IDD_DISKIN, CB_GETCOUNT, 0, 0); i++)
            if ((int)SendDlgItemMessage(h, IDD_DISKIN, CB_GETITEMDATA, i, 0) == disk_drive)
                SendDlgItemMessage(h, IDD_DISKIN, CB_SETCURSEL, i, 0);
        fill_caps(h);
        SendDlgItemMessage(h, IDD_LABEL, EM_LIMITTEXT, NAMELEN, 0);
        return TRUE;
    case WM_COMMAND:
        switch (wp) {
        case IDD_DISKIN:
            if (HIWORD(lp) == CBN_SELCHANGE) {
                int sel = (int)SendDlgItemMessage(h, IDD_DISKIN, CB_GETCURSEL, 0, 0);
                if (sel >= 0) {
                    disk_drive = (int)SendDlgItemMessage(h, IDD_DISKIN, CB_GETITEMDATA, sel, 0);
                    fill_caps(h);
                }
            }
            return TRUE;
        case IDOK: {
            int sel = (int)SendDlgItemMessage(h, IDD_DISKIN, CB_GETCURSEL, 0, 0);
            if (sel >= 0) {
                SendDlgItemMessage(h, IDD_DISKIN, CB_GETLBTEXT, sel, (LPARAM)(LPSTR)t);
                for (i = 0; t[i] && t[i] != ':'; i++)
                    ;
                if (i > 0)
                    disk_drive = (t[i - 1] | 0x20) - 'a';
            }
            i = (unsigned)SendDlgItemMessage(h, IDD_CAPACITY, CB_GETCURSEL, 0, 0);
            fmt_ffs = i == 0 ? 1 : i == 2 ? 3 : i == 3 ? 5 : 0, fmt_pc = i == 4 ? 9 : i == 5 ? 18 : 0;
            GetDlgItemText(h, IDD_LABEL, fmt_label, sizeof fmt_label);
            if (!good_name(fmt_label)) {
                bad_name();
                return TRUE;
            }
            if (!fmt_label[0] && !fmt_pc)
                s_cpy(fmt_label, "Empty", sizeof fmt_label);
            fmt_quick = IsDlgButtonChecked(h, IDD_QUICK);
            fmt_system = IsDlgButtonChecked(h, IDD_SYSTEM);
            if (!g_confdisk || box(IDS_FORMATCONF, IDS_FORMATCONFT,
                                   MB_YESNO | MB_ICONEXCLAMATION) == IDYES) {
                long e;
                SetCursor(LoadCursor(NULL, IDC_WAIT));
                e = do_format();
                SetCursor(LoadCursor(NULL, IDC_ARROW));
                drive_forget(disk_drive);
                if (e)
                    failed(e, IDS_FORMATERR, IDS_FORMATERRT);
                refresh_all();
                if (e == 1)
                    say("The disk in drive %c was not completely formatted: it cannot be used until it is.",
                        "Format Disk", MB_OK | MB_ICONINFORMATION);
                else if (!e && MessageBox(owner(), "The disk is formatted.\n\nDo you want to format another disk?",
                                          "Format Disk", MB_YESNO | MB_ICONQUESTION) == IDNO) {
                    EndDialog(h, 1);
                    return TRUE;
                }
            }
            return TRUE;
        }
        case IDCANCEL:
            EndDialog(h, 0);
            return TRUE;
        case IDD_HELP:
            WinHelp(g_frame, load_str(IDS_HELPFILE), HELP_CONTEXT, 5000L + IDM_FORMAT);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

void disk_format(void)
{
    disk_drive = floppy();
    run_dialog("DLG_FORMAT", (FARPROC)FormatDlgProc);
}

/* ---- Format Hard Disk or Card: a partition, as the Workbench's Quick
   Format does it. Not those the system, Windows or a program use ---- */
#define ID_PARTS 101
#define ID_PNAME 102
#define ID_PFS   103
#define DOSTYPE(n) (0x444F5300L + (n))
static SYSPART part;
static const struct { BYTE n; LPCSTR name; } fs[] = {
    { 3, "FFS International (recommended)" }, { 5, "FFS with Directory Cache" }, { 7, "FFS with long names" }, { 1, "FFS, as before 3.0" } };

static void part_size(LPSTR o, DWORD kb)
{
    if (kb < 10240)
        wsprintf(o, "%lu KB", kb);
    else if (kb < 10240000L)
        wsprintf(o, "%lu MB", (kb + 512) / 1024);
    else
        wsprintf(o, "%lu GB", (kb + 524288L) / 1048576L);
}
/* the one selected into part */
static BOOL part_get(HWND h)
{
    int i = (int)SendDlgItemMessage(h, ID_PARTS, LB_GETCURSEL, 0, 0);
    return i >= 0 && k_sys()->disk(DK_PART, 0, i, &part) == 1;
}
static void part_fs(HWND h)             /* the file systems it can have */
{
    int i, k;
    SendDlgItemMessage(h, ID_PFS, CB_RESETCONTENT, 0, 0);
    if (!part_get(h))
        return;
    if ((part.dostype ^ DOSTYPE(0)) & 0xFFFFFF00L) {
        char t[40];
        wsprintf(t, "%c%c%c %d (its own)", (int)(part.dostype >> 24 & 127), (int)(part.dostype >> 16 & 127), (int)(part.dostype >> 8 & 127), (int)(part.dostype & 255));
        SendDlgItemMessage(h, ID_PFS, CB_ADDSTRING, 0, (LPARAM)(LPSTR)t);
        SendDlgItemMessage(h, ID_PFS, CB_SETITEMDATA, 0, part.dostype);
    } else
        for (i = 0; i < 4; i++)
            if (fs[i].n != 7 || (part.dostype & 255) >= 6) {    /* (only 3.1.4 and later have it) */
                k = (int)SendDlgItemMessage(h, ID_PFS, CB_ADDSTRING, 0, (LPARAM)fs[i].name);
                SendDlgItemMessage(h, ID_PFS, CB_SETITEMDATA, k, DOSTYPE(fs[i].n));
                if (fs[i].n == (part.dostype & 255))
                    SendDlgItemMessage(h, ID_PFS, CB_SETCURSEL, k, 0);
            }
    if ((int)SendDlgItemMessage(h, ID_PFS, CB_GETCURSEL, 0, 0) < 0)
        SendDlgItemMessage(h, ID_PFS, CB_SETCURSEL, 0, 0);
    SetDlgItemText(h, ID_PNAME, part.vol);
}
static void part_list(HWND h)
{
    int i;
    char t[120], s[20], u[20];
    SendDlgItemMessage(h, ID_PARTS, LB_RESETCONTENT, 0, 0);
    for (i = 0; i < 40 && k_sys()->disk(DK_PART, 0, i, &part) == 1; i++) {
        part_size(s, part.kb), part_size(u, part.used);
        if (part.vol[0])
            wsprintf(t, "%s  %s, %s, %s used%s", (LPSTR)part.dev, (LPSTR)part.vol, (LPSTR)s, (LPSTR)u, (LPSTR)(part.inuse ? " (in use)" : ""));
        else
            wsprintf(t, "%s  not formatted, or empty, %s", (LPSTR)part.dev, (LPSTR)s);
        SendDlgItemMessage(h, ID_PARTS, LB_ADDSTRING, 0, (LPARAM)(LPSTR)t);
    }
}
BOOL CALLBACK _export FmtHardProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    char t[400], name[32], s[20];
    int i;
    long e;
    switch (msg) {
    case WM_INITDIALOG:
        SendDlgItemMessage(h, ID_PNAME, EM_LIMITTEXT, NAMELEN, 0);
        part_list(h);
        return TRUE;
    case WM_COMMAND:
        switch (wp) {
        case ID_PARTS:
            if (HIWORD(lp) == LBN_SELCHANGE)
                part_fs(h);
            return TRUE;
        case IDCANCEL:
            EndDialog(h, 0);
            return TRUE;
        case IDOK:
            if (!part_get(h)) {
                MessageBox(h, "Select the disk to be formatted first.", "Format Hard Disk", MB_OK | MB_ICONEXCLAMATION);
                return TRUE;
            }
            if (part.inuse) {
                wsprintf(t, "%s cannot be formatted now: the system, Windows or a program is using it.", (LPSTR)part.dev);
                MessageBox(h, t, "Format Hard Disk", MB_OK | MB_ICONSTOP);
                return TRUE;
            }
            GetDlgItemText(h, ID_PNAME, name, sizeof name);
            if (!name[0] || !good_name(name)) {
                MessageBox(h, "Type a name for the disk: up to 30 characters, but not : or /", "Format Hard Disk", MB_OK | MB_ICONEXCLAMATION);
                SetFocus(GetDlgItem(h, ID_PNAME));
                return TRUE;
            }
            part_size(s, part.kb);
            if (part.vol[0])
                i = wsprintf(t, "ALL the files in \"%s\" (%s %s, ", (LPSTR)part.vol, (LPSTR)part.dev, (LPSTR)s), part_size(s, part.used),
                    wsprintf(t + i, "%s used) will be lost, for ever.", (LPSTR)s);
            else
                wsprintf(t, "ALL that there may be in %s (%s) will be lost, for ever.", (LPSTR)part.dev, (LPSTR)s);
            lstrcat(t, "\n\nAre you sure that you want to format it?");
            if (MessageBox(h, t, "Confirm Format Hard Disk", MB_YESNO | MB_DEFBUTTON2 | MB_ICONSTOP) != IDYES)
                return TRUE;
            i = (int)SendDlgItemMessage(h, ID_PFS, CB_GETCURSEL, 0, 0);
            lstrcpy(part.vol, name);
            SetCursor(LoadCursor(NULL, IDC_WAIT));
            e = k_sys()->disk(DK_PARTFMT, 0, SendDlgItemMessage(h, ID_PFS, CB_GETITEMDATA, i, 0), &part);
            SetCursor(LoadCursor(NULL, IDC_ARROW));
            for (i = 0; i < 26; i++)
                drive_forget(i);
            drives_scan();
            refresh_all();
            bars_drives();
            wsprintf(t, !e ? "%s is formatted, and empty." : e == DKE_INUSE ? "%s is in use: it has not been formatted." :
                     e == DKE_PROTECT ? "%s is write-protected: it has not been formatted." : e == DKE_NODISK ? "There is no disk or card in %s." :
                     "%s could not be formatted.", (LPSTR)part.dev);
            MessageBox(h, t, "Format Hard Disk", MB_OK | (e ? MB_ICONSTOP : MB_ICONINFORMATION));
            part_list(h);
            return TRUE;
        }
    }
    return FALSE;
}
void disk_fmthard(void)
{
    HGLOBAL t = GlobalAlloc(GMEM_MOVEABLE, sizeof dm_buf);
    if (!t)
        return;
    dm_begin("Format Hard Disk or Card", 230, 140);
    DM_LABEL("&Disk:", 6, 6, 60);
    dm_item(0x83, "", ID_PARTS, WS_BORDER | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY, 6, 17, 168, 50);
    DM_LABEL("&Name:", 6, 72, 44);
    DM_EDIT(ID_PNAME, 52, 70, 122);
    DM_LABEL("&File system:", 6, 88, 44);
    dm_item(0x85, "", ID_PFS, WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, 52, 86, 122, 60);
    dm_item(0x82, "Everything on the disk is lost. New disks have to be prepared with HDToolBox first. Disks with files open are not formatted.",
            -1, SS_LEFT | SS_NOPREFIX, 6, 106, 216, 28);
    dm_item(0x80, "Format", IDOK, BS_PUSHBUTTON | WS_TABSTOP, 182, 17, 42, 14);
    dm_item(0x80, "Cancel", IDCANCEL, BS_DEFPUSHBUTTON | WS_TABSTOP, 182, 35, 42, 14);
    hmemcpy(GlobalLock(t), dm_buf, sizeof dm_buf);
    GlobalUnlock(t);
    DialogBoxIndirect(g_hinst, t, g_frame, (DLGPROC)FmtHardProc);
    GlobalFree(t);
}

/* ---- Make System Disk: the disk starts an Amiga (AmigaDOS's Install) ---- */

void disk_sysdisk(void)
{
    long e;
    disk_drive = floppy();
    if (say("Do you want the Amiga to be able to start from the disk in drive %c?\n\nIt also needs its own S:Startup-Sequence.",
            "Make System Disk", MB_YESNO | MB_ICONQUESTION) != IDYES)
        return;
    e = dk(DK_STATE, 0, NULL);
    if (!e) {
        e = dk(DK_OPEN, 0, NULL);
        if (e > 0)
            e = dk(DK_BOOT, 0, NULL);
        dk(DK_CLOSE, 0, NULL);
    }
    if (e)
        failed(e, IDS_SYSWRITEERR, IDS_SYSERRT);
}

/* ---- disks that come and go ---- */

/* a floppy drive to be shown: says so when it has no disk, or one that is
   not formatted (and offers to do it) */
BOOL disk_ready(int drive)
{
    int old = disk_drive;
    if (!real_floppy(drive))
        return TRUE;
    disk_drive = drive;
    for (;;) {
        long e = dk(DK_STATE, 0, NULL);
        if (!e)
            return TRUE;
        if (e == DKE_NOTDOS) {
            if (say("The disk in drive %c is not formatted.\n\nDo you want to format it now?",
                    "Error Selecting Drive", MB_YESNO | MB_ICONEXCLAMATION) != IDYES)
                break;
            run_dialog("DLG_FORMAT", (FARPROC)FormatDlgProc);
            if (dk(DK_STATE, 0, NULL))
                break;
            return TRUE;
        }
        if (say("There is no disk in drive %c.\n\nInsert a disk, and then try again.",
                "Error Selecting Drive", MB_RETRYCANCEL | MB_ICONEXCLAMATION) != IDRETRY)
            break;
    }
    disk_drive = old;
    return FALSE;
}

/* the kernel's word that disks changed, a bit a drive: the windows on them
   read again, those of a drive that is no more show C: */
void disks_changed(DWORD mask)
{
    HWND w;
    int i;
    for (i = 0; i < 26; i++)
        if (mask >> i & 1)
            drive_forget(i);
    drives_scan();
    for (w = GetWindow(g_mdi, GW_CHILD); w; w = GetWindow(w, GW_HWNDNEXT)) {
        LPDIRWIN d = dirwin_of(w);
        if (!d)
            continue;
        if (mask >> d->drive & 1) {
            if (!GetDriveType(d->drive))
                treewin_set_drive(d, 2);
            else {
                d->path[3] = 0;
                tree_read(d);
                treewin_title(d);
                dir_read(d);
            }
        }
        d->drivefocus = drive_index(d->drive);
        InvalidateRect(d->drives, NULL, TRUE);
    }
    bars_drives();
    status_update();
}

/* ---- Select Drive (obs WF14: "A: ", "C: [C_DRIVE]", sorted) ---- */

BOOL CALLBACK _export DrivesDlgProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    LPDIRWIN d = dirwin_of(active_dirwin());
    char t[48], lab[32];
    int i;
    switch (msg) {
    case WM_INITDIALOG:
        for (i = 0; i < g_ndrives; i++) {
            lab[0] = 0;
            if (!real_floppy(g_drivelist[i]))
                current_label(g_drivelist[i], lab, sizeof lab);
            if (lab[0])
                wsprintf(t, "%c: [%s]", 'A' + g_drivelist[i], (LPSTR)lab);
            else
                wsprintf(t, "%c: ", 'A' + g_drivelist[i]);
            SendDlgItemMessage(h, IDD_DRIVES, LB_ADDSTRING, 0, (LPARAM)(LPSTR)t);
            if (d && g_drivelist[i] == d->drive)
                SendDlgItemMessage(h, IDD_DRIVES, LB_SETCURSEL, i, 0);
        }
        return TRUE;
    case WM_COMMAND:
        if (wp == IDOK || (wp == IDD_DRIVES && HIWORD(lp) == LBN_DBLCLK)) {
            i = (int)SendDlgItemMessage(h, IDD_DRIVES, LB_GETCURSEL, 0, 0);
            EndDialog(h, 1);
            if (i >= 0 && d) {
                SendDlgItemMessage(h, IDD_DRIVES, LB_GETTEXT, i, (LPARAM)(LPSTR)t);
                treewin_set_drive(d, (t[0] | 0x20) - 'a');
            }
            return TRUE;
        }
        if (wp == IDCANCEL) {
            EndDialog(h, 0);
            return TRUE;
        }
        if (wp == IDD_HELP) {
            WinHelp(g_frame, load_str(IDS_HELPFILE), HELP_CONTEXT, 5000L + IDM_DRIVESMORE);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

void disk_select(void)
{
    run_dialog("DLG_DRIVES", (FARPROC)DrivesDlgProc);
}

/* ---- disk images: .ADF files as disks ---- */

BOOL disk_image(int drive)
{
    return k_sys()->disk(DK_IMAGE, drive, 0, NULL) > 0;
}

/* a file's name for an image: file has the one proposed */
static BOOL image_name(LPSTR file, LPCSTR title, BOOL save)
{
    static OPENFILENAME of;
    static const char filt[] = "Disk Images (*.ADF;*.ADZ;*.DMS)\0*.ADF;*.ADZ;*.DMS\0All Files (*.*)\0*.*\0";
    LPBYTE b = (LPBYTE)&of;
    int i;
    for (i = 0; i < (int)sizeof of; i++)
        b[i] = 0;
    of.lStructSize = sizeof of;
    of.hwndOwner = g_frame;
    of.lpstrFilter = save ? (LPCSTR)"Disk Images (*.ADF)\0*.ADF\0" : filt;
    of.nFilterIndex = 1;
    of.lpstrFile = file;
    of.nMaxFile = PATHLEN;
    of.lpstrTitle = title;
    of.lpstrDefExt = "adf";
    of.Flags = OFN_HIDEREADONLY | (save ? OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST : OFN_FILEMUSTEXIST);
    if (!save)
        return GetOpenFileName(&of);
    if (!GetSaveFileName(&of))
        return FALSE;
    i = s_len(file);                    /* (what is made is an .ADF) */
    if (i > 4 && (!lstrcmpi(file + i - 4, ".adz") || !lstrcmpi(file + i - 4, ".dms")))
        lstrcpy(file + i - 4, ".adf");
    return TRUE;
}

/* the .ADF selected in the active window, or "" */
static void image_selected(LPSTR file)
{
    LPDIRWIN d = dirwin_of(active_dirwin());
    HGLOBAL h = d ? selected_text(d, FALSE) : NULL;
    LPCSTR p;
    int n;
    file[0] = 0;
    if (!h)
        return;
    p = (LPCSTR)GlobalLock(h);
    if (p && next_name(&p, file, PATHLEN)) {
        n = s_len(file);
        if (n < 5 || (lstrcmpi(file + n - 4, ".adf") && lstrcmpi(file + n - 4, ".adz") && lstrcmpi(file + n - 4, ".dms")))
            file[0] = 0;
    }
    GlobalUnlock(h);
    GlobalFree(h);
}

void disk_mount(void)
{
    static char file[PATHLEN];
    image_selected(file);
    if (image_name(file, "Open Disk Image", FALSE))
        ShellExecute(g_frame, NULL, file, NULL, NULL, SW_SHOWNORMAL);
}

void disk_imgnew(void)
{
    static char file[PATHLEN];
    lstrcpy(file, "blank.adf");
    if (image_name(file, "Create Blank Image", TRUE)) {
        ShellExecute(g_frame, "w31adf", file, NULL, NULL, AW_BLANK << 8);
        refresh_all();
    }
}

void disk_imgwrite(void)
{
    static char file[PATHLEN];
    image_selected(file);
    if (image_name(file, "Write Image to Floppy", FALSE))
        ShellExecute(g_frame, "w31adf", file, NULL, NULL, AW_WRITE << 8 | floppy());
}

void disk_imgstart(void)
{
    static char file[PATHLEN];
    image_selected(file);
    if (image_name(file, "Start Amiga from Image", FALSE))
        ShellExecute(g_frame, "w31adf", file, NULL, NULL, AW_START << 8);
}
void disk_imgread(void)
{
    static char file[PATHLEN];
    char *o = file;
    LPCSTR p;
    int i, drive = floppy();
    drive_forget(drive);
    current_label(drive, file, 28);
    for (p = file; *p; p++)             /* the disk's name, as a file's */
        *o++ = *p == '\\' || *p == '/' || *p == ':' || *p == '*' || *p == '?' || *p == '"' || *p == '.' ? '-' : *p;
    *o = 0;
    lstrcat(file, file[0] ? ".adf" : "disk.adf");
    if (!image_name(file, "Save Floppy as Image", TRUE))
        return;
    i = (file[0] | 0x20) - 'a';
    disk_drive = drive;
    if (i == drive) {
        say("The image cannot be saved on the disk in drive %c, which is the one to be read.", "Save Disk Image", MB_OK | MB_ICONEXCLAMATION);
        return;
    }
    ShellExecute(g_frame, "w31adf", file, NULL, NULL, AW_READ << 8 | drive);
    refresh_all();
}

void disk_eject(void)
{
    LPDIRWIN d = dirwin_of(active_dirwin());
    long e;
    if (!d || !disk_image(d->drive))
        return;
    disk_drive = d->drive;
    e = dk(DK_EJECT, 0, NULL);
    if (e)
        say(e == DKE_INUSE ? "Cannot eject the disk image in drive %c.\n\nClose the Amiga programs started from it first." :
            "Cannot eject the disk image in drive %c.", "Eject Disk Image", MB_OK | MB_ICONEXCLAMATION);
}
