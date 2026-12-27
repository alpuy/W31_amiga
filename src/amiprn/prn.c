/* prn.c - AMIGAPRN, the driver of the printer chosen in the Amiga's
 * Printer preferences (printer.device).
 *
 * GDI plays each page in bands (RC_BANDING). A band is a bitmap like the
 * display's, 16 colours, that everything is drawn into by GDI's brute
 * functions; finished, it goes to printer.device as a piece of a screen
 * would, which turns it into what the printer has: its colours, greys or
 * black. The device's dots are the printer's own.
 *
 * On a landscape page a band is a column of it, turned as it is sent. */
#include "ddk.h"
#include "../pdfdrv/devmode.h"
#include "sysif.h"

typedef struct {
    short id;
    const char *name;
    short w, h;
} PAPER;
const PAPER *paper_of(short id);
void dm_take(DEVMODE *dm, LPCSTR device, LPCSTR port, const DEVMODE *in);

int WINAPI lstrlen(LPCSTR s);
WORD WINAPI GlobalAlloc(WORD f, DWORD n);
LPVOID WINAPI GlobalLock(WORD h);
BOOL WINAPI GlobalUnlock(WORD h);
WORD WINAPI GlobalFree(WORD h);
int WINAPI MessageBox(WORD h, LPCSTR text, LPCSTR title, WORD f);
WORD WINAPI GetActiveWindow(void);
BOOL WINAPI QueryAbort(WORD hdc, int err);
void WINAPI Yield(void);
WORD WINAPI dmBitBlt(LPVOID, short, short, LPVOID, short, short, short, short, DWORD, LPVOID, LPDRAWMODE);
WORD WINAPI dmOutput(LPVOID, WORD, WORD, LPPOINT, LPVOID, LPVOID, LPDRAWMODE, LPRECT);
DWORD WINAPI dmPixel(LPVOID, short, short, DWORD, LPDRAWMODE);
WORD WINAPI dmScanLR(LPVOID, short, short, DWORD, WORD);
DWORD WINAPI dmColorInfo(LPVOID, DWORD, DWORD *);
DWORD WINAPI dmRealizeObject(LPVOID, short, LPVOID, LPVOID, LPVOID);
WORD WINAPI dmEnumObj(LPVOID, WORD, FARPROC, LPVOID);
DWORD WINAPI dmExtTextOut(LPVOID, short, short, LPRECT, LPCSTR, short, LPFONTINFO, LPDRAWMODE, LPTEXTXFORM, LPSHORT, LPRECT, WORD);
WORD WINAPI dmGetCharWidth(LPVOID, LPSHORT, WORD, WORD, LPFONTINFO, LPDRAWMODE, LPTEXTXFORM);

#define NEWFRAME 1
#define ABORTDOC 2
#define NEXTBAND 3
#define FLUSHOUTPUT 6
#define DRAFTMODE 7
#define QUERYESCSUPPORT 8
#define SETABORTPROC 9
#define STARTDOC 10
#define ENDDOC 11
#define GETPHYSPAGESIZE 12
#define GETPRINTINGOFFSET 13
#define GETSCALINGFACTOR 14
#define SETCOPYCOUNT 17
#define BANDINFO 24
#define SP_ERROR (-1)
#define SP_APPABORT (-2)
#define SP_OUTOFMEMORY (-5)

#define SIDE 18                         /* margins left and right, 1/72 inch */
#define FOOT 36
#define BANDMEM 130000L

typedef struct {
    short pdType;                       /* PDEV_TYPE */
    DEVMODE dm;
    short width, height, resx, resy;    /* as drawn on */
    short cols, lines;                  /* as printed: across, down */
    short rows;                         /* lines a band has */
    WORD hdc;
    BYTE indoc, aborted, band;
    short top;                          /* the band's first line */
    short ox, oy;                       /* where its bitmap is on the page */
    WORD hmem, hturn;
    LPBYTE turn;                        /* landscape: the band turned */
    PBITMAP bm;
} PDEV;
typedef PDEV *LPPDEV;
#define PDEV_TYPE 0x2000
#define IS_BITMAP(d) (*(short *)(d) == 0)

static SYSPRINTER info;
static unsigned long info_at;

