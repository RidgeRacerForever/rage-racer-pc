#include "model.h"
const OnlineView *OnlineViewState(void) { static const OnlineView inactive; return &inactive; }
#include "online.h"
void OnlineOpen(void){}
void OnlineOpenLobby(void){}
int OnlineActive(void){return 0;}
int OnlineRaceActive(void){return 0;}
int OnlineReplayActive(void){return 0;}
void OnlineGarageDrag(float dx,float dy){(void)dx;(void)dy;}
void OnlineGarageAngles(float *yaw,float *pitch){*yaw=*pitch=0;}
int OnlineGaragePaint(int *first,int *second){*first=*second=-1;return 0;}
int OnlineGarageVariant(void){return -1;}
int OnlinePanelOpen(void){return 0;}
void OnlineTick(void){}
void OnlineSampleInput(void){}
int OnlineEvent(const SDL_Event*e,SDL_Window*w){(void)e;(void)w;return 0;}
int OnlinePaint(OverlaySurface*s,int w,int h,OverlayLayout*l){(void)s;(void)w;(void)h;(void)l;return 0;}
void OnlineShutdown(void){}
void OnlineSmokeTick(void){}
