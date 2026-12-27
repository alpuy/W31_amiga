/*
 * icon.c - w16 SHELL.DLL: ExtractIcon (SHELL.34), ExtractAssociatedIcon
 * (SHELL.36) and InternalExtractIcon (SHELL.39).
 *
 * Icons come from a Windows program or library (the NE resource table:
 * the Windows 3.1 SDK's executable-file format) or an .ICO file (the
 * SDK's icon file format). Observed (probe SH6): an .ICO file holds one
 * icon whatever its number of images; a file that is neither (a text
 * file, a DOS program) gives the count 0 and the "icon" 1 at any index; a
 * missing file, a directory, an index past the end give NULL; no
 * extension is added to the name, which is searched for as OpenFile does.
 * The icon made is the one LoadIcon would make: the image is chosen by
 * USER's GetIconID (USER.455) from the group and made a device icon by
 * LoadIconHandler (USER.456) in a block from DirectResAlloc (KERNEL.168),
 * as SHELL.DLL's imports suggest (Schulman et al., Undocumented Windows,
 * ch. 5-6); the icon blocks matched Windows 3.1's byte for byte (SH6).
 */
#include "shell.h"
#include "low.h"

#define RT_ICON_N        3
#define RT_GROUP_ICON_N  14

typedef struct {
    HFILE f;
    int kind;                   /* 0 none, 1 not icons (gives 1), 2 NE, 3 ICO */
    WORD count;                 /* icons */
    DWORD restab;               /* NE: the resource table's file offset */
    DWORD tabend;               /* and the end of the table */
    HINSTANCE res;              /* its resources (k_resfile) */
} ICONFILE;

static int rd(HFILE f, DWORD at, void __far *p, WORD n)
{
    if (_llseek(f, at, 0) != (LONG)at)
        return 0;
    return _lread(f, (LPSTR)p, n) == n;
}

static WORD sw(WORD v) { return (WORD)((v << 8) | (v >> 8)); }
static DWORD sl(DWORD v) { return ((DWORD)sw((WORD)v) << 16) | sw((WORD)(v >> 16)); }

/* a program's or library's icons come from its resource table, which
   KERNEL reads (k_resfile); an .ICO file is as on a PC, low byte first */
static void open_icons(ICONFILE *x, LPCSTR file)
{
    OFSTRUCT of;
    WORD mz[3];
    WORD n = 0;
    x->kind = 0;
    x->count = 0;
    x->res = 0;
    if (!file || !*file)
        return;
    x->f = OpenFile(file, &of, OF_READ);
    if (x->f == HFILE_ERROR)
        return;
    x->kind = 1;
    if (rd(x->f, 0, mz, 6) && mz[0] == 0xE310 && mz[1] == 1) {
        x->kind = 4;                    /* Workbench's .info */
        x->count = 1;
        return;
    }
    if (rd(x->f, 0, mz, 6) && mz[0] == 0 && mz[1] == 0x0100) {
        if (mz[2]) {
            x->kind = 3;
            x->count = 1;
        }
        return;
    }
    x->res = k_resfile(of.szPathName);
    if (!x->res)
        return;
    x->kind = 2;
    while (k_nth_resource(x->res, RT_GROUP_ICON, n, 0))
        n++;
    x->count = n;
}

static void close_icons(ICONFILE *x)
{
    _lclose(x->f);
    if (x->res)
        k_resfile_free(x->res);
}

static HGLOBAL res_block(HINSTANCE inst, HINSTANCE m, HRSRC r, WORD type)
{
    HGLOBAL h, g;
    WORD n = (WORD)SizeofResource(m, r);
    if (!r || !n || !(g = LoadResource(m, r)))
        return NULL;
    h = DirectResAlloc(inst, type, n);
    if (h)
        sh_move(GlobalLock(h), GlobalLock(g), n);
    FreeResource(g);
    return h;
}

