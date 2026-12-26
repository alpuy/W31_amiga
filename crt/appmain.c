/* appmain.c - a Windows program's start-up: its message queue, WinMain. */
#include <windows.h>
extern const void **w68_api;
const void **w68_api;
int WINAPI InitApp(HINSTANCE);
int PASCAL WinMain(HINSTANCE, HINSTANCE, LPSTR, int);
HINSTANCE _hInstance;
LPSTR _lpCmdLine;
extern WORD w68_ds, w68_hinst;
extern unsigned char *w68_dsbase;
int app_main(HINSTANCE h, HINSTANCE prev, LPSTR cmd, int show)
{
    _hInstance = w68_hinst = h;
    _lpCmdLine = cmd;
    w68_dsbase = mk_fp(w68_ds, 0);
    U_INITAPP(h);
    return WinMain(h, prev, cmd, show);
}
