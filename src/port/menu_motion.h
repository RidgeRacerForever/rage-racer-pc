#ifndef RAGE_MENU_MOTION_H
#define RAGE_MENU_MOTION_H
#include <stdint.h>
typedef struct MenuMotion {unsigned key,previous;uint64_t start;unsigned duration;int direction,initialized;float travel;} MenuMotion;
typedef struct MenuMotionFrame {float incomingX,outgoingX,incomingAlpha,outgoingAlpha;int active;} MenuMotionFrame;
/* A new destination cancels the old visual route, never gameplay/input. */
int MenuMotionObserve(MenuMotion *motion,unsigned key,uint64_t now,int back,int fast,int reduced);
void MenuMotionSetDrawer(MenuMotion *motion,int fast,int reduced);
MenuMotionFrame MenuMotionRead(const MenuMotion *motion,uint64_t now,int reduced);
float MenuMedalReveal(uint64_t elapsed,int fast,int reduced);
int MenuMotionReduced(int configuredDefault);
void MenuMotionSetReduced(int enabled);
#endif