static HGLOBAL read_block(HINSTANCE inst, HFILE f, WORD type, DWORD off, DWORD len)
{
    HGLOBAL h;
    void __far *p;
    if (!len || len > 0xFFF0L)
        return NULL;
    h = DirectResAlloc(inst, type, (WORD)len);
    if (!h)
        return NULL;
    p = GlobalLock(h);
    if (!p || !rd(f, off, p, (WORD)len)) {
        if (p)
            GlobalUnlock(h);
        GlobalFree(h);
        return NULL;
    }
    GlobalUnlock(h);
    return h;
}

/* which image of a group directory (NEWHEADER, then 14-byte entries with
   the id in the last WORD): USER's choice; when USER chooses none, the
   32x32 image with the most colours up to 16 (UNVERIFIED: whether
   Windows 3.1 then takes one; USER's rule itself is GetIconID's) */
static WORD pick(HGLOBAL group)
{
    const BYTE __far *g;
    WORD id = GetIconID(group, RT_ICON_N), n, i, best = 0, bestscore = 0;
    DWORD size = GlobalSize(group);
    if (id)
        return id;
    g = (const BYTE __far *)GlobalLock(group);
    if (!g)
        return 0;
    n = size >= 6 ? *(const WORD __far *)(g + 4) : 0;
    if ((DWORD)n * 14 + 6 > size)               /* no further than the block */
        n = size >= 6 ? (WORD)((size - 6) / 14) : 0;
    for (i = 0; i < n; i++) {
        const BYTE __far *e = g + 6 + i * 14;
        WORD colors = e[2] ? e[2] : 256, score;
        score = (e[0] == 32 && e[1] == 32 ? 0x1000 : 0) + (colors <= 16 ? colors : 1);
        if (score > bestscore) {
            bestscore = score;
            best = *(const WORD __far *)(e + 12);
        }
    }
    GlobalUnlock(group);
    return best;
}

static HICON make_icon(HGLOBAL h)
{
    HICON i = LoadIconHandler(h, TRUE);
    if (!i)
        GlobalFree(h);
    return i;
}

/* ---- Workbench's icons: the DiskObject, DrawerData, the Image and its bit
   planes; from AmigaOS 3.5 on, after them, an IFF FORM ICON with a coloured
   one. Made a 32 x 32 one of VGA's colours ---- */
static const BYTE vga[16][3] = { {0,0,0},{0,0,128},{0,128,0},{0,128,128},{128,0,0},{128,0,128},{128,128,0},{128,128,128},
    {192,192,192},{0,0,255},{0,255,0},{0,255,255},{255,0,0},{255,0,255},{255,255,0},{255,255,255} };  /* B G R */
#define CLEAR 0xFF

static BYTE nearest(long r, long g, long b)
{
    long best = 0x7FFFFFFFL;
    int i, k = 0;
    for (i = 0; i < 16; i++) {
        long x = b - vga[i][0], y = g - vga[i][1], z = r - vga[i][2];
        long e = x * x * 2 + y * y * 4 + z * z * 3;
        if (e < best)
            best = e, k = i;
    }
    return (BYTE)k;
}

/* a cx x cy icon of points c, the top line first */
static HICON of_points(HINSTANCE inst, const BYTE *c, int cx, int cy)
{
    int xr = (cx * 4 + 31) / 32 * 4, ar = (cx + 31) / 32 * 4, i, x, y;
    long n = 104 + (long)(xr + ar) * cy;
    HGLOBAL img = DirectResAlloc(inst, RT_ICON_N, (WORD)n);
    BITMAPINFOHEADER *b;
    BYTE *q;
    if (!img)
        return NULL;
    q = (BYTE *)GlobalLock(img);
    sh_fill(q, 0, (WORD)n);
    b = (BITMAPINFOHEADER *)q;
    b->biSize = 40, b->biWidth = cx, b->biHeight = cy * 2, b->biPlanes = 1, b->biBitCount = 4;
    b->biSizeImage = n - 104;
    for (i = 0; i < 16; i++)
        for (x = 0; x < 3; x++)
            q[40 + i * 4 + x] = vga[i][x];
    for (y = 0; y < cy; y++) {
        BYTE *xo = q + 104 + (long)(cy - 1 - y) * xr, *ao = q + 104 + (long)xr * cy + (long)(cy - 1 - y) * ar;
        for (x = 0; x < cx; x++, c++)
            if (*c != CLEAR)
                xo[x / 2] |= x & 1 ? *c : *c << 4;
            else
                ao[x / 8] |= 0x80 >> (x & 7);
    }
    GlobalUnlock(img);
    return make_icon(img);
}

