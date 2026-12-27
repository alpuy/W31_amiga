/* adfmake.c - disk images made here: an .ADZ (an .ADF compressed with gzip)
   or a .DMS (dms.c) unpacked to the .ADF beside it, and an empty one */
#include "shell.h"
#include "sysif.h"
#include "dosapi.h"
#include "dlgmem.h"
#include "dms.h"
#include <commdlg.h>

#define DD 901120L
#define HD 1802240L
#define ID_NAME  101
#define ID_DD    102
#define ID_HD    103

/* ---- gzip's data (RFC 1951) ---- */

#define WIN  32768L
#define INSZ 8192
#define FAST 9                          /* bits looked up at once */

typedef struct {
    WORD fast[1 << FAST];               /* symbol << 4 | length; 0: longer */
    WORD count[16], sym[288];
} HUFF;

typedef struct {
    HFILE in, out;
    BYTE ib[INSZ], win[WIN];
    UINT ip, il;
    DWORD bits, crc, total, crct[256], size;
    int nbits;
    long wp;
    int err;                            /* Z_* */
    HUFF lit, dist;
    HWND box;
    int bary;
} GZ;

#define Z_BAD    1
#define Z_FULL   2
#define Z_CANCEL 3

static BOOL gz_cancel;

static void z_bar(GZ *z, HDC dc)
{
    RECT r;
    HBRUSH b;
    int x;
    r.left = 8, r.top = z->bary, r.right = 232, r.bottom = z->bary + 10;
    MapDialogRect(z->box, &r);
    FrameRect(dc, &r, GetStockObject(BLACK_BRUSH));
    InflateRect(&r, -1, -1);
    x = r.left + (int)((long)(r.right - r.left) * (long)(z->total / 1024) / (long)(z->size / 1024));
    if (x > r.right)
        x = r.right;
    b = SelectObject(dc, CreateSolidBrush(RGB(0, 0, 128)));
    PatBlt(dc, r.left, r.top, x - r.left, r.bottom - r.top, PATCOPY);
    DeleteObject(SelectObject(dc, b));
    PatBlt(dc, x, r.top, r.right - x, r.bottom - r.top, WHITENESS);
}

static GZ *gz_now;

BOOL CALLBACK AdzProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_INITDIALOG)
        return TRUE;
    if (msg == WM_PAINT && gz_now && gz_now->box == h) {
        PAINTSTRUCT ps;
        z_bar(gz_now, BeginPaint(h, &ps));
        EndPaint(h, &ps);
        return TRUE;
    }
    if (msg == WM_COMMAND && wp == IDCANCEL)
        gz_cancel = TRUE;
    return msg == WM_COMMAND;
}

static void z_pump(GZ *z)
{
    MSG m;
    while (PeekMessage(&m, NULL, 0, 0, PM_REMOVE)) {
        if (m.message == WM_QUIT) {
            PostQuitMessage(m.wParam);
            gz_cancel = TRUE;
            break;
        }
        if (!IsDialogMessage(z->box, &m)) {
            TranslateMessage(&m);
            DispatchMessage(&m);
        }
    }
    if (gz_cancel && !z->err)
        z->err = Z_CANCEL;
}

static void z_flush(GZ *z)
{
    const BYTE *p = z->win, *e = p + z->wp;
    DWORD c = z->crc;
    HDC dc;
    if (!z->wp || z->err)
        return;
    while (p < e)
        c = z->crct[(BYTE)(c ^ *p++)] ^ c >> 8;
    z->crc = c;
    z->total += z->wp;
    if (z->total > z->size) {
        z->err = Z_BAD;
        return;
    }
    if (_lwrite(z->out, (LPCSTR)z->win, (UINT)z->wp) != (UINT)z->wp)
        z->err = Z_FULL;
    z->wp = 0;
    dc = GetDC(z->box);
    z_bar(z, dc);
    ReleaseDC(z->box, dc);
    z_pump(z);
}

