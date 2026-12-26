/* AppTest - for tests: a window, an icon and two menu items given to
   workbench.library; what they are told goes to SYS:apptest.log. The second
   item ("Salir") ends it */
typedef unsigned long U32;
typedef unsigned short U16;
typedef unsigned char U8;
#define L(p, o) (*(U32 *)((U8 *)(p) + (o)))
#define W(p, o) (*(U16 *)((U8 *)(p) + (o)))
__asm__("	.section .text.start,\"ax\"\n	.globl _start\n_start:	movem.l %d2-%d7/%a2-%a6,-(%sp)\n	bsr main\n"
"	movem.l (%sp)+,%d2-%d7/%a2-%a6\n	moveq #0,%d0\n	rts\n	.text\n"
"lvo:	movem.l %d2-%d7/%a2-%a6,-(%sp)\n	move.l 48(%sp),%a6\n	move.l %a6,%a5\n	add.l 52(%sp),%a5\n"
"	move.l 56(%sp),%a4\n	movem.l (%a4),%d0-%d5/%a0-%a3\n	sub.l %a4,%a4\n	jsr (%a5)\n	movem.l (%sp)+,%d2-%d7/%a2-%a6\n	rts\n");
extern long lvo(void *b, long o, U32 *r);
static long call(void *b, long o, U32 d0, U32 d1, U32 d2, U32 d3, U32 a0, U32 a1, U32 a2, U32 a3)
{
    U32 r[10];
    r[0] = d0, r[1] = d1, r[2] = d2, r[3] = d3, r[4] = r[5] = 0, r[6] = a0, r[7] = a1, r[8] = a2, r[9] = a3;
    return lvo(b, o, r);
}
#define P(x) ((U32)(x))
#define X(o, d0, d1, a0, a1) call(ex, o, P(d0), P(d1), 0, 0, P(a0), P(a1), 0, 0)
#define DOS(o, a, b, c) call(dos, o, 0, P(a), P(b), P(c), 0, 0, 0, 0)
static char *cpy(char *d, const char *s) { while ((*d = *s++) != 0) d++; return d; }
static char *num(char *o, long v) { char t[12]; int n = 0; do t[n++] = '0' + v % 10, v /= 10; while (v); while (n) *o++ = t[--n]; *o = 0; return o; }
static void say(void *dos, long f, char *b, char *e) { DOS(-48, f, b, e - b); }
void main(void)
{
    void *ex = *(void **)4, *me = (void *)X(-294, 0, 0, 0, 0), *wbm = 0, *dos, *in, *wb, *ic;
    U32 port, win, aw, ai, m1, m2, dob, tags[20], m;
    char b[600], *o;
    long f, i, k = 0, end = 0;
    if (!L(me, 172)) { X(-384, 0, 0, P(me) + 92, 0); wbm = (void *)X(-372, 0, 0, P(me) + 92, 0); }
    dos = (void *)X(-552, 37, 0, 0, "dos.library");
    in = (void *)X(-552, 37, 0, 0, "intuition.library");
    wb = (void *)X(-552, 37, 0, 0, "workbench.library");
    ic = (void *)X(-552, 37, 0, 0, "icon.library");
    port = X(-666, 0, 0, 0, 0);
    f = DOS(-30, "SYS:apptest.log", 1006, 0);
    tags[k++] = 0x80000064, tags[k++] = 60; tags[k++] = 0x80000065, tags[k++] = 40;
    tags[k++] = 0x80000066, tags[k++] = 300; tags[k++] = 0x80000067, tags[k++] = 80;
    tags[k++] = 0x8000006E, tags[k++] = P("Ventana de AppTest");
    tags[k++] = 0x80000082, tags[k++] = 1; tags[k++] = 0x80000083, tags[k++] = 1; tags[k] = 0;
    win = call(in, -606, 0, 0, 0, 0, 0, P(tags), 0, 0);
    dob = call(ic, -78, 0, 0, 0, 0, P("SYS:Utilities/Clock"), 0, 0, 0);
    if (!dob) dob = call(ic, -78, 0, 0, 0, 0, P("SYS:Windows31"), 0, 0, 0);
    aw = call(wb, -48, 1, 111, 0, 0, win, port, 0, 0);
    ai = dob ? call(wb, -60, 2, 222, 0, 0, P("Bandeja"), port, 0, dob) : 0;
    m1 = call(wb, -72, 3, 333, 0, 0, P("Probar"), port, 0, 0);
    m2 = call(wb, -72, 4, 444, 0, 0, P("Salir"), port, 0, 0);
    o = cpy(b, "added"); o = cpy(o, win ? " win" : " -"); o = cpy(o, aw ? " appwindow" : " -"); o = cpy(o, ai ? " appicon" : " -"); o = cpy(o, m1 && m2 ? " menus\n" : " -\n");
    say(dos, f, b, o);
    while (!end && port) {
        X(-384, 0, 0, port, 0);
        while ((m = X(-372, 0, 0, port, 0)) != 0) {
            o = cpy(b, "type "); o = num(o, W(m, 20)); o = cpy(o, " user "); o = num(o, L(m, 22)); o = cpy(o, " id "); o = num(o, L(m, 26));
            o = cpy(o, " args "); o = num(o, L(m, 30)); o = cpy(o, "\n"); say(dos, f, b, o);
            for (i = 0; i < (long)L(m, 30); i++) {
                U32 *a = (U32 *)L(m, 34) + i * 2;
                o = cpy(b, "  "); DOS(-402, a[0], o, 200); while (*o) o++;
                o = cpy(o, " | "); o = cpy(o, (char *)a[1]); o = cpy(o, "\n"); say(dos, f, b, o);
            }
            if (L(m, 26) == 4) end = 1;
            X(-378, 0, 0, 0, m);
        }
    }
    if (m2) call(wb, -78, 0, 0, 0, 0, m2, 0, 0, 0);
    if (m1) call(wb, -78, 0, 0, 0, 0, m1, 0, 0, 0);
    if (ai) call(wb, -66, 0, 0, 0, 0, ai, 0, 0, 0);
    if (aw) call(wb, -54, 0, 0, 0, 0, aw, 0, 0, 0);
    if (dob) call(ic, -90, 0, 0, 0, 0, dob, 0, 0, 0);
    if (win) call(in, -72, 0, 0, 0, 0, win, 0, 0, 0);
    o = cpy(b, "ended\n"); say(dos, f, b, o);
    DOS(-36, f, 0, 0);
    X(-672, 0, 0, port, 0);
    if (wbm) { X(-132, 0, 0, 0, 0); X(-378, 0, 0, 0, wbm); }
}
