/* ADFDISK - disk images as floppy drives: ADF0: to ADF3: of 880 KB, ADF4: to
   ADF7: of 1.76 MB (3.1's file system keeps the size it began with). Windows starts it at
   the first image and asks it through its port; it stays until the Amiga is
   restarted, for the file system of a drive cannot be taken away. It is an
   exec device ("adfdisk.device") that answers as trackdisk.device does, and
   the process that reads and writes the files. The drives' file system is
   DF0:'s, the ROM's. */
typedef unsigned long U32;
typedef unsigned short U16;
typedef unsigned char U8;
#define L(p, o) (*(U32 *)((U8 *)(p) + (o)))
#define W(p, o) (*(U16 *)((U8 *)(p) + (o)))
#define B(p, o) (*((U8 *)(p) + (o)))
__asm__("	.section .text.start,\"ax\"\n	.globl _start\n_start:	movem.l %d2-%d7/%a2-%a6,-(%sp)\n	bsr main\n"
"	movem.l (%sp)+,%d2-%d7/%a2-%a6\n	moveq #0,%d0\n	rts\n	.text\n"
"lvo:	movem.l %d2-%d7/%a2-%a6,-(%sp)\n	move.l 48(%sp),%a6\n	move.l %a6,%a4\n	add.l 52(%sp),%a4\n"
"	move.l 56(%sp),%a5\n	movem.l (%a5),%d0-%d5/%a0-%a3\n	jsr (%a4)\n	movem.l (%sp)+,%d2-%d7/%a2-%a6\n	rts\n"
"vopen:	move.l %a6,-(%sp)\n	move.l %a6,-(%sp)\n	move.l %a1,-(%sp)\n	move.l %d0,-(%sp)\n	bsr dev_open\n	lea 12(%sp),%sp\n	move.l (%sp)+,%a6\n	rts\n"
"vclose:	subq.w #1,32(%a6)\n	moveq #-1,%d0\n	move.l %d0,24(%a1)\n	move.l %d0,20(%a1)\n	moveq #0,%d0\n	rts\n"
"vnull:	moveq #0,%d0\n	rts\n"
"vbegin:	move.l %a6,-(%sp)\n	move.l %a1,-(%sp)\n	bsr dev_begin\n	addq.l #4,%sp\n	move.l (%sp)+,%a6\n	rts\n"
"vabort:	moveq #-1,%d0\n	rts\n");
extern long lvo(void *b, long o, U32 *r);
extern void vopen(void), vclose(void), vnull(void), vbegin(void), vabort(void);
static long call(void *b, long o, U32 d0, U32 d1, U32 d2, U32 d3, U32 a0, U32 a1)
{
    U32 r[10];
    r[0] = d0, r[1] = d1, r[2] = d2, r[3] = d3, r[4] = r[5] = 0, r[6] = a0, r[7] = a1, r[8] = r[9] = 0;
    return lvo(b, o, r);
}
#define P(x) ((U32)(x))
#define EXEC ((void *)L(0, 4))
#define DOS(o, a, b, c) call(g->dos, o, 0, P(a), P(b), P(c), 0, 0)
#define FORBID call(EXEC, -132, 0, 0, 0, 0, 0, 0)
#define PERMIT call(EXEC, -138, 0, 0, 0, 0, 0, 0)
#define NUNIT 8

struct glob;
typedef struct {
    struct glob *g;
    U32 file, lock, size, changes, prot, motor;
    U32 list[4];                        /* the TD_ADDCHANGEINT requests */
    U32 node;                           /* the drive's DeviceNode */
    U32 spt;                            /* sectors a track */
    U32 cache;                          /* the track in buf + 1 */
    U32 name[2], env[24];
    U32 id[11];                         /* the disk's name and date: AmigaDOS knows it by them */
    U8 *buf;
} UNIT;
typedef struct glob {
    U32 vec[9];                         /* six jumps, before the device */
    U8 dev[36];
    U8 port[36], ask[36];               /* the requests; Windows */
    void *dos;
    U32 sig0, sig1;
    UNIT u[NUNIT];
    U32 fib[66], info[9];
} GLOB;

/* Windows' message (kernel/amiga.c has the same) */
typedef struct {
    U32 msg[5];
    long op;                            /* 1 path in, 2 unit out, 3 the path's unit, 0 only tell */
    long unit;
    const char *path;
    long answer;                        /* 1: the unit; -2 no such file, -4 not an AmigaDOS image, -5 other, -6 all in use, -8 a copy of one in */
    U32 node[NUNIT];                    /* of the drives there are */
    U32 in[NUNIT];                      /* they have an image */
    U32 id[11];                         /* op 1: the disk's name and date */
} ASK;

