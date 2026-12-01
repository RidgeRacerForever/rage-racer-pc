#include "tunnel_lights.h"
#include "render_instance_transform.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

int RenderTunnelLightSource(uint32_t assetKey, RenderAssetSet assetSet) {
    const uint32_t bank = assetKey & 0xffffu;
    const RenderAssetSet expected = (assetKey & RAGE_WORLD_MODEL_KEY)
        ? RAGE_RENDER_ASSET_COURSE : RAGE_RENDER_ASSET_TERRAIN;
    if (assetSet != expected || bank < 88) return 0;
    const unsigned course = (bank - 88) % 8;
    if (expected == RAGE_RENDER_ASSET_COURSE)
        return bank <= 132 && (course == 0 || course == 2 || course == 4);
    return bank <= 128 && course == 0;
}

int RenderTunnelMaterial(uint32_t assetKey, RenderAssetSet assetSet,
                         uint32_t material) {
    if (!RenderTunnelLightSource(assetKey, assetSet) || material == UINT32_MAX) return -1;
    const int world = (assetKey & RAGE_WORLD_MODEL_KEY) != 0;
    assetKey &= 0xffffu;
    unsigned id = material & RAGE_RUNTIME_MATERIAL_INDEX_MASK;
    if (world) {
        /* The same two ceiling atlases are stored in different image slots
         * in each route's world mesh. Both track pages use the same UVs. */
        static const unsigned rock[] = {20, 26, 8};
        const unsigned city[] = {assetKey < 104 ? 43u : 44u, assetKey == 90 ? 61u : 62u, 66u};
        const unsigned route = ((assetKey - 88) % 8) / 2;
        if (id == rock[route]) return 88;
        if (id == city[route]) return 120;
        return -1;
    }
    if (assetKey == 128) id += 2;
    switch (id) {
    case 88: case 89: case 117: case 118: case 119: case 120:
        return (int)id;
    default: return -1;
    }
}

/* Interpolate the exact lamp centre in this UV triangle. Rounded course mods
 * split these faces: testing the UV triangle avoids guessing a face centre or
 * placing one light per tessellation triangle. */
static int LampPosition(const RageRuntimeVertex v[3], float u, float w,
                         Vec3 *out) {
    float x1 = v[1].uv[0] - v[0].uv[0], y1 = v[1].uv[1] - v[0].uv[1];
    float x2 = v[2].uv[0] - v[0].uv[0], y2 = v[2].uv[1] - v[0].uv[1];
    float x = u - v[0].uv[0], y = w - v[0].uv[1];
    float det = x1 * y2 - x2 * y1;
    if (fabsf(det) < 1e-9f) return 0;
    float b = (x * y2 - x2 * y) / det;
    float c = (x1 * y - x * y1) / det;
    float a = 1 - b - c;
    if (a < -1e-5f || b < -1e-5f || c < -1e-5f) return 0;
    *out = (Vec3){a*v[0].position[0]+b*v[1].position[0]+c*v[2].position[0],
                  a*v[0].position[1]+b*v[1].position[1]+c*v[2].position[1],
                  a*v[0].position[2]+b*v[1].position[2]+c*v[2].position[2]};
    return isfinite(out->x) && isfinite(out->y) && isfinite(out->z);
}

static int AddLamp(RageTunnelLightCache *cache, uint32_t start, Vec3 p) {
    for (uint32_t i = start; i < cache->count; ++i) {
        Vec3 q = cache->positions[i];
        if (fabsf(p.x-q.x)<.1f && fabsf(p.y-q.y)<.1f && fabsf(p.z-q.z)<.1f)
            return 1;
    }
    if (cache->count >= RAGE_TUNNEL_LIGHT_CAPACITY) return 0;
    cache->positions[cache->count++] = p;
    return 1;
}

void RenderTunnelLightsClear(RageTunnelLightCache *cache) {
    if (!cache) return;
    free(cache->offsets);
    memset(cache, 0, sizeof(*cache));
}

