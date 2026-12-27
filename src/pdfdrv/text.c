/* text.c - PDFWRITE's text: its fonts, ExtTextOut, StrBlt, GetCharWidth.
 *
 * GDI places characters on whole dots; PDF's viewers add up the fonts'
 * exact advances. Each string is written with the corrections (TJ) that
 * keep every character where the program put it. */
#include "pdf.h"
#include "widths.h"

static const char *const names[NBASE] = {
    "Helvetica", "Helvetica-Bold", "Helvetica-Oblique", "Helvetica-BoldOblique",
    "Times-Roman", "Times-Bold", "Times-Italic", "Times-BoldItalic",
    "Courier", "Courier-Bold", "Courier-Oblique", "Courier-BoldOblique", "Symbol", "ZapfDingbats"
};
/* ascent and descent of the cell, 1/1000 em */
static const short asc[4] = { 905, 891, 800, 900 }, desc[4] = { 212, 216, 250, 200 };

const char *font_name(short f) { return names[f]; }

/* the TrueType fonts there are to embed */
static WORD tts[NTT];
TTPDF *font_tt(short f) { return f >= NBASE && tts[f - NBASE] ? (TTPDF *)GlobalLock(tts[f - NBASE]) : 0; }

static short tt_slot(const LOGFONT *lf)
{
    /* the faces PDF's own fonts are as good as */
    static const char *const std[] = { "Arial", "Helvetica", "Helv", "Times New Roman", "Times", "Tms Rmn", "Courier New", "Courier",
        "Symbol", "Liberation Sans", "Liberation Serif", "Liberation Mono", "MS Sans Serif", "MS Serif", "System", "Fixedsys", "Terminal" };
    short i;
    BYTE b = lf->lfWeight >= 600, it = lf->lfItalic != 0;
    TTPDF *t;
    if (!lf->lfFaceName[0])
        return -1;
    for (i = 0; i < (int)(sizeof std / sizeof *std); i++)
        if (!lstrcmpi(lf->lfFaceName, std[i]))
            return -1;
    for (i = 0; i < NTT && tts[i]; i++) {
        t = font_tt(NBASE + i);
        if (!lstrcmpi(t->face, lf->lfFaceName) && (t->bold & 1) == b && t->bold >> 1 == it)
            return t->path[0] ? NBASE + i : -1;
    }
    if (i == NTT || !(tts[i] = GlobalAlloc(0x2042, sizeof(TTPDF))))
        return -1;
    t = font_tt(NBASE + i);
    lstrcpy(t->face, lf->lfFaceName);
    t->bold = b, t->italic = it;
    if (!tt_pdf(t))
        t->path[0] = 0;                 /* (not there: known) */
    t->bold = b | it << 1;
    return t->path[0] ? NBASE + i : -1;
}

short font_width(short f, BYTE ch)
{
    if (f >= NBASE)
        return font_tt(f)->w[ch];
    {
    static const BYTE tab[NBASE] = { 0, 1, 0, 1, 2, 3, 4, 5, 0, 0, 0, 0, 6, 7 };
    if (f >= 8 && f < 12)
        return 600;
    return ch < 32 ? 0 : w14[tab[f]][ch - 32];
    }
}

