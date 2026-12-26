/* apps.h - crt/apps.c: what Amiga programs ask of Workbench (sysif.h's
   apps()), in File Manager and Program Manager */
#ifndef APPS_H
#define APPS_H
#define IDM_APPS     0x7D00             /* the Tools menu's items */
#define APPS_MAX     24
UINT apps_msg(void);                    /* the list has changed */
void apps_menu(HWND frame);             /* the frame's Tools menu as it should be now */
/* files: full paths, each after a \1. FALSE: not one of the menu's */
BOOL apps_command(UINT id, LPCSTR files);
#endif
