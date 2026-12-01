#ifndef RAGE_AUTHORED_CAR_LOD_H
#define RAGE_AUTHORED_CAR_LOD_H
#include "render_world.h"
#include <math.h>

/* These authored banks reserve the unused modern shadow-plate slot (1) for
 * the distant body and wheel slots 4/5 for a simpler front/rear assembly. */
static inline int AuthoredCarHasLod(const RenderMeshInstance *body) {
    return body && body->assetSet==RAGE_RENDER_ASSET_MODEL_BANK &&
        !(body->flags&RAGE_SESSION_INSTANCE) &&
        (body->assetKey==68 || body->assetKey==66 || (((body->assetKey>=10 && body->assetKey<=36) || (body->assetKey>=38 && body->assetKey<=72)) && !(body->assetKey&1u)));
}
static inline float AuthoredCarCameraDistanceSquared(Vec3 a,Vec3 b) {
    float x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;return x*x+y*y+z*z;
}
typedef int (*AuthoredCarLodAvailable)(const RenderMeshInstance *body);
/* A partial external replacement must not borrow another car's distant body
 * or select the original shadow plate. All six assembly slots are required. */
static inline int AuthoredCarLodSourcesAvailable(unsigned overrides,
                                                int embedded, int raw) {
    return overrides ? overrides == 0x3fu : embedded && !raw;
}
static inline void AuthoredCarSelectAvailableLod(RenderWorld *world,
                                                AuthoredCarLodAvailable available) {
    if(!world || !world->hasCamera)return;
    for(uint32_t i=0;i<world->instanceCount;i++) {
        RenderMeshInstance *body=&world->instances[i];
        if(body->component || body->mesh>1 || !AuthoredCarHasLod(body))continue;
        if(available && !available(body))continue;
        float distance=AuthoredCarCameraDistanceSquared(body->transform.position,world->camera.transform.position);
        if(world->mirrorActive && world->hasMirrorCamera)
            distance=fminf(distance,AuthoredCarCameraDistanceSquared(body->transform.position,world->mirrorCamera.transform.position));
        int far=isfinite(distance) && distance>350.0f*350.0f;
        body->mesh=far?1:0;
        for(uint32_t j=0;j<world->instanceCount;j++) {
            RenderMeshInstance *part=&world->instances[j];
            if(part->entity!=body->entity || part->assetKey!=body->assetKey ||
               part->assetSet!=body->assetSet || part->pass!=body->pass ||
               part->component<2 || part->component>4)continue;
            uint32_t rear=part->mesh&1u;
            part->mesh=far?4u+rear:(part->mesh>=12?12u:2u)+rear;
        }
    }
}
static inline void AuthoredCarSelectLod(RenderWorld *world) {
    AuthoredCarSelectAvailableLod(world, 0);
}
#endif
