/* fax.h - CCITT Group 3 and 4: 1 bits white (as PDF has them without BlackIs1) */
typedef struct { const u8 *p; i32 n, at; } Fb;          /* at: bits */
static u32 peek(const Fb *b, int k)
{
    u32 v = 0;
    i32 i = b->at >> 3;
    int j;
    for (j = 0; j < 4; j++) v = v << 8 | (i + j < b->n ? b->p[i + j] : 0);
    return v << (b->at & 7) >> (32 - k);
}
/* length << 8 | bits, in order of code within each length: value, run */
static const struct { u8 len; u16 code; i16 run; } fw[] = {
    {4,7,2},{4,8,3},{4,11,4},{4,12,5},{4,14,6},{4,15,7},{5,18,128},{5,19,8},{5,20,9},{5,27,64},{5,7,10},{5,8,11},{6,23,192},{6,24,1664},{6,42,16},{6,43,17},{6,3,13},{6,52,14},{6,53,15},{6,7,1},{6,8,12},
    {7,12,19},{7,19,26},{7,23,21},{7,24,28},{7,3,22},{7,36,27},{7,39,18},{7,4,23},{7,40,24},{7,43,25},{7,55,256},{7,8,20},
    {8,53,0},{8,2,29},{8,3,30},{8,26,31},{8,27,32},{8,18,33},{8,19,34},{8,20,35},{8,21,36},{8,22,37},{8,23,38},{8,40,39},{8,41,40},{8,42,41},{8,43,42},{8,44,43},{8,45,44},{8,4,45},{8,5,46},{8,10,47},{8,11,48},
    {8,82,49},{8,83,50},{8,84,51},{8,85,52},{8,36,53},{8,37,54},{8,88,55},{8,89,56},{8,90,57},{8,91,58},{8,74,59},{8,75,60},{8,50,61},{8,51,62},{8,52,63},
    {8,54,320},{8,55,384},{8,100,448},{8,101,512},{8,104,576},{8,103,640},{9,204,704},{9,205,768},{9,210,832},{9,211,896},{9,212,960},{9,213,1024},{9,214,1088},{9,215,1152},{9,216,1216},{9,217,1280},{9,218,1344},{9,219,1408},{9,152,1472},{9,153,1536},{9,154,1600},{9,155,1728},{0,0,0} };
static const struct { u8 len; u16 code; i16 run; } fb_[] = {
    {2,3,2},{2,2,3},{3,2,1},{3,3,4},{4,3,5},{4,2,6},{5,3,7},{6,5,8},{6,4,9},{7,4,10},{7,5,11},{7,7,12},{8,4,13},{8,7,14},{9,24,15},{10,55,0},{10,23,16},{10,24,17},{10,8,18},{10,15,64},
    {11,103,19},{11,104,20},{11,108,21},{11,55,22},{11,40,23},{11,23,24},{11,24,25},{12,202,26},{12,203,27},{12,204,28},{12,205,29},{12,104,30},{12,105,31},{12,106,32},{12,107,33},{12,210,34},{12,211,35},{12,212,36},{12,213,37},{12,214,38},{12,215,39},{12,108,40},{12,109,41},{12,218,42},{12,219,43},{12,84,44},{12,85,45},{12,86,46},{12,87,47},{12,100,48},{12,101,49},{12,82,50},{12,83,51},{12,36,52},{12,55,53},{12,56,54},{12,39,55},{12,40,56},{12,88,57},{12,89,58},{12,43,59},{12,44,60},{12,90,61},{12,102,62},{12,103,63},
    {12,200,128},{12,201,192},{12,91,256},{12,51,320},{12,52,384},{12,53,448},{13,108,512},{13,109,576},{13,74,640},{13,75,704},{13,76,768},{13,77,832},{13,114,896},{13,115,960},{13,116,1024},{13,117,1088},{13,118,1152},{13,119,1216},{13,82,1280},{13,83,1344},{13,84,1408},{13,85,1472},{13,90,1536},{13,91,1600},{13,100,1664},{13,101,1728},{0,0,0} };
static const struct { u8 len; u16 code; i16 run; } fx_[] = {
    {11,8,1792},{11,12,1856},{11,13,1920},{12,18,1984},{12,19,2048},{12,20,2112},{12,21,2176},{12,22,2240},{12,23,2304},{12,28,2368},{12,29,2432},{12,30,2496},{12,31,2560},{0,0,0} };
