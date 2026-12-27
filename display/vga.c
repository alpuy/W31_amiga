/*
 * vga.c - VGA.DRV: Enable, Disable, the GDIINFO, Control (escapes),
 * EnumObj, EnumDFonts and the entry points GDI does not use.
 *
 * Sources: the Windows 3.1 DDK's Device Driver Adaptation Guide (the
 * display driver chapters and each function's reference page) and
 * black-box observation of Windows 3.1's VGA.DRV through VGREC, the
 * recording stand-in (tests/vgaprobe.sh -l: every call GDI and USER make,
 * the values they pass, what comes back, the bytes each entry pops).
 */
#include "vga.h"

/* The GDIINFO, value for value as Windows 3.1's VGA.DRV gives it to GDI
   (VGREC: Enable(style 1) returned 6Eh and these 55 words; GDI's
   GetDeviceCaps reads them back, so programs see every one). */
#ifdef SVGA
GDIINFO gdiinfo;                        /* svga.c: made at the first Enable */
GDIINFO vga_gdiinfo = {
#else
GDIINFO gdiinfo = {
#endif
    0x030A,             /* dpVersion */
    1,                  /* dpTechnology: DT_RASDISPLAY */
    208, 156,           /* dpHorzSize, dpVertSize (mm) */
    640, 480,           /* dpHorzRes, dpVertRes */
    1, 4,               /* dpBitsPixel, dpPlanes */
    -1, 80, 0, 0,       /* dpNumBrushes, dpNumPens, futureuse, dpNumFonts */
    16,                 /* dpNumColors */
    0x23,               /* dpDEVICEsize (GetDeviceCaps(PDEVICESIZE)) */
    0,                  /* dpCurves: none (GDI makes them of scan lines) */
    0x22,               /* dpLines: LC_POLYLINE | LC_STYLED */
    0x08,               /* dpPolygonals: PC_SCANLINE only */
    0x2204,             /* dpText: TC_CP_STROKE | TC_EA_DOUBLE | TC_RA_ABLE */
    1,                  /* dpClip: CP_RECTANGLE */
    0x46D9,             /* dpRaster: BITBLT BITMAP64 GDI20_OUTPUT SAVEBITMAP
                           DI_BITMAP DIBTODEV BIGFONT OP_DX_OUTPUT */
    36, 36, 51,         /* dpAspectX, Y, XY */
    102,                /* dpStyleLen */
    { 2080, 1560 }, { 640, -480 },     /* MM_LOMETRIC */
    { 20800, 15600 }, { 640, -480 },   /* MM_HIMETRIC */
    { 325, 325 }, { 254, -254 },       /* MM_LOENGLISH */
    { 1625, 1625 }, { 127, -127 },     /* MM_HIENGLISH */
    { 2340, 2340 }, { 127, -127 },     /* MM_TWIPS */
    96, 96,             /* dpLogPixelsX, Y */
    4,                  /* dpDCManage */
    0,                  /* dpCaps1 */
    0, 0,               /* dpSpotSizeX, Y */
    0, 0, 0             /* palette: none */
};

BYTE enabled;
BYTE repaint_off;
static BYTE background;                 /* 386 Enhanced mode: a DOS VM has the screen */
static BYTE repaint_due;                /* RepaintScreen postponed (UserRepaintDisable) */
static BYTE first_enable = 1;
static void trail_boot(void);          /* mouse trails: below */
int disp_init(void);
void k_screen_size(long w, long h);
COLORREF index_rgb(int i);
#ifdef SVGA
#define STATIC_PAL
#else
#define STATIC_PAL static
#endif

SYSSCREEN scr;
static int have_scr;
int __cdecl __far vga_init(void)
{
    return 1;
}

/* the machine's screen, its colours the 16 of index_rgb (a plane's bit:
   0 blue, 1 green, 2 red, 3 intensity) */
int disp_init(void)
{
    BYTE pal[48];
    int i;
    if (have_scr)
        return 1;
    if (!sys->screen(&scr))
        return 0;
    for (i = 0; i < 16; i++) {
        COLORREF c = index_rgb(i);
        pal[i * 3] = GetRValue(c), pal[i * 3 + 1] = GetGValue(c), pal[i * 3 + 2] = GetBValue(c);
    }
    sys->palette(pal, 16L);
    gdiinfo.dpHorzRes = (short)scr.width;
    gdiinfo.dpVertRes = (short)scr.height;
    if (scr.height < 350) {             /* 240p: pixels twice as high as wide */
        gdiinfo.dpAspectY = 72, gdiinfo.dpAspectXY = 80;
        gdiinfo.dpLogPixelsY = 48;
        gdiinfo.dpMLoVpt.y = gdiinfo.dpMHiVpt.y = (short)-scr.height;
        gdiinfo.dpELoWin.y *= 2;
        gdiinfo.dpEHiWin.y *= 2;
        gdiinfo.dpTwpWin.y *= 2;
    }
    k_screen_size(scr.width, scr.height);
    have_scr = 1;
    bl_init();
    return 1;
}

/* DWORD Enable(lpDevice, wStyle, lpDestDevType, lpOutputFile, lpData):
   style bit 0 set: copy the GDIINFO and return its size; else set up the
   PDEVICE and the hardware (GDI: also when Windows comes back from a DOS
   program in Standard mode). VGREC: GDI's first CreateDC calls it with
   style 1, then 0; it pops 18 bytes. */
WORD EXPORT Enable(LPVOID lpDevice, WORD style, LPCSTR type, LPCSTR file, LPVOID data)
{
    (void)type;
    (void)file;
    (void)data;
    if (style & 1) {
        disp_init();
#ifdef SVGA
        svga_gdiinfo();
#endif
        memcpyf(lpDevice, &gdiinfo, sizeof gdiinfo);
        return sizeof gdiinfo;
    }
    if (!disp_init())
        return 0;
    {
        LPPDEV d = (LPPDEV)lpDevice;
        d->pdType = PDEV_TYPE;
        d->width = SCR_W;
        d->height = SCR_H;
        d->magic = PDEV_MAGIC;
    }
    if (first_enable) {
        first_enable = 0;
        trail_boot();
    }
    enabled = 1;
#ifdef SVGA
    pk_band_alloc();                    /* (not at a switch back: no allocation there) */
#endif
    background = 0;
    cursor_init();
    return 1;
}

/* void Disable(lpDevice): Windows ends, or (Standard mode) a DOS program
   gets the screen: text mode; Enable comes again on the way back */
WORD EXPORT Disable(LPVOID lpDevice)
{
    (void)lpDevice;
    enabled = 0;
    cursor_off();
    save_discard();
    background = 0;
    return 1;
}

/* WORD Control(lpDevice, wFunction, lpInData, lpOutData): escapes */
#define QUERYESCSUPPORT 8
#define GETCOLORTABLE 5
#define MOUSETRAILS 39

/* ---- Mouse trails (DDK "Mouse Trails", MOUSETRAILS; the drawing is
   cursor.c's). Observed on Windows 3.1's VGA.DRV with VG9
   (tests/apps/vg9.c, drivers/vga/README.md):
   - at the first Enable WIN.INI [windows] MouseTrails is read (absent:
     -7): on when 0 or more, the size its absolute value cut to 1..7 (0
     and words that are no number: on, size 1; 9: on, 7; -5: off, 5); the
     driver writes nothing then;
   - QUERYESCSUPPORT(MOUSETRAILS): the size, negative when off;
   - MOUSETRAILS n, the result the same: 1..7 (more: 7) the size, on, and
     MouseTrails=n written; 0 off, and MouseTrails=-size written when it
     was on; -1 on, and MouseTrails=size written when it was off (WIN.INI
     is not read: the size is the driver's); -2 off, -3 on, neither
     writing; below -3 as -3, but -32768 as -1. Contrary to the DDK, -1
     does not read WIN.INI and 0 writes nothing when already off.
   - the cursor and trail come off the screen when the escape turns the
     trail on or off or sets a size (cursor_trail); QUERYESCSUPPORT and an
     escape that changes nothing leave them.
   UNVERIFIED: 3.1's driver sometimes writes the positive value with a
   leading space (" 7"), depending on something VG9 did not find (not the
   caller's stack); w16 never does. 1000 (seen once) turned trails on at 7
   without writing WIN.INI there. ---- */
static BYTE trail_on;
static BYTE trail_size = 7;

static int trail_state(void)
{
    return trail_on ? trail_size : -(int)trail_size;
}

static void trail_write(int v)
{
    char b[4];
    int i = 0;
    if (v < 0) {
        b[i++] = '-';
        v = -v;
    }
    b[i++] = (char)('0' + v);
    b[i] = 0;
    WriteProfileString("windows", "MouseTrails", b);
}

static void trail_set(int on, int size)
{
    trail_on = (BYTE)on;
    trail_size = (BYTE)size;
    cursor_trail(on, size);
}

static void trail_boot(void)
{
    int v = GetProfileInt("windows", "MouseTrails", -7);
    /* a still trail runs down an image every 2 ticks (the first on the
       first tick): about 600 ms for seven images, as Windows 3.1's trail
       looked to the user, booted interactively in DOSBox (550-600 ms; set
       from that observation, not measured by a probe: VG9 and CR1 see
       3.1's driver drop one image per CheckCursor call). SYSTEM.INI [w16]
       MouseTrailDecay=1: one a tick, what the probes compare with 3.1. */
    int on = v >= 0;
    cursor_decay(GetPrivateProfileInt("w16", "MouseTrailDecay", 2, "SYSTEM.INI"));
    if (v < 0)
        v = v == -32768 ? TRAIL_MAX : -v;
    if (v < 1)
        v = 1;
    if (v > TRAIL_MAX)
        v = TRAIL_MAX;
    trail_set(on, v);
}

static int mouse_trails(int n)
{
    if (n >= 1) {
        if (n > TRAIL_MAX)
            n = TRAIL_MAX;
        trail_set(1, n);
        trail_write(n);
    } else if (n == 0 || n == -2) {
        if (trail_on) {
            trail_set(0, trail_size);
            if (n == 0)
                trail_write(-(int)trail_size);
        }
    } else if (!trail_on) {
        /* -1 (and -32768) write WIN.INI; -3 and below do not */
        trail_set(1, trail_size);
        if (n == -1 || n == -32768)
            trail_write(trail_size);
    }
    return trail_state();
}
WORD EXPORT Control(LPVOID lpDevice, WORD fn, LPVOID in, LPVOID out)
{
    (void)lpDevice;
    switch (fn) {
    case QUERYESCSUPPORT:
        if (!in)
            return 0;
        /* VG8: GETCOLORTABLE and QUERYESCSUPPORT 1; MOUSETRAILS the
           trail's state (VG9: the size, negative when off) */
        switch (*(LPWORD)in) {
        case QUERYESCSUPPORT:
        case GETCOLORTABLE:
            return 1;

        case MOUSETRAILS:
            return (WORD)trail_state();
        }
        return 0;
    case MOUSETRAILS:
        if (!in)
            return 0;
        return (WORD)mouse_trails(*(LPSHORT)in);
    case GETCOLORTABLE:
        if (!in || !out)
            return 0;
        {
            int i = *(LPSHORT)in;
#ifdef SVGA
            if (pk_mode)
                return pk_getcolortable(i, (DWORD __far *)out);
#endif
            if (i < 0 || i > 15)
                return 0;
            *(DWORD __far *)out = index_rgb(dib_to_index[i]);
            return 1;
        }
    }
    return 0;
}

typedef WORD (__far __pascal *ENUMPROC)(LPVOID, LPVOID);

/* WORD EnumObj(lpDevice, wStyle, lpCallback, lpClientData): what
   Windows 3.1's driver enumerates (VG8, EnumObjects):
   - pens: styles 0-4 (solid ... dash-dot-dot), each in the 16 colours
     from white down to black (index order backwards), width 0;
   - brushes: solid ones in every colour whose red, green and blue are
     each 255, 192, 128, 64 or 0 (blue changing fastest, from 255 down),
     then hatched ones, hatch 5 down to 0, each in the 16 colours from
     white down to black.
   The last callback's answer is returned (1 when it never said stop). */
WORD EXPORT EnumObj(LPVOID lpDevice, WORD style, FARPROC cb, LPVOID data)
{
    static const BYTE levels[5] = { 255, 192, 128, 64, 0 };
    WORD r = 1;
    int i, h, rr, gg, bb;
    (void)lpDevice;
    if (style == OBJ_PEN) {
        LPEN p;
        for (h = LS_SOLID; h <= LS_DASHDOTDOT; h++)
            for (i = 15; i >= 0; i--) {
                p.lopnStyle = h;
                p.lopnWidth.x = 0;
                p.lopnWidth.y = 0;
                p.lopnColor = index_rgb(i);
                r = ((ENUMPROC)cb)((LPVOID)&p, data);
                if (!r)
                    return 0;
            }
    } else if (style == OBJ_BRUSH) {
        LBRUSH b;
        for (rr = 0; rr < 5; rr++)
            for (gg = 0; gg < 5; gg++)
                for (bb = 0; bb < 5; bb++) {
                    b.lbStyle = BS_SOLID;
                    b.lbColor = RGB(levels[rr], levels[gg], levels[bb]);
                    b.lbHatch = 0;
                    b.lbBkColor = 0;
                    r = ((ENUMPROC)cb)((LPVOID)&b, data);
                    if (!r)
                        return 0;
                }
        for (h = 5; h >= 0; h--)
            for (i = 15; i >= 0; i--) {
                b.lbStyle = BS_HATCHED;
                b.lbColor = index_rgb(i);
                b.lbHatch = h;
                b.lbBkColor = 0;
                r = ((ENUMPROC)cb)((LPVOID)&b, data);
                if (!r)
                    return 0;
            }
    }
    return r;
}

/* WORD EnumDFonts(lpDevice, lpFaceName, lpCallback, lpClientData): the
   display has no device fonts */
WORD EXPORT EnumDFonts(LPVOID lpDevice, LPCSTR face, FARPROC cb, LPVOID data)
{
    (void)lpDevice;
    (void)face;
    (void)cb;
    (void)data;
    return 1;
}

/* the entry points GDI does not use (DDK: stubs returning 0) */
WORD EXPORT DeviceMode(WORD hwnd, WORD hinst, LPCSTR type, LPCSTR file)
{
    (void)hwnd;
    (void)hinst;
    (void)type;
    (void)file;
    return 1;
}

WORD EXPORT SetAttribute(LPVOID lpDevice, WORD state, WORD index, WORD attr)
{
    (void)lpDevice;
    (void)state;
    (void)index;
    (void)attr;
    return 0;
}

WORD EXPORT DeviceBitmap(LPVOID lpDevice, WORD cmd, LPVOID bm, LPVOID bits)
{
    (void)lpDevice;
    (void)cmd;
    (void)bm;
    (void)bits;
    return 0;
}

WORD EXPORT CreateBitmap(void)
{
    return 0;
}

/* ---- 386 Enhanced mode's screen switches (the DDK's Display Driver
   Adaptation Guide, "Display hardware": the driver hooks INT 2Fh when GDI
   calls Enable; Notify Background Switch (4001h) comes before a
   full-screen DOS VM takes the screen, Notify Foreground Switch (4002h)
   when Windows has it back, and the driver then has USER repaint the
   whole screen with RepaintScreen (USER.275), unless USER has postponed
   that with UserRepaintDisable). While in the background nothing is drawn
   on the screen (surf_get gives no screen surface, the cursor is off):
   the DOS VM's screen is on the VGA, and Windows' is drawn again from
   nothing (the driver called 4000h: entry.asm). ---- */
WORD EXPORT UserRepaintDisable(WORD disable) { return 0; }