/* where each of cx points comes from in w: at[i] to at[i + 1], or one point
   (dw of them from x0 on; -1 outside) */
static void spans(int *from, int *to, long cx, long dw, long w)
{
    long i, x0 = (cx - dw) / 2;
    for (i = 0; i < cx; i++) {
        from[i] = to[i] = -1;
        if (i >= x0 && i < x0 + dw) {
            from[i] = (int)((i - x0) * w / dw), to[i] = (int)((i - x0 + 1) * w / dw);
            if (to[i] <= from[i])
                to[i] = from[i] + 1;
        }
    }
}

/* px: w x h points, each a number of VGA's colours or CLEAR; tall: lines
   twice as high as a point is wide. rgb: averages instead of the commonest.
   (an A1200 spent most of its first start here: nothing is worked out twice) */
static void fit(const BYTE *px, long w, long ht, const BYTE *rgb, BYTE *o, long cx, long cy, long dw, long dh)
{
    static int sx[64], ex[64], sy[64], ey[64];
    static DWORD seen[64];                      /* nearest()'s answers */
    static BYTE is[64];
    int x, y, i;
    for (i = 0; i < 64; i++)
        seen[i] = 0xFFFFFFFFUL;
    spans(sx, ex, cx, dw, w);
    spans(sy, ey, cy, dh, ht);
    for (y = 0; y < cy; y++) {
        const BYTE *line = sy[y] < 0 ? NULL : rgb ? rgb + sy[y] * w * 4 : px + sy[y] * w, *l;
        int lines = ey[y] - sy[y], v, n;
        for (x = 0; x < cx; x++) {
            BYTE c = CLEAR;
            if (line && sx[x] >= 0) {
                int wide = ex[x] - sx[x];
                if (rgb) {
                    long r = 0, g = 0, bl = 0, k = 0;
                    for (v = lines, l = line + sx[x] * 4; v; v--, l += w * 4) {
                        const BYTE *q = l;
                        for (n = wide; n; n--, q += 4)
                            if (q[3])
                                r += q[0], g += q[1], bl += q[2], k++;
                    }
                    if (k && k * 2 >= (long)lines * wide) {
                        DWORD at;
                        if (k > 1)
                            r /= k, g /= k, bl /= k;
                        at = (DWORD)r << 16 | (DWORD)g << 8 | (DWORD)bl;
                        i = (int)((r >> 2 ^ g >> 1 ^ bl) & 63);
                        if (seen[i] != at)
                            seen[i] = at, is[i] = nearest(r, g, bl);
                        c = is[i];
                    }
                } else {
                    BYTE cnt[17];
                    c = line[sx[x]];
                    if (lines > 1 || wide > 1) {
                        for (v = lines, l = line + sx[x]; v; v--, l += w)       /* all the same? */
                            for (n = 0; n < wide; n++)
                                if (l[n] != c)
                                    goto count;
                        goto done;
count:
                        for (i = 0; i < 17; i++)
                            cnt[i] = 0;
                        for (v = lines, l = line + sx[x]; v; v--, l += w)
                            for (n = 0; n < wide; n++) {
                                int k = l[n] == CLEAR ? 16 : l[n];
                                if (cnt[k] < 250)
                                    cnt[k] += k == 0 ? 3 : k < 16 ? 2 : 1;      /* lines are not lost */
                            }
                        for (i = 0, n = 0; i < 17; i++)
                            if (cnt[i] > n)
                                n = cnt[i], c = i == 16 ? CLEAR : (BYTE)i;
                    }
                }
            }
done:
            *o++ = c;
        }
    }
}

/* Workbench's grey made grey; but around a picture that stands alone (a
   can, not a button), the ground */
