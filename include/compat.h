/* compat.h - forced include: Open Watcom's 16-bit C seen by m68k gcc -mshort.
   int is 16 bits, pointers are flat 32-bit, longs are big-endian. */
#ifndef W68_COMPAT_H
#define W68_COMPAT_H
#define __far
#define _far
#define far
#define __near
#define _near
#define near
#define __huge
#define _huge
#define huge
#define __pascal
#define _pascal
#define __cdecl
#define _cdecl
#define __loadds
#define __export
#define _export
#define __interrupt
#define __based(x)
#define __W68__ 1
#define _WINDOWS_16_ 1
#endif
#ifndef __ASSEMBLER__
void *memset(void *, int, unsigned long);
void *memcpy(void *, const void *, unsigned long);
void *memmove(void *, const void *, unsigned long);
#endif
#ifndef __ASSEMBLER__
/* files keep the PC's byte order */
static __inline__ unsigned short LE16(unsigned short v) { return (unsigned short)(v << 8 | v >> 8); }
static __inline__ unsigned long LE32(unsigned long v) { return (unsigned long)LE16((unsigned short)v) << 16 | LE16((unsigned short)(v >> 16)); }
static __inline__ void LE16S(void *p, unsigned short n) { unsigned short *w = (unsigned short *)p; while (n--) *w = LE16(*w), w++; }
static __inline__ void LE32S(void *p, unsigned short n) { unsigned long *w = (unsigned long *)p; while (n--) *w = LE32(*w), w++; }
/* a DIB's headers between the file's order and the machine's */
static __inline__ void LE_BMFH(void *p) { unsigned char *b = (unsigned char *)p; LE16S(b, 1); LE32S(b + 2, 1); LE16S(b + 6, 2); LE32S(b + 10, 1); }
static __inline__ void LE_BMIH(void *p) { unsigned char *b = (unsigned char *)p; LE32S(b, 3); LE16S(b + 12, 2); LE32S(b + 16, 6); }
#endif
#if defined(W68_APP) && !defined(__ASSEMBLER__)
/* near pointers of a program: offsets in its data segment, 64K-aligned */
extern unsigned char *w68_dsbase;
static __inline__ void *NP0(unsigned short h) { return h ? w68_dsbase + h : (void *)0; }
#endif
