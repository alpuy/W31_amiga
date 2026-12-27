/*
 * icons.c - File Manager's View > Icons: a directory as Workbench shows a
 * drawer, with the files' own icons (.info) where Workbench left them.
 *
 * The class WFS_Icons stands where the list box is (child 6 of WFS_Dir) and
 * answers the list box messages the rest of File Manager sends it, so the
 * selection, the commands and dragging are the lists'.
 *
 * Places: an icon's is Workbench's (do_CurrentX, do_CurrentY: its picture's
 * corner, in points of a screen with lines twice as high as here); its
 * middle is kept, and the lines are twice Workbench's (3/2 in 240p). Icons without a
 * place, and files without an icon, go in rows in the free cells. Dragging
 * moves them; Save Icon Positions writes the places to the .info files (as
 * Workbench's Snapshot), Arrange Icons puts all in rows (its Clean Up).
 */
#include "winfile.h"
#include "sysif.h"
extern struct sysif *k_sys(void);
extern HGLOBAL GlobalHandlePtr(const void *p);
extern HICON amiga_icon_mem(HINSTANCE inst, const BYTE *f, DWORD size);

#define CELLW       78
#define EDGE        4
#define GROUND      COLOR_WINDOW        /* (the icons have their own grey) */
#define LINES       (LOWSCR ? 3 : 4)    /* half lines here for one of Workbench's */
#define NOPLACE     0x80000000L

typedef struct {
    LPDENTRY e;
    HICON icon;                         /* its own, or none: gen */
    BYTE gen;                           /* the picture it has without */
    BYTE sel, info, placed, moved;      /* info: it has a .info file */
    long x, y;                          /* the cell's, in the whole */
    long wx, wy;                        /* as the file says */
    int  iw;                            /* its picture's width there */
    WORD date, time;                    /* the .info's: is it the same yet? */
    char name[1];
} ICO, FAR *LPICO;

typedef struct {                        /* a .info seen while reading */
    WORD date, time;
    char name[110];
} NOTE;

typedef struct {
    LPICO FAR *v;                       /* the lines */
    LPICO FAR *old;                     /* those before: their pictures */
    HGLOBAL hv, ho;
    int n, room, nold;
    int caret;
    long sx, sy, w, h;                  /* scrolled; the whole's size */
    long ox, oy;                        /* Workbench's origin, here */
    BOOL redraw, busy, rows;            /* rows: nobody has placed any */
    int cols;
    char path[PATHLEN];
    POINT from, to;                     /* the band */
    BOOL band;
    NOTE FAR *notes;
    HGLOBAL hnotes;
    int nnotes, roomn;
} BOX, FAR *LPBOX;

static LPVOID mem_alloc_far(DWORD n) { return GlobalLock(GlobalAlloc(GMEM_FIXED | GMEM_ZEROINIT, n)); }
static void mem_free_far(LPVOID p) { GlobalFree(GlobalHandlePtr(p)); }

static char cls_icons[] = "WFS_Icons";
static HICON gen_icon[3];               /* drawer, program, file */

#define BOX_OF(h) ((LPBOX)GetWindowLong(h, 0))
static int cell_h(void) { return 2 + BIGICH + 2 + 2 * g_dytext + LOWH(4); }

BOOL is_icons(HWND h)
{
    char c[16];
    return GetClassName(h, c, sizeof c) && !lstrcmp(c, cls_icons);
}

static BOOL grow(HGLOBAL *h, LPVOID *p, int *room, DWORD size)
{
    int n = *room ? *room * 2 : 64;
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, n * size);
    if (!g)
        return FALSE;
    if (*h) {
        hmemcpy(GlobalLock(g), *p, *room * size);
        GlobalFree(*h);
    }
    *h = g, *p = GlobalLock(g), *room = n;
    return TRUE;
}

static void drop_ico(LPICO i)
{
    if (i->icon)
        DestroyIcon(i->icon);
    mem_free_far(i);
}

static void drop_old(LPBOX b)
{
    int i;
    for (i = 0; i < b->nold; i++)
        if (b->old[i])
            drop_ico(b->old[i]);
    if (b->ho)
        GlobalFree(b->ho);
    b->ho = NULL, b->old = NULL, b->nold = 0;
}

/* ---- the pictures ---- */