static void plate(BYTE *px, long w, long ht)
{
    long i, more = 1;
    for (i = 0; i < w && px[i] == CLEAR && px[w * (ht - 1) + i] == CLEAR; i++)
        ;
    if (i == w)
        for (i = 0; i < w * ht && px[i] == CLEAR && px[i + w - 1] == CLEAR; i += w)
            ;
    else
        i = -1;
    if (i == w * ht) {
        for (i = 0; i < w * ht; i++)
            if (px[i] == CLEAR)
                px[i] = i < w || i >= w * (ht - 1) || i % w == 0 || i % w == w - 1 ? 0xFE : 8;
        while (more) {                  /* the grey that reaches the edge */
            more = 0;
#define REACH(j) if (px[i] == 8 && px[j] == 0xFE) px[i] = 0xFE, more = 1
            for (i = w; i < w * (ht - 1); i++) {
                REACH(i - 1);
                REACH(i - w);
            }
            for (i = w * (ht - 1) - 1; i >= w; i--) {
                REACH(i + 1);
                REACH(i + w);
            }
        }
        for (i = 0; i < w * ht; i++)
            if (px[i] == 0xFE)
                px[i] = CLEAR;
        return;
    }
    for (i = 0; i < w * ht; i++)
        if (px[i] == CLEAR)
            px[i] = 8;
}

/* the 32 x 32 icon; in the same block after it, the real one for desk_icon
   (USER's icon.c): Workbench's lines are as high as 240p's, two of 480's.
   What Workbench has grey there is grey, not the ground */
static HICON scaled(HINSTANCE inst, BYTE *px, long w, long ht, int tall, const BYTE *rgb)
{
    static BYTE o[64 * 52];
    long hh = tall ? ht * 2 : ht, side = w > hh ? w : hh, dw, dh, i, n, k;
    HICON r, t;
    HGLOBAL g;
    if (side < 32)
        side = 32;
    dw = w * 32 / side, dh = hh * 32 / side;
    fit(px, w, ht, rgb, o, 32, 32, dw < 1 ? 1 : dw, dh < 1 ? 1 : dh);
    r = of_points(inst, o, 32, 32);
    if (!r)
        return r;
    dw = w, dh = LOWSCR ? (hh + 1) / 2 : hh;
    if (dw > BIGICW)
        dh = dh * BIGICW / dw, dw = BIGICW;
    if (dh > BIGICH)
        dw = dw * BIGICH / dh, dh = BIGICH;
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    if (!rgb)
        plate(px, w, ht);
    fit(px, w, ht, rgb, o, dw, dh, dw, dh);
    t = of_points(inst, o, (int)dw, (int)dh);
    if (!t)
        return r;
    n = GlobalSize((HGLOBAL)r), k = GlobalSize((HGLOBAL)t);
    {   /* (the first one's own length: a block can be longer) */
        WORD *h = (WORD *)GlobalLock((HGLOBAL)r);       /* hot spot, cx, cy, wbytes, planes and bpp */
        long len = 12 + (long)h[4] * h[3] + (long)((h[2] * (h[5] & 255) + 15) / 16 * 2) * h[3] * (h[5] >> 8);
        GlobalUnlock((HGLOBAL)r);
        if (len < n)
            n = len;
    }
    g = GlobalReAlloc((HGLOBAL)r, n + 4 + k, GMEM_MOVEABLE);
    if (g) {
        BYTE *p = (BYTE *)GlobalLock(g);
        *(DWORD *)(p + n) = DESK_MARK;
        sh_move(p + n + 4, GlobalLock((HGLOBAL)t), (WORD)k);
        GlobalUnlock((HGLOBAL)t);
        GlobalUnlock(g);
        r = (HICON)g;
    }
    GlobalFree((HGLOBAL)t);
    return r;
}

/* bits: n numbers of depth bits, packed (counts of 8 bits: up to 127 that
   many and one follow, over 128 the next 257 - count times) or not */
