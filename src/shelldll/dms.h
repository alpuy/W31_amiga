/* dms.h - .DMS disk images (dms.c) */
#define DMS_BUF     33024
#define DMS_BAD     (-1)
#define DMS_LOCKED  (-2)                /* a password */
#define DMS_FILES   (-3)                /* files, not a disk */
#define DMS_MEMORY  (-4)
long dms_start(HFILE f);
int dms_next(HFILE f, int *n, BYTE **p, WORD len);
void dms_end(void);
