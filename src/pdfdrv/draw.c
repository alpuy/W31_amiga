/* draw.c - PDFWRITE's drawing: Output (polylines, scan lines), BitBlt,
   StretchDIBits, SetDIBitsToDevice, Pixel, ScanLR. From w16's PostScript
   driver (drivers/pscript/draw.c). A memory bitmap (a DC made with
   CreateCompatibleDC) goes to GDI's brute functions.

   A hatched or pattern brush draws the colour that it averages to. */
#include "pdf.h"

/* The colour a brush draws: its own (solid), or its pattern's average. */
static DWORD brush_color(PBRUSH * b, LPDRAWMODE dm)
{
    DWORD fg, bg;
    int on, r, k;
    if (!b || b->style == BS_HOLLOW)
        return NOCOLOR;
    if (b->style == BS_SOLID)
        return b->color;
    bg = dm && dm->bkMode == OPAQUE ? dm->bkColor : RGB(255, 255, 255);
    if (b->style == BS_HATCHED) {
        fg = b->color;
        /* of 64: one line (horizontal, vertical, diagonal) 8, two crossed 15 */
        on = b->hatch == 4 || b->hatch == 5 ? 15 : 8;
    } else {
        /* a pattern: 0 bits the text colour, 1 bits the background */
        fg = dm ? dm->TextColor : 0;
        bg = dm ? dm->bkColor : RGB(255, 255, 255);
        for (on = 0, r = 0; r < 8; r++)
            for (k = 0; k < 8; k++)
                if (!(b->pat[r] & (0x80 >> k)))
                    on++;
    }
    return RGB((GetRValue(fg) * on + GetRValue(bg) * (64 - on)) / 64,
               (GetGValue(fg) * on + GetGValue(bg) * (64 - on)) / 64,
               (GetBValue(fg) * on + GetBValue(bg) * (64 - on)) / 64);
}

/* Makes a pen's dash pattern current (in dots: 3.1's screen
          patterns, three times as long). */
static void out_dash(LPPDEV p, short style)
{
    if (style > LS_DASHDOTDOT || style < 0)
        style = LS_SOLID;
    if (p->dash == style)
        return;
    p->dash = style;
    out_str(p, style == LS_DASHED ? "[54 18] 0 d\n" : style == LS_DOTTED ? "[9 9] 0 d\n" :
               style == LS_DOTDASHED ? "[27 9 9 9] 0 d\n" : style == LS_DASHDOTDOT ? "[27 9 9 9 9 9] 0 d\n" : "[] 0 d\n");
}

/* Draws polylines and scan lines (DDK Output). */
WORD EXPORT Output(LPVOID dev, WORD style, WORD n, LPPOINT pts, PPEN * pen, PBRUSH * brush,
                   LPDRAWMODE dm, LPRECT clip)
{
    LPPDEV p = (LPPDEV)dev;
    WORD i;
    if (IS_BITMAP(dev))
        return dmOutput(dev, style, n, pts, pen, brush, dm, clip);
    switch (style) {
    case OS_BEGINNSCAN:
    case OS_ENDNSCAN:
        return 1;
    case OS_POLYLINE:
        if (!pen || n < 2 || pen->style == LS_NOLINE || !page_need(p))
            return 1;
        out_clip(p, clip);
        out_scan_flush(p);
        out_color(p, pen->color, TRUE);
        out_dash(p, pen->style);
        for (i = 0; i < n; i++) {
            out_int(p, pts[i].x);
            out_int(p, pts[i].y);
            out_str(p, i ? "l" : "m");
            out_str(p, i % 8 == 7 ? "\n" : " ");
            if (i % 500 == 499 && i + 1 < n) {     /* (a path of a size any viewer takes) */
                out_str(p, "S\n");
                out_int(p, pts[i].x);
                out_int(p, pts[i].y);
                out_str(p, "m ");
            }
        }
        out_str(p, "S\n");
        return 1;
    case OS_SCANLINES: {
        DWORD c = brush ? brush_color(brush, dm) : pen ? pen->color : NOCOLOR;
        short y = pts[0].y;
        if (c == NOCOLOR || n < 2 || !page_need(p))
            return 1;
        out_clip(p, clip);
        for (i = 1; i < n; i++)
            out_rect(p, pts[i].x, y, pts[i].y, y + 1, c);
        return 1;
    }
    }
    return (WORD)-1;
}

