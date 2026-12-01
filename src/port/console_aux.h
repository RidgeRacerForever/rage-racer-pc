#ifndef RAGE_CONSOLE_AUX_H
#define RAGE_CONSOLE_AUX_H
#include "overlay_raster.h"
int PortConsoleAuxNameActive(void);
void PortConsoleAuxText(const char *text);
int PortConsoleAuxActive(void);
unsigned PortConsoleAuxRevision(void);
int PortConsoleResultPlace(void);
int PortConsoleAuxPaint(OverlaySurface *surface);
void PortConsoleAuxBeforeUpdate(void);
void PortConsoleAuxPointer(float x,float y,int click);
void PortConsoleAuxBack(void);
#endif