/* the printer there is; asked again when it may have been changed */
static BOOL printer(void)
{
    unsigned long now = sys->ticks();
    if (!info_at || now - info_at > 10000) {
        info.xdpi = info.ydpi = 180, info.maxx = 0, info.rows = 1;
        info.error = sys->printer(PR_INFO, &info);
        info_at = sys->ticks() | 1;
        if (info.rows < 1)
            info.rows = 1;
        if (info.xdpi < 30 || info.ydpi < 30 || info.xdpi > 1440 || info.ydpi > 1440)
            info.xdpi = info.ydpi = 180;
    }
    return !info.error;
}
void prn_res(short *x, short *y)
{
    printer();
    *x = (short)info.xdpi, *y = (short)info.ydpi;
}

static void clear(void *p, WORD n) { BYTE *b = p; while (n--) *b++ = 0; }

/* the page's size, from the paper and the printer's dots. Of a very fine
   printer only so many are used that a band has some height */
static void area(LPPDEV p)
{
    const PAPER *pp = paper_of(p->dm.dmPaperSize);
    long w, h;
    printer();
    w = (pp->w - 2 * SIDE) * info.xdpi / 72, h = (pp->h - FOOT) * info.ydpi / 72;
    if (info.maxx > 100 && w > info.maxx)
        w = info.maxx;
    if (w > 16000)
        w = 16000;
    if (h > 24000)
        h = 24000;
    p->cols = (short)w, p->lines = (short)h;
    if (p->dm.dmOrientation == DMORIENT_LANDSCAPE)
        p->width = (short)h, p->height = (short)w, p->resx = (short)info.ydpi, p->resy = (short)info.xdpi;
    else
        p->width = (short)w, p->height = (short)h, p->resx = (short)info.xdpi, p->resy = (short)info.ydpi;
}

static void gdiinfo(GDIINFO *g, LPPDEV p)
{
    short rx = p->resx, ry = p->resy;
    long a = (long)rx * rx + (long)ry * ry, v = rx + ry;
    int i;
    clear(g, sizeof *g);
    g->dpVersion = 0x030A;
    g->dpTechnology = 2;                /* DT_RASPRINTER */
    g->dpHorzSize = (short)((p->width * 254L + rx * 5L) / (rx * 10L));
    g->dpVertSize = (short)((p->height * 254L + ry * 5L) / (ry * 10L));
    g->dpHorzRes = p->width;
    g->dpVertRes = p->height;
    g->dpBitsPixel = 1;
    g->dpPlanes = 4;
    g->dpNumBrushes = -1;
    g->dpNumPens = 80;
    g->dpNumColors = 16;
    g->dpDEVICEsize = sizeof(PDEV);
    g->dpLines = 0x0002 | 0x0020;       /* LC_POLYLINE | LC_STYLED */
    g->dpPolygonals = 0x0008;           /* PC_SCANLINE */
    g->dpText = 0x0004 | 0x2000;        /* TC_CP_STROKE | TC_RA_ABLE */
    g->dpClip = 1;                      /* CP_RECTANGLE */
    /* RC_BITBLT RC_BANDING RC_BITMAP64 RC_GDI20_OUTPUT RC_BIGFONT */
    g->dpRaster = 0x0001 | 0x0002 | 0x0008 | 0x0010 | 0x0400;
    g->dpAspectX = rx;
    g->dpAspectY = ry;
    for (i = 0; i < 12; i++)
        v = (v + a / v) / 2;            /* the hypotenuse */
    g->dpAspectXY = (short)v;
    g->dpStyleLen = g->dpAspectXY / 7;
    g->dpMLoWin.x = g->dpMLoWin.y = 254;
    g->dpMHiWin.x = g->dpMHiWin.y = 2540;
    g->dpELoWin.x = g->dpELoWin.y = 100;
    g->dpEHiWin.x = g->dpEHiWin.y = 1000;
    g->dpTwpWin.x = g->dpTwpWin.y = 1440;
    g->dpMLoVpt.x = g->dpMHiVpt.x = g->dpELoVpt.x = g->dpEHiVpt.x = g->dpTwpVpt.x = rx;
    g->dpMLoVpt.y = g->dpMHiVpt.y = g->dpELoVpt.y = g->dpEHiVpt.y = g->dpTwpVpt.y = -ry;
    g->dpLogPixelsX = rx;
    g->dpLogPixelsY = ry;
    g->dpDCManage = 0x0001;             /* a device for each DC */
}

