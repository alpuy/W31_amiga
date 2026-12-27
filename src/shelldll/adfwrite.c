/* adfwrite.c - an .ADF that is not an AmigaDOS disk (a game or a program that
   starts by itself): why it cannot be opened, and writing it to a real floppy
   disk to start the Amiga from. One box: what will be done, then how far it is */
#include "shell.h"
#include "sysif.h"
#include "dlgmem.h"
struct sysif *k_sys(void);

#define ID_TEXT  101
#define ID_STEP  102
#define ID_WHY   105
#define NTRACK   160
#define TITLE    "Write Disk Image"

static HWND aw_box;
static BOOL aw_go, aw_cancel, aw_busy;
static int aw_done = -1;                /* tracks written; -1: no bar */

static long dk(int op, long arg, void *buf) { return k_sys()->disk(op, 0, arg, buf); }

/* how far it is: a frame, blue from the left */
static void bar(HWND h, HDC dc)
{
    RECT r;
    HBRUSH b;
    int x;
    if (aw_done < 0)
        return;
    r.left = 8, r.top = 129, r.right = 242, r.bottom = 139;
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
    wsprintf(t, "Writing and checking track %d of %d (%d%%).%s", n < NTRACK ? n + 1 : NTRACK, NTRACK, n * 100 / NTRACK, (LPSTR)l);
    SetDlgItemText(aw_box, ID_STEP, t);
    aw_done = n;
    dc = GetDC(aw_box);
    bar(aw_box, dc);
    ReleaseDC(aw_box, dc);
    UpdateWindow(aw_box);
}

static int say(LPCSTR t, UINT flags) { return MessageBox(aw_box, t, TITLE, flags); }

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
        if (aw_cancel) {
            aw_cancel = FALSE;
            if (say("Stop writing?\n\nThe floppy disk will not be usable until it is written or formatted again.",
                    MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES) {
                e = 1;
                break;
            }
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

/* the disk that is in, if it has a name: TRUE to go on */
static BOOL erase(void)
{
    char label[64], t[200];
    unsigned long a, b;
    label[0] = 0;
    if (dk(DK_STATE, 0, NULL) || !k_sys()->volume(0, label, &a, &b) || !label[0])
        return TRUE;
    wsprintf(t, "The disk in drive A is \"%s\".\n\nEverything on it will be erased. Do you want to go on?", (LPSTR)label);
    return say(t, MB_YESNO | MB_ICONEXCLAMATION | MB_DEFBUTTON2) == IDYES;
}

void adf_write(HWND owner, LPCSTR file)
{
    static char t[700];
    LPCSTR b = file, p;
    HGLOBAL g;
    HWND top = owner;
    HFILE f = _lopen(file, OF_READ);
    long size = f == HFILE_ERROR ? -1 : _llseek(f, 0, 2), e = 1;
    int spt = size == 1802240L ? 22 : 11, bad = 0;
    BOOL done = FALSE;
    for (p = file; *p; p++)
        if (*p == '\\' || *p == ':')
            b = p + 1;
    if (size < 901120L || (size > 1000000L && spt == 11) || aw_box) {
        if (f != HFILE_ERROR)
            _lclose(f);
        wsprintf(t, aw_box ? "Another disk image is being written." :
                 "%s is not a disk image, or it is damaged.\n\nAn .ADF file has 901,120 bytes (1,802,240 for a high density disk).", b);
        MessageBox(owner, t, TITLE, MB_OK | MB_ICONEXCLAMATION);
        return;
    }
    dm_begin(TITLE, 250, 168);
    wsprintf(t, "%s cannot be opened as a disk.", b);
    dm_item(0x82, t, ID_WHY, SS_LEFT | SS_NOPREFIX, 8, 7, 234, 9);
    dm_item(0x82, "Why: it has no AmigaDOS files. It is a game or a program that starts by itself: it needs the whole "
            "Amiga, without Windows, and usually a real floppy disk.", -1, SS_LEFT, 8, 21, 234, 27);
    wsprintf(t, "What will be done:\n1. The image is written to the floppy disk in drive A, and each track is checked. "
             "Everything on that disk will be ERASED.\n2. If you want, the Amiga restarts from it.\n\n"
             "Put in a %s disk that is not write-protected, and choose Write.", (LPSTR)(spt == 22 ? "HD" : "DD (880 KB)"));
    dm_item(0x82, t, ID_TEXT, SS_LEFT, 8, 51, 234, 62);
    dm_item(0x82, "", ID_STEP, SS_LEFT, 8, 117, 234, 9);
    dm_item(0x80, "&Write", IDOK, BS_DEFPUSHBUTTON | WS_TABSTOP, 76, 147, 44, 14);
    dm_item(0x80, "Cancel", IDCANCEL, BS_PUSHBUTTON | WS_TABSTOP, 130, 147, 44, 14);
    g = GlobalAlloc(GMEM_MOVEABLE, sizeof dm_buf);
    if (!g) {
        _lclose(f);
        return;
    }
    hmemcpy(GlobalLock(g), dm_buf, sizeof dm_buf);
    GlobalUnlock(g);
    aw_go = aw_cancel = aw_busy = FALSE;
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
            if (erase()) {
                SetFocus(GetDlgItem(aw_box, IDCANCEL));
                e = write_all(f, spt, &bad);
                if (e == DKE_NODISK)
                    say("There is no disk in drive A.\n\nPut one in and choose Write.", MB_OK | MB_ICONEXCLAMATION);
                else if (e == DKE_PROTECT)
                    say("The disk in drive A is write-protected.\n\nMove its tab to close the hole, and choose Write.", MB_OK | MB_ICONEXCLAMATION);
                else if (e == DKE_FULL)
                    say(spt == 22 ? "This image needs a high density (HD) disk and drive." :
                        "This image needs a DD disk, and the one in drive A is HD.\n\nUse a DD disk, or cover the hole that has no tab.",
                        MB_OK | MB_ICONEXCLAMATION);
                else if (e == DKE_INUSE)
                    say("The image file cannot be read.", MB_OK | MB_ICONEXCLAMATION);
                else if (e < 0) {
                    wsprintf(t, "Track %d cannot be written.\n\nThe floppy disk is damaged: try another one.", bad + 1);
                    say(t, MB_OK | MB_ICONEXCLAMATION);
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
            if (!done)
                SetFocus(GetDlgItem(aw_box, IDOK));
        }
        if (!e && say("The floppy disk is ready, and every track has been checked.\n\nDo you want to restart the Amiga now to start it? "
                      "Leave the disk in the drive. Windows and all the programs will be closed: save your work in the Amiga ones first.\n\n"
                      "To come back to Windows, take the disk out and press Ctrl and both Amiga keys.",
                      MB_YESNO | MB_ICONINFORMATION) == IDYES) {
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
}
