/* mfmtest.c - kernel/mfm.c: tracks turned to any bit, sectors shifted, noise */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../kernel/mfm.h"
static FB in[18 * 512], out[18 * 512], a[26000], b[60000];
static int bit(const FB *p, long n) { return p[n >> 3] >> (7 - (n & 7)) & 1; }
int main(void)
{
    int t, i, bad = 0, runs3 = 0;
    for (t = 0; t < 400; t++) {
        int spt = t & 1 ? 18 : 9, cyl = rand() % 80, hurt = t % 5 == 4 ? rand() % spt : -1;
        long n = spt == 9 ? 12700 : 25400, len = spt == 9 ? 14400 : 28800, k, o, turn = rand() % (n * 8), ex = rand() % 9;
        FU all = (1u << spt) - 1, g, w;
        for (i = 0; i < spt * 512; i++) in[i] = (FB)(t % 3 ? rand() : t % 7 ? 0 : 0xA1);
        mfm_encode(a, n, cyl, t >> 1 & 1, spt, in);
        for (i = 0, k = 0; k < n * 8 - 200; k++)        /* never two ones together, nor four zeros */
            { static int z; if (bit(a, k)) { if (k && bit(a, k - 1)) runs3++; z = 0; } else if (++z > 3) runs3++; }
        memset(b, 0, sizeof b);
        for (k = 0, o = turn; k < len * 8; k++) {
            if (bit(a, o)) b[k >> 3] |= 0x80 >> (k & 7);
            if (++o == n * 8) o = ex;               /* the seam: some bits lost */
        }
        w = all;
        memset(out, 0, sizeof out);
        if (hurt >= 0) {                                /* every copy of a sector spoilt */
            in[hurt * 512 + 77] ^= 4;
            mfm_encode(a, n, cyl, t >> 1 & 1, spt, in);
            w = all;
        }
        g = mfm_decode(b, len, cyl, spt, out);
        if (hurt >= 0) in[hurt * 512 + 77] ^= 4;
        if (g != w || memcmp(in, out, spt * 512)) { bad++; printf("run %d: %x of %x\n", t, g, w); }
        if (mfm_decode(b, len, cyl + 1, spt, out)) bad++, printf("another cylinder taken\n");
        for (k = 0; k < 60; k++) b[rand() % len] ^= (FB)rand();      /* noise: whatever is good is right */
        memset(out, 0, sizeof out);
        g = mfm_decode(b, len, cyl, spt, out);
        for (i = 0; i < spt; i++) if (g >> i & 1 && memcmp(in + i * 512, out + i * 512, 512)) bad++, printf("run %d: noise accepted\n", t);
    }
    printf("400 tracks, %d wrong, %d bad cells\n", bad, runs3);
    return bad;
}
