/* adfwrite.c - disk images and real floppy disks. An .ADF that is not an
   AmigaDOS disk (a game or a program that starts by itself): why it cannot be
   opened, and writing it to a floppy to start the Amiga from; any .ADF to a
   floppy; a floppy to an .ADF. One box: what will be done, then how far it is */
#include "shell.h"
#include "sysif.h"
#include "dlgmem.h"
struct sysif *k_sys(void);

#define ID_TEXT  101
#define ID_STEP  102
#define ID_WHY   105
#define ID_MEM   106
#define NTRACK   160
#define TITLE    (aw_mode == AW_READ ? "Save Disk Image" : "Write Disk Image")
#define OTHER    (-100)                 /* it has been said */

static HWND aw_box;
static int aw_mode, aw_drive, aw_bary;
static BOOL aw_go, aw_cancel, aw_busy, aw_mem;
static int aw_done = -1;                /* tracks written; -1: no bar */

static long dk(int op, long arg, void *buf) { return k_sys()->disk(op, aw_drive, arg, buf); }

/* how far it is: a frame, blue from the left */
static void bar(HWND h, HDC dc)
{
    RECT r;
    HBRUSH b;
    int x;
    if (aw_done < 0)
        return;
    r.left = 8, r.top = aw_bary, r.right = 242, r.bottom = aw_bary + 10;
    MapDialogRect(h, &r);
    FrameRect(dc, &r, GetStockObject(BLACK_BRUSH));
    InflateRect(&r, -1, -1);
    x = r.left + (int)((long)(r.right - r.left) * aw_done / NTRACK);
    b = SelectObject(dc, CreateSolidBrush(RGB(0, 0, 128)));
    PatBlt(dc, r.left, r.top, x - r.left, r.bottom - r.top, PATCOPY);
    DeleteObject(SelectObject(dc, b));
    PatBlt(dc, x, r.top, r.right - x, r.bottom - r.top, WHITENESS);
}

BOOL CALLBACK AdfWriteProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_INITDIALOG:
        return TRUE;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        bar(h, BeginPaint(h, &ps));
        EndPaint(h, &ps);
        return TRUE;
    }
    case WM_COMMAND:
        if (wp == IDOK && !aw_busy)
            aw_go = TRUE;
        if (wp == ID_MEM && !aw_busy)
            aw_mem = aw_cancel = TRUE;
        if (wp == IDCANCEL)
            aw_cancel = TRUE;
        return TRUE;
    }
    return FALSE;
}

/* the other programs go on, and the box's buttons */
static void pump(BOOL wait)
{
    MSG m;
    if (wait && !GetMessage(&m, NULL, 0, 0)) {
        PostQuitMessage(m.wParam);
        aw_cancel = TRUE;
        return;
    }
    if (!wait && !PeekMessage(&m, NULL, 0, 0, PM_REMOVE))
        return;
    do
        if (!IsDialogMessage(aw_box, &m)) {
            TranslateMessage(&m);
            DispatchMessage(&m);
        }
    while (PeekMessage(&m, NULL, 0, 0, PM_REMOVE));
}

static void left(DWORD t0, int n, char *o)
{
    DWORD s = n < 4 ? 0 : (GetTickCount() - t0) / n * (NTRACK - n) / 1000;
    if (!s)
        *o = 0;
    else if (s > 90)
        wsprintf(o, " About %d minutes left.", (int)((s + 59) / 60));
    else
        wsprintf(o, " About %d seconds left.", (int)((s + 9) / 10 * 10));
}

static void step(int n, DWORD t0)
{
    char t[120], l[40];
    HDC dc;
    left(t0, n, l);
    wsprintf(t, "%s track %d of %d (%d%%).%s", (LPSTR)(aw_mode == AW_READ ? "Reading" : "Writing and checking"), n < NTRACK ? n + 1 : NTRACK, NTRACK, n * 100 / NTRACK, (LPSTR)l);
    SetDlgItemText(aw_box, ID_STEP, t);
    aw_done = n;
    dc = GetDC(aw_box);
    bar(aw_box, dc);
    ReleaseDC(aw_box, dc);
    UpdateWindow(aw_box);
}

/* %c in it is the drive */
static int say(LPCSTR t, UINT flags)
{
    char u[500];
    wsprintf(u, t, aw_drive + 'A');
    return MessageBox(aw_box, u, TITLE, flags);
}

