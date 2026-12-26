/* snd.c - sndPlaySound: a file, a memory image or a [sounds] key of
   WIN.INI ("file,description"), as w16's (SystemDefault when a sound is
   missing); and what MessageBeep plays. */
#include "mm.h"

static BOOL owns;                       /* the device is ours */
static HWAVEOUT hwo;
static WAVEHDR hdr;
static HGLOBAL block;
static volatile BOOL ended;

BOOL snd_owns(void) { return owns; }

static void close_it(void)
{
    if (owns) {
        waveOutUnprepareHeader(hwo, &hdr, sizeof hdr);
        waveOutClose(hwo);
        owns = FALSE;
    }
    if (block) {
        GlobalUnlock(block);
        GlobalFree(block);
        block = 0;
    }
}
void snd_done(void) { ended = TRUE; }
void snd_stop(void)
{
    if (owns)
        waveOutReset(hwo);
    close_it();
}
/* after an event of the machine */
void snd_event(void)
{
    if (owns && ended)
        close_it();
}

static BOOL is4(const BYTE *p, const char *t) { return p[0] == t[0] && p[1] == t[1] && p[2] == t[2] && p[3] == t[3]; }
static DWORD le4(const BYTE *p) { return p[0] | (DWORD)p[1] << 8 | (DWORD)p[2] << 16 | (DWORD)p[3] << 24; }
static WORD le2(const BYTE *p) { return p[0] | (WORD)p[1] << 8; }
static BOOL parse(const BYTE *p, DWORD len, PCMWAVEFORMAT *f, const BYTE **data, DWORD *dlen)
{
    DWORD at = 12, n;
    BOOL fmt = FALSE;
    *data = NULL;
    if (len < 12 || !is4(p, "RIFF") || !is4(p + 8, "WAVE"))
        return FALSE;
    while (at + 8 <= len) {
        const BYTE *c = p + at;
        n = le4(c + 4);
        if (n > len - at - 8)
            n = len - at - 8;
        if (is4(c, "fmt ") && n >= 16) {
            f->wf.wFormatTag = le2(c + 8), f->wf.nChannels = le2(c + 10);
            f->wf.nSamplesPerSec = le4(c + 12), f->wf.nAvgBytesPerSec = le4(c + 16);
            f->wf.nBlockAlign = le2(c + 20), f->wBitsPerSample = le2(c + 22);
            fmt = TRUE;
        } else if (is4(c, "data") && !*data)
            *data = c + 8, *dlen = n;
        at += 8 + ((n + 1) & ~1UL);
    }
    return fmt && *data;
}

static BOOL start(const BYTE *image, DWORD len, UINT flags)
{
    PCMWAVEFORMAT f;
    const BYTE *data;
    DWORD n;
    if (!parse(image, len, &f, &data, &n))
        return FALSE;
    if (waveOutOpen(&hwo, (UINT)WAVE_MAPPER, &f.wf, CB_SND, 0, 0))
        return FALSE;
    owns = TRUE;
    ended = FALSE;
    memset(&hdr, 0, sizeof hdr);
    hdr.lpData = (LPSTR)data, hdr.dwBufferLength = n;
    waveOutPrepareHeader(hwo, &hdr, sizeof hdr);
    if (flags & SND_LOOP)
        hdr.dwFlags |= WHDR_BEGINLOOP | WHDR_ENDLOOP, hdr.dwLoops = 0xFFFFFFFFUL;
    waveOutWrite(hwo, &hdr, sizeof hdr);
    if (ended && !k_sys()->sound(SO_POS, NULL, 0)) {        /* the channels are not free */
        close_it();
        return FALSE;
    }
    return TRUE;
}

static BOOL play_name(LPCSTR name, UINT flags)
{
    char v[260], *s, *e;
    OFSTRUCT of;
    HFILE f;
    LONG n;
    BYTE *p;
    if (GetProfileString("sounds", name, "", v, sizeof v)) {
        for (s = v; *s == ' '; s++)
            ;
        for (e = s; *e && *e != ','; e++)
            ;
        while (e > s && e[-1] == ' ')
            e--;
        *e = 0;
        if (!*s)
            return FALSE;
        name = s;
    }
    f = OpenFile(name, &of, OF_READ | OF_SHARE_DENY_NONE);
    if (f == HFILE_ERROR)
        return FALSE;
    n = _llseek(f, 0, 2);
    _llseek(f, 0, 0);
    block = n > 44 ? GlobalAlloc(GMEM_MOVEABLE | GMEM_SHARE, n) : 0;
    p = block ? (BYTE *)GlobalLock(block) : NULL;
    if (!p || _hread(f, p, n) != n || !start(p, n, flags)) {
        _lclose(f);
        close_it();
        return FALSE;
    }
    _lclose(f);
    return TRUE;
}

BOOL WINAPI sndPlaySound(LPCSTR name, UINT flags)
{
    BOOL r;
    if (!waveOutGetNumDevs())
        return FALSE;
    if (!name || (!(flags & SND_MEMORY) && !*name)) {
        snd_stop();
        return TRUE;
    }
    if ((flags & SND_LOOP) && !(flags & SND_ASYNC))
        return FALSE;
    snd_event();
    if ((flags & SND_NOSTOP) && owns)
        return FALSE;
    snd_stop();
    if (flags & SND_MEMORY)
        r = start((const BYTE *)name, le4((const BYTE *)name + 4) + 8, flags);
    else {
        r = play_name(name, flags);
        if (!r && !(flags & SND_NODEFAULT))
            r = play_name("SystemDefault", flags);
    }
    if (r && !(flags & SND_ASYNC)) {
        while (owns && !ended)
            Yield();
        snd_event();
    }
    return r;
}

/* MessageBeep(type), when Beep=yes. FALSE: no sound for it, or the
   channels are an Amiga program's. A program that plays is left alone */
BOOL snd_beep(UINT type)
{
    static const char *const names[] = { "SystemDefault", "SystemHand", "SystemQuestion", "SystemExclamation", "SystemAsterisk" };
    UINT k = (type >> 4) & 15;
    HWAVEOUT h;
    if (type == 0xFFFF || k > 4)
        k = 0;
    if (!waveOutGetNumDevs())
        return FALSE;
    return sndPlaySound(names[k], SND_ASYNC | (k ? 0 : SND_NODEFAULT));
}

/* as Windows starts and ends */
void snd_boot(void)
{
    int v = GetPrivateProfileInt("Amiga", "SoundVolume", 64, "SYSTEM.INI");
    k_sys()->sound(SO_VOLUME, NULL, v);
    sndPlaySound("SystemStart", SND_ASYNC | SND_NODEFAULT);
}
void snd_exit(void)
{
    DWORD t = GetTickCount();
    if (sndPlaySound("SystemExit", SND_ASYNC | SND_NODEFAULT))
        while (k_sys()->sound(SO_BUSY, NULL, 0) && GetTickCount() - t < 5000)
            k_sys()->wait(50);
    snd_stop();
}
