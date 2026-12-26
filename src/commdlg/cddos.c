/* cddos.c - the dialogs' DOS calls, on KERNEL's (dosapi.h). */
#include <windows.h>
#include "dosapi.h"
static int last;
int cd_err(void) { return last; }
int cd_getdrive(void) { return dos_getdrive(); }
void cd_setdrive(int d) { dos_setdrive(d); }
BOOL cd_chdir(LPCSTR p) { last = dos_chdir(p); return last == 0; }
BOOL cd_getcwd(int d, LPSTR b)
{
    if (d && !GetDriveType(d - 1)) { last = 15; return FALSE; }
    last = 0;
    dos_getcwd(d, b);
    return TRUE;
}
int cd_findfirst(LPCSTR s, int a, LPVOID dta) { dos_setdta(dta); return last = dos_findfirst(s, a); }
int cd_findnext(LPVOID dta) { dos_setdta(dta); return last = dos_findnext(); }
int cd_getattr(LPCSTR p) { SYSFIND f; WORD a = k_getattr(p, &f); last = a == 0xFFFF ? 2 : 0; return (int)a; }
int cd_creat_new(LPCSTR p)
{
    HFILE f;
    if (cd_getattr(p) != -1) return last = 80;
    f = _lcreat(p, 0);
    if (f == HFILE_ERROR) return last = 5;
    _lclose(f);
    return last = 0;
}
void cd_delete(LPCSTR p) { dos_unlink(p); }
int cd_open_test(LPCSTR p, int m)
{
    HFILE f = _lopen(p, m & 3);
    if (f == HFILE_ERROR) return last = 2;
    _lclose(f);
    return last = 0;
}