static BOOL unpack(const BYTE *p, long bytes, int packed, int depth, BYTE *o, long n)
{
    long at = 0, end = bytes * 8, i = 0;
#define BITS(k, v) { int q_ = (k); long v_ = 0; if (at + q_ > end) return i >= n; \
        { const BYTE *b_ = p + (at >> 3); int s_ = (int)(at & 7) + q_; WORD w_ = (WORD)(b_[0] << 8); \
          if (s_ > 8) w_ |= b_[1]; v_ = (w_ >> (16 - s_)) & ((1 << q_) - 1); at += q_; } (v) = v_; }
    if (!packed) {
        for (; i < n; i++)
            BITS(8, o[i])
        return TRUE;
    }
    while (i < n) {
        long c, v, k;
        BITS(8, c)
        if (c == 128)
            continue;
        if (c < 128) {
            for (k = c + 1; k && i < n; k--)
                BITS(depth, o[i++])
        } else {
            BITS(depth, v)
            for (k = 257 - c; k && i < n; k--)
                o[i++] = (BYTE)v;
        }
    }
    return TRUE;
}

static HICON colour_icon(HINSTANCE inst, const BYTE *f, long n)
{
    long w = 0, h = 0, at, len, i, ni, np;
    HGLOBAL g;
    BYTE *px, *rgb;
    static BYTE pal[768];
    HICON r = NULL;
    for (at = 12; at + 8 <= n; at += 8 + len + (len & 1)) {
        const BYTE *c = f + at + 8;
        DWORD id = *(DWORD *)(f + at);
        len = *(long *)(f + at + 4);
        if (len < 0 || len > n - at - 8)
            break;
        if (id == 0x46414345UL && len >= 6)             /* FACE */
            w = c[0] + 1, h = c[1] + 1;
        if (id == 0x494D4147UL && len > 10 && w) {      /* IMAG */
            ni = *(WORD *)(c + 6) + 1L, np = *(WORD *)(c + 8) + 1L;
            if (!(c[2] & 2) || 10 + ni + np > len || c[5] < 1 || c[5] > 8)
                break;
            if (!(g = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, w * h * 5)))
                break;
            px = (BYTE *)GlobalLock(g), rgb = px + w * h;
            sh_fill(pal, 0, sizeof pal);
            if (unpack(c + 10, ni, c[3], c[5], px, w * h) &&
                unpack(c + 10 + ni, np, c[4], 8, pal, (c[1] + 1L) * 3)) {
                for (i = 0; i < w * h; i++)
                    if (!((c[2] & 1) && px[i] == c[0])) {
                        const BYTE *q = pal + px[i] * 3;
                        rgb[i * 4] = q[0], rgb[i * 4 + 1] = q[1], rgb[i * 4 + 2] = q[2], rgb[i * 4 + 3] = 1;
                    }
                r = scaled(inst, px, w, h, 0, rgb);
            }
            GlobalUnlock(g);
            GlobalFree(g);
            break;                      /* the second is the selected one's */
        }
    }
    return r;
}

