/* openwith.h - files dropped on a program: it is started with them, as
   Workbench does with an icon dropped on another (File Manager's lists,
   Program Manager's icons). crt/openwith.c */
#ifndef OPENWITH_H
#define OPENWITH_H
#define OW_NO       1                   /* not a program */
#define OW_WINDOWS  2
#define OW_AMIGA    3
int  openwith_kind(LPCSTR path);
/* ask: "Are you sure...?" first. list: full paths, each ended by 1Ch */
BOOL openwith_start(HWND owner, LPCSTR prog, int kind, LPCSTR list, BOOL ask);
#endif