WORD EXPORT Enable(LPVOID dev, WORD style, LPCSTR device, LPCSTR output, LPVOID init)
{
    static PDEV tmp;
    LPPDEV p = style & 1 ? &tmp : (LPPDEV)dev;
    clear(p, sizeof *p);
    p->pdType = PDEV_TYPE;
    dm_take(&p->dm, device, output, (const DEVMODE *)init);
    area(p);
    p->bm.bmWidth = 8;                  /* (no bits yet: for pens and brushes) */
    p->bm.bmHeight = 1;
    p->bm.bmWidthBytes = 2;
    p->bm.bmPlanes = 4;
    p->bm.bmBitsPixel = 1;
    if (style & 1) {
        gdiinfo((GDIINFO *)dev, p);
        return sizeof(GDIINFO);
    }
    return 1;
}

static void mem_free(LPPDEV p)
{
    if (p->hmem) {
        GlobalUnlock(p->hmem);
        GlobalFree(p->hmem);
    }
    if (p->hturn) {
        GlobalUnlock(p->hturn);
        GlobalFree(p->hturn);
    }
    p->hmem = p->hturn = 0;
    p->bm.bmBits = 0;
}

/* a band's bitmap: of a height that printer.device's own strips divide */
static BOOL band_open(LPPDEV p)
{
    BOOL land = p->dm.dmOrientation == DMORIENT_LANDSCAPE;
    WORD wb = (p->cols + 15) / 16 * 2;
    long n = BANDMEM / (wb * 4L), size;
    if (n > 256)
        n = 256;
    n -= n % info.rows;
    if (n < info.rows)
        n = info.rows;
    while (land && n % 16 && n + info.rows <= 512)
        n += info.rows;                 /* (whole words) */
    if (n > p->lines)
        n = p->lines;
    p->rows = (short)n;
    p->bm.bmWidth = land ? p->rows : p->cols;
    p->bm.bmHeight = land ? p->cols : p->rows;
    p->bm.bmWidthBytes = (p->bm.bmWidth + 15) / 16 * 2;
    size = (long)p->bm.bmWidthBytes * 4 * p->bm.bmHeight;
    p->bm.bmWidthPlanes = (DWORD)p->bm.bmWidthBytes * p->bm.bmHeight;
    p->bm.bmSegmentIndex = 0;           /* (one piece, whatever its size) */
    p->hmem = GlobalAlloc(0x2002, size + 16);
    p->bm.bmBits = p->hmem ? GlobalLock(p->hmem) : 0;
    if (land) {
        p->hturn = GlobalAlloc(0x2002, (long)wb * 4 * p->rows + 16);
        p->turn = p->hturn ? GlobalLock(p->hturn) : 0;
    }
    if (!p->bm.bmBits || (land && !p->turn)) {
        mem_free(p);
        return FALSE;
    }
    return TRUE;
}

static void white(LPBYTE b, long n)
{
    DWORD *d = (DWORD *)b;
    for (n = (n + 3) / 4; n--; )
        *d++ = 0xFFFFFFFFUL;
}

static void band_place(LPPDEV p, short top)
{
    p->top = top;
    if (p->dm.dmOrientation == DMORIENT_LANDSCAPE)
        p->ox = top, p->oy = 0;
    else
        p->ox = 0, p->oy = top;
    white(p->bm.bmBits, (long)p->bm.bmWidthBytes * 4 * p->bm.bmHeight);
}