static int z_byte(GZ *z)
{
    if (z->ip >= z->il) {
        z->il = _lread(z->in, (LPSTR)z->ib, INSZ);
        z->ip = 0;
        if (!z->il || z->il == (UINT)-1) {
            z->il = 0;
            if (!z->err)
                z->err = Z_BAD;
            return 0;
        }
    }
    return z->ib[z->ip++];
}

static void z_need(GZ *z, int n)
{
    while (z->nbits < n) {
        z->bits |= (DWORD)z_byte(z) << z->nbits;
        z->nbits += 8;
    }
}

static UINT z_bits(GZ *z, int n)
{
    UINT v;
    if (!n)
        return 0;
    z_need(z, n);
    v = (UINT)(z->bits & ((1UL << n) - 1));
    z->bits >>= n, z->nbits -= n;
    return v;
}

/* FALSE: not a code */
static BOOL z_table(HUFF *h, const BYTE *len, int n)
{
    WORD off[16], next[16], code = 0;
    long left = 1;
    int i, l;
    for (i = 0; i < 16; i++)
        h->count[i] = 0;
    for (i = 0; i < 1 << FAST; i++)
        h->fast[i] = 0;
    for (i = 0; i < n; i++)
        h->count[len[i]]++;
    h->count[0] = 0;
    off[1] = 0;
    for (l = 1; l < 16; l++) {
        left = left * 2 - h->count[l];
        if (left < 0)
            return FALSE;
        code = (WORD)((code + (l > 1 ? h->count[l - 1] : 0)) << 1);
        next[l] = code;
        if (l < 15)
            off[l + 1] = off[l] + h->count[l];
    }
    for (i = 0; i < n; i++) {
        l = len[i];
        if (!l)
            continue;
        h->sym[off[l]++] = (WORD)i;
        code = next[l]++;
        if (l <= FAST) {
            WORD r = 0;
            int k;
            for (k = 0; k < l; k++)
                if (code >> k & 1)
                    r |= 1 << (l - 1 - k);
            for (; r < 1 << FAST; r += 1 << l)
                h->fast[r] = (WORD)(i << 4 | l);
        }
    }
    return TRUE;
}

static int z_sym(GZ *z, const HUFF *h)
{
    int e, l;
    long code = 0, first = 0, index = 0;
    /* (near the end there may be less than 9 bits: only what is needed) */
    z_need(z, 1);
    for (;;) {
        e = h->fast[z->bits & ((1 << FAST) - 1)];
        l = e & 15;
        if (e && l <= z->nbits) {
            z->bits >>= l, z->nbits -= l;
            return (WORD)e >> 4;
        }
        if (z->nbits >= FAST || z->err)
            break;
        z_need(z, z->nbits + 1);
    }
    for (l = 1; l < 16 && !z->err; l++) {
        z_need(z, l);
        code |= z->bits >> (l - 1) & 1;
        if (code - h->count[l] < first) {
            z->bits >>= l, z->nbits -= l;
            return h->sym[index + (code - first)];
        }
        index += h->count[l];
        first = (first + h->count[l]) << 1;
        code <<= 1;
    }
    if (!z->err)
        z->err = Z_BAD;
    return 256;
}

static void z_out(GZ *z, BYTE b)
{
    z->win[z->wp++] = b;
    if (z->wp == WIN)
        z_flush(z);
}

