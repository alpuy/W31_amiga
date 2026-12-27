#ifndef MFM_H
#define MFM_H
#include "fat.h"
/* n bytes read into the sectors of cylinder cyl; a bit for each good one */
FU mfm_decode(const FB *raw, FU n, int cyl, int spt, FB *out);
void mfm_encode(FB *raw, FU n, int cyl, int side, int spt, const FB *in);
#endif
