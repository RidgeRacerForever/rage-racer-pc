#ifndef RAGE_TIMING_CONTROL_H
#define RAGE_TIMING_CONTROL_H

#include <stdint.h>

enum { RACE_PHYSICS_HZ = 60 };

typedef enum RageTimingStandard {
    RAGE_TIMING_PAL = 0,
    RAGE_TIMING_NTSC = 1
} RageTimingStandard;

void TimingInit(void);

/* Re-apply the standard after the platform has created its video device. */
void TimingApply(void);

/* Whether a measured frame time has drifted off the standard enough to restore.
 * A frame time of zero means nothing has been measured yet. */
int TimingNeedsRestore(double currentFrameTimeUs, int baseHz);
/* Canonical profile name (PAL/NTSC-U/NTSC-J); unknown names default to PAL. */
RageTimingStandard TimingStandardForRegion(const char *region);
void TimingSetStandard(RageTimingStandard standard);
int TimingBaseHz(void);
uint64_t TimingNextRaceField(uint64_t previous, uint64_t now);

#endif
