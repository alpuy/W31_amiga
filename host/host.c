/* host.c - struct sysif on Linux/m68k system calls, for tests under
   qemu-m68k. Run in a directory with c/, d/, ... as drives and `script`:
     w N        wait N ms          m X Y    move the mouse
     d / u      left down / up     D / U    right
     k VK       key down and up    K VK / R VK  down, up
     t TEXT     type               s FILE   write the screen as a PPM
     q          end */
#include "../kernel/sysif.h"
static long sc(long n, long a, long b, long c, long d, long e)
{
    register long d0 __asm__("d0") = n;
    register long d1 __asm__("d1") = a;
    register long d2 __asm__("d2") = b;
    register long d3 __asm__("d3") = c;
    register long d4 __asm__("d4") = d;
    register long d5 __asm__("d5") = e;
    __asm__ volatile("trap #0" : "+d"(d0) : "d"(d1), "d"(d2), "d"(d3), "d"(d4), "d"(d5) : "memory");
    return d0;
}
static unsigned char *planes;
static unsigned char pal[48];
static unsigned long skipped, base;
static long slen(const char *s) { long n = 0; while (s[n]) n++; return n; }
static void h_log(const char *s) { sc(4, 2, (long)s, slen(s), 0, 0); }
static unsigned long now(void)
{
    long tv[2];
    unsigned long t;
    sc(78, (long)tv, 0, 0, 0, 0);
    t = (unsigned long)tv[0] * 1000 + (unsigned long)tv[1] / 1000;
    if (!base)
        base = t - 1000;
    return t - base;
}
static unsigned long h_ticks(void) { return now() + skipped; }
static void *h_pool(unsigned long *size)
{
    long a[6];
    *size = 7000000L;
    a[0] = 0x20000000L, a[1] = 7000000L, a[2] = 7, a[3] = 0x32, a[4] = -1, a[5] = 0;
    return (void *)sc(90, (long)a, 0, 0, 0, 0);
}
static long hroom = 3500000L;           /* as an Amiga with 8 MB */
static void *h_alloc(unsigned long n)
{
    long a[6], r;
    a[0] = 0, a[1] = n + 16, a[2] = 3, a[3] = 0x22, a[4] = -1, a[5] = 0;
    if ((long)n > hroom)
        return 0;
    r = sc(90, (long)a, 0, 0, 0, 0);
    if (r < 0 && r > -4096)
        return 0;
    hroom -= n;
    *(unsigned long *)r = n;
    return (char *)r + 16;
}
static void h_free(void *p, unsigned long n)
{
    n = *(unsigned long *)((char *)p - 16);
    hroom += n;
    sc(91, (long)p - 16, n + 16, 0, 0, 0);
}
static char script[20000];
static long sp_, sready;
static unsigned long due;
static long mx = 320, my = 240;
static SYSEVENT q[64];
static int qh, qt;
static void put(long t, long a, long b, long c)
{
    q[qt].type = t, q[qt].a = a, q[qt].b = b, q[qt].c = c;
    qt = (qt + 1) & 63;
}
static long num(void)
{
    long v = 0, neg = 0;
    while (script[sp_] == ' ') sp_++;
    if (script[sp_] == '-') neg = 1, sp_++;
    while (script[sp_] >= '0' && script[sp_] <= '9') v = v * 10 + script[sp_++] - '0';
    return neg ? -v : v;
}
static unsigned char row[640 * 3];
static long lines = 480;
static void shot(const char *name)
{
    long f = sc(5, (long)name, 0x241, 0644, 0, 0), y, x;
    sc(4, f, (long)"P6\n640 480\n255\n", 15, 0, 0);
    for (y = 0; y < 480; y++) {
        long ly = lines < 480 ? y * lines / 480 : y;
        for (x = 0; x < 640; x++) {
            long p, v = 0;
            for (p = 0; p < 4; p++)
                if (planes[(ly * 4 + p) * 80 + (x >> 3)] & (0x80 >> (x & 7)))
                    v |= 1 << p;
            row[x * 3] = pal[v * 3], row[x * 3 + 1] = pal[v * 3 + 1], row[x * 3 + 2] = pal[v * 3 + 2];
        }
        sc(4, f, (long)row, 1920, 0, 0);
    }
    sc(6, f, 0, 0, 0, 0);
}
static void vk(long v, long up)
{
    long ext = v >= 0x21 && v <= 0x2E ? 2 : 0;
    put(SE_KEY, v, v & 127, (up ? 1 : 0) | ext);
}
static void step(void)
{
    char c;
    if (!sready) {
        long f = sc(5, (long)"script", 0, 0, 0, 0);
        if (f >= 0) sc(3, f, (long)script, sizeof script - 1, 0, 0);
        sready = 1;
        due = h_ticks();
    }
    while (qh == qt && (long)(h_ticks() - due) >= 0) {
        c = script[sp_];
        if (!c) { sc(1, 0, 0, 0, 0, 0); }
        sp_++;
        switch (c) {
        case 'w': due = h_ticks() + num(); break;
        case 'm': mx = num(), my = num(); put(SE_MOUSE, mx, my, 0); break;
        case 'd': put(SE_MOUSE, mx, my, 2); break;
        case 'u': put(SE_MOUSE, mx, my, 4); break;
        case 'D': put(SE_MOUSE, mx, my, 8); break;
        case 'U': put(SE_MOUSE, mx, my, 16); break;
        case 'K': vk(num(), 0); break;
        case 'R': vk(num(), 1); break;
        case 'k': { long v = num(); vk(v, 0); vk(v, 1); break; }
        case 't':
            sp_++;
            while (script[sp_] && script[sp_] != '\n') {
                char ch = script[sp_++];
                int sh = ch >= 'A' && ch <= 'Z';
                long v = ch >= 'a' && ch <= 'z' ? ch - 32 : ch;
                if (ch == '.') v = 190;
                if (ch == '\\') v = 220;
                if (ch == ':') v = 186, sh = 1;
                if (ch == '+') v = 0x6B;
                if (ch == '*') v = 0x6A;
                if (ch == '-') v = 0x6D;
                if (ch == '/') v = 0x6F;
                if (sh) vk(16, 0);
                put(SE_KEY, v, ch, 0), put(SE_KEY, v, ch, 1);
                if (sh) vk(16, 1);
            }
            break;
        case 's': {
            char n[80];
            int i = 0;
            while (script[sp_] == ' ') sp_++;
            while (script[sp_] > ' ' && i < 79) n[i++] = script[sp_++];
            n[i] = 0;
            shot(n);
            break;
        }
        case 'q': sc(1, 0, 0, 0, 0, 0);
        case '#': while (script[sp_] && script[sp_] != '\n') sp_++; break;
        }
    }
}
static void h_wait(long ms)
{
    step();
    if (qh == qt) skipped += ms;
}
static long hs_on, h_sound(long op, const SYSSOUND *s, long a);
static long h_input(SYSEVENT *e)
{
    step();
    if (hs_on && !h_sound(SO_BUSY, 0, 0)) { hs_on = 0, e->type = SE_SOUND, h_log("(sound over)\n"); return 1; }
    if (qh == qt) return 0;
    *e = q[qh];
    qh = (qh + 1) & 63;
    return 1;
}
static long h_tochar(long s, long sh)
{
    if (s >= 'a' && s <= 'z' && (sh & 1)) return s - 32;
    return s >= 32 ? s : 0;
}
static unsigned char scrmem_[480 * 320L + 16], chipmem[32768];
#define scrmem (scrmem_ + 8)
/* the blitter, as the Hardware Reference Manual describes it: to test
   display/ablit.c. A write outside the screen ends the run. */