static HICON load_gen(int k)
{
    static const char *const file[] = { "DRAWER.ICO", "TOOL.ICO", "PROJECT.ICO" };
    char p[PATHLEN];
    if (!gen_icon[k]) {
        GetWindowsDirectory(p, sizeof p);
        path_add(p, file[k], sizeof p);
        gen_icon[k] = ExtractIcon(g_hinst, p, 0);
        if ((UINT)gen_icon[k] <= 1)
            gen_icon[k] = NULL;
    }
    return gen_icon[k] ? gen_icon[k] : LoadIcon(NULL, IDI_APPLICATION);
}

static BOOL ends(LPCSTR s, LPCSTR e)
{
    int n = s_len(s), k = s_len(e);
    return n > k && !lstrcmpi(s + n - k, e);
}

/* Drawer a window shows, and a name in it: its .info file's path */
static void info_path(LPBOX b, LPICO i, LPSTR p)
{
    s_cpy(p, b->path, PATHLEN);
    path_add(p, i->name, PATHLEN);
    if (!ends(i->name, ".info") && s_len(p) + 6 < PATHLEN)
        lstrcat(p, ".info");
}

static void read_info(LPBOX b, LPICO i)
{
    char p[PATHLEN];
    long h, n;
    HGLOBAL g;
    BYTE *f;
    info_path(b, i, p);
    h = k_sys()->open(p, 0);
    if (h < 0)
        return;
    n = k_sys()->seek(h, 0, 2);
    k_sys()->seek(h, 0, 0);
    if (n >= 78 && n < 200000L && (g = GlobalAlloc(GMEM_MOVEABLE, n)) != NULL) {
        f = (BYTE *)GlobalLock(g);
        if (k_sys()->read(h, f, n) == n && *(WORD *)f == 0xE310) {
            i->info = TRUE;
            i->iw = *(WORD *)(f + 12);
            i->wx = *(long *)(f + 58), i->wy = *(long *)(f + 62);
            i->icon = amiga_icon_mem(g_hinst, f, n);
            if (!lstrcmpi(i->name, "Disk.info"))
                i->info = FALSE;        /* its place is on Workbench's screen */
        }
        GlobalUnlock(g);
        GlobalFree(g);
    }
    k_sys()->close(h);
}

static NOTE FAR *noted(LPBOX b, LPCSTR name)
{
    int i, n = s_len(name);
    for (i = 0; i < b->nnotes; i++) {
        NOTE FAR *t = b->notes + i;
        if (s_len(t->name) == n) {
            if (!lstrcmpi(t->name, name))
                return t;
        }
    }
    return NULL;
}

/* the directory's .info files, seen while it is read (dir_read) */
void icons_note(HWND h, LPCSTR name, WORD date, WORD time)
{
    LPBOX b = BOX_OF(h);
    int n = s_len(name);
    NOTE FAR *t;
    if (!b || !ends(name, ".info") || n >= (int)sizeof b->notes->name)
        return;
    if (b->nnotes == b->roomn && !grow(&b->hnotes, (LPVOID *)&b->notes, &b->roomn, sizeof(NOTE)))
        return;
    t = b->notes + b->nnotes++;
    s_cpy(t->name, name, n - 4);        /* its file's */
    t->date = date, t->time = time;
}

static void pictures(LPBOX b)
{
    int i, k;
    HCURSOR old = SetCursor(LoadCursor(NULL, IDC_WAIT));
    for (i = 0; i < b->n; i++) {
        LPICO o = b->v[i];
        NOTE FAR *t;
        LPDENTRY e = o->e;
        if (!e)
            continue;
        o->gen = (BYTE)((e->attr & ATTR_DIR) ? 0 : e->pic == BM_PROGRAM ? 1 : 2);
        t = e->pic == BM_PARENT ? NULL : noted(b, o->name);
        if (t)
            o->date = t->date, o->time = t->time;
        else
            o->date = e->date, o->time = e->time;
        for (k = 0; k < b->nold; k++)
            if (b->old[k] && !lstrcmp(b->old[k]->name, o->name)) {
                LPICO q = b->old[k];
                if (q->date == o->date && q->time == o->time && q->gen == o->gen && (q->icon || !t)) {
                    o->icon = q->icon, q->icon = NULL;
                    o->info = q->info, o->iw = q->iw, o->wx = q->wx, o->wy = q->wy;
                    /* where it was dragged to */
                    if (q->moved)
                        o->moved = o->placed = TRUE, o->x = q->x, o->y = q->y;
                    t = NULL;
                    goto done;
                }
                break;
            }
        if (t || ends(o->name, ".info"))
            read_info(b, o);
        else if (o->gen == 1 && ends(o->name, ".exe")) {
            char p[PATHLEN];
            HICON c;
            s_cpy(p, b->path, sizeof p);
            path_add(p, o->name, sizeof p);
            alias_path(p, p);
            c = ExtractIcon(g_hinst, p, 0);
            if ((UINT)c > 1)
                o->icon = c;
        }
    done:;
    }
    SetCursor(old);
}

