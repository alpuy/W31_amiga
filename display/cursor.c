/* cursor.c - the mouse pointer: the machine's own (a sprite), which moves
   with the mouse at interrupt time and needs no care while drawing. */
#include "vga.h"
void cursor_exclude(int x0, int y0, int x1, int y1) {}
void cursor_unexclude(void) {}
void cursor_init(void) {}
void cursor_off(void) { sys->cursor(0, 0, 0L, 0L); }
void cursor_trail(int on, int size) {}
void cursor_decay(int ticks) {}
void save_discard(void) {}

void EXPORT SetCursor(LPCURSORSHAPE cs)
{
    static BYTE a[128], x[128];
    int r, c, h, wb;
    const BYTE *bits;
    if (!cs) {
        sys->cursor(0, 0, 0L, 0L);
        return;
    }
    h = cs->csHeight > 32 ? 32 : cs->csHeight;
    wb = cs->csWidthBytes;
    bits = (const BYTE *)cs->csBits;
    for (r = 0; r < 32; r++)
        for (c = 0; c < 4; c++) {
            a[r * 4 + c] = r < h && c < wb ? bits[r * wb + c] : 0xFF;
            x[r * 4 + c] = r < h && c < wb ? bits[(cs->csHeight + r) * wb + c] : 0;
        }
    sys->cursor(a, x, (long)cs->csHotX, (long)cs->csHotY);
}
void EXPORT MoveCursor(WORD x, WORD y) { sys->movecursor((long)x, (long)y); }
void EXPORT CheckCursor(void) {}
WORD EXPORT Inquire(short *ci) { ci[0] = 1; ci[1] = 2; return 4; }
WORD EXPORT SaveScreenBitmap(LPRECT rc, WORD cmd) { return 0; }
