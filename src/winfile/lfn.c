/**
 * @file lfn.c
 * @brief File Manager's file functions, with the Amiga's own names.
 *
 * On a PC these are DOS's, or a network driver's long file names (w16's
 * lfn.c, whose interface this keeps). Here every drive has long names: they
 * go straight to the machine's file functions (sysif.h), which take the
 * real names and the DOS ones ("MICAR~3F.TXT") alike. Windows' own programs
 * are given the DOS names: alias_path.
 *
 * A name that a path or a list of names cannot hold (one with a backslash
 * or a quote, or that begins with a dot, as Workbench's .backdrop) goes by
 * its DOS name here too.
 */
#include "winfile.h"
#include "sysif.h"
#include "dosname.h"
extern struct sysif *k_sys(void);

void lfn_init(HINSTANCE driver) { (void)driver; }
void lfn_forget(void) {}
BOOL lfn_drive(int drive) { return drive >= 0 && drive <= 25; }
BOOL lfn_path(LPCSTR path) { return path[0] && path[1] == ':'; }

/** @brief Whether a name is one that DOS cannot have, or not all in
 *  capitals: it is shown as it is. */
BOOL lfn_name(LPCSTR name)
{
    char t[16];
    LPCSTR p = t;
    dosname(name, t);
    while (*p && *p == *name)
        p++, name++;
    return *p != *name;
}

/** @brief The longest path, its end included. */
int fs_maxpath(LPCSTR path)
{
    (void)path;
    return 240;
}

/** @brief A path with DOS's names only, for Windows' programs.
 *  @param out PATHLEN characters (may be path itself) */
LPSTR alias_path(LPCSTR path, LPSTR out)
{
    char b[PATHLEN], c[PATHLEN];
    int i = 0, n;
    LPCSTR p = path;
    if (p[0] && p[1] == ':')
        b[i++] = *p++, b[i++] = *p++;
    while (*p) {
        if (*p == '\\') {
            b[i++] = *p++;
            continue;
        }
        for (n = 0; *p && *p != '\\'; )
            c[n++] = *p++;
        c[n] = 0;
        dosname(c, b + i);              /* never longer than the name, or 12 */
        i += s_len(b + i);
    }
    b[i] = 0;
    s_cpy(out, b, PATHLEN);
    return out;
}

/* ---- finding files ---- */

static SYSFIND found;                   /* the last entry: FINDBUF.name points
                                           there until the next call */

static BOOL wild(LPCSTR p, LPCSTR s)
{
    for (; *p; p++, s++) {
        if (*p == '*') {
            while (p[1] == '*')
                p++;
            if (!p[1])
                return TRUE;
            if (p[1] == '.' && (!p[2] || (p[2] == '*' && !p[3]))) {
                /* "*." only names without an extension, "*.*" all */
                if (p[2])
                    return TRUE;
                for (; *s; s++)
                    if (*s == '.')
                        return FALSE;
                return TRUE;
            }
            for (; *s; s++)
                if (wild(p + 1, s))
                    return TRUE;
            return FALSE;
        }
        if (!*s || (*p != '?' && dn_up(*p) != dn_up(*s)))
            return FALSE;
    }
    return !*s;
}

static void take(FINDBUF FAR *f)
{
    LPCSTR p;
    f->attr = (BYTE)found.attr;
    f->time = (WORD)found.time;
    f->date = (WORD)found.date;
    f->size = found.size;
    f->name = found.real;
    if (found.real[0] == '.')
        f->name = found.name;
    for (p = found.real; *p; p++)
        if (*p == '\\' || *p == '"' || *p == ':')
            f->name = found.name;
}

/* found or one after it: what was asked for */
static int next_match(FINDBUF FAR *f)
{
    do {
        if (!((WORD)found.attr & (ATTR_HS | ATTR_DIR) & ~f->want) &&
            (wild(f->pat, found.real) || wild(f->pat, found.name))) {
            take(f);
            return 0;
        }
    } while (k_sys()->findnext(f->h, &found));
    f->h = 0;
    return -1;
}

int fs_findnext(FINDBUF FAR *f)
{
    if (!f->h)
        return -1;
    if (!k_sys()->findnext(f->h, &found)) {
        f->h = 0;
        return -1;
    }
    return next_match(f);
}

/** @brief The first match. @return 0, or not 0: none. What it found is to
 *  be read to the end with fs_findnext, or given up with fs_findclose. */
int fs_findfirst(LPCSTR spec, int attr, FINDBUF FAR *f)
{
    char dir[PATHLEN];
    int k = s_len(spec);
    while (k > 0 && spec[k - 1] != '\\')
        k--;
    s_cpy(f->pat, spec + k, sizeof f->pat);
    s_cpy(dir, spec, PATHLEN);
    dir[k > 3 ? k - 1 : k] = 0;
    f->want = attr;
    f->h = (WORD)k_sys()->findfirst(dir, &found);
    return f->h ? next_match(f) : -1;
}

/** @brief A search given up before its end. */
void fs_findclose(FINDBUF FAR *f)
{
    if (f->h)
        k_sys()->findclose(f->h);
    f->h = 0;
}

/** @brief What a file or directory's entry says. @return 0, or not 0: none */
int fs_stat(LPCSTR path, FINDBUF FAR *f)
{
    f->h = 0;
    if (!k_sys()->stat(path, &found))
        return -1;
    take(f);
    return 0;
}

void path_upper(LPSTR path) { (void)path; }

/* ---- the others: 0 or not ---- */

int fs_getattr(LPCSTR path)
{
    SYSFIND s;
    return k_sys()->stat(path, &s) ? (int)s.attr : -1;
}

int fs_setattr(LPCSTR path, int attr) { return dos_setattr(path, attr); }
int fs_unlink(LPCSTR path) { return (int)k_sys()->unlink(path); }
long fs_getprot(LPCSTR path)
{
    SYSFIND s;
    return k_sys()->stat(path, &s) ? (long)s.prot : -1;
}
int fs_setprot(LPCSTR path, long prot) { return (int)k_sys()->setattr(path, SP_SET | (prot & 0xFF)); }
int fs_mkdir(LPCSTR path) { return (int)k_sys()->mkdir(path); }
int fs_rmdir(LPCSTR path) { return (int)k_sys()->rmdir(path); }
int fs_rename(LPCSTR from, LPCSTR to) { return (int)k_sys()->rename(from, to); }

/** @brief A file's copy. @return 1 made, 0 failed */
int lfn_copy(LPCSTR from, LPCSTR to)
{
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, 32768L);
    LPBYTE b;
    long in, out, n;
    BOOL ok = FALSE;
    if (!h)
        return 0;
    b = (LPBYTE)GlobalLock(h);
    in = k_sys()->open(from, 0);
    out = in == -1 ? -1 : k_sys()->open(to, 3);
    if (out != -1) {
        while ((n = k_sys()->read(in, b, 32768L)) > 0)
            if (k_sys()->write(out, b, n) != n)
                break;
        ok = n == 0;
        k_sys()->close(out);
        if (!ok)
            k_sys()->unlink(to);
    }
    if (in != -1)
        k_sys()->close(in);
    if (ok)
        k_sys()->likeness(from, to);    /* its date, comment, protection */
    GlobalUnlock(h);
    GlobalFree(h);
    return ok;
}

BOOL lfn_label(int drive, LPSTR out) { (void)drive; (void)out; return FALSE; }
