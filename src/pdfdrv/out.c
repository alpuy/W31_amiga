/* out.c - the PDF that PDFWRITE writes: the file's objects, a page's
   drawing, colours, clipping and rectangles */
#include "pdf.h"

static void out_flush(LPPDEV p)
{
    if (p->nbuf && p->job > 0 && !p->aborted) {
        if (!p->spage) {
            if (StartSpoolPage(p->job) < 0)
                p->aborted = 1;
            else
                p->spage = 1;
        }
        if (!p->aborted && WriteSpool(p->job, p->buf, p->nbuf) < 0)
            p->aborted = 1;
    }
    p->nbuf = 0;
}

void out_page(LPPDEV p)
{
    out_flush(p);
    if (p->spage && !p->aborted && EndSpoolPage(p->job) < 0)
        p->aborted = 1;
    p->spage = 0;
}

void out_bytes(LPPDEV p, LPCSTR s, WORD n)
{
    p->at += n;
    while (n--) {
        if (p->nbuf >= sizeof p->buf)
            out_flush(p);
        p->buf[p->nbuf++] = *s++;
    }
}
void out_str(LPPDEV p, LPCSTR s) { out_bytes(p, s, lstrlen(s)); }

/* a number, then a space */
void out_int(LPPDEV p, long v)
{
    char t[12];
    int i = sizeof t;
    BOOL neg = v < 0;
    unsigned long u = neg ? -v : v;
    t[--i] = ' ';
    do {
        t[--i] = (char)('0' + u % 10);
        u /= 10;
    } while (u);
    if (neg)
        t[--i] = '-';
    out_bytes(p, t + i, sizeof t - i);
}

/* a string's characters, without its brackets */
void out_pstr(LPPDEV p, const BYTE *s, int n)
{
    for (; n > 0; n--, s++) {
        char t[4];
        t[0] = '\\';
        if (*s == '(' || *s == ')' || *s == '\\') {
            t[1] = *s;
            out_bytes(p, t, 2);
        } else if (*s < 32 || *s >= 127) {
            t[1] = (char)('0' + (*s >> 6));
            t[2] = (char)('0' + (*s >> 3 & 7));
            t[3] = (char)('0' + (*s & 7));
            out_bytes(p, t, 4);
        } else
            out_bytes(p, (LPCSTR)s, 1);
    }
}

static void out_frac(LPPDEV p, BYTE v)
{
    WORD k = (WORD)((v * 1000L + 127) / 255);
    char t[6];
    if (k >= 1000 || !k) {
        out_str(p, k ? "1 " : "0 ");
        return;
    }
    t[0] = '.', t[1] = (char)('0' + k / 100), t[2] = (char)('0' + k / 10 % 10), t[3] = (char)('0' + k % 10), t[4] = ' ', t[5] = 0;
    out_str(p, t);
}

void out_color(LPPDEV p, DWORD rgb, BOOL stroke)
{
    DWORD *c = stroke ? &p->scolor : &p->color;
    rgb &= 0xFFFFFFUL;
    if (*c == rgb)
        return;
    *c = rgb;
    out_frac(p, GetRValue(rgb));
    out_frac(p, GetGValue(rgb));
    out_frac(p, GetBValue(rgb));
    out_str(p, stroke ? "RG\n" : "rg\n");
}

/* the clip rectangle GDI gave, or none. It is in a q; the Q also takes the
   colours and the dash set since */
void out_clip(LPPDEV p, LPRECT r)
{
    if (r && r->left <= 0 && r->top <= 0 && r->right >= p->width && r->bottom >= p->height)
        r = 0;
    if (!r ? !p->clipped : p->clipped && r->left == p->clip.left && r->top == p->clip.top &&
                           r->right == p->clip.right && r->bottom == p->clip.bottom)
        return;
    out_scan_flush(p);
    if (p->clipped) {
        out_str(p, "Q\n");
        p->color = p->scolor = NOCOLOR;
        p->dash = 0;
    }
    p->clipped = 0;
    if (!r)
        return;
    p->clipped = 1;
    p->clip = *r;
    out_str(p, "q ");
    out_int(p, r->left);
    out_int(p, r->top);
    out_int(p, r->right > r->left ? r->right - r->left : 0);
    out_int(p, r->bottom > r->top ? r->bottom - r->top : 0);
    out_str(p, "re W n\n");
    /* (the colours outside the q are not the ones known in it) */
}

