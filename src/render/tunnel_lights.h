#ifndef RAGE_TUNNEL_LIGHTS_H
#define RAGE_TUNNEL_LIGHTS_H

#include "render_world.h"
#include "rmesh.h"

enum {
    RAGE_TUNNEL_LIGHT_CAPACITY = 512,
    RAGE_TUNNEL_VISIBLE_LIGHTS = 8,
};

/* Local positions are derived once from the actual imported/modded ceiling
 * UVs. Only source identity and part ranges are cached, never world transforms. */
typedef struct RageTunnelLightCache {
    const void *source;
    uint32_t assetKey, partCount, count;
    uint32_t *offsets;
    Vec3 positions[RAGE_TUNNEL_LIGHT_CAPACITY];
} RageTunnelLightCache;
/* Zero-initialize before the first build. Clear when retiring the source mesh. */
void RenderTunnelLightsClear(RageTunnelLightCache *cache);

/* Canonical private atlas slots in the cooked track banks; -1 otherwise. */
int RenderTunnelLightSource(uint32_t assetKey, RenderAssetSet assetSet);
int RenderTunnelMaterial(uint32_t assetKey, RenderAssetSet assetSet,
                         uint32_t material);
int RenderTunnelLightsBuild(RageTunnelLightCache *cache,
                            const RageRuntimeMesh *mesh, uint32_t assetKey);
unsigned RenderTunnelLightsSelect(const RageTunnelLightCache *cache,
                                  const RenderWorld *world,
                                  SpotLight out[RAGE_TUNNEL_VISIBLE_LIGHTS]);

#endif