static void z_codes(GZ *z)
{
    static const WORD lb[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const BYTE lx[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const WORD db[] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145,
                              8193, 12289, 16385, 24577};
    while (!z->err) {
        int s = z_sym(z, &z->lit), n;
        long d;
        if (s < 256) {
            z_out(z, (BYTE)s);
            continue;
        }
        if (s == 256)
            return;
        s -= 257;
        if (s > 28)
            break;
        n = lb[s] + z_bits(z, lx[s]);
        s = z_sym(z, &z->dist);
        if (s > 29)
            break;
        d = (long)db[s] + (long)z_bits(z, s < 4 ? 0 : s / 2 - 1);
        if (d > (long)z->total + z->wp)
            break;
        d = (z->wp - d) & (WIN - 1);
        while (n-- && !z->err) {
            z_out(z, z->win[d]);
            d = (d + 1) & (WIN - 1);
        }
    }
    if (!z->err)
        z->err = Z_BAD;
}

static void z_inflate(GZ *z)
{
    static const BYTE order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    BYTE len[320];
    int last, i, n, nl, nd, nc, s;
    UINT a, b;
    do {
        last = z_bits(z, 1);
        s = z_bits(z, 2);
        if (s == 0) {
            z->bits >>= z->nbits & 7;
            z->nbits &= ~7;
            a = z_bits(z, 8), a |= z_bits(z, 8) << 8;
            b = z_bits(z, 8), b |= z_bits(z, 8) << 8;
            if ((UINT)~b != a && !z->err)
                z->err = Z_BAD;
            while (a-- && !z->err)
                z_out(z, (BYTE)z_bits(z, 8));
        } else if (s == 1) {
            for (i = 0; i < 288; i++)
                len[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            z_table(&z->lit, len, 288);
            for (i = 0; i < 30; i++)
                len[i] = 5;
            z_table(&z->dist, len, 30);
            z_codes(z);
        } else if (s == 2) {
            nl = z_bits(z, 5) + 257, nd = z_bits(z, 5) + 1, nc = z_bits(z, 4) + 4;
            for (i = 0; i < 19; i++)
                len[order[i]] = i < nc ? (BYTE)z_bits(z, 3) : 0;
            if (nl > 286 || nd > 30 || !z_table(&z->lit, len, 19))
                z->err = Z_BAD;
            for (i = 0; i < nl + nd && !z->err; ) {
                s = z_sym(z, &z->lit);
                if (s < 16)
                    len[i++] = (BYTE)s;
                else {
                    BYTE v = 0;
                    if (s == 16) {
                        if (!i)
                            break;
                        v = len[i - 1];
                        n = 3 + z_bits(z, 2);
                    } else
                        n = s == 17 ? 3 + z_bits(z, 3) : 11 + z_bits(z, 7);
                    if (i + n > nl + nd)
                        break;
                    while (n--)
                        len[i++] = v;
                }
            }
            if (i < nl + nd && !z->err)
                z->err = Z_BAD;
            if (!z->err && (!z_table(&z->dist, len + nl, nd) || !z_table(&z->lit, len, nl)))
                z->err = Z_BAD;
            if (!z->err)
                z_codes(z);
        } else if (!z->err)
            z->err = Z_BAD;
    } while (!last && !z->err);
    z_flush(z);
}

static DWORD z_long(GZ *z)
{
    DWORD v = z_bits(z, 8);
    v |= (DWORD)z_bits(z, 8) << 8;
    v |= (DWORD)z_bits(z, 8) << 16;
    return v | (DWORD)z_bits(z, 8) << 24;
}

/* gzip's header, to the data */
static void z_header(GZ *z)
{
    int f, n;
    if (z_byte(z) != 0x1F || z_byte(z) != 0x8B || z_byte(z) != 8)
        z->err = Z_BAD;
    f = z_byte(z);
    for (n = 0; n < 6; n++)
        z_byte(z);
    if (f & 4) {
        n = z_byte(z);
        for (n |= z_byte(z) << 8; n-- && !z->err; )
            z_byte(z);
    }
    for (n = 8; n <= 16; n <<= 1)       /* a name, a comment */
        if (f & n)
            while (!z->err && z_byte(z)) ;
    if (f & 2)
        z_byte(z), z_byte(z);
}

/* ---- */

static LPCSTR base(LPCSTR p)
{
    LPCSTR b = p;
    for (; *p; p++)
        if (*p == '\\' || *p == ':')
            b = p + 1;
    return b;
}

static void erase_file(LPCSTR n)
{
    OFSTRUCT of;
    OpenFile(n, &of, OF_DELETE);
}

static BOOL adf_size(DWORD n) { return n == HD || (n >= DD && n < 1000000UL); }

static HWND top_of(HWND w)
{
    while (w && GetParent(w))
        w = GetParent(w);
    return w;
}

static HGLOBAL template(void)
{
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, sizeof dm_buf);
    if (g) {
        hmemcpy(GlobalLock(g), dm_buf, sizeof dm_buf);
        GlobalUnlock(g);
    }
    return g;
}

/* a .DMS into z->out: 80 cylinders. have: a bit for each there already */
static void z_dms(GZ *z, WORD len, BYTE *have)
{
    BYTE *p;
    int n, r;
    HDC dc;
    while (!z->err && (r = dms_next(z->in, &n, &p, len)) > 0) {
        if (_llseek(z->out, (long)n * len, 0) < 0 || _lwrite(z->out, (LPCSTR)p, len) != len)
            z->err = Z_FULL;
        if (!(have[n >> 3] & 1 << (n & 7)))
            z->total += len;
        have[n >> 3] |= 1 << (n & 7);
        dc = GetDC(z->box);
        z_bar(z, dc);
        ReleaseDC(z->box, dc);
        z_pump(z);
    }
    if (!z->err && (r < 0 || !z->total))
        z->err = Z_BAD;
}

/* a disk is often in two files, one for each half: the others asked for */
static void z_parts(GZ *z, WORD len, LPCSTR file)
{
    static const char filt[] = "Compressed Disks (*.DMS)\0*.DMS\0";
    BYTE have[10];
    char t[300], other[260], dir[260];
    OPENFILENAME of;
    HFILE first = z->in, f;
    int i, a, b, r;
    long l;
    memset(have, 0, sizeof have);
    for (i = 0; i < 80 && !z->err; i++)         /* (all of it, empty: a hole stays so) */
        if (_lwrite(z->out, (LPCSTR)z->win, len) != len)
            z->err = Z_FULL;
    z_dms(z, len, have);
    while (!z->err) {
        for (a = 0; a < 80 && have[a >> 3] & 1 << (a & 7); a++) ;
        if (a == 80)
            break;
        for (b = 79; have[b >> 3] & 1 << (b & 7); b--) ;
        wsprintf(t, "%s holds only a part of the disk: cylinders %d to %d are not in it. The rest is usually in another file with "
                 "a similar name.\n\nDo you want to choose that file now?\n\nNo leaves that part of the disk empty.", base(file), a, b);
        r = MessageBox(z->box, t, "Compressed Disk Image", MB_YESNOCANCEL | MB_ICONQUESTION);
        if (r == IDNO)
            break;
        if (r != IDYES) {
            z->err = Z_CANCEL;
            break;
        }
        memset(&of, 0, sizeof of);
        other[0] = 0;
        of.lStructSize = sizeof of;
        of.hwndOwner = z->box;
        of.lpstrFilter = filt;
        of.nFilterIndex = 1;
        of.lpstrFile = other;
        of.nMaxFile = sizeof other;
        lstrcpy(dir, file);             /* where the first is */
        i = (int)(base(dir) - dir);
        dir[i > 3 ? i - 1 : i] = 0;
        of.lpstrInitialDir = dir;
        of.lpstrTitle = "The Rest of the Disk";
        of.Flags = OFN_HIDEREADONLY | OFN_FILEMUSTEXIST;
        if (!GetOpenFileName(&of))
            continue;
        UpdateWindow(z->box);
        f = _lopen(other, OF_READ);
        l = f == HFILE_ERROR ? DMS_BAD : dms_start(f);
        if (l == len) {
            z->in = f;
            z_dms(z, len, have);
        } else
            MessageBox(z->box, "That file cannot be a part of this disk.", "Compressed Disk Image", MB_OK | MB_ICONEXCLAMATION);
        if (f != HFILE_ERROR)
            _lclose(f);
    }
    z->in = first;
}

/* file, an .ADZ or a .DMS, becomes the .ADF beside it: made if it is not there.
   FALSE: it has been said why */
BOOL adz_unpack(HWND owner, LPSTR file)
{
    static const char title[] = "Compressed Disk Image";
    char t[400], from[130];
    BYTE b[4];
    HGLOBAL g, d;
    GZ *z;
    HFILE f, o;
    HWND top = top_of(owner);
    BOOL was, wast;
    DWORD size = 0;
    long dms = 0;
    int e, n = lstrlen(file), i;
    if (gz_now) {
        MessageBox(owner, "Another disk image is being unpacked.", title, MB_OK | MB_ICONEXCLAMATION);
        return FALSE;
    }
    f = _lopen(file, OF_READ);
    if (f != HFILE_ERROR && (file[n - 1] == 's' || file[n - 1] == 'S')) {
        dms = dms_start(f);
        if (dms < 0) {
            wsprintf(t, dms == DMS_LOCKED ? "%s is locked with a password, and cannot be opened here." :
                     dms == DMS_FILES ? "%s holds files, not a disk, and cannot be opened here." :
                     dms == DMS_MEMORY ? "There is not enough memory for %s. Close other programs and try again." :
                     "%s is not a disk image, or it is damaged.", base(file));
            MessageBox(owner, t, title, MB_OK | MB_ICONEXCLAMATION);
            _lclose(f);
            return FALSE;
        }
        size = (DWORD)dms * 80;
        b[0] = 0x1F, b[1] = 0x8B;
    } else if (f != HFILE_ERROR && _llseek(f, -4, 2) > 0 && _lread(f, (LPSTR)b, 4) == 4)
        size = b[0] | (DWORD)b[1] << 8 | (DWORD)b[2] << 16 | (DWORD)b[3] << 24;
    if (f == HFILE_ERROR || !adf_size(size) || (!dms && (_llseek(f, 0, 0) || _lread(f, (LPSTR)b, 2) != 2)) || b[0] != 0x1F || b[1] != 0x8B) {
        wsprintf(t, f == HFILE_ERROR ? "Cannot open %s." : "%s is not a compressed disk image, or it is damaged.", base(file));
        MessageBox(owner, t, title, MB_OK | MB_ICONEXCLAMATION);
        if (f != HFILE_ERROR)
            _lclose(f);
        return FALSE;
    }
    lstrcpy(from, base(file));
    lstrcpy(file + n - 3, file[n - 1] < 'a' ? "ADF" : "adf");
    o = _lopen(file, OF_READ);
    if (o != HFILE_ERROR) {             /* it was unpacked before */
        size = _llseek(o, 0, 2);
        _lclose(o);
        if (!adf_size(size)) {
            wsprintf(t, "The image would be unpacked to %s, but another file has that name.\n\nRename one of the two.", base(file));
            MessageBox(owner, t, title, MB_OK | MB_ICONEXCLAMATION);
        }
        _lclose(f);
        dms_end();
        return adf_size(size);
    }
    g = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, sizeof(GZ));
    dm_begin(title, 240, 76);
    wsprintf(t, "The image is compressed. It is being unpacked to %s, in the same place, and that one will be opened.\n"
             "What you change will be kept there.", base(file));
    dm_item(0x82, t, -1, SS_LEFT | SS_NOPREFIX, 8, 7, 224, 28);
    dm_item(0x80, "Cancel", IDCANCEL, BS_DEFPUSHBUTTON | WS_TABSTOP, 98, 56, 44, 14);
    d = g ? template() : NULL;
    if (!d) {
        if (g)
            GlobalFree(g);
        _lclose(f);
        dms_end();
        MessageBox(owner, "There is not enough memory. Close other programs and try again.", title, MB_OK | MB_ICONEXCLAMATION);
        return FALSE;
    }
    z = (GZ *)GlobalLock(g);
    if (!dms)
        _llseek(f, 0, 0);
    z->in = f, z->size = size, z->crc = 0xFFFFFFFFUL, z->bary = 39;
    for (i = 0; i < 256; i++) {
        DWORD c = i;
        int k;
        for (k = 0; k < 8; k++)
            c = c & 1 ? c >> 1 ^ 0xEDB88320UL : c >> 1;
        z->crct[i] = c;
    }
    gz_now = z, gz_cancel = FALSE;
    was = owner && !EnableWindow(owner, FALSE), wast = top && top != owner && !EnableWindow(top, FALSE);
    z->box = CreateDialogIndirect(g_inst, GlobalLock(d), owner, (DLGPROC)AdzProc);
    GlobalUnlock(d);
    GlobalFree(d);
    UpdateWindow(z->box);
    z->out = _lcreat(file, 0);
    if (z->out == HFILE_ERROR)
        z->err = Z_FULL;
    else {
        z_pump(z);
        if (dms) {
            if (!z->err)
                z_parts(z, (WORD)dms, from);
        } else {
            if (!z->err)
                z_header(z);
            if (!z->err)
                z_inflate(z);
        }
        if (!z->err && !dms) {                  /* the check */
            z->bits >>= z->nbits & 7;
            z->nbits &= ~7;
            if (z_long(z) != ~z->crc || z_long(z) != z->total || z->total != size)
                z->err = Z_BAD;
        }
        _lclose(z->out);
        if (z->err)
            erase_file(file);
    }
    e = z->err;
    if (e == Z_BAD || e == Z_FULL)
        MessageBox(z->box, e == Z_BAD ? "The compressed image is damaged, and cannot be unpacked." :
                   "The image cannot be unpacked.\n\nThe disk may be full or write-protected. The unpacked image needs 880 KB "
                   "(1.76 MB if it is of a high density disk). Copy the file to another disk and open it there.",
                   title, MB_OK | MB_ICONEXCLAMATION);
    if (was)
        EnableWindow(owner, TRUE);
    if (wast)
        EnableWindow(top, TRUE);
    DestroyWindow(z->box);
    gz_now = NULL;
    dms_end();
    _lclose(f);
    GlobalUnlock(g);
    GlobalFree(g);
    if (owner)
        SetActiveWindow(owner);
    return !e;
}

