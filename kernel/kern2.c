/* kern2.c - tasks, modules, resources, files, strings, profile files and
   the SYSTEM, KEYBOARD and MOUSE modules' jobs, on struct sysif. */
#include "kern.h"
#include "dosapi.h"

#define UP(c) ((c) >= 'a' && (c) <= 'z' ? (c) - 32 : (c))

/* ---- log ---- */
void k_log(const char *s) { sys->log(s); }
static void hex(char *b, DWORD v)
{
    int i;
    for (i = 7; i >= 0; i--, v >>= 4)
        b[i] = "0123456789ABCDEF"[(int)(v & 15)];
}
void k_logx(const char *s, DWORD v)
{
    char b[12];
    hex(b, v);
    b[8] = '\n', b[9] = 0;
    k_log(s);
    k_log(b);
}
void k_fatal(const char *s)
{
    k_log("FATAL: ");
    k_log(s);
    k_log("\n");
    sys->exit(20);
}
void WINAPI K_DIAGOUTPUT(LPCSTR s) { k_log(s); }
static void res_close(void);
void WINAPI K_FATALEXIT(int c) { k_logx("FatalExit ", c); sys->exit(20); }
void WINAPI FatalExit(int c) { K_FATALEXIT(c); }
void WINAPI K_EXITKERNEL(WORD c) { res_close(); sys->exit(c & 0xFF); }
void WINAPI FatalAppExit(UINT a, LPCSTR s) { k_log(s); k_log("\n"); MessageBox(0, s, "Application Error", MB_ICONHAND | MB_SYSTEMMODAL); task_exit(255); }
void WINAPI OutputDebugString(LPCSTR s) { k_log(s); }
void WINAPI DebugBreak(void) {}

/* ---- strings ---- */
int WINAPI lstrlen(LPCSTR s)
{
    LPCSTR p = s;
    if (!s)
        return 0;
    while (*p)
        p++;
    return (int)(p - s);
}
LPSTR WINAPI lstrcpy(LPSTR d, LPCSTR s)
{
    LPSTR r = d;
    if (!d || !s)
        return 0;
    while ((*d++ = *s++) != 0)
        ;
    return r;
}
LPSTR WINAPI lstrcpyn(LPSTR d, LPCSTR s, int n)
{
    LPSTR r = d;
    if (!d || n <= 0)
        return 0;
    while (--n > 0 && s && *s)
        *d++ = *s++;
    *d = 0;
    return r;
}
LPSTR WINAPI lstrcat(LPSTR d, LPCSTR s)
{
    if (!d)
        return 0;
    lstrcpy(d + lstrlen(d), s);
    return d;
}
int k_icmp(LPCSTR a, LPCSTR b)
{
    while (*a && UP(*a) == UP(*b))
        a++, b++;
    return (int)UP(*a) - (int)UP(*b);
}
void WINAPI hmemcpy(void FAR *d, const void FAR *s, long n) { bcopy_(s, d, n); }
BOOL WINAPI IsBadReadPtr(const void FAR *p, UINT n) { return !p; }
BOOL WINAPI IsBadWritePtr(void FAR *p, UINT n) { return !p; }
BOOL WINAPI IsBadStringPtr(const void FAR *p, UINT n) { return !p; }
BOOL WINAPI IsBadCodePtr(FARPROC p) { return !p; }
BOOL WINAPI IsBadHugeReadPtr(const void FAR *p, DWORD n) { return !p; }
BOOL WINAPI IsBadHugeWritePtr(void FAR *p, DWORD n) { return !p; }
/* a pointer whose "selector" does not load: never here */
BOOL gp_sel(const void *p) { return TRUE; }
WORD gp_copy(void *d, const void *s, WORD n) { if (!d || !s) return 0; bcopy_(s, d, n); return n; }
WORD gp_fill(void *d, BYTE v, WORD n) { if (!d) return 0; memset(d, v, n); return n; }
DWORD gp_strlen(LPCSTR s, WORD max) { WORD n = 0; if (!s) return 0x10000L; while (n < max && s[n]) n++; return n; }

/* ---- modules ---- */
MOD *mods;
static const char *const syslibs[] = { "KERNEL", "USER", "GDI", "DISPLAY", "SYSTEM", "KEYBOARD",
                                       "MOUSE", "SOUND", "COMM", "SHELL", "COMMDLG", "MMSYSTEM", "PDFWRITE", "AMIGAPRN", 0 };
extern const APIENT api_names[];                /* generated: every export */
extern const WORD api_count;
extern const VPROC api_table[];
WORD user_ds, gdi_ds, shell_ds, commdlg_ds;       /* the libraries' data segments */

WORD mod_ds(MOD *m)
{
    if (!k_icmp(m->name, "USER")) return user_ds;
    if (!k_icmp(m->name, "GDI")) return gdi_ds;
    if (!k_icmp(m->name, "SHELL")) return shell_ds;
    if (!k_icmp(m->name, "COMMDLG")) return commdlg_ds;
    return 0;
}

static LPCSTR base(LPCSTR p)
{
    LPCSTR b = p;
    for (; *p; p++)
        if (*p == '\\' || *p == '/' || *p == ':')
            b = p + 1;
    return b;
}
static void mod_name(LPCSTR path, char *n)
{
    int i;
    path = base(path);
    for (i = 0; i < 15 && path[i] && path[i] != '.'; i++)
        n[i] = UP(path[i]);
    n[i] = 0;
}
MOD *mod_find(LPCSTR name)
{
    MOD *m;
    char n[16];
    mod_name(name, n);
    for (m = mods; m; m = m->next)
        if (!k_icmp(m->name, n))
            return m;
    return 0;
}
MOD *mod_of(HANDLE h)
{
    MOD *m;
    TASK *t;
    if (!h)
        return cur ? cur->mod : 0;
    h &= ~1;
    for (m = mods; m; m = m->next)
        if (m->hmod == h || (m->hinst && m->hinst == h))
            return m;
    for (t = tasks; t; t = t->next)
        if (t->hinst == h || (HANDLE)t->h == h)
            return t->mod;
    return 0;
}
static HGLOBAL perm(DWORD n)
{
    HGLOBAL h = GlobalAlloc(GMEM_ZEROINIT | GMEM_SHARE, n);
    if (h)
        g_ent(h)->owner = 0;
    return h;
}

/* the resource table of a file: "W68R", WORD count, WORD 0, DWORD table
   size, the entries (WORD type, WORD id, DWORD type name, DWORD name,
   DWORD offset, DWORD size), the strings. Offsets are from the "W68R".
   A program's follows its code; the last 8 bytes of the file say where
   ("W68E", DWORD offset). */
static void mod_resources(MOD *m)
{
    long h = sys->open(m->path, 0), off = 0, n, i;
    BYTE b[16];
    HGLOBAL g;
    m->nres = 0;
    if (h < 0)
        return;
    if (sys->read(h, b, 12) == 12 && *(DWORD *)b == 0x57363852L)
        ;
    else {
        n = sys->seek(h, 0, 2);
        if (n < 16 || sys->seek(h, n - 8, 0) < 0 || sys->read(h, b, 8) != 8 ||
            *(DWORD *)b != 0x57363845L)
            goto out;
        off = *(long *)(b + 4);
        if (!off || sys->seek(h, off, 0) < 0 || sys->read(h, b, 12) != 12 ||
            *(DWORD *)b != 0x57363852L)
            goto out;
    }
    n = *(long *)(b + 8);
    g = perm(n);
    if (!g)
        goto out;
    m->rtab = GlobalLock(g);
    if (sys->read(h, m->rtab, n) != n)
        goto out;
    m->nres = *(WORD *)(b + 4);
    m->resbase = off;
    g = perm(m->nres * (DWORD)sizeof(RENT));
    m->res = GlobalLock(g);
    for (i = 0; i < m->nres; i++) {
        BYTE *e = m->rtab + i * 20;
        RENT *r = &m->res[i];
        r->type = *(WORD *)e;
        r->id = *(WORD *)(e + 2);
        r->tname = *(DWORD *)(e + 4);
        r->name = *(DWORD *)(e + 8);
        r->off = *(DWORD *)(e + 12);
        r->size = *(DWORD *)(e + 16);
    }
out:
    sys->close(h);
}

