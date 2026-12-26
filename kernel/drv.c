/* drv.c - what w16's modules ask of the ones with nothing behind them
   here (COMM), and small KERNEL functions. */
#include "kern.h"
#include "dosapi.h"
BOOL lh_init(WORD, WORD, WORD);
WORD gdi_ahincr = 1;
int WINAPI C_INICOM(void *p) { return -2; }          /* IE_... no such device */
int WINAPI C_SETCOM(void *p) { return -1; }
int WINAPI C_SETQUE(int c, void *q) { return -1; }
int WINAPI C_RECCOM(int c) { return 0; }
int WINAPI C_SNDCOM(int c, int ch) { return -1; }
int WINAPI C_CTX(int c, int ch) { return -1; }
int WINAPI C_TRMCOM(int c) { return 0; }
int WINAPI C_STACOM(int c, void *s) { return 0; }
long WINAPI C_CEXTFCN(int c, int f) { return 0; }
int WINAPI C_CFLUSH(int c, int q) { return 0; }
void *WINAPI C_CEVT(int c, int m) { return 0; }
int WINAPI C_CEVTGET(int c, int m) { return 0; }
int WINAPI C_CSETBRK(int c) { return -1; }
int WINAPI C_CCLRBRK(int c) { return -1; }
void *WINAPI C_GETDCB(int c) { return 0; }
void keybd_event_entry(void) {}
void mouse_event_entry(void) {}
struct sysif *k_sys(void) { return sys; }
WORD dos_free(WORD drive, DWORD *total, DWORD *free_)
{
    char l[32];
    unsigned long t = 0, f = 0;
    if (!sys->volume((long)drive, l, &t, &f)) { *total = *free_ = 0; return 1; }
    *total = t, *free_ = f;
    return 0;
}
WORD dos_label(WORD drive, LPSTR b)
{
    char l[32];
    unsigned long t, f;
    b[0] = 0;
    if (!sys->volume((long)drive, l, &t, &f)) return 1;
    lstrcpyn(b, l, 12);
    return 0;
}
WORD dos_setattr(LPCSTR n, WORD a) { char p[200]; full_path(n, p); return (WORD)sys->setattr(p, a); }
/* a file's date and time by its name; 0xFFFF none */
WORD dos_ftime(LPCSTR n, WORD *date, WORD *time)
{
    SYSFIND f;
    if (k_getattr(n, &f) == 0xFFFF) return 2;
    *date = (WORD)f.date, *time = (WORD)f.time;
    return 0;
}

BOOL WINAPI LocalInit(UINT sel, UINT start, UINT end) { return lh_init(sel, start, end); }
int WINAPI AnyPopup(void) { return 0; }