/* the paper's line r is the page's column r, from its foot up */
static void band_turn(LPPDEV p)
{
    WORD wb = (p->cols + 15) / 16 * 2, sb = p->bm.bmWidthBytes;
    short c, pl, b, k;
    white(p->turn, (long)wb * 4 * p->rows);
    for (c = 0; c < p->cols; c++) {
        const BYTE *s = (const BYTE *)p->bm.bmBits + (p->cols - 1 - c) * (long)sb * 4;
        BYTE bit = 0x80 >> (c & 7);
        for (pl = 0; pl < 4; pl++)
            for (b = 0; b < (short)sb; b++) {
                BYTE v = (BYTE)~*s++;
                LPBYTE d;
                if (!v)
                    continue;
                d = p->turn + (b * 8L * 4 + pl) * wb + (c >> 3);
                for (k = 0; v && b * 8 + k < p->rows; k++, v <<= 1, d += wb * 4L)
                    if (v & 0x80)
                        *d &= ~bit;
            }
    }
}

/* the band to the printer; waits, while the program may cancel */
static BOOL band_send(LPPDEV p)
{
    SYSSTRIP s;
    long r;
    BOOL stop = FALSE;
    s.rowbytes = (p->cols + 15) / 16 * 2;
    s.width = p->cols;
    s.rows = p->lines - p->top < p->rows ? p->lines - p->top : p->rows;
    s.last = p->top + p->rows >= p->lines;
    if (p->dm.dmOrientation == DMORIENT_LANDSCAPE) {
        band_turn(p);
        s.bits = p->turn;
    } else
        s.bits = p->bm.bmBits;
    r = sys->printer(PR_STRIP, &s);
    while (!r && (r = sys->printer(PR_BUSY, 0)) == 1) {
        r = 0;
        if (!stop && p->hdc && !QueryAbort(p->hdc, 0)) {
            stop = TRUE;
            sys->printer(PR_ABORT, 0);
        }
        Yield();
        sys->wait(40);
    }
    if (r < 0 && !stop) {
        MessageBox(GetActiveWindow(), "The printer does not answer, and printing has stopped.\n\nCheck that it is on, "
                   "connected and has paper.", "Amiga Printer", 0x30);
        stop = TRUE;
    }
    return !stop;
}

static void job_end(LPPDEV p)
{
    if (!p->indoc)
        return;
    p->indoc = p->band = 0;
    sys->printer(PR_CLOSE, 0);
    mem_free(p);
}

WORD EXPORT Disable(LPVOID dev)
{
    if (((LPPDEV)dev)->pdType == PDEV_TYPE)
        job_end((LPPDEV)dev);
    return 1;
}

static short start_doc(LPPDEV p)
{
    long r;
    if (p->indoc)
        return SP_ERROR;
    r = sys->printer(PR_OPEN, 0);
    if (r) {
        MessageBox(GetActiveWindow(), r == PRE_INUSE ? "Another program is using the printer. Try again when it has finished." :
                   "The Amiga's printer cannot be used.\n\nIt needs the Workbench's printer.device, and a printer chosen in its "
                   "Printer preferences (Prefs/Printer). You can also print to a file with PDF Writer.", "Amiga Printer", 0x30);
        return SP_ERROR;
    }
    if (!band_open(p)) {
        sys->printer(PR_CLOSE, 0);
        return SP_OUTOFMEMORY;
    }
    p->indoc = 1;
    p->aborted = p->band = 0;
    return 1;
}

static void phys_size(LPPDEV p, LPPOINT pt)
{
    const PAPER *pp = paper_of(p->dm.dmPaperSize);
    BOOL land = p->dm.dmOrientation == DMORIENT_LANDSCAPE;
    pt->x = (short)((long)(land ? pp->h : pp->w) * p->resx / 72);
    pt->y = (short)((long)(land ? pp->w : pp->h) * p->resy / 72);
}

