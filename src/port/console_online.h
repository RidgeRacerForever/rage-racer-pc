#ifndef RAGE_CONSOLE_ONLINE_H
#define RAGE_CONSOLE_ONLINE_H
#include "console_ui.h"
#include "online/model.h"
static inline ConsoleRect ConsoleOnlineSwatch(ConsoleRect box,int i){return (ConsoleRect){box.x+(i%9)*33,box.y+47+(i/9)*33,28,28};}
static inline ConsoleRect OnlineGarageArrow(int dir){return (ConsoleRect){dir<0?360:1180,365,42,48};}
static inline ConsoleRect OnlineChatPanel(const OnlineView *v){
    return v->screen==OS_CHAT?(ConsoleRect){62,164,1144,432}:(ConsoleRect){768,184,458,408};
}
ConsoleRect ConsoleOnlineRow(const OnlineView *v,int row);
int ConsoleOnlineChoices(const OnlineRow *row,const char *const **names,int *value);
int ConsoleOnlineAdjustable(OnlineAction action);
void ConsolePaintOnline(OverlaySurface *s,const OnlineView *v);
#endif