void out_scan_flush(LPPDEV p)
{
    if (!p->pend)
        return;
    p->pend = 0;
    out_color(p, p->pcolor, FALSE);
    out_int(p, p->px0);
    out_int(p, p->py0);
    out_int(p, p->px1 - p->px0);
    out_int(p, p->py1 - p->py0);
    out_str(p, "re f\n");
}

/* fills [x0, x1) by [y0, y1); one that goes on where the last ended joins it */
void out_rect(LPPDEV p, int x0, int y0, int x1, int y1, DWORD rgb)
{
    if (x0 >= x1 || y0 >= y1)
        return;
    if (p->pend && p->px0 == x0 && p->px1 == x1 && p->py1 == y0 && p->pcolor == rgb) {
        p->py1 = y1;
        return;
    }
    out_scan_flush(p);
    p->pend = 1;
    p->px0 = x0, p->px1 = x1, p->py0 = y0, p->py1 = y1;
    p->pcolor = rgb;
}

/* ---- objects ---- */

/* a new object's number; 0 without memory */
short obj_new(LPPDEV p, WORD kind)
{
    OBJ *o;
    if (p->nobj >= p->robj) {
        WORD h;
        if (p->robj > 30000 || !(h = GlobalReAlloc(p->hobj, (p->robj + 500L) * sizeof(OBJ), 0x42))) {
            p->aborted = 1;
            return 0;
        }
        p->hobj = h;
        p->robj += 500;
    }
    o = (OBJ *)GlobalLock(p->hobj) + p->nobj;
    o->at = 0;
    o->kind = kind;
    GlobalUnlock(p->hobj);
    return p->nobj++;
}

void obj_begin(LPPDEV p, short id)
{
    OBJ *o = (OBJ *)GlobalLock(p->hobj) + id;
    o->at = p->at;
    GlobalUnlock(p->hobj);
    out_int(p, id);
    out_str(p, "0 obj\n");
}

/* a stretch of the page's drawing: its length is in the next object */
void stream_begin(LPPDEV p)
{
    short id = obj_new(p, OK_CONTENT), len = obj_new(p, OK_OTHER);
    if (!len)
        return;
    obj_begin(p, id);
    out_str(p, "<< /Length ");
    out_int(p, len);
    out_str(p, "0 R >>\nstream\n");
    p->stream = p->at;
}

void stream_end(LPPDEV p)
{
    DWORD n = p->at - p->stream;
    out_str(p, "\nendstream\nendobj\n");
    if (p->aborted)
        return;
    obj_begin(p, p->nobj - 1);          /* (nothing is made while one is open) */
    out_int(p, n);
    out_str(p, "\nendobj\n");
}

/* ---- the document ---- */

void doc_start(LPPDEV p)
{
    int i;
    p->at = 0;
    p->nobj = 0;
    p->fonts = 0;
    for (i = 0; i < O_FIRST; i++)
        obj_new(p, OK_OTHER);
    out_str(p, "%PDF-1.3\n%\342\343\317\323\n");
}

