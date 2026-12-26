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

/* a Workbench icon (DiskObject, DrawerData, Image, bit planes) as a 32 x 32
   one: its pixels twice as high as wide, colour 0 transparent, Workbench's
   first eight colours by the nearest of VGA's */
static HICON amiga_icon(HINSTANCE inst, HFILE f)
{
    static const BYTE pal[16][3] = { {0,0,0},{0,0,128},{0,128,0},{0,128,128},{128,0,0},{128,0,128},{128,128,0},{128,128,128},
        {192,192,192},{0,0,255},{0,255,0},{0,255,255},{255,0,0},{255,0,255},{255,255,0},{255,255,255} };  /* B G R */
    static const BYTE map[8] = { 8, 0, 15, 4, 7, 8, 3, 9 };
    BYTE h[78], im[20];
    BITMAPINFOHEADER *b;
    HGLOBAL g, img;
    BYTE __far *p, *q, *xm, *am;
    long at = 78, w, ht, d, rb, side, dw, dh, x0, y0, x, y, i;
    DWORD n;
    if (!rd(f, 0, h, 78))
        return NULL;
    if (*(DWORD *)(h + 66))             /* do_DrawerData */
        at += 56;
    if (!rd(f, at, im, 20))
        return NULL;
    w = *(WORD *)(im + 4), ht = *(WORD *)(im + 6), d = *(WORD *)(im + 8);
    if (w < 1 || ht < 1 || d < 1 || w > 640 || ht > 256 || d > 8)
        return NULL;
    rb = (w + 15) / 16 * 2;
    n = (DWORD)rb * ht * (d > 3 ? 3 : d);
    if (n > 0xFFF0L || !(g = GlobalAlloc(GMEM_MOVEABLE, n)))
        return NULL;
    p = (BYTE __far *)GlobalLock(g);
    img = rd(f, at + 20, p, (WORD)n) ? DirectResAlloc(inst, RT_ICON_N, 40 + 64 + 512 + 128) : NULL;
    if (img) {
        q = (BYTE *)GlobalLock(img);
        sh_fill(q, 0, 40 + 64 + 512 + 128);
        b = (BITMAPINFOHEADER *)q;
        b->biSize = 40, b->biWidth = 32, b->biHeight = 64, b->biPlanes = 1, b->biBitCount = 4;
        b->biSizeImage = 640;
        for (i = 0; i < 16; i++)
            for (x = 0; x < 3; x++)
                q[40 + i * 4 + x] = pal[i][x];
        xm = q + 104, am = xm + 512;
        side = w > ht * 2 ? w : ht * 2;
        if (side < 32)
            side = 32;
        dw = w * 32 / side, dh = ht * 64 / side;
        if (dw < 1) dw = 1;
        if (dh < 1) dh = 1;
        x0 = (32 - dw) / 2, y0 = (32 - dh) / 2;
        for (y = 0; y < 32; y++)
            for (x = 0; x < 32; x++) {
                int c = 0, best = 0;
                BYTE cnt[8];
                BYTE *xo = xm + (31 - y) * 16 + x / 2, *ao = am + (31 - y) * 4 + x / 8;
                if (x >= x0 && x < x0 + dw && y >= y0 && y < y0 + dh) {
                    long sx = (x - x0) * w / dw, ex = (x - x0 + 1) * w / dw, sy = (y - y0) * ht / dh, ey = (y - y0 + 1) * ht / dh, u, v;
                    if (ex <= sx) ex = sx + 1;
                    if (ey <= sy) ey = sy + 1;
                    for (i = 0; i < 8; i++)
                        cnt[i] = 0;
                    for (v = sy; v < ey; v++)
                        for (u = sx; u < ex; u++) {
                            c = 0;
                            for (i = 0; i < d && i < 3; i++)
                                if (p[(i * ht + v) * rb + u / 8] & (0x80 >> (u & 7)))
                                    c |= 1 << i;
                            if (cnt[c] < 250)
                                cnt[c] += c == 1 ? 3 : c ? 2 : 1;       /* lines are not lost */
                        }
                    for (c = 0, i = 0; i < 8; i++)
                        if (cnt[i] > best)
                            best = cnt[i], c = i;
                }
                if (c)
                    *xo |= x & 1 ? map[c] : map[c] << 4;
                else
                    *ao |= 0x80 >> (x & 7);
            }
        GlobalUnlock(img);
    }
    GlobalUnlock(g);
    GlobalFree(g);
    return img ? make_icon(img) : NULL;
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
