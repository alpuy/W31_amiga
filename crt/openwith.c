/* openwith.c - a program started with the files dropped on it. An Amiga
   program with an icon gets them as Workbench gives them (WBStartup), one
   without as a command's words; one of Windows' in its command line, by
   their DOS names (which the caller gives). */
#include <windows.h>
#include "dosapi.h"
#include "openwith.h"

static LPCSTR last_name(LPCSTR p)
{
    LPCSTR b = p;
    for (; *p; p++)
        if (*p == '\\' || *p == ':')
            b = p + 1;
    return b;
}

int openwith_kind(LPCSTR path)
{
    BYTE b[40];
    LPCSTR n = last_name(path), e = NULL;
    long h, r;
    for (; *n; n++)
        if (*n == '.')
            e = n;
    b[0] = b[1] = b[2] = b[3] = 0;
    h = k_sys()->open(path, 0);
    if (h == -1)
        return OW_NO;
    r = k_sys()->read(h, b, sizeof b);
    k_sys()->close(h);
    if (r < 4)
        return OW_NO;
    if (b[0] == 0 && b[1] == 0 && b[2] == 3 && b[3] == 0xF3)
        /* Windows' are of the same format, "W68A" in them (kern2.c's
           load_image) */
        return r == sizeof b && b[36] == 'W' && b[37] == '6' && b[38] == '8' && b[39] == 'A' ? OW_WINDOWS
                                                                                            : OW_AMIGA;
    return e && !lstrcmpi(e, ".EXE") ? OW_WINDOWS : OW_NO;
}

/* the name as the disk has it */
static void real_name(LPCSTR path, LPSTR out, int n)
{
    SYSFIND f;
    lstrcpyn(out, k_sys()->stat(path, &f) ? (LPCSTR)f.real : last_name(path), n);
}

BOOL openwith_start(HWND owner, LPCSTR prog, int kind, LPCSTR list, BOOL ask)
{
    char t[420], a[112], b[112], dir[260];
    HGLOBAL h;
    LPSTR cmd, o;
    LPCSTR p;
    int n = 0, i;
    long e;
    for (p = list; *p; p++)
        n += *p == 0x1C;
    if (!n)
        return FALSE;
    for (i = 0; list[i] != 0x1C && i < 259; i++)
        dir[i] = list[i];
    dir[i] = 0;
    real_name(prog, a, sizeof a);
    i = lstrlen(a);
    if (i > 5 && !lstrcmpi(a + i - 5, ".info"))
        a[i - 5] = 0;                   /* an icon: its program's name */
    real_name(dir, b, sizeof b);
    if (ask) {
        if (n == 1)
            wsprintf(t, "Do you want to open \"%s\" with \"%s\"?", (LPSTR)b, (LPSTR)a);
        else
            wsprintf(t, "Do you want to open the %d selected files with \"%s\"?", n, (LPSTR)a);
        if (MessageBox(owner, t, "Open With", MB_YESNO | MB_ICONQUESTION) != IDYES)
            return FALSE;
    }
    /* the first file's directory is the program's */
    i = (int)(last_name(dir) - (LPCSTR)dir);
    dir[i > 3 ? i - 1 : i] = 0;
    h = GlobalAlloc(GMEM_MOVEABLE, (DWORD)lstrlen(prog) + lstrlen(list) + 8);
    if (!h)
        return FALSE;
    cmd = o = (LPSTR)GlobalLock(h);
    if (kind == OW_WINDOWS) {
        lstrcpy(o, prog);
        o += lstrlen(o);
    }
    for (p = list; *p; ) {
        *o++ = kind == OW_WINDOWS ? ' ' : 1;
        while (*p != 0x1C)
            *o++ = *p++;
        p++;
    }
    *o = 0;
    if (kind == OW_WINDOWS)
        e = WinExec(cmd, SW_SHOWNORMAL), e = e >= 32 ? 0 : e ? e : 8;
    else
        e = k_sys()->exec(prog, cmd, dir);
    GlobalUnlock(h);
    GlobalFree(h);
    if (e) {
        wsprintf(t, e == 8 ? "There is not enough memory, or too many programs are running, to start \"%s\"."
                           : "\"%s\" cannot open files.", (LPSTR)a);
        MessageBox(owner, t, "Open With", MB_OK | MB_ICONEXCLAMATION);
        return FALSE;
    }
    return TRUE;
}
