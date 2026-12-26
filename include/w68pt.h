static __inline__ POINT w68_makepoint(DWORD l) { POINT p; p.x = (int)(short)LOWORD(l); p.y = (int)(short)HIWORD(l); return p; }
