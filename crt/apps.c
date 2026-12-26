/* apps.c - the Tools menu: the items that Amiga programs add to Workbench's
   menu of that name (AppMenuItem). There is one only while there are items */
#include <windows.h>
#include "dosapi.h"
#include "apps.h"

static HMENU tools;
static long serial[APPS_MAX];

UINT apps_msg(void)
{
    static UINT m;
    if (!m)
        m = RegisterWindowMessage("W31AmigaApps");
    return m;
}

static int place(HMENU bar)
{
    int i, n = GetMenuItemCount(bar);
    for (i = 0; i < n; i++)
        if (tools && GetSubMenu(bar, i) == tools)
            return i;
    return -1;
}

void apps_menu(HWND frame)
{
    HMENU bar = GetMenu(frame);
    SYSAPP a;
    long i;
    int n = 0, at;
    char t[70];
    if (!bar)
        return;
    at = place(bar);
    if (at >= 0)
        DeleteMenu(bar, at, MF_BYPOSITION);
    tools = NULL;
    for (i = 0; n < APPS_MAX && k_sys()->apps(AP_GET, i, &a, 0); i++) {
        LPSTR o = t, s;
        if (a.kind != AK_MENU)
            continue;
        if (!tools && !(tools = CreatePopupMenu()))
            return;
        for (s = a.text; *s && o < t + 66; s++) {
            if (*s == '&')
                *o++ = '&';
            *o++ = *s;
        }
        *o = 0;
        serial[n] = a.serial;
        AppendMenu(tools, MF_STRING, IDM_APPS + n++, t);
    }
    if (tools) {                        /* after Help: the others keep their places */
        int k = GetMenuItemCount(bar);
        while (k > 0 && !GetSubMenu(bar, k - 1))
            k--;                        /* (a maximised child's button) */
        InsertMenu(bar, k, MF_BYPOSITION | MF_POPUP, (UINT)tools, "Too&ls");
    }
    DrawMenuBar(frame);
}

BOOL apps_command(UINT id, LPCSTR files)
{
    if (id < IDM_APPS || id >= IDM_APPS + APPS_MAX)
        return FALSE;
    if (!tools || k_sys()->apps(AP_SEND, serial[id - IDM_APPS], (void *)files, 0))
        MessageBeep(0);
    return TRUE;
}