/* ---- an empty one ---- */

static char bl_name[32];
static BOOL bl_hd;

BOOL CALLBACK AdfNewProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_INITDIALOG:
        SendDlgItemMessage(h, ID_NAME, EM_LIMITTEXT, 30, 0);
        SetDlgItemText(h, ID_NAME, bl_name);
        CheckRadioButton(h, ID_DD, ID_HD, ID_DD);
        return TRUE;
    case WM_COMMAND:
        if (wp == IDOK) {
            LPSTR p;
            GetDlgItemText(h, ID_NAME, bl_name, 31);
            for (p = bl_name; *p && *p != ':' && *p != '/'; p++) ;
            if (*p || !bl_name[0]) {
                MessageBox(h, "Type a name for the disk, without : or /.", "Create Blank Image", MB_OK | MB_ICONEXCLAMATION);
                SetFocus(GetDlgItem(h, ID_NAME));
                return TRUE;
            }
            bl_hd = IsDlgButtonChecked(h, ID_HD) != 0;
            EndDialog(h, IDOK);
        } else if (wp == IDCANCEL)
            EndDialog(h, IDCANCEL);
        else if (wp == ID_DD || wp == ID_HD)
            CheckRadioButton(h, ID_DD, ID_HD, wp);
        return TRUE;
    }
    return FALSE;
}