/* ---- the places ---- */

static void bars(HWND h, LPBOX b)
{
    RECT r;
    int i;
    if (b->busy)
        return;
    b->busy = TRUE;
    b->w = b->h = 0;
    for (i = 0; i < b->n; i++) {
        if (b->v[i]->x + CELLW + EDGE > b->w)
            b->w = b->v[i]->x + CELLW + EDGE;
        if (b->v[i]->y + cell_h() + EDGE > b->h)
            b->h = b->v[i]->y + cell_h() + EDGE;
    }
    for (i = 0; i < 2; i++) {           /* (one bar may make the other needed) */
        GetClientRect(h, &r);
        if (b->sx > b->w - r.right)
            b->sx = b->w - r.right;
        if (b->sx < 0)
            b->sx = 0;
        if (b->sy > b->h - r.bottom)
            b->sy = b->h - r.bottom;
        if (b->sy < 0)
            b->sy = 0;
        SetScrollRange(h, SB_HORZ, 0, b->w > r.right ? (int)(b->w - r.right) : 0, FALSE);
        SetScrollRange(h, SB_VERT, 0, b->h > r.bottom ? (int)(b->h - r.bottom) : 0, FALSE);
        SetScrollPos(h, SB_HORZ, (int)b->sx, TRUE);
        SetScrollPos(h, SB_VERT, (int)b->sy, TRUE);
    }
    b->busy = FALSE;
}

static BOOL taken(LPBOX b, long x, long y, int upto)
{
    int i;
    for (i = 0; i < b->n; i++) {
        LPICO o = b->v[i];
        if (o->placed && x < o->x + CELLW && o->x < x + CELLW && y < o->y + cell_h() && o->y < y + cell_h())
            return TRUE;
    }
    (void)upto;
    return FALSE;
}

static int columns(HWND h)
{
    RECT r;
    int n;
    GetClientRect(h, &r);
    n = (r.right - EDGE) / CELLW;
    return n < 1 ? 1 : n;
}

/* those without a place, in the free cells */
static void fill_rows(HWND h, LPBOX b)
{
    int i, cx = 0, any = 0;
    long cy = 0;
    b->cols = columns(h);
    for (i = 0; i < b->n; i++)
        any |= b->v[i]->placed;
    for (i = 0; i < b->n; i++) {
        LPICO o = b->v[i];
        if (o->placed)
            continue;
        for (;;) {
            o->x = EDGE + (long)cx * CELLW, o->y = EDGE + cy * cell_h();
            if (++cx >= b->cols)
                cx = 0, cy++;
            if (!any || !taken(b, o->x, o->y, i))
                break;
        }
    }
    b->rows = !any;
}

static void layout(HWND h, LPBOX b)
{
    long mx = 0x7FFFFFFFL, my = 0x7FFFFFFFL;
    int i;
    for (i = 0; i < b->n; i++) {
        LPICO o = b->v[i];
        if (o->info && o->wx != NOPLACE && o->wy != NOPLACE && o->wx > -10000 && o->wx < 10000 && o->wy > -10000 && o->wy < 10000) {
            long x = o->wx + o->iw / 2 - CELLW / 2, y = o->wy * LINES / 2;
            if (x < mx)
                mx = x;
            if (y < my)
                my = y;
        }
    }
    if (mx != 0x7FFFFFFFL)
        b->ox = EDGE - mx, b->oy = EDGE - my;
    else
        b->ox = b->oy = 0;
    for (i = 0; i < b->n; i++) {
        LPICO o = b->v[i];
        if (o->moved)
            continue;
        o->placed = o->info && o->wx != NOPLACE && o->wy != NOPLACE && o->wx > -10000 && o->wx < 10000 && o->wy > -10000 && o->wy < 10000;
        if (o->placed) {
            o->x = o->wx + o->iw / 2 - CELLW / 2 + b->ox;
            o->y = o->wy * LINES / 2 + b->oy;
        }
    }
    fill_rows(h, b);
    bars(h, b);
}