/* ---- images ----

   An image is an object of its own: the page's drawing is ended before it
   and goes on after it. Its rows are compressed as RunLengthDecode has it. */

static void out_hex(LPPDEV p, BYTE b)
{
    static const char hex[] = "0123456789abcdef";
    char t[2];
    t[0] = hex[b >> 4], t[1] = hex[b & 15];
    out_bytes(p, t, 2);
}

static short image_begin(LPPDEV p, short w, short h, LPCSTR what, const RGBQUAD *pal, WORD ncol, WORD bpp)
{
    short id, len;
    out_scan_flush(p);
    stream_end(p);
    id = obj_new(p, OK_IMAGE), len = obj_new(p, OK_OTHER);
    if (!len)
        return 0;
    obj_begin(p, id);
    out_str(p, "<< /Type /XObject /Subtype /Image /Width ");
    out_int(p, w);
    out_str(p, "/Height ");
    out_int(p, h);
    out_str(p, what);
    if (pal) {
        out_str(p, "/BitsPerComponent ");
        out_int(p, bpp);
        out_str(p, "/ColorSpace [/Indexed /DeviceRGB ");
        out_int(p, ncol - 1);
        out_str(p, "<");
        for (; ncol--; pal++) {
            out_hex(p, pal->rgbRed);
            out_hex(p, pal->rgbGreen);
            out_hex(p, pal->rgbBlue);
        }
        out_str(p, ">]\n");
    }
    out_str(p, "/Filter /RunLengthDecode /Length ");
    out_int(p, len);
    out_str(p, "0 R >>\nstream\n");
    p->stream = p->at;
    return id;
}

static void image_end(LPPDEV p, short id, short x, short y, short w, short h)
{
    BYTE eod = 128;
    out_bytes(p, (LPCSTR)&eod, 1);
    stream_end(p);
    stream_begin(p);
    out_str(p, "q ");
    out_int(p, w);
    out_str(p, "0 0 ");
    out_int(p, -h);
    out_int(p, x);
    out_int(p, y + h);
    out_str(p, "cm /I");
    out_int(p, id);
    out_str(p, "Do Q\n");
}

static void out_row(LPPDEV p, const BYTE *s, WORD n)
{
    while (n) {
        WORD k = 1;
        BYTE c;
        while (k < n && k < 128 && s[k] == s[0])
            k++;
        if (k > 2) {
            c = (BYTE)(257 - k);
            out_bytes(p, (LPCSTR)&c, 1);
            out_bytes(p, (LPCSTR)s, 1);
        } else {
            for (k = 1; k < n && k < 128 && (k + 2 >= n || s[k] != s[k + 1] || s[k] != s[k + 2]); k++)
                ;
            c = (BYTE)(k - 1);
            out_bytes(p, (LPCSTR)&c, 1);
            out_bytes(p, (LPCSTR)s, k);
        }
        s += k, n -= k;
    }
}

static BYTE rowbuf[8192];

/* part of a monochrome bitmap: 0 bits in fg, 1 bits in bg (NOCOLOR: left) */
static void mono_image(LPPDEV p, LPPBITMAP bm, short sx, short sy, short dx, short dy, short w,
                       short h, DWORD fg, DWORD bg)
{
    short y, k, id;
    if (w > (short)sizeof rowbuf / 8 * 8 || sx < 0 || sy < 0 || sx >= bm->bmWidth || sy >= bm->bmHeight)
        return;
    if (bg != NOCOLOR)
        out_rect(p, dx, dy, dx + w, dy + h, bg);
    out_scan_flush(p);
    out_color(p, fg, FALSE);
    if (!(id = image_begin(p, w, h, "/ImageMask true /BitsPerComponent 1 ", 0, 0, 0)))
        return;
    for (y = sy; y < sy + h; y++) {
        WORD seg = bm->bmScanSegment && bm->bmSegmentIndex ? (WORD)(y / bm->bmScanSegment) : 0;
        WORD ry = bm->bmScanSegment && bm->bmSegmentIndex ? (WORD)(y % bm->bmScanSegment) : (WORD)y;
        const BYTE *src = (const BYTE *)bm->bmBits + ((DWORD)seg << 16) + (DWORD)ry * bm->bmWidthBytes;
        for (k = 0; k < (w + 7) / 8; k++) {
            short b = (sx >> 3) + k;
            WORD v = y >= bm->bmHeight || b >= bm->bmWidthBytes ? 0xFFFF
                     : (WORD)src[b] << 8 | (b + 1 < bm->bmWidthBytes ? src[b + 1] : 0xFF);
            rowbuf[k] = (BYTE)(v >> (8 - (sx & 7)));
        }
        out_row(p, rowbuf, (w + 7) / 8);
    }
    image_end(p, id, dx, dy, w, h);
}