void page_start(LPPDEV p)
{
    const PAPER *pp = paper_of(p->dm.dmPaperSize);
    p->page++;
    p->inpage = 1;
    p->clipped = 0;
    p->color = p->scolor = NOCOLOR;
    p->dash = 0;
    p->pfirst = p->nobj;
    stream_begin(p);
    /* 72 / RES points a dot, the margins in. Landscape pages have a wide
       MediaBox: nothing is turned */
    out_str(p, p->dm.dmOrientation == DMORIENT_LANDSCAPE ? ".24 0 0 -.24 10.08 " : ".24 0 0 -.24 17.28 ");
    {
        /* height less the margin, in hundredths */
        long v = p->dm.dmOrientation == DMORIENT_LANDSCAPE ? pp->w * 100L - 1728 : pp->h * 100L - 1008;
        char t[4];
        out_int(p, v / 100);
        p->nbuf--, p->at--;             /* (its space) */
        t[0] = '.', t[1] = (char)('0' + v / 10 % 10), t[2] = (char)('0' + v % 10), t[3] = 0;
        out_str(p, t);
    }
    out_str(p, " cm\n");
}

static void ref(LPPDEV p, short id)
{
    out_int(p, id);
    out_str(p, "0 R ");
}

void page_end(LPPDEV p)
{
    const PAPER *pp = paper_of(p->dm.dmPaperSize);
    BOOL land = p->dm.dmOrientation == DMORIENT_LANDSCAPE;
    short id, i, k, last;
    OBJ *o;
    out_scan_flush(p);
    if (p->clipped)
        out_str(p, "Q\n");
    p->clipped = 0;
    stream_end(p);
    p->inpage = 0;
    last = p->nobj;
    /* (copies: the page again, the same drawing) */
    for (k = 0; k < p->dm.dmCopies && !p->aborted; k++) {
        if (!(id = obj_new(p, OK_PAGE)))
            return;
        obj_begin(p, id);
        out_str(p, "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 ");
        out_int(p, land ? pp->h : pp->w);
        out_int(p, land ? pp->w : pp->h);
        out_str(p, "]\n/Contents [");
        o = (OBJ *)GlobalLock(p->hobj);
        for (i = p->pfirst; i < last; i++)
            if (o[i].kind == OK_CONTENT)
                ref(p, i);
        out_str(p, "]\n/Resources << /ProcSet [/PDF /Text /ImageB /ImageC /ImageI]\n/Font <<");
        for (i = 0; i < NFONTS; i++) {
            if (!(p->fonts & 1L << i))
                continue;
            out_str(p, " /F");
            out_int(p, i);
            ref(p, O_FONT + i);
        }
        out_str(p, ">>\n/XObject <<");
        for (i = p->pfirst; i < last; i++)
            if (o[i].kind == OK_IMAGE) {
                out_str(p, " /I");
                out_int(p, i);
                ref(p, i);
            }
        GlobalUnlock(p->hobj);
        out_str(p, ">> >> >>\nendobj\n");
    }
}

