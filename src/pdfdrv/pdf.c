/* pdf.c - PDFWRITE: Enable and Disable, Control (the escapes that run a
   job), ColorInfo, RealizeObject, EnumObj. From w16's PostScript driver
   (drivers/pscript/ps.c).

   A job: SETABORTPROC gives the DC, STARTDOC asks for the file's name and
   opens the spooler's job on it, each NEWFRAME ends a page (the next
   begins with the next drawing), ENDDOC writes the file's index. */
#include "pdf.h"

/** @name Escapes (SDK) */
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
#define GETTECHNOLOGY 20
#define GETSETPRINTORIENT 30

#define SP_ERROR (-1)

DWORD font_realize(const LOGFONT *lf, DFONT *f, TEXTXFORM *x);

/* The printable area's size in dots, as the settings make it. */
static void area(const DEVMODE *dm, short *w, short *h)
{
    const PAPER *pp = paper_of(dm->dmPaperSize);
    short pw = (short)((long)pp->w * RES / 72) - 2 * MARGIN_X;
    short ph = (short)((long)pp->h * RES / 72) - 2 * MARGIN_Y;
    if (dm->dmOrientation == DMORIENT_LANDSCAPE) {
        *w = ph;
        *h = pw;
    } else {
        *w = pw;
        *h = ph;
    }
}

/* The GDIINFO for some settings. */
static void gdiinfo(GDIINFO *g, const DEVMODE *dm)
{
    short w, h;
    for (w = 0; w < (short)sizeof *g; w++)
        ((BYTE *)g)[w] = 0;
    area(dm, &w, &h);
    g->dpVersion = 0x030A;
    g->dpTechnology = 2;                /* DT_RASPRINTER */
    g->dpHorzSize = (short)((w * 254L + RES * 5) / (RES * 10));
    g->dpVertSize = (short)((h * 254L + RES * 5) / (RES * 10));
    g->dpHorzRes = w;
    g->dpVertRes = h;
    g->dpBitsPixel = 1;
    g->dpPlanes = 1;
    g->dpNumBrushes = -1;
    g->dpNumPens = 5;                   /* (a black pen of each style: EnumObj) */
    g->dpNumFonts = 4;
    g->dpNumColors = 2;
    g->dpDEVICEsize = sizeof(PDEV);
    g->dpCurves = 0;                    /* (GDI draws them as polylines and scan lines) */
    g->dpLines = 0x0002 | 0x0020;       /* LC_POLYLINE | LC_STYLED */
    g->dpPolygonals = 0x0008;           /* PC_SCANLINE */
    /* TC_OP_CHARACTER TC_OP_STROKE TC_UA_ABLE TC_SO_ABLE. (No TC_RA_ABLE: every
       font is the driver's) */
    g->dpText = 0x0001 | 0x0002 | 0x0800 | 0x1000;
    g->dpClip = 1;                      /* CP_RECTANGLE */
    /* RC_BITBLT RC_BITMAP64 RC_GDI20_OUTPUT RC_DI_BITMAP RC_DIBTODEV
       RC_BIGFONT RC_STRETCHDIB */
    g->dpRaster = 0x0001 | 0x0008 | 0x0010 | 0x0080 | 0x0200 | 0x0400 | 0x2000;
    g->dpAspectX = RES;
    g->dpAspectY = RES;
    g->dpAspectXY = (short)(RES * 1414L / 1000);
    g->dpStyleLen = RES / 10;
    /* the mapping modes: MM_LOMETRIC, MM_HIMETRIC, MM_LOENGLISH,
       MM_HIENGLISH, MM_TWIPS (an inch: 254, 2540, 100, 1000, 1440) */
    g->dpMLoWin.x = g->dpMLoWin.y = 254;
    g->dpMHiWin.x = g->dpMHiWin.y = 2540;
    g->dpELoWin.x = g->dpELoWin.y = 100;
    g->dpEHiWin.x = g->dpEHiWin.y = 1000;
    g->dpTwpWin.x = g->dpTwpWin.y = 1440;
    g->dpMLoVpt.x = g->dpMHiVpt.x = g->dpELoVpt.x = g->dpEHiVpt.x = g->dpTwpVpt.x = RES;
    g->dpMLoVpt.y = g->dpMHiVpt.y = g->dpELoVpt.y = g->dpEHiVpt.y = g->dpTwpVpt.y = -RES;
    g->dpLogPixelsX = RES;
    g->dpLogPixelsY = RES;
    g->dpDCManage = 0x0001;             /* (3.1's PostScript driver's) */
    /* (no palette: 0, as 3.1's PostScript driver) */
}