/* Blits to the page (DDK BitBlt): pattern and solid fills, and
          monochrome bitmaps (copied, or ANDed/ORed as masks). */
WORD EXPORT BitBlt(LPVOID dst, short dx, short dy, LPVOID src, short sx, short sy, short w,
                   short h, DWORD rop, PBRUSH * brush, LPDRAWMODE dm)
{
    LPPDEV p = (LPPDEV)dst;
    LPPBITMAP bm = (LPPBITMAP)src;
    BYTE r = (BYTE)(rop >> 16);
    DWORD fg = dm ? dm->TextColor : 0, bg = dm ? dm->bkColor : RGB(255, 255, 255);
    if (IS_BITMAP(dst))
        return dmBitBlt(dst, dx, dy, src, sx, sy, w, h, rop, brush, dm);
    if (w <= 0 || h <= 0 || !page_need(p))
        return 1;
    out_clip(p, 0);
    switch (r) {
    case 0xF0:                          /* PATCOPY */
        {
            DWORD c = brush_color(brush, dm);
            if (c != NOCOLOR)
                out_rect(p, dx, dy, dx + w, dy + h, c);
        }
        return 1;
    case 0x00:                          /* BLACKNESS */
        out_rect(p, dx, dy, dx + w, dy + h, 0);
        return 1;
    case 0xFF:                          /* WHITENESS */
        out_rect(p, dx, dy, dx + w, dy + h, RGB(255, 255, 255));
        return 1;
    case 0xAA:                          /* the destination: nothing */
        return 1;
    }
    if (!bm || !IS_BITMAP(bm) || bm->bmPlanes != 1 || bm->bmBitsPixel != 1)
        return 0;
    switch (r) {
    case 0xCC:                          /* SRCCOPY */
        mono_image(p, bm, sx, sy, dx, dy, w, h, fg, bg);
        return 1;
    case 0x33:                          /* NOTSRCCOPY */
        mono_image(p, bm, sx, sy, dx, dy, w, h, bg, fg);
        return 1;
    case 0x88:                          /* SRCAND: 0 bits black where the text colour is */
    case 0x66:                          /* SRCINVERT: (a mask's 0 bits, as drawn on white) */
        mono_image(p, bm, sx, sy, dx, dy, w, h, fg, NOCOLOR);
        return 1;
    case 0xEE:                          /* SRCPAINT: white paper keeps its colour */
        return 1;
    }
    return 0;
}

/* A pixel: on the page only set, never read (DDK Pixel). */
DWORD EXPORT Pixel(LPVOID dev, short x, short y, DWORD pc, LPDRAWMODE dm)
{
    LPPDEV p = (LPPDEV)dev;
    if (IS_BITMAP(dev))
        return dmPixel(dev, x, y, pc, dm);
    if (dm && page_need(p)) {
        out_clip(p, 0);
        out_rect(p, x, y, x + 1, y + 1, pc);
    }
    return pc;
}

/* Scans a row for a colour (DDK ScanLR): the page cannot be read. */
WORD EXPORT ScanLR(LPVOID dev, short x, short y, DWORD pc, WORD style)
{
    if (IS_BITMAP(dev))
        return dmScanLR(dev, x, y, pc, style);
    return (WORD)-1;
}

/* ---- DIBs ---- */

/* part of a DIB scaled into a rectangle of the page. sy counts rows from
   its top; bits hold nrows of them from the first-th on, from the bottom */