/* a TrueType font: its dictionary, its descriptor and its file */
static void tt_out(LPPDEV p, short id, const TTPDF *t)
{
    short d = obj_new(p, OK_OTHER), f = d ? obj_new(p, OK_OTHER) : 0, len = f ? obj_new(p, OK_OTHER) : 0, i;
    int h;
    WORD n, g;
    LPSTR b;
    if (!len)
        return;
    obj_begin(p, id);
    out_str(p, "<< /Type /Font /Subtype /TrueType /BaseFont /");
    out_str(p, t->ps);
    out_str(p, t->symbol ? "" : " /Encoding /WinAnsiEncoding");
    out_str(p, "\n/FontDescriptor ");
    ref(p, d);
    out_str(p, "\n/FirstChar 32 /LastChar 255 /Widths [");
    for (i = 32; i < 256; i++) {
        out_int(p, t->w[i]);
        if (i % 16 == 15)
            out_str(p, "\n");
    }
    out_str(p, "] >>\nendobj\n");
    obj_begin(p, d);
    out_str(p, "<< /Type /FontDescriptor /FontName /");
    out_str(p, t->ps);
    out_str(p, " /Flags ");
    out_int(p, (t->symbol ? 4 : 32) | (t->fixed ? 1 : 0) | (t->italic ? 64 : 0));
    out_str(p, "\n/FontBBox [");
    for (i = 0; i < 4; i++)
        out_int(p, t->box[i]);
    out_str(p, "] /ItalicAngle ");
    out_int(p, t->angle);
    out_str(p, "/Ascent ");
    out_int(p, t->asc);
    out_str(p, "/Descent ");
    out_int(p, -t->desc);
    out_str(p, "/CapHeight ");
    out_int(p, t->asc * 3L / 4);
    out_str(p, "/StemV ");
    out_int(p, t->weight >= 600 ? 140 : 80);
    out_str(p, "/FontFile2 ");
    ref(p, f);
    out_str(p, ">>\nendobj\n");
    obj_begin(p, f);
    h = _lopen(t->path, 0);
    out_str(p, "<< /Length1 ");
    out_int(p, h >= 0 ? _llseek(h, 0, 2) : 0);
    out_str(p, "/Length ");
    out_int(p, len);
    out_str(p, "0 R >>\nstream\n");
    p->stream = p->at;
    g = h >= 0 ? GlobalAlloc(2, 16384) : 0;
    b = g ? GlobalLock(g) : 0;
    if (b) {
        _llseek(h, 0, 0);
        while ((n = _lread(h, b, 16384)) != 0 && n != 0xFFFF && !p->aborted)
            out_bytes(p, b, n);
        GlobalUnlock(g);
    }
    if (g)
        GlobalFree(g);
    if (h >= 0)
        _lclose(h);
    stream_end(p);
}

void doc_end(LPPDEV p)
{
    short i, n = 0;
    OBJ *o;
    DWORD x;
    char t[21];
    int k;
    for (i = 0; i < NFONTS; i++) {
        if (!(p->fonts & 1L << i))
            continue;
        if (i >= NBASE) {
            tt_out(p, O_FONT + i, font_tt(i));
            continue;
        }
        obj_begin(p, O_FONT + i);
        out_str(p, "<< /Type /Font /Subtype /Type1 /BaseFont /");
        out_str(p, font_name(i));
        out_str(p, i < 12 ? " /Encoding /WinAnsiEncoding >>\nendobj\n" : " >>\nendobj\n");
    }
    obj_begin(p, O_INFO);
    out_str(p, "<< /Title (");
    out_pstr(p, (BYTE *)p->title, lstrlen(p->title));
    out_str(p, ")\n/Producer (w16 PDF Writer) >>\nendobj\n");
    obj_begin(p, O_PAGES);
    out_str(p, "<< /Type /Pages /Kids [");
    o = (OBJ *)GlobalLock(p->hobj);
    for (i = O_FIRST; i < p->nobj; i++)
        if (o[i].kind == OK_PAGE) {
            ref(p, i);
            if (++n % 10 == 0)
                out_str(p, "\n");
        }
    GlobalUnlock(p->hobj);
    out_str(p, "]\n/Count ");
    out_int(p, n);
    out_str(p, ">>\nendobj\n");
    obj_begin(p, O_CATALOG);
    out_str(p, "<< /Type /Catalog /Pages 2 0 R >>\nendobj\n");
    x = p->at;
    out_str(p, "xref\n0 ");
    out_int(p, p->nobj);
    out_str(p, "\n");
    o = (OBJ *)GlobalLock(p->hobj);
    for (i = 0; i < p->nobj; i++) {
        DWORD v = o[i].at;
        for (k = 9; k >= 0; k--, v /= 10)
            t[k] = (char)('0' + v % 10);
        lstrcpy(t + 10, o[i].at ? " 00000 n \n" : i ? " 00000 f \n" : " 65535 f \n");
        out_bytes(p, t, 20);
    }
    GlobalUnlock(p->hobj);
    out_str(p, "trailer\n<< /Size ");
    out_int(p, p->nobj);
    out_str(p, "/Root 1 0 R /Info 3 0 R >>\nstartxref\n");
    out_int(p, x);
    out_str(p, "\n%%EOF\n");
    out_flush(p);
}
