/* cddos.c - the dialogs' DOS calls, on KERNEL's (dosapi.h). */
#include <windows.h>
#include "dosapi.h"
#include "dosname.h"
static int last;
int cd_err(void) { return last; }
int cd_getdrive(void) { return dos_getdrive(); }
void cd_setdrive(int d) { dos_setdrive(d); }
BOOL cd_chdir(LPCSTR p)
{
    char b[260];
    int i = 0, n;
    last = dos_chdir(p);
    if (!last)
        return TRUE;
    /* too long, perhaps: by DOS's names */
    while (*p && i < 180) {
        char c[260];
        if (*p == '\\' || *p == ':') {
            b[i++] = *p++;
            continue;
        }
        for (n = 0; *p && *p != '\\' && *p != ':' && n < 107; )
            c[n++] = *p++;
        c[n] = 0;
        if (c[0] == '.')
            lstrcpy(b + i, c);
        else
            dosname(c, b + i);
        i += lstrlen(b + i);
    }
    b[i] = 0;
    return (last = dos_chdir(b)) == 0;
}
/* each name of a path that is DOS's own in lower case, as 3.1 shows them;
   the others as they are */
void cd_pretty(LPSTR s)
{
    while (*s) {
        char c[260], a[16];
        LPSTR p = s;
        int n = 0;
        while (*s && *s != '\\' && *s != ':' && n < 107)
            c[n++] = *s++;
        c[n] = 0;
        dosname(c, a);
        for (n = 0; c[n] && c[n] == a[n]; n++)
            ;
        if (*s == ':' || c[n] == a[n])
            for (; p < s; p++)
                if (*p >= 'A' && *p <= 'Z')
                    *p += 32;
        if (*s)
            s++;
    }
}

BOOL cd_getcwd(int d, LPSTR b)
{
    if (d && !GetDriveType(d - 1)) { last = 15; return FALSE; }
    last = 0;
    dos_getcwd(d, b);
    return TRUE;
}
typedef struct { WORD h, want; char pat[80]; BYTE attr; char name[108], dos[13]; } FOUND;
static BOOL wild(LPCSTR p, LPCSTR s)
{
    for (; *p; p++, s++) {
        if (*p == '*') {
            if (!p[1] || (p[1] == '.' && p[2] == '*' && !p[3]))
                return TRUE;
            if (p[1] == '.' && !p[2]) {     /* names without an extension */
                for (; *s; s++)
                    if (*s == '.')
                        return FALSE;
                return TRUE;
            }
            for (; ; s++) {
                if (wild(p + 1, s))
                    return TRUE;
                if (!*s)
                    return FALSE;
            }
        }
        if (!*s || (*p != '?' && dn_up(*p) != dn_up(*s)))
            return FALSE;
    }
    return !*s;
}
static int match(FOUND *d, SYSFIND *f)
{
    do {
        if (!((WORD)f->attr & 0x16 & ~d->want) && (wild(d->pat, f->real) || wild(d->pat, f->name))) {
            LPCSTR q = f->real;
            while (*q && *q != '\\' && *q != '"' && *q != ':')
                q++;
            d->attr = (BYTE)f->attr;
            lstrcpy(d->dos, f->name);
            lstrcpy(d->name, *q || f->real[0] == '.' ? f->name : f->real);
            return last = 0;
        }
    } while (k_sys()->findnext(d->h, f));
    d->h = 0;
    return last = 18;
}
int cd_findfirst(LPCSTR s, int a, LPVOID dta)
{
    FOUND *d = dta;
    SYSFIND f;
    char p[260];
    int k;
    full_path(s, p);
    if (a == 8) {                       /* the volume's label */
        d->attr = 8;
        return last = dos_label(p[0] - 'A', d->name) || !d->name[0] ? 18 : 0;
    }
    for (k = lstrlen(p); k > 3 && p[k - 1] != '\\'; k--)
        ;
    lstrcpyn(d->pat, p + k, sizeof d->pat);
    p[k > 3 ? k - 1 : k] = 0;
    d->want = a;
    d->h = (WORD)k_sys()->findfirst(p, &f);
    return d->h ? match(d, &f) : (last = 18);
}
int cd_findnext(LPVOID dta)
{
    FOUND *d = dta;
    SYSFIND f;
    if (!d->h || !k_sys()->findnext(d->h, &f)) {
        d->h = 0;
        return last = 18;
    }
    return match(d, &f);
}
int cd_getattr(LPCSTR p) { SYSFIND f; WORD a = k_getattr(p, &f); last = a == 0xFFFF ? 2 : 0; return (int)a; }
int cd_creat_new(LPCSTR p)
{
    HFILE f;
    if (cd_getattr(p) != -1) return last = 80;
    f = _lcreat(p, 0);
    if (f == HFILE_ERROR) return last = 5;
    _lclose(f);
    return last = 0;
}
void cd_delete(LPCSTR p) { dos_unlink(p); }
int cd_open_test(LPCSTR p, int m)
{
    HFILE f = _lopen(p, m & 3);
    if (f == HFILE_ERROR) return last = 2;
    _lclose(f);
    return last = 0;
}
