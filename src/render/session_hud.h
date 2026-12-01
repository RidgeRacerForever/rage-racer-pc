#ifndef RAGE_SESSION_HUD_H
#define RAGE_SESSION_HUD_H
#include <stdint.h>
typedef struct RageSessionHud {
    uint64_t revision;
    uint32_t tick,elapsed,countdown;
    int phase,lap,laps,position,entrants,bestLap,wrongWay;
    int lapTimes[6];
    int speed,gear,rpm,redline,manual,total,finished;
    const uint16_t *page,*cluts;
} RageSessionHud;
#endif