static void cell(LPBOX b, int i, RECT FAR *r)
{
    r->left = (int)(b->v[i]->x - b->sx), r->top = (int)(b->v[i]->y - b->sy);
    r->right = r->left + CELLW, r->bottom = r->top + cell_h();
}

static void redo(HWND h, LPBOX b, int i)
{
    RECT r;
    if (i < 0 || i >= b->n)
        return;
    cell(b, i, &r);
    InvalidateRect(h, &r, FALSE);
}

/* the icon there (the last drawn), or -1 */
int icons_hit(HWND h, int x, int y)
{
    LPBOX b = BOX_OF(h);
    int i;
    for (i = b ? b->n - 1 : -1; i >= 0; i--) {
        long dx = x + b->sx - b->v[i]->x, dy = y + b->sy - b->v[i]->y;
        if (b->v[i]->e && dx >= 4 && dx < CELLW - 4 && dy >= 0 && dy < cell_h() - 4)
            return i;
    }
    return -1;
}

static void scroll_to(HWND h, LPBOX b, long x, long y)
{
    long ox = b->sx, oy = b->sy;
    b->sx = x, b->sy = y;
    bars(h, b);
    if (ox != b->sx || oy != b->sy) {
        ScrollWindow(h, (int)(ox - b->sx), (int)(oy - b->sy), NULL, NULL);
        UpdateWindow(h);
    }
}

static void show(HWND h, LPBOX b, int i)
{
    RECT r, c;
    long x = b->sx, y = b->sy;
    if (i < 0 || i >= b->n || !b->redraw)
        return;
    cell(b, i, &r);
    GetClientRect(h, &c);
    if (r.right > c.right)
        x += r.right - c.right;
    if (r.left < 0 || r.right - r.left > c.right)
        x = b->v[i]->x - EDGE;
    if (r.bottom > c.bottom)
        y += r.bottom - c.bottom;
    if (r.top < 0 || r.bottom - r.top > c.bottom)
        y = b->v[i]->y - EDGE;
    if (x != b->sx || y != b->sy)
        scroll_to(h, b, x, y);
}

/* the selected icons moved by a drag */
void icons_moved(HWND h, int dx, int dy)
{
    LPBOX b = BOX_OF(h);
    long mx = 0, my = 0;
    int i;
    if (!b)
        return;
    for (i = 0; i < b->n; i++) {
        LPICO o = b->v[i];
        if (o->sel && o->e)
            o->x += dx, o->y += dy, o->moved = TRUE;
        if (!o->placed)                 /* the rest stay */
            o->placed = TRUE;
        if (o->x - EDGE < mx)
            mx = o->x - EDGE;
        if (o->y - EDGE < my)
            my = o->y - EDGE;
    }
    if (mx || my) {
        for (i = 0; i < b->n; i++)
            b->v[i]->x -= mx, b->v[i]->y -= my;
        b->ox -= mx, b->oy -= my;
        b->sx -= mx, b->sy -= my;
    }
    b->rows = FALSE;
    /* the moved ones over the others */
    bars(h, b);
    InvalidateRect(h, NULL, FALSE);
}

/* View > Arrange Icons */
void icons_arrange(HWND h)
{
    LPBOX b = BOX_OF(h);
    int i;
    if (!b)
        return;
    for (i = 0; i < b->n; i++)
        b->v[i]->placed = FALSE;
    b->ox = b->oy = 0;
    b->sx = b->sy = 0;
    fill_rows(h, b);
    for (i = 0; i < b->n; i++)
        if (b->v[i]->e)
            b->v[i]->moved = TRUE;
    b->rows = TRUE;
    bars(h, b);
    InvalidateRect(h, NULL, FALSE);
}

/* View > Save Icon Positions. @return the files that could not be written */
int icons_save(HWND h, int *done)
{
    LPBOX b = BOX_OF(h);
    int i, bad = 0;
    HCURSOR old;
    *done = 0;
    if (!b)
        return 0;
    old = SetCursor(LoadCursor(NULL, IDC_WAIT));
    for (i = 0; i < b->n; i++) {
        LPICO o = b->v[i];
        char p[PATHLEN];
        long at[2], f;
        BOOL ok;
        if (!o->info)
            continue;
        at[0] = o->x - b->ox + CELLW / 2 - o->iw / 2;
        at[1] = (o->y - b->oy) * 2;
        at[1] = at[1] < 0 ? at[1] / LINES : (at[1] + LINES - 1) / LINES;
        if (at[0] == o->wx && at[1] == o->wy) {
            o->moved = FALSE;
            ++*done;
            continue;
        }
        info_path(b, o, p);
        f = k_sys()->open(p, 2);
        ok = f >= 0 && k_sys()->seek(f, 58, 0) == 58 && k_sys()->write(f, at, 8) == 8;
        if (f >= 0)
            k_sys()->close(f);
        if (ok)
            o->wx = at[0], o->wy = at[1], o->moved = FALSE, o->placed = TRUE, ++*done;
        else
            bad++;
    }
    SetCursor(old);
    return bad;
}

