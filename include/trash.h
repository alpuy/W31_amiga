/* trash.h - crt/trash.c, in File Manager and Program Manager */
#ifndef TRASH_H
#define TRASH_H
/* the Trashcan for a file (root, 260): FALSE when it has none (floppies,
   the RAM disk) or is in it already */
BOOL trash_for(LPCSTR path, LPSTR root);
/* path to the Trashcan: 0 done, to (260) its place there */
int trash_put(LPCSTR path, LPSTR to);
/* the box with what is there. TRUE: something has changed */
BOOL trash_box(HWND owner, HINSTANCE inst);
#endif
