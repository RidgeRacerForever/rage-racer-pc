#include "game/angle.h"
#include "game/car_track_internal.h"

static CarRoadSampler s_roadSampler;
static CarRoadWidths s_roadWidths;
int SampleCarMeshHeight(s32 x, s32 z, s32 referenceY, s32 *height) {
    s32 dx, dz;
    return s_roadSampler && s_roadSampler(x, z, referenceY, height, &dx, &dz);
}

void SetCarRoadSampler(CarRoadSampler sampler, CarRoadWidths widths) {
    s_roadSampler = sampler;
    s_roadWidths = widths;
}
void SampleCarMeshWidths(GameCarRuntime *car, CarTrackWork *work, s32 lateral, s32 referenceY) {
    if (s_roadWidths)
        s_roadWidths(car->x, car->z, referenceY, lateral, work->heading, &work->leftHalfWidth,
                     &work->rightHalfWidth);
}

void SampleCarMeshPose(GameCarRuntime *car, CarTrackWork *work, int applyHeight) {
    s32 y, gradientX, gradientZ;
    if (!s_roadSampler || !s_roadSampler(car->x, car->z, car->y, &y, &gradientX, &gradientZ))
        return;
    if (applyHeight)
        car->y = y;
    s32 cosine = rcos(work->heading), sine = rsin(work->heading);
    s32 along = (s32)(((int64_t)gradientX * cosine + (int64_t)gradientZ * sine) / 4096);
    s32 across = (s32)(((int64_t)gradientZ * cosine - (int64_t)gradientX * sine) / 4096);
    work->surfacePitch = WrapSigned16(Atan2(4096, -along));
    work->camberAngle = WrapSigned16(Atan2(4096, across));
    work->crossSlope = WrapSigned16(across / 32);
}
