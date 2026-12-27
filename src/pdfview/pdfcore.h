/* pdfcore.h - what the window (16-bit int) and the PDF engine in core/
   (32-bit int) share: only longs and pointers */
#ifndef PDFCORE_H
#define PDFCORE_H
#define PDE_OK 0
#define PDE_NOTPDF 1
#define PDE_BROKEN 2
#define PDE_LOCKED 3
#define PDE_MEMORY 4
#define PDE_STOPPED 5
typedef struct {
    unsigned char *p;                   /* a byte a pixel: pd_palette's colours */
    long w, h, rowbytes;                /* the rows held */
    long y0, full;                      /* the first one's place; the page's height in all */
    long mono;                          /* for paper: no smoothing */
} PDCANVAS;
long pd_open(const unsigned char *data, long n);        /* the file stays the caller's */
void pd_close(void);
long pd_pages(void);
void pd_size(long page, long *w, long *h);              /* 1/100 point, turned as it is shown */
long pd_render(long page, const PDCANVAS *c);
const unsigned char *pd_palette(void);                  /* 256 of r, g, b */
long pd_missing(void);                                  /* pictures the last page had that cannot be shown */
/* the caller's */
void *px_alloc(long n);
void px_free(void *p);
long px_tick(long percent);                             /* 1: stop */
const unsigned char *px_font(long i, long *n);          /* the program's own fonts, 0-12; NULL without */
#endif