static MOD *mod_new(LPCSTR path)
{
    HGLOBAL h = perm(sizeof(MOD));
    MOD *m = GlobalLock(h), **l;
    if (!m)
        return 0;
    m->hmod = h;
    mod_name(path, m->name);
    lstrcpyn(m->path, path, sizeof m->path);
    for (path = m->path; *path; path++)
        *(char *)path = UP(*path);
    m->usage = 1;
    m->expver = 0x030A;
    for (l = &mods; *l; l = &(*l)->next)
        ;
    *l = m;
    return m;
}
static void mod_gone2(MOD *m);
static void mod_gone(MOD *m)
{
    TASK *t;
    for (t = tasks; t; t = t->next)     /* USER's DLL notification */
        if (t->signal && t->hq) {
            ((LONG (WINAPI *)(HANDLE, WORD, WORD, HINSTANCE, WORD))t->signal)(m->hmod, 0x80, 0, 0, 0);
            break;
        }
    mod_gone2(m);
}
static void mod_gone2(MOD *m)
{
    MOD **l;
    WORD i;
    for (i = 0; i < m->nres; i++)
        if (m->res[i].h)
            GlobalFree(m->res[i].h);
    if (m->rtab)
        GlobalFree(GlobalHandlePtr(m->rtab));
    if (m->res)
        GlobalFree(GlobalHandlePtr(m->res));
    for (l = &mods; *l; l = &(*l)->next)
        if (*l == m) {
            *l = m->next;
            break;
        }
    GlobalFree(m->hmod);
}

char windir[64] = "C:\\WINDOWS", sysdir[64] = "C:\\WINDOWS\\SYSTEM";

void mod_init(void)
{
    int i;
    char p[80];
    for (i = 0; syslibs[i]; i++) {
        MOD *m;
        lstrcpy(p, sysdir), lstrcat(p, "\\"), lstrcat(p, syslibs[i]), lstrcat(p, ".RES");
        m = mod_new(p);
        m->hinst = perm(16);
        m->apimod = i + 1;
        mod_resources(m);
    }
}
HINSTANCE lib_inst(LPCSTR n) { MOD *m = mod_find(n); return m ? m->hinst : 0; }

/* a file looked for as Windows does: as given, then the current, Windows
   and system directories */
static long scr_w = 640, scr_h = 480;
int DISP_disp_init(void);

static BOOL find_file(LPCSTR name, LPCSTR ext, char *out)
{
    static const char *const dirs[] = { "", windir, sysdir };
    char n[260];
    int i;
    long h;
    BOOL dot = FALSE;
    LPCSTR p;
    for (p = base(name); *p; p++)
        if (*p == '.')
            dot = TRUE;
    lstrcpyn(n, name, 255);
    if (!dot && ext)
        lstrcat(n, ext);
    i = lstrlen(n);
    if (i > 4 && !k_icmp(n + i - 4, ".FON") && DISP_disp_init() && scr_h < 350) {
        /* half the lines: the fonts made for them */
        lstrcpy(out, sysdir), lstrcat(out, "\\LOW\\"), lstrcat(out, base(n));
        h = sys->open(out, 0);
        if (h >= 0) {
            sys->close(h);
            return TRUE;
        }
    }
    for (i = 0; i < 4; i++) {
        char t[260];
        if (i == 0)
            full_path(n, out);
        else if (i == 3) {
            /* the running program's own directory */
            int k;
            if (!cur || !cur->mod)
                break;
            lstrcpy(t, cur->mod->path);
            k = (int)(base(t) - (LPCSTR)t);
            lstrcpy(t + k, base(n));
            full_path(t, out);
        } else {
            lstrcpy(t, dirs[i]), lstrcat(t, "\\"), lstrcat(t, base(n));
            full_path(t, out);
        }
        h = sys->open(out, 0);
        if (h >= 0) {
            sys->close(h);
            return TRUE;
        }
    }
    return FALSE;
}

HINSTANCE WINAPI LoadLibrary(LPCSTR name)
{
    MOD *m;
    char p[260];
    if (!HIWORD(name))
        return 2;
    /* 3.1's names for SYSTEM.INI's boot fonts */
    if (!k_icmp(name, "FONTS.FON") || !k_icmp(name, "OEMFONTS.FON")) {
        static char boot[80];
        GetPrivateProfileString("boot", name, "", boot, sizeof boot, "SYSTEM.INI");
        if (!boot[0])
            return 2;
        name = boot;
    }
    m = mod_find(name);
    if (m && !m->isapp) {
        m->usage++;
        return m->hinst;
    }
    if (!find_file(name, ".DLL", p))
        return 2;
    m = mod_new(p);
    if (!m)
        return 8;
    m->hinst = perm(16);
    mod_resources(m);
    if (!m->nres) {
        mod_gone(m);
        return 11;
    }
    return m->hinst;
}
void WINAPI FreeLibrary(HINSTANCE h)
{
    MOD *m = mod_of(h);
    if (!h || !m || m->apimod || m->isapp)
        return;
    if (!--m->usage)
        mod_gone(m);
}
HMODULE WINAPI GetModuleHandle(LPCSTR n)
{
    MOD *m = HIWORD(n) ? mod_find(n) : mod_of(LOWORD(n));
    return m ? m->hmod : 0;
}
int WINAPI GetModuleUsage(HINSTANCE h) { MOD *m = mod_of(h); return m ? (m->isapp ? m->ninst : m->usage) : 0; }
int WINAPI GetModuleFileName(HINSTANCE h, LPSTR b, int n)
{
    MOD *m = mod_of(h);
    if (!m || n <= 0)
        return 0;
    lstrcpyn(b, m->path, n);
    return lstrlen(b);
}
FARPROC WINAPI GetProcAddress(HINSTANCE h, LPCSTR n)
{
    MOD *m = mod_of(h);
    WORD i;
    if (!m || !m->apimod)
        return 0;
    for (i = 0; i < api_count; i++)
        if (api_names[i].mod == m->apimod &&
            (HIWORD(n) ? !k_icmp(api_names[i].name, n) : api_names[i].ord == LOWORD(n)))
            return (FARPROC)api_names[i].fn;
    return 0;
}
HMODULE WINAPI K_GETEXEPTR(HANDLE h) { MOD *m = h ? mod_of(h) : 0; return m ? m->hmod : 0; }
HMODULE WINAPI GetExePtr(HANDLE h) { return K_GETEXEPTR(h); }
WORD WINAPI K_GETEXPWINVER(HMODULE h) { MOD *m = mod_of(h); return m ? m->expver : 0x030A; }
WORD WINAPI GetExpWinVer(HINSTANCE h) { return K_GETEXPWINVER(h); }
WORD WINAPI GetExeVersion(void) { return cur && cur->mod ? cur->mod->expver : 0x030A; }
FARPROC WINAPI MakeProcInstance(FARPROC f, HINSTANCE h) { return f; }
void WINAPI FreeProcInstance(FARPROC f) {}
HGLOBAL WINAPI GetCodeHandle(FARPROC f) { return 0; }
int WINAPI GetInstanceData(HINSTANCE h, BYTE *p, int n) { return 0; }
DWORD WINAPI GetVersion(void) { return 0x06000A03L; }       /* 3.10, "DOS" 6.0 */
DWORD WINAPI GetWinFlags(void) { return WF_PMODE | WF_CPU286 | WF_STANDARD; }

/* ---- resources ---- */
static BOOL same(MOD *m, WORD id, DWORD str, LPCSTR want)
{
    if (!HIWORD(want))
        return !str && id == LOWORD(want);
    if (*want == '#') {
        WORD v = 0;
        for (want++; *want >= '0' && *want <= '9'; want++)
            v = v * 10 + *want - '0';
        return !str && id == v;
    }
    return str && !k_icmp((LPCSTR)m->rtab + str, want);
}
HRSRC WINAPI FindResource(HINSTANCE h, LPCSTR name, LPCSTR type)
{
    MOD *m = mod_of(h);
    WORD i;
    if (!m)
        return 0;
    for (i = 0; i < m->nres; i++)
        if (same(m, m->res[i].type, m->res[i].tname, type) && same(m, m->res[i].id, m->res[i].name, name))
            return i + 1;
    return 0;
}
/* the n-th resource of a type, for programs that go through a file's icons */
HRSRC k_nth_resource(HINSTANCE h, LPCSTR type, WORD n, WORD *id)
{
    MOD *m = mod_of(h);
    WORD i;
    if (!m)
        return 0;
    for (i = 0; i < m->nres; i++)
        if (same(m, m->res[i].type, m->res[i].tname, type) && !n--) {
            if (id)
                *id = m->res[i].id;
            return i + 1;
        }
    return 0;
}
/* another file's resources, without loading it: SHELL's ExtractIcon */
HINSTANCE k_resfile(LPCSTR path)
{
    MOD *m = mod_new(path);
    if (!m)
        return 0;
    m->name[0] = 0;
    mod_resources(m);
    if (!m->nres) {
        mod_gone2(m);
        return 0;
    }
    return m->hmod;
}
void k_resfile_free(HINSTANCE h) { MOD *m = mod_of(h); if (m && !m->name[0]) mod_gone2(m); }
HGLOBAL WINAPI DirectResAlloc(HINSTANCE h, WORD t, WORD n) { return perm(n); }
/* the program file resources were last read from: open until there is
   nothing to do (a program starting reads dozens) */