static void h_blit(const SYSBLIT *q, long n)
{
    for (; n-- > 0; q++) {
        unsigned char *a = q->a, *b = q->b, *c = q->c, *d = q->d, *pend = 0;
        long y, x, k, desc = q->con1 & 2, st = desc ? -2 : 2, sg = desc ? -1 : 1;
        unsigned long pa = 0, pb = 0, va, vb, A, B, C, D, pv = 0;
        int as = q->con0 >> 12, bs = q->con1 >> 12;
        for (y = 0; y < q->h; y++) {
            for (x = 0; x < q->w; x++) {
                if (q->con0 & 0x800) va = *(unsigned short *)a, a += st; else va = q->adat;
                if (q->con0 & 0x400) vb = *(unsigned short *)b, b += st; else vb = q->bdat;
                if (q->con0 & 0x200) C = *(unsigned short *)c, c += st; else C = q->cdat;
                if (x == 0) va &= q->afwm;
                if (x == q->w - 1) va &= q->alwm;
                if (desc) A = ((va << 16 | pa) << as) >> 16, B = ((vb << 16 | pb) << bs) >> 16;
                else A = (pa << 16 | va) >> as, B = (pb << 16 | vb) >> bs;
                if (!(q->con0 & 0x400)) B = vb;
                A &= 0xFFFF, B &= 0xFFFF, pa = va, pb = vb;
                for (D = 0, k = 0; k < 8; k++)
                    if (q->con0 >> k & 1)
                        D |= (k & 4 ? A : ~A) & (k & 2 ? B : ~B) & (k & 1 ? C : ~C);
                if (pend) *(unsigned short *)pend = pv;         /* one word late */
                pend = d, pv = D & 0xFFFF, d += st;
                if (pend < scrmem || pend >= scrmem + 480 * 320L) {
                    h_log("BLIT OUTSIDE\n");
                    sc(1, 9, 0, 0, 0, 0);
                }
            }
            a += sg * q->amod, b += sg * q->bmod, c += sg * q->cmod, d += sg * q->dmod;
        }
        if (pend) *(unsigned short *)pend = pv;
    }
}
static void h_blit_wait(void) {}
static long h_screen(SYSSCREEN *s)
{
    planes = scrmem;
    s->planes = planes, s->width = 640, s->height = lines = sc(33, (long)"low", 0, 0, 0, 0) ? 480 : sc(33, (long)"low2", 0, 0, 0, 0) ? 240 : 232, s->rowbytes = 80;
    s->chip = chipmem, s->chipsize = sizeof chipmem;
    return 1;
}
static void h_palette(const unsigned char *p, long n) { long i; for (i = 0; i < n * 3; i++) pal[i] = p[i]; }
static void h_cursor(const unsigned char *a, const unsigned char *x, long hx, long hy) {}
static void h_movecursor(long x, long y) {}
static void h_beep(void) { h_log("(beep)\n"); }
#include "dosname.h"
static char pb[2][400];
static int same(const char *a, const char *b)
{
    while (*a && dn_up(*a) == dn_up(*b)) a++, b++;
    return !*a && !*b;
}
/* each name as it is there: by itself, in any case, or by its DOS name */
static const char *path(const char *p, int k)
{
    static unsigned char d[2048];
    char *o = pb[k], c[256], m[16];
    long i = 1, n, f, r, at, hit;
    o[0] = *p | 32;
    p += 2;
    for (;;) {
        while (*p == '\\' || *p == '/') p++;
        for (n = 0; *p && *p != '\\' && *p != '/' && n < 255; ) c[n++] = *p++;
        c[n] = 0;
        o[i] = 0;
        if (!n) return o;
        f = sc(5, (long)o, 0, 0, 0, 0);
        for (hit = 0; f >= 0 && !hit && (r = sc(220, f, (long)d, sizeof d, 0, 0)) > 0; )
            for (at = 0; at < r && !hit; at += (d[at + 16] << 8) | d[at + 17]) {
                const char *e = (const char *)d + at + 19;
                if (*e == '.') continue;
                if (!same(e, c)) {
                    dosname(e, m);
                    if (!same(m, c)) continue;
                }
                for (n = 0; e[n]; n++) c[n] = e[n];
                c[n] = 0;
                hit = 1;
            }
        if (f >= 0) sc(6, f, 0, 0, 0, 0);
        o[i++] = '/';
        for (n = 0; c[n] && i < 390; n++) o[i++] = c[n];
    }
}
static long h_isdir(const char *p)
{
    long f = sc(5, (long)path(p, 0), 0200000 >> 2, 0, 0, 0);  /* O_DIRECTORY 040000 on m68k */
    if (f < 0) return 0;
    sc(6, f, 0, 0, 0, 0);
    return 1;
}
static long h_open(const char *p, long m)
{
    long f;
    if (m != 3 && h_isdir(p)) return -1;
    f = sc(5, (long)path(p, 0), m == 0 ? 0 : m == 3 ? 01102 : 2, 0644, 0, 0);
    return f < 0 ? -1 : f;
}
static long h_close(long h) { return sc(6, h, 0, 0, 0, 0); }
static long h_read(long h, void *b, long n) { long r = sc(3, h, (long)b, n, 0, 0); return r < 0 ? -1 : r; }
static long h_write(long h, const void *b, long n) { return sc(4, h, (long)b, n, 0, 0); }
static long h_seek(long h, long o, long w) { long r = sc(19, h, o, w, 0, 0); return r < 0 ? -1 : r; }
static long h_unlink(const char *p) { return sc(10, (long)path(p, 0), 0, 0, 0, 0) < 0 ? 2 : 0; }
static long h_rename(const char *a, const char *b) { path(a, 0); path(b, 1); return sc(38, (long)pb[0], (long)pb[1], 0, 0, 0) < 0 ? 5 : 0; }
static long h_mkdir(const char *p) { return sc(39, (long)path(p, 0), 0755, 0, 0, 0) < 0 ? 5 : 0; }
static long h_rmdir(const char *p) { return sc(40, (long)path(p, 0), 0, 0, 0, 0) < 0 ? 5 : 0; }
static struct { long fd, n, at; char dir[200]; char b[2048]; } fnd[8];
static long fnext(int i, SYSFIND *f)
{
    char p[300];
    for (;;) {
        unsigned char *e;
        long k, h;
        if (fnd[i].at >= fnd[i].n) {
            fnd[i].n = sc(220, fnd[i].fd, (long)fnd[i].b, 2048, 0, 0);
            fnd[i].at = 0;
            if (fnd[i].n <= 0) { sc(6, fnd[i].fd, 0, 0, 0, 0); fnd[i].fd = 0; return 0; }
        }
        e = (unsigned char *)fnd[i].b + fnd[i].at;
        fnd[i].at += (e[16] << 8) | e[17];
        if (e[19] == '.') continue;
        for (k = 0; k < 107 && e[19 + k]; k++) f->real[k] = e[19 + k];
        f->real[k] = 0;
        dosname(f->real, f->name);
        f->attr = e[18] == 4 ? 0x10 : 0x20;
        f->size = 0;
        f->date = (12 << 9) | (12 << 5) | 25, f->time = 12 << 11;
        if (e[18] != 4) {
            long j = 0;
            for (k = 0; fnd[i].dir[k]; k++) p[j++] = fnd[i].dir[k];
            p[j++] = '/';
            for (k = 0; f->real[k]; k++) p[j++] = f->real[k];
            p[j] = 0;
            h = sc(5, (long)p, 0, 0, 0, 0);
            if (h >= 0) { f->size = sc(19, h, 0, 2, 0, 0); sc(6, h, 0, 0, 0, 0); }
        }
        return 1;
    }
}
/* a Workbench icon whose file is there is hidden, as on the Amiga */
static void hide_info(int i, SYSFIND *f)
{
    char t[330];
    long n = 0, k, h;
    for (k = 0; fnd[i].dir[k]; k++) t[n++] = fnd[i].dir[k];
    if (n && t[n - 1] != '/') t[n++] = '/';
    for (k = 0; f->real[k]; k++) t[n++] = f->real[k];
    if (k < 6 || t[n - 5] != '.' || t[n - 4] != 'i' || t[n - 3] != 'n' || t[n - 2] != 'f' || t[n - 1] != 'o') return;
    t[n - 5] = 0;
    h = sc(5, (long)t, 0, 0, 0, 0);
    if (h >= 0) sc(6, h, 0, 0, 0, 0), f->attr |= 2;
}
static long h_findfirst(const char *d, SYSFIND *f)
{
    int i;
    long k;
    for (i = 0; i < 8 && fnd[i].fd; i++) ;
    if (i == 8) i = 7, sc(6, fnd[i].fd, 0, 0, 0, 0);
    path(d, 0);
    for (k = 0; k < 199 && pb[0][k]; k++) fnd[i].dir[k] = pb[0][k];
    fnd[i].dir[k] = 0;
    fnd[i].fd = sc(5, (long)pb[0], 0, 0, 0, 0);
    if (fnd[i].fd < 0) { fnd[i].fd = 0; return 0; }
    fnd[i].n = fnd[i].at = 0;
    if (!fnext(i, f)) return 0;
    hide_info(i, f);
    return i + 1;
}
static long h_findnext(long h, SYSFIND *f) { long r = fnext((int)h - 1, f); if (r) hide_info((int)h - 1, f); return r; }
static void h_findclose(long h) { sc(6, fnd[h - 1].fd, 0, 0, 0, 0); fnd[h - 1].fd = 0; }
static long h_stat(const char *p, SYSFIND *f)
{
    const char *q = path(p, 0), *b = q, *s;
    long h = sc(5, (long)q, 0, 0, 0, 0), k;
    if (h < 0) return 0;
    for (s = q; *s; s++) if (*s == '/') b = s + 1;
    for (k = 0; k < 107 && b[k]; k++) f->real[k] = b[k];
    f->real[k] = 0;
    dosname(f->real, f->name);
    f->size = sc(19, h, 0, 2, 0, 0);
    sc(6, h, 0, 0, 0, 0);
    f->attr = h_isdir(p) ? 0x10 : 0x20;
    f->prot = 0;
    if (f->attr == 0x10) f->size = 0;
    f->date = (12 << 9) | (12 << 5) | 25, f->time = 12 << 11;
    return 1;
}
static void h_gettime(long *t)
{
    unsigned long s = h_ticks() / 1000;
    t[0] = 1992, t[1] = 4, t[2] = 6, t[3] = 10, t[4] = 10 + s / 60 % 50, t[5] = s % 60, t[6] = 1;
}
static long h_drivetype(long d) { char p[4]; p[0] = 'A' + d, p[1] = ':', p[2] = '\\', p[3] = 0; return h_isdir(p) ? 3 : 0; }
static long h_volume(long d, char *l, unsigned long *t, unsigned long *f)
{
    const char *n = "HOST";
    while ((*l++ = *n++) != 0) ;
    *t = 80000000, *f = 40000000;
    return h_drivetype(d) != 0;
}
static long h_exec(const char *p, const char *a, const char *d) { long f = h_open(p, 0); unsigned long w = 0; if (f >= 0) { h_read(f, &w, 4); h_close(f); } if (w != 0x3F3) return 11; h_log("exec "); h_log(p); h_log(" "); h_log(a); h_log("\n"); return 0; }
static void h_exit(long c) { sc(1, c, 0, 0, 0, 0); }
static void h_flush(void *p, unsigned long n) {}
static long h_disk(long op, long d, long a, void *b)
{
    static const SYSPART pt[3] = { { "DH0:", "System", 512000, 100000, 0x444F5303, 1 }, { "DH1:", "Work", 1024000, 24000, 0x444F5303, 0 }, { "PDH2:", "", 2048000, 0, 0x50465303, 0 } };
    if (op == DK_PART) { if (a > 2) return 0; *(SYSPART *)b = pt[a]; return 1; }
    if (op == DK_PARTFMT) { h_log("format "), h_log(((SYSPART *)b)->dev), h_log(((SYSPART *)b)->vol), k_logx(" type ", a); return 0; } return op == DK_STATE || op == DK_IMAGE ? 0 : DKE_NODRIVE; }