/* the job's end: ENDDOC's, or ABORTDOC's: what was written is thrown away */
static void job_end(LPPDEV p, BOOL abort)
{
    BOOL bad;
    if (!p->indoc)
        return;
    if (!abort && !p->aborted) {
        if (p->inpage)
            page_end(p);
        doc_end(p);
    }
    p->nbuf = abort ? 0 : p->nbuf;
    if (!abort)
        out_page(p);
    bad = abort || p->aborted;
    if (p->job > 0) {
        if (bad)
            DeleteJob(p->job, 0);
        else
            CloseJob(p->job);
    }
    if (p->hobj)
        GlobalFree(p->hobj);
    p->hobj = 0;
    p->job = 0;
    p->spage = 0;
    p->indoc = p->inpage = 0;
    pdf_done(p->file, !bad);
}

/* Enables a device (DDK Enable): style 1 copies the GDIINFO, else
          the PDEVICE is set up. */
WORD EXPORT Enable(LPVOID dev, WORD style, LPCSTR device, LPCSTR output, LPVOID init)
{
    DEVMODE dm;
    LPPDEV p;
    WORD i;
    dm_take(&dm, device, output, (const DEVMODE *)init);
    if (style & 1) {
        gdiinfo((GDIINFO *)dev, &dm);
        return sizeof(GDIINFO);
    }
    p = (LPPDEV)dev;
    for (i = 0; i < sizeof *p; i++)
        ((BYTE *)p)[i] = 0;
    p->pdType = PDEV_TYPE;
    p->dm = dm;
    area(&dm, &p->width, &p->height);
    if (output && lstrlen(output) < (int)sizeof p->output)
        lstrcpy(p->output, output);
    p->color = p->scolor = NOCOLOR;
    return 1;
}

/* Disables a device: a job still open is deleted. */
WORD EXPORT Disable(LPVOID dev)
{
    LPPDEV p = (LPPDEV)dev;
    if (p->pdType == PDEV_TYPE)
        job_end(p, TRUE);
    return 1;
}

/* Whether an escape is one this driver does (QUERYESCSUPPORT). */
static BOOL supported(WORD fn)
{
    switch (fn) {
    /* (DRAFTMODE, SETABORTPROC and GETSCALINGFACTOR work, but 3.1's
       PostScript driver does not claim them: PR1) */
    case NEWFRAME: case ABORTDOC: case FLUSHOUTPUT: case QUERYESCSUPPORT:
    case STARTDOC: case ENDDOC: case GETPHYSPAGESIZE:
    case GETPRINTINGOFFSET: case SETCOPYCOUNT:
    case GETTECHNOLOGY: case NEXTBAND: case GETSETPRINTORIENT:
        return TRUE;
    }
    return FALSE;
}

/* Begins the page if none is begun (the first drawing after
          STARTDOC or NEWFRAME). */
BOOL page_need(LPPDEV p)
{
    if (!p->indoc || p->aborted)
        return FALSE;
    if (!p->inpage)
        page_start(p);
    return TRUE;
}