/* a .info file in memory, its icon worked out */
static HICON make_amiga(HINSTANCE inst, const BYTE *f, DWORD size)
{
    static const BYTE map[8] = { CLEAR, 0, 15, 4, 7, 8, 3, 9 };
    long at = 78, w, ht, d, rb, i, x, y, n = (long)size;
    const BYTE *p;
    BYTE *px;
    HGLOBAL g;
    HICON r;
    if (n < 98 || *(WORD *)f != 0xE310)
        return NULL;
    for (i = 78; i + 12 < n; i += 2)
        if (*(DWORD *)(f + i) == 0x464F524DUL && *(DWORD *)(f + i + 8) == 0x49434F4EUL) {      /* FORM ICON */
            r = colour_icon(inst, f + i, n - i);
            if (r)
                return r;
            break;
        }
    if (*(DWORD *)(f + 66))             /* do_DrawerData */
        at += 56;
    if (at + 20 > n)
        return NULL;
    p = f + at;
    w = *(WORD *)(p + 4), ht = *(WORD *)(p + 6), d = *(WORD *)(p + 8);
    if (w < 1 || ht < 1 || d < 1 || w > 640 || ht > 256 || d > 8)
        return NULL;
    rb = (w + 15) / 16 * 2;
    if (d > 3)
        d = 3;
    if (at + 20 + rb * ht * d > n || !(g = GlobalAlloc(GMEM_MOVEABLE, w * ht)))
        return NULL;
    p += 20;
    px = (BYTE *)GlobalLock(g);
    for (y = 0; y < ht; y++, p += rb) {
        const BYTE *b0 = p, *b1 = d > 1 ? p + rb * ht : NULL, *b2 = d > 2 ? p + rb * ht * 2 : NULL;
        BYTE *o = px + y * w;
        WORD m = 0x80;
        for (x = w; x; x--) {
            int c = *b0 & m ? 1 : 0;
            if (b1 && *b1 & m)
                c |= 2;
            if (b2 && *b2 & m)
                c |= 4;
            *o++ = map[c];
            if (!(m >>= 1)) {
                m = 0x80, b0++;
                if (b1) b1++;
                if (b2) b2++;
            }
        }
    }
    r = scaled(inst, px, w, ht, 1, NULL);
    GlobalUnlock(g);
    GlobalFree(g);
    return r;
}

/* a .info file in memory */
HICON icon_kept(HINSTANCE inst, const BYTE *f, long n);         /* iconcach.c */
void icon_keep(HICON icon, const BYTE *f, long n);
HICON amiga_icon_mem(HINSTANCE inst, const BYTE *f, DWORD size)
{
    HICON r;
    if (size < 98 || *(WORD *)f != 0xE310)
        return NULL;
    r = icon_kept(inst, f, (long)size);
    if (!r && (r = make_amiga(inst, f, size)) != NULL)
        icon_keep(r, f, (long)size);
    return r;
}

static HICON amiga_icon(HINSTANCE inst, HFILE f)
{
    LONG n = _llseek(f, 0, 2);
    HGLOBAL g;
    HICON r = NULL;
    if (n < 98 || n > 400000L || !(g = GlobalAlloc(GMEM_MOVEABLE, n)))
        return NULL;
    _llseek(f, 0, 0);
    if (_hread(f, GlobalLock(g), n) == n)
        r = amiga_icon_mem(inst, (BYTE *)GlobalLock(g), n);
    GlobalUnlock(g);
    GlobalFree(g);
    return r;
}

static HICON icon_at(HINSTANCE inst, ICONFILE *x, WORD index)
{
    HGLOBAL g, img;
    WORD id;
    DWORD off, len;
    if (x->kind == 2) {
        g = res_block(inst, x->res, k_nth_resource(x->res, RT_GROUP_ICON, index, 0), RT_GROUP_ICON_N);
        if (!g)
            return NULL;
        id = pick(g);
        GlobalFree(g);
        if (!id)
            return NULL;
        img = res_block(inst, x->res, FindResource(x->res, MAKEINTRESOURCE(id), RT_ICON), RT_ICON_N);
        return img ? make_icon(img) : NULL;
    }
    if (x->kind == 4)
        return index ? NULL : amiga_icon(inst, x->f);
    if (x->kind == 3) {
        /* the file's directory as a group directory (ids 1..n) */
        WORD n, i;
        BYTE e[16];
        BYTE __far *p;
        if (index || !rd(x->f, 4, &n, 2) || !(n = sw(n)))
            return NULL;
        /* (a group directory is one segment, as USER's GetIconID reads
           it: at most (FFFFh - 6) / 14 images of a larger count) */
        if (n > (0xFFFF - 6) / 14)
            n = (0xFFFF - 6) / 14;
        g = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, 6 + (DWORD)n * 14);
        p = g ? (BYTE __far *)GlobalLock(g) : NULL;
        if (!p)
            return NULL;
        ((WORD __far *)p)[0] = 0;
        ((WORD __far *)p)[1] = 1;
        for (i = 0; i < n; i++) {
            if (!rd(x->f, 6 + (DWORD)i * 16, e, 16))
                break;
            sh_move(p + 6 + i * 14, e, 12);
            *(WORD __far *)(p + 6 + i * 14 + 12) = i + 1;
        }
        ((WORD __far *)p)[2] = n = i;   /* the images the file holds */
        GlobalUnlock(g);
        if (!n) {
            GlobalFree(g);
            return NULL;
        }
        id = pick(g);
        GlobalFree(g);
        if (!id || id > n || !rd(x->f, 6 + (DWORD)(id - 1) * 16, e, 16))
            return NULL;
        img = read_block(inst, x->f, RT_ICON_N, sl(*(DWORD *)(e + 12)), sl(*(DWORD *)(e + 8)));
        if (!img)
            return NULL;
        {
            BITMAPINFOHEADER *b = (BITMAPINFOHEADER *)GlobalLock(img);
            b->biSize = sl(b->biSize), b->biWidth = sl(b->biWidth), b->biHeight = sl(b->biHeight);
            b->biPlanes = sw(b->biPlanes), b->biBitCount = sw(b->biBitCount);
            b->biCompression = sl(b->biCompression), b->biSizeImage = sl(b->biSizeImage);
            b->biXPelsPerMeter = b->biYPelsPerMeter = 0;
            b->biClrUsed = sl(b->biClrUsed), b->biClrImportant = sl(b->biClrImportant);
        }
        return make_icon(img);
    }
    return NULL;
}