/* one icon for tests: kept while it runs */
static long h_icon(long set, const char *p, SYSICON *i)
{
    static SYSICON one = { 4, 4096, "", "IconX", "" };
    char *a = (char *)(set ? &one : i), *b = (char *)(set ? i : &one);
    long n;
    for (n = 0; n < (long)sizeof one; n++)
        a[n] = b[n];
    h_log(set ? "icon set " : "icon get "), h_log(one.tool), h_log(" "), h_log(one.comment), h_log("\n"), h_log(one.types), h_log("\n");
    return 0;
}
static long h_setting(long w, long a, long b) { return w == ST_FREE ? hroom : w == ST_MODE ? 1 : w == ST_MIX ? a == 0 : w == ST_IDLE ? 0x7FFFFFFF : w == ST_LINES ? (b ? b : (a & 0xFFF) == 0 && a ? 240 : 480) : 0; }
static long h_likeness(const char *a, const char *b) { h_log("likeness "), h_log(a), h_log(" > "), h_log(b), h_log("\n"); return 0; }
static long h_setattr(const char *p, long a) { return 0; }
/* a sound: only its time passes */
static SYSSOUND hs;
static unsigned long hs0;
static long h_soundpos(void) { return (long)((h_ticks() - hs0) / 10 * hs.rate / 100); }
static long h_sound(long op, const SYSSOUND *s, long a)
{
    if (op == SO_CAPS) return 1;
    if (op == SO_PLAY) { hs = *s, hs0 = h_ticks(), hs_on = 1; k_logx("(sound: rate ", s->rate); k_logx(" frames ", s->frames); k_logx(" bits ", s->bits); k_logx(" chans ", s->chans); return 0; }
    if (op == SO_STOP) { if (hs_on) h_log("(sound stopped)\n"); hs_on = 0; }
    if (op == SO_POS) return hs_on ? h_soundpos() : hs.frames;
    if (op == SO_BUSY) return hs_on && (!hs.loops || h_soundpos() < hs.frames * hs.loops);
    return 0;
}
/* with a file D:\APPS: one of each */
static long h_apps(long op, long n, void *p, long n2)
{
    static const SYSAPP a[] = { { AK_ICON, 11, "Bandeja" }, { AK_WINDOW, 12, "Editor de prueba" }, { AK_MENU, 13, "Comprimir" } };
    long k, f = h_open("D:\\APPS", 0);
    if (f < 0) return 0;
    h_close(f);
    if (op == AP_GET) {
        if (n > 2) return 0;
        for (k = 0; k < (long)sizeof(SYSAPP); k++) ((char *)p)[k] = ((char *)&a[n])[k];
        return 1;
    }
    if (op == AP_WINS) {
        SYSWIN *w = p;
        w->serial = 99, w->x = 300, w->y = 200, w->cx = 250, w->cy = 150, w->active = 0, w->z = 0, w->drop = 12;
        w->text[0] = 'V', w->text[1] = 'e', w->text[2] = 'r', w->text[3] = 0;
        return 1;
    }
    if (op == AP_IMAGE) {
        if (n != 11 || (f = h_open("D:\\Tools\\Calculator.info", 0)) < 0) return 0;
        k = h_read(f, p, n2);
        h_close(f);
        return k;
    }
    k_logx(op == AP_SEND ? "apps send" : "apps front", n);
    if (op == AP_SEND) h_log("apps files: "), h_log(p), h_log("\n");
    return 0;
}
static void h_cover(const SYSCOVER *c, long n)
{
    for (; n > 0; n--, c++)
        k_logx(c->serial ? "cover amiga" : "cover win", (long)c->x << 16 | (unsigned short)c->y);
    h_log("cover end\n");
}
/* with a file D:\\PRINTER.RAW: what is printed is added to it (180 dpi, 24 rows) */
static long hp = -1;
static long h_printer(long op, void *p)
{
    if (op == PR_INFO || op == PR_OPEN) {
        long f = h_open("D:\\PRINTER.RAW", 2);
        if (f < 0) return PRE_NONE;
        if (op == PR_OPEN) { hp = f; h_seek(f, 0, 2); return 0; }
        h_close(f);
        ((SYSPRINTER *)p)->xdpi = ((SYSPRINTER *)p)->ydpi = 180, ((SYSPRINTER *)p)->maxx = 1440, ((SYSPRINTER *)p)->rows = 24;
        return 0;
    }
    if (op == PR_STRIP) {
        SYSSTRIP *s = p;
        h_write(hp, &s->rowbytes, 16);
        h_write(hp, s->bits, s->rowbytes * 4 * s->rows);
    }
    if (op == PR_CLOSE && hp >= 0) h_close(hp), hp = -1;
    return 0;
}
static struct sysif S = { h_pool, h_alloc, h_free, h_log, h_ticks, h_wait, h_input, h_tochar, h_screen,
    h_palette, h_cursor, h_movecursor, h_beep, h_open, h_close, h_read, h_write, h_seek, h_unlink,
    h_rename, h_mkdir, h_rmdir, h_isdir, h_findfirst, h_findnext, h_findclose, h_gettime, h_drivetype,
    h_volume, h_exec, h_exit, h_flush, h_blit, h_blit_wait, h_disk, h_icon, h_setting, h_stat, h_likeness, h_setattr, h_sound, h_apps, h_cover, h_printer };
extern void kernel_main(struct sysif *s, const char *shell);
void _start(void) { kernel_main(&S, 0); }
