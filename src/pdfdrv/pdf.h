/* pdf.h - PDFWRITE, the printer driver that writes .PDF files.
 *
 * The frame is w16's PostScript driver (drivers/pscript): GDI enables a
 * device of it for each printer DC, draws through Output, BitBlt,
 * ExtTextOut and StretchDIBits, and runs the job through Control. What is
 * drawn becomes a PDF 1.3 file. Device coordinates are RES dots an inch
 * from the printable area's top left corner, y down; each page's first
 * operator makes PDF's space the same.
 *
 * Every font asked for is one of the driver's: PDF's standard fonts, which
 * every viewer has (Helvetica, Times, Courier in four styles, Symbol,
 * ZapfDingbats), so that text stays text; or a TrueType font there is, put
 * in the file whole. */
#ifndef PDF_H
#define PDF_H
#include "ddk.h"
#include "devmode.h"
#include "ttpdf.h"

#define RES 300
#define MARGIN_X 72                     /* the unprintable edge, as the PostScript driver's */
#define MARGIN_Y 42

#define NTT 8                           /* and as many TrueType ones, embedded */
#define NBASE 14
#define NFONTS (NBASE + NTT)                       /* HELV + bold + 2 italic, TIMES.., COUR.., 12 Symbol, 13 Dingbats */
#define O_CATALOG 1                     /* the objects of fixed numbers */
#define O_PAGES   2
#define O_INFO    3
#define O_FONT    4                     /* to O_FONT + NFONTS - 1 */
#define O_FIRST   (O_FONT + NFONTS)

typedef struct {
    short pdType;                       /* PDEV_TYPE: not 0, a PBITMAP's */
    DEVMODE dm;
    short width, height;                /* the printable area, dots */
    char output[260], file[260];
    WORD hdc;
    short job;
    BYTE indoc, inpage, aborted, spage, band;
    short page;
    char title[64];
    /* the state last set in the page */
    BYTE clipped;
    RECT clip;
    DWORD color, scolor;                /* fill, stroke; NOCOLOR */
    short dash;
    /* scan lines waiting to be one rectangle */
    BYTE pend;
    short px0, px1, py0, py1;
    DWORD pcolor;
    /* the file */
    DWORD at;                           /* bytes written, the buffer's too */
    WORD hobj;                          /* OBJ[]: where each object is */
    short nobj, robj;
    short pfirst;                       /* the page's first object */
    DWORD stream;                       /* where the open stream's data began */
    DWORD fonts;                        /* a bit for each used */
    WORD nbuf;
    char buf[2048];
} PDEV;
typedef PDEV *LPPDEV;
#define PDEV_TYPE 0x2000
#define NOCOLOR 0xFFFFFFFFUL
typedef struct {
    DWORD at;
    WORD kind;
} OBJ;
#define OK_OTHER 0
#define OK_CONTENT 1                    /* a stretch of the page's drawing */
#define OK_IMAGE 2
#define OK_PAGE 3

typedef struct {
    short style;                        /* LS_* */
    DWORD color;
} PPEN;
typedef struct {
    short style, hatch;                 /* BS_*, HS_* */
    DWORD color;
    BYTE pat[8];                        /* 1 the background */
} PBRUSH;
typedef struct {
    FONTINFO fi;
    BYTE none[2];
    short size;                         /* the em, dots */
    short scale;                        /* across, 1/1000 of it */
    short font;                         /* 0 to NFONTS - 1 */
    BYTE oem;                           /* its characters are DOS's */
    char face[32];
} DFONT;
#define DFONT_MAGIC 0x80
#define IS_BITMAP(d) (*(short *)(d) == 0)

/* out.c */
void out_bytes(LPPDEV p, LPCSTR s, WORD n);
void out_str(LPPDEV p, LPCSTR s);
void out_int(LPPDEV p, long v);
void out_pstr(LPPDEV p, const BYTE *s, int n);
void out_color(LPPDEV p, DWORD rgb, BOOL stroke);
void out_clip(LPPDEV p, LPRECT r);
void out_scan_flush(LPPDEV p);
void out_rect(LPPDEV p, int x0, int y0, int x1, int y1, DWORD rgb);
void out_page(LPPDEV p);
short obj_new(LPPDEV p, WORD kind);
void obj_begin(LPPDEV p, short id);
void stream_begin(LPPDEV p);
void stream_end(LPPDEV p);
void doc_start(LPPDEV p);
void page_start(LPPDEV p);
void page_end(LPPDEV p);
void doc_end(LPPDEV p);
/* pdf.c */
BOOL page_need(LPPDEV p);
/* text.c */
short font_width(short font, BYTE ch);
const char *font_name(short font);
TTPDF *font_tt(short font);
/* setup.c */
#define NPAPERS 6
typedef struct {
    short id;
    const char *name;
    short w, h;                         /* points */
} PAPER;
extern const PAPER papers[];
const PAPER *paper_of(short id);
void dm_take(DEVMODE *dm, LPCSTR device, LPCSTR port, const DEVMODE *in);
BOOL pdf_ask(char *path, LPCSTR title); /* the file's name asked for */
void pdf_done(LPCSTR path, BOOL ok);

short WINAPI OpenJob(LPSTR output, LPSTR title, WORD hdc);
short WINAPI StartSpoolPage(short job);
short WINAPI EndSpoolPage(short job);
short WINAPI WriteSpool(short job, LPSTR data, short n);
short WINAPI CloseJob(short job);
short WINAPI DeleteJob(short job, short flags);
int WINAPI lstrlen(LPCSTR s);
LPSTR WINAPI lstrcpy(LPSTR d, LPCSTR s);
WORD WINAPI _lread(int h, LPVOID b, WORD n);
int WINAPI _lopen(LPCSTR s, int m);
int WINAPI _lclose(int h);
long WINAPI _llseek(int h, long at, int from);
int WINAPI lstrcmpi(LPCSTR a, LPCSTR b);
WORD WINAPI GlobalAlloc(WORD f, DWORD n);
WORD WINAPI GlobalReAlloc(WORD h, DWORD n, WORD f);
LPVOID WINAPI GlobalLock(WORD h);
BOOL WINAPI GlobalUnlock(WORD h);
WORD WINAPI GlobalFree(WORD h);
WORD WINAPI dmBitBlt(LPVOID, short, short, LPVOID, short, short, short, short, DWORD, LPVOID, LPDRAWMODE);
WORD WINAPI dmOutput(LPVOID, WORD, WORD, LPPOINT, LPVOID, LPVOID, LPDRAWMODE, LPRECT);
DWORD WINAPI dmPixel(LPVOID, short, short, DWORD, LPDRAWMODE);
WORD WINAPI dmScanLR(LPVOID, short, short, DWORD, WORD);
DWORD WINAPI dmColorInfo(LPVOID, DWORD, DWORD *);
DWORD WINAPI dmRealizeObject(LPVOID, short, LPVOID, LPVOID, LPVOID);
WORD WINAPI dmEnumObj(LPVOID, WORD, FARPROC, LPVOID);
DWORD WINAPI dmExtTextOut(LPVOID, short, short, LPRECT, LPCSTR, short, LPFONTINFO, LPDRAWMODE, LPTEXTXFORM, LPSHORT, LPRECT, WORD);
WORD WINAPI dmGetCharWidth(LPVOID, LPSHORT, WORD, WORD, LPFONTINFO, LPDRAWMODE, LPTEXTXFORM);
#endif