static void sum(DWORD *b, int at)       /* a block's longs add up to 0 */
{
    DWORD s = 0;
    int i;
    b[at] = 0;
    for (i = 0; i < 128; i++)
        s += b[i];
    b[at] = 0 - s;
}

/* the file, an empty FFS disk of the name asked for: TRUE made */
BOOL adf_blank(HWND owner, LPCSTR file)
{
    static const char title[] = "Create Blank Image";
    static const WORD before[] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
    const UINT chunk = 16384;
    HGLOBAL g = NULL, d;
    HFILE f;
    HCURSOR old;
    LPCSTR n = base(file);
    BYTE *buf;
    long t[7], days, at, size, root, i;
    int r;
    BOOL ok = TRUE;
    if (k_sys()->disk(DK_FIND, 0, 0, (void *)file) >= 0) {
        MessageBox(owner, "The image that has this name is open.\n\nEject it first, or choose another name.", title, MB_OK | MB_ICONEXCLAMATION);
        return FALSE;
    }
    for (i = 0; i < 30 && n[i]; i++)
        bl_name[i] = n[i];
    bl_name[i] = 0;
    if (i > 4 && !lstrcmpi(bl_name + i - 4, ".adf"))
        bl_name[i - 4] = 0;
    dm_begin(title, 200, 84);
    DM_LABEL("&Disk name:", 8, 9, 48);
    DM_EDIT(ID_NAME, 58, 7, 134);
    dm_item(0x82, "Size:", -1, SS_LEFT, 8, 27, 48, 10);
    dm_item(0x80, "&880 KB (DD, an ordinary disk)", ID_DD, BS_RADIOBUTTON | WS_GROUP | WS_TABSTOP, 58, 26, 134, 10);
    dm_item(0x80, "&1.76 MB (HD)", ID_HD, BS_RADIOBUTTON, 58, 39, 134, 10);
    dm_item(0x80, "OK", IDOK, BS_DEFPUSHBUTTON | WS_GROUP | WS_TABSTOP, 50, 62, 44, 14);
    dm_item(0x80, "Cancel", IDCANCEL, BS_PUSHBUTTON | WS_TABSTOP, 106, 62, 44, 14);
    d = template();
    if (!d)
        return FALSE;
    r = DialogBoxIndirect(g_inst, d, owner, (DLGPROC)AdfNewProc);
    GlobalFree(d);
    if (r != IDOK)
        return FALSE;
    g = GlobalAlloc(GMEM_MOVEABLE, chunk);
    if (!g)
        return FALSE;
    old = SetCursor(LoadCursor(NULL, IDC_WAIT));
    dos_now(t);
    days = (t[0] - 1978) * 365 + (t[0] - 1977) / 4 + before[t[1] - 1] + t[2] - 1;
    if (t[1] > 2 && !(t[0] & 3))
        days++;
    size = bl_hd ? HD : DD;
    root = size / 1024;                 /* the middle block; the bitmap after it */
    buf = (BYTE *)GlobalLock(g);
    f = _lcreat(file, 0);
    ok = f != HFILE_ERROR;
    for (at = 0; at < size && ok; at += chunk) {
        for (i = 0; i < chunk / 4; i++)
            ((DWORD *)buf)[i] = 0;
        if (!at)
            *(DWORD *)buf = 0x444F5301UL;       /* DOS\1 */
        if (root * 512 >= at && root * 512 < at + chunk) {
            DWORD *b = (DWORD *)(buf + (UINT)(root * 512 - at));
            BYTE *s = (BYTE *)(b + 108);
            b[0] = 2, b[3] = 72, b[78] = 0xFFFFFFFFUL, b[79] = root + 1;
            for (i = 105; i <= 121; i += 16)
                b[i] = days, b[i + 1] = t[3] * 60 + t[4], b[i + 2] = t[5] * 50;
            b[118] = days, b[119] = t[3] * 60 + t[4], b[120] = t[5] * 50;
            b[121] = days, b[122] = t[3] * 60 + t[4], b[123] = t[5] * 50;
            s[0] = (BYTE)lstrlen(bl_name);
            for (i = 0; i < s[0]; i++)
                s[i + 1] = bl_name[i];
            b[127] = 1;
            sum(b, 5);
        }
        if ((root + 1) * 512 >= at && (root + 1) * 512 < at + chunk) {
            DWORD *b = (DWORD *)(buf + (UINT)((root + 1) * 512 - at));
            for (i = 2; i < size / 512; i++)
                if (i != root && i != root + 1)
                    b[1 + (i - 2) / 32] |= 1UL << ((i - 2) & 31);
            sum(b, 0);
        }
        ok = _lwrite(f, (LPSTR)buf, (UINT)(size - at < chunk ? size - at : chunk)) == (UINT)(size - at < chunk ? size - at : chunk);
    }
    GlobalUnlock(g);
    GlobalFree(g);
    if (f != HFILE_ERROR) {
        _lclose(f);
        if (!ok)
            erase_file(file);
    }
    SetCursor(old);
    if (!ok)
        MessageBox(owner, "The image cannot be made.\n\nThe disk may be full or write-protected.", title, MB_OK | MB_ICONEXCLAMATION);
    return ok;
}
