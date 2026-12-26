/* dlgmem.h - a dialog made in memory, for the port's own boxes (the
   others come with w16's resources). Units and styles as in an .RC file. */
#ifndef DLGMEM_H
#define DLGMEM_H
static BYTE dm_buf[1400];
static BYTE *dm_p;
static void dm_w(int v) { *(WORD *)dm_p = (WORD)v; dm_p += 2; }
static void dm_s(LPCSTR s) { while ((*dm_p++ = (BYTE)*s++) != 0) ; }
static void dm_begin(LPCSTR title, int cx, int cy)
{
    dm_p = dm_buf;
    *(DWORD *)dm_p = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | DS_SETFONT | WS_VISIBLE;
    dm_p += 4;
    *dm_p++ = 0;
    dm_w(20), dm_w(24), dm_w(cx), dm_w(cy);
    dm_s(""), dm_s(""), dm_s(title);
    dm_w(8), dm_s("Helv");
}
/* cls: 0x80 button, 0x81 edit, 0x82 static */
static void dm_item(int cls, LPCSTR text, int id, DWORD style, int x, int y, int cx, int cy)
{
    dm_buf[4]++;
    dm_w(x), dm_w(y), dm_w(cx), dm_w(cy), dm_w(id);
    *(DWORD *)dm_p = WS_CHILD | WS_VISIBLE | style;
    dm_p += 4;
    *dm_p++ = (BYTE)cls;
    dm_s(text);
    *dm_p++ = 0;
}
#define DM_LABEL(t, x, y, cx) dm_item(0x82, t, -1, SS_LEFT, x, y, cx, 10)
#define DM_EDIT(id, x, y, cx) dm_item(0x81, "", id, WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, x, y, cx, 12)
#endif