static long res_f = -1;
static char res_path[200];
static void res_close(void)
{
    if (res_f >= 0)
        sys->close(res_f);
    res_f = -1;
}
static long res_open(LPCSTR p)
{
    if (res_f >= 0 && !lstrcmp_exact(p, res_path))
        return res_f;
    res_close();
    lstrcpyn(res_path, p, sizeof res_path);
    return res_f = sys->open(p, 0);
}
HGLOBAL WINAPI LoadResource(HINSTANCE h, HRSRC r)
{
    MOD *m = mod_of(h);
    RENT *e;
    long f;
    BYTE *p;
    if (!m || !r || r > m->nres)
        return 0;
    e = &m->res[r - 1];
    if (e->h && g_ent(e->h)) {
        g_ent(e->h)->res++;
        return e->h;
    }
    e->h = perm(e->size);
    if (!e->h)
        return 0;
    p = g_ent(e->h)->p;
    f = res_open(m->path);
    if (f < 0 || sys->seek(f, m->resbase + e->off, 0) < 0 || sys->read(f, p, e->size) != e->size) {
        res_close();
        GlobalFree(e->h);
        e->h = 0;
        return 0;
    }
    g_ent(e->h)->res = 1;
    return e->h;
}
void FAR *WINAPI LockResource(HGLOBAL h) { return GlobalLock(h); }
BOOL WINAPI FreeResource(HGLOBAL h)
{
    MOD *m;
    WORD i;
    GENT *g = g_ent(h);
    if (!g)
        return FALSE;
    if (g->res > 1) {
        g->res--;
        return FALSE;
    }
    for (m = mods; m; m = m->next)
        for (i = 0; i < m->nres; i++)
            if (m->res[i].h == h)
                m->res[i].h = 0;
    GlobalFree(h);
    return FALSE;
}
DWORD WINAPI SizeofResource(HINSTANCE h, HRSRC r)
{
    MOD *m = mod_of(h);
    return m && r && r <= m->nres ? m->res[r - 1].size : 0;
}
int WINAPI AccessResource(HINSTANCE h, HRSRC r)
{
    MOD *m = mod_of(h);
    long f;
    if (!m || !r || r > m->nres || (f = sys->open(m->path, 0)) < 0)
        return -1;
    sys->seek(f, m->resbase + m->res[r - 1].off, 0);
    return (int)f;
}
HGLOBAL WINAPI AllocResource(HINSTANCE h, HRSRC r, DWORD n)
{
    return GlobalAlloc(GMEM_MOVEABLE, n ? n : SizeofResource(h, r));
}
RSRCHDLRPROC WINAPI SetResourceHandler(HINSTANCE h, LPCSTR t, RSRCHDLRPROC p) { return 0; }

/* ---- tasks: coroutines ---- */
TASK *cur, *tasks;
static TASK boot;
static WORD ntask;
extern void ctx_switch(unsigned char **from, unsigned char *to);   /* switch.S */

typedef void (*TICKPROC)(void);
static struct { TICKPROC p; WORD rate; DWORD due; } systimer[8];
static WORD timers_on;
static void (*kbd_event)(WORD, WORD, WORD, WORD);
static void (*mouse_event)(WORD, WORD, WORD, WORD, WORD, WORD);
extern void WINAPI KBD_EVENT(WORD, WORD, WORD, WORD);
extern void WINAPI MOUSE_EVENT_C(WORD, WORD, WORD, WORD, WORD, WORD);
static WORD kbd_on, mouse_on;
void k_screen_size(long w, long h) { scr_w = w, scr_h = h; }
/* a screen of half the lines (240p) */
int k_low(void) { return DISP_disp_init() && scr_h < 350; }

extern void wave_event(void), snd_event(void), wave_task_gone(HTASK), snd_boot(void), snd_exit(void);

