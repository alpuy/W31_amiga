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
#define SE_DISK   5     /* a: the drives that changed, 1 << drive */
#define SE_SOUND  6     /* the sound has ended by itself */
#define SE_APPS   7     /* apps(): the list has changed */

typedef struct { long type, a, b, c; } SYSEVENT;

#define SP_DELETE  1
#define SP_EXECUTE 2
#define SP_WRITE   4
#define SP_READ    8
#define SP_ARCHIVE 16
#define SP_PURE    32
#define SP_SCRIPT  64
#define SP_HOLD    128
#define SP_SET     0x10000L     /* setattr(): these bits, not DOS's */

typedef struct {        /* find: one directory entry */
    char name[32];
    unsigned long size;
    unsigned long attr;                 /* DOS attributes */
    unsigned long date, time;           /* DOS packed date and time */
    char real[108];                     /* the name as the machine has it */
    unsigned long prot;                 /* the Amiga's protection, SP_...: 1 forbids for the first four */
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

/* disk(): a floppy drive's work. DK_OPEN takes the drive from AmigaDOS
   until DK_CLOSE; the tracks are of DK_OPEN's sectors * 512 bytes, the
   two sides one after the other. Answers: DKE_* below 0 */
#define DK_STATE    0   /* 0 a disk AmigaDOS reads, else DKE_* */
#define DK_OPEN     1   /* sectors a track. arg 0 an Amiga disk, 2 as the one that is in,
                           9 or 18 a PC's of so many: DK_INIT and the tracks are such */
#define DK_READ     2   /* arg track, buf */
#define DK_WRITE    3   /* arg track, buf (NULL: empty): formats, and reads it back */
#define DK_CLOSE    4
#define DK_INIT     5   /* arg 0 OFS, 1 FFS, 3 and 5 FFS International and Directory Cache; buf the name: an empty disk */
#define DK_BOOT     6   /* the disk can start an Amiga */
#define DK_LABEL    7   /* buf: the new name */
#define DK_NAME     8   /* buf (32): the whole name */
/* disk images (native/adfdisk.c): a file as a floppy drive */
#define DK_IMAGE    9   /* the drive is an image's: its unit + 1; 0 no */
#define DK_MOUNT    10  /* buf the .ADF file's path: the drive it is in now */
#define DK_EJECT    11
#define DK_FIND     12  /* buf an .ADF file's path: the drive it is in, DKE_NODRIVE */
/* ShellExecute's "w31adf", its show: mode << 8 | floppy drive (shelldll/adfwrite.c) */
#define AW_BOOT     1   /* write one that cannot be opened: it starts by itself */
#define AW_WRITE    2   /* write any */
#define AW_READ     3   /* save the floppy as the file */
#define AW_START    5   /* start the Amiga from it, kept in memory */
#define AW_BLANK    4   /* make the file, an empty disk, and open it */
/* a partition of a hard disk or a card. disk(DK_PART, 0, n, p): the n-th, 1,
   or 0 no more. disk(DK_PARTFMT, 0, the file system, p): p has its dev and the
   new name in vol; all that it has is lost */
#define DK_PART     13
#define DK_PARTFMT  14
/* the search for the Amiga's programs, by a process of its own while Windows
   goes on. arg 0: begin (0, or DKE_*); 1: the number found + 1, 0 when it has
   ended: the list is in C:\TEMP\AMIGA.LST; 2: stop it there */
#define DK_SCAN     16
#define DK_RAMBOOT  15  /* buf: an image's 901120 bytes, which stay there: EXIT_REBOOT starts it; NULL no */
typedef struct {
    char dev[32], vol[32];              /* "DH1:"; the volume's name, "" none it knows */
    unsigned long kb, used, dostype;    /* DOS type: 'DOS\\3' */
    short inuse;                        /* the system's, Windows', or with files open */
} SYSPART;
#define DKE_NODRIVE (-1)
#define DKE_NODISK  (-2)
#define DKE_PROTECT (-3)
#define DKE_NOTDOS  (-4)
#define DKE_ERROR   (-5)
#define DKE_FULL    (-6)        /* DK_MOUNT: no drive free */
#define DKE_COPY    (-8)        /* DK_MOUNT: a copy of a disk that is in */
#define DKE_INUSE   (-7)        /* DK_EJECT: a program from it runs */
#define DKTRACKS    160

/* icon(): what a Workbench icon says besides its picture */
typedef struct {
    long type;                          /* 1 disk 2 drawer 3 tool 4 project 5 trashcan */
    long stack;
    char comment[80];                   /* the file's */
    char tool[256];                     /* the default tool */
    char types[8192];                   /* the tool types, a line each */
} SYSICON;

/* setting(): the machine's own preferences */
#define ST_KEYS  0      /* a: ms until a key repeats, b: ms between */
#define ST_MOUSE 1      /* a: 1 fast 2 slower 4 slowest, b: accelerated */
#define ST_TIME  2      /* a: seconds since 1978, b: 0 */
#define ST_MODE  3      /* a: a screen mode (0 the usual): 1 it is there */
#define ST_LINES 4      /* a: a mode, b: Lines= (0 none): the desktop's lines */
#define ST_TEST  5      /* a, b as ST_LINES: a picture in that mode for 8 s; 0 done */
#define ST_FREE  7      /* the largest piece mem_alloc() can give, about */
#define ST_MIX   8      /* a: a mode; 1: its flicker can be taken away. b: 1 now, 0 not, -1 only asked */
#define ST_IDLE  6      /* ms since a key or the mouse, the machine's programs' too */
#define EXIT_RESTART 0x42       /* exit(): start again (ExitWindows' EW_RESTARTWINDOWS) */
#define EXIT_REBOOT  0x43       /* exit(): restart the Amiga (EW_REBOOTSYSTEM) */

/* sound(): one sound at a time, from memory that stays until it ends */
#define SO_CAPS   0     /* 1: there is sound */
#define SO_PLAY   1     /* 0 done; the channels may be another program's: 1 */
#define SO_STOP   2
#define SO_POS    3     /* the frames played */
#define SO_BUSY   4     /* 1: still playing */
#define SO_VOLUME 5     /* arg 0-64 */
typedef struct {
    const unsigned char *data;          /* PCM as in a WAV file: 8 bits unsigned, 16 signed, low byte first */
    long frames, rate, chans, bits;
    long loops;                         /* times played, 0: until stopped */
} SYSSOUND;

/* apps(): what the machine's programs ask of Workbench: an icon on its
   screen, an item in its Tools menu, a window that files are dropped on */
#define AP_GET    0     /* p: SYSAPP of the n-th; 0: no more */
#define AP_IMAGE  1     /* p: its picture as a .info file, as n2 bytes; the size, 0 none */
#define AP_SEND   2     /* p: "\1PATH\1PATH" or "": tell program n (a serial). 0 done */
#define AP_FRONT  3     /* window n (a serial) in front */
#define AK_ICON   8     /* (AmigaOS's numbers) */
#define AK_WINDOW 7
#define AK_MENU   9
typedef struct {
    long kind, serial;
    char text[64];
} SYSAPP;

/* printer(): the one of the machine's Printer preferences */
#define PR_INFO   0     /* p: SYSPRINTER; 0 there is one, else PRE_* */
#define PR_OPEN   1     /* for a job; 0 done, else PRE_* */
#define PR_STRIP  2     /* p: SYSSTRIP, the page's next: starts; 0 done */
#define PR_BUSY   3     /* 1 the strip is still printing, 0 ended well, -1 not */
#define PR_ABORT  4     /* the strip stopped (PR_BUSY until it is) */
#define PR_CLOSE  5
#define PRE_NONE  1     /* no printer.device, or no driver */
#define PRE_INUSE 2
typedef struct {
    long error, xdpi, ydpi;
    long maxx;                          /* dots across, 0: any */
    long rows;                          /* that it prints at once: a strip has a multiple of them */
} SYSPRINTER;
typedef struct {
    const unsigned char *bits;          /* 4 planes, each row's one after another: the screen's colours */
    long rowbytes, width, rows;         /* rowbytes: of one plane */
    long last;                          /* the page ends with it */
} SYSSTRIP;

/* windows of the machine's programs on Windows' screen */
#define SE_EXPOSE 8     /* a: x | y << 16, b: right | bottom << 16: to paint again */
#define SE_WINS   9     /* AP_WINS: something has changed */
#define AP_WINS   4     /* p: SYSWIN[n]; how many. From the front to the back */
#define AP_WCLOSE 5     /* window n (its serial) asked to close; 0 done */
#define WS_EX_DESKICON 0x20000000UL     /* an icon of the desktop's: not a task for Alt+Tab and the Task List */
#define WS_EX_AMIGA 0x40000000UL        /* a window of ours in such a one's place; its
                                           extra bytes: SYSPLACE */
typedef struct {
    long serial;
    short x, y, cx, cy;                 /* the machine's window, frame and all */
    long framed;                        /* ours has a frame: over it, but not the client area */
} SYSPLACE;
#define AP_WBOX   6     /* window n moved to p: short[4], x, y, cx, cy: as they will be */
typedef struct {
    long serial;
    short x, y, cx, cy;
    short active;
    short z;            /* 1 it has come to the front, 2 gone to the back */
    long drop;          /* AP_SEND's serial for files dropped on it; 0 none */
    short left, top, right, bottom;     /* its borders */
    short flags;        /* 1 it can be moved, 2 sized */
    char text[64];
} SYSWIN;
/* the top-level windows from the first down to the last WS_EX_AMIGA one */
typedef struct {
    long serial;        /* 0: Windows' */
    unsigned short key;
    short x, y, cx, cy;
} SYSCOVER;

struct sysif {
    void *(*mem_pool)(unsigned long *size);         /* the one big pool */
    void *(*mem_alloc)(unsigned long size);         /* the machine's own memory, beside Windows'; zeroed */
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
    long (*exec)(const char *path, const char *args, const char *dir); /* a native program; 0 ok; args "\1PATH\1PATH": files to open */
    void (*exit)(long code);
    void (*flush)(void *p, unsigned long n);        /* code written: caches */
    void (*blit)(const SYSBLIT *b, long n);         /* n blits; the last may still run */
    void (*blit_wait)(void);
    long (*disk)(long op, long drive, long arg, void *buf);
    /* set 0 read, 1 write, 2 a new one, the usual for what it is of (i NULL),
       3 the picture of i->tool's (a path). 0 ok, 2 no icon, else a DOS error */
    long (*icon)(long set, const char *path, SYSICON *i);
    long (*setting)(long what, long a, long b);
    long (*stat)(const char *path, SYSFIND *f);     /* one entry; 0: none */
    /* a copy gets its original's date, comment and protection; 0 done */
    long (*likeness)(const char *from, const char *to);
    long (*setattr)(const char *path, long attr);   /* DOS's bit 1, or SP_SET | the Amiga's; 0 done */
    long (*sound)(long op, const SYSSOUND *s, long arg);
    long (*apps)(long op, long n, void *p, long n2);
    void (*cover)(const SYSCOVER *c, long n);
    long (*printer)(long op, void *p);
};
extern struct sysif *sys;
#endif
