/*
 * surf.c - drawing surfaces: the VGA's screen memory and GDI's memory
 * bitmaps (PBITMAP), one scan line of one plane at a time.
 *
 * The screen is mode 12h: four planes of 80 bytes a line, 480 lines, at
 * A000:0000 (__A000H). The drawing code works plane by plane: the
 * sequencer's map mask selects the one plane written, the graphics
 * controller's read map select the one read, write mode 0 with no
 * rotation, no function, no set/reset and every bit enabled, so a byte
 * written or read is that plane's eight pixels. (IBM VGA technical
 * reference; the register numbers are the standard VGA's.)
 *
 * Memory bitmaps are as the DDK's PBITMAP describes: lines top first, a
 * colour bitmap's four planes interleaved per line, split into 64K
 * segments of bmScanSegment lines (selectors __AHINCR apart) when the
 * bits are bigger than a segment.
 */
#include "vga.h"

/* the PDEVICE or PBITMAP GDI passed: the surface it describes. 0 for
   something that is neither. */
int surf_get(SURF *s, LPVOID dev)
{
    if (!surf_get_lazy(s, dev))
        return 0;
    if (s->vid)
        bl_sync();
    return 1;
}
int surf_get_lazy(SURF *s, LPVOID dev)
{
    LPPBITMAP b = (LPPBITMAP)dev;
    if (!dev)
        return 0;
#ifdef SVGA
    if (pk_mode)
        return pk_surf_get(s, dev);
    s->bpp = 1;
    s->Bpp = 0;
#endif
    if (b->bmType != 0) {
        /* the screen is not Windows' (Disable; a full-screen DOS VM in
           386 Enhanced mode, vga.c scr_switch): nothing to draw on */
        if (!enabled)
            return 0;
        s->planes = 4;
        s->vid = 1;
        s->screen = 0;                  /* drawn as a memory bitmap */
        s->width = SCR_W;
        s->height = SCR_H;
        s->wbytes = SCR_WB;
        s->bits = scr.planes;
        s->sel = (WORD)((DWORD)s->bits >> 16);
        s->off = OFFSETOF(s->bits);
        s->scanseg = 0;
        s->segincr = 0;
        s->fill = 0;
        return 1;
    }
    s->screen = s->vid = 0;
    s->planes = b->bmPlanes == 1 && b->bmBitsPixel == 1 ? 1 : 4;
    s->width = b->bmWidth;
    s->height = b->bmHeight;
    s->wbytes = b->bmWidthBytes;
    s->bits = (BYTE *)b->bmBits;
    s->sel = (WORD)((DWORD)b->bmBits >> 16);
    s->off = OFFSETOF(b->bmBits);
    s->scanseg = b->bmScanSegment;
    s->segincr = b->bmSegmentIndex ? (WORD)b->bmSegmentIndex : ahincr;
    s->fill = b->bmFillBytes;
    /* one segment: the lines simply follow each other */
    if (!b->bmSegmentIndex)
        s->scanseg = 0;
    return 1;
}

/* the bytes of line y, plane p (the screen: the plane must be selected
   with scr_plane before they are used) */
BYTE __far *surf_line(SURF *s, int y, int plane)
{
    DWORD line = (DWORD)s->wbytes * s->planes;
    if (!s->scanseg)
        return s->bits + y * line + (WORD)plane * s->wbytes;
    return s->bits + ((DWORD)(y / s->scanseg) << 16) + (y % s->scanseg) * line + (WORD)plane * s->wbytes;
}

/* the screen's plane for the next reads and writes */
void scr_plane(int plane) {}
void scr_reset(void) {}
void scr_begin(int x0, int y0, int x1, int y1) {}
void scr_end(void) {}

/* r cut to the clip rectangle (if any) and the surface; FALSE when
   nothing is left */
int clip_rect(RECT *r, LPRECT clip, SURF *s)
{
    if (clip) {
        if (r->left < clip->left)
            r->left = clip->left;
        if (r->top < clip->top)
            r->top = clip->top;
        if (r->right > clip->right)
            r->right = clip->right;
        if (r->bottom > clip->bottom)
            r->bottom = clip->bottom;
    }
    if (s) {
        if (r->left < 0)
            r->left = 0;
        if (r->top < 0)
            r->top = 0;
        if (r->right > s->width)
            r->right = s->width;
        if (r->bottom > s->height)
            r->bottom = s->height;
    }
    return r->left < r->right && r->top < r->bottom;
}