/* the machine's events and timer ticks to USER: what interrupts did */
void kernel_poll(void)
{
    static BYTE inside;
    SYSEVENT e;
    int i;
    DWORD now;
    if (inside)
        return;
    inside = 1;
    now = sys->ticks();
    if (timers_on)
        for (i = 0; i < 8; i++)
            if (systimer[i].p && (long)(now - systimer[i].due) >= 0) {
                int n = 0;
                /* late: a few ticks at once, not hundreds */
                do {
                    systimer[i].p();
                    systimer[i].due += systimer[i].rate;
                } while ((long)(now - systimer[i].due) >= 0 && ++n < 20);
                if ((long)(now - systimer[i].due) >= 0)
                    systimer[i].due = now + systimer[i].rate;
            }
    while (sys->input(&e)) {
        if (e.type == SE_KEY && kbd_on)
            KBD_EVENT((WORD)e.a | (e.c & 1 ? 0x8000 : 0), (WORD)e.b | (e.c & 2 ? 0x100 : 0), 0, 0);
        else if (e.type == SE_MOUSE && mouse_on) {
            /* rounded so that USER's (v * width) >> 16 gives the same pixel */
            WORD x = (WORD)(((DWORD)e.a * 65536UL + scr_w - 1) / scr_w);
            WORD y = (WORD)(((DWORD)e.b * 65536UL + scr_h - 1) / scr_h);
            MOUSE_EVENT_C(0x8001 | (WORD)e.c, x, y, 2, 0, 0);
        } else if (e.type == SE_REDRAW)
            InvalidateRect(0, NULL, TRUE);
        else if (e.type == SE_DISK) {   /* File Manager reads them again */
            HWND h = FindWindow("WFS_Frame", NULL);
            if (h)
                PostMessage(h, 0x0034, 1, e.a);         /* WM_FILESYSCHANGE */
            h = FindWindow("Progman", NULL);    /* the disks on the desktop */
            if (h)
                PostMessage(h, RegisterWindowMessage("W31AmigaApps"), 2, 0);
        } else if (e.type == SE_SOUND) {
            wave_event();
            snd_event();
        } else if (e.type == SE_APPS) { /* Program Manager's icons and menu */
            HWND h = FindWindow("Progman", NULL);
            if (h)
                PostMessage(h, RegisterWindowMessage("W31AmigaApps"), 0, 0);
            h = FindWindow("WFS_Frame", NULL);
            if (h)
                PostMessage(h, RegisterWindowMessage("W31AmigaApps"), 0, 0);
        } else if (e.type == SE_WINS) { /* Amiga programs' windows: appicons.c */
            HWND h = FindWindow("Progman", NULL);
            if (h)
                PostMessage(h, RegisterWindowMessage("W31AmigaApps"), 1, 0);
        } else if (e.type == SE_EXPOSE) {
            RECT r;
            SetRect(&r, (short)e.a, (short)(e.a >> 16), (short)e.b, (short)(e.b >> 16));
            RedrawWindow(GetDesktopWindow(), &r, 0, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
        } else if (e.type == SE_QUIT) {
            HWND h = FindWindow("Progman", NULL);
            if (h)
                PostMessage(h, WM_CLOSE, 0, 0);
        }
    }
    inside = 0;
}

static void switch_to(TASK *t)
{
    TASK *o = cur;
    if (t == cur)
        return;
    cur = t;
    ctx_switch(&o->sp, t->sp);
}
static void reap(void)
{
    TASK **l, *t;
    for (l = &tasks; (t = *l) != 0;)
        if (t->dead && t != cur) {
            *l = t->next;
            GlobalFree(GlobalHandlePtr(t->stack));
            GlobalFree(t->h);
        } else
            l = &t->next;
}
/* the next task with an event, after the current one in turn */
static TASK *ready(void)
{
    TASK *t, *s = cur && cur != &boot ? cur : 0;
    for (t = s ? s->next : tasks; t; t = t->next)
        if (t->events > 0 && !t->dead)
            return t;
    for (t = tasks; t; t = t->next) {
        if (t->events > 0 && !t->dead)
            return t;
        if (t == s)
            break;
    }
    return 0;
}
void reschedule(void)
{
    TASK *t;
    for (;;) {
        kernel_poll();
        t = ready();
        if (t)
            break;
        res_close();
        sys->wait(timers_on ? 27 : 200);
    }
    switch_to(t);
    reap();
}
BOOL WINAPI K_WAITEVENT(HTASK t)
{
    if (cur->events > 0) {
        cur->events--;
        kernel_poll();
        return FALSE;
    }
    while (cur->events <= 0)
        reschedule();
    cur->events--;
    return TRUE;
}
static TASK *task_of(HTASK h)
{
    TASK *t;
    if (!h)
        return cur;
    for (t = tasks; t; t = t->next)
        if (t->h == h && !t->dead)
            return t;
    return boot.h == h ? &boot : 0;
}
BOOL WINAPI K_POSTEVENT(HTASK h) { TASK *t = task_of(h); if (!t) return FALSE; t->events++; return TRUE; }
WORD WINAPI K_OLDYIELD(void)
{
    TASK *t;
    kernel_poll();
    cur->events++;
    t = ready();
    if (t && t != cur)
        switch_to(t), reap();
    cur->events--;
    return 0;
}
void WINAPI Yield(void) { extern void WINAPI U_USERYIELD(void); if (cur->hq) U_USERYIELD(); else K_OLDYIELD(); }
WORD WINAPI K_DIRECTEDYIELD(HTASK h)
{
    TASK *t = task_of(h);
    if (!t || t == cur || t->events <= 0)
        return K_OLDYIELD();
    cur->events++;
    switch_to(t);
    reap();
    cur->events--;
    return 0;
}
HTASK WINAPI GetCurrentTask(void) { return cur->h; }
UINT WINAPI GetNumTasks(void) { return ntask; }
WORD WINAPI K_GETTASKQUEUE(HTASK h) { TASK *t = task_of(h); return t ? t->hq : 0; }
WORD WINAPI K_SETTASKQUEUE(HTASK h, WORD q) { TASK *t = task_of(h); WORD o; if (!t) return 0; o = t->hq; t->hq = q; return o; }
FARPROC WINAPI K_SETTASKSIGNALPROC(HTASK h, FARPROC p) { TASK *t = task_of(h); FARPROC o; if (!t) return 0; o = t->signal; t->signal = p; return o; }
WORD WINAPI K_GETTASKDS(void) { return cur->ds; }
BOOL WINAPI K_ISWINOLDAPTASK(HTASK h) { return FALSE; }
HINSTANCE k_task_inst(HTASK h) { TASK *t = task_of(h); return t ? t->hinst : 0; }
UINT WINAPI GetCurrentPDB(void) { return 0; }
LPSTR WINAPI GetDOSEnvironment(void) { static char env[] = "PATH=C:\\WINDOWS\0TEMP=C:\\TEMP\0windir=C:\\WINDOWS\0"; return env; }
UINT WINAPI SetErrorMode(UINT m) { WORD o = cur->errmode; cur->errmode = m; return o; }
UINT WINAPI SetHandleCount(UINT n) { return n; }
HTASK WINAPI IsTask_(HTASK h) { return task_of(h) ? h : 0; }
BOOL WINAPI IsTask(HTASK h) { return h && task_of(h) != 0; }
int WINAPI Catch(int FAR *b) { return 0; }
void WINAPI Throw(const int FAR *b, int n) { k_fatal("Throw"); }
void WINAPI SwapRecording_(void) {}
LONG WINAPI SetSwapAreaSize(UINT n) { return MAKELONG(64, 64); }
void WINAPI LimitEmsPages(DWORD n) {}
void WINAPI ValidateFreeSpaces_(void) {}
FARPROC WINAPI SetUnhandledProc_(FARPROC f) { return 0; }

void task_exit(int code)
{
    TASK *t = cur;
    HTASK h = t->h;
    if (t == &boot)
        res_close(), sys->exit(code);
    if (t->signal)
        ((LONG (WINAPI *)(HANDLE, WORD, WORD, HINSTANCE, WORD))t->signal)(h, 0x20, code, t->hinst, t->hq);
    if (t->mod && !--t->mod->ninst) {
        MOD *m = t->mod;
        t->mod = 0;
        mod_gone(m);
    }
    k_files_close(h);
    wave_task_gone(h);
    g_task_gone(h);
    if (t->image) {
        TASK *o;
        for (o = tasks; o; o = o->next)     /* its classes go on with another's copy */
            if (o != t && o->mod == t->mod && o->image && !o->dead) {
                class_rebase(t->image, t->imgsize, o->image);
                break;
            }
        g_ent(GlobalHandlePtr(t->image))->owner = 0;
        GlobalFree(GlobalHandlePtr(t->image));
    }
    GlobalFree(t->hinst);
    ntask--;
    t->dead = 1;
    t->events = 0;
    if (!ntask)
        res_close(), sys->exit(0);
    for (;;)
        reschedule();
}

static void task_main(void)
{
    APPHDR *a = cur->hdr;
    int r = a->start(cur->hinst, cur->hprev, cur->cmd, cur->show);
    task_exit(r);
}

/* ---- loading a program: a hunk file of one hunk with 32-bit relocations
   (tools/mkhunk.py), its APPHDR at the start ---- */
#define rd(h, p, n) (sys->read(h, p, n) == (n))
/* Each instance of a program has its own copy of the code and the
   variables, but its classes are the first one's: a window procedure in
   another instance's copy, as the same place in the current one's */
FARPROC k_own_proc(FARPROC f)
{
    TASK *t;
    DWORD a = (DWORD)f;
    if (cur && cur->image && a - (DWORD)cur->image >= cur->imgsize)
        for (t = tasks; t; t = t->next)
            if (t != cur && t->mod == cur->mod && t->image && a - (DWORD)t->image < t->imgsize)
                return (FARPROC)(a - (DWORD)t->image + (DWORD)cur->image);
    return f;
}

/* the n-th program, for the machine's side to say where it is (amiga.c's
   watch): o its code, that's size, its stack, that's size, the stack
   pointer it left, 1 the one running. @return its file's name, 0 no more */
const char *k_task_at(long n, unsigned long *o)
{
    TASK *t;
    for (t = tasks; t && n > 0; t = t->next)
        n--;
    if (!t)
        return 0;
    o[0] = (DWORD)t->image, o[1] = t->imgsize, o[2] = (DWORD)t->stack, o[3] = t->stacksize;
    o[4] = (DWORD)t->sp, o[5] = t == cur;
    return t->mod ? (const char *)t->mod->path : "";
}

static unsigned char *load_image(LPCSTR path, DWORD *size, int *err)
{
    long h = sys->open(path, 0), n, i;
    DWORD w[8];
    unsigned char *p = 0;
    HGLOBAL g = 0;
    *err = 2;
    if (h < 0)
        return 0;
    *err = 11;
    /* 3F3 0 1 0 0 size, 3E9 n code, 3EC n 0 offsets 0, 3F2 */
    if (!rd(h, w, 32L) || w[0] != 0x3F3 || w[1] || w[2] != 1 || (w[6] & 0x3FFFFFFFL) != 0x3E9)
        goto out;
    *size = (w[5] & 0x3FFFFFFFL) * 4;
    n = w[7] * 4;
    /* ours? the magic is at 4 */
    if (n < 40)
        goto out;
    g = GlobalAlloc(GMEM_FIXED | GMEM_SHARE, *size);
    *err = 8;
    if (!g)
        goto out;
    p = g_ent(g)->p;
    *err = 11;
    if (!rd(h, p, n) || *(DWORD *)(p + 4) != 0x57363841L) {
        *err = -1;                      /* another Amiga program */
        goto bad;
    }
    bzero_(p + n, *size - n);
    if (!rd(h, w, 4L))
        goto bad;
    if (w[0] == 0x3EC) {
        if (!rd(h, w, 8L))
            goto bad;
        for (n = w[0]; n > 0;) {
            DWORD r[64];
            long k = n > 64 ? 64 : n;
            if (!rd(h, r, k * 4))
                goto bad;
            for (i = 0; i < k; i++)
                *(DWORD *)(p + r[i]) += (DWORD)p;
            n -= k;
        }
    }
    sys->close(h);
    sys->flush(p, *size);
    *err = 0;
    return p;
bad:
    GlobalFree(g);
    p = 0;
out:
    sys->close(h);
    return p;
}

/* a name with its directory: that file, before Windows' own of the same
   name ("D:\\UTILITIES\\CLOCK" is the Amiga's, not CLOCK.EXE) */
static BOOL find_there(LPCSTR name, char *out)
{
    LPCSTR p;
    char n[260];
    long h;
    int i;
    for (p = name; *p && *p != '\\' && *p != ':'; p++)
        ;
    if (!*p || lstrlen(name) > 250)
        return 0;
    for (i = 0; i < 2; i++) {
        lstrcpy(n, name);
        if (!i)
            lstrcat(n, ".EXE");
        full_path(n, out);
        h = sys->open(out, 0);
        if (h >= 0) {
            sys->close(h);
            return 1;
        }
    }
    return 0;
}

HINSTANCE run_program(LPCSTR name, LPCSTR args, int show)
{
    char path[260], *sp_;
    TASK *t, **l;
    MOD *m;
    HGLOBAL g;
    DWORD size, *s;
    unsigned char *img;
    int err;
    APPHDR *a;
    HINSTANCE prev = 0;
    if (!find_there(name, path) && !find_file(name, ".EXE", path)) {
        if (!find_file(name, "", path))
            return 2;
    }
    k_log("run "), k_log(path), k_log("\n");
    img = load_image(path, &size, &err);
    if (!img) {
        k_logx("  no image", err);
        if (err == 11 || err == -1) {
            {                           /* a program of the machine's, or a file it has one for */
                long e;
                k_log("native program\n");
                e = sys->exec(path, args, cur->cwd);
                k_logx("  answer", e);
                return e ? (HINSTANCE)(e < 32 ? e : 11) : 33;
            }
            return 11;
        }
        return err;
    }
    a = (APPHDR *)img;
    g = perm(sizeof(TASK));
    t = GlobalLock(g);
    t->h = g;
    m = mod_find(path);
    if (m && !m->isapp)
        m = 0;
    if (m) {
        TASK *o;
        for (o = tasks; o; o = o->next)
            if (o->mod == m && !o->dead)
                prev = o->hinst;
        m->ninst++;
    } else {
        m = mod_new(path);
        m->isapp = 1;
        m->ninst = 1;
        m->expver = a->expver;
        mod_resources(m);
    }
    t->mod = m;
    t->hprev = prev;
    t->image = img;
    k_logx("  image", (DWORD)img);
    k_logx("  size", size);
    t->imgsize = size;
    t->hdr = a;
    t->show = show;
    lstrcpyn(t->cmd, args ? args : "", sizeof t->cmd);
    lstrcpy(t->cwd, cur->cwd);
    /* its data segment: the local heap */
    t->ds = g_alloc64(0xFFF0L);
    t->hinst = t->ds;
    lh_init(t->ds, 0, 0xFFFF);
    *a->ds = t->ds;
    *a->api = api_table;
    t->stacksize = a->stack < 24576 ? 24576 : a->stack;
    t->stack = GlobalLock(GlobalAlloc(GMEM_SHARE, t->stacksize));
    if (!t->ds || !t->stack) {
        k_log("no memory for a task\n");
        return 8;
    }
    g_ent(GlobalHandlePtr(t->stack))->owner = 0;
    g_ent(t->ds)->owner = 0;
    s = (DWORD *)(t->stack + t->stacksize - 16);
    *--s = (DWORD)task_main;
    s -= 11;                            /* d2-d7/a2-a6 */
    t->sp = (unsigned char *)s;
    k_logx("  stack", (DWORD)t->stack);
    t->events = 1;
    for (l = &tasks; *l; l = &(*l)->next)
        ;
    *l = t;
    ntask++;
    return t->hinst;
}

HINSTANCE WINAPI LoadModule(LPCSTR name, LPVOID parm)
{
    struct { WORD env; LPSTR cmd; LPWORD show; DWORD r; } *p = parm;
    char c[130];
    int n = 0;
    c[0] = 0;
    if (p && p != (void *)-1L && p->cmd) {
        for (n = 0; n < (BYTE)p->cmd[0] && n < 126 && p->cmd[n + 1] && p->cmd[n + 1] != '\r'; n++)
            c[n] = p->cmd[n + 1];
        c[n] = 0;
        while (c[0] == ' ')
            lstrcpy(c, c + 1);
    }
    return run_program(name, c, p && p != (void *)-1L && p->show ? p->show[1] : SW_SHOWNORMAL);
}
UINT WINAPI WinExec(LPCSTR cmd, UINT show)
{
    char n[260];
    int i = 0;
    HINSTANCE h;
    BYTE q = 0;
    while (*cmd == ' ')
        cmd++;
    if (*cmd == '"')
        q = 1, cmd++;
    while (*cmd && (q ? *cmd != '"' : *cmd != ' ') && i < 258)
        n[i++] = *cmd++;
    n[i] = 0;
    if (*cmd == '"')
        cmd++;
    while (*cmd == ' ')
        cmd++;
    h = run_program(n, cmd, show);
    if (h > 33)
        K_OLDYIELD();
    return h;
}

/* ---- SYSTEM, KEYBOARD, MOUSE ---- */
WORD WINAPI S_CREATESYSTEMTIMER(WORD rate, FARPROC p)
{
    int i;
    for (i = 0; i < 8; i++)
        if (!systimer[i].p) {
            systimer[i].p = (TICKPROC)p;
            systimer[i].rate = rate < 55 ? 55 : rate;
            systimer[i].due = sys->ticks() + systimer[i].rate;
            return i + 1;
        }
    return 0;
}
WORD WINAPI S_KILLSYSTEMTIMER(WORD n) { if (n && n <= 8) systimer[n - 1].p = 0; return 0; }
void WINAPI S_ENABLESYSTEMTIMERS(void) { timers_on = 1; }
void WINAPI S_DISABLESYSTEMTIMERS(void) { timers_on = 0; }
DWORD WINAPI S_GETSYSTEMMSECCOUNT(void) { return sys->ticks(); }
WORD WINAPI KB_INQUIRE(void *p) { bzero_(p, 4); return 4; }
void WINAPI KB_ENABLE(FARPROC f, BYTE *st) { kbd_on = 1; }
void WINAPI KB_DISABLE(void) { kbd_on = 0; }
/* n: Control Panel's delay (0..3) << 5 | rate (0..31); -1: can it? What
   USER gives at the start changes nothing unless WIN.INI has it */
int WINAPI KB_SETSPEED(int n)
{
    static BYTE started;
    if (n == -1)
        return 0;
    if (started || GetProfileInt("windows", "KeyboardSpeed", -1) != -1)
        sys->setting(ST_KEYS, 250L * (((n >> 5) & 3) + 1), 31000L / (62 + 28L * (n & 31)));
    started = 1;
    return 0;
}
/* the pointer's: speed 0, 1 with thresholds t1, 2 (WIN.INI's MouseSpeed...) */
void ms_setspeed(int t1, int speed)
{
    sys->setting(ST_MOUSE, speed ? 1 : 2, speed > 1 || (speed && t1 < 6));
}
int WINAPI KB_TOASCII(WORD vk, WORD scan, BYTE *st, DWORD *out, WORD flags)
{
    long c;
    if (scan & 0x8000)
        return 0;
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) { *out = '0' + vk - VK_NUMPAD0; return 1; }
    switch (vk) {
    case VK_BACK: *out = st[VK_CONTROL] & 0x80 ? 127 : 8; return 1;
    case VK_TAB: *out = 9; return 1;
    case VK_RETURN: *out = st[VK_CONTROL] & 0x80 ? 10 : 13; return 1;
    case VK_ESCAPE: *out = 27; return 1;
    case VK_SPACE: *out = ' '; return 1;
    }
    if ((st[VK_CONTROL] & 0x80) && !(st[VK_MENU] & 0x80)) {
        if (vk >= 'A' && vk <= 'Z') { *out = vk - 64; return 1; }
        return 0;
    }
    c = sys->tochar(scan & 0xFF, (st[VK_SHIFT] & 0x80 ? 1 : 0) | (st[VK_MENU] & 0x80 ? 4 : 0) |
                    (st[VK_CAPITAL] & 1 ? 8 : 0));
    if (c <= 0)
        return 0;
    *out = (WORD)c;
    return 1;
}
int WINAPI ToAscii(UINT vk, UINT scan, BYTE *st, DWORD *out, UINT f)
{
    DWORD c = 0;
    int n = KB_TOASCII(vk, scan, st, &c, f);
    if (n)
        *(WORD *)out = (WORD)c;
    return n;
}
/* Amiga text is Latin-1, Windows' ANSI set: "OEM" is the same here */
int WINAPI AnsiToOem(const char FAR *s, char FAR *d) { while ((*d++ = *s++) != 0) ; return -1; }
int WINAPI OemToAnsi(const char FAR *s, char FAR *d) { return AnsiToOem(s, d); }
void WINAPI AnsiToOemBuff(LPCSTR s, LPSTR d, UINT n) { bcopy_(s, d, n ? n : 65536L); }
void WINAPI OemToAnsiBuff(LPCSTR s, LPSTR d, UINT n) { bcopy_(s, d, n ? n : 65536L); }
void WINAPI KB_ANSITOOEMBUFF(LPCSTR s, LPSTR d, UINT n) { AnsiToOemBuff(s, d, n); }
void WINAPI KB_OEMTOANSIBUFF(LPCSTR s, LPSTR d, UINT n) { AnsiToOemBuff(s, d, n); }
UINT WINAPI VkKeyScan(UINT c)
{
    c &= 0xFF;
    if (c >= 'a' && c <= 'z') return c - 32;
    if (c >= 'A' && c <= 'Z') return c | 0x100;
    if ((c >= '0' && c <= '9') || c == ' ' || c == 13 || c == 9 || c == 27 || c == 8) return c;
    return (UINT)-1;
}
UINT WINAPI MapVirtualKey(UINT k, UINT t) { return t == 2 ? k : 0; }
int WINAPI GetKeyboardType(int t) { return t == 0 ? 4 : t == 2 ? 12 : 0; }
int WINAPI GetKBCodePage(void) { return 437; }
DWORD WINAPI OemKeyScan(UINT c) { return VkKeyScan(c); }
int WINAPI GetKeyNameText(LONG lp, LPSTR b, int n) { if (n) *b = 0; return 0; }
WORD WINAPI MS_INQUIRE(void *p) { BYTE *b = p; bzero_(b, 14); b[0] = 1; b[3] = 2; return 14; }
void WINAPI MS_ENABLE(FARPROC f) { mouse_on = 1; }
void WINAPI MS_DISABLE(void) { mouse_on = 0; }
extern BOOL snd_beep(UINT);
void WINAPI SND_DOBEEP(UINT t) { if (!snd_beep(t)) sys->beep(); }

