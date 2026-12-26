/* dosfn.c - the DOS functions w16's start.asm and winfile/dosfn.asm gave
   Program Manager and File Manager, on KERNEL's (dosapi.h; its own dos_*
   go by K_dos_* here: they take other arguments). */
#include <windows.h>
#define dos_chdir K_dos_chdir
#define dos_setdrive K_dos_setdrive
#define dos_findfirst K_dos_findfirst
#define dos_findnext K_dos_findnext
#define dos_getcwd K_dos_getcwd
#define dos_getdrive K_dos_getdrive
#define dos_mkdir K_dos_mkdir
#define dos_rmdir K_dos_rmdir
#define dos_unlink K_dos_unlink
#define dos_rename K_dos_rename
#define dos_setattr K_dos_setattr
#include "dosapi.h"
#undef dos_chdir
#undef dos_setdrive
#undef dos_findfirst
#undef dos_findnext
#undef dos_getcwd
#undef dos_getdrive
#undef dos_mkdir
#undef dos_rmdir
#undef dos_unlink
#undef dos_rename
#undef dos_setattr
int dos_chdir(LPCSTR p) { return K_dos_chdir(p) ? -1 : 0; }
int dos_setdrive(int d) { K_dos_setdrive(d); return 26; }
int dos_findfirst(LPCSTR s, int a, void *d) { dos_setdta(d); return K_dos_findfirst(s, a) ? -1 : 0; }
int dos_findnext(void *d) { dos_setdta(d); return K_dos_findnext() ? -1 : 0; }
int dos_getdrive(void) { return K_dos_getdrive(); }
int dos_drivetype(int d)
{
    UINT t = GetDriveType(d - 1);
    return t == 0 || t == 1 ? -1 : t == DRIVE_REMOVABLE ? 0 : t == DRIVE_FIXED ? 1 : 2;
}
int dos_getcwd(int d, LPSTR b)
{
    if (d && dos_drivetype(d) < 0) return -1;
    K_dos_getcwd(d, b);
    return 0;
}
int dos_freespace(int d, DWORD *f, DWORD *t) { return dos_free(d - 1, t, f) ? -1 : 0; }
long dos_freeclusters(int d, unsigned *cl)
{
    DWORD t, f;
    if (dos_free(d - 1, &t, &f)) return -1;
    *cl = 512;
    return (long)(f >> 9);
}
int dos_mkdir(LPCSTR p) { return K_dos_mkdir(p); }
int dos_rmdir(LPCSTR p) { return K_dos_rmdir(p); }
int dos_unlink(LPCSTR p) { return K_dos_unlink(p); }
int dos_rename(LPCSTR a, LPCSTR b) { return K_dos_rename(a, b); }
int dos_getattr(LPCSTR p) { SYSFIND f; return (int)k_getattr(p, &f); }
int dos_setattr(LPCSTR p, int a) { return K_dos_setattr(p, a); }
int dos_open(LPCSTR p, int m) { return _lopen(p, m & 3); }
int dos_create(LPCSTR p, int a) { return _lcreat(p, a); }
int dos_read(int h, void *b, unsigned n) { return (int)_lread(h, b, n); }
int dos_write(int h, const void *b, unsigned n) { return (int)_lwrite(h, b, n); }
void dos_close(int h) { _lclose(h); }
DWORD dos_getftime(int h) { return ((DWORD)((dos_year() - 1980) << 9 | (dos_md() >> 8) << 5 | (dos_md() & 0xFF)) << 16) | (WORD)((dos_hm() >> 8) << 11 | (dos_hm() & 0xFF) << 5); }
void dos_setftime(int h, DWORD t) {}
int bios_disk(WORD *r) { r[5] = 1; return -1; }         /* no BIOS: DF0: is formatted with AmigaDOS */
int dos_fcb(int fn, void *x) { return 0xFF; }
int dos_bootdrive(void) { return 3; }
int dos_devtype(int d) { return -1; }
