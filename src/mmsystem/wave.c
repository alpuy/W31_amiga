/* wave.c - waveOut*: one device, a program at a time. The blocks of a
   program play one after another; 16-bit samples have their low byte
   first, as in a WAV file. */
#include "mm.h"

#define HWO 0x4157
static struct {
    BOOL open, playing, paused;
    HTASK task;
    DWORD cb, inst, flags;
    WAVEFORMAT f;
    int bits;
    LPWAVEHDR first, last;
    DWORD done;                         /* the frames of the blocks that ended */
    DWORD skip;                         /* of the first block, before a pause */
} w;
static DWORD volume = 0xFFFFFFFFUL;

static void tell(UINT msg, DWORD p)
{
    if (w.cb == CB_SND) {
        if (msg == MM_WOM_DONE)
            snd_done();
        return;
    }
    switch (w.flags & CALLBACK_TYPEMASK) {
    case CALLBACK_WINDOW:
        PostMessage((HWND)(WORD)w.cb, msg, HWO, p);
        break;
    case CALLBACK_TASK:
        PostAppMessage((HTASK)(WORD)w.cb, msg, HWO, p);
        break;
    case CALLBACK_FUNCTION:
        ((LPDRVCALLBACK)w.cb)((HDRVR)HWO, msg, w.inst, p, 0);
        break;
    }
}

static DWORD frames(LPWAVEHDR h) { return h->dwBufferLength / w.f.nBlockAlign; }
static BOOL loops(LPWAVEHDR h) { return (h->dwFlags & (WHDR_BEGINLOOP | WHDR_ENDLOOP)) == (WHDR_BEGINLOOP | WHDR_ENDLOOP); }

static void head_done(void)
{
    LPWAVEHDR h = w.first;
    w.first = h->lpNext;
    if (!w.first)
        w.last = NULL;
    h->lpNext = NULL;
    h->dwFlags = (h->dwFlags & ~WHDR_INQUEUE) | WHDR_DONE;
    w.done += frames(h);
    w.skip = 0;
    tell(MM_WOM_DONE, (DWORD)h);
}

/* the first block started; one that cannot play ends at once */
static BOOL next(void)
{
    BOOL ok = TRUE;
    while (w.open && w.first && !w.playing && !w.paused) {
        SYSSOUND s;
        LPWAVEHDR h = w.first;
        s.data = (const unsigned char *)h->lpData + w.skip * w.f.nBlockAlign;
        s.frames = frames(h) - w.skip;
        s.rate = w.f.nSamplesPerSec;
        s.chans = w.f.nChannels;
        s.bits = w.bits;
        s.loops = !loops(h) ? 1 : h->dwLoops > 0x7FFFFFFFUL ? 0 : h->dwLoops ? h->dwLoops : 1;
        if (!k_sys()->sound(SO_PLAY, &s, 0))
            w.playing = TRUE;
        else {
            ok = FALSE;
            head_done();
        }
    }
    return ok;
}

/* the machine: a sound has ended (the kernel's events) */
void wave_event(void)
{
    if (!w.open || !w.playing || k_sys()->sound(SO_BUSY, NULL, 0))
        return;
    w.playing = FALSE;
    head_done();
    next();
}
/* a task has ended with the device open: its memory goes */
void wave_task_gone(HTASK t)
{
    if (w.open && w.task == t && w.cb != CB_SND) {
        k_sys()->sound(SO_STOP, NULL, 0);
        w.open = w.playing = FALSE;
        w.first = w.last = NULL;
    }
}

UINT WINAPI waveOutGetNumDevs(void) { return k_sys()->sound(SO_CAPS, NULL, 0) ? 1 : 0; }
UINT WINAPI waveOutGetDevCaps(UINT id, WAVEOUTCAPS FAR *c, UINT n)
{
    WAVEOUTCAPS a;
    if (id && id != (UINT)WAVE_MAPPER)
        return MMSYSERR_BADDEVICEID;
    memset(&a, 0, sizeof a);
    a.vDriverVersion = 0x0100;
    lstrcpy(a.szPname, "Amiga Paula");
    a.dwFormats = 0xFFF;                /* 11 to 44 kHz, 8 and 16 bits, mono and stereo */
    a.wChannels = 2;
    a.dwSupport = WAVECAPS_VOLUME;
    memcpy(c, &a, n < sizeof a ? n : sizeof a);
    return 0;
}

