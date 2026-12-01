#ifndef RAGE_AUTHORED_CAR_SURFACE_H
#define RAGE_AUTHORED_CAR_SURFACE_H
#include "render_material.h"

/* Authored OBJ slots: original texture slot + 64 * surface. Runtime slots
 * retain the resolved disc/cache texture identity in their low twelve bits. */
enum {
    RAGE_CAR_SURFACE_ORIGINAL, RAGE_CAR_SURFACE_GLASS,
    RAGE_CAR_SURFACE_PAINT, RAGE_CAR_SURFACE_RUBBER, RAGE_CAR_SURFACE_METAL,
    RAGE_CAR_SURFACE_DECAL,
    RAGE_CAR_SURFACE_CLEAR_GLASS, RAGE_CAR_SURFACE_INTERIOR,
    RAGE_CAR_SURFACE_COATED_PAINT,
    RAGE_CAR_SURFACE_SOLID_RUBBER, RAGE_CAR_SURFACE_SOLID_METAL,
    RAGE_CAR_SURFACE_LAMP_LENS,
    RAGE_CAR_SURFACE_TEAM_HOOD, /* Paint and editable emblem in one texture. */
    RAGE_CAR_SURFACE_COUNT,
    RAGE_CAR_SURFACE_SOURCE_STRIDE = 64,
    RAGE_CAR_SURFACE_RUNTIME_STRIDE = 4096
};
void AuthoredCarSurfaceApply(unsigned surface, RageRenderMaterial *material);
/* Surface defaults precede explicit mod properties. Invalid properties leave
 * the caller's material unchanged. Texture paths are retained. */
int AuthoredCarSurfaceResolve(unsigned surface, const char *properties,
                             RageRenderMaterial *material);
/* Legacy atlas properties remain compatible. New independently shaded
 * surfaces accept only their own explicit surface-slot override. */
int AuthoredCarSurfaceResolveOverrides(unsigned surface, const char *base,
                                      const char *exact, RageRenderMaterial *material);
void AuthoredCarSurfaceTexture(unsigned surface, uint8_t *rgba, size_t size);
#endif
