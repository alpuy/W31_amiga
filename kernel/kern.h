#ifndef KERN_H
#define KERN_H
#include <windows.h>
#include "sysif.h"

/* ---- global memory: handles are 8000h + 4 n, so none is ever a real
   address's high word; mk_fp takes either kind of "selector" ---- */
typedef struct {
    unsigned char *p;           /* NULL: free slot */
    DWORD size;
    WORD flags, lock;
    HANDLE owner;
    WORD res;                   /* a resource's use count */
} GENT;
extern GENT *gtab;
#define H_IDX(h)   (((WORD)(h) & 0x7FFC) >> 2)
#define IS_H(h)    ((WORD)(h) & 0x8000)
void *mk_fp(WORD sel, WORD off);
GENT *g_ent(HGLOBAL h);

/* ---- modules ---- */
typedef struct {
    WORD type, id;
    DWORD tname, name;          /* offsets of strings in the table, or 0 */
    DWORD off, size;
    HGLOBAL h;                  /* loaded */
} RENT;
typedef void (*VPROC)(void);
typedef struct { const char *name; VPROC fn; WORD mod, ord; } APIENT;
typedef struct MOD {
    struct MOD *next;
    char name[16];
    char path[260];
    HMODULE hmod;
    HINSTANCE hinst;            /* a library's */
    WORD usage, isapp, ninst;
    WORD expver;
    unsigned char *rtab;        /* the resource table */
    RENT *res;
    WORD nres;
    DWORD resbase;
    unsigned char *image;       /* a loaded library's code */
    DWORD imgsize;
    WORD apimod;                /* its number in the API table, 0 none */
} MOD;
extern MOD *mods;
MOD *mod_find(LPCSTR name);
MOD *mod_of(HANDLE h);

/* a program's image starts with this (app start-up, crt/appstart.S) */
typedef struct {
    WORD jump[2];
    char magic[4];              /* "W68A" */
    DWORD bss, bss_end;
    int (*start)(HINSTANCE, HINSTANCE, LPSTR, int);
    const VPROC **api;
    WORD *ds;                   /* its data segment's selector, base */
    unsigned char **dsbase;
    WORD expver, flags, stack, heap;
} APPHDR;

/* ---- tasks ---- */
typedef struct TASK {
    struct TASK *next;
    HTASK h;
    unsigned char *sp;
    unsigned char *stack;
    DWORD stacksize;
    WORD hq;
    FARPROC signal;
    short events;
    WORD dead;
    MOD *mod;
    HINSTANCE hinst;
    WORD ds;
    WORD errmode;
    char cwd[130];
    char cmd[400];
    int show;
    unsigned char *image;
    DWORD imgsize;
    APPHDR *hdr;
    HINSTANCE hprev;
} TASK;
extern TASK *cur, *tasks;
void kernel_poll(void);
void reschedule(void);
void full_path(LPCSTR p, LPSTR out);

FARPROC k_own_proc(FARPROC f);
void class_rebase(unsigned char *from, DWORD size, unsigned char *to);  /* USER */
void k_log(const char *s);
void k_logx(const char *s, DWORD v);
void k_fatal(const char *s);
void bcopy_(const void *s, void *d, DWORD n);
void bzero_(void *d, DWORD n);
#endif