UINT WINAPI waveOutOpen(HWAVEOUT FAR *ph, UINT id, const WAVEFORMAT FAR *f, DWORD cb, DWORD inst, DWORD flags)
{
    int bits;
    if (!waveOutGetNumDevs())
        return MMSYSERR_NODRIVER;
    if (id && id != (UINT)WAVE_MAPPER)
        return MMSYSERR_BADDEVICEID;
    bits = ((const PCMWAVEFORMAT FAR *)f)->wBitsPerSample;
    if (f->wFormatTag != WAVE_FORMAT_PCM || (bits != 8 && bits != 16) || (f->nChannels != 1 && f->nChannels != 2) ||
        f->nSamplesPerSec < 2000 || f->nSamplesPerSec > 48000UL || f->nBlockAlign != f->nChannels * bits / 8)
        return WAVERR_BADFORMAT;
    if (flags & WAVE_FORMAT_QUERY)
        return 0;
    if (w.open && snd_owns())           /* a system sound gives way */
        snd_stop();
    if (w.open)
        return MMSYSERR_ALLOCATED;
    memset(&w, 0, sizeof w);
    w.open = TRUE, w.task = GetCurrentTask();
    w.cb = cb, w.inst = inst, w.flags = flags, w.f = *f, w.bits = bits;
    if (ph)
        *ph = (HWAVEOUT)HWO;
    tell(MM_WOM_OPEN, 0);
    return 0;
}
#define VALID(h) if ((WORD)(h) != HWO || !w.open) return MMSYSERR_INVALHANDLE
UINT WINAPI waveOutClose(HWAVEOUT h)
{
    VALID(h);
    if (w.first)
        return WAVERR_STILLPLAYING;
    w.open = FALSE;
    tell(MM_WOM_CLOSE, 0);
    return 0;
}
UINT WINAPI waveOutPrepareHeader(HWAVEOUT h, WAVEHDR FAR *p, UINT n)
{
    VALID(h);
    p->dwFlags |= WHDR_PREPARED;
    return 0;
}
UINT WINAPI waveOutUnprepareHeader(HWAVEOUT h, WAVEHDR FAR *p, UINT n)
{
    VALID(h);
    if (p->dwFlags & WHDR_INQUEUE)
        return WAVERR_STILLPLAYING;
    p->dwFlags &= ~WHDR_PREPARED;
    return 0;
}
UINT WINAPI waveOutWrite(HWAVEOUT h, WAVEHDR FAR *p, UINT n)
{
    VALID(h);
    if (!(p->dwFlags & WHDR_PREPARED))
        return WAVERR_UNPREPARED;
    if (p->dwFlags & WHDR_INQUEUE)
        return WAVERR_STILLPLAYING;
    p->dwFlags = (p->dwFlags & ~WHDR_DONE) | WHDR_INQUEUE;
    p->lpNext = NULL;
    if (w.last)
        w.last->lpNext = p;
    else
        w.first = p;
    w.last = p;
    next();
    return 0;
}
UINT WINAPI waveOutPause(HWAVEOUT h)
{
    VALID(h);
    w.paused = TRUE;
    if (w.playing) {
        DWORD at = k_sys()->sound(SO_POS, NULL, 0), all = frames(w.first) - w.skip;
        k_sys()->sound(SO_STOP, NULL, 0);
        w.playing = FALSE;
        if (all)
            w.skip += at % all;
    }
    return 0;
}
UINT WINAPI waveOutRestart(HWAVEOUT h) { VALID(h); w.paused = FALSE; next(); return 0; }
UINT WINAPI waveOutReset(HWAVEOUT h)
{
    VALID(h);
    k_sys()->sound(SO_STOP, NULL, 0);
    w.playing = w.paused = FALSE;
    while (w.first)
        head_done();
    w.done = 0;
    return 0;
}
UINT WINAPI waveOutBreakLoop(HWAVEOUT h)
{
    VALID(h);
    if (w.playing && loops(w.first)) {
        k_sys()->sound(SO_STOP, NULL, 0);
        w.playing = FALSE;
        head_done();
        next();
    }
    return 0;
}
UINT WINAPI waveOutGetPosition(HWAVEOUT h, MMTIME FAR *t, UINT n)
{
    DWORD at;
    VALID(h);
    at = w.done + w.skip + (w.playing ? k_sys()->sound(SO_POS, NULL, 0) : 0);
    if (t->wType == TIME_MS)
        t->u.ms = at / w.f.nSamplesPerSec * 1000 + at % w.f.nSamplesPerSec * 1000 / w.f.nSamplesPerSec;
    else if (t->wType == TIME_SAMPLES)
        t->u.sample = at;
    else
        t->wType = TIME_BYTES, t->u.cb = at * w.f.nBlockAlign;
    return 0;
}
UINT WINAPI waveOutGetVolume(UINT id, DWORD FAR *v) { *v = volume; return 0; }
UINT WINAPI waveOutSetVolume(UINT id, DWORD v)
{
    volume = v;
    k_sys()->sound(SO_VOLUME, NULL, ((v & 0xFFFF) + 1) >> 10);
    return 0;
}
UINT WINAPI waveOutGetID(HWAVEOUT h, UINT FAR *id) { VALID(h); *id = 0; return 0; }
UINT WINAPI waveOutGetPitch(HWAVEOUT h, DWORD FAR *p) { return MMSYSERR_NOTSUPPORTED; }
UINT WINAPI waveOutSetPitch(HWAVEOUT h, DWORD p) { return MMSYSERR_NOTSUPPORTED; }
UINT WINAPI waveOutGetPlaybackRate(HWAVEOUT h, DWORD FAR *p) { return MMSYSERR_NOTSUPPORTED; }
UINT WINAPI waveOutSetPlaybackRate(HWAVEOUT h, DWORD p) { return MMSYSERR_NOTSUPPORTED; }
UINT WINAPI waveOutGetErrorText(UINT e, LPSTR b, UINT n)
{
    lstrcpyn(b, !e ? "The specified command was carried out." : e == MMSYSERR_ALLOCATED ? "The sound device is in use by another program." :
             e == WAVERR_BADFORMAT ? "This sound's format cannot be played." : "The sound cannot be played.", n);
    return 0;
}
DWORD WINAPI waveOutMessage(HWAVEOUT h, UINT m, DWORD a, DWORD b) { return MMSYSERR_NOTSUPPORTED; }

