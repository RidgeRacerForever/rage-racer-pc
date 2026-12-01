#ifndef RAGE_PORT_CONFIG_H
#define RAGE_PORT_CONFIG_H

/* Host-side configuration for the native renderer. Classic is an independent
 * application; PS1 2D packets currently supply bitmap overlays and menus. */

typedef enum RageModernAspect {
    RAGE_MODERN_ASPECT_AUTO = 0,
    RAGE_MODERN_ASPECT_4_3 = 1,
    RAGE_MODERN_ASPECT_16_9 = 2
} RageModernAspect;

/* modernFps: RAGE_MODERN_FPS_LOGIC renders one frame per logic frame,
 * RAGE_MODERN_FPS_VSYNC follows the display, a positive value is an
 * explicit target. */
#define RAGE_MODERN_FPS_LOGIC 0
#define RAGE_MODERN_FPS_VSYNC (-1)

typedef enum RageModernPost {
    RAGE_MODERN_POST_NONE = 0,
    RAGE_MODERN_POST_FXAA = 1
} RageModernPost;

/* Modern 100% is brighter than the original renderer's neutral point. */
#define RAGE_MODERN_BRIGHTNESS_BASELINE 1.15f

typedef struct RagePortConfig {
    float modernInternalScale;  /* multiplier of 320x240, default 4 */
    RageModernAspect modernAspect;
    int modernFps;
    float modernDrawDistance;   /* multiplier, default 1 */
    int modernTextureFilterLinear; /* 0 nearest, 1 linear */
    RageModernPost modernPost;
    float modernBrightness;    /* relative to modern baseline: 1 = 100%, default */
    int modernGrading;          /* 0 off, 1 vibrant */
    int modernSsao;             /* 0 off, 1 ambient occlusion */
    int modernAtmosphere;
    int modernShadows;          /* 0 off, 1 standard, 2 high shadow-map detail */
    int carLights;              /* 0 off; 1 on, following day, night and tunnels */
} RagePortConfig;

/* Shared by startup and the per-page reset without involving runtime I/O. */
static inline RagePortConfig PortConfigDefaultValues(void) {
    return (RagePortConfig){
        .modernInternalScale = 4.0f,
        .modernAspect = RAGE_MODERN_ASPECT_16_9, .modernFps = RAGE_MODERN_FPS_VSYNC,
        .modernDrawDistance = 1.0f, .modernTextureFilterLinear = 1,
        .modernPost = RAGE_MODERN_POST_FXAA, .modernBrightness = 1.0f,
        .modernGrading = 1, .modernSsao = 1, .modernAtmosphere = 1, .modernShadows = 2, .carLights = 1};
}

void PortConfigDefaults(RagePortConfig *config);
/* Applies [video] values loaded by runtime_config. */
int PortConfigApplyRuntime(RagePortConfig *config);

/* Publish/read the process-wide active configuration. */
void PortConfigSetActive(const RagePortConfig *config);
const RagePortConfig *PortActiveConfig(void);

/* Scale and clamp the retail mirror depth using the active runtime setting. */
int PortMirrorFarDepth(int retailFar);

#endif
