/* moddata.c - a module's data segment and the Local* and *Atom functions on
   it; compiled once for each module (MODNAME), its names made local. */
#include <windows.h>
WORD w68_ds;
unsigned char *w68_dsbase;
WORD lh_alloc(WORD, UINT, UINT), lh_realloc(WORD, WORD, UINT, UINT), lh_free(WORD, WORD), lh_lock(WORD, WORD);
WORD lh_deref(WORD, WORD), lh_handleof(WORD, WORD);
BOOL lh_unlock(WORD, WORD);
UINT lh_size(WORD, WORD), lh_flags(WORD, WORD), lh_countfree(WORD), at_name(WORD, ATOM, LPSTR, int);
ATOM at_add(WORD, LPCSTR), at_find(WORD, LPCSTR), at_delete(WORD, ATOM);
BOOL at_init(WORD, int), lh_init(WORD, WORD, WORD);
HLOCAL at_handle(WORD, ATOM);
#define CAT2(a, b) a##b
#define CAT(a, b) CAT2(a, b)
WORD w68_hinst;
void CAT(MODNAME, _setds)(WORD ds, HINSTANCE h)
{
    w68_ds = ds;
    w68_dsbase = mk_fp(ds, 0);
    w68_hinst = h;
}
#ifdef W68_NPLOCK
#define DS w68_ds
#define NEARP(o) ((o) ? (void *)((unsigned char *)mk_fp(DS, 0) + (o)) : (void *)0)
#else
#define DS w68_ds
#define NEARP(o) ((o) ? (void *)(w68_dsbase + (o)) : (void *)0)
#endif
HLOCAL WINAPI LocalAlloc(UINT f, UINT n) { return lh_alloc(DS, f, n); }
HLOCAL WINAPI LocalReAlloc(HLOCAL h, UINT n, UINT f) { return lh_realloc(DS, h, n, f); }
HLOCAL WINAPI LocalFree(HLOCAL h) { return lh_free(DS, h); }
UINT WINAPI LocalSize(HLOCAL h) { return lh_size(DS, h); }
UINT WINAPI LocalFlags(HLOCAL h) { return lh_flags(DS, h); }
void NEAR *WINAPI LocalLock(HLOCAL h) { return NEARP(lh_lock(DS, h)); }
BOOL WINAPI LocalUnlock(HLOCAL h) { return lh_unlock(DS, h); }
HLOCAL WINAPI LocalHandle(void NEAR *p) { return lh_handleof(DS, (WORD)((unsigned char *)p - (unsigned char *)mk_fp(DS, 0))); }
UINT WINAPI LocalCompact(UINT n) { return lh_countfree(DS); }
UINT WINAPI LocalShrink(HLOCAL h, UINT n) { return 0; }
ATOM WINAPI AddAtom(LPCSTR s) { return at_add(DS, s); }
ATOM WINAPI FindAtom(LPCSTR s) { return at_find(DS, s); }
ATOM WINAPI DeleteAtom(ATOM a) { return at_delete(DS, a); }
UINT WINAPI GetAtomName(ATOM a, LPSTR b, int n) { return at_name(DS, a, b, n); }
HLOCAL WINAPI GetAtomHandle(ATOM a) { return at_handle(DS, a); }
BOOL WINAPI InitAtomTable(int n) { return at_init(DS, n); }
BOOL lh_shrink(WORD, UINT);
UINT lh_heapsize(WORD);
WORD WINAPI K_LOCALCOUNTFREE(void) { return lh_countfree(DS); }
WORD WINAPI K_LOCALHEAPSIZE(void) { return lh_heapsize(DS); }
