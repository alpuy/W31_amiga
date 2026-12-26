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
