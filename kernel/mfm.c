/*
 * mfm.c - a PC floppy's track as the drive gives and takes it: the IBM
 * System 34 format, MFM. The bits of a track read begin anywhere, and each
 * sector may be shifted from the one before (each was written on its own).
 */
#include "mfm.h"
#ifdef __m68k__
#define BE32(p) (*(const FU *)(const void *)(p))
#else
#define BE32(p) ((FU)(p)[0] << 24 | (FU)(p)[1] << 16 | (FU)(p)[2] << 8 | (FU)(p)[3])
#endif
static unsigned short crct[256], spr[256];
static FB dec[256];                     /* a byte of the track's four data bits */
static FB may[256];                     /* it may be a part of the sync words */

static void tables(void)
{
    int i, k;
    for (i = 0; i < 256; i++) {
        unsigned short c = (unsigned short)(i << 8), s = 0;
        for (k = 0; k < 8; k++)
            c = (unsigned short)(c & 0x8000 ? c << 1 ^ 0x1021 : c << 1);
        for (k = 0; k < 8; k++)
            if (i >> k & 1)
                s |= (unsigned short)(1 << 2 * k);
        crct[i] = c, spr[i] = s;
        dec[i] = (FB)((i >> 3 & 8) | (i >> 2 & 4) | (i >> 1 & 2) | (i & 1));
    }
    for (k = 0; k < 16; k++)
        may[(0x44894489UL >> k) & 255] = 1;
}
#define CRC(c, b) ((unsigned short)((c) << 8 ^ crct[((c) >> 8 ^ (b)) & 255]))
/* the 16 bits at bit n */
static FU w16_(const FB *r, FU n) { return (BE32(r + (n >> 3)) << (n & 7)) >> 16 & 0xFFFF; }
static int byte(const FB *r, FU n) { FU w = w16_(r, n); return dec[w >> 8] << 4 | dec[w & 255]; }

/* the bit after the next run of sync words, from byte p; 0: no more */
static FU sync(const FB *r, FU p, FU end)
{
    int k;
    for (p += 2; p + 8 < end; p += 3)   /* one of these is well inside the three */
        if (may[r[p]])
            for (k = 0; k < 32; k++) {
                FU at = p * 8 - 16 + k;
                if (w16_(r, at) == 0x4489 && w16_(r, at + 16) == 0x4489) {
                    while (at + 32 < end * 8 && w16_(r, at) == 0x4489)
                        at += 16;
                    return at;
                }
            }
    return 0;
}
FU mfm_decode(const FB *raw, FU n, int cyl, int spt, FB *out)
{
    FU at = 0, good = 0, all = ((FU)1 << spt) - 1, p = 0;
    int want = -1, i;
    if (!spr[1])
        tables();
    while (good != all && (at = sync(raw, p, n)) != 0) {
        unsigned short c = 0xCDB4;      /* after A1 A1 A1 */
        int m = byte(raw, at);
        p = at >> 3;
        c = CRC(c, m);
        if (m == 0xFE) {
            FB id[6];
            want = -1;
            if (at + 7 * 16 + 32 > n * 8)
                break;
            for (i = 0; i < 6; i++)
                id[i] = (FB)byte(raw, at + 16 + i * 16), c = CRC(c, id[i]);
            if (!c && id[0] == cyl && id[2] >= 1 && id[2] <= spt && id[3] == 2)
                want = id[2] - 1;
        } else if ((m == 0xFB || m == 0xF8) && want >= 0) {
            FB *o = out + want * 512L;
            int s = (int)(at & 7);
            const FB *q = raw + (at >> 3) + 2;
            if (at + 515 * 16 + 32 > n * 8)
                break;
            if (!(good >> want & 1)) {
                for (i = 0; i < 512; i++, q += 2) {
                    FU w = BE32(q) << s;
                    int b = dec[w >> 24] << 4 | dec[w >> 16 & 255];
                    *o++ = (FB)b;
                    c = CRC(c, b);
                }
                for (i = 0; i < 2; i++)
                    c = CRC(c, byte(raw, at + (513 + i) * 16));
                if (!c)
                    good |= (FU)1 << want;
            }
            if (good >> want & 1)
                p = (at >> 3) + 1028;
            want = -1;
        }
    }
    return good;
}

static FB *wp;
static FU last;
static void w(int b)
{
    FU s = spr[b & 255], v = s | (~(s << 1 | s >> 1 | last << 15) & 0xAAAA);
    *wp++ = (FB)(v >> 8), *wp++ = (FB)v;
    last = v & 1;
}
static void ws(int b, int n) { while (n--) w(b); }
static void mark(int hi, int lo) { int i; for (i = 0; i < 3; i++) *wp++ = (FB)hi, *wp++ = (FB)lo; last = lo & 1; }
void mfm_encode(FB *raw, FU n, int cyl, int side, int spt, const FB *in)
{
    FB *end = raw + n;
    int s, i;
    if (!spr[1])
        tables();
    wp = raw, last = 0;
    ws(0x4E, 80), ws(0, 12), mark(0x52, 0x24), w(0xFC), ws(0x4E, 50);
    for (s = 0; s < spt; s++) {
        unsigned short c = 0xCDB4;
        FB id[5];
        ws(0, 12), mark(0x44, 0x89);
        id[0] = 0xFE, id[1] = (FB)cyl, id[2] = (FB)side, id[3] = (FB)(s + 1), id[4] = 2;
        for (i = 0; i < 5; i++)
            w(id[i]), c = CRC(c, id[i]);
        w(c >> 8), w(c & 255);
        ws(0x4E, 22), ws(0, 12), mark(0x44, 0x89);
        c = 0xCDB4;
        w(0xFB), c = CRC(c, 0xFB);
        for (i = 0; i < 512; i++, in++)
            w(*in), c = CRC(c, *in);
        w(c >> 8), w(c & 255);
        ws(0x4E, 80);
    }
    while (wp < end)
        w(0x4E);
}
