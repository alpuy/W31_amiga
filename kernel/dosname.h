/* dosname.h - an AmigaDOS name as DOS has it: 8.3, others as
   "ABCD~hh.EXT", hh from the name. The kernel, the test host and File
   Manager's long names go by the same. o: 13 characters. */
#ifndef DOSNAME_H
#define DOSNAME_H
static int dn_up(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
static int dn_ok(int c)
{
    const char *bad = " \"*+,./:;<=>?[\\]|";
    if (((c | 32) >= 'a' && (c | 32) <= 'z') || (c >= '0' && c <= '9'))
        return 1;
    if (c < 33 || c == 127)
        return 0;
    while (*bad)
        if (*bad++ == c)
            return 0;
    return 1;
}
static void dosname(const char *s, char *o)
{
    long n = 0, dot = -1, i, k, ok = 1;
    unsigned short h = 0;
    for (i = 0; s[i]; i++, n++) {
        if (s[i] == '.')
            dot = i;
        h = (unsigned short)(h * 33 + (unsigned char)dn_up(s[i]));
    }
    if (dot == 0)
        dot = -1;
    k = dot < 0 ? n : dot;
    if (k > 8 || (dot >= 0 && (n - dot - 1 > 3 || n - dot - 1 == 0)))
        ok = 0;
    for (i = 0; i < n; i++)
        if (i != dot && !dn_ok((unsigned char)s[i]))
            ok = 0;
    if (ok) {
        for (i = 0; i < n; i++)
            o[i] = dn_up(s[i]);
        o[n] = 0;
        return;
    }
    for (i = 0, n = 0; i < k && n < 5; i++)
        if (dn_ok((unsigned char)s[i]))
            o[n++] = dn_up(s[i]);
    h ^= h >> 8;
    o[n++] = '~', o[n++] = "0123456789ABCDEF"[(h >> 4) & 15], o[n++] = "0123456789ABCDEF"[h & 15];
    if (dot >= 0) {
        o[n++] = '.';
        for (i = dot + 1, k = 0; s[i] && k < 3; i++)
            if (dn_ok((unsigned char)s[i]))
                o[n++] = dn_up(s[i]), k++;
        if (!k)
            n--;
    }
    o[n] = 0;
}
#endif