static void newlist(U32 *l) { l[0] = P(l + 1), l[1] = 0, l[2] = P(l); }
static void mkport(U8 *p, U32 task, long sig)
{
    B(p, 8) = 4, B(p, 14) = 0, B(p, 15) = (U8)sig, L(p, 16) = task;
    newlist((U32 *)(p + 20));
}
long dev_open(U32 unit, U8 *io, U8 *dev)
{
    GLOB *g = (GLOB *)(dev - 36);
    if (unit >= NUNIT) {
        B(io, 31) = 32;                 /* TDERR_BadUnitNum */
        return 32;
    }
    W(dev, 32)++;
    L(io, 20) = P(dev), L(io, 24) = P(&g->u[unit]);
    B(io, 31) = 0;
    return 0;
}
static void reply(U8 *io) { call(EXEC, -378, 0, 0, 0, 0, 0, P(io)); }
void dev_begin(U8 *io)
{
    UNIT *u = (UNIT *)L(io, 24);
    U32 a = 0, *s, i;
    U8 err = 0;
    B(io, 8) = 5;
    switch (W(io, 28) & 0x7FFF) {
    case 2: case 3: case 11:            /* read, write, format: the process */
        B(io, 30) &= ~1;
        B(io, 31) = 0;
        call(EXEC, -366, 0, 0, 0, 0, P(u->g->port), P(io));
        return;
    case 1: case 4: case 5: case 6: case 7: case 8: case 10:
        break;                          /* nothing is kept back */
    case 9:
        a = u->motor, u->motor = L(io, 36) != 0;
        break;
    case 13: a = u->changes; break;
    case 14: a = !u->file; break;
    case 15:
        a = u->prot;
        if (!u->file)
            err = 29;
        break;
    case 18: a = 1; break;              /* a 3.5" drive */
    case 19: a = 160; break;
    case 20:                            /* stays with us */
        B(io, 30) &= ~1;
        B(io, 31) = 0;
        FORBID;
        call(EXEC, -246, 0, 0, 0, 0, P(u->list), P(io));
        PERMIT;
        return;
    case 21:
        FORBID;
        for (i = u->list[0]; L(i, 0); i = L(i, 0))
            if (i == P(io)) {
                call(EXEC, -252, 0, 0, 0, 0, 0, i);
                break;
            }
        PERMIT;
        break;
    case 22:
        s = (U32 *)L(io, 40);
        s[0] = 512, s[1] = 160 * u->spt, s[2] = 80, s[3] = 2 * u->spt, s[4] = 2, s[5] = u->spt;
        s[6] = 1, s[7] = 0x00010000UL;  /* any memory; a disk that comes out */
        break;
    default:
        err = 0xFD;                     /* IOERR_NOCMD */
    }
    B(io, 31) = err, L(io, 32) = a;
    if (!(B(io, 30) & 1))
        reply(io);
}

static void copy(U8 *d, const U8 *s, U32 n)
{
    if (!((P(d) | P(s)) & 1))
        for (; n >= 4; n -= 4, d += 4, s += 4)
            *(U32 *)d = *(U32 *)s;
    while (n--)
        *d++ = *s++;
}
static long at(GLOB *g, UNIT *u, U32 off) { return DOS(-66, u->file, off, -1) != -1; }
static void work(GLOB *g, U8 *io)
{
    UNIT *u = (UNIT *)L(io, 24);
    U32 n = L(io, 36), off = L(io, 44), t = u->spt * 512, k = off / t;
    U8 *d = (U8 *)L(io, 40);
    U8 err = 0;
    long rd = (W(io, 28) & 0x7FFF) == 2;
    if (!u->file)
        err = 29;                       /* TDERR_DiskChanged */
    else if (off > u->size || n > u->size - off || (off | n) & 511)
        err = 27;                       /* TDERR_SeekError */
    else if (rd && n && k == (off + n - 1) / t) {
        if (u->cache != k + 1) {
            u->cache = 0;
            if (at(g, u, k * t) && DOS(-42, u->file, u->buf, t) == t)
                u->cache = k + 1;
        }
        if (u->cache)
            copy(d, u->buf + off - k * t, n);
        else
            err = 20;
    } else if (rd) {
        if (!at(g, u, off) || DOS(-42, u->file, d, n) != n)
            err = 20;
    } else if (u->prot)
        err = 28;
    else {
        u->cache = 0;
        if (!at(g, u, off) || DOS(-48, u->file, d, n) != n) {
            t = DOS(-132, 0, 0, 0);
            err = t == 214 || t == 223 ? 28 : 20;
        }
    }
    B(io, 31) = err;
    L(io, 32) = err ? 0 : n;
    reply(io);
}

