#ifndef RAGE_PORT_OVERLAY_RASTER_H
#define RAGE_PORT_OVERLAY_RASTER_H

#include <stdint.h>

#include "overlay_model.h"
#include "touch_model.h"

/* Shared premultiplied RGBA storage and rasterization of touch controls and
 * in-race online notifications. Native menus use console_ui/settings/online. */

typedef struct OverlaySurface {
    uint8_t *pixels;
    int rasterDensity; /* Native console pixels per logical unit; zero means one. */
    int w;
    int h; /* includes one extra bottom row, solid texel row */
} OverlaySurface;

/* Sizes the surface for a panel of width x height pixels. The image keeps one
 * row more: a solid texel the GPU backdrop quad samples. */
int OverlaySurfaceResize(OverlaySurface *surface, int width, int height);
void OverlaySurfaceRelease(OverlaySurface *surface);

/* The bundled typeface loads on first use. */
int OverlayFontReady(void);


/* Paints the touch pad: for each control a tile of the idle picture and one
 * of the pressed picture, placed as TouchAtlasOrigin says. The surface is the
 * size TouchAtlasSize gives. */
void OverlayPaintTouchAtlas(OverlaySurface *surface, const TouchLayout *layout);

/* Writes the panel as a PPM over mid-grey, for looking at it. */
int OverlaySurfaceDump(const OverlaySurface *surface, const char *path);

/* In-race notifications and loading card. Menus use ConsolePaintOnline. */
struct OnlineView;
void OverlayPaintOnlineRace(OverlaySurface *surface,const struct OnlineView *view,float scale);

#endif
