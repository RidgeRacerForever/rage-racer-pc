#include "modern_material_uniform.h"
#include "render/tunnel_lights.h"
#include "render/car_lamps.h"
#include "render/authored_car_surface.h"

#include <string.h>

void ModernMaterialUniformBuild(const RageRenderMaterial *material,
                                int allowClearcoat, ModernMaterialUniform *out) {
    memset(out, 0, sizeof(*out));
    memcpy(out->baseColor, material->baseColorFactor, sizeof(out->baseColor));
    memcpy(out->emissiveAndShading, material->emissiveFactor,
           sizeof(material->emissiveFactor));
    out->emissiveAndShading[3] = material->shading == RAGE_RENDER_MATERIAL_SHADING_LIT ? 1.0f :
        material->shading == RAGE_RENDER_MATERIAL_SHADING_UNLIT ? 0.0f : -1.0f;
    out->surface[0] = material->roughness;
    out->surface[1] = material->metallic;
    out->surface[2] = (float)material->alphaMode;
    out->surface[3] = (float)allowClearcoat;
}

void ModernMaterialUniformLamps(const RenderMeshInstance *body,
                               uint32_t material, ModernMaterialUniform *out) {
    const Lamp *lamps;
    unsigned surface = material / RAGE_CAR_SURFACE_RUNTIME_STRIDE;
    if (surface == RAGE_CAR_SURFACE_PAINT || surface == RAGE_CAR_SURFACE_COATED_PAINT || surface == RAGE_CAR_SURFACE_LAMP_LENS)
        material %= RAGE_CAR_SURFACE_RUNTIME_STRIDE;
    unsigned count = CarLamps(body, &lamps), output = 0;
    for (unsigned i = 0; i < count && output < 8; i++) {
        if (lamps[i].material != material) continue;
        int duplicate = 0;
        for (unsigned j = 0; j < i; j++) {
            if (lamps[j].material == material && lamps[j].kind == lamps[i].kind &&
                lamps[j].round == lamps[i].round &&
                memcmp(lamps[j].bounds, lamps[i].bounds, sizeof(lamps[i].bounds)) == 0)
                duplicate = 1;
        }
        if (duplicate) continue;
        float strength = CarLampIntensity(&body->lamps, lamps[i].kind);
        for (int j = 0; j < 4; j++)
            out->lamps[output].bounds[j] = lamps[i].bounds[j] / 256.0f;
        int front = lamps[i].kind == LAMP_HEAD;
        out->lamps[output].emission[0] = strength * 2.5f;
        out->lamps[output].emission[1] = strength * (front ? 2.35f : 0.025f);
        out->lamps[output].emission[2] = strength * (front ? 2.0f : 0.01f);
        out->lamps[output].emission[3] = (float)lamps[i].round;
        if (front && surface == RAGE_CAR_SURFACE_LAMP_LENS &&
            body->assetSet == RAGE_RENDER_ASSET_MODEL_BANK &&
            (body->assetKey == 66 || body->assetKey == 70 || body->assetKey == 72 || (body->assetKey >= 10 && body->assetKey <= 36) || (body->assetKey >= 38 && body->assetKey <= 64)) && !(body->assetKey & 1)) {
            /* Authored fleet lenses retain optical ribs when illuminated.
             * 5 is a textured circular lens; 2 a textured rounded rectangle. */
            for (int j = 0; j < 3; j++) out->lamps[output].emission[j] *= .32f;
            out->lamps[output].emission[3] = lamps[i].round ? 5.0f : 2.0f;
        } else if (front && surface == RAGE_CAR_SURFACE_LAMP_LENS &&
            body->assetSet == RAGE_RENDER_ASSET_MODEL_BANK && body->assetKey == 68) {
            /* Vainqure's authored lens follows the complete bezel. Light only
             * its inset glass, retaining the ribbed atlas instead of a white slab. */
            int right = lamps[i].position.x < 0;
            /* Measured inside the 1254px HD atlas: the two lenses lean in
             * opposite directions. Their metal rims are not emissive. */
            float left = right ? 400.0f : 49.0f;
            out->lamps[output].bounds[0] = left / 1254.0f;
            out->lamps[output].bounds[1] = 646.0f / 1254.0f;
            out->lamps[output].bounds[2] = (left + 97.0f) / 1254.0f;
            out->lamps[output].bounds[3] = 696.0f / 1254.0f;
            for (int j = 0; j < 3; j++) out->lamps[output].emission[j] *= .32f;
            out->lamps[output].emission[3] = right ? 4.0f : 3.0f;
        } else if (!front && surface == RAGE_CAR_SURFACE_LAMP_LENS &&
                   body->assetSet == RAGE_RENDER_ASSET_MODEL_BANK && body->assetKey == 68) {
            out->lamps[output].bounds[0] = 367.0f / 1254.0f;
            out->lamps[output].bounds[1] = 1090.0f / 1254.0f;
            out->lamps[output].bounds[2] = 395.0f / 1254.0f;
            out->lamps[output].bounds[3] = 1118.0f / 1254.0f;
        }
        output++;
    }
}