static void tell(UNIT *u)               /* the disk has changed */
{
    U32 i;
    FORBID;
    u->changes++;
    for (i = u->list[0]; L(i, 0); i = L(i, 0))
        call(EXEC, -180, 0, 0, 0, 0, 0, L(i, 40));      /* Cause */
    PERMIT;
}
static long drive(GLOB *g, long n)      /* the drive's node, as DF0:'s */
{
    UNIT *u = &g->u[n];
    U32 *p = u->env, d, df;
    void *x;
    U8 *c = (U8 *)u->name;
    if (u->node)
        return 1;
    x = (void *)call(EXEC, -552, 37, 0, 0, 0, 0, P("expansion.library"));
    if (!x)
        return 0;
    c[0] = 'A', c[1] = 'D', c[2] = 'F', c[3] = '0' + n, c[4] = 0;
    p[0] = P(c), p[1] = L(g->dev, 10), p[2] = n, p[3] = 0;
    p[4] = 16, p[5] = 128, p[6] = 0, p[7] = 2, p[8] = 1, p[9] = u->spt, p[10] = 2, p[11] = 0, p[12] = 0;
    p[13] = 0, p[14] = 79, p[15] = 10, p[16] = 1, p[17] = 0x7FFFFFFFUL, p[18] = 0x7FFFFFFEUL, p[19] = 0, p[20] = 0x444F5300UL;
    d = call(x, -144, 0, 0, 0, 0, P(p), 0);     /* MakeDosNode */
    if (d) {
        df = DOS(-654, 5, 0, 0);
        df = call(g->dos, -684, 0, df, P("DF0"), 4, 0, 0);
        if (df)
            L(d, 16) = L(df, 16), L(d, 20) = L(df, 20), L(d, 24) = L(df, 24), L(d, 32) = L(df, 32), L(d, 36) = L(df, 36);
        DOS(-660, 5, 0, 0);
        if (call(x, -150, 0, 0, 0, 0, d, 0))    /* AddDosNode: starts when first used */
            u->node = d;
    }
    call(EXEC, -414, 0, 0, 0, 0, 0, P(x));
    return u->node != 0;
}
static void out(GLOB *g, UNIT *u)
{
    U32 f = u->file, l = u->lock;
    u->file = 0, u->cache = 0;
    if (f)
        DOS(-36, f, 0, 0);
    if (l)
        DOS(-90, l, 0, 0);
    u->lock = 0;
    tell(u);
}
static long in(GLOB *g, const char *path)
{
    U32 l = DOS(-84, path, -2, 0), f, s, spt;
    long i, n = -6;
    if (!l)
        return -2;
    if (!DOS(-102, l, g->fib, 0) || !DOS(-114, l, g->info, 0)) {
        DOS(-90, l, 0, 0);
        return -5;
    }
    s = g->fib[31];
    spt = s >= 1802240UL ? 22 : 11;
    for (i = NUNIT - 1; i >= 0; i--)
        if (!g->u[i].file) {
            if (g->u[i].spt == spt)
                n = i;
        } else if (DOS(-420, l, g->u[i].lock, 0) == 0) {
            DOS(-90, l, 0, 0);          /* it is in already */
            return i;
        }
    f = n < 0 ? 0 : DOS(-30, path, 1005, 0);
    if (n >= 0 && !g->u[n].buf)
        g->u[n].buf = (U8 *)call(EXEC, -198, spt * 512, 1, 0, 0, 0, 0);
    if (!f || !g->u[n].buf) {
        n = n < 0 ? n : -5;
        goto bad;
    }
    if (s < 901120UL || s > 1900000UL) {
        n = -4;
        goto bad;
    }
    {
        UNIT *u = &g->u[n];
        U32 *b = (U32 *)u->buf;
        long ok = DOS(-42, f, b, 512) == 512 && b[0] >> 8 == 0x444F53UL;
        ok = ok && DOS(-66, f, 80 * spt * 512, -1) != -1 && DOS(-42, f, b, 512) == 512 && b[0] == 2 && b[127] == 1;
        if (!ok) {
            n = -4;
            goto bad;
        }
        for (i = 0; i < NUNIT; i++) {   /* a copy of one that is in? */
            for (s = 0; g->u[i].file && s < 11 && g->u[i].id[s] == b[s < 8 ? 108 + s : 113 + s]; s++)
                ;
            if (s == 11) {
                n = -8;
                goto bad;
            }
        }
        for (s = 0; s < 11; s++)
            u->id[s] = b[s < 8 ? 108 + s : 113 + s];
        u->size = 160 * spt * 512, u->cache = 0;
        u->prot = (g->fib[29] & 4) || g->info[2] == 80;
        if (!drive(g, n)) {
            n = -5;
            goto bad;
        }
        u->lock = l, u->file = f;
        tell(u);
        return n;
    }
bad:
    if (f)
        DOS(-36, f, 0, 0);
    DOS(-90, l, 0, 0);
    return n;
}