/* ---- paths and files ---- */
static char *cwd_(void) { return cur->cwd; }
#define MAXP 258                       /* letters in a path */
/* p as "X:\DIR\FILE", the letters as given, "." and ".." taken out */
void full_path(LPCSTR p, LPSTR out)
{
    char b[400];
    int i = 0, o;
    if (p[0] && p[1] == ':') {
        b[0] = UP(p[0]), b[1] = ':', i = 2;
        p += 2;
        if (*p != '\\' && *p != '/') {
            LPCSTR c = drive_cwd(b[0]);
            while (*c)
                b[i++] = *c++;
            if (b[i - 1] != '\\')
                b[i++] = '\\';
        }
    } else {
        LPCSTR c = cwd_();
        b[0] = c[0], b[1] = ':', i = 2;
        if (*p != '\\' && *p != '/') {
            for (c += 2; *c; )
                b[i++] = *c++;
            if (b[i - 1] != '\\')
                b[i++] = '\\';
        }
    }
    while (*p && i < 398) {
        b[i++] = *p == '/' ? '\\' : *p;
        p++;
    }
    b[i] = 0;
    /* components */
    out[0] = b[0], out[1] = ':', out[2] = '\\', o = 3;
    for (i = 2; b[i];) {
        int n = 0;
        while (b[i] == '\\')
            i++;
        while (b[i + n] && b[i + n] != '\\')
            n++;
        if (!n)
            break;
        if (n == 1 && b[i] == '.')
            ;
        else if (n == 2 && b[i] == '.' && b[i + 1] == '.') {
            if (o > 3)
                for (o--; o > 3 && out[o - 1] != '\\'; o--)
                    ;
        } else {
            if (o > 3 && out[o - 1] != '\\')
                out[o++] = '\\';
            if (o + n > MAXP) {        /* no file, rather than another one */
                out[o++] = ':';
                break;
            }
            while (n--)
                out[o++] = b[i++];
            if (o < MAXP && b[i])
                out[o++] = '\\';
            continue;
        }
        i += n;
    }
    if (o > 3 && out[o - 1] == '\\')
        o--;
    out[o] = 0;
}