void ModernMaterialUniformTunnel(const RageNativeDrawSpan *span,
                                 ModernMaterialUniform *out) {
    int material = RenderTunnelMaterial(span->assetKey, span->assetSet, span->material);
    if (material != 88 && material != 120) return;
    unsigned count = material == 120 ? 8u : 2u;
    for (unsigned i = 0; i < count; ++i) {
        float u = material == 120 ? (i%2 ? 236.0f : 20.0f) : (i ? 176.0f : 144.0f);
        float v = material == 120 ? 16.0f+32.0f*(float)(i/2) : 140.0f;
        float width = material == 120 ? 6.0f : 9.0f;
        float height = material == 120 ? 9.0f : 6.0f;
        out->lamps[i].bounds[0] = (u-width)/256;
        out->lamps[i].bounds[1] = (v-height)/256;
        out->lamps[i].bounds[2] = (u+width)/256;
        out->lamps[i].bounds[3] = (v+height)/256;
        out->lamps[i].emission[0] = .95f;
        out->lamps[i].emission[1] = .68f;
        out->lamps[i].emission[2] = .10f;
        /* Rectangular, luminance-masked diffuser: surrounding concrete and
         * metal stay non-emissive on native and replacement atlases alike. */
        out->lamps[i].emission[3] = 6;
    }
}

void ModernMaterialUniformCar(const RenderWorld *world,
                              const RageNativeDrawSpan *span,
                              ModernMaterialUniform *out) {
    if (span->component != 0 ||
        (span->assetSet != RAGE_RENDER_ASSET_MODEL_BANK &&
         span->assetSet != RAGE_RENDER_ASSET_TRACK_MODEL_BANK_1)) return;
    for (uint32_t i = 0; i < world->instanceCount; ++i) {
        const RenderMeshInstance *body = &world->instances[i];
        /* entity is a material-cache identity; sourceEntity is the car. */
        if (body->entity == span->sourceEntity && body->component == 0 &&
            body->assetKey == span->assetKey && body->assetSet == span->assetSet &&
            body->mesh == span->mesh && body->pass == span->pass) {
            ModernMaterialUniformLamps(body, span->material, out);
            return;
        }
    }
}

int ModernMaterialSurfaceMode(RenderAssetSet assetSet, uint32_t assetKey,
                             uint32_t component, uint32_t material) {
    int vehicle = assetSet == RAGE_RENDER_ASSET_MODEL_BANK ||
                  assetSet == RAGE_RENDER_ASSET_TRACK_MODEL_BANK_1;
    if (!vehicle) return 1;
    unsigned surface = material / RAGE_CAR_SURFACE_RUNTIME_STRIDE;
    if (surface == RAGE_CAR_SURFACE_CLEAR_GLASS) return 3;
    if (assetSet == RAGE_RENDER_ASSET_MODEL_BANK && assetKey == 68 &&
        (surface == RAGE_CAR_SURFACE_PAINT || surface == RAGE_CAR_SURFACE_COATED_PAINT)) return 0;
    return component == 0 || surface == RAGE_CAR_SURFACE_METAL ||
           surface == RAGE_CAR_SURFACE_SOLID_METAL ? 2 : 0;
}
