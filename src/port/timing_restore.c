#include <math.h>

#include "timing_control.h"
#include "content/region_profile.h"

RageTimingStandard TimingStandardForRegion(const char *region) {
    return RageRegionByName(region)->baseHz == 60
               ? RAGE_TIMING_NTSC
               : RAGE_TIMING_PAL;
}

/* Whether the platform's frame time has drifted off the standard the game was
 * started in. It resets itself to the NTSC figure when it creates its video
 * device, which happens after the standard is chosen and again on display mode
 * changes, so this is asked every frame. The one microsecond of slack keeps
 * the platform's own rounding from triggering a restore, which would reset its
 * drift compensation continuously. */
int TimingNeedsRestore(double currentFrameTimeUs, int baseHz) {
    double wanted;

    if (!isfinite(currentFrameTimeUs) || currentFrameTimeUs <= 0.0 ||
        baseHz <= 0) {
        return 0;
    }
    wanted = 1000000.0 / (double)baseHz;
    return currentFrameTimeUs > wanted + 1.0 || currentFrameTimeUs < wanted - 1.0;
}

uint64_t TimingNextRaceField(uint64_t previous, uint64_t now) {
    const uint64_t period = 1000000000u / RACE_PHYSICS_HZ;
    if (!previous) return now + period;
    uint64_t next = previous + period;
    /* After a long stall start a new cadence without a burst of catch-up ticks. */
    if (now >= next + period) return now;
    return next;
}
