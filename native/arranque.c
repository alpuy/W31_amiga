/* Arranque - makes the Amiga start in Windows instead of Workbench, or undoes
   it: a block in S:User-Startup, which the system's S:Startup-Sequence runs
   before LoadWB. From Workbench, the Shell or Windows. */
typedef unsigned long U32;
typedef unsigned char U8;
#define L(p, o) (*(U32 *)((U8 *)(p) + (o)))
__asm__("	.section .text.start,\"ax\"\n	.globl _start\n_start:	movem.l %d2-%d7/%a2-%a6,-(%sp)\n	bsr main\n"
"	movem.l (%sp)+,%d2-%d7/%a2-%a6\n	moveq #0,%d0\n	rts\n	.text\n"
"lvo:	movem.l %d2-%d7/%a2-%a6,-(%sp)\n	move.l 48(%sp),%a6\n	move.l %a6,%a4\n	add.l 52(%sp),%a4\n"
"	move.l 56(%sp),%a5\n	movem.l (%a5),%d0-%d5/%a0-%a3\n	jsr (%a4)\n	movem.l (%sp)+,%d2-%d7/%a2-%a6\n	rts\n");
extern long lvo(void *b, long o, U32 *r);
static long call(void *b, long o, U32 d0, U32 d1, U32 d2, U32 d3, U32 a0, U32 a1)
{
    U32 r[10];
    r[0] = d0, r[1] = d1, r[2] = d2, r[3] = d3, r[4] = r[5] = 0, r[6] = a0, r[7] = a1, r[8] = r[9] = 0;
    return lvo(b, o, r);
}
#define P(x) ((U32)(x))
#define DOS(o, a, b, c) call(dos, o, 0, P(a), P(b), P(c), 0, 0)
#define BEG ";BEGIN Windows31\n"
#define END ";END Windows31\n"
#define US "S:User-Startup"
#define MAX 32000L

static long len(const char *s) { long n = 0; while (s[n]) n++; return n; }
static char *cpy(char *d, const char *s) { while ((*d = *s++) != 0) d++; return d; }
static long find(const char *b, long n, const char *s)
{
    long i, k;
    for (i = 0; i < n; i++) {
        for (k = 0; s[k] && i + k < n && b[i + k] == s[k]; k++)
            ;
        if (!s[k])
            return i;
    }
    return -1;
}
static long save(void *dos, const char *name, const char *b, long n)
{
    long f = DOS(-30, name, 1006, 0), ok;
    if (!f)
        return 0;
    ok = DOS(-48, f, b, n) == n;
    return DOS(-36, f, 0, 0) && ok;
}
void main(void)
{
    void *ex = (void *)L(0, 4), *dos;
    U32 me = call(ex, -294, 0, 0, 0, 0, 0, 0), wb = 0;
    long con, f, n = 0, at, e;
    char dir[260], ans[80], *b, *o;
    if (!L(me, 172)) {
        call(ex, -384, 0, 0, 0, 0, me + 92, 0);
        wb = call(ex, -372, 0, 0, 0, 0, me + 92, 0);
    }
    dos = (void *)call(ex, -552, 37, 0, 0, 0, 0, P("dos.library"));
    b = (char *)call(ex, -198, MAX + 1000, 0x10001UL, 0, 0, 0, 0);
    if (!dos || !b)
        goto out;
    con = DOS(-30, "CON:0/30/640/160/Arranque de Windows/CLOSE", 1005, 0);
    if (!con)
        goto out;
#define say(s) DOS(-48, con, s, len(s))
    f = DOS(-30, US, 1005, 0);
    if (f) {
        n = DOS(-42, f, b, MAX + 1);
        DOS(-36, f, 0, 0);
    }
    if (n < 0 || n > MAX) {
        say("\n  No puedo leer S:User-Startup. No he cambiado nada.\n");
        goto wait;
    }
    b[n] = 0;
    at = find(b, n, BEG);
    if (at >= 0) {
        e = find(b + at, n - at, END);
        if (e < 0) {
            say("\n  S:User-Startup tiene un bloque Windows31 incompleto.\n  Arreglalo a mano. No he cambiado nada.\n");
            goto wait;
        }
        say("\n  Ahora el Amiga arranca en Windows.\n\n  Volver a arrancar en el Workbench? (s/n) ");
    } else
        say("\n  El Amiga arrancara en Windows en lugar del Workbench.\n  Solo anade unas lineas a S:User-Startup; no borra nada.\n\n  Continuar? (s/n) ");
    f = DOS(-42, con, ans, 78);
    if (f <= 0)
        goto done;                              /* closed */
    if (ans[0] != 's' && ans[0] != 'S' && ans[0] != 'y' && ans[0] != 'Y') {
        say("\n  No he cambiado nada.\n");
        goto wait;
    }
    if (n && !save(dos, US ".w31", b, n)) {
        say("\n  No puedo escribir en S:. No he cambiado nada.\n");
        goto wait;
    }
    if (at >= 0) {
        e += at + len(END);
        while (e < n)
            b[at++] = b[e++];
        n = at;
    } else {
        long l = DOS(-600, 0, 0, 0);            /* GetProgramDir */
        if (!l || !DOS(-402, l, dir, 250)) {
            say("\n  No se en que cajon estoy. No he cambiado nada.\n");
            goto wait;
        }
        o = b + n;
        if (n && o[-1] != '\n')
            *o++ = '\n';
        o = cpy(o, BEG "If EXISTS \"");
        o = cpy(o, dir);
        if (o[-1] != ':')
            *o++ = '/';
        o = cpy(o, "Win\"\n  CD \"");
        o = cpy(o, dir);
        o = cpy(o, "\"\n  Win\n  CD SYS:\nEndIf\n" END);
        n = o - b;
    }
    if (!save(dos, US, b, n))
        say("\n  Error al escribir S:User-Startup. La copia es S:User-Startup.w31\n");
    else if (at >= 0)
        say("\n  Hecho: el Amiga arrancara en el Workbench.\n");
    else
        say("\n  Hecho: al reiniciar, el Amiga arrancara en Windows.\n  Con el boton izquierdo del raton pulsado, en el Workbench.\n");
wait:
    say("\n  Pulsa Return ");
    DOS(-42, con, ans, 78);
done:
    DOS(-36, con, 0, 0);
out:
    if (b)
        call(ex, -210, MAX + 1000, 0, 0, 0, 0, P(b));
    if (dos)
        call(ex, -414, 0, 0, 0, 0, 0, P(dos));
    if (wb) {
        call(ex, -132, 0, 0, 0, 0, 0, 0);
        call(ex, -378, 0, 0, 0, 0, 0, wb);
    }
}
