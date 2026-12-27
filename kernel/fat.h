/* fat.h - PC floppies (FAT12, with Windows 95's long names) over whole
   tracks. fat.c knows nothing of the machine: whoever uses it (amiga.c;
   test/fattest.c on a PC) gives the tracks, the time and the memory. */
#ifndef FAT_H
#define FAT_H
#ifdef __m68k__
typedef unsigned long FU; typedef long FL;
#else
typedef unsigned int FU; typedef int FL;
#endif
typedef unsigned char FB;
#define FAT_H0   0x70000000L            /* files' handles, from here */
#define FAT_F0   0x100                  /* fat_findfirst's */
#define FAT_SPT  18                     /* sectors a track, at the most */

/* given: a track (cylinder * 2 + side) of spt sectors. Reading answers a bit
   for each good sector; writing (checked) 0, or not */
extern FU fat_rdtrack(int d, int track, int spt, FB *buf);
extern int fat_wrtrack(int d, int track, int spt, const FB *buf);
extern int fat_canwrite(int d);
extern void fat_now(FU *date, FU *time);
extern FB *fat_mem(FU n);

typedef struct { char name[14], real[108]; FU size, attr, date, time; } FATENT;

int fat_mount(int d);                   /* 1: a PC disk; else nothing of it is kept */
void fat_umount(int d);                 /* it is gone, with what was not written */
int fat_dirty(int d);                   /* something is still to be written */
int fat_flush(int d);                   /* 0, or it could not be */
int fat_spt(int d);
int fat_heads(int d);
FU fat_serial(int d);
int fat_gen(int d);                      /* another number each time a disk is mounted */
/* paths: \DIR\FILE. Errors: DOS's (2, 3, 5, 80, 112), or -1 for a handle */
FL fat_open(int d, const char *p, int create);
FL fat_close(FL h);
FL fat_read(FL h, void *b, FL n);
FL fat_write(FL h, const void *b, FL n);
FL fat_seek(FL h, FL o, int how);
int fat_unlink(int d, const char *p);
int fat_rename(int d, const char *a, const char *b);
int fat_mkdir(int d, const char *p);
int fat_rmdir(int d, const char *p);
int fat_stat(int d, const char *p, FATENT *e);
FL fat_findfirst(int d, const char *dir, FATENT *e);
int fat_findnext(FL h, FATENT *e);
void fat_findclose(FL h);
int fat_dirnext(int d, const char *dir, FU *at, FATENT *e);      /* from *at (0 the first), no handle */
int fat_setsize(FL h, FL n);            /* 0, or not (full) */
int fat_setattr(int d, const char *p, FU attr);
int fat_setdate(int d, const char *p, FU date, FU time);
void fat_volume(int d, char *label, FU *total, FU *free_);
int fat_label(int d, const char *s);
/* the first sectors of a new disk, written as tracks: 0 done */
int fat_init(int d, int spt, const char *label);
#endif