#include "dosname.h"
/* p's full path with the names as the disk has them; if that is longer
   than size (its end included), with DOS's. FALSE: neither fits */
BOOL long_path(LPCSTR p, LPSTR out, int size)
{
    char f[260], o[600], c[260];
    SYSFIND s;
    int pass, i, k, n, at;
    if (size > MAXP + 2)
        size = MAXP + 2;
    full_path(p, f);
    for (pass = 0; pass < 2; pass++) {
        lstrcpyn(o, f, 4);
        for (i = k = 3; f[i];) {
            for (n = 0; f[i] && f[i] != '\\'; )
                c[n++] = f[i++];
            c[n] = 0;
            if (f[i])
                i++;
            if (k > 3)
                o[k++] = '\\';
            at = k;
            if (pass) {
                dosname(c, o + k);
            } else {
                lstrcpy(o + k, c);
                if (sys->stat(o, &s) && s.real[0] != '.') {
                    LPCSTR q = s.real;
                    while (*q && *q != '\\' && *q != '"' && *q != ':')
                        q++;
                    if (!*q)
                        lstrcpy(o + k, s.real);
                }
            }
            k += lstrlen(o + at);
            if (k > 330)
                break;
        }
        if (k < size) {
            lstrcpy(out, o);
            return TRUE;
        }
    }
    lstrcpyn(out, f, size);
    return FALSE;
}

#define NFILE 40
static struct { long h; HTASK owner; } ftab[NFILE];
static int doserr;
int dos_lasterr(void) { return doserr; }
static int f_new(long h)
{
    int i;
    if (h < 0)
        return -1;
    for (i = 5; i < NFILE; i++)
        if (!ftab[i].owner) {
            ftab[i].owner = cur->h;
            ftab[i].h = h;
            return i;
        }
    sys->close(h);
    return -1;
}
#define FH(f) ((f) >= 5 && (f) < NFILE && ftab[f].owner)
void k_files_close(HTASK t)
{
    int i;
    for (i = 5; i < NFILE; i++)
        if (ftab[i].owner == t) {
            sys->close(ftab[i].h);
            ftab[i].owner = 0;
        }
}
HFILE WINAPI _lopen(LPCSTR p, int mode)
{
    char b[260];
    long h;
    full_path(p, b);
    h = sys->open(b, (mode & 3) == 0 ? 0 : 2);
    doserr = h < 0 ? 2 : 0;
    return f_new(h);
}
HFILE WINAPI _lcreat(LPCSTR p, int attr)
{
    char b[260];
    long h;
    full_path(p, b);
    res_close();
    h = sys->open(b, 3);
    doserr = h < 0 ? 5 : 0;
    return f_new(h);
}
HFILE WINAPI _lclose(HFILE f)
{
    if (!FH(f))
        return -1;
    sys->close(ftab[f].h);
    ftab[f].owner = 0;
    return 0;
}
long WINAPI _hread(HFILE f, void _huge *b, long n) { return FH(f) ? sys->read(ftab[f].h, b, n) : -1; }
long WINAPI _hwrite(HFILE f, const void _huge *b, long n) { return FH(f) ? sys->write(ftab[f].h, b, n) : -1; }
UINT WINAPI _lread(HFILE f, void _huge *b, UINT n) { return (UINT)_hread(f, b, n); }
UINT WINAPI _lwrite(HFILE f, const void _huge *b, UINT n)
{
    if (!n)                             /* DOS cuts the file here */
        return 0;
    return (UINT)_hwrite(f, b, n);
}
LONG WINAPI _llseek(HFILE f, LONG o, int how) { return FH(f) ? sys->seek(ftab[f].h, o, how) : -1; }

HFILE WINAPI OpenFile(LPCSTR name, OFSTRUCT FAR *o, UINT mode)
{
    char p[260];
    long h;
    HFILE f;
    bzero_(o, 8);
    o->cBytes = 255;
    if (mode & OF_REOPEN)
        lstrcpy(p, o->szPathName);
    else if (mode & (OF_CREATE | OF_PARSE))
        full_path(name, p);
    else if (!find_file(name, 0, p)) {
        full_path(name, p);
        lstrcpyn(o->szPathName, p, sizeof o->szPathName);
        o->nErrCode = doserr = 2;
        return -1;
    }
    lstrcpyn(o->szPathName, p, sizeof o->szPathName);
    o->fFixedDisk = 1;
    if (mode & OF_PARSE)
        return 0;
    if (mode & OF_DELETE)
        return res_close(), sys->unlink(p) ? -1 : 1;
    h = sys->open(p, mode & OF_CREATE ? 3 : (mode & 3) == 0 ? 0 : 2);
    if (h < 0) {
        o->nErrCode = doserr = mode & OF_CREATE ? 5 : 2;
        return -1;
    }
    f = f_new(h);
    if (mode & OF_EXIST) {
        _lclose(f);
        return 1;
    }
    return f;
}
UINT WINAPI GetWindowsDirectory(LPSTR b, UINT n) { if (n) lstrcpyn(b, windir, n); return lstrlen(windir); }
UINT WINAPI GetSystemDirectory(LPSTR b, UINT n) { if (n) lstrcpyn(b, sysdir, n); return lstrlen(sysdir); }
UINT WINAPI GetDriveType(int d) { return (UINT)sys->drivetype(d); }
BYTE WINAPI GetTempDrive(char c) { return 'C'; }
int WINAPI GetTempFileName(BYTE d, LPCSTR pre, UINT u, LPSTR out)
{
    int i, k;
    WORD v = u ? u : (WORD)sys->ticks() | 1;
    for (;;) {
        long h;
        /* the drive asked for (what is written is renamed there) */
        if (d & 0x80)
            out[0] = UP(d & 0x7F), lstrcpy(out + 1, ":\\~"), k = 4;
        else
            lstrcpy(out, "C:\\TEMP\\~"), k = 9;
        for (i = 0; i < 3 && pre && pre[i]; i++)
            out[k++] = pre[i];
        for (i = 12; i >= 0; i -= 4)
            out[k++] = "0123456789ABCDEF"[(v >> i) & 15];
        lstrcpy(out + k, ".TMP");
        if (u)
            return v;
        h = sys->open(out, 0);
        if (h < 0) {
            h = sys->open(out, 3);
            if (h >= 0)
                sys->close(h);
            return v;
        }
        sys->close(h);
        v++;
    }
}

