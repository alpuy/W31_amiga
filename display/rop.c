/*
 * rop.c - raster operations on bytes (eight pixels of one plane).
 *
 * A ternary raster operation (DDK, "Raster Operations"; the SDK's BitBlt)
 * is the truth table of the result over pattern P, source S and
 * destination D: bit (P*4 + S*2 + D) of the ROP code's byte 2 is the
 * result for those inputs. A binary one (ROP2, 1-16, the DRAWMODE's Rop2)
 * combines pen P and D: bit (P*2 + D) of Rop2 - 1. Every operation is
 * computed from its truth table; the common ones have their own loops.
 */
#include "vga.h"

/* the result of ROP3 rop on bytes p, s, d */
BYTE rop3_apply(BYTE rop, BYTE p, BYTE s, BYTE d)
{
    BYTE r = 0;
    switch (rop) {
    case 0x00: return 0;
    case 0xFF: return 0xFF;
    case 0xCC: return s;
    case 0xF0: return p;
    case 0xAA: return d;
    case 0x55: return (BYTE)~d;
    case 0x33: return (BYTE)~s;
    case 0x0F: return (BYTE)~p;
    case 0x66: return s ^ d;
    case 0x5A: return p ^ d;
    case 0x88: return s & d;
    case 0xEE: return s | d;
    case 0xC0: return p & s;
    case 0xBB: return (BYTE)(~s | d);
    case 0x44: return s & (BYTE)~d;
    case 0x11: return (BYTE)~(s | d);
    case 0x22: return (BYTE)(~s & d);
    case 0xA0: return p & d;
    case 0xFA: return p | d;
    case 0xFB: return (BYTE)(p | ~s | d);
    case 0xE2: return (BYTE)((s & p) | (~s & d));   /* DSPDxax */
    case 0xB8: return (BYTE)((s & d) | (~s & p));   /* PSDPxax */
    }
    if (rop & 0x01) r |= (BYTE)(~p & ~s & ~d);
    if (rop & 0x02) r |= (BYTE)(~p & ~s & d);
    if (rop & 0x04) r |= (BYTE)(~p & s & ~d);
    if (rop & 0x08) r |= (BYTE)(~p & s & d);
    if (rop & 0x10) r |= (BYTE)(p & ~s & ~d);
    if (rop & 0x20) r |= (BYTE)(p & ~s & d);
    if (rop & 0x40) r |= (BYTE)(p & s & ~d);
    if (rop & 0x80) r |= (BYTE)(p & s & d);
    return r;
}

/* the ROP3 that does what ROP2 r2 does with the pen as the pattern */
BYTE rop2_to_rop3(int r2)
{
    BYTE t = (BYTE)(r2 - 1) & 15, r = 0;
    int i;
    for (i = 0; i < 8; i++) {
        int p = (i >> 2) & 1, d = i & 1;
        if (t & (1 << (p * 2 + d)))
            r |= (BYTE)(1 << i);
    }
    return r;
}

/* n bytes of one plane: d[i] = rop(pat, src[i], d[i]) within the masks
   (lmask the first byte's pixels, rmask the last's); src may be NULL when
   the operation has no source */
