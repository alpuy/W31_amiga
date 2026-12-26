/* sysif.h - what the machine underneath gives the Windows kernel.
   Two implementations: amiga.c (AmigaOS 3.x) and host.c (a Linux/m68k
   program run by qemu-m68k, for tests). Every argument is 32 bits so both
   int sizes agree. Paths are "X:\\DIR\\FILE", drive letter included. */
#ifndef SYSIF_H
#define SYSIF_H

#define SE_NONE   0
#define SE_KEY    1     /* a = vk, b = scan (raw key), c: 1 up, 2 extended */
#define SE_MOUSE  2     /* a, b = x, y; c = buttons changed (MOUSE driver's bits) */
#define SE_QUIT   3
#define SE_REDRAW 4

typedef struct { long type, a, b, c; } SYSEVENT;

typedef struct {        /* find: one directory entry */
    char name[32];
    unsigned long size;
    unsigned long attr;                 /* DOS attributes */
    unsigned long date, time;           /* DOS packed date and time */
} SYSFIND;

typedef struct {
    unsigned char *planes;              /* line-interleaved, 4 planes */
    long width, height, rowbytes;       /* rowbytes: one plane's line */
    unsigned char *chip;                /* memory the blitter reads, for its sources */
    long chipsize;                      /* 0: no blitter */
} SYSSCREEN;

/* a blit: the blitter's registers in their order */
typedef struct {
    unsigned short con0, con1, afwm, alwm;
    void *c, *b, *a, *d;
    short cmod, bmod, amod, dmod;
    unsigned short cdat, bdat, adat;
    unsigned short h, w;                /* lines, words a line */
} SYSBLIT;

struct sysif {
    void *(*mem_pool)(unsigned long *size);         /* the one big pool */
    void *(*mem_alloc)(unsigned long size);         /* small, permanent or freed */
    void (*mem_free)(void *p, unsigned long size);
    void (*log)(const char *s);
    unsigned long (*ticks)(void);                   /* milliseconds */
    void (*wait)(long ms);                          /* until input, at most ms */
    long (*input)(SYSEVENT *e);                     /* 0: none */
    long (*tochar)(long scan, long shift);          /* 1 shift, 2 ctrl, 4 alt, 8 caps: Latin-1, 0 none, -1 dead */
    long (*screen)(SYSSCREEN *s);                   /* 0: failed */
    void (*palette)(const unsigned char *rgb, long n);
    /* the pointer: 32 x 32 AND and XOR masks (4 bytes a line), NULL: hidden */
    void (*cursor)(const unsigned char *andm, const unsigned char *xorm, long hx, long hy);
    void (*movecursor)(long x, long y);
    void (*beep)(void);
    long (*open)(const char *path, long mode);      /* 0 read, 1 write, 2 both, 3 create; -1 */
    long (*close)(long h);
    long (*read)(long h, void *b, long n);
    long (*write)(long h, const void *b, long n);
    long (*seek)(long h, long off, long how);       /* the new place, -1 */
    long (*unlink)(const char *path);               /* 0 ok, else a DOS error */
    long (*rename)(const char *a, const char *b);
    long (*mkdir)(const char *path);
    long (*rmdir)(const char *path);
    long (*isdir)(const char *path);
    long (*findfirst)(const char *dir, SYSFIND *f); /* a handle, 0: none; every entry */
    long (*findnext)(long h, SYSFIND *f);           /* 0: no more (closed) */
    void (*findclose)(long h);
    void (*gettime)(long *t);                       /* year mon day hour min sec wday */
    long (*drivetype)(long drive);                  /* 0 A: ...; 0 none 2 floppy 3 fixed 4 ram/net */
    long (*volume)(long drive, char *label, unsigned long *total, unsigned long *free_);
    long (*exec)(const char *path, const char *args, const char *dir); /* a native program; 0 ok */
    void (*exit)(long code);
    void (*flush)(void *p, unsigned long n);        /* code written: caches */
    void (*blit)(const SYSBLIT *b, long n);         /* n blits; the last may still run */
    void (*blit_wait)(void);
};
extern struct sysif *sys;
#endif