/* The escapes (DDK Control). */
WORD EXPORT Control(LPVOID dev, WORD fn, LPVOID in, LPVOID out)
{
    LPPDEV p = (LPPDEV)dev;
    if (p->pdType != PDEV_TYPE)
        return 0;
    switch (fn) {
    case QUERYESCSUPPORT:
        return in && supported(*(WORD *)in);
    case SETABORTPROC:
        /* GDI keeps the procedure; the driver gets the DC's handle */
        if (in)
            p->hdc = *(WORD *)in;
        return p->hdc ? p->hdc : 1;     /* (PR1 on 3.1: the DC's handle) */
    case STARTDOC: {
        /* (StartDoc's DOCINFO: size, title, output) */
        LPCSTR file = out && *(short *)out == 10 ? *(LPCSTR *)((BYTE *)out + 6) : 0;
        short j;
        int i;
        if (p->indoc)
            return (WORD)SP_ERROR;
        for (i = 0; in && i < (int)sizeof p->title - 1 && ((LPCSTR)in)[i]; i++)
            p->title[i] = ((LPCSTR)in)[i];
        p->title[i] = 0;
        if (!file || !*file)
            file = p->output;
        if (*file && lstrcmpi(file, "FILE:") && lstrlen(file) < (int)sizeof p->file)
            lstrcpy(p->file, file);
        else if (!pdf_ask(p->file, p->title))
            return (WORD)-3;            /* SP_USERABORT */
        p->robj = 200;
        if (!(p->hobj = GlobalAlloc(0x42, p->robj * (DWORD)sizeof(OBJ))))
            return (WORD)-5;            /* SP_OUTOFMEMORY */
        j = OpenJob(p->file, p->title, p->hdc);
        if (j <= 0) {
            GlobalFree(p->hobj);
            p->hobj = 0;
            return (WORD)(j ? j : SP_ERROR);
        }
        p->job = j;
        p->spage = 0;
        p->indoc = 1;
        p->aborted = 0;
        p->page = 0;
        p->nbuf = 0;
        doc_start(p);
        return 1;
    }
    case NEWFRAME:
        if (!p->indoc)
            return (WORD)SP_ERROR;
        page_need(p);                   /* (an empty page is a page) */
        page_end(p);
        out_page(p);
        if (p->aborted) {
            job_end(p, TRUE);
            return (WORD)-2;            /* SP_APPABORT */
        }
        return 1;
    case ENDDOC:
        if (!p->indoc)
            return (WORD)SP_ERROR;
        job_end(p, FALSE);
        return 1;
    case ABORTDOC:
        job_end(p, TRUE);
        return 1;
    case FLUSHOUTPUT:
        return 1;
    case DRAFTMODE:
        return 1;
    case NEXTBAND:
        /* one band, the whole page; then an empty one, which ends the page */
        if (!out || !p->indoc)
            return (WORD)SP_ERROR;
        if (!p->band) {
            ((LPRECT)out)->left = ((LPRECT)out)->top = 0;
            ((LPRECT)out)->right = p->width;
            ((LPRECT)out)->bottom = p->height;
            p->band = 1;
            return 1;
        }
        ((LPRECT)out)->left = ((LPRECT)out)->top = ((LPRECT)out)->right = ((LPRECT)out)->bottom = 0;
        p->band = 0;
        return Control(dev, NEWFRAME, 0, 0);
    case GETSETPRINTORIENT:
        /* ORIENT: a DWORD orientation (1 portrait, 2 landscape) and 4 more;
           a change takes effect at the next STARTDOC's page size */
        if (out)
            *(DWORD *)out = p->dm.dmOrientation;
        if (in && (*(DWORD *)in == 1 || *(DWORD *)in == 2))
            p->dm.dmOrientation = (short)*(DWORD *)in;
        return p->dm.dmOrientation;
    case GETPHYSPAGESIZE: {
        const PAPER *pp = paper_of(p->dm.dmPaperSize);
        short w = (short)((long)pp->w * RES / 72), h = (short)((long)pp->h * RES / 72);
        if (!out)
            return 0;
        ((LPPOINT)out)->x = p->dm.dmOrientation == DMORIENT_LANDSCAPE ? h : w;
        ((LPPOINT)out)->y = p->dm.dmOrientation == DMORIENT_LANDSCAPE ? w : h;
        return 1;
    }
    case GETPRINTINGOFFSET:
        if (!out)
            return 0;
        ((LPPOINT)out)->x = p->dm.dmOrientation == DMORIENT_LANDSCAPE ? MARGIN_Y : MARGIN_X;
        ((LPPOINT)out)->y = p->dm.dmOrientation == DMORIENT_LANDSCAPE ? MARGIN_X : MARGIN_Y;
        return 1;
    case GETSCALINGFACTOR:
        if (!out)
            return 0;
        ((LPPOINT)out)->x = 0;
        ((LPPOINT)out)->y = 0;
        return 1;
    case SETCOPYCOUNT:
        if (in && *(short *)in > 0)
            p->dm.dmCopies = *(short *)in;
        if (out)
            *(short *)out = p->dm.dmCopies;
        return 1;
    case GETTECHNOLOGY:
        if (out)
            lstrcpy((LPSTR)out, "PDF");
        return 1;
    }
    return 0;
}

/* A colour's physical colour (the RGB itself) or a physical
          colour's logical one (DDK ColorInfo). */
