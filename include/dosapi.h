/* dosapi.h - the DOS calls w16's programs made with INT 21h, as functions. */
#ifndef DOSAPI_H
#define DOSAPI_H
#include "sysif.h"
#pragma pack(push, 1)
typedef struct {
    BYTE reserved[21];
    BYTE attr;
    WORD time, date;
    DWORD size;
    char name[13];
} DOSFIND;
#pragma pack(pop)
int dos_lasterr(void);
LPCSTR drive_cwd(char d);
WORD dos_getdrive(void);
void dos_setdrive(WORD d);
WORD dos_chdir(LPCSTR p);
WORD dos_getcwd(WORD drive, LPSTR b);
void *dos_getdta(void);
void dos_setdta(void *p);
WORD dos_findfirst(LPCSTR spec, WORD attr);
WORD dos_findnext(void);
WORD k_getattr(LPCSTR name, SYSFIND *f);
WORD dos_unlink(LPCSTR n);
WORD dos_rename(LPCSTR a, LPCSTR b);
WORD dos_mkdir(LPCSTR n);
WORD dos_rmdir(LPCSTR n);
void dos_now(long t[7]);
WORD dos_hm(void), dos_sec(void), dos_year(void), dos_md(void);
BYTE dos_wday(void);
int k_icmp(LPCSTR a, LPCSTR b);
int lstrcmp_exact(LPCSTR a, LPCSTR b);
void k_files_close(HTASK t);
void task_exit(int code);
HINSTANCE WinExec_first(LPSTR s);
HGLOBAL GlobalHandlePtr(const void *p);
HRSRC k_nth_resource(HINSTANCE h, LPCSTR type, WORD n, WORD *id);
HGLOBAL g_alloc64(DWORD size);
void g_task_gone(HTASK t);
void mem_init(void);
void k_screen_size(long w, long h);
HINSTANCE k_task_inst(HTASK h);
void k_log(const char *s);
void k_logx(const char *s, DWORD v);
#ifndef W68_LH
#define W68_LH
BOOL lh_init(WORD sel, WORD start, WORD end);
#endif
#endif
#ifndef DOSAPI2_H
#define DOSAPI2_H
struct sysif *k_sys(void);
HINSTANCE k_resfile(LPCSTR path);
/* the bytes of a Workbench .info file: a 32 x 32 icon, or NULL */
HICON amiga_icon_mem(HINSTANCE inst, const BYTE *f, DWORD size);
void k_resfile_free(HINSTANCE h);
WORD dos_free(WORD drive, DWORD *total, DWORD *free_);
WORD dos_label(WORD drive, LPSTR b);
WORD dos_setattr(LPCSTR n, WORD a);
WORD dos_ftime(LPCSTR n, WORD *date, WORD *time);
void full_path(LPCSTR p, LPSTR out);
BOOL long_path(LPCSTR p, LPSTR out, int size);
LPSTR cmd_unquote(LPSTR cmd);           /* crt/appmain.c */
extern void *mk_fp(WORD sel, WORD off);
WORD seg_limit(WORD sel);
#endif