void main(void)
{
    static const char name[] = "adfdisk.device", pname[] = "W31 disk images";
    U32 me = call(EXEC, -294, 0, 0, 0, 0, 0, 0), m;
    GLOB *g;
    long i;
    void (*v[6])(void);
    if (L(me, 172) || call(EXEC, -390, 0, 0, 0, 0, 0, P(pname)))        /* from the Shell; twice */
        return;
    g = (GLOB *)call(EXEC, -198, sizeof *g, 0x10001UL, 0, 0, 0, 0);
    if (!g)
        return;
    g->dos = (void *)call(EXEC, -552, 37, 0, 0, 0, 0, P("dos.library"));
    L(me, 184) = (U32)-1;               /* no requesters */
    v[0] = vopen, v[1] = vclose, v[2] = vnull, v[3] = vnull, v[4] = vbegin, v[5] = vabort;
    for (i = 0; i < 6; i++) {
        U8 *j = g->dev - 6 * (i + 1);
        W(j, 0) = 0x4EF9;
        W(j, 2) = P(v[i]) >> 16, W(j, 4) = (U16)P(v[i]);
    }
    B(g->dev, 8) = 3, L(g->dev, 10) = P(name), B(g->dev, 14) = 0;
    W(g->dev, 16) = 36, W(g->dev, 18) = 36, W(g->dev, 20) = 40, L(g->dev, 24) = P(name);
    i = call(EXEC, -330, (U32)-1, 0, 0, 0, 0, 0);
    mkport(g->port, me, i), g->sig0 = 1UL << i;
    i = call(EXEC, -330, (U32)-1, 0, 0, 0, 0, 0);
    mkport(g->ask, me, i), g->sig1 = 1UL << i;
    L(g->ask, 10) = P(pname);
    for (i = 0; i < NUNIT; i++) {
        g->u[i].g = g, g->u[i].spt = i < 4 ? 11 : 22;
        newlist(g->u[i].list);
    }
    call(EXEC, -636, 0, 0, 0, 0, 0, 0);         /* CacheClearU */
    call(EXEC, -432, 0, 0, 0, 0, 0, P(g->dev)); /* AddDevice */
    call(EXEC, -354, 0, 0, 0, 0, 0, P(g->ask)); /* AddPort */
    for (;;) {
        while ((m = call(EXEC, -372, 0, 0, 0, 0, P(g->port), 0)) != 0)
            work(g, (U8 *)m);
        m = call(EXEC, -372, 0, 0, 0, 0, P(g->ask), 0);
        if (m) {
            ASK *a = (ASK *)m;
            if (a->op == 1) {
                a->answer = in(g, a->path);
                for (i = 0; a->answer >= 0 && i < 11; i++)
                    a->id[i] = g->u[a->answer].id[i];
            } else if (a->op == 3) {    /* which has it? */
                U32 l = DOS(-84, a->path, -2, 0);
                a->answer = -1;
                for (i = 0; l && i < NUNIT; i++)
                    if (g->u[i].file && DOS(-420, l, g->u[i].lock, 0) == 0)
                        a->answer = i;
                if (l)
                    DOS(-90, l, 0, 0);
            }
            if (a->op == 2 && (U32)a->unit < NUNIT && g->u[a->unit].file)
                out(g, &g->u[a->unit]), a->answer = 0;
            for (i = 0; i < NUNIT; i++)
                a->node[i] = g->u[i].node, a->in[i] = g->u[i].file != 0;
            reply((U8 *)a);
            continue;
        }
        call(EXEC, -318, g->sig0 | g->sig1, 0, 0, 0, 0, 0);     /* Wait */
    }
}