HICON extract_icon(HINSTANCE inst, LPCSTR file, UINT index)
{
    ICONFILE x;
    HICON h = NULL;
    open_icons(&x, file);
    if (!x.kind)
        return NULL;
    if (index == (UINT)-1)
        h = (HICON)x.count;
    else if (x.kind == 1)
        h = (HICON)1;
    else if (index < x.count)
        h = icon_at(inst, &x, index);
    close_icons(&x);
    return h;
}

HICON SHAPI ExtractIcon(HINSTANCE inst, LPCSTR file, UINT index)
{
    return extract_icon(inst, file, index);
}

/* An array of nIcons icon handles in a moveable block (NULL past the
   last icon; 1 first for a file without icons), or NULL for no file or
   nIcons = 0 (SH6). */
HGLOBAL SHAPI InternalExtractIcon(HINSTANCE inst, LPCSTR file, UINT first, UINT n)
{
    ICONFILE x;
    HGLOBAL h;
    HICON __far *a;
    UINT i;
    if (!n || n > 0x7FF0)
        return NULL;
    open_icons(&x, file);
    if (!x.kind)
        return NULL;
    h = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, (DWORD)n * 2);
    a = h ? (HICON __far *)GlobalLock(h) : NULL;
    if (a) {
        if (x.kind == 1)
            a[0] = (HICON)1;
        else
            for (i = 0; first < x.count && i < n && i < x.count - first; i++)
                a[i] = icon_at(inst, &x, first + i);
        GlobalUnlock(h);
    }
    close_icons(&x);
    return h;
}

/* The file's own icon; for a file without icons (ExtractIcon gives 1)
   the icon of its associated program, path becoming that program's name
   and *index 0; failing both, icon 1 (a DOS program by its extension) or
   6 (anything else) of the calling program, path becoming its file name
   (SH6: those are Program Manager's stock icons when Program Manager
   asks). */
HICON SHAPI ExtractAssociatedIcon(HINSTANCE inst, LPSTR path, WORD __far *index)
{
    HICON h = extract_icon(inst, path, *index);
    char exe[160];
    int dos = 0;
    if ((UINT)h > 1)
        return h;
    if ((UINT)h == 1) {
        dos = sh_is_program(path);
        if (!dos && (UINT)find_exec(path, NULL, exe, 0) > 32) {
            lstrcpyn(path, exe, 128);           /* the caller's buffer (as below) */
            *index = 0;
            h = extract_icon(inst, path, 0);
            if ((UINT)h > 1)
                return h;
        }
    }
    *index = dos ? 1 : 6;
    GetModuleFileName(inst, path, 128);
    h = extract_icon(inst, path, *index);
    return (UINT)h > 1 ? h : NULL;
}