WORD EXPORT Control(LPVOID dev, WORD fn, LPVOID in, LPVOID out)
{
    LPPDEV p = (LPPDEV)dev;
    if (p->pdType != PDEV_TYPE)
        return 0;
    switch (fn) {
    case QUERYESCSUPPORT:
        if (in)
            switch (*(WORD *)in) {
            case NEWFRAME: case ABORTDOC: case NEXTBAND: case FLUSHOUTPUT: case DRAFTMODE: case QUERYESCSUPPORT:
            case SETABORTPROC: case STARTDOC: case ENDDOC: case GETPHYSPAGESIZE: case GETPRINTINGOFFSET:
            case GETSCALINGFACTOR:
                return 1;
            }
        return 0;
    case SETABORTPROC:
        if (in)
            p->hdc = *(WORD *)in;
        return p->hdc ? p->hdc : 1;
    case STARTDOC:
        return (WORD)start_doc(p);
    case NEXTBAND: {
        /* the band drawn goes out, the next is asked for; after the last
           an empty one */
        LPRECT r = (LPRECT)out;
        if (!r || !p->indoc)
            return (WORD)SP_ERROR;
        r->left = r->top = r->right = r->bottom = 0;
        if (p->band) {
            if (!band_send(p)) {
                job_end(p);
                return (WORD)SP_APPABORT;
            }
            if (p->top + p->rows >= p->lines) {
                p->band = 0;
                return 1;
            }
            band_place(p, p->top + p->rows);
        } else {
            p->band = 1;
            band_place(p, 0);
        }
        r->left = p->ox, r->top = p->oy;
        r->right = p->ox + p->bm.bmWidth, r->bottom = p->oy + p->bm.bmHeight;
        if (r->right > p->width)
            r->right = p->width;
        if (r->bottom > p->height)
            r->bottom = p->height;
        return 1;
    }
    case NEWFRAME:                      /* (its bands have been sent) */
        return p->indoc ? 1 : (WORD)SP_ERROR;
    case ENDDOC:
    case ABORTDOC:
        job_end(p);
        return 1;
    case FLUSHOUTPUT:
    case DRAFTMODE:
        return 1;
    case GETSCALINGFACTOR:
        if (out)
            ((LPPOINT)out)->x = ((LPPOINT)out)->y = 0;
        return 1;
    case GETPHYSPAGESIZE:
        if (!out)
            return 0;
        phys_size(p, (LPPOINT)out);
        return 1;
    case GETPRINTINGOFFSET: {
        POINT pt;
        BOOL land = p->dm.dmOrientation == DMORIENT_LANDSCAPE;
        if (!out)
            return 0;
        phys_size(p, &pt);
        ((LPPOINT)out)->x = land ? 0 : (pt.x - p->width) / 2;
        ((LPPOINT)out)->y = land ? (pt.y - p->height) / 2 : 0;
        return 1;
    }
    }
    return 0;
}

/* ---- the drawing: the band's bitmap, or a memory one ---- */

/* the band to draw on; NULL when there is none */
static LPVOID target(LPVOID dev, short *ox, short *oy)
{
    LPPDEV p = (LPPDEV)dev;
    *ox = *oy = 0;
    if (IS_BITMAP(dev))
        return dev;
    if (!p->band || !p->bm.bmBits)
        return 0;
    *ox = p->ox, *oy = p->oy;
    return &p->bm;
}
static LPVOID any(LPVOID dev) { return IS_BITMAP(dev) ? dev : (LPVOID)&((LPPDEV)dev)->bm; }

static LPRECT moved(LPRECT d, LPRECT r, short ox, short oy)
{
    if (!r)
        return 0;
    d->left = r->left - ox, d->top = r->top - oy, d->right = r->right - ox, d->bottom = r->bottom - oy;
    return d;
}

DWORD EXPORT ColorInfo(LPVOID dev, DWORD c, DWORD *pc) { return dmColorInfo(any(dev), c, pc); }
WORD EXPORT EnumObj(LPVOID dev, WORD style, FARPROC cb, LPVOID data) { return dmEnumObj(any(dev), style, cb, data); }
WORD EXPORT SetAttribute(LPVOID dev, WORD state, WORD index, WORD attr) { return 0; }
WORD EXPORT EnumDFonts(LPVOID dev, LPCSTR face, FARPROC cb, LPVOID data) { return 1; }

DWORD EXPORT RealizeObject(LPVOID dev, short style, LPVOID in, LPVOID out, LPVOID xform)
{
    return style == OBJ_FONT ? 0 : dmRealizeObject(any(dev), style, in, out, xform);
}

WORD EXPORT BitBlt(LPVOID dst, short dx, short dy, LPVOID src, short sx, short sy, short w, short h,
                   DWORD rop, LPVOID brush, LPDRAWMODE dm)
{
    short ox, oy, qx = 0, qy = 0;
    LPVOID t = target(dst, &ox, &oy);
    if (src && !(src = target(src, &qx, &qy)))
        return 0;
    return t ? dmBitBlt(t, dx - ox, dy - oy, src, sx - qx, sy - qy, w, h, rop, brush, dm) : 1;
}