/* Cancel was chosen: TRUE to stop */
static BOOL stop(void)
{
    if (!aw_cancel)
        return FALSE;
    aw_cancel = FALSE;
    return say(aw_mode == AW_READ ? "Stop reading?\n\nThe image will not be kept." :
               "Stop writing?\n\nThe floppy disk will not be usable until it is written or formatted again.",
               MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES;
}

/* 0 written; 1 cancelled; DKE_* */
static long write_all(HFILE f, int spt, int *bad)
{
    static HGLOBAL g;
    long e, n = spt * 512L;
    DWORD t0;
    int i;
    e = dk(DK_OPEN, 0, NULL);
    if (e < 0) {
        dk(DK_CLOSE, 0, NULL);
        return e;
    }
    g = GlobalAlloc(GMEM_MOVEABLE, n);
    e = !g ? DKE_ERROR : e != spt ? DKE_FULL : 0;
    t0 = GetTickCount();
    if (!e)
        _llseek(f, 0, 0);
    for (i = 0; i < NTRACK && !e; i++) {
        LPSTR p;
        step(i, t0);
        pump(FALSE);
        if (stop()) {
            e = 1;
            break;
        }
        p = GlobalLock(g);
        e = _lread(f, p, (UINT)n) == (UINT)n ? dk(DK_WRITE, i, p) : DKE_INUSE;
        GlobalUnlock(g);
        *bad = i;
    }
    if (!e)
        step(NTRACK, t0);
    dk(DK_CLOSE, 0, NULL);
    if (g)
        GlobalFree(g);
    return e;
}

/* the floppy into the file: 0, 1 cancelled, DKE_*, OTHER. bad: tracks that
   cannot be read, left empty in the image */
static long read_all(LPCSTR file, int *bad)
{
    static const char ask[] = "Track %d cannot be read. The disk is damaged, or this is a copy protection, which an .ADF cannot keep.\n\n"
                              "Retry: read it again.\nIgnore: leave it empty and go on.\nAbort: stop.";
    HGLOBAL g = NULL;
    HFILE f = HFILE_ERROR;
    char t[260];
    long e = dk(DK_OPEN, 2, NULL), n, k;
    DWORD t0 = GetTickCount();
    int i;
    LPSTR p;
    *bad = 0;
    n = e * 512;
    if (e == 9 || e == 18) {
        say("The disk in drive %c is a PC disk: only Amiga disks can be saved as an .ADF image.", MB_OK | MB_ICONEXCLAMATION);
        e = OTHER;
    } else if (e > 0) {
        g = GlobalAlloc(GMEM_MOVEABLE, n);
        e = g ? 0 : DKE_ERROR;
    }
    for (i = 0; i < NTRACK && !e; i++) {
        step(i, t0);
        pump(FALSE);
        if (stop()) {
            e = 1;
            break;
        }
        p = GlobalLock(g);
        while ((e = dk(DK_READ, i, p)) == DKE_ERROR) {
            wsprintf(t, ask, i + 1);
            k = MessageBox(aw_box, t, TITLE, MB_ABORTRETRYIGNORE | MB_ICONEXCLAMATION | MB_DEFBUTTON2);
            if (k == IDIGNORE) {
                for (k = 0; k < n; k++)
                    p[k] = 0;
                ++*bad;
                e = 0;
                break;
            }
            if (k != IDRETRY) {
                e = 1;
                break;
            }
        }
        if (!e && f == HFILE_ERROR)     /* (what was there stays until there is something to write) */
            f = _lcreat(file, 0);
        if (!e && (f == HFILE_ERROR || _lwrite(f, p, (UINT)n) != (UINT)n)) {
            say(f == HFILE_ERROR ? "The image file cannot be made.\n\nThe disk may be write-protected, or the image is open: eject it first." :
                "There is not enough room on the disk for the image.", MB_OK | MB_ICONEXCLAMATION);
            e = OTHER;
        }
        GlobalUnlock(g);
    }
    if (!e)
        step(NTRACK, t0);
    dk(DK_CLOSE, 0, NULL);
    if (f != HFILE_ERROR) {
        _lclose(f);
        if (e) {
            OFSTRUCT of;
            OpenFile(file, &of, OF_DELETE);
        }
    }
    if (g)
        GlobalFree(g);
    return e;
}

/* the disk that is in, if it has a name: TRUE to go on */
static BOOL erase(void)
{
    char label[64], t[200];
    unsigned long a, b;
    label[0] = 0;
    if (dk(DK_STATE, 0, NULL) || !k_sys()->volume(aw_drive, label, &a, &b) || !label[0])
        return TRUE;
    wsprintf(t, "The disk in drive %c is \"%s\".\n\nEverything on it will be erased. Do you want to go on?", aw_drive + 'A', (LPSTR)label);
    return MessageBox(aw_box, t, TITLE, MB_YESNO | MB_ICONEXCLAMATION | MB_DEFBUTTON2) == IDYES;
}

static LPCSTR base_name(LPCSTR p)
{
    LPCSTR b = p;
    for (; *p; p++)
        if (*p == '\\' || *p == ':')
            b = p + 1;
    return b;
}

/* does its boot block use the drive's own registers ($BFD100)? */
static BOOL own_drive(const BYTE _huge *p)
{
    int i;
    for (i = 12; i < 1020; i += 2)
        if (*(const DWORD _huge *)(p + i) == 0xBFD100UL)
            return TRUE;
    return FALSE;
}
/* the Amiga starts from the image, which stays in memory through the reset */
static void adf_start(HWND owner, LPCSTR file)
{
    static const char title[] = "Start Amiga from Image";
    static char t[700];
    HGLOBAL g = NULL;
    BYTE _huge *p;
    HFILE f = _lopen(file, OF_READ);
    long size = f == HFILE_ERROR ? -1 : _llseek(f, 0, 2), n;
    HCURSOR c;
    if (size != 901120L) {
        wsprintf(t, size == 1802240L ? "%s is a high density disk. Only images of 880 KB can be started from memory." :
                 "%s is not a disk image, or it is damaged.", base_name(file));
        MessageBox(owner, t, title, MB_OK | MB_ICONEXCLAMATION);
        goto out;
    }
    wsprintf(t, "The Amiga will restart from %s, without a floppy disk: a copy of it is kept in memory.\n\n"
             "Windows and all the programs will be closed: save your work in the Amiga ones first. Take out any disk that is in the drive.\n\n"
             "What the program saves on this disk is lost. Many games read the floppy drive by themselves and do not see the copy: "
             "if this one does not start, write the image to a floppy disk.\n\n"
             "To come back to Windows, press Ctrl and both Amiga keys.\n\nRestart now?", base_name(file));
    if (MessageBox(owner, t, title, MB_YESNO | MB_ICONQUESTION) != IDYES)
        goto out;
    c = SetCursor(LoadCursor(NULL, IDC_WAIT));
    g = GlobalAlloc(GMEM_FIXED, size);
    p = g ? (BYTE _huge *)GlobalLock(g) : NULL;
    _llseek(f, 0, 0);
    for (n = 0; p && n < size; n += 28160)
        if (_lread(f, (LPSTR)(p + n), 28160) != 28160)
            break;
    if (p && n >= size && ((DWORD *)p)[0] >> 8 != 0x444F53UL) {
        wsprintf(t, "%s cannot start an Amiga: it is not that kind of disk.", base_name(file));
        MessageBox(owner, t, title, MB_OK | MB_ICONEXCLAMATION);
    } else if (p && n >= size && own_drive(p)) {
        wsprintf(t, "%s works the floppy drive by itself, without the Amiga's system, so it cannot start from memory.\n\n"
                 "Write the image to a floppy disk to start it.", base_name(file));
        MessageBox(owner, t, title, MB_OK | MB_ICONEXCLAMATION);
    } else if (!p || (n >= size && k_sys()->disk(DK_RAMBOOT, 0, 0, p)))
        MessageBox(owner, "There is not enough memory. Close some programs and try again.", title, MB_OK | MB_ICONEXCLAMATION);
    else if (n < size)
        MessageBox(owner, "The image file cannot be read.", title, MB_OK | MB_ICONEXCLAMATION);
    else {
        _lclose(f);
        f = HFILE_ERROR;
        ExitWindows(EXIT_REBOOT, 0);    /* returns if a program refuses */
        k_sys()->disk(DK_RAMBOOT, 0, 0, NULL);
    }
    SetCursor(c);
    if (g)
        GlobalUnlock(g), GlobalFree(g);
out:
    if (f != HFILE_ERROR)
        _lclose(f);
}

/* mode AW_*, drive 0 or 1 */
void adf_box(HWND owner, LPCSTR file, int mode, int drive)
{
    static char t[700];
    HGLOBAL g;
    HWND top = owner;
    HFILE f = HFILE_ERROR;
    long e = 1, size;
    int spt = 11, bad = 0, y;
    BOOL done = FALSE, boot = mode == AW_BOOT;
    if (mode == AW_START) {
        adf_start(owner, file);
        return;
    }
    if (aw_box) {
        MessageBox(owner, "Another disk image is being read or written.", "Disk Image", MB_OK | MB_ICONEXCLAMATION);
        return;
    }
    aw_mode = mode, aw_drive = drive == 1;
    if (mode != AW_READ) {
        DWORD w[4];
        if (mode == AW_WRITE) {         /* open here? Two of one disk cannot be in at once */
            long d = k_sys()->disk(DK_FIND, 0, 0, (void *)file);
            if (d >= 0) {
                wsprintf(t, "%s is open in drive %c. It will be ejected first: the Amiga cannot have two equal disks in at once.",
                         base_name(file), (int)d + 'A');
                if (MessageBox(owner, t, TITLE, MB_OKCANCEL | MB_ICONINFORMATION) != IDOK)
                    return;
                if (k_sys()->disk(DK_EJECT, d, 0, NULL)) {
                    MessageBox(owner, "The image cannot be ejected.\n\nClose the Amiga programs started from it first.", TITLE,
                               MB_OK | MB_ICONEXCLAMATION);
                    return;
                }
            }
        }
        f = _lopen(file, OF_READ);
        size = f == HFILE_ERROR ? -1 : _llseek(f, 0, 2);
        spt = size == 1802240L ? 22 : 11;
        if (size < 901120L || (size > 1000000L && spt == 11)) {
            if (f != HFILE_ERROR)
                _lclose(f);
            wsprintf(t, "%s is not a disk image, or it is damaged.\n\nAn .ADF file has 901,120 bytes (1,802,240 for a high density disk).",
                     base_name(file));
            MessageBox(owner, t, TITLE, MB_OK | MB_ICONEXCLAMATION);
            return;
        }
        _llseek(f, 0, 0);               /* can it start an Amiga? */
        if (mode == AW_WRITE && !aw_drive && _lread(f, (LPSTR)w, 16) == 16)
            boot = w[0] >> 8 == 0x444F53UL && w[3];
    }
    y = mode == AW_BOOT ? 60 : 21;
    dm_begin(TITLE, 250, y + (mode == AW_READ ? 98 : 117));
    wsprintf(t, mode == AW_BOOT ? "%s cannot be opened as a disk." : mode == AW_WRITE ? "%s will be written to a floppy disk." :
             "The floppy disk will be saved as %s.", base_name(file));
    dm_item(0x82, t, ID_WHY, SS_LEFT | SS_NOPREFIX, 8, 7, 234, 9);
    if (mode == AW_BOOT)
        dm_item(0x82, "Why: it has no AmigaDOS files. It is a game or a program that starts by itself: it needs the whole "
                "Amiga, without Windows. From Memory restarts the Amiga with a copy of it, without a floppy disk; many games need a real one.", -1, SS_LEFT, 8, 21, 234, 36);
    if (mode == AW_READ)
        wsprintf(t, "What will be done:\nThe whole disk in drive %c is read into one file. The floppy disk is not changed.\n"
                 "The copy protection of some games cannot be kept in an image.", aw_drive + 'A');
    else
        wsprintf(t, "What will be done:\n1. The image is written to the floppy disk in drive %c, and each track is checked. "
                 "Everything on that disk will be ERASED.\n%s\n\n"
                 "Put in a %s disk that is not write-protected, and choose Write.", aw_drive + 'A',
                 (LPSTR)(boot ? "2. If you want, the Amiga restarts from it." : ""), (LPSTR)(spt == 22 ? "HD" : "DD (880 KB)"));
    dm_item(0x82, t, ID_TEXT, SS_LEFT, 8, y, 234, mode == AW_READ ? 43 : 62);
    y += mode == AW_READ ? 47 : 66;
    aw_bary = y + 12;
    dm_item(0x82, "", ID_STEP, SS_LEFT, 8, y, 234, 9);
    dm_item(0x80, mode == AW_READ ? "&Read" : "&Write", IDOK, BS_DEFPUSHBUTTON | WS_TABSTOP, mode == AW_BOOT ? 38 : 76, y + 30, 44, 14);
    if (mode == AW_BOOT)
        dm_item(0x80, "From &Memory", ID_MEM, BS_PUSHBUTTON | WS_TABSTOP, 92, y + 30, 66, 14);
    dm_item(0x80, "Cancel", IDCANCEL, BS_PUSHBUTTON | WS_TABSTOP, mode == AW_BOOT ? 168 : 130, y + 30, 44, 14);
    g = GlobalAlloc(GMEM_MOVEABLE, sizeof dm_buf);
    if (!g) {
        if (f != HFILE_ERROR)
            _lclose(f);
        return;
    }
    hmemcpy(GlobalLock(g), dm_buf, sizeof dm_buf);
    GlobalUnlock(g);
    aw_go = aw_cancel = aw_busy = aw_mem = FALSE;
    aw_done = -1;
    while (top && GetParent(top))
        top = GetParent(top);
    aw_box = CreateDialogIndirect(g_inst, GlobalLock(g), owner, (DLGPROC)AdfWriteProc);
    GlobalUnlock(g);
    GlobalFree(g);
    if (aw_box) {
        BOOL was = owner && !EnableWindow(owner, FALSE), wast = top && top != owner && !EnableWindow(top, FALSE);
        while (!done && !aw_cancel) {
            pump(TRUE);
            if (!aw_go || aw_cancel)
                continue;
            aw_go = FALSE;              /* (the disk may have been changed since) */
            aw_busy = TRUE;
            EnableWindow(GetDlgItem(aw_box, IDOK), FALSE);
            if (mode == AW_BOOT)
                EnableWindow(GetDlgItem(aw_box, ID_MEM), FALSE);
            if (mode == AW_READ || erase()) {
                SetFocus(GetDlgItem(aw_box, IDCANCEL));
                e = mode == AW_READ ? read_all(file, &bad) : write_all(f, spt, &bad);
                if (e == DKE_NODISK)
                    say("There is no disk in drive %c.\n\nPut one in and try again.", MB_OK | MB_ICONEXCLAMATION);
                else if (e == DKE_PROTECT)
                    say("The disk in drive %c is write-protected.\n\nMove its tab to close the hole, and choose Write.", MB_OK | MB_ICONEXCLAMATION);
                else if (e == DKE_FULL)
                    say(spt == 22 ? "This image needs a high density (HD) disk and drive." :
                        "This image needs a DD disk, and the one in drive %c is HD.\n\nUse a DD disk, or cover the hole that has no tab.",
                        MB_OK | MB_ICONEXCLAMATION);
                else if (e == DKE_INUSE)
                    say("The image file cannot be read.", MB_OK | MB_ICONEXCLAMATION);
                else if (e < 0 && e != OTHER && mode == AW_READ)
                    say("The disk in drive %c cannot be read.", MB_OK | MB_ICONEXCLAMATION);
                else if (e < 0 && e != OTHER) {
                    wsprintf(t, "Track %d cannot be written.\n\nThe floppy disk is damaged: try another one.", bad + 1);
                    MessageBox(aw_box, t, TITLE, MB_OK | MB_ICONEXCLAMATION);
                }
                done = e == 0 || e == 1;
                if (!done) {
                    aw_done = -1;
                    InvalidateRect(aw_box, NULL, TRUE);
                    SetDlgItemText(aw_box, ID_STEP, "");
                }
            }
            aw_busy = FALSE;
            EnableWindow(GetDlgItem(aw_box, IDOK), TRUE);
            if (mode == AW_BOOT)
                EnableWindow(GetDlgItem(aw_box, ID_MEM), TRUE);
            if (!done)
                SetFocus(GetDlgItem(aw_box, IDOK));
        }
        if (!e && mode == AW_READ) {
            if (bad)
                wsprintf(t, "The image has been saved as %s, but %d of its tracks could not be read and are empty: it may not work.",
                         base_name(file), bad);
            else
                wsprintf(t, "The image has been saved as %s.\n\nTo open it, take the floppy disk out first: the Amiga cannot have two equal disks in at once.",
                         base_name(file));
            MessageBox(aw_box, t, TITLE, MB_OK | (bad ? MB_ICONEXCLAMATION : MB_ICONINFORMATION));
        } else if (!e && !boot)
            say("The floppy disk is ready, and every track has been checked.", MB_OK | MB_ICONINFORMATION);
        else if (!e && say("The floppy disk is ready, and every track has been checked.\n\nDo you want to restart the Amiga now to start it? "
                      "Leave the disk in the drive. Windows and all the programs will be closed: save your work in the Amiga ones first.\n\n"
                      "To come back to Windows, take the disk out and press Ctrl and both Amiga keys.",
                      MB_YESNO | MB_ICONINFORMATION | (mode == AW_WRITE ? MB_DEFBUTTON2 : 0)) == IDYES) {
            _lclose(f);
            f = HFILE_ERROR;
            ExitWindows(EXIT_REBOOT, 0);        /* returns if a program refuses */
        }
        if (was)
            EnableWindow(owner, TRUE);
        if (wast)
            EnableWindow(top, TRUE);
        DestroyWindow(aw_box);
        aw_box = NULL;
        if (owner)
            SetActiveWindow(owner);
    }
    if (f != HFILE_ERROR)
        _lclose(f);
    if (aw_mem)
        aw_mem = FALSE, adf_start(owner, file);
}
