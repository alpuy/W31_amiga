/* pdfview.h - PDF Viewer's window part (16-bit int) */
#ifndef PDFVIEW_H
#define PDFVIEW_H
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include "dosapi.h"
#include "pdfcore.h"
#ifndef DOS_PATH
#define DOS_PATH 260
#endif
#define APP "PDF Viewer"
extern HINSTANCE hinst;
extern HWND hmain;
extern char docname[DOS_PATH];
extern long page, docpages;
extern BOOL (*tick_hook)(long percent);         /* while printing: TRUE stops */
void fonts_free(void);
long px_room(long more);
void print_doc(void);
LPSTR basename(LPSTR p);
int say(LPCSTR text, int flags);
LPCSTR why(long err);
#endif