BOOL icons_placed(HWND h)               /* is there anything to save? */
{
    LPBOX b = BOX_OF(h);
    int i;
    for (i = 0; b && i < b->n; i++)
        if (b->v[i]->info)
            return TRUE;
    return FALSE;
}

/* ---- drawing ---- */

/* a name in two lines at most. @return how many of its letters are in the first */
static int split_name(HDC dc, LPCSTR t, int n, int w)
{
    int k = n, i;
    if ((int)LOWORD(GetTextExtent(dc, t, n)) <= w)
        return n;
    while (k > 1 && (int)LOWORD(GetTextExtent(dc, t, k)) > w)
        k--;
    for (i = k; i > 1; i--)
        if (t[i - 1] == ' ' || t[i - 1] == '-' || t[i - 1] == '_' || (t[i] == '.' && i < n))
            return i;
    return k;
}

static void draw_one(HWND h, HDC dc, LPBOX b, int i, BOOL focus)
{
    LPICO o = b->v[i];
    RECT r, l;
    char t[PATHLEN];
    int n, k, w, w2, y;
    BOOL filled = o->sel && focus;
    cell(b, i, &r);
    if (!o->e) {
        LPSTR s = load_str(IDS_NOFILES);
        SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
        TextOut(dc, r.left, r.top, s, s_len(s));
        return;
    }
    if (!o->e->sel)
        BIG_ICON(dc, r.left + (CELLW - BIGICW) / 2, r.top + 2, o->icon ? o->icon : load_gen(o->gen));
    if (o->e->pic == BM_PARENT)
        s_cpy(t, "..", sizeof t);
    else
        show_name(t, o->e->name, o->e->islong);
    n = s_len(t);
    k = split_name(dc, t, n, CELLW - 6);
    w = LOWORD(GetTextExtent(dc, t, k));
    y = r.top + 2 + BIGICH + 2;
    w2 = 0;
    if (k < n) {
        while (t[k] == ' ')
            k++;
        w2 = LOWORD(GetTextExtent(dc, t + k, n - k));
        if (w2 > CELLW - 6) {
            do {
                n--;
                t[n - 1] = t[n - 2] = t[n - 3] = '.';
                t[n] = 0;
                w2 = LOWORD(GetTextExtent(dc, t + k, n - k));
            } while (w2 > CELLW - 6 && n > k + 4);
        }
    }
    l.left = r.left + (CELLW - (w > w2 ? w : w2)) / 2 - 2;
    l.right = r.left + (CELLW + (w > w2 ? w : w2) + 1) / 2 + 2;
    l.top = y, l.bottom = y + g_dytext * (w2 ? 2 : 1) + 1;
    if (filled)
        fill_sys(dc, &l, COLOR_HIGHLIGHT);
    SetTextColor(dc, GetSysColor(filled ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT));
    TextOut(dc, r.left + (CELLW - w) / 2, y, t, k);
    if (w2)
        TextOut(dc, r.left + (CELLW - w2) / 2, y + g_dytext, t + k, n - k);
    if (o->sel && !filled) {
        HBRUSH hb = CreateSolidBrush(GetSysColor(COLOR_HIGHLIGHT));
        FrameRect(dc, &l, hb);
        DeleteObject(hb);
    }
    if (focus && i == b->caret) {
        SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
        SetBkColor(dc, GetSysColor(filled ? COLOR_HIGHLIGHT : GROUND));
        DrawFocusRect(dc, &l);
    }
}

static void paint(HWND h, LPBOX b)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    HFONT of = SelectObject(dc, g_font);
    RECT r, x;
    int i;
    BOOL focus = GetFocus() == h;
    fill_sys(dc, &ps.rcPaint, GROUND);
    SetBkMode(dc, TRANSPARENT);
    for (i = 0; b->redraw && i < b->n; i++) {
        cell(b, i, &r);
        if (!b->v[i]->e)
            r.right += 200;
        if (IntersectRect(&x, &r, &ps.rcPaint))
            draw_one(h, dc, b, i, focus);
    }
    SelectObject(dc, of);
    EndPaint(h, &ps);
}

