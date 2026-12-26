/* mm.h - MMSYSTEM for the Amiga: wave output through Paula (kernel/amiga.c's
   sound()), sndPlaySound with WIN.INI's [sounds], and the mmio functions
   (w16's). No wave input, MIDI or MCI. */
#ifndef MM_H
#define MM_H
#include <windows.h>
#include <mmsystem.h>
#include "dosapi.h"
/* a sound of MMSYSTEM's own, told by snd_done() */
#define CB_SND 0xFFFFFFFFUL
void snd_done(void);
BOOL snd_owns(void);
void snd_stop(void);
#endif
