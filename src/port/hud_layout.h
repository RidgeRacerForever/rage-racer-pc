#ifndef RAGE_HUD_LAYOUT_H
#define RAGE_HUD_LAYOUT_H
#include "hud_art.h"
typedef struct HudRaceState {
 int visible,replay,fade,countdown,ready,go,finished,wrongWay;
 int position,entrants,lap,laps,recordTime,total,current,lapTimes[6];
 int showTimes,showLimit,timeRemaining,edgeAnchors,splitVisible,splitDelta;
} HudRaceState;
typedef struct HudArtDraw {int art;float x,y,w,h;unsigned color;float alpha;} HudArtDraw;
enum {HUD_DRAW_CAPACITY=192};
/* Pure layout: 720 logical rows; width follows the selected aspect. */
int HudBuildLayout(const HudRaceState *state,float width,HudArtDraw *draws,int capacity);
int PortRaceHudRead(HudRaceState *out);
#endif
