/* ttpdf.h - what PDFWRITE needs of a TrueType font to put it in a file
   (gdi/ttfont.c tt_pdf) */
#ifndef TTPDF_H
#define TTPDF_H
typedef struct {
    char face[32];                      /* as asked for */
    BYTE bold, italic;
    BYTE symbol, fixed;
    char path[128], ps[64];             /* the .TTF, its PostScript name */
    short asc, desc, gap;               /* the cell, 1/1000 em */
    short box[4];
    short weight, angle;
    WORD w[256];                        /* the advances */
} TTPDF;
BOOL tt_pdf(TTPDF *t);
#endif