WORD EXPORT Output(LPVOID dev, WORD style, WORD n, LPPOINT pts, LPVOID pen, LPVOID brush,
                   LPDRAWMODE dm, LPRECT clip)
{
    short ox, oy;
    WORD i, r;
    RECT c;
    LPVOID t = target(dev, &ox, &oy);
    if (!t || (!ox && !oy))
        return t ? dmOutput(t, style, n, pts, pen, brush, dm, clip) : 1;
    /* (scan lines: the first point's y, then pairs of x) */
    for (i = 0; i < n; i++)
        if (style == OS_SCANLINES) {
            if (i)
                pts[i].x -= ox, pts[i].y -= ox;
            else
                pts[0].x -= ox, pts[0].y -= oy;
        } else
            pts[i].x -= ox, pts[i].y -= oy;
    r = dmOutput(t, style, n, pts, pen, brush, dm, moved(&c, clip, ox, oy));
    for (i = 0; i < n; i++)
        if (style == OS_SCANLINES) {
            if (i)
                pts[i].x += ox, pts[i].y += ox;
            else
                pts[0].x += ox, pts[0].y += oy;
        } else
            pts[i].x += ox, pts[i].y += oy;
    return r;
}

DWORD EXPORT Pixel(LPVOID dev, short x, short y, DWORD c, LPDRAWMODE dm)
{
    short ox, oy;
    LPVOID t = target(dev, &ox, &oy);
    return t ? dmPixel(t, x - ox, y - oy, c, dm) : 1;
}

WORD EXPORT ScanLR(LPVOID dev, short x, short y, DWORD c, WORD style)
{
    short ox, oy;
    LPVOID t = target(dev, &ox, &oy);
    short r = t ? (short)dmScanLR(t, x - ox, y - oy, c, style) : -1;
    return r == -1 ? (WORD)-1 : (WORD)(r + ox);
}

DWORD EXPORT ExtTextOut(LPVOID dev, short x, short y, LPRECT clip, LPCSTR s, short n, LPFONTINFO f,
                        LPDRAWMODE dm, LPTEXTXFORM xf, LPSHORT widths, LPRECT opaque, WORD opts)
{
    short ox, oy;
    RECT c, o;
    LPVOID t = target(dev, &ox, &oy);
    if (n < 0 || !t) {                  /* only the extent */
        if (n > 0)
            n = -n;
        return n ? dmExtTextOut(any(dev), x, y, clip, s, n, f, dm, xf, widths, opaque, opts) : 0;
    }
    return dmExtTextOut(t, x - ox, y - oy, moved(&c, clip, ox, oy), s, n, f, dm, xf, widths, moved(&o, opaque, ox, oy), opts);
}

DWORD EXPORT StrBlt(LPVOID dev, short x, short y, LPRECT clip, LPCSTR s, short n, LPFONTINFO f,
                    LPDRAWMODE dm, LPTEXTXFORM xf)
{
    return ExtTextOut(dev, x, y, clip, s, n, f, dm, xf, 0, 0, 0);
}

WORD EXPORT GetCharWidth(LPVOID dev, LPSHORT buf, WORD first, WORD last, LPFONTINFO f, LPDRAWMODE dm, LPTEXTXFORM xf)
{
    return dmGetCharWidth(any(dev), buf, first, last, f, dm, xf);
}

/* (not claimed: GDI makes bitmaps of DIBs first) */
WORD EXPORT SetDIBitsToDevice(LPVOID dev, short x, short y, WORD start, WORD n, LPRECT clip, LPDRAWMODE dm, LPBYTE bits,
                              LPBITMAPINFOHEADER bmi, LPVOID conv) { return 0; }
WORD EXPORT StretchDIBits(LPVOID dev, WORD get, short dx, short dy, short dw, short dh, short sx, short sy, short sw, short sh,
                          LPBYTE bits, LPBITMAPINFOHEADER bmi, LPVOID conv, DWORD rop, LPVOID brush, LPDRAWMODE dm,
                          LPRECT clip) { return 0; }