static void band(HWND h, LPBOX b)
{
    HDC dc = GetDC(h);
    RECT r, c;
    SetRect(&r, b->from.x < b->to.x ? b->from.x : b->to.x, b->from.y < b->to.y ? b->from.y : b->to.y,
            b->from.x < b->to.x ? b->to.x : b->from.x, b->from.y < b->to.y ? b->to.y : b->from.y);
    GetClientRect(h, &c);
    IntersectClipRect(dc, 0, 0, c.right, c.bottom);
    DrawFocusRect(dc, &r);
    ReleaseDC(h, dc);
}

/* ---- the list box's part ---- */

static void tell(HWND h, int code)
{
    SendMessage(GetParent(h), WM_COMMAND, ID_DIRLIST, MAKELPARAM(h, code));
}

static void only(HWND h, LPBOX b, int i)        /* that one alone selected */
{
    int k;
    for (k = 0; k < b->n; k++) {
        BYTE s = (BYTE)(k == i && b->v[k]->e);
        if (b->v[k]->sel != s) {
            b->v[k]->sel = s;
            redo(h, b, k);
        }
    }
    if (i >= 0 && i != b->caret) {
        k = b->caret;
        b->caret = i;
        redo(h, b, k);
        redo(h, b, i);
    }
}

static int add(HWND h, LPBOX b, LPDENTRY e)
{
    LPICO o;
    int lo = 0, hi = b->n, i;
    LPCSTR name = e ? e->name : "";
    if (b->n == b->room && !grow(&b->hv, (LPVOID *)&b->v, &b->room, sizeof(LPICO)))
        return LB_ERRSPACE;
    o = (LPICO)mem_alloc_far(sizeof(ICO) + s_len(name));
    if (!o)
        return LB_ERRSPACE;
    s_cpy(o->name, name, s_len(name) + 1);
    o->e = e;
    while (e && lo < hi) {
        int m = (lo + hi) / 2;
        if (dir_compare(dirwin_of(GetParent(GetParent(h))), e, b->v[m]->e) < 0)
            hi = m;
        else
            lo = m + 1;
    }
    for (i = b->n; i > lo; i--)
        b->v[i] = b->v[i - 1];
    b->v[lo] = o;
    b->n++;
    return lo;
}

/* the nearest icon that way */
static int towards(LPBOX b, int i, int key)
{
    long best = 0x7FFFFFFFL;
    int k, r = -1;
    LPICO o;
    if (i < 0 || i >= b->n)
        return b->n ? 0 : -1;
    o = b->v[i];
    for (k = 0; k < b->n; k++) {
        long dx = b->v[k]->x - o->x, dy = b->v[k]->y - o->y, on, off, v;
        if (k == i)
            continue;
        on = key == VK_LEFT ? -dx : key == VK_RIGHT ? dx : key == VK_UP ? -dy : dy;
        off = key == VK_LEFT || key == VK_RIGHT ? dy : dx;
        if (off < 0)
            off = -off;
        if (on < (key == VK_LEFT || key == VK_RIGHT ? CELLW / 2 : cell_h() / 2))
            continue;
        if (key == VK_LEFT || key == VK_RIGHT)
            off *= 2;
        v = on + off * 2;
        if (v < best)
            best = v, r = k;
    }
    return r;
}