/* no input: the Amiga has no microphone */
UINT WINAPI waveInGetNumDevs(void) { return 0; }
UINT WINAPI waveInOpen(HWAVEIN FAR *h, UINT id, const WAVEFORMAT FAR *f, DWORD c, DWORD i, DWORD fl) { return MMSYSERR_BADDEVICEID; }
UINT WINAPI waveInClose(HWAVEIN h) { return MMSYSERR_INVALHANDLE; }
UINT WINAPI waveInPrepareHeader(HWAVEIN h, WAVEHDR FAR *p, UINT n) { return MMSYSERR_INVALHANDLE; }
UINT WINAPI waveInUnprepareHeader(HWAVEIN h, WAVEHDR FAR *p, UINT n) { return MMSYSERR_INVALHANDLE; }
UINT WINAPI waveInAddBuffer(HWAVEIN h, WAVEHDR FAR *p, UINT n) { return MMSYSERR_INVALHANDLE; }
UINT WINAPI waveInStart(HWAVEIN h) { return MMSYSERR_INVALHANDLE; }
UINT WINAPI waveInStop(HWAVEIN h) { return MMSYSERR_INVALHANDLE; }
UINT WINAPI waveInReset(HWAVEIN h) { return MMSYSERR_INVALHANDLE; }
UINT WINAPI waveInGetPosition(HWAVEIN h, MMTIME FAR *t, UINT n) { return MMSYSERR_INVALHANDLE; }

WORD WINAPI mmsystemGetVersion(void) { return 0x0101; }
DWORD WINAPI timeGetTime(void) { return GetTickCount(); }
UINT WINAPI joyGetNumDevs(void) { return 0; }
UINT WINAPI midiOutGetNumDevs(void) { return 0; }
UINT WINAPI midiInGetNumDevs(void) { return 0; }
UINT WINAPI auxGetNumDevs(void) { return 0; }