/* ---- what the programs asked DOS for (dosapi.h) ---- */
static char dcwd[26][128];
LPCSTR drive_cwd(char d)
{
    if (d == cur->cwd[0])
        return cur->cwd + 2;
    return dcwd[(d - 'A') % 26][0] ? dcwd[(d - 'A') % 26] : "\\";
}
WORD dos_getdrive(void) { return cur->cwd[0] - 'A'; }
void dos_setdrive(WORD d)
{
    if (d >= 26 || !sys->drivetype(d) || d == cur->cwd[0] - 'A')
        return;
    lstrcpyn(dcwd[cur->cwd[0] - 'A'], cur->cwd + 2, 126);
    lstrcpy(cur->cwd + 2, dcwd[d][0] ? dcwd[d] : "\\");
    cur->cwd[0] = 'A' + d;
}
WORD dos_chdir(LPCSTR p)
{
    char b[260];
    full_path(p, b);
    if (!sys->isdir(b)) {
        doserr = 3;
        return 3;
    }
    /* (room left for a file's name after it) */
    if (!long_path(b, b, 92) && !long_path(b, b, 126)) {
        doserr = 3;                     /* (a program has that much for it) */
        return 3;
    }
    if (b[0] == cur->cwd[0])
        lstrcpy(cur->cwd, b);
    else
        lstrcpyn(dcwd[b[0] - 'A'], b + 2, 126);
    return 0;
}
/* the directory without drive and leading backslash; drive 0 the current */
WORD dos_getcwd(WORD drive, LPSTR b)
{
    lstrcpy(b, drive_cwd(drive ? 'A' + drive - 1 : cur->cwd[0]) + 1);
    return 0;
}
static DOSFIND *dta;
void *dos_getdta(void) { return dta; }
void dos_setdta(void *p) { dta = p; }
static BOOL wild(LPCSTR p, LPCSTR s)
{
    for (; *p; p++, s++) {
        if (*p == '*') {
            while (p[1] == '*')
                p++;
            if (!p[1])
                return TRUE;
            if (p[1] == '.' && (!p[2] || (p[2] == '*' && !p[3]))) {
                /* "*." only names without an extension, "*.*" all */
                if (p[2])
                    return TRUE;
                for (; *s; s++)
                    if (*s == '.')
                        return FALSE;
                return TRUE;
            }
            for (; *s; s++)
                if (wild(p + 1, s))
                    return TRUE;
            return FALSE;
        }
        if (!*s || (*p != '?' && UP(*p) != UP(*s)))
            return FALSE;
    }
    return !*s;
}
#define DI(d) ((struct { long h; WORD attr; char spec[13]; } *)(d)->reserved)
typedef struct { long h; WORD attr; char spec[14]; } FSTATE;
static WORD give(FSTATE *s, SYSFIND *f)
{
    int i;
    do {
        if (wild(s->spec, f->name) && !((WORD)f->attr & 0x16 & ~s->attr)) {
            dta->attr = (BYTE)f->attr;
            dta->time = (WORD)f->time;
            dta->date = (WORD)f->date;
            dta->size = f->size;
            for (i = 0; i < 12 && f->name[i]; i++)
                dta->name[i] = UP(f->name[i]);
            dta->name[i] = 0;
            return 0;
        }
    } while (sys->findnext(s->h, f));
    s->h = 0;
    doserr = 18;
    return 18;
}
WORD dos_findfirst(LPCSTR spec, WORD attr)
{
    char p[260], *b;
    SYSFIND f;
    FSTATE *s = (FSTATE *)dta->reserved;
    full_path(spec, p);
    b = (char *)base(p);
    lstrcpyn(s->spec, b, 14);
    if (b > p + 3)
        b[-1] = 0;
    else
        *b = 0;
    s->attr = attr;
    if (attr == 8) {                    /* the volume's label */
        s->h = 0;
        if (dos_label(p[0] - 'A', dta->name) || !dta->name[0]) {
            doserr = 18;
            return 18;
        }
        dta->attr = 8;
        return 0;
    }
    s->h = sys->findfirst(p, &f);
    if (!s->h) {
        doserr = 18;
        return 18;
    }
    return give(s, &f);
}
WORD dos_findnext(void)
{
    SYSFIND f;
    FSTATE *s = (FSTATE *)dta->reserved;
    if (!s->h || !sys->findnext(s->h, &f)) {
        s->h = 0;
        doserr = 18;
        return 18;
    }
    return give(s, &f);
}
/* one entry by its full name: attributes, 0xFFFF none */
WORD k_getattr(LPCSTR name, SYSFIND *f)
{
    char p[260];
    full_path(name, p);
    if (!p[3]) {
        bzero_(f, sizeof *f);
        return 0x10;
    }
    if (sys->stat(p, f))
        return (WORD)f->attr;
    doserr = 2;
    return 0xFFFF;
}
WORD dos_unlink(LPCSTR n) { char p[260]; res_close(); full_path(n, p); return doserr = (int)sys->unlink(p); }
WORD dos_rename(LPCSTR a, LPCSTR b) { char p[260], q[260]; res_close(); full_path(a, p); full_path(b, q); return doserr = (int)sys->rename(p, q); }
WORD dos_mkdir(LPCSTR n) { char p[260]; full_path(n, p); return doserr = (int)sys->mkdir(p); }
WORD dos_rmdir(LPCSTR n) { char p[260]; full_path(n, p); return doserr = (int)sys->rmdir(p); }
void dos_now(long t[7]) { sys->gettime(t); }
WORD dos_hm(void) { long t[7]; sys->gettime(t); return (WORD)((t[3] << 8) | t[4]); }
WORD dos_sec(void) { long t[7]; sys->gettime(t); return (WORD)(t[5] << 8); }
WORD dos_year(void) { long t[7]; sys->gettime(t); return (WORD)t[0]; }
WORD dos_md(void) { long t[7]; sys->gettime(t); return (WORD)((t[1] << 8) | t[2]); }
BYTE dos_wday(void) { long t[7]; sys->gettime(t); return (BYTE)t[6]; }

/* ---- profile files: a file is kept whole while it is the last used ---- */
static char ini_path[260];
static HGLOBAL ini_h;
static DWORD ini_len;
static WORD ini_dirty;

