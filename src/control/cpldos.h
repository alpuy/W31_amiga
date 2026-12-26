/* cpldos.h - the clock for the Date/Time and International applets */
#include "sysif.h"
struct sysif *k_sys(void);
WORD dos_hm(void), dos_sec(void), dos_year(void), dos_md(void);
#define dos_date() ((DWORD)MAKELONG(dos_md(), dos_year()))
#define dos_time() ((DWORD)MAKELONG(dos_sec(), dos_hm()))