static BYTE up(BYTE c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
static BOOL starts(LPCSTR s, LPCSTR a)
{
    while (*a)
        if (up(*s++) != *a++)
            return FALSE;
    return TRUE;
}

/* which family a LOGFONT is: 0 Helvetica 4 Times 8 Courier 12 Symbol 13 Dingbats */
static short family(const LOGFONT *lf)
{
    static const struct { const char *n; BYTE f; } known[] = {
        { "LIBERATION SERIF", 4 }, { "LIBERATION MONO", 8 }, { "COURIER", 8 }, { "FIXEDSYS", 8 }, { "TERMINAL", 8 }, { "MS LINEDRAW", 8 }, { "TIMES", 4 }, { "TMS RMN", 4 },
        { "MS SERIF", 4 }, { "ROMAN", 4 }, { "SCRIPT", 4 }, { "SYMBOL", 12 }, { "WINGDINGS", 13 }, { "ZAPFDINGBATS", 13 },
        { "ARIAL", 0 }, { "HELV", 0 }, { "MS SANS", 0 }, { "SMALL FONTS", 0 }, { "SYSTEM", 0 }, { "MODERN", 0 } };
    int i;
    for (i = 0; i < (int)(sizeof known / sizeof *known); i++)
        if (starts(lf->lfFaceName, known[i].n))
            return known[i].f;
    if ((lf->lfPitchAndFamily & 3) == 1 || (lf->lfPitchAndFamily & 0xF0) == 0x30)
        return 8;
    return (lf->lfPitchAndFamily & 0xF0) == 0x10 || (lf->lfPitchAndFamily & 0xF0) == 0x40 ? 4 : 0;
}

DWORD font_realize(const LOGFONT *lf, DFONT *f, TEXTXFORM *x)
{
    short tt = tt_slot(lf), fam = family(lf), k = fam < 12 ? fam >> 2 : 3, size, w, i;
    const TTPDF *t = tt >= 0 ? font_tt(tt) : 0;
    long sum = 0, as = t ? t->asc : asc[k], ds = t ? t->desc : desc[k], cell = as + ds;
    BOOL stock = FALSE;
    int m = sizeof *f;
    if (!f)
        return sizeof *f;
    while (m--)
        ((BYTE *)f)[m] = 0;
    f->font = fam < 12 ? fam + (lf->lfWeight >= 600 ? 1 : 0) + (lf->lfItalic ? 2 : 0) : fam;
    if (t)
        f->font = tt, fam = t->symbol ? 12 : t->fixed ? 8 : fam == 8 || fam > 11 ? 0 : fam;
    if (cell < 1)
        cell = 1;
    /* the stock fonts are of the screen's dots (96 an inch) */
    if (lf->lfHeight > 0 && lf->lfHeight <= 20 && (starts(lf->lfFaceName, "FIXEDSYS") || starts(lf->lfFaceName, "TERMINAL") ||
                                                   starts(lf->lfFaceName, "SYSTEM") || !lf->lfFaceName[0]))
        cell = cell * 96L / RES, stock = TRUE;
    size = lf->lfHeight < 0 ? -lf->lfHeight
           : lf->lfHeight ? (short)((lf->lfHeight * 1000L + cell / 2) / cell) : 42;
    if (size < 1)
        size = 1;
    if (size > 6000)
        size = 6000;
    for (i = 32; i < 127; i++)
        sum += font_width(f->font, (BYTE)i);
    sum /= 95;                          /* the average advance */
    f->scale = 1000;
    if (lf->lfWidth > 0 && !stock) {
        sum = fam == 8 && !t ? 600 : sum ? sum : 1;
        f->scale = (short)(lf->lfWidth * 1000L / size * 1000L / sum);
        /* (a width that is just the average of the screen's font is none asked) */
        if (fam != 8 && f->scale > 800 && f->scale < 1250)
            f->scale = 1000;
        if (f->scale < 100)
            f->scale = 100;
        if (f->scale > 9000)
            f->scale = 9000;
    }
    f->size = size;
    f->oem = lf->lfCharSet == 255;
    w = (short)((size * sum + 500) / 1000 * f->scale / 1000);
    f->fi.dfType = DFONT_MAGIC;
    f->fi.dfPoints = (short)((size * 72L + RES / 2) / RES);
    f->fi.dfVertRes = f->fi.dfHorizRes = RES;
    f->fi.dfAscent = (short)((size * as + 500) / 1000);
    f->fi.dfPixHeight = f->fi.dfAscent + (short)((size * ds + 500) / 1000);
    f->fi.dfInternalLeading = f->fi.dfPixHeight - size;
    f->fi.dfExternalLeading = fam == 8 || fam > 11 ? 0 : (short)(size * 33L / 1000);
    f->fi.dfItalic = lf->lfItalic ? 1 : 0;
    f->fi.dfUnderline = lf->lfUnderline ? 1 : 0;
    f->fi.dfStrikeOut = lf->lfStrikeOut ? 1 : 0;
    f->fi.dfWeight = t ? t->weight : f->font < 12 && f->font & 1 ? 700 : 400;
    f->fi.dfCharSet = fam >= 12 ? 2 : lf->lfCharSet == 255 ? 255 : 0;
    f->fi.dfPixWidth = fam == 8 ? w : 0;
    /* (TMPF_DEVICE, TMPF_VECTOR; bit 0: the advances differ) */
    f->fi.dfPitchAndFamily = fam == 8 ? 0x3A : fam == 4 ? 0x1B : fam == 0 ? 0x2B : 0x0B;
    f->fi.dfAvgWidth = w;
    f->fi.dfMaxWidth = fam == 8 ? w : (short)((size * 1015L + 500) / 1000 * f->scale / 1000);
    f->fi.dfFirstChar = 32;
    f->fi.dfLastChar = 255;
    f->fi.dfDefaultChar = '.' - 32;
    f->fi.dfBreakChar = 0;
    f->fi.dfFace = (DWORD)((LPBYTE)f->face - (LPBYTE)f);
    /* GDI takes a driver's font only for the face that it asked for */
    lstrcpy(f->face, lf->lfFaceName[0] ? lf->lfFaceName : fam == 8 ? "Courier" : fam == 4 ? "Times New Roman" : "Arial");
    if (x) {
        x->txfHeight = f->fi.dfPixHeight;
        x->txfWidth = w;
        x->txfWeight = f->fi.dfWeight;
        x->txfItalic = f->fi.dfItalic;
        x->txfUnderline = f->fi.dfUnderline;
        x->txfStrikeOut = f->fi.dfStrikeOut;
    }
    return sizeof *f;
}

/* a DOS character's Windows one (code page 850; the lines of boxes + - |) */
static BYTE ansi(const DFONT *f, BYTE c)
{
    static const BYTE t[128] = {
        0xC7,0xFC,0xE9,0xE2,0xE4,0xE0,0xE5,0xE7,0xEA,0xEB,0xE8,0xEF,0xEE,0xEC,0xC4,0xC5,
        0xC9,0xE6,0xC6,0xF4,0xF6,0xF2,0xFB,0xF9,0xFF,0xD6,0xDC,0xF8,0xA3,0xD8,0xD7,0x83,
        0xE1,0xED,0xF3,0xFA,0xF1,0xD1,0xAA,0xBA,0xBF,0xAE,0xAC,0xBD,0xBC,0xA1,0xAB,0xBB,
        '#','#','#','|','+',0xC1,0xC2,0xC0,0xA9,'+','|','+','+',0xA2,0xA5,'+',
        '+','+','+','+','-','+',0xE3,0xC3,'+','+','+','+','+','-','+',0xA4,
        0xF0,0xD0,0xCA,0xCB,0xC8,'i',0xCD,0xCE,0xCF,'+','+','#','_',0xA6,0xCC,'-',
        0xD3,0xDF,0xD4,0xD2,0xF5,0xD5,0xB5,0xFE,0xDE,0xDA,0xDB,0xD9,0xFD,0xDD,0xAF,0xB4,
        0xAD,0xB1,'=',0xBE,0xB6,0xA7,0xF7,0xB8,0xB0,0xA8,0xB7,0xB9,0xB3,0xB2,0x95,' ' };
    return f->oem && c >= 128 ? t[c - 128] : c;
}

static short char_width(const DFONT *f, BYTE ch)
{
    long w = font_width(f->font, ansi(f, ch < 32 ? '.' : ch));
    if (f->scale != 1000)
        w = w * f->scale / 1000;
    return (short)((w * f->size + 500) / 1000);
}

/* a character's advance, with the DRAWMODE's extra (SetTextJustification) */
static short advance(const DFONT *f, BYTE ch, LPDRAWMODE dm, LPSHORT widths, short i, short *berr)
{
    short w;
    if (widths)
        return widths[i];
    w = char_width(f, ch);
    if (dm) {
        if (dm->TBreakExtra && ch == ' ') {
            w += dm->BreakExtra;
            *berr -= dm->BreakRem;
            if (*berr <= 0) {
                w++;
                *berr += dm->BreakCount;
            }
        }
        w += dm->CharExtra;
    }
    return w;
}

DWORD EXPORT ExtTextOut(LPVOID dev, short x, short y, LPRECT clip, LPCSTR s, short n,
                        LPFONTINFO fi, LPDRAWMODE dm, LPTEXTXFORM xf, LPSHORT widths,
                        LPRECT opaque, WORD opts)
{
    LPPDEV p = (LPPDEV)dev;
    const DFONT *f = (const DFONT *)fi;
    short i, w = 0, berr, base, from;
    BOOL measure = n < 0;
    long drift;                         /* 1/1000 dot: where PDF is, less where it should be */
    if (IS_BITMAP(dev))
        return dmExtTextOut(dev, x, y, clip, s, n, fi, dm, xf, widths, opaque, opts);
    if (!f || (f->fi.dfType & 0xFF) != DFONT_MAGIC)
        return 0;
    if (measure)
        n = -n;
    berr = dm ? dm->BreakErr : 1;
    for (i = 0; i < n; i++)
        w += advance(f, (BYTE)s[i], dm, widths, i, &berr);
    if (measure || !page_need(p))
        return MAKELONG(w, f->fi.dfPixHeight);
    out_clip(p, clip);
    if ((opts & ETO_OPAQUE) && opaque && dm)
        out_rect(p, opaque->left, opaque->top, opaque->right, opaque->bottom, dm->bkColor);
    if (n <= 0)
        return MAKELONG(w, f->fi.dfPixHeight);
    if (dm && dm->bkMode == OPAQUE && (dm->bkColor & 0xFFFFFFUL) != 0xFFFFFFUL)
        out_rect(p, x, y, x + w, y + f->fi.dfPixHeight, dm->bkColor);
    out_scan_flush(p);
    out_color(p, dm ? dm->TextColor : 0, FALSE);
    base = y + f->fi.dfAscent;
    p->fonts |= 1L << f->font;
    out_str(p, "BT /F");
    out_int(p, f->font);
    out_int(p, f->size);
    out_str(p, "Tf ");
    if (f->scale != 1000) {
        out_int(p, f->scale / 10);
        out_str(p, "Tz ");
    }
    out_str(p, "1 0 0 -1 ");
    out_int(p, x);
    out_int(p, base);
    out_str(p, "Tm [(");
    berr = dm ? dm->BreakErr : 1;
    drift = 0;
    for (i = from = 0; i < n; i++) {
        BYTE c = ansi(f, (BYTE)s[i] < 32 ? '.' : (BYTE)s[i]);
        out_pstr(p, &c, 1);
        drift += (f->scale / 10 * (long)font_width(f->font, c) / 100) * f->size
                 - advance(f, (BYTE)s[i], dm, widths, i, &berr) * 1000L;
        if (i + 1 < n && (drift > 1500 || drift < -1500)) {
            long k = drift / f->size;   /* thousandths of an em back */
            if (f->scale != 1000)
                k = k * 1000 / f->scale;
            if (k) {
                out_str(p, ")");
                out_int(p, k);
                out_str(p, "(");
                drift -= (f->scale != 1000 ? k * f->scale / 1000 : k) * f->size;
            }
        }
    }
    (void)from;
    out_str(p, ")] TJ ");
    if (f->scale != 1000)
        out_str(p, "100 Tz ");
    out_str(p, "ET\n");
    if (f->fi.dfUnderline)
        out_rect(p, x, base + f->size / 10, x + w, base + f->size / 10 + (f->size + 19) / 20, dm ? dm->TextColor : 0);
    if (f->fi.dfStrikeOut)
        out_rect(p, x, base - f->size / 4, x + w, base - f->size / 4 + (f->size + 19) / 20, dm ? dm->TextColor : 0);
    out_scan_flush(p);
    return MAKELONG(w, f->fi.dfPixHeight);
}

DWORD EXPORT StrBlt(LPVOID dev, short x, short y, LPRECT clip, LPCSTR s, short n, LPFONTINFO f,
                    LPDRAWMODE dm, LPTEXTXFORM xf)
{
    return ExtTextOut(dev, x, y, clip, s, n, f, dm, xf, 0, 0, 0);
}

WORD EXPORT GetCharWidth(LPVOID dev, LPSHORT buf, WORD first, WORD last, LPFONTINFO f,
                         LPDRAWMODE dm, LPTEXTXFORM xf)
{
    WORD ch;
    if (IS_BITMAP(dev))
        return dmGetCharWidth(dev, buf, first, last, f, dm, xf);
    if (!f || !buf)
        return 0;
    for (ch = first; ch <= last && ch < 256; ch++)
        *buf++ = char_width((DFONT *)f, (BYTE)ch);
    return 1;
}

/* are the three TrueType faces there? GDI enumerates them itself then, with
   their styles */
static BOOL tt_there(void)
{
    static BYTE known;
    TTPDF t;
    if (!known) {
        lstrcpy(t.face, "Liberation Sans");
        t.bold = t.italic = 0;
        known = tt_pdf(&t) ? 2 : 1;
    }
    return known == 2;
}

/* the device fonts, at 10 and 12 points (any other size too) */
typedef WORD (WINAPI *FONTPROC)(LPVOID, LPVOID, WORD, LPVOID);
WORD EXPORT EnumDFonts(LPVOID dev, LPCSTR face, FARPROC cb, LPVOID data)
{
    static const struct { const char *n; BYTE pf; } list[] = {
        { "Arial", 0x22 }, { "Courier New", 0x31 }, { "Symbol", 0x02 }, { "Times New Roman", 0x12 } };
    LOGFONT lf;
    DFONT f;
    short tm[16];                       /* TEXTMETRIC: 31 bytes */
    BYTE *t = (BYTE *)tm;
    WORD r = 1;
    int i, k, m, v;
    if (IS_BITMAP(dev))
        return 1;
    for (i = 0; i < 4; i++) {
        if (face && lstrcmpi(face, list[i].n))
            continue;
        if (i != 2 && tt_there())
            continue;
        for (v = 0; v < (face && i != 2 ? 4 : 1); v++)    /* regular, bold, italic, both */
        for (k = 0; k < (face ? 2 : 1); k++) {
            for (m = 0; m < (int)sizeof lf; m++)
                ((BYTE *)&lf)[m] = 0;
            for (m = 0; m < 16; m++)
                tm[m] = 0;
            lf.lfHeight = -((k ? 12 : 10) * RES / 72);
            lf.lfWeight = v & 1 ? 700 : 400;
            lf.lfItalic = v & 2 ? 1 : 0;
            lf.lfPitchAndFamily = list[i].pf;
            lstrcpy(lf.lfFaceName, list[i].n);
            font_realize(&lf, &f, 0);
            lf.lfHeight = f.fi.dfPixHeight;
            lf.lfWidth = f.fi.dfAvgWidth;
            lf.lfCharSet = f.fi.dfCharSet;
            lf.lfOutPrecision = 3, lf.lfClipPrecision = 2, lf.lfQuality = 1;
            tm[0] = f.fi.dfPixHeight, tm[1] = f.fi.dfAscent, tm[2] = tm[0] - tm[1];
            tm[3] = f.fi.dfInternalLeading, tm[4] = f.fi.dfExternalLeading;
            tm[5] = f.fi.dfAvgWidth, tm[6] = f.fi.dfMaxWidth, tm[7] = lf.lfWeight;
            t[16] = lf.lfItalic;
            t[19] = 32, t[20] = 255, t[21] = '.', t[22] = ' ', t[23] = f.fi.dfPitchAndFamily, t[24] = f.fi.dfCharSet;
            t[27] = t[29] = RES >> 8, t[28] = t[30] = (BYTE)RES;
            r = ((FONTPROC)cb)((LPVOID)&lf, (LPVOID)tm, 0x0002, data);  /* DEVICE_FONTTYPE */
            if (!r)
                return r;
        }
    }
    return r;
}
