#ifndef RAGE_TRACK_ROUND_H
#define RAGE_TRACK_ROUND_H
#include "track_pack.h"

/* Offline, shared-edge Hermite patches. World coordinates use native Y-up,
 * Z-negative space. Endpoints and all road/physics records remain unchanged. */
typedef struct TrackRoundFrame {
    double tangent[2], weight;
    uint32_t segment;
} TrackRoundFrame;
TrackRoundFrame TrackRoundFrameAt(const Road *road, const double position[3]);
void TrackRoundEdge(const double a[3], const double b[3],
                    TrackRoundFrame fa, TrackRoundFrame fb,
                    double t, double delta[3]);
/* Bit i permits curvature on edge i -> (i+1)%3. A rigid shared edge must
 * remain unset in both faces, including when the other face is not remeshed. */
void TrackRoundPatch(const double p[3][3], const TrackRoundFrame frames[3],
                     const double weights[3], unsigned edgeMask, double result[3]);
#endif
