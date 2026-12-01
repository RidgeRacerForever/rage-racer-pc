#ifndef RAGE_CONSOLE_SETTINGS_H
#define RAGE_CONSOLE_SETTINGS_H
#include "console_ui.h"
static inline ConsoleRect PauseConfirmationBounds(void){return (ConsoleRect){400,258,480,204};}
static inline ConsoleRect PauseConfirmButton(int i){return (ConsoleRect){433+212*i,386,202,43};}
void ConsoleConfirmation(ConsoleCanvas *c,const char *title,const char *message,const char *left,const char *right,int choice);
void ConsolePauseConfirmation(ConsoleCanvas *c,int restart,int choice);
void ConsoleSettingsLayout(int w,int h,OverlayLayout *out);
void ConsolePaintSettings(OverlaySurface *surface,const OverlayModel *model);
void ConsoleSettingsPointer(OverlayModel *model,float x,float y,int click,unsigned now);
#endif