int RenderTunnelLightsBuild(RageTunnelLightCache *cache,
                            const RageRuntimeMesh *mesh, uint32_t assetKey) {
    if (!cache) return 0;
    RenderTunnelLightsClear(cache);
    const RenderAssetSet set = (assetKey & RAGE_WORLD_MODEL_KEY)
        ? RAGE_RENDER_ASSET_COURSE : RAGE_RENDER_ASSET_TERRAIN;
    if (!mesh || mesh->meshCount == UINT32_MAX ||
        !RenderTunnelLightSource(assetKey, set)) return 0;
    cache->offsets = calloc((size_t)mesh->meshCount + 1, sizeof(*cache->offsets));
    if (!cache->offsets) return 0;
    for (uint32_t part = 0; part < mesh->meshCount; ++part) {
        uint32_t first, count;
        cache->offsets[part] = cache->count;
        if (!RuntimeMeshRange(mesh, part, &first, &count) || count % 3) goto failed;
        for (uint32_t at = first; at < first + count; at += 3) {
            RageRuntimeVertex v[3];
            for (unsigned k = 0; k < 3; ++k) {
                uint32_t index;
                if (!RuntimeMeshIndex(mesh, at+k, &index) ||
                    !RuntimeMeshVertex(mesh, index, &v[k])) goto failed;
            }
            int material = RenderTunnelMaterial(assetKey, set,
                                                v[0].material);
            if (material != 88 && material != 120) continue;
            if (RenderTunnelMaterial(assetKey, set, v[1].material) != material ||
                RenderTunnelMaterial(assetKey, set, v[2].material) != material)
                continue;
            float ax=v[1].position[0]-v[0].position[0], ay=v[1].position[1]-v[0].position[1], az=v[1].position[2]-v[0].position[2];
            float bx=v[2].position[0]-v[0].position[0], by=v[2].position[1]-v[0].position[1], bz=v[2].position[2]-v[0].position[2];
            float nx=ay*bz-az*by, ny=az*bx-ax*bz, nz=ax*by-ay*bx;
            /* The source can wind either way; reject walls and trim, rather
             * than letting their reused atlas fragments illuminate outdoors. */
            if (ny*ny < .36f*(nx*nx+ny*ny+nz*nz)) continue;
            unsigned rows = material == 120 ? 8u : 1u;
            for (unsigned row = 0; row < rows; ++row) for (unsigned side = 0; side < 2; ++side) {
                float u = material == 120 ? (side ? 236.0f : 20.0f) : (side ? 176.0f : 144.0f);
                float w = material == 120 ? 16.0f+32.0f*(float)row : 139.0f;
                Vec3 p;
                if (LampPosition(v, u/256, w/256, &p) &&
                    !AddLamp(cache, cache->offsets[part], p)) goto failed;
            }
        }
    }
    cache->offsets[mesh->meshCount] = cache->count;
    cache->source = mesh->bytes;
    cache->assetKey = assetKey;
    cache->partCount = mesh->meshCount;
    return 1;
failed:
    RenderTunnelLightsClear(cache);
    return 0;
}

unsigned RenderTunnelLightsSelect(const RageTunnelLightCache *cache,
                                  const RenderWorld *world,
                                  SpotLight out[RAGE_TUNNEL_VISIBLE_LIGHTS]) {
    if (!cache || !cache->source || !world || !world->hasCamera || !out) return 0;
    unsigned count = 0;
    float distances[RAGE_TUNNEL_VISIBLE_LIGHTS];
    float nearestExcluded = INFINITY;
    for (uint32_t i = 0; i < world->instanceCount; ++i) {
        const RenderMeshInstance *instance = &world->instances[i];
        if (instance->assetSet != (cache->assetKey & RAGE_WORLD_MODEL_KEY ? RAGE_RENDER_ASSET_COURSE : RAGE_RENDER_ASSET_TERRAIN) ||
            instance->assetKey != cache->assetKey || instance->mesh >= cache->partCount ||
            instance->pass != RAGE_RENDER_PASS_MAIN ||
            (instance->flags & RAGE_RENDER_INSTANCE_SHADOW_ONLY)) continue;
        uint32_t first = cache->offsets[instance->mesh];
        uint32_t end = cache->offsets[instance->mesh + 1];
        if (first == end) continue;
        RenderInstanceTransform transform = RenderPrepareInstanceTransform(&instance->transform);
        for (uint32_t j = first; j < end; ++j) {
            Vec3 p = RenderTransformInstancePoint(&transform, cache->positions[j]);
            p.y -= 2; /* In front of the ceiling, never inside its surface. */
            Vec3 eye = world->camera.transform.position;
            float dx=p.x-eye.x, dy=p.y-eye.y, dz=p.z-eye.z;
            float distance = dx*dx+dy*dy+dz*dz;
            if (!isfinite(distance) || distance >= 1100.0f*1100.0f ||
                distance >= nearestExcluded) continue;
            unsigned at = 0;
            while (at < count && distances[at] <= distance) ++at;
            /* Identical instances in a submitted view must not double energy. */
            int duplicate = 0;
            for (unsigned k = 0; k < count; ++k)
                if (fabsf(p.x-out[k].position.x)<.1f && fabsf(p.y-out[k].position.y)<.1f &&
                    fabsf(p.z-out[k].position.z)<.1f) duplicate = 1;
            if (duplicate) continue;
            if (at >= RAGE_TUNNEL_VISIBLE_LIGHTS) {
                nearestExcluded = fminf(nearestExcluded, distance);
                continue;
            }
            if (count == RAGE_TUNNEL_VISIBLE_LIGHTS)
                nearestExcluded = fminf(nearestExcluded, distances[count-1]);
            if (count < RAGE_TUNNEL_VISIBLE_LIGHTS) ++count;
            for (unsigned k = count-1; k > at; --k) {
                distances[k]=distances[k-1]; out[k]=out[k-1];
            }
            distances[at] = distance;
            out[at] = (SpotLight){.position=p, .direction={0,-1,0}, .range=700,
                .outerCos=.08f, .innerCos=.65f};
        }
    }
    /* As the camera passes two rows, the eighth and ninth fixtures switch
     * places. Both must be dark at the crossing to avoid a step in irradiance. */
    const float cutoff = sqrtf(nearestExcluded);
    for (unsigned i=0; i<count; ++i) {
        float distance = sqrtf(distances[i]);
        float fade = fminf(1, (1100-distance)/450);
        float handoff = fmaxf(0, fminf(1, (cutoff-distance)/64));
        fade *= fade*(3-2*fade);
        fade *= handoff*handoff*(3-2*handoff);
        out[i].color = (Vec3){3.0f*fade,1.9f*fade,.16f*fade};
    }
    return count;
}
