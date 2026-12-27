/* stress.c - regions and local heaps at random, for tools/stress.sh: the
   regions' sums must be the same from one build to the next, and the heap's
   blocks keep what was written in them */
#include <windows.h>
static DWORD seed;
static int rnd(int n) { seed = seed * 1103515245UL + 12345; return (int)((seed >> 16) % n); }
static DWORD sum;
static void add(DWORD v) { sum = (sum << 5 | sum >> 27) ^ v; }
static HRGN r[12];
static HLOCAL h[200];
static WORD sz[200];
static BYTE tag[200];
static BOOL good(int i)
{
    BYTE *p = (BYTE *)LocalLock(h[i]);
    WORD k;
    BOOL ok = p != NULL;
    for (k = 0; ok && k < sz[i]; k++)
        ok = p[k] == tag[i];
    LocalUnlock(h[i]);
    return ok;
}
static void fill(int i)
{
    BYTE *p = (BYTE *)LocalLock(h[i]);
    WORD k;
    tag[i] = (BYTE)rnd(255);
    for (k = 0; k < sz[i]; k++)
        p[k] = tag[i];
    LocalUnlock(h[i]);
}
int PASCAL WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    char t[100];
    int i, a, b, c, bad = 0, none = 0;
    HDC dc = CreateDC("DISPLAY", NULL, NULL, NULL);
    seed = GetPrivateProfileInt("Bench", "Seed", 1, "system.ini");
    for (i = 0; i < 12; i++)
        r[i] = CreateRectRgn(rnd(300), rnd(300), 300 + rnd(300), 300 + rnd(150));
    for (i = 0; i < 6000; i++) {
        RECT q;
        a = rnd(12), b = rnd(12), c = rnd(12);
        switch (rnd(9)) {
        case 0: { int x = rnd(600), y = rnd(400); SetRectRgn(r[a], x, y, x + rnd(200) - 10, y + rnd(200) - 10); break; }
        case 1: OffsetRgn(r[a], rnd(41) - 20, rnd(41) - 20); break;
        case 2: SelectClipRgn(dc, r[a]); add(IntersectClipRect(dc, rnd(300), rnd(300), 200 + rnd(300), 200 + rnd(200))); break;
        case 3: add(ExcludeClipRect(dc, rnd(600), rnd(400), rnd(640), rnd(480))); break;
        case 4: add(GetClipBox(dc, &q)); add(q.left), add(q.top), add(q.right), add(q.bottom); break;
        default: add(CombineRgn(r[a], r[b], rnd(3) ? r[c] : r[a], rnd(5) + 1)); break;
        }
        add(GetRgnBox(r[a], &q)); add(q.left), add(q.top), add(q.right), add(q.bottom);
        add(EqualRgn(r[a], r[b]));
        for (b = 0; b < 4; b++)
            add(PtInRegion(r[a], rnd(640), rnd(480)));
        add(RectVisible(dc, &q));
    }
    DeleteDC(dc);
    for (i = 0; i < 30000; i++) {
        a = rnd(200);
        if (h[a] && !good(a))
            bad++;
        if (!h[a]) {
            sz[a] = rnd(4) ? rnd(90) + 1 : rnd(900) + 1;
            if ((h[a] = LocalAlloc(rnd(2) ? LMEM_MOVEABLE : LMEM_FIXED, sz[a])) != 0) fill(a);
            else none++;
        } else if (rnd(3)) {
            if (LocalFree(h[a])) bad++;
            h[a] = 0;
        } else {
            WORD n = rnd(400) + 1;
            HLOCAL q = LocalReAlloc(h[a], n, LMEM_MOVEABLE);
            if (q) h[a] = q, sz[a] = min(sz[a], n), bad += !good(a), sz[a] = n, fill(a);
        }
    }
    for (a = 0; a < 200; a++)
        if (h[a]) bad += !good(a), LocalFree(h[a]);
    h[0] = LocalAlloc(LMEM_FIXED, 40000U);      /* all in one piece again */
    wsprintf(t, "STRESS regions %08lX heap bad %d refused %d whole %d\r\n", sum, bad, none, h[0] != 0);
    OutputDebugString(t);
    ExitWindows(0, 0);
    return 0;
}
