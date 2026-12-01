#ifndef RAGE_MODERN_RENDERER_H
#define RAGE_MODERN_RENDERER_H

#include <stdint.h>

/* Native renderer with captured bitmap overlays. See docs/modern_renderer_plan.md. */

#include "../port_config.h"

/* Register native device/present hooks. Safe before platform initialization;
 * native assets are required and initialization fails if they are unavailable. */
int ModernInit(const RagePortConfig *config);

/* Release presentation resources before session assets and restore host hooks.
 * Safe after failed initialization and on repeated calls. Device reset uses
 * the separate backend destroy hook and does not end the asset session. */
void ModernShutdown(void);

/* Recreate presentation resources/hooks while retaining the asset session.
 * Call between presentations on the render thread. This does not reset game
 * simulation, disc state or a completed asset session. Returns 0 on failure. */
int ModernRestartPresentation(const RagePortConfig *config);

/* Presentation readiness, including initialization/teardown. Scene capture
 * uses it to publish the bitmap overlay stream. */
int ModernPresentationActive(void);
float ModernPresentationAspect(void);

/* Apply presentation settings between frames. Resolution/aspect rebuild GPU
 * targets; pacing and screen effects update without resetting the game. */
int ModernApplyConfig(const RagePortConfig *config);

/* Frame-sync wait hook: presents interpolated frames between logic ticks
 * when an FPS mode is configured. No-op otherwise. */
void ModernFrameWaitTick(int frameLimit);
void ModernLogicFrameReady(uint32_t frame);
/* Called after DrawSync and the complete track texture swap, before waiting
 * for presentation. Never capture a new frame from inside scene construction. */
void ModernFrameTexturesReady(void);

#ifdef RAGE_FILAMENT_LAB
struct SDL_GPUCommandBuffer;
void ModernObserveSwapchainFrame(struct SDL_GPUCommandBuffer *command);
#endif

#endif
