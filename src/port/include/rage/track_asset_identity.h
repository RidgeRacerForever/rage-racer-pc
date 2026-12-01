#ifndef RAGE_PORT_TRACK_ASSET_IDENTITY_H
#define RAGE_PORT_TRACK_ASSET_IDENTITY_H

#include <stdint.h>

/* Keep the renderer tied to the track pack that is actually resident.  Some
 * scenes, notably the Grand Prix prologue, change g_CourseIndex after loading
 * their assets. */
static inline int TrackIsRetailWorld(uint32_t bank) {
    return bank >= 88 && bank <= 134 && !(bank & 1) && bank != 94 && bank != 102;
}
void TrackAssetIdentitySet(int asset);
void TrackAssetIdentityInvalidate(void);
uint32_t TrackAssetIdentityResolve(uint32_t fallback);
uint64_t TrackAssetIdentityRevision(void);

#endif