DWORD EXPORT ColorInfo(LPVOID dev, DWORD c, DWORD *pc)
{
    if (IS_BITMAP(dev))
        return dmColorInfo(dev, c, pc);
    if (HIWORD(c) >= 0x0100 && HIWORD(c) != 0x0200)
        c = 0;                          /* (a palette index: black) */
    c &= 0xFFFFFFL;
    if (pc)
        *pc = c;
    return c;
}

/* Realizes a pen, brush or device font (DDK RealizeObject).
  
   Fonts: only Courier is the printer's own; for any other face 0, and GDI
   draws with its own font.
   */
DWORD EXPORT RealizeObject(LPVOID dev, short style, LPVOID in, LPVOID out, LPVOID xform)
{
    DWORD n;
    if (IS_BITMAP(dev))
        return dmRealizeObject(dev, style, in, out, xform);
    if (style < 0)
        return 1;
    /* a size asked: enough for a memory bitmap's object too (GDI keeps
       one size for each device's pens and brushes) */
    if (!out && (style == OBJ_PEN || style == OBJ_BRUSH)) {
        n = LOWORD(dmRealizeObject(dev, style, in, 0, xform));
        return n > (style == OBJ_PEN ? sizeof(PPEN) : sizeof(PBRUSH)) ? n
               : style == OBJ_PEN ? sizeof(PPEN) : sizeof(PBRUSH);
    }
    switch (style) {
    case OBJ_PEN: {
        PPEN * pp = (PPEN *)out;
        LPEN *lp = (LPEN *)in;
        pp->style = lp->lopnStyle;
        pp->color = ColorInfo(dev, lp->lopnColor, 0);
        return sizeof(PPEN);
    }
    case OBJ_BRUSH: {
        PBRUSH * pb = (PBRUSH *)out;
        LBRUSH *lb = (LBRUSH *)in;
        for (n = 0; n < sizeof *pb; n++)
            ((BYTE *)pb)[n] = 0;
        pb->style = lb->lbStyle;
        pb->color = ColorInfo(dev, lb->lbColor, 0);
        if (lb->lbStyle == BS_HATCHED)
            pb->hatch = lb->lbHatch;
        else if (lb->lbStyle == BS_PATTERN) {
            /* lbColor: the pattern's PBITMAP (8 by 8, a monochrome one's
               rows: 1 the background) */
            LPPBITMAP bm = (LPPBITMAP)lb->lbColor;
            int r;
            if (bm && bm->bmBits && bm->bmPlanes == 1 && bm->bmBitsPixel == 1)
                for (r = 0; r < 8 && r < bm->bmHeight; r++)
                    pb->pat[r] = ((LPBYTE)bm->bmBits)[r * bm->bmWidthBytes];
            else
                for (r = 0; r < 8; r++)
                    pb->pat[r] = 0xAA;
        }
        return sizeof(PBRUSH);
    }
    case OBJ_FONT:
        return font_realize((const LOGFONT *)in, (DFONT *)out, (TEXTXFORM *)xform);
    }
    return 0;
}

typedef WORD(WINAPI *ENUMPROC)(LPVOID, LPVOID);

/* Enumerates pens (a black one of each style) and brushes (black,
          white, the grays between) (DDK EnumObj). */
WORD EXPORT EnumObj(LPVOID dev, WORD style, FARPROC cb, LPVOID data)
{
    WORD r = 1;
    int i;
    if (IS_BITMAP(dev))
        return dmEnumObj(dev, style, cb, data);
    if (style == OBJ_PEN) {
        LPEN pen;
        for (i = LS_SOLID; i <= LS_DASHDOTDOT; i++) {
            pen.lopnStyle = i;
            pen.lopnWidth.x = pen.lopnWidth.y = 0;
            pen.lopnColor = 0;
            if (!(r = ((ENUMPROC)cb)((LPVOID)&pen, data)))
                return 0;
        }
    } else if (style == OBJ_BRUSH) {
        LBRUSH b;
        for (i = 0; i <= 4; i++) {
            BYTE v = (BYTE)(i * 255 / 4);
            b.lbStyle = BS_SOLID;
            b.lbColor = RGB(v, v, v);
            b.lbHatch = 0;
            b.lbBkColor = 0;
            if (!(r = ((ENUMPROC)cb)((LPVOID)&b, data)))
                return 0;
        }
    }
    return r;
}

/* Attributes (DDK SetAttribute): none. */
WORD EXPORT SetAttribute(LPVOID dev, WORD state, WORD index, WORD attr)
{
    (void)dev, (void)state, (void)index, (void)attr;
    return 0;
}
