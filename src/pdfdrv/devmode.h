/* devmode.h - DEVMODE (SDK, Windows 3.1: 68 bytes) for the drivers, which do not see windows.h */
#ifndef DEVMODE_H
#define DEVMODE_H
#ifndef WINAPI
#define WINAPI
#endif
#ifndef DM_ORIENTATION
#pragma pack(push, 1)
typedef struct {
    char dmDeviceName[32];
    WORD dmSpecVersion, dmDriverVersion, dmSize, dmDriverExtra;
    DWORD dmFields;
    short dmOrientation, dmPaperSize, dmPaperLength, dmPaperWidth;
    short dmScale, dmCopies, dmDefaultSource, dmPrintQuality;
    short dmColor, dmDuplex, dmYResolution, dmTTOption;
} DEVMODE;
#pragma pack(pop)
#define DMORIENT_LANDSCAPE 2
#endif
#endif