static void ini_flush(void)
{
    long h;
    if (!ini_h || !ini_dirty)
        return;
    h = sys->open(ini_path, 3);
    if (h >= 0) {
        sys->write(h, g_ent(ini_h)->p, ini_len);
        sys->close(h);
    }
    ini_dirty = 0;
}
static char *ini_load(LPCSTR file)
{
    char p[260];
    LPCSTR c;
    long h, n;
    if (!file) {
        ini_flush();
        ini_path[0] = 0;
        return 0;
    }
    for (c = file; *c && *c != '\\' && *c != ':'; c++)
        ;
    if (*c)
        full_path(file, p);
    else
        lstrcpy(p, windir), lstrcat(p, "\\"), lstrcat(p, file);
    for (n = 0; p[n]; n++)
        p[n] = UP(p[n]);
    if (ini_h && !lstrcmp_exact(p, ini_path))
        return (char *)g_ent(ini_h)->p;
    ini_flush();
    if (ini_h)
        GlobalFree(ini_h);
    lstrcpy(ini_path, p);
    n = 0;
    h = sys->open(p, 0);
    if (h >= 0) {
        n = sys->seek(h, 0, 2);
        sys->seek(h, 0, 0);
    }
    ini_h = perm(n + 2);
    if (h >= 0) {
        n = sys->read(h, g_ent(ini_h)->p, n);
        sys->close(h);
        if (n < 0)
            n = 0;
    }
    ini_len = n;
    g_ent(ini_h)->p[n] = 0;
    return (char *)g_ent(ini_h)->p;
}
int lstrcmp_exact(LPCSTR a, LPCSTR b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a != *b;
}
static char *next_line(char *p) { while (*p && *p != '\n') p++; return *p ? p + 1 : p; }
static BOOL blank(char c) { return c == ' ' || c == '\t'; }
/* the first line after [sec], NULL */
static char *ini_section(char *p, LPCSTR sec)
{
    for (; *p; p = next_line(p)) {
        LPCSTR s = sec;
        char *q = p;
        while (blank(*q)) q++;
        if (*q++ != '[')
            continue;
        while (*s && UP(*q) == UP(*s))
            q++, s++;
        if (!*s && *q == ']')
            return next_line(p);
    }
    return 0;
}
static char *ini_key(char *p, LPCSTR key)       /* the line of a key in this section */
{
    for (; *p; p = next_line(p)) {
        LPCSTR k = key;
        char *q = p;
        while (blank(*q)) q++;
        if (*q == '[')
            return 0;
        while (*k && UP(*q) == UP(*k))
            q++, k++;
        while (blank(*q)) q++;
        if (!*k && *q == '=')
            return p;
    }
    return 0;
}
static int ini_value(char *p, LPSTR b, int n)
{
    char *e;
    int i = 0;
    while (*p != '=')
        p++;
    for (p++; blank(*p); p++)
        ;
    for (e = p; *e && *e != '\n' && *e != '\r'; e++)
        ;
    while (e > p && blank(e[-1]))
        e--;
    if (e - p >= 2 && (*p == '"' || *p == '\'') && e[-1] == *p)
        p++, e--;
    while (p < e && i < n - 1)
        b[i++] = *p++;
    b[i] = 0;
    return i;
}
int WINAPI GetPrivateProfileString(LPCSTR sec, LPCSTR key, LPCSTR def, LPSTR b, int n, LPCSTR file)
{
    char *p;
    int i = 0;
    if (!b || n <= 0)
        return 0;
    p = ini_load(file);
    b[0] = 0;
    if (p && sec && (p = ini_section(p, sec)) != 0) {
        if (!key) {                     /* the names, a 0 after each, a 0 at the end */
            for (; *p; p = next_line(p)) {
                char *q = p, *e;
                while (blank(*q)) q++;
                if (*q == '[')
                    break;
                if (*q == ';')
                    continue;
                for (e = q; *e && *e != '=' && *e != '\n'; e++)
                    ;
                if (*e != '=')
                    continue;
                while (e > q && blank(e[-1])) e--;
                if (i + (e - q) + 2 > n)
                    break;
                while (q < e)
                    b[i++] = *q++;
                b[i++] = 0;
            }
            b[i] = 0;
            return i;
        }
        p = ini_key(p, key);
        if (p)
            return ini_value(p, b, n);
    }
    if (!def)
        def = "";
    lstrcpyn(b, def, n);
    for (i = lstrlen(b); i && b[i - 1] == ' '; )
        b[--i] = 0;
    return i;
}
int WINAPI GetProfileString(LPCSTR s, LPCSTR k, LPCSTR d, LPSTR b, int n) { return GetPrivateProfileString(s, k, d, b, n, "WIN.INI"); }
UINT WINAPI GetPrivateProfileInt(LPCSTR sec, LPCSTR key, int def, LPCSTR file)
{
    char b[20], *p = b;
    int v = 0;
    BOOL neg = FALSE;
    if (!GetPrivateProfileString(sec, key, "", b, sizeof b, file))
        return def;
    if (*p == '-')
        neg = TRUE, p++;
    while (*p >= '0' && *p <= '9')
        v = v * 10 + *p++ - '0';
    return neg ? -v : v;
}
UINT WINAPI GetProfileInt(LPCSTR s, LPCSTR k, int d) { return GetPrivateProfileInt(s, k, d, "WIN.INI"); }

/* old bytes at p replaced by s */
static BOOL ini_splice(char *p, DWORD old, LPCSTR s, DWORD n)
{
    DWORD at = p - (char *)g_ent(ini_h)->p;
    BYTE *b;
    if (n > old && !GlobalReAlloc(ini_h, ini_len + n - old + 2, 0))
        return FALSE;
    b = g_ent(ini_h)->p;
    bcopy_(b + at + old, b + at + n, ini_len - at - old + 1);
    bcopy_(s, b + at, n);
    ini_len += n - old;
    ini_dirty = 1;
    return TRUE;
}
BOOL WINAPI WritePrivateProfileString(LPCSTR sec, LPCSTR key, LPCSTR val, LPCSTR file)
{
    char *p, *s, *k, *e;
    HGLOBAL g;
    BOOL r = TRUE;
    p = ini_load(sec || key || val ? file : 0);
    if (!p || !sec)
        return TRUE;
    s = ini_section(p, sec);
    if (!key) {                         /* the whole section goes */
        if (s) {
            char *st = s;
            while (st > p && (st == s || st[-1] != '\n'))
                st--;
            for (e = s; *e && *e != '['; e = next_line(e))
                ;
            ini_splice(st, e - st, "", 0);
        }
        ini_flush();
        return TRUE;
    }
    k = s ? ini_key(s, key) : 0;
    if (!val) {
        if (k)
            ini_splice(k, next_line(k) - k, "", 0);
        ini_flush();
        return TRUE;
    }
    g = GlobalAlloc(0, (DWORD)lstrlen(sec) + lstrlen(key) + lstrlen(val) + 16);
    e = GlobalLock(g);
    e[0] = 0;
    if (!s) {
        if (ini_len)
            lstrcat(e, "\r\n");
        lstrcat(e, "["), lstrcat(e, sec), lstrcat(e, "]\r\n");
    }
    lstrcat(e, key), lstrcat(e, "="), lstrcat(e, val), lstrcat(e, "\r\n");
    p = (char *)g_ent(ini_h)->p;
    if (k)
        r = ini_splice(k, next_line(k) - k, e, lstrlen(e));
    else if (s) {
        /* after the section's last line that is not empty */
        char *q, *last = s;
        for (q = s; *q && *q != '['; q = next_line(q))
            if (*q != '\r' && *q != '\n')
                last = next_line(q);
        r = ini_splice(last, 0, e, lstrlen(e));
    } else
        r = ini_splice(p + ini_len, 0, e, lstrlen(e));
    GlobalFree(g);
    ini_flush();
    return r;
}
BOOL WINAPI WriteProfileString(LPCSTR s, LPCSTR k, LPCSTR v) { return WritePrivateProfileString(s, k, v, "WIN.INI"); }

/* ---- the boot ---- */
extern int gdi_init(WORD);
extern int user_init(HINSTANCE);
extern void WINAPI FinalUserInit(void);
extern int WINAPI U_INITAPP(HINSTANCE);
extern void gdi_setds(WORD, HINSTANCE), user_setds(WORD, HINSTANCE);
extern void shell_setds(WORD, HINSTANCE), commdlg_setds(WORD, HINSTANCE);
extern int shell_init(WORD), cd_libmain(HINSTANCE);

void kernel_main(struct sysif *s, const char *shell)
{
    char sh[80];
    HINSTANCE h;
    sys = s;
    cur = &boot;
    lstrcpy(boot.cwd, "C:\\WINDOWS");
    mem_init();
    boot.h = perm(16);
    mod_init();
    gdi_ds = g_alloc64(0xFFF0L), user_ds = g_alloc64(0xFFF0L);
    shell_ds = GlobalAlloc(GMEM_ZEROINIT, 0x8000L), commdlg_ds = GlobalAlloc(GMEM_ZEROINIT, 0x8000L);
    if (!user_ds || !commdlg_ds)
        k_fatal("not enough memory");
    lh_init(gdi_ds, 0, 0xFFFF), lh_init(user_ds, 0, 0xFFFF);
    lh_init(shell_ds, 0, 0xFFFF), lh_init(commdlg_ds, 0, 0xFFFF);
    gdi_setds(gdi_ds, lib_inst("GDI")), user_setds(user_ds, lib_inst("USER"));
    shell_setds(shell_ds, lib_inst("SHELL")), commdlg_setds(commdlg_ds, lib_inst("COMMDLG"));
    k_log("GDI\n");
    if (!gdi_init(lib_inst("GDI")))
        k_fatal("GDI");
    k_log("USER\n");
    if (!user_init(lib_inst("USER")))
        k_fatal("USER");
    shell_init(lib_inst("SHELL"));
    cd_libmain(lib_inst("COMMDLG"));
    snd_boot();
    if (shell)
        lstrcpyn(sh, shell, sizeof sh);
    else
        GetPrivateProfileString("boot", "shell", "PROGMAN.EXE", sh, sizeof sh, "SYSTEM.INI");
    h = WinExec_first(sh);
    if (h < 32) {
        k_logx("the shell did not load: ", h);
        k_fatal(sh);
    }
    FinalUserInit();
    for (;;)
        reschedule();
}
HINSTANCE WinExec_first(LPSTR s)
{
    int i;
    for (i = 0; s[i] && s[i] != ' '; i++)
        ;
    if (s[i])
        s[i++] = 0;
    return run_program(s, s + i, SW_SHOWNORMAL);
}

WORD WINAPI K___GP(void) { return 0; }
DWORD WINAPI GlobalDosAlloc(DWORD n) { return 0; }      /* no DOS memory */
UINT WINAPI GlobalDosFree(UINT h) { return 0; }
BOOL WINAPI FileCdr(FARPROC p) { return TRUE; }
