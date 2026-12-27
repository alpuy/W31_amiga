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

/* a command line that is a file, perhaps after /P: its quotes go (the Amiga's
   names may have blanks, and whoever starts us puts them) */
LPSTR cmd_unquote(LPSTR cmd)
{
    LPSTR p = cmd, o;
    while (*p == ' ')
        p++;
    if ((*p == '/' || *p == '-') && (p[1] | 32) == 'p')
        for (p += 2; *p == ' '; p++)
            ;
    if (*p == '"') {
        for (o = p++; *p && *p != '"'; )
            *o++ = *p++;
        *o = 0;
    }
    return cmd;
}