void rop_run(BYTE rop, BYTE __far *d, const BYTE *src, BYTE pat, WORD n, BYTE lmask, BYTE rmask)
{
    WORD i, start = 0, end = n, cnt;
    BYTE v, s;
    if (!n)
        return;
    if (n == 1) {
        lmask &= rmask;
        rmask = 0xFF;
    }
    if (lmask != 0xFF) {
        v = d[0];
        s = src ? src[0] : 0;
        d[0] = (BYTE)((rop3_apply(rop, pat, s, v) & lmask) | (v & ~lmask));
        start = 1;
    }
    if (end > start && rmask != 0xFF) {
        WORD last = end - 1;
        v = d[last];
        s = src ? src[last] : 0;
        d[last] = (BYTE)((rop3_apply(rop, pat, s, v) & rmask) | (v & ~rmask));
        end = last;
    }
    cnt = end - start;
    if (!cnt)
        return;
    /* 32 bits at a time from the destination's first long on */
    if (cnt >= 8 && src && rop != 0xCC && rop != 0xF0 && rop != 0x00 && rop != 0xFF && rop != 0xAA) {
        DWORD t0, t1, y0, y1, sl, dl;
        const BYTE *sp;
        t0 = rop3_apply(rop, pat, 0, 0);
        t1 = rop3_apply(rop, pat, 0xFF, 0);
        y0 = t0 ^ rop3_apply(rop, pat, 0, 0xFF), y1 = t1 ^ rop3_apply(rop, pat, 0xFF, 0xFF);
        while ((DWORD)(d + start) & 3) {
            s = src[start], v = d[start];
            d[start] = (BYTE)(((t1 ^ (v & y1)) & s) | ((t0 ^ (v & y0)) & ~s));
            start++;
        }
        t0 |= t0 << 8, t0 |= t0 << 16, t1 |= t1 << 8, t1 |= t1 << 16;
        y0 |= y0 << 8, y0 |= y0 << 16, y1 |= y1 << 8, y1 |= y1 << 16;
        sp = src + start;
        if (rop == 0x66)
            for (; start + 4 <= end; start += 4, sp += 4) {
                if ((sl = *(DWORD *)sp) != 0)
                    *(DWORD *)(d + start) ^= sl;
            }
        else if (rop == 0x88)
            for (; start + 4 <= end; start += 4, sp += 4) {
                if ((sl = *(DWORD *)sp) != 0xFFFFFFFFUL)
                    *(DWORD *)(d + start) &= sl;
            }
        else
            for (; start + 4 <= end; start += 4, sp += 4) {
                sl = *(DWORD *)sp, dl = *(DWORD *)(d + start);
                *(DWORD *)(d + start) = ((t1 ^ (dl & y1)) & sl) | ((t0 ^ (dl & y0)) & ~sl);
            }
        cnt = end - start;
        if (!cnt)
            return;
    }
    switch (rop) {
    case 0xCC:
        if (src)
            memcpyf(d + start, src + start, cnt);
        else
            memsetf(d + start, 0, cnt);
        return;
    case 0xF0:
        memsetf(d + start, pat, cnt);
        return;
    case 0x00:
        memsetf(d + start, 0, cnt);
        return;
    case 0xFF:
        memsetf(d + start, 0xFF, cnt);
        return;
    case 0xAA:
        return;
    case 0x55:
        for (i = start; i < end; i++)
            d[i] = (BYTE)~d[i];
        return;
    case 0x5A:
        if (pat)
            for (i = start; i < end; i++)
                d[i] ^= pat;
        return;
    case 0x66:
        if (src)
            for (i = start; i < end; i++)
                d[i] ^= src[i];
        return;
    case 0x88:
        if (src)
            for (i = start; i < end; i++)
                d[i] &= src[i];
        else
            memsetf(d + start, 0, cnt);
        return;
    case 0xEE:
        if (src)
            for (i = start; i < end; i++)
                d[i] |= src[i];
        return;
    }
    /* any other: the results for each source and destination bit first */
    {
        BYTE r00 = rop3_apply(rop, pat, 0, 0), r01 = rop3_apply(rop, pat, 0, 0xFF),
             r10 = rop3_apply(rop, pat, 0xFF, 0), r11 = rop3_apply(rop, pat, 0xFF, 0xFF);
        BYTE x0 = r00 ^ r01, x1 = r10 ^ r11;
        for (i = start; i < end; i++) {
            s = src ? src[i] : 0;
            v = d[i];
            d[i] = (BYTE)(((r10 ^ (v & x1)) & s) | ((r00 ^ (v & x0)) & ~s));
        }
    }
}