static BOOL dib_image(LPPDEV p, short dx, short dy, short dw, short dh, short sx, short sy,
                      short sw, short sh, LPBYTE bits, WORD first, WORD nrows,
                      LPBITMAPINFOHEADER bi, LPRECT clip)
{
    const RGBQUAD *pal = (const RGBQUAD *)((LPBYTE)bi + (WORD)bi->biSize);
    WORD bpp = bi->biBitCount, ncol, i;
    DWORD stride = ((bi->biWidth * bpp + 31) / 32) * 4;
    WORD n = (WORD)(((DWORD)sw * bpp + 7) / 8);
    short y, id;
    if (bi->biCompression != BI_RGB || sw <= 0 || sh <= 0 || dw == 0 || dh == 0 || n > sizeof rowbuf ||
        sx < 0 || sx + sw > bi->biWidth || (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 24))
        return FALSE;
    if (!page_need(p))
        return TRUE;
    out_clip(p, clip);
    ncol = bpp == 24 ? 0 : 1 << bpp;
    if (bi->biClrUsed && bi->biClrUsed < ncol)
        ncol = (WORD)bi->biClrUsed;
    if (!(id = image_begin(p, sw, sh, bpp == 24 ? "/ColorSpace /DeviceRGB /BitsPerComponent 8 " : "",
                           bpp == 24 ? 0 : pal, ncol, bpp)))
        return TRUE;
    for (y = sy; y < sy + sh; y++) {
        long r = bi->biHeight - 1 - y - (long)first;    /* its row in bits */
        const BYTE *s = bits + r * stride;
        if (r < 0 || r >= (long)nrows) {        /* (a row the band does not hold: white) */
            for (i = 0; i < n; i++)
                rowbuf[i] = 0xFF;
        } else if (bpp == 24)
            for (i = 0, s += sx * 3L; i < n; i += 3, s += 3)
                rowbuf[i] = s[2], rowbuf[i + 1] = s[1], rowbuf[i + 2] = s[0];
        else {
            DWORD b = (DWORD)sx * bpp;
            WORD sh8 = (WORD)b & 7;
            s += b >> 3;
            for (i = 0; i < n; i++)
                rowbuf[i] = sh8 ? (BYTE)((s[i] << 8 | s[i + 1]) >> (8 - sh8)) : s[i];
        }
        out_row(p, rowbuf, n);
    }
    image_end(p, id, dx, dy, dw, dh);
    return TRUE;
}

/* Draws a DIB's rows at their size (DDK SetDIBitsToDevice). */
WORD EXPORT SetDIBitsToDevice(LPVOID dev, short x, short y, WORD start, WORD n, LPRECT clip,
                              LPDRAWMODE dm, LPBYTE bits, LPBITMAPINFOHEADER bmi, LPVOID conv)
{
    LPPDEV p = (LPPDEV)dev;
    RECT r;
    (void)dm, (void)conv;
    if (IS_BITMAP(dev) || !clip)
        return 0;
    r = *clip;
    if (r.left < x)
        r.left = x;
    if (r.right > x + (short)bmi->biWidth)
        r.right = x + (short)bmi->biWidth;
    if (r.left >= r.right || r.top >= r.bottom)
        return n;
    if (!dib_image(p, r.left, r.top, r.right - r.left, r.bottom - r.top, r.left - x, r.top - y,
                   r.right - r.left, r.bottom - r.top, bits, start, n, bmi, 0))
        return 0;
    return n;
}

/* Draws a DIB's part scaled (DDK StretchDIBits): only drawn, never
          read (fGet). */
WORD EXPORT StretchDIBits(LPVOID dev, WORD get, short dx, short dy, short dw, short dh, short sx,
                          short sy, short sw, short sh, LPBYTE bits, LPBITMAPINFOHEADER bmi,
                          LPVOID conv, DWORD rop, LPVOID brush, LPDRAWMODE dm, LPRECT clip)
{
    LPPDEV p = (LPPDEV)dev;
    (void)conv, (void)brush, (void)dm;
    if (IS_BITMAP(dev) || get || (BYTE)(rop >> 16) != 0xCC)
        return 0;
    /* sy counts from the DIB's bottom line: the part's top row from the top */
    if (!dib_image(p, dx, dy, dw, dh, sx, (short)bmi->biHeight - sy - sh, sw, sh, bits, 0,
                   (WORD)bmi->biHeight, bmi, clip))
        return 0;
    return sh;
}