static u16 *ftw, *ftb;                  /* 13 bits: length << 12 | run + 1 */
static void ftabs(void)
{
    int i, k;
#define ADD(T, c) for (k = 0; k < 1 << (13 - (c).len); k++) T[(c).code << (13 - (c).len) | k] = (c).len << 12 | ((c).run + 1);
    ftw = pool_alloc(&pg, 16384), ftb = pool_alloc(&pg, 16384);
    for (i = 0; fw[i].len; i++) ADD(ftw, fw[i])
    for (i = 0; fb_[i].len; i++) ADD(ftb, fb_[i])
    for (i = 0; fx_[i].len; i++) { ADD(ftw, fx_[i]) ADD(ftb, fx_[i]) }
}
static i32 frun(Fb *b, int black)       /* -1: no such code */
{
    i32 r = 0;
    for (;;) {
        u16 v = (black ? ftb : ftw)[peek(b, 13)];
        if (!v) return -1;
        b->at += v >> 12;
        r += (v & 4095) - 1;
        if ((v & 4095) - 1 < 64) return r;
    }
}
static u8 *fax(const u8 *s, i32 n, const Obj *pm, i32 w, i32 h)
{
    i32 k = inum(dget(pm, "K"), 0), cols = inum(dget(pm, "Columns"), 1728), rb, y, rowb = (w + 7) / 8;
    int align = dget(pm, "EncodedByteAlign")->t == T_BOOL && dget(pm, "EncodedByteAlign")->u.i;
    int b1 = dget(pm, "BlackIs1")->t == T_BOOL && dget(pm, "BlackIs1")->u.i;
    u8 *o = pool_alloc(&pg, rowb * h + 1);
    i32 *ref, *cur, *t;
    Fb b;
    memset(o, 255, rowb * h);
    if (cols < 1 || cols > 30000) return o;
    (void)rb;
    ftabs();
    b.p = s, b.n = n, b.at = 0;
    ref = pool_alloc(&pg, (cols + 6) * 4), cur = pool_alloc(&pg, (cols + 6) * 4);
    ref[0] = ref[1] = ref[2] = cols;
    for (y = 0; y < h && b.at < n * 8; y++) {
        i32 a0 = 0, nc = 0, ri = 0;
        int col = 0, two = k < 0, first = 1;
        if (align) b.at = (b.at + 7) & ~7;
        if (k >= 0) {
            i32 lim = b.at + 64;
            while (b.at < lim && peek(&b, 12) == 0) b.at++;
            if (peek(&b, 12) == 1) b.at += 12;
            if (k > 0) two = !peek(&b, 1), b.at++;
        } else if (peek(&b, 24) == 0x1001) break;
        if (!two) {
            while (a0 < cols) {
                i32 r = frun(&b, col);
                if (r < 0) break;
                a0 = MIN(a0 + r, cols);
                cur[nc++] = a0;
                col ^= 1;
            }
        } else
            while (a0 < cols) {
                i32 b0, b2;
                u32 v = peek(&b, 7);
                /* b1: the reference's first change past a0 to the other colour */
                ri = col;
                while (ref[ri] < cols && (ref[ri] < a0 || (ref[ri] == a0 && !first))) ri += 2;
                b0 = ref[ri], b2 = b0 < cols ? ref[ri + 1] : cols;
                if (v >> 6) { b.at++, a0 = b0; cur[nc++] = a0, col ^= 1; }
                else if (v >> 4 == 3 || v >> 4 == 2) { b.at += 3, a0 = b0 + (v >> 4 == 3 ? 1 : -1); cur[nc++] = a0, col ^= 1; }
                else if (v >> 4 == 1) {
                    i32 r, q;
                    b.at += 3;
                    if ((r = frun(&b, col)) < 0 || (q = frun(&b, !col)) < 0) goto done;
                    a0 = MIN(a0 + r, cols), cur[nc++] = a0;
                    a0 = MIN(a0 + q, cols), cur[nc++] = a0;
                } else if (v >> 3 == 1) b.at += 4, a0 = b2;
                else if (v >> 1 == 3 || v >> 1 == 2) { b.at += 6, a0 = b0 + (v >> 1 == 3 ? 2 : -2); cur[nc++] = a0, col ^= 1; }
                else if (v == 3 || v == 2) { b.at += 7, a0 = b0 + (v == 3 ? 3 : -3); cur[nc++] = a0, col ^= 1; }
                else goto done;
                if (a0 < 0) a0 = 0;
                first = 0;
                if (nc > cols) break;
            }
        cur[nc] = cur[nc + 1] = cur[nc + 2] = cols;
        {
            i32 i, x;
            u8 *r = o + y * rowb;
            for (i = 0; i < nc; i += 2)
                for (x = MAX(cur[i], 0); x < cur[i + 1] && x < w; x++) r[x >> 3] &= ~(0x80 >> (x & 7));
        }
        t = ref, ref = cur, cur = t;
    }
done:
    if (b1) for (y = 0; y < rowb * h; y++) o[y] ^= 255;
    pool_free(&pg, ref), pool_free(&pg, cur), pool_free(&pg, ftw), pool_free(&pg, ftb);
    return o;
}
