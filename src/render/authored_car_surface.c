#include "authored_car_surface.h"
#include <string.h>

int AuthoredCarSurfaceResolve(unsigned surface, const char *properties,
                             RageRenderMaterial *material) {
    RageRenderMaterial resolved;
    if (!material) return 0;
    resolved = *material;
    AuthoredCarSurfaceApply(surface, &resolved);
    if (properties && !RenderMaterialParseProperties(
            properties, strlen(properties), &resolved)) return 0;
    *material = resolved;
    return 1;
}

int AuthoredCarSurfaceResolveOverrides(unsigned surface, const char *base,
                                      const char *exact, RageRenderMaterial *material) {
    return AuthoredCarSurfaceResolve(surface,
        exact ? exact : surface < RAGE_CAR_SURFACE_CLEAR_GLASS ? base : NULL,
        material);
}

void AuthoredCarSurfaceTexture(unsigned surface, uint8_t *rgba, size_t size) {
    size_t i;
    if ((surface == RAGE_CAR_SURFACE_CLEAR_GLASS || surface == RAGE_CAR_SURFACE_INTERIOR ||
         surface == RAGE_CAR_SURFACE_SOLID_RUBBER || surface == RAGE_CAR_SURFACE_SOLID_METAL) && rgba && size % 4 == 0) {
        /* These surfaces use actual geometry and vertex colours, without
         * baked retail window reflections or atlas transparency holes. */
        for (i = 0; i < size; i += 4) {
            rgba[i] = rgba[i + 1] = rgba[i + 2] = rgba[i + 3] = 255;
        }
        return;
    }
    if (surface == RAGE_CAR_SURFACE_DECAL && rgba && size == 256u * 256u * 4u) {
        /* Isolate the team canvas so filtered mip levels cannot pull in the
         * wheel atlas beside it and leave coloured specks along the hood. */
        for (i = 0; i < size; i += 4) {
            size_t x = (i / 4u) % 256u, y = (i / 4u) / 256u;
            if (x >= 64 && x < 128 && y >= 48 && y < 112) continue;
            rgba[i] = rgba[i + 1] = rgba[i + 2] = rgba[i + 3] = 0;
        }
        return;
    }
    if (surface != RAGE_CAR_SURFACE_GLASS || !rgba || size % 4) return;
    /* Retail windows paint a different fixed reflection into each UV region.
     * Use one glass tint; the renderer supplies view-dependent reflections.
     * Preserve coverage, including any transparent atlas texels. */
    for (i = 0; i < size; i += 4) {
        /* UploadTeamNameTexture writes the 48x8 banner at page-10 texels
         * (8,55). Its glyphs and dark sunstrip belong above the glass tint. */
        if (size == 256u * 256u * 4u) {
            size_t x=(i/4u)%256u, y=(i/4u)/256u;
            if (x>=8 && x<56 && y>=55 && y<63) continue;
        }
        rgba[i] = 18;
        rgba[i + 1] = 25;
        rgba[i + 2] = 32;
    }
}

void AuthoredCarSurfaceApply(unsigned surface, RageRenderMaterial *m) {
    if (!m) return;
    switch (surface) {
    case RAGE_CAR_SURFACE_SOLID_RUBBER:
    case RAGE_CAR_SURFACE_SOLID_METAL:
        m->roughness = surface == RAGE_CAR_SURFACE_SOLID_RUBBER ? 0.95f : 0.24f;
        m->metallic = surface == RAGE_CAR_SURFACE_SOLID_RUBBER ? 0 : 0.8f;
        m->baseColorFactor[0] = m->baseColorFactor[1] = m->baseColorFactor[2] = m->baseColorFactor[3] = 1;
        m->alphaMode = RAGE_RENDER_MATERIAL_ALPHA_OPAQUE;
        m->shading = RAGE_RENDER_MATERIAL_SHADING_LIT;
        break;
    case RAGE_CAR_SURFACE_TEAM_HOOD:
    case RAGE_CAR_SURFACE_COATED_PAINT:
        m->roughness = 0.28f;
        m->metallic = 0.16f;
        break;
    case RAGE_CAR_SURFACE_LAMP_LENS:
        m->roughness=.38f;m->metallic=0;
        m->baseColorFactor[0]=m->baseColorFactor[1]=m->baseColorFactor[2]=m->baseColorFactor[3]=1;
        m->alphaMode=RAGE_RENDER_MATERIAL_ALPHA_OPAQUE;m->shading=RAGE_RENDER_MATERIAL_SHADING_LIT;
        break;
    case RAGE_CAR_SURFACE_CLEAR_GLASS:
        m->roughness = 0.06f;
        m->metallic = 0;
        m->baseColorFactor[0] = 0.28f;
        m->baseColorFactor[1] = 0.38f;
        m->baseColorFactor[2] = 0.44f;
        m->baseColorFactor[3] = 0.88f;
        m->alphaMode = RAGE_RENDER_MATERIAL_ALPHA_BLEND;
        m->shading = RAGE_RENDER_MATERIAL_SHADING_LIT;
        break;
    case RAGE_CAR_SURFACE_INTERIOR:
        m->roughness = 0.92f;
        m->metallic = 0;
        m->baseColorFactor[0] = m->baseColorFactor[1] = m->baseColorFactor[2] = m->baseColorFactor[3] = 1;
        m->alphaMode = RAGE_RENDER_MATERIAL_ALPHA_OPAQUE;
        m->shading = RAGE_RENDER_MATERIAL_SHADING_LIT;
        break;
    case RAGE_CAR_SURFACE_GLASS:
        m->roughness = 0.08f;
        m->metallic = 0.0f;
        m->baseColorFactor[0] *= 0.65f;
        m->baseColorFactor[1] *= 0.72f;
        m->baseColorFactor[2] *= 0.8f;
        break;
    case RAGE_CAR_SURFACE_PAINT:
    case RAGE_CAR_SURFACE_DECAL:
        m->roughness = 0.38f;
        m->metallic = 0.12f;
        break;
    case RAGE_CAR_SURFACE_RUBBER:
        m->roughness = 0.95f;
        m->metallic = 0.0f;
        break;
    case RAGE_CAR_SURFACE_METAL:
        m->roughness = 0.24f;
        m->metallic = 0.8f;
        break;
    default: break;
    }
}