LRESULT CALLBACK _export IconsWndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    LPBOX b = BOX_OF(h);
    int i, k = (int)wp;
    long r;
    if (msg == WM_NCCREATE) {
        b = (LPBOX)mem_alloc_far(sizeof(BOX));
        if (!b)
            return FALSE;
        b->redraw = TRUE;
        SetWindowLong(h, 0, (LONG)b);
    }
    if (!b)
        return DefWindowProc(h, msg, wp, lp);
    switch (msg) {
    case WM_NCDESTROY:
        for (i = 0; i < b->n; i++)
            drop_ico(b->v[i]);
        drop_old(b);
        if (b->hv)
            GlobalFree(b->hv);
        if (b->hnotes)
            GlobalFree(b->hnotes);
        mem_free_far(b);
        SetWindowLong(h, 0, 0);
        break;
    case LB_RESETCONTENT: {
        LPDIRWIN d = dirwin_of(GetParent(GetParent(h)));
        drop_old(b);
        if (!lstrcmp(d->path, b->path)) {       /* the same again: its pictures and places */
            b->ho = b->hv, b->old = b->v, b->nold = b->n;
        } else {
            for (i = 0; i < b->n; i++)
                drop_ico(b->v[i]);
            if (b->hv)
                GlobalFree(b->hv);
            b->sx = b->sy = 0;
        }
        b->hv = NULL, b->v = NULL, b->n = b->room = 0;
        b->caret = 0;
        b->nnotes = 0;
        s_cpy(b->path, d->path, sizeof b->path);
        return 0;
    }
    case LB_ADDSTRING:
        return add(h, b, (LPDENTRY)lp);
    case WM_SETREDRAW:
        b->redraw = wp != 0;
        if (wp) {
            pictures(b);
            drop_old(b);
            layout(h, b);
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    case LB_GETCOUNT:
        return b->n;
    case LB_GETITEMDATA:
        return k >= 0 && k < b->n ? (LRESULT)b->v[k]->e : LB_ERR;
    case LB_SETITEMDATA:                /* (dir_renamed) */
        if (k < 0 || k >= b->n)
            return LB_ERR;
        b->v[k]->e = (LPDENTRY)lp;
        redo(h, b, k);
        return 0;
    case LB_GETITEMRECT:
        if (k < 0 || k >= b->n)
            return LB_ERR;
        cell(b, k, (RECT FAR *)lp);
        return 0;
    case LB_GETSEL:
        return k >= 0 && k < b->n ? b->v[k]->sel : LB_ERR;
    case LB_GETSELCOUNT:
        for (i = 0, k = 0; i < b->n; i++)
            k += b->v[i]->sel;
        return k;
    case LB_SETSEL:
        k = (int)LOWORD(lp);
        for (i = 0; i < b->n; i++)
            if ((i == k || k == -1) && b->v[i]->e && b->v[i]->sel != (wp != 0)) {
                b->v[i]->sel = wp != 0;
                redo(h, b, i);
            }
        return 0;
    case LB_GETCURSEL:
    case LB_GETCARETINDEX:
        return b->n ? b->caret : LB_ERR;
    case LB_SETCARETINDEX:
        if (k < 0 || k >= b->n)
            return LB_ERR;
        i = b->caret;
        b->caret = k;
        redo(h, b, i);
        redo(h, b, k);
        show(h, b, k);
        return 0;
    case LB_GETTOPINDEX:
    case LB_SETTOPINDEX:
    case LB_SETCOLUMNWIDTH:
    case LB_SETHORIZONTALEXTENT:
        return 0;
    case LB_SETITEMHEIGHT:              /* another font */
        layout(h, b);
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_GETDLGCODE:
        return DLGC_WANTARROWS | DLGC_WANTCHARS;
    case WM_ERASEBKGND:
        return TRUE;
    case WM_PAINT:
        paint(h, b);
        return 0;
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        redo(h, b, b->caret);
        tell(h, msg == WM_SETFOCUS ? LBN_SETFOCUS : LBN_KILLFOCUS);
        return 0;
    case WM_SIZE:
        if (b->busy || !b->n)
            return 0;
        if (b->rows && columns(h) != b->cols) {
            for (i = 0; i < b->n; i++)
                b->v[i]->placed = FALSE;
            fill_rows(h, b);
            InvalidateRect(h, NULL, FALSE);
        }
        bars(h, b);
        return 0;
    case WM_HSCROLL:
    case WM_VSCROLL: {
        RECT c;
        long page, line, *p = msg == WM_VSCROLL ? &b->sy : &b->sx, v = *p;
        GetClientRect(h, &c);
        page = (msg == WM_VSCROLL ? c.bottom : c.right) - 20;
        line = msg == WM_VSCROLL ? cell_h() / 2 : CELLW / 2;
        if (page < 20)
            page = 20;
        switch (wp) {
        case SB_LINEUP: v -= line; break;
        case SB_LINEDOWN: v += line; break;
        case SB_PAGEUP: v -= page; break;
        case SB_PAGEDOWN: v += page; break;
        case SB_TOP: v = 0; break;
        case SB_BOTTOM: v = 0x7FFFFFL; break;
        case SB_THUMBPOSITION:
        case SB_THUMBTRACK: v = LOWORD(lp); break;
        default: return 0;
        }
        if (msg == WM_VSCROLL)
            scroll_to(h, b, b->sx, v);
        else
            scroll_to(h, b, v, b->sy);
        return 0;
    }
    case WM_LBUTTONDOWN:
        SetFocus(h);
        i = icons_hit(h, (short)LOWORD(lp), (short)HIWORD(lp));
        if (i >= 0 && (wp & (MK_CONTROL | MK_SHIFT))) {
            k = b->caret;
            b->caret = i;
            b->v[i]->sel ^= 1;
            redo(h, b, k);
            redo(h, b, i);
        } else {
            if (i >= 0 || !(wp & (MK_CONTROL | MK_SHIFT)))
                only(h, b, i);
            if (i < 0) {
                b->band = TRUE;
                b->from.x = b->to.x = (short)LOWORD(lp);
                b->from.y = b->to.y = (short)HIWORD(lp);
                SetCapture(h);
                UpdateWindow(h);
            }
        }
        tell(h, LBN_SELCHANGE);
        return 0;
    case WM_MOUSEMOVE:
        if (b->band) {
            band(h, b);
            b->to.x = (short)LOWORD(lp), b->to.y = (short)HIWORD(lp);
            band(h, b);
        }
        return 0;
    case WM_LBUTTONUP:
        if (b->band) {
            RECT r1, r2, x;
            band(h, b);
            b->band = FALSE;
            ReleaseCapture();
            SetRect(&r1, b->from.x < b->to.x ? b->from.x : b->to.x, b->from.y < b->to.y ? b->from.y : b->to.y,
                    b->from.x < b->to.x ? b->to.x : b->from.x, b->from.y < b->to.y ? b->to.y : b->from.y);
            if (r1.right - r1.left > 3 && r1.bottom - r1.top > 3) {
                for (i = 0; i < b->n; i++) {
                    cell(b, i, &r2);
                    InflateRect(&r2, -16, -8);
                    if (b->v[i]->e && b->v[i]->e->pic != BM_PARENT && !b->v[i]->sel && IntersectRect(&x, &r1, &r2)) {
                        b->v[i]->sel = TRUE;
                        redo(h, b, i);
                    }
                }
                tell(h, LBN_SELCHANGE);
            }
        }
        return 0;
    case WM_LBUTTONDBLCLK:
        if (icons_hit(h, (short)LOWORD(lp), (short)HIWORD(lp)) >= 0)
            tell(h, LBN_DBLCLK);
        return 0;
    case WM_KEYDOWN:
        r = SendMessage(GetParent(h), WM_VKEYTOITEM, wp, MAKELPARAM(h, b->caret));
        if (r == -2)
            return 0;
        i = -1;
        switch (wp) {
        case VK_LEFT:
        case VK_RIGHT:
        case VK_UP:
        case VK_DOWN:
            i = towards(b, b->caret, wp);
            break;
        case VK_HOME:
            i = 0;
            break;
        case VK_END:
            i = b->n - 1;
            break;
        case VK_PRIOR:
        case VK_NEXT:
            SendMessage(h, WM_VSCROLL, wp == VK_PRIOR ? SB_PAGEUP : SB_PAGEDOWN, 0);
            return 0;
        case VK_SPACE:
            if (b->caret < b->n && b->v[b->caret]->e) {
                b->v[b->caret]->sel ^= 1;
                redo(h, b, b->caret);
                tell(h, LBN_SELCHANGE);
            }
            return 0;
        }
        if (i >= 0 && i < b->n) {
            only(h, b, i);
            show(h, b, i);
            tell(h, LBN_SELCHANGE);
        }
        return 0;
    case WM_CHAR:
        if (wp <= ' ')
            return 0;
        i = (int)SendMessage(GetParent(h), WM_CHARTOITEM, wp, MAKELPARAM(h, b->caret));
        if (i >= 0 && i < b->n) {
            only(h, b, i);
            show(h, b, i);
            tell(h, LBN_SELCHANGE);
        }
        return 0;
    }
    return DefWindowProc(h, msg, wp, lp);
}

BOOL icons_register(void)
{
    WNDCLASS wc;
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = IconsWndProc;
    wc.cbClsExtra = 0;
    wc.cbWndExtra = sizeof(LONG);
    wc.hInstance = g_hinst;
    wc.hIcon = NULL;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = NULL;
    wc.lpszMenuName = NULL;
    wc.lpszClassName = cls_icons;
    return RegisterClass(&wc);
}
