#include "../menu_studio.h"
#include "../console_settings.h"
#include "online/online.h"
#include "render/render_projection.h"
#include "render/render_instance_transform.h"
#include "render/road_surface.h"
#include "../menu_console.h"
#include "../console_aux.h"
#include "../memory_budget.h"
#include "modern_renderer.h"
#include "game/car.h"
#include "modern_assets.h"
#include "modern_native_gpu.h"
#include "modern_ssao.h"
#include "modern_sky_geometry.h"
#include "modern_sky_reprojection.h"
#include "modern_overlay_state.h"
#include "modern_overlay_batches.h"
#include "../mod_assets.h"
/* Shared generated shader storage is defined by graphics_overlay.c. */
extern unsigned char overlay_vert_spv[],overlay_vert_msl[];
extern unsigned char overlay_frag_spv[],overlay_frag_msl[];
extern unsigned int overlay_vert_spv_len,overlay_vert_msl_len;
extern unsigned int overlay_frag_spv_len,overlay_frag_msl_len;
#include "modern_presentation_clock.h"
#include "modern_fmv_zoom.h"
#include "../graphics_overlay.h"

#include "rage/render_world_game.h"
#include "rage/track_asset_identity.h"
#include "rage/hud_config.h"


#include <psyz/overlay_sdl3_gpu.h>
#include <psyz/present_sdl3_gpu.h>
#include <psyz/video.h>
#include <psyz/overlay.h>

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "modern_texture_dump.h"
#include "modern_vram_snapshot.h"
#include "render/session_provider.h"
#ifdef RAGE_FILAMENT_LAB
#include "render/car_lamps.h"
#endif
#include "../platform_paths.h"
#include "game/player_car_internal.h"
#include "game/race.h"
#include "game/state.h"
#include "timing_control.h"
#include "game/render_internal.h"
#include "game/track_internal.h"
#include "rage/render_world_scene.h"
#include "modern_renderer_diagnostics.h"
#include "../runtime_config.h"
#include "../native_asset_importer.h"
#include "shaders/modern_vert_spv.h"
#include "shaders/sky_atlas_frag_spv.h"
#include "shaders/sky_atlas_frag_msl.h"
#include "shaders/ui_atlas_frag_spv.h"
#include "shaders/ui_atlas_frag_msl.h"
#include "shaders/modern_frag_spv.h"
#include "shaders/post_vert_spv.h"
#include "shaders/post_frag_spv.h"
#include "shaders/modern_frag_msl.h"
#include "shaders/modern_vert_msl.h"
#include "shaders/post_frag_msl.h"
#include "shaders/composite_frag_spv.h"
#include "shaders/composite_frag_msl.h"
#include "shaders/post_vert_msl.h"

/* The modern presentation path combines native RenderWorld geometry with
 * captured 2D sky, HUD and mirror-frame layers. Sky geometry is reprojected
 * for the interpolated camera. Captured PS1 3D faces are not rendered here.
 * Bitmap menus, FMV and 480-line screens retain their current 2D adapter. */

static int s_presentOffscreen;
static int s_initialized;
static int s_shutdownRegistered;
static int s_shutdownNeeded;
static ModernVramSnapshotCache s_sampledVram;
static SDL_GPUTexture *s_ownedSampledVram;
static PsyzOverlayDestroyCB s_prev_overlay_destroy;
static int s_markerCaptureEnabled;
static int s_skyOnlyDiagnostic;
static Uint64 s_profilePrepareNs;
static Uint64 s_profileLastSubmitNs;
static int s_profileTiming;
static int s_tracePresentation;
static Uint64 s_raceFieldDeadline;
static Uint64 s_renderCostNs;

extern int32_t g_FrameCounter;
/* Opt-in wall-clock phases include work between native-render callbacks.
 * The timestamps allow exact correlation with modern-frame trace records. */
void PortProfileFramePhase(const char *phase) {
    static int enabled = -1;
    static const char *previous;
    static Uint64 started;
    if (enabled < 0)
        enabled = RuntimeConfigEnabled("diagnostics.performance_trace") ||
                  RuntimeConfigEnabled("diagnostics.frame_timing");
    if (!enabled) return;
    Uint64 now = SDL_GetTicksNS();
    if (previous != NULL)
        fprintf(stderr, "frame-phase frame=%u phase=%s start_ns=%llu end_ns=%llu ms=%.3f\n",
                (unsigned)g_FrameCounter, previous,
                (unsigned long long)started, (unsigned long long)now,
                (now - started) / 1000000.0);
    previous = phase;
    started = now;
}

static SDL_Window *s_window;
static SDL_GPUDevice *s_device;
static PsyzOverlayInitCB_SDL3GPU s_prev_overlay_init;
static PsyzPresentSourceCB_SDL3GPU s_prev_present_source;
static RagePortConfig s_config;

static const RenderWorld *ModernSkyOnlyWorld(
    const RenderWorld *world) {
    static RenderWorld skyOnly;
    if (!s_skyOnlyDiagnostic || world == NULL) return world;
    skyOnly = *world;
    skyOnly.instanceCount = 0;
    skyOnly.mirrorActive = 0;
    return &skyOnly;
}

/* ---- GPU resources ---- */

static int s_targetW, s_targetH;
static float s_logicalW = 320.0f; /* 16:9 widens this; 240 rows stay */
static float s_overscanX;         /* (logicalW - 320) / 2 */
static SDL_GPUTexture *s_target;
static SDL_GPUTexture *s_depth;
static SDL_GPUTexture *s_mirrorTarget;
static SDL_GPUTexture *s_mirrorDepth;
static int s_mirrorTargetW, s_mirrorTargetH;
static SDL_GPUSampler *s_sampler;
static SDL_GPUGraphicsPipeline *s_pipe2d;
static SDL_GPUGraphicsPipeline *s_pipe2dSub;
static SDL_GPUGraphicsPipeline *s_pipeUiImage;
static SDL_GPUGraphicsPipeline *s_pipeUiAtlas;
enum { MODERN_UI_ATLAS_SLOTS=64, MODERN_SKY_ATLAS_SLOT=64,
       MODERN_ONLINE_TACHOMETER_SLOT=65, MODERN_UI_TEXTURE_SLOTS=66 };
static SDL_GPUTexture *s_uiTextures[MODERN_UI_TEXTURE_SLOTS];
static uint64_t s_tachometerRevision;

static SDL_GPUGraphicsPipeline *s_pipeSkyAtlas,*s_pipeSkyAtlasSub;
static uint32_t s_skyAtlasKey=UINT32_MAX;
static SDL_GPUSampler *s_skyAtlasSampler;
static int s_haveSkyAtlas;
static unsigned s_uiGeneration;
static char s_hudKeys[64][RAGE_MOD_MANIFEST_KEY_CAPACITY];
static uint64_t s_uiTraceKeys[64];
static int s_uiScene=-1;
static int s_hudFrame;
static int s_overlayHeight=240;
static SDL_GPUBuffer *s_vertexBuffer;
static SDL_GPUTransferBuffer *s_vertexTransfer;
static SDL_GPUTexture *s_postTarget;
static SDL_GPUGraphicsPipeline *s_pipePost;
static SDL_GPUSampler *s_samplerLinear;

/* Ring of recent presented frames, copied on the GPU every present so a
 * transient artifact can be dumped AFTER being seen (the synchronous burst
 * capture stalls presentation and suppresses timing-dependent flashes). */
#define MODERN_RING 16
static SDL_GPUTexture *s_ring[MODERN_RING];
static uint32_t s_ringFrame[MODERN_RING];
static float s_ringT[MODERN_RING];
static int s_ringNext;
static RageTrackTextureGeneration *s_ringGenerations[MODERN_RING];
static RenderWorldSnapshot s_ringWorlds[MODERN_RING];
static RageSceneSnapshot *s_ringScene; /* MODERN_RING copies */
static int s_ringEnabled;
static int s_resourcesReady;
static int s_nativeGpuReady;
static unsigned int s_resourceGeneration;
static uint32_t s_lastRenderedFrame = 0xFFFFFFFFu;
static int s_haveRenderedFrame;

enum {
    MODERN_PIPE_2D,
    MODERN_PIPE_2D_SUB,
    MODERN_PIPE_UI_IMAGE,
    MODERN_PIPE_UI_ATLAS,
    MODERN_PIPE_SKY_ATLAS,
    MODERN_PIPE_SKY_ATLAS_SUB,
};

#define MODERN_MAX_VERTICES 400000
#define MODERN_MAX_SPANS 16384
static ModernOverlayBatches s_overlay;

/* The far bucket boundary: captured 2D packets at or beyond this ordering
 * table index draw behind the 3D scene (sky layers); everything nearer
 * draws over it. */
#define MODERN_BACKGROUND_BUCKET 576

#define MODERN_FAR 262144.0f

/* ---- MSL shaders ---- */

#include "modern_shader_sources.h"
static SDL_GPUTexture *s_finalTarget;
static SDL_GPUGraphicsPipeline *s_pipeComposite;

static void ModernDisableFrameHistory(void) {
    int slot;

    for (slot = 0; slot < MODERN_RING; ++slot) {
        TrackTextureGenerationRelease(s_ringGenerations[slot]);
        s_ringGenerations[slot] = NULL;
        RenderWorldSnapshotRelease(&s_ringWorlds[slot]);
    }

    if (s_device != NULL) {
        for (slot = 0; slot < MODERN_RING; slot++) {
            if (s_ring[slot] != NULL) {
                SDL_ReleaseGPUTexture(s_device, s_ring[slot]);
                s_ring[slot] = NULL;
            }
        }
    }
    free(s_ringScene);
    s_ringScene = NULL;
    s_ringEnabled = 0;
    s_ringNext = 0;
}

/* ---- resource creation ---- */

static SDL_GPUShader *ModernCreateShader(
    const unsigned char *spirv, size_t spirvSize,
    const char *msl, size_t mslSize, SDL_GPUShaderStage stage,
    const char *mslEntry, int samplers, int uniforms) {
    SDL_GPUShaderFormat formats = SDL_GetGPUShaderFormats(s_device);
    SDL_GPUShaderCreateInfo info = {0};
    info.stage = stage;
    info.num_samplers = (Uint32)samplers;
    info.num_uniform_buffers=(Uint32)uniforms;
    if ((formats & SDL_GPU_SHADERFORMAT_SPIRV) && spirv != NULL) {
        info.code = spirv;
        info.code_size = spirvSize;
        info.entrypoint = "main";
        info.format = SDL_GPU_SHADERFORMAT_SPIRV;
    } else if ((formats & SDL_GPU_SHADERFORMAT_MSL) && msl != NULL) {
        info.code = (const Uint8 *)msl;
        info.code_size = mslSize;
        info.entrypoint = mslEntry;
        info.format = SDL_GPU_SHADERFORMAT_MSL;
    } else {
        return NULL;
    }
    return SDL_CreateGPUShader(s_device, &info);
}

static SDL_GPUGraphicsPipeline *ModernCreateFullscreenPipeline(
    const unsigned char *vsSpirv, size_t vsSpirvSize,
    const char *vsMsl, size_t vsMslSize, const char *vsMslEntry,
    const unsigned char *fsSpirv, size_t fsSpirvSize,
    const char *fsMsl, size_t fsMslSize, const char *fsMslEntry, int samplers, int uniforms) {
    SDL_GPUShader *vs = ModernCreateShader(
        vsSpirv, vsSpirvSize, vsMsl, vsMslSize, SDL_GPU_SHADERSTAGE_VERTEX,
        vsMslEntry, 0, 0);
    SDL_GPUShader *fs = ModernCreateShader(
        fsSpirv, fsSpirvSize, fsMsl, fsMslSize, SDL_GPU_SHADERSTAGE_FRAGMENT,
        fsMslEntry, samplers, uniforms);
    SDL_GPUGraphicsPipeline *pipeline = NULL;
    if (vs && fs) {
        const SDL_GPUColorTargetDescription target = {
            .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        };
        SDL_GPUGraphicsPipelineCreateInfo info = {0};
        info.vertex_shader = vs;
        info.fragment_shader = fs;
        info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        info.target_info.color_target_descriptions = &target;
        info.target_info.num_color_targets = 1;
        pipeline = SDL_CreateGPUGraphicsPipeline(s_device, &info);
    }
    if (vs) SDL_ReleaseGPUShader(s_device, vs);
    if (fs) SDL_ReleaseGPUShader(s_device, fs);
    return pipeline;
}

static SDL_GPUGraphicsPipeline *ModernCreatePostPipeline(void) {
    return ModernCreateFullscreenPipeline(
        post_vert_spv, post_vert_spv_len,
        (const char *)post_vert_msl, post_vert_msl_len, "vs_post",
        post_frag_spv, post_frag_spv_len,
        (const char *)post_frag_msl, post_frag_msl_len, "fs_post", 1, 0);
}

static SDL_GPUGraphicsPipeline *ModernCreateCompositePipeline(void) {
    return ModernCreateFullscreenPipeline(
        post_vert_spv, post_vert_spv_len,
        (const char *)post_vert_msl, post_vert_msl_len, "vs_post",
        composite_frag_spv, composite_frag_spv_len,
        (const char *)composite_frag_msl, composite_frag_msl_len, "fs_composite", 1, 1);
}
static SDL_GPUGraphicsPipeline *ModernCreateOverlayPipeline(
    SDL_GPUShader *vs, SDL_GPUShader *fs, int subtract) {
    const SDL_GPUVertexBufferDescription buffer = {
        .slot = 0,
        .pitch = sizeof(ModernVertex),
        .input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX,
    };
    const SDL_GPUVertexAttribute attributes[] = {
        {.location = 0, .buffer_slot = 0,
         .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4,
         .offset = offsetof(ModernVertex, x)},
        {.location = 1, .buffer_slot = 0,
         .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2,
         .offset = offsetof(ModernVertex, u)},
        {.location = 2, .buffer_slot = 0,
         .format = SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4,
         .offset = offsetof(ModernVertex, color)},
        {.location = 3, .buffer_slot = 0,
         .format = SDL_GPU_VERTEXELEMENTFORMAT_UINT,
         .offset = offsetof(ModernVertex, attr)},
        {.location = 4, .buffer_slot = 0,
         .format = SDL_GPU_VERTEXELEMENTFORMAT_UINT,
         .offset = offsetof(ModernVertex, twin)},
        {.location = 5, .buffer_slot = 0,
         .format = SDL_GPU_VERTEXELEMENTFORMAT_UINT,
         .offset = offsetof(ModernVertex, clut)},
    };
    const SDL_GPUBlendOp op = subtract ? SDL_GPU_BLENDOP_REVERSE_SUBTRACT
                                       : SDL_GPU_BLENDOP_ADD;
    const SDL_GPUColorTargetDescription target = {
        .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        .blend_state = {
            .src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE,
            .dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
            .color_blend_op = op,
            .src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE,
            .dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
            .alpha_blend_op = op,
            .enable_blend = true,
        },
    };
    SDL_GPUGraphicsPipelineCreateInfo info = {0};
    info.vertex_shader = vs;
    info.fragment_shader = fs;
    info.vertex_input_state.vertex_buffer_descriptions = &buffer;
    info.vertex_input_state.num_vertex_buffers = 1;
    info.vertex_input_state.vertex_attributes = attributes;
    info.vertex_input_state.num_vertex_attributes =
        sizeof(attributes) / sizeof(attributes[0]);
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_ALWAYS;
    info.depth_stencil_state.enable_depth_test = true;
    info.depth_stencil_state.enable_depth_write = false;
    info.target_info.color_target_descriptions = &target;
    info.target_info.num_color_targets = 1;
    info.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    info.target_info.has_depth_stencil_target = true;
    return SDL_CreateGPUGraphicsPipeline(s_device, &info);
}

static int ModernShadowTileResolution(void) {
    switch (s_config.modernShadows) {
    case 0: return 0;
    case 1: return 1024;
    default: return 2048;
    }
}

#ifdef RAGE_FILAMENT_LAB
#include "../../../prototypes/render-lab/sdl_transfer.inc"
#endif
static const RenderWorld *ModernPresentedWorld(void) {
#ifdef RAGE_FILAMENT_LAB
    if (s_labWorld) return s_labWorld;
#endif
    return ModernNativeGpuPreparedWorld();
}
static uint64_t ModernPresentedTextureRevision(void) {
#ifdef RAGE_FILAMENT_LAB
    if (s_labWorld) return TrackAssetIdentityRevision();
#endif
    return ModernNativeGpuTextureRevision();
}

static void ModernDestroyResources(void) {
#ifdef RAGE_FILAMENT_LAB
    LabReleasePending(true);
    RenderLabReset();
    if (s_labTransfer) SDL_ReleaseGPUTransferBuffer(s_device,s_labTransfer);
    s_labTransfer=NULL;
    s_labWorld=NULL;
#endif
    int hadResources = s_resourcesReady;
    if (s_device != NULL) {
#define RAGE_RELEASE(kind, value) do {                                        \
        if ((value) != NULL) SDL_ReleaseGPU##kind(s_device, (value));          \
        (value) = NULL;                                                        \
    } while (0)
        ModernFmvZoomRelease(s_device);
        RAGE_RELEASE(Texture, s_target);
        RAGE_RELEASE(Texture, s_depth);
        RAGE_RELEASE(Texture, s_mirrorTarget);
        RAGE_RELEASE(Texture, s_mirrorDepth);
        RAGE_RELEASE(Sampler, s_sampler);
        RAGE_RELEASE(Sampler, s_skyAtlasSampler);
        RAGE_RELEASE(GraphicsPipeline, s_pipeSkyAtlas);
        RAGE_RELEASE(GraphicsPipeline, s_pipeSkyAtlasSub);
        RAGE_RELEASE(GraphicsPipeline, s_pipe2d);
        RAGE_RELEASE(GraphicsPipeline, s_pipe2dSub);
        RAGE_RELEASE(GraphicsPipeline, s_pipeUiImage);
        RAGE_RELEASE(GraphicsPipeline, s_pipeUiAtlas);
        for(int i=0;i<MODERN_UI_TEXTURE_SLOTS;i++)RAGE_RELEASE(Texture,s_uiTextures[i]);
        memset(s_hudKeys,0,sizeof(s_hudKeys));memset(s_uiTraceKeys,0,sizeof(s_uiTraceKeys));s_uiGeneration=0;s_uiScene=-1;
        RAGE_RELEASE(Buffer, s_vertexBuffer);
        RAGE_RELEASE(TransferBuffer, s_vertexTransfer);
        RAGE_RELEASE(Texture, s_postTarget);
        RAGE_RELEASE(GraphicsPipeline, s_pipePost);
        RAGE_RELEASE(Sampler, s_samplerLinear);
        RAGE_RELEASE(Texture, s_finalTarget);
        RAGE_RELEASE(Texture, s_ownedSampledVram);
        RAGE_RELEASE(GraphicsPipeline, s_pipeComposite);
        ModernSsaoDestroy();
#undef RAGE_RELEASE
    }
    ModernDisableFrameHistory();
    ModernOverlayBatchesRelease(&s_overlay);
    ModernNativeGpuShutdown();
    s_nativeGpuReady = 0;
    s_resourcesReady = 0;
    s_haveRenderedFrame = 0;
    s_lastRenderedFrame = 0xFFFFFFFFu;
    ModernVramSnapshotReset(&s_sampledVram);
    if (hadResources && RuntimeConfigEnabled("diagnostics.renderer_lifecycle")) {
        fprintf(stderr, "rage-port: modern resources destroyed generation=%u\n",
                s_resourceGeneration);
    }
}

/* The screen effects are created and released one by one, so the settings
 * panel can switch them without rebuilding the device. Each Enable keeps the
 * config honest: an effect that fails to come up is switched off in it. */
static SDL_GPUTexture *ModernCreateEffectTarget(void) {
    SDL_GPUTextureCreateInfo info = {0};

    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = (Uint32)s_targetW;
    info.height = (Uint32)s_targetH;
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    return SDL_CreateGPUTexture(s_device, &info);
}

static void ModernEnsureLinearSampler(void) {
    SDL_GPUSamplerCreateInfo samplerInfo = {0};

    if (s_samplerLinear != NULL) return;
    samplerInfo.min_filter = SDL_GPU_FILTER_LINEAR;
    samplerInfo.mag_filter = SDL_GPU_FILTER_LINEAR;
    /* Full-frame FXAA/composite taps must never wrap to the opposite screen
     * edge. In particular, changing a right-edge texture must not alter the
     * left border (or top-edge detail the bottom border). */
    samplerInfo.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    samplerInfo.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    samplerInfo.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    s_samplerLinear = SDL_CreateGPUSampler(s_device, &samplerInfo);
}

static int ModernCompositeNeeded(void) {
    return s_config.modernGrading || fabsf(RAGE_MODERN_BRIGHTNESS_BASELINE * s_config.modernBrightness - 1.0f) > 0.0001f;
}
static int ModernCompositeActive(void) {
    return s_config.modernGrading || (ModernCompositeNeeded());
}

static void ModernReleaseLinearSamplerIfUnused(void) {
    if (s_config.modernPost != RAGE_MODERN_POST_NONE || ModernCompositeNeeded() ||
        s_samplerLinear == NULL) return;
    SDL_ReleaseGPUSampler(s_device, s_samplerLinear);
    s_samplerLinear = NULL;
}

static void ModernEnablePost(void) {
    ModernEnsureLinearSampler();
    if (s_postTarget == NULL) s_postTarget = ModernCreateEffectTarget();
    if (s_pipePost == NULL) s_pipePost = ModernCreatePostPipeline();
    if (!s_postTarget || !s_pipePost || !s_samplerLinear) {
        fprintf(stderr, "rage-port: post-process setup failed, disabling: %s\n",
                SDL_GetError());
        s_config.modernPost = RAGE_MODERN_POST_NONE;
    }
}

static void ModernDisablePost(void) {
    if (s_postTarget != NULL) SDL_ReleaseGPUTexture(s_device, s_postTarget);
    s_postTarget = NULL;
}

static void ModernEnableSsao(void) {
    SDL_GPUShader *fullscreen;
    int created;

    if (!ModernSsaoReady()) {
        fullscreen = ModernCreateShader(
            post_vert_spv, post_vert_spv_len, (const char *)post_vert_msl,
            post_vert_msl_len, SDL_GPU_SHADERSTAGE_VERTEX, "vs_post", 0, 0);
        created = fullscreen != NULL &&
            ModernSsaoCreate(s_device, fullscreen, s_targetW, s_targetH);
        if (fullscreen != NULL) SDL_ReleaseGPUShader(s_device, fullscreen);
        if (!created) {
            fprintf(stderr, "rage-port: ambient occlusion unavailable, disabling\n");
            s_config.modernSsao = 0;
        }
    }
    ModernNativeGpuKeepDepth(s_config.modernSsao);
}

static void ModernDisableSsao(void) {
    ModernNativeGpuKeepDepth(0);
    if (MemoryBudgetGet()->tier != RAGE_MEMORY_NORMAL) ModernSsaoDestroy();
}

static void ModernEnableGrading(void) {
    ModernEnsureLinearSampler();
    if (s_finalTarget == NULL) s_finalTarget = ModernCreateEffectTarget();
    if (s_pipeComposite == NULL) s_pipeComposite = ModernCreateCompositePipeline();
    if (!s_finalTarget || !s_pipeComposite || !s_samplerLinear) {
        fprintf(stderr, "rage-port: grading setup failed, disabling: %s\n",
                SDL_GetError());
        s_config.modernGrading = 0;
        s_config.modernBrightness = 1.0f;
    }
}

static void ModernDisableGrading(void) {
    if (s_finalTarget != NULL) SDL_ReleaseGPUTexture(s_device, s_finalTarget);
    s_finalTarget = NULL;
}

static int ModernEnsureNativeGpu(void) {
    if (!s_nativeGpuReady)
        s_nativeGpuReady = ModernNativeGpuInit(s_device, s_config.modernTextureFilterLinear,
                                               ModernShadowTileResolution());
    return s_nativeGpuReady;
}

static int ModernEnsureResources(void) {
    SDL_GPUShader *vs;
    SDL_GPUShader *fs;
    float scale;
    if (s_resourcesReady) return 1;
    if (s_device == NULL) return 0;

    if (MemoryBudgetGet()->tier != RAGE_MEMORY_NORMAL &&
        !SDL_SetGPUAllowedFramesInFlight(s_device, 1))
        fprintf(stderr, "rage-port: cannot limit GPU frames in flight (%s)\n", SDL_GetError());
    scale = s_config.modernInternalScale;
    if (scale < 0.5f) scale = 0.5f;
    /* 16:9 widens the field of view; the vertical view is unchanged. */
    s_logicalW = s_config.modernAspect == RAGE_MODERN_ASPECT_16_9
                     ? 320.0f * (16.0f / 9.0f) / (4.0f / 3.0f)
                     : 320.0f;
    s_overscanX = (s_logicalW - 320.0f) * 0.5f;
    s_targetW = (int)(s_logicalW * scale + 0.5f) & ~1;
    s_targetH = (int)(240.0f * scale + 0.5f) & ~1;
    s_mirrorTargetW = (int)(148.0f * scale + 0.5f) & ~1;
    s_mirrorTargetH = (int)(36.0f * scale + 0.5f) & ~1;

    s_ringEnabled = MemoryBudgetAllowHd() && s_markerCaptureEnabled && RuntimeConfigEnabled("diagnostics.marker_history");
    {
        SDL_GPUTextureCreateInfo info = {0};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET |
                     SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.width = (Uint32)s_targetW;
        info.height = (Uint32)s_targetH;
        info.layer_count_or_depth = 1;
        info.num_levels = 1;
        s_target = SDL_CreateGPUTexture(s_device, &info);
        info.format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
        info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET |
                     SDL_GPU_TEXTUREUSAGE_SAMPLER;
        s_depth = SDL_CreateGPUTexture(s_device, &info);
        info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET |
                     SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.width = (Uint32)s_mirrorTargetW;
        info.height = (Uint32)s_mirrorTargetH;
        s_mirrorTarget = SDL_CreateGPUTexture(s_device, &info);
        info.format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
        info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
        s_mirrorDepth = SDL_CreateGPUTexture(s_device, &info);
    }
    {
        SDL_GPUSamplerCreateInfo info = {0};
        info.min_filter = SDL_GPU_FILTER_NEAREST;
        info.mag_filter = SDL_GPU_FILTER_NEAREST;
        s_sampler = SDL_CreateGPUSampler(s_device, &info);
    }
    vs = ModernCreateShader(
        modern_vert_spv, modern_vert_spv_len,
        (const char *)modern_vert_msl, modern_vert_msl_len,
        SDL_GPU_SHADERSTAGE_VERTEX, "vs_main", 0, 0);
    fs = ModernCreateShader(
        modern_frag_spv, modern_frag_spv_len,
        (const char *)modern_frag_msl, modern_frag_msl_len,
        SDL_GPU_SHADERSTAGE_FRAGMENT, "fs_main", 1, 0);
    if (vs && fs) {
        s_pipe2d = ModernCreateOverlayPipeline(vs, fs, 0);
        s_pipe2dSub = ModernCreateOverlayPipeline(vs, fs, 1);
    }
    if (vs) SDL_ReleaseGPUShader(s_device, vs);
    if (fs) SDL_ReleaseGPUShader(s_device, fs);
    {
        SDL_GPUBufferCreateInfo info = {0};
        info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
        info.size = MODERN_MAX_VERTICES * sizeof(ModernVertex);
        s_vertexBuffer = SDL_CreateGPUBuffer(s_device, &info);
    }
    {
        SDL_GPUTransferBufferCreateInfo info = {0};
        info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        info.size = MODERN_MAX_VERTICES * sizeof(ModernVertex);
        s_vertexTransfer = SDL_CreateGPUTransferBuffer(s_device, &info);
    }
    if (!ModernOverlayBatchesAllocate(&s_overlay, MODERN_MAX_VERTICES,
                                      MODERN_MAX_SPANS)) {
        ModernDestroyResources();
        return 0;
    }
    if (!ModernEnsureNativeGpu()) {
        ModernDestroyResources();
        return 0;
    }

    if (s_ringEnabled) {
        SDL_GPUTextureCreateInfo info = {0};
        int slot;
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET |
                     SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.width = (Uint32)s_targetW;
        info.height = (Uint32)s_targetH;
        info.layer_count_or_depth = 1;
        info.num_levels = 1;
        for (slot = 0; slot < MODERN_RING; slot++) {
            s_ring[slot] = SDL_CreateGPUTexture(s_device, &info);
            if (s_ring[slot] == NULL) break;
        }
        if (slot == MODERN_RING) {
            s_ringScene = malloc(MODERN_RING * sizeof(RageSceneSnapshot));
        }
        if (slot != MODERN_RING || s_ringScene == NULL) {
            fprintf(stderr,
                    "rage-port: frame-history setup failed, disabling: %s\n",
                    SDL_GetError());
            ModernDisableFrameHistory();
        }
    }

    if (s_config.modernPost != RAGE_MODERN_POST_NONE) ModernEnablePost();
    if (s_config.modernSsao) ModernEnableSsao();
    if (ModernCompositeNeeded()) ModernEnableGrading();

    if (!s_target || !s_depth || !s_mirrorTarget || !s_mirrorDepth ||
        !s_sampler || !s_pipe2d || !s_pipe2dSub ||
        !s_vertexBuffer || !s_vertexTransfer || !s_overlay.vertices ||
        !s_overlay.spans) {
        fprintf(stderr, "rage-port: modern renderer resource setup failed: %s\n",
                SDL_GetError());
        ModernDestroyResources();
        return 0;
    }
    s_resourcesReady = 1;
    s_resourceGeneration++;
    fprintf(stderr, "rage-port: %s renderer target %dx%d\n",
            "modern", s_targetW,
            s_targetH);
    if (RuntimeConfigEnabled("diagnostics.renderer_lifecycle"))
        fprintf(stderr,
                "rage-port: modern resources created generation=%u size=%dx%d\n",
                s_resourceGeneration, s_targetW, s_targetH);
    return 1;
}

/* ---- frame building ---- */

enum {
    MODERN_LAYER_SKY,
    MODERN_LAYER_HUD,
    MODERN_LAYER_MIRROR_FOREGROUND,
};
static const RenderCamera *s_skyPacketCamera;
static const RenderCamera *s_skyPresentationCamera;

/* ---- arbitrary-FPS presentation timing ---- */

static ModernPresentationClock s_presentationClock;

static Uint64 ModernPresentationInterval(void) {
    if (s_config.modernFps > 0)
        return (Uint64)(1000000000.0 / s_config.modernFps);
    const SDL_DisplayMode *mode = s_window != NULL
        ? SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(s_window)) : NULL;
    Uint64 interval = mode != NULL && mode->refresh_rate > 1.0f
        ? (Uint64)(1000000000.0 / mode->refresh_rate) : 16666667u;
    static Uint64 reportedInterval;
    if (interval != reportedInterval) {
        fprintf(stderr, "rage-port: modern display pacing driver=%s refresh_hz=%.3f source=%s\n",
            SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "unavailable",
            1000000000.0 / (double)interval, mode ? "display" : "fallback");
        reportedInterval = interval;
    }
    return interval;
}

static int ModernShouldInterpolate(const RageSceneSnapshot *snapshot) {
    return s_config.modernFps != RAGE_MODERN_FPS_LOGIC &&
           snapshot != NULL &&
           GameRenderWorldSceneCanInterpolate(
               (GameSceneId)snapshot->sceneId, snapshot->sceneTimer);
}

static Uint64 ModernPhysicsInterval(void) {
    return g_SceneId == GAME_SCENE_RACE && g_RacePhase == RACE_PHASE_ACTIVE &&
           !g_RacePaused ? 1000000000u / RACE_PHYSICS_HZ : 0;
}

void ModernLogicFrameReady(uint32_t frame) {
    ModernPresentationClockObserveFrame(&s_presentationClock, frame,
                                        SDL_GetTicksNS(), ModernPhysicsInterval());
    /* The game has published an immutable semantic world at this point.
     * The logic-rate presenter may still consume the preceding publication,
     * while high-FPS uses an interpolation of both. Prepare both immutable
     * snapshots once per tick so neither presentation can turn a cache miss
     * into a render hitch at a scene or camera transition. */
    ModernAssetsPrepareWorld(GameRenderWorldPrevious());
    ModernAssetsPrepareWorld(GameRenderWorldCurrent());
}

/* ---- 2D packet replay ---- */

static void ModernOrtho(ModernVertex *out, float px, float py) {
    /* The 2D layer stays 4:3, centered inside a widened target. Edge
     * mapping, not the compat rasterizer's half-pixel centres: at scale
     * factors above 1 the +0.5 convention shifts the whole layer by half a
     * logical pixel, leaving one-line gaps around full-screen masks. */
    out->x = (px + s_overscanX) / (s_logicalW * 0.5f) - 1.0f;
    out->y = -(py / (s_overlayHeight*.5f) - 1.0f);
    out->z = 0.0f;
    out->w = 1.0f;
}

static void ModernUiRefresh(void) {
    unsigned generation=ModAssetsGeneration()+(unsigned)ModernAssetsGeneration();
    if(generation!=s_uiGeneration) {
        for(int i=0;i<MODERN_UI_ATLAS_SLOTS;i++) {
            if(s_uiTextures[i])SDL_ReleaseGPUTexture(s_device,s_uiTextures[i]);
            s_uiTextures[i]=NULL;
        }
        s_uiGeneration=generation;
        memset(s_hudKeys,0,sizeof(s_hudKeys));memset(s_uiTraceKeys,0,sizeof(s_uiTraceKeys));
    }
}

static int ModernUploadUi(int slot,const uint8_t *pixels,int width,int height) {
    if(slot<0||slot>=MODERN_UI_TEXTURE_SLOTS)return 0;
    if(s_uiTextures[slot])return 1;
    if(!pixels)return 0;
    if(!s_pipeUiImage) {
        SDL_GPUShader *vs=ModernCreateShader(overlay_vert_spv,overlay_vert_spv_len,
            (const char *)overlay_vert_msl,overlay_vert_msl_len,SDL_GPU_SHADERSTAGE_VERTEX,"vs_overlay",0,1);
        SDL_GPUShader *fs=ModernCreateShader(overlay_frag_spv,overlay_frag_spv_len,
            (const char *)overlay_frag_msl,overlay_frag_msl_len,SDL_GPU_SHADERSTAGE_FRAGMENT,"fs_overlay",1,0);
        SDL_GPUColorTargetDescription target={.format=SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
            .blend_state={.enable_blend=true,.src_color_blendfactor=SDL_GPU_BLENDFACTOR_ONE,
                .dst_color_blendfactor=SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
                .color_blend_op=SDL_GPU_BLENDOP_ADD,.src_alpha_blendfactor=SDL_GPU_BLENDFACTOR_ONE,
                .dst_alpha_blendfactor=SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,.alpha_blend_op=SDL_GPU_BLENDOP_ADD}};
        SDL_GPUGraphicsPipelineCreateInfo info={0};
        info.vertex_shader=vs;info.fragment_shader=fs;
        info.primitive_type=SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        info.target_info.color_target_descriptions=&target;info.target_info.num_color_targets=1;
        info.target_info.has_depth_stencil_target=true;
        info.target_info.depth_stencil_format=SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
        if(vs&&fs)s_pipeUiImage=SDL_CreateGPUGraphicsPipeline(s_device,&info);
        if(vs)SDL_ReleaseGPUShader(s_device,vs);
        if(fs)SDL_ReleaseGPUShader(s_device,fs);
        if(!s_pipeUiImage)return 0;
    }
    SDL_GPUTextureCreateInfo textureInfo={.type=SDL_GPU_TEXTURETYPE_2D,
        .format=SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,.usage=SDL_GPU_TEXTUREUSAGE_SAMPLER,
        .width=(Uint32)width,.height=(Uint32)height,.layer_count_or_depth=1,.num_levels=1};
    SDL_GPUTexture *texture=SDL_CreateGPUTexture(s_device,&textureInfo);
    SDL_GPUTransferBufferCreateInfo transferInfo={.usage=SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
        .size=(Uint32)width*(Uint32)height*4u};
    SDL_GPUTransferBuffer *transfer=SDL_CreateGPUTransferBuffer(s_device,&transferInfo);
    SDL_GPUCommandBuffer *cmd=NULL;
    int ok=0;
    if(!texture||!transfer)goto done;
    uint8_t *mapped=SDL_MapGPUTransferBuffer(s_device,transfer,false);
    if(!mapped)goto done;
    for(size_t p=0;p<(size_t)width*(size_t)height;p++) {
        unsigned alpha=pixels[p*4+3];
        for(int c=0;c<3;c++)mapped[p*4+c]=(uint8_t)((pixels[p*4+c]*alpha+127u)/255u);
        mapped[p*4+3]=(uint8_t)alpha;
    }
    SDL_UnmapGPUTransferBuffer(s_device,transfer);
    cmd=SDL_AcquireGPUCommandBuffer(s_device);
    if(!cmd)goto done;
    SDL_GPUCopyPass *copy=SDL_BeginGPUCopyPass(cmd);
    if(!copy){SDL_CancelGPUCommandBuffer(cmd);goto done;}
    SDL_GPUTextureTransferInfo source={.transfer_buffer=transfer,
        .pixels_per_row=(Uint32)width,.rows_per_layer=(Uint32)height};
    SDL_GPUTextureRegion dest={.texture=texture,.w=(Uint32)width,.h=(Uint32)height,.d=1};
    SDL_UploadToGPUTexture(copy,&source,&dest,false);
    SDL_EndGPUCopyPass(copy);
    ok=SDL_SubmitGPUCommandBuffer(cmd);
done:
    if(transfer)SDL_ReleaseGPUTransferBuffer(s_device,transfer);
    if(ok)s_uiTextures[slot]=texture;
    else if(texture)SDL_ReleaseGPUTexture(s_device,texture);
    return ok;
}

static int ModernEnsureUiAtlasPipeline(void) {
 if(s_pipeUiAtlas)return 1;
 SDL_GPUShader *vs=ModernCreateShader(overlay_vert_spv,overlay_vert_spv_len,
  (const char*)overlay_vert_msl,overlay_vert_msl_len,SDL_GPU_SHADERSTAGE_VERTEX,"vs_overlay",0,1);
 SDL_GPUShader *fs=ModernCreateShader(ui_atlas_frag_spv,ui_atlas_frag_spv_len,
  (const char*)ui_atlas_frag_msl,ui_atlas_frag_msl_len,SDL_GPU_SHADERSTAGE_FRAGMENT,"fs_ui_atlas",2,1);
 SDL_GPUColorTargetDescription target={.format=SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
  .blend_state={.enable_blend=true,.src_color_blendfactor=SDL_GPU_BLENDFACTOR_ONE,
   .dst_color_blendfactor=SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
   .color_blend_op=SDL_GPU_BLENDOP_ADD,.src_alpha_blendfactor=SDL_GPU_BLENDFACTOR_ONE,
   .dst_alpha_blendfactor=SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,.alpha_blend_op=SDL_GPU_BLENDOP_ADD}};
 SDL_GPUGraphicsPipelineCreateInfo info={0};info.vertex_shader=vs;info.fragment_shader=fs;
 info.primitive_type=SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
 info.target_info.color_target_descriptions=&target;info.target_info.num_color_targets=1;
 info.target_info.has_depth_stencil_target=true;info.target_info.depth_stencil_format=SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
 if(vs&&fs)s_pipeUiAtlas=SDL_CreateGPUGraphicsPipeline(s_device,&info);
 if(vs){SDL_ReleaseGPUShader(s_device,vs);}if(fs){SDL_ReleaseGPUShader(s_device,fs);}
 return s_pipeUiAtlas!=NULL;
}

static void ModernUiSetScene(int scene) {
 ModernUiRefresh();
 if(scene==s_uiScene)return;
 for(int i=0;i<MODERN_UI_ATLAS_SLOTS;i++)if(s_uiTextures[i]){
  SDL_ReleaseGPUTexture(s_device,s_uiTextures[i]);s_uiTextures[i]=NULL;
 }
 memset(s_hudKeys,0,sizeof(s_hudKeys));memset(s_uiTraceKeys,0,sizeof(s_uiTraceKeys));s_uiScene=scene;
}

static int ModernEmitUiAtlasUv(const Modern2DState *state,const Modern2DState *clip,
 int x,int y,int w,int h,int sourceU0,int sourceV0,int sourceU1,int sourceV1,
 unsigned clut,unsigned color,int semi) {
 int u=sourceU0<sourceU1?sourceU0:sourceU1,v=sourceV0<sourceV1?sourceV0:sourceV1;
 int sourceW=abs(sourceU1-sourceU0),sourceH=abs(sourceV1-sourceV0);
 if((state->tpage&0x100u)||(semi&&((state->tpage>>5)&3u)==2u)||s_uiScene<0||s_overlay.currentLayer!=MODERN_LAYER_HUD||state->twin!=0x0000FFFFu||
    w<=0||h<=0||u<0||v<0||sourceW<=0||sourceH<=0||u+sourceW>256||v+sourceH>256||s_overlay.spanCount>=s_overlay.spanCapacity)return 0;
 ModernUiRefresh();
 unsigned page=state->tpage&0x19fu;
 ModernUiRegion region;
 if(!ModernAssetsResolveCarUiRegion(g_PlayerCarIndex,s_uiScene,page,clut,s_hudFrame,(unsigned)u,(unsigned)v,(unsigned)sourceW,(unsigned)sourceH,&region)){
  if(RuntimeConfigEnabled("diagnostics.ui_trace")){
   uint64_t key=1u+page+((uint64_t)clut<<9);int seen=0;
   for(int i=0;i<64;i++)if(s_uiTraceKeys[i]==key)seen=1;
   if(!seen)for(int i=0;i<64;i++)if(!s_uiTraceKeys[i]){s_uiTraceKeys[i]=key;fprintf(stderr,"ui-atlas scene=%d page=%u clut=%u uv=%d,%d size=%d,%d ready=0\n",s_uiScene,page,clut,u,v,w,h);break;}
  }
  return 0;
 }
 int slot=-1;
 for(int i=0;i<64;i++)if(!strcmp(s_hudKeys[i],region.key)){slot=i;break;}
 if(slot<0)for(int i=0;i<64;i++)if(!s_hudKeys[i][0]){
  SDL_strlcpy(s_hudKeys[i],region.key,sizeof(s_hudKeys[i]));slot=i;
  ModernAssetImage image={0};
  int ready=ModernAssetsLoadUiImage(region.key,&image);
  if(RuntimeConfigEnabled("diagnostics.ui_trace"))fprintf(stderr,"ui-atlas %s uv=%d,%d size=%d,%d ready=%d\n",region.key,u,v,w,h,ready);
  if(ready){
   if(image.width<=4096&&image.height<=4096&&image.width%region.width==0&&image.height%region.height==0&&
      image.width/region.width>=1&&image.width/region.width==image.height/region.height)
    ModernUploadUi(slot,image.pixels,(int)image.width,(int)image.height);
   ModernAssetsFreeMaterialImage(&image);
  }
  break;
 }
 if(slot<0||!s_uiTextures[slot]||!ModernEnsureUiAtlasPipeline())return 0;
 ModernSpan *span=&s_overlay.spans[s_overlay.spanCount++];memset(span,0,sizeof(*span));
 span->pipeline=MODERN_PIPE_UI_ATLAS;span->count=1;span->imageSlot=(uint8_t)slot;
 span->imagePage=state->tpage;span->imageClut=clut;span->imageSemi=(uint32_t)semi;
 span->pass=s_overlay.currentPass;span->layer=s_overlay.currentLayer;
 span->hasScissor=clip->hasScissor;span->scissor=clip->scissor;
 ModernVertex top,bottom;ModernOrtho(&top,(float)x,(float)y);ModernOrtho(&bottom,(float)(x+w),(float)(y+h));
 span->imageRect[0]=top.x;span->imageRect[1]=top.y;span->imageRect[2]=bottom.x;span->imageRect[3]=bottom.y;
 span->imageUV[0]=(sourceU0-(float)region.x)/(float)region.width;
 span->imageUV[1]=(sourceV0-(float)region.y)/(float)region.height;
 span->imageUV[2]=(sourceU1-(float)region.x)/(float)region.width;
 span->imageUV[3]=(sourceV1-(float)region.y)/(float)region.height;
 span->imageSourceRect[0]=(float)region.x;span->imageSourceRect[1]=(float)region.y;
 span->imageSourceRect[2]=(float)region.width;span->imageSourceRect[3]=(float)region.height;
 for(int c=0;c<3;c++)span->imageTint[c]=((color>>(c*8))&255u)/128.0f;
 span->imageTint[3]=1.0f;
 return 1;
}

static int ModernEmitUiAtlas(const Modern2DState *state,const Modern2DState *clip,
 int x,int y,int w,int h,int u,int v,unsigned clut,unsigned color,int semi) {
 return ModernEmitUiAtlasUv(state,clip,x,y,w,h,u,v,u+w,v+h,clut,color,semi);
}

static int ModernRefreshSkyAtlas(const RenderWorld *world) {
    if(!world||!world->hasCamera)return 0;
    uint32_t key=world->camera.skyAssetKey;
    ModernUiRefresh();
    if(!s_skyAtlasSampler){
        SDL_GPUSamplerCreateInfo sampler={0};
        sampler.min_filter=sampler.mag_filter=s_config.modernTextureFilterLinear?SDL_GPU_FILTER_LINEAR:SDL_GPU_FILTER_NEAREST;
        sampler.address_mode_u=sampler.address_mode_v=SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        s_skyAtlasSampler=SDL_CreateGPUSampler(s_device,&sampler);
    }
    if(s_skyAtlasKey==key&&s_uiTextures[MODERN_SKY_ATLAS_SLOT])return s_skyAtlasSampler!=NULL;
    if(s_uiTextures[MODERN_SKY_ATLAS_SLOT]){SDL_ReleaseGPUTexture(s_device,s_uiTextures[MODERN_SKY_ATLAS_SLOT]);s_uiTextures[MODERN_SKY_ATLAS_SLOT]=NULL;}
    s_skyAtlasKey=key;
    ModernAssetImage image={0};
    if(!ModernAssetsLoadSkyAtlas(key,&image))return 0;
    if(!s_pipeSkyAtlas){
        SDL_GPUShader *vs=ModernCreateShader(modern_vert_spv,modern_vert_spv_len,
            (const char*)modern_vert_msl,modern_vert_msl_len,SDL_GPU_SHADERSTAGE_VERTEX,"vs_main",0,0);
        SDL_GPUShader *fs=ModernCreateShader(sky_atlas_frag_spv,sky_atlas_frag_spv_len,
            (const char*)sky_atlas_frag_msl,sky_atlas_frag_msl_len,SDL_GPU_SHADERSTAGE_FRAGMENT,"fs_sky_atlas",1,0);
        if(vs&&fs){s_pipeSkyAtlas=ModernCreateOverlayPipeline(vs,fs,0);s_pipeSkyAtlasSub=ModernCreateOverlayPipeline(vs,fs,1);}
        if(vs){SDL_ReleaseGPUShader(s_device,vs);}if(fs){SDL_ReleaseGPUShader(s_device,fs);}
    }
    int ok=s_skyAtlasSampler&&s_pipeSkyAtlas&&s_pipeSkyAtlasSub&&ModernUploadUi(MODERN_SKY_ATLAS_SLOT,image.pixels,(int)image.width,(int)image.height);
    ModernAssetsFreeMaterialImage(&image);return ok;
}

static void ModernReplay2DPacket(const RageCapturePacket *packet,
                                 Modern2DState *state) {
    const uint32_t *words = packet->words;
    uint32_t command = words[0] >> 24;
    if (command >= 0xE0) {
        /* Environment packets (DR_MODE, DR_TWIN, DR_AREA...) carry one
         * E-command per word; apply them all. */
        int word;
        for (word = 0; word < packet->size; word++) {
            ModernOverlayStateApplyWord(state, words[word]);
        }
        return;
    }
    if (state->areaEmpty) return;
    {
        int isPoly = (command & 0xE0u) == 0x20u;
        int isLine = (command & 0xE0u) == 0x40u;
        int isRect = (command & 0xE0u) == 0x60u;
        int textured = (command & 0x04u) != 0;
        int gouraud = (command & 0x10u) != 0;
        int quad = (command & 0x08u) != 0;
        int semi = (command & 0x02u) != 0;
        int raw = (command & 0x01u) != 0;
        Modern2DState spanState = *state;
        if (CapturePacketIsMainSky(packet)) {
            /* The PS1 drawing area is 320 pixels wide. The extended authored
             * grid is intentionally allowed into the native ultrawide area;
             * the render target remains its final clip boundary. */
            spanState.hasScissor = 0;
        }
        /* The overlay renders at 320x240 logical coordinates; scale the
         * scissor to the target. */
        /* Widen only the main full-width drawing area. Mirror and animated
         * partial clipping rectangles keep their original boundaries. */

        if (spanState.hasScissor) {
            ModernOverlayStateScaleScissorHeight(&spanState.scissor, s_logicalW,
                                           s_overscanX, s_targetW, s_targetH,s_overlayHeight);
            if (spanState.scissor.w <= 0 || spanState.scissor.h <= 0) return;
        }
        if (isPoly) {
            ModernVertex corners[4];
            uint32_t prim_tpage = state->tpage;
            uint32_t clut = 0;
            int count = quad ? 4 : 3;
            int vertex;
            int cursor = 1; /* word 0 = command + colour 0 */
            uint32_t colors[4];
            float rawX[4], rawY[4];
            int minX = 4096, minY = 4096, maxX = -4096, maxY = -4096;
            colors[0] = words[0] & 0xFFFFFFu;
            for (vertex = 0; vertex < count; vertex++) {
                uint32_t xy;
                if (vertex > 0) {
                    if (gouraud) colors[vertex] = words[cursor++] & 0xFFFFFFu;
                    else colors[vertex] = colors[0];
                }
                xy = words[cursor++];
                {
                    int px = (int)((xy & 0x7FFu) ^ 1024) - 1024 +
                             state->offsetX;
                    int py = (int)(((xy >> 16) & 0x7FFu) ^ 1024) - 1024 +
                             state->offsetY;
                    rawX[vertex] = (float)px;
                    rawY[vertex] = (float)py;
                    if (px < minX) minX = px;
                    if (px > maxX) maxX = px;
                    if (py < minY) minY = py;
                    if (py > maxY) maxY = py;
                }
                memset(&corners[vertex], 0, sizeof(corners[vertex]));
                if (textured) {
                    uint32_t uvWord = words[cursor++];
                    corners[vertex].u = (float)(uvWord & 0xFFu);
                    corners[vertex].v = (float)((uvWord >> 8) & 0xFFu);
                    if (vertex == 0) clut = (uvWord >> 16) & 0xFFFFu;
                    if (vertex == 1) prim_tpage = (uvWord >> 16) & 0x1FFu;
                }
            }
            /* Rectangular UI quads can reflect an atlas region (the title's
             * right crest). Keep their exact destination and UV endpoints;
             * triangles, perspective/rotated and shaded quads stay native. */
            if (textured && quad && !gouraud &&
                !(packet->flags & RAGE_CAPTURE_PACKET_3D) &&
                rawX[0] == rawX[2] && rawX[1] == rawX[3] &&
                rawY[0] == rawY[1] && rawY[2] == rawY[3] &&
                rawX[1] > rawX[0] && rawY[2] > rawY[0] &&
                corners[0].u == corners[2].u && corners[1].u == corners[3].u &&
                corners[0].v == corners[1].v && corners[2].v == corners[3].v) {
                Modern2DState quadState = *state;
                quadState.tpage = prim_tpage;
                if (ModernEmitUiAtlasUv(&quadState,&spanState,
                    (int)rawX[0],(int)rawY[0],(int)(rawX[1]-rawX[0]),
                    (int)(rawY[2]-rawY[0]),(int)corners[0].u,(int)corners[0].v,
                    (int)corners[1].u,(int)corners[2].v,clut,
                    raw?0x808080u:colors[0],semi)) return;
            }
            /* Per-polygon texture pages do not change later sprite state. */
            /* Full-screen overlays (fades, night filters) stretch across a
             * widened view; otherwise they mask only the 4:3 centre. */
            if (packet->table == 0 &&
                !(packet->flags & (RAGE_CAPTURE_PACKET_3D | RAGE_CAPTURE_PACKET_SKY)) &&
                s_overscanX > 0.0f && minX <= 0 && minY <= 0 && maxX >= 320 &&
                maxY >= s_overlayHeight) {
                for (vertex = 0; vertex < count; vertex++) {
                    if (rawX[vertex] <= 0.0f) rawX[vertex] = -s_overscanX;
                    else if (rawX[vertex] >= 320.0f)
                        rawX[vertex] = 320.0f + s_overscanX;
                }
            }
            {

                int smoothSky = textured && quad &&
                    CapturePacketIsMainSky(packet) &&
                    ModernSkyBuildSmoothQuad(packet, s_skyPacketCamera,
                                             s_skyPresentationCamera, rawX, rawY);
                for (vertex = 0; vertex < count; vertex++) {
                    if (!smoothSky &&
                        CapturePacketIsMainSky(packet))
                    ModernSkyReprojectPoint(s_skyPacketCamera,
                                            s_skyPresentationCamera,
                                            &rawX[vertex], &rawY[vertex]);
                }
                if (!textured && quad &&
                    CapturePacketIsMainSky(packet))
                    ModernSkyExtendBand(rawX, rawY, s_logicalW);
                for (vertex = 0; vertex < count; vertex++)
                    ModernOrtho(&corners[vertex], rawX[vertex], rawY[vertex]);
            }
            for (vertex = 0; vertex < count; vertex++) {
                ModernVertex *out = &corners[vertex];
                uint32_t color = raw && textured ? 0x808080u : colors[vertex];
                out->color[0] = (uint8_t)(color & 0xFFu);
                out->color[1] = (uint8_t)((color >> 8) & 0xFFu);
                out->color[2] = (uint8_t)((color >> 16) & 0xFFu);
                out->color[3] = (uint8_t)(semi ? 0 : 255);
                out->attr = textured ? prim_tpage : (prim_tpage | 0x8000u);
                out->twin = state->twin;
                out->clut = clut;
            }
            {
                uint32_t abr = (prim_tpage >> 5) & 3u;
                int pipeline = (semi && abr == 2u) ? MODERN_PIPE_2D_SUB
                                                   : MODERN_PIPE_2D;
                if(s_haveSkyAtlas&&textured&&(packet->flags&RAGE_CAPTURE_PACKET_SKY)&&
                   (prim_tpage&0x19fu)==0x18u&&clut==0x798Eu&&
                   state->twin==0x0000FFFFu)
                    pipeline=(semi&&abr==2u)?MODERN_PIPE_SKY_ATLAS_SUB:MODERN_PIPE_SKY_ATLAS;
                ModernSpan *span = ModernOverlayBatchesBegin(&s_overlay,
                                                              pipeline, &spanState);
                if (quad) ModernOverlayBatchesEmitQuad(&s_overlay, span, corners);
                else ModernOverlayBatchesEmitTriangle(&s_overlay, span, corners);
            }
        } else if (isRect) {
            ModernVertex corners[4];
            int sizeMode = (int)((command >> 3) & 3u);
            int cursor = 1;
            uint32_t xy, uvWord = 0, clut = 0;
            int px, py, w, h;
            int u0 = 0, v0 = 0;
            xy = words[cursor++];
            px = (int)((xy & 0x7FFu) ^ 1024) - 1024;
            py = (int)(((xy >> 16) & 0x7FFu) ^ 1024) - 1024;
            if (textured) {
                uvWord = words[cursor++];
                u0 = (int)(uvWord & 0xFFu);
                v0 = (int)((uvWord >> 8) & 0xFFu);
                clut = (uvWord >> 16) & 0xFFFFu;
            }
            if (sizeMode == 0) {
                uint32_t wh = words[cursor++];
                w = (int)(wh & 0x3FFu);
                h = (int)((wh >> 16) & 0x1FFu);
            } else if (sizeMode == 1) {
                w = h = 1;
            } else if (sizeMode == 2) {
                w = h = 8;
            } else {
                w = h = 16;
            }
            px += state->offsetX;
            py += state->offsetY;
            if(textured&&ModernEmitUiAtlas(state,&spanState,px,py,w,h,u0,v0,clut,raw?0x808080u:words[0],semi))return;

            if (packet->table == 0 && s_overscanX > 0.0f && !textured && px <= 0 && py <= 0 &&
                px + w >= 320 && py + h >= s_overlayHeight) {
                /* Full-screen fade/filter tiles cover the widened view. */
                px = (int)(-s_overscanX - 1.0f);
                w = 320 - 2 * px;
            }
            {
                int vertex;
                for (vertex = 0; vertex < 4; vertex++) {
                    ModernVertex *out = &corners[vertex];
                    int right = vertex & 1;
                    int bottom = vertex >> 1;
                    memset(out, 0, sizeof(*out));
                    ModernOrtho(out, (float)(px + (right ? w : 0)),
                                (float)(py + (bottom ? h : 0)));
                    out->u = (float)(u0 + (right ? w : 0));
                    out->v = (float)(v0 + (bottom ? h : 0));
                    {
                        uint32_t color = raw && textured ? 0x808080u
                                                        : (words[0] & 0xFFFFFFu);
                        out->color[0] = (uint8_t)(color & 0xFFu);
                        out->color[1] = (uint8_t)((color >> 8) & 0xFFu);
                        out->color[2] = (uint8_t)((color >> 16) & 0xFFu);
                        out->color[3] = (uint8_t)(semi ? 0 : 255);
                    }
                    out->attr = textured ? state->tpage
                                         : (state->tpage | 0x8000u);
                    out->twin = state->twin;
                    out->clut = clut;
                }
            }
            {
                uint32_t abr = (state->tpage >> 5) & 3u;
                int pipeline = (semi && abr == 2u) ? MODERN_PIPE_2D_SUB
                                                   : MODERN_PIPE_2D;
                ModernSpan *span;
                span = ModernOverlayBatchesBegin(&s_overlay, pipeline,
                                                  &spanState);
                ModernOverlayBatchesEmitQuad(&s_overlay, span, corners);
            }
        } else if (isLine) {
            /* Fixed two/three-point lines; expand each segment to a thin
             * quad, PS1-style single-pixel thickness. */
            int points[8][2];
            uint32_t colors[8];
            int count = 0;
            int cursor = 1;
            int vertex;
            colors[0] = words[0] & 0xFFFFFFu;
            while (cursor < packet->size && count < 8) {
                uint32_t word;
                if (count > 0 && gouraud) {
                    if (cursor >= packet->size) break;
                    colors[count] = words[cursor++] & 0xFFFFFFu;
                }
                if (cursor >= packet->size) break;
                word = words[cursor++];
                if ((word & 0xF000F000u) == 0x50005000u && count >= 2) break;
                points[count][0] =
                    (int)((word & 0x7FFu) ^ 1024) - 1024 + state->offsetX;
                points[count][1] =
                    (int)(((word >> 16) & 0x7FFu) ^ 1024) - 1024 +
                    state->offsetY;
                if (count > 0 && !gouraud) colors[count] = colors[0];
                count++;
            }
            for (vertex = 0; vertex + 1 < count; vertex++) {
                ModernVertex corners[4];
                int x0 = points[vertex][0], y0 = points[vertex][1];
                int x1 = points[vertex + 1][0], y1 = points[vertex + 1][1];
                int horizontal = abs(x1 - x0) >= abs(y1 - y0);
                int corner;
                for (corner = 0; corner < 4; corner++) {
                    ModernVertex *out = &corners[corner];
                    int end = corner & 1;
                    int side = corner >> 1;
                    float px = (float)(end ? x1 : x0);
                    float py = (float)(end ? y1 : y0);
                    if (horizontal) py += side;
                    else px += side;
                    memset(out, 0, sizeof(*out));
                    ModernOrtho(out, px, py);
                    {
                        uint32_t color = colors[end ? vertex + 1 : vertex];
                        out->color[0] = (uint8_t)(color & 0xFFu);
                        out->color[1] = (uint8_t)((color >> 8) & 0xFFu);
                        out->color[2] = (uint8_t)((color >> 16) & 0xFFu);
                        out->color[3] = (uint8_t)(semi ? 0 : 255);
                    }
                    out->attr = state->tpage | 0x8000u;
                    out->twin = state->twin;
                    out->clut = 0;
                }
                {
                    ModernSpan *span =
                        ModernOverlayBatchesBegin(&s_overlay, MODERN_PIPE_2D,
                                                  &spanState);
                    ModernOverlayBatchesEmitQuad(&s_overlay, span, corners);
                }
            }
        }
    }
}

/* ---- captured PS1 2D -> overlay vertex/span lists ---- */

static void ModernBuildSessionTachometer(void) {
    RageRetailTachometer frame={0};RageTachometerQuad quads[7];
    if(!SessionProviderTachometer(&frame))return;
    int count=RenderRetailTachometerBuild(&frame,HudRightX(0),quads);
    if(!count)return;
    const int slot=MODERN_ONLINE_TACHOMETER_SLOT;
    if(s_uiTextures[slot]&&s_tachometerRevision!=frame.revision){
        SDL_ReleaseGPUTexture(s_device,s_uiTextures[slot]);s_uiTextures[slot]=NULL;
    }
    if(!ModernUploadUi(slot,frame.atlas,RAGE_TACHO_ATLAS_WIDTH,RAGE_TACHO_ATLAS_HEIGHT))return;
    s_tachometerRevision=frame.revision;
    for(int i=0;i<count;i++){
        const RageTachometerQuad *q=&quads[i];
        if(q->textured){
            if(s_overlay.spanCount>=s_overlay.spanCapacity)return;
            ModernSpan *span=&s_overlay.spans[s_overlay.spanCount++];memset(span,0,sizeof(*span));
            span->pipeline=MODERN_PIPE_UI_IMAGE;span->count=1;span->imageSlot=(uint8_t)slot;
            span->pass=0;span->layer=MODERN_LAYER_HUD;
            ModernVertex top,bottom;ModernOrtho(&top,q->xy[0][0],q->xy[0][1]);
            ModernOrtho(&bottom,q->xy[3][0],q->xy[3][1]);
            span->imageRect[0]=top.x;span->imageRect[1]=top.y;span->imageRect[2]=bottom.x;span->imageRect[3]=bottom.y;
            span->imageUV[0]=(float)q->u/RAGE_TACHO_ATLAS_WIDTH;span->imageUV[1]=(float)q->v/RAGE_TACHO_ATLAS_HEIGHT;
            span->imageUV[2]=(float)(q->u+q->w)/RAGE_TACHO_ATLAS_WIDTH;span->imageUV[3]=(float)(q->v+q->h)/RAGE_TACHO_ATLAS_HEIGHT;
            memcpy(span->imageTint,q->color,sizeof(span->imageTint));
        }else{
            ModernVertex vertices[4]={{0}};
            for(int v=0;v<4;v++){
                ModernOrtho(&vertices[v],q->xy[v][0],q->xy[v][1]);
                for(int c=0;c<4;c++)vertices[v].color[c]=(uint8_t)fminf(255,fmaxf(0,q->color[c]*255));
                vertices[v].attr=0x8000u;
            }
            ModernSpan *span=ModernOverlayBatchesBegin(&s_overlay,MODERN_PIPE_2D,NULL);
            ModernOverlayBatchesEmitQuad(&s_overlay,span,vertices);
        }
    }
}

static void ModernBuildOverlayFrame(const RageSceneSnapshot *snapshot) {
    if(SessionProviderActive()) {
        ModernOverlayBatchesReset(&s_overlay,0,MODERN_LAYER_HUD);
        s_hudFrame=1;
        ModernBuildSessionTachometer();
        s_skyPresentationCamera=NULL;s_skyPacketCamera=NULL;return;
    }
    s_hudFrame=snapshot->sceneId==12||snapshot->sceneId==17;
    s_haveSkyAtlas=ModernRefreshSkyAtlas(ModernNativeGpuPreparedWorld());

    Modern2DState state2d;
    int i;

    ModernOverlayBatchesReset(&s_overlay, 0, MODERN_LAYER_HUD);
    s_skyPacketCamera = NULL;
    s_skyPresentationCamera = NULL;
    if (s_config.modernFps != RAGE_MODERN_FPS_LOGIC) {
        const RenderWorld *previous = GameRenderWorldPrevious();
        const RenderWorld *presentation = ModernNativeGpuPreparedWorld();
        if (presentation != NULL && presentation->hasCamera) {
            s_skyPresentationCamera = &presentation->camera;
            if (previous != NULL && previous->hasCamera &&
                previous->camera.skyAssetKey == presentation->camera.skyAssetKey &&
                previous->camera.skyCloudRow == presentation->camera.skyCloudRow)
                s_skyPacketCamera = &previous->camera;
        }
    }
    if (RuntimeConfigEnabled("diagnostics.sky_trace") &&
        s_skyPacketCamera != NULL && s_skyPresentationCamera != NULL) {
        fprintf(stderr,
                "rage-port: sky-present frame=%u source=%.3f,%.3f,%.3f "
                "target=%.3f,%.3f,%.3f\n",
                snapshot->frameCounter,
                s_skyPacketCamera->skyGridOrigin.x,
                s_skyPacketCamera->skyGridOrigin.y,
                s_skyPacketCamera->skyGridColumn.z,
                s_skyPresentationCamera->skyGridOrigin.x,
                s_skyPresentationCamera->skyGridOrigin.y,
                s_skyPresentationCamera->skyGridColumn.z);
    }

    ModernOverlayStateInit(&state2d, snapshot->displayPageY);

    /* DrawSkyBackground's exact screen-space primitives are part of the
     * modern render, not a classic framebuffer fallback. Their source tag is
     * required because far terrain shares the same OT buckets. */
    for (i = 0; i < snapshot->packetCount; i++) {
        const RageCapturePacket *packet = &snapshot->packets[i];
        if (packet->flags & RAGE_CAPTURE_PACKET_3D) continue;
        uint32_t command = packet->words[0] >> 24;
        if (packet->table != 0) continue;
        if ((packet->flags & RAGE_CAPTURE_PACKET_SKY) != 0) {
            s_overlay.currentLayer = MODERN_LAYER_SKY;
            ModernReplay2DPacket(packet, &state2d);
            continue;
        }
        if (packet->bucket >= MODERN_BACKGROUND_BUCKET && command < 0xE0u) {
            continue;
        }
        if(s_hudFrame&&!CapturePacketKeepForOwnHud(packet))continue;
        s_overlay.currentLayer = MODERN_LAYER_HUD;
        ModernReplay2DPacket(packet, &state2d);
    }

    /* The native mirror supplies its own world and backdrop. Retain only
     * captured 2D framing/text, seeded with the main table's final GPU state
     * so the original slide-in clipping still applies. */
    s_overlay.currentPass = 1;
    s_overlay.currentLayer = MODERN_LAYER_MIRROR_FOREGROUND;
    for (i = 0; i < snapshot->packetCount; i++) {
        const RageCapturePacket *packet = &snapshot->packets[i];
        if (packet->flags & RAGE_CAPTURE_PACKET_3D) continue;
        uint32_t command = packet->words[0] >> 24;
        if (packet->table != 1) continue;
        if(s_hudFrame&&!CapturePacketKeepForOwnHud(packet))continue;
        if (command < 0xE0u &&
            (!state2d.hasScissor ||
             packet->bucket >= MODERN_BACKGROUND_BUCKET)) {
            continue;
        }
        ModernReplay2DPacket(packet, &state2d);
    }
    s_overlay.currentPass = 0;
    s_overlay.currentLayer = MODERN_LAYER_HUD;
}

/* ---- rendering ---- */

/* The texture the frame chain ends in: composite > fxaa > raw target. */
static SDL_GPUTexture *ModernPresentTexture(void) {
    if (ModernCompositeActive() &&
        s_finalTarget != NULL && s_pipeComposite != NULL) {
        return s_finalTarget;
    }
    if (s_config.modernPost != RAGE_MODERN_POST_NONE && s_postTarget != NULL) {
        return s_postTarget;
    }
    return s_target;
}

static void ModernFullscreenPass(SDL_GPUCommandBuffer *cmd,
                                 SDL_GPUGraphicsPipeline *pipeline,
                                 SDL_GPUTexture *target,
                                 SDL_GPUTexture *sources[], int sourceCount, int studio) {
    const SDL_GPUColorTargetInfo color = {
        .texture = target,
        .load_op = SDL_GPU_LOADOP_DONT_CARE,
        .store_op = SDL_GPU_STOREOP_STORE,
    };
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(cmd, &color, 1, NULL);
    SDL_GPUTextureSamplerBinding bindings[2];
    int i;
    if (pass == NULL) return;
    for (i = 0; i < sourceCount && i < 2; i++) {
        bindings[i].texture = sources[i];
        bindings[i].sampler = s_samplerLinear;
    }
    SDL_BindGPUGraphicsPipeline(pass, pipeline);
    SDL_BindGPUFragmentSamplers(pass, 0, bindings, (Uint32)sourceCount);
    if (pipeline == s_pipeComposite) {
        /* The garage background joins native UI drawn after this pass. Both
         * sides of its viewport must use the same display-space colours. */
        const float controls[4] = {studio ? 1.0f : RAGE_MODERN_BRIGHTNESS_BASELINE * s_config.modernBrightness,
                                   studio ? 0.0f : (float)s_config.modernGrading, 0, 0};
        SDL_PushGPUFragmentUniformData(cmd, 0, controls, sizeof(controls));
    }
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    SDL_EndGPURenderPass(pass);
}

/* The colour behind the replayed sky tiles. On hardware the sky sits on a
 * frame buffer already filled with sky colour, so any sub-pixel crack between
 * rolled cloud rows or a discarded edge texel is invisible. Clearing to black
 * turned those cracks into horizontal black lines on banked roads (#37). */
static SDL_FColor ModernSkyClearColor(void) {
    SDL_FColor color = {0.0f, 0.0f, 0.0f, 1.0f};
    const RenderCamera *camera = s_skyPresentationCamera;

    if (camera != NULL) {
        color.r = camera->skyColor.x;
        color.g = camera->skyColor.y;
        color.b = camera->skyColor.z;
    }
    return color;
}

static void ModernRenderOverlaySelection(SDL_GPUCommandBuffer *cmd,
                                         SDL_GPUTexture *vram, int passNumber,
                                         uint32_t layerMask, int clearColor) {
    SDL_GPUGraphicsPipeline *pipelines[2] = {s_pipe2d, s_pipe2dSub};
    SDL_GPUColorTargetInfo color = {
        .texture = s_target,
        .clear_color = layerMask == (1u << MODERN_LAYER_SKY)
                           ? ModernSkyClearColor()
                           : (SDL_FColor){0.0f, 0.0f, 0.0f, 1.0f},
        .load_op = clearColor ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD,
        .store_op = SDL_GPU_STOREOP_STORE,
    };
    SDL_GPUDepthStencilTargetInfo depth = {
        .texture = s_depth,
        .clear_depth = 1.0f,
        .load_op = SDL_GPU_LOADOP_CLEAR,
        .store_op = SDL_GPU_STOREOP_DONT_CARE,
    };
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(cmd, &color, 1, &depth);
    SDL_GPUGraphicsPipeline *bound = NULL;
    SDL_GPUBufferBinding vertex = {.buffer = s_vertexBuffer, .offset = 0};
    SDL_GPUTextureSamplerBinding texture = {.texture = vram,
                                            .sampler = s_sampler};
    int spanIndex;
    int usingSkyAtlas=0;
    if (pass == NULL) return;
    SDL_BindGPUVertexBuffers(pass, 0, &vertex, 1);
    SDL_BindGPUFragmentSamplers(pass, 0, &texture, 1);
    for (spanIndex = 0; spanIndex < s_overlay.spanCount; spanIndex++) {
        const ModernSpan *span = &s_overlay.spans[spanIndex];
        SDL_Rect scissor = {0, 0, s_targetW, s_targetH};
        if (span->pass != passNumber || span->count == 0 ||
            (layerMask & (1u << span->layer)) == 0) continue;
        if(span->pipeline==MODERN_PIPE_SKY_ATLAS||span->pipeline==MODERN_PIPE_SKY_ATLAS_SUB){
            SDL_GPUGraphicsPipeline *sky=span->pipeline==MODERN_PIPE_SKY_ATLAS?s_pipeSkyAtlas:s_pipeSkyAtlasSub;
            SDL_GPUTextureSamplerBinding image={s_uiTextures[MODERN_SKY_ATLAS_SLOT],s_skyAtlasSampler};
            SDL_BindGPUGraphicsPipeline(pass,sky);
            SDL_BindGPUFragmentSamplers(pass,0,&image,1);
            if(span->hasScissor)scissor=span->scissor;
            SDL_SetGPUScissor(pass,&scissor);
            SDL_DrawGPUPrimitives(pass,(Uint32)span->count,1,(Uint32)span->start,0);
            bound=NULL;usingSkyAtlas=1;continue;
        }
        if(usingSkyAtlas){SDL_BindGPUFragmentSamplers(pass,0,&texture,1);usingSkyAtlas=0;}
        if(span->pipeline==MODERN_PIPE_UI_IMAGE||span->pipeline==MODERN_PIPE_UI_ATLAS) {
            struct {float rect[4],uv[4],tint[4];} uniform;
            memcpy(uniform.rect,span->imageRect,sizeof(uniform.rect));
            memcpy(uniform.uv,span->imageUV,sizeof(uniform.uv));
            memcpy(uniform.tint,span->imageTint,sizeof(uniform.tint));
            SDL_GPUTextureSamplerBinding image={.texture=s_uiTextures[span->imageSlot],.sampler=s_sampler};
            if(span->pipeline==MODERN_PIPE_UI_ATLAS){
                SDL_GPUTextureSamplerBinding sources[2]={image,texture};
                struct {uint32_t state[4];float rect[4];} source={{span->imagePage,span->imageClut,span->imageSemi,0},{0}};
                memcpy(source.rect,span->imageSourceRect,sizeof(source.rect));
                SDL_BindGPUGraphicsPipeline(pass,s_pipeUiAtlas);
                SDL_BindGPUFragmentSamplers(pass,0,sources,2);
                SDL_PushGPUFragmentUniformData(cmd,0,&source,sizeof(source));
            }else{
                SDL_BindGPUGraphicsPipeline(pass,s_pipeUiImage);
                SDL_BindGPUFragmentSamplers(pass,0,&image,1);
            }
            SDL_PushGPUVertexUniformData(cmd,0,&uniform,sizeof(uniform));
            if(span->hasScissor)scissor=span->scissor;
            SDL_SetGPUScissor(pass,&scissor);
            SDL_DrawGPUPrimitives(pass,6,1,0,0);
            SDL_BindGPUFragmentSamplers(pass,0,&texture,1);
            bound=NULL;
            continue;
        }
        if (pipelines[span->pipeline] != bound) {
            bound = pipelines[span->pipeline];
            SDL_BindGPUGraphicsPipeline(pass, bound);
        }
        if (span->hasScissor) scissor = span->scissor;
        SDL_SetGPUScissor(pass, &scissor);
        SDL_DrawGPUPrimitives(pass, (Uint32)span->count, 1,
                              (Uint32)span->start, 0);
    }

    SDL_EndGPURenderPass(pass);
}

static void ModernCompositeNativeMirror(SDL_GPUCommandBuffer *cmd, float panelY) {
    float visibleTop = panelY < 0.0f ? 0.0f : panelY;
    float visibleBottom = panelY + 36.0f;
    float sourceTop;
    SDL_GPUBlitInfo blit = {0};

    if (visibleBottom > 240.0f) visibleBottom = 240.0f;
    if (visibleBottom <= visibleTop) return;
    sourceTop = visibleTop - panelY;
    blit.source.texture = s_mirrorTarget;
    blit.source.y = (Uint32)lroundf(
        sourceTop * (float)s_mirrorTargetH / 36.0f);
    blit.source.w = (Uint32)s_mirrorTargetW;
    blit.source.h = (Uint32)lroundf(
        (visibleBottom - visibleTop) * (float)s_mirrorTargetH / 36.0f);
    blit.destination.texture = s_target;
    blit.destination.x = (Uint32)lroundf(
        (86.0f + s_overscanX) * (float)s_targetW / s_logicalW);
    blit.destination.y = (Uint32)lroundf(
        visibleTop * (float)s_targetH / 240.0f);
    blit.destination.w = (Uint32)lroundf(
        148.0f * (float)s_targetW / s_logicalW);
    blit.destination.h = (Uint32)lroundf(
        (visibleBottom - visibleTop) * (float)s_targetH / 240.0f);
    blit.load_op = SDL_GPU_LOADOP_LOAD;
    /* A physical rear-view mirror swaps left and right. Rendering from a
     * rear camera supplies the scene; flipping at composition supplies the
     * reflection instead of a turn-your-head view. */
    blit.flip_mode = SDL_FLIP_HORIZONTAL;
    blit.filter = s_config.modernTextureFilterLinear
                      ? SDL_GPU_FILTER_LINEAR
                      : SDL_GPU_FILTER_NEAREST;
    SDL_BlitGPUTexture(cmd, &blit);
}

static SDL_GPUTexture *ModernCaptureVramSnapshot(void *context) {
    if (context) *(bool *)context=true;
    SDL_GPUTexture *source = Psyz_VideoSnapshotVramTexture_SDL3GPU();
    if (!ModernVramSnapshotCopy(s_device, source, &s_ownedSampledVram))
        return NULL;
    return s_ownedSampledVram;
}

static int ModernCompareProfileInterval(const void *a, const void *b) {
    const Uint64 x = *(const Uint64 *)a, y = *(const Uint64 *)b;
    return (x > y) - (x < y);
}

static int ModernHasUiImages(const RageSceneSnapshot *snapshot) {
    /* The replacement title menu is native even without an installed HD pack. */
    if(snapshot->sceneId==GAME_SCENE_BOOT_LOGO||snapshot->sceneId==GAME_SCENE_FRONTEND||snapshot->sceneId==GAME_SCENE_MENU||snapshot->sceneId==GAME_SCENE_MEMORY_CARD||snapshot->sceneId==GAME_SCENE_ROUND||PortConsoleAuxActive())return 1;

    if(ModernAssetsHasUiScene(snapshot->sceneId))return 1;
    return 0;
}

void ModernFrameTexturesReady(void) {
    if (!ModernPresentationActive() || !s_device || !s_resourcesReady) return;
    const RageSceneSnapshot *snapshot = CapturePrevious();
    if (!snapshot->faceCount ||
        (snapshot->displayHeight && snapshot->displayHeight != 240)) return;
    /* Match the existing previous-frame presentation convention. All game
     * transfers have completed here; a subsequent presentation can reuse this
     * private image without sampling a partially updated live VRAM. Resource
     * initialization/recovery can still capture at the normal present hook. */
    SDL_GPUTexture *captured = ModernVramSnapshotForFrame(
        &s_sampledVram, snapshot->frameCounter,
        TrackAssetIdentityRevision(), ModernAssetsGeneration(),
        ModernCaptureVramSnapshot, NULL);
    if (RuntimeConfigEnabled("diagnostics.performance_trace"))
        fprintf(stderr, "presentation-snapshot frame=%u ready=%d\n",
            snapshot->frameCounter, captured != NULL);
}

/* Signed edge distances of the wheel footprint on the studio floor, in
 * viewport pixels. Both the floor and the car use the presentation camera. */
static int StudioShadowEdges(const RenderWorld *world, const float rect[4],
                             Vec3 edges[4]) {
    const Vec3 *axle[3] = {0};
    for (uint32_t i = 0; i < world->instanceCount; ++i) {
        const RenderMeshInstance *part = &world->instances[i];
        if (part->entity == RAGE_RENDER_PLAYER_CAR_ENTITY &&
            part->pass == RAGE_RENDER_PASS_MAIN &&
            part->component >= 2 && part->component <= 4)
            axle[part->component - 2] = &part->transform.position;
    }
    if (!axle[0] || !axle[1] || !axle[2]) return 0;
    /* Part 2 contains both rear tyres; parts 3 and 4 are individual fronts. */
    Vec3 across = {(axle[1]->x - axle[2]->x) * .5f, 0,
                   (axle[1]->z - axle[2]->z) * .5f};
    Vec3 forward = {(axle[1]->x + axle[2]->x) * .5f - axle[0]->x, 0,
                    (axle[1]->z + axle[2]->z) * .5f - axle[0]->z};
    Vec3 corners[4], center = {0};
    for (int i = 0; i < 4; ++i) {
        float side = i < 2 ? 1.10f : -1.10f;
        float length = i == 1 || i == 2 ? 1.16f : -.16f;
        Vec3 floor = {axle[0]->x + side * across.x + length * forward.x, 0,
                      axle[0]->z + side * across.z + length * forward.z};
        Vec3 view, clip;
        RenderWorldToView(&world->camera, &floor, &view);
        if (!RenderProject(&world->camera, &view, rect[2]/rect[3], &clip)) return 0;
        corners[i] = (Vec3){(1 + clip.x) * .5f * rect[2],
                            (1 - clip.y) * .5f * rect[3], 0};
        center.x += corners[i].x * .25f;
        center.y += corners[i].y * .25f;
    }
    for (int i = 0; i < 4; ++i) {
        Vec3 a = corners[i], b = corners[(i + 1) % 4];
        float dx = b.x - a.x, dy = b.y - a.y, norm = hypotf(dx, dy);
        if (norm < .01f) return 0;
        if (dy * (center.x - a.x) - dx * (center.y - a.y) < 0) norm = -norm;
        edges[i] = (Vec3){dy/norm, -dx/norm, (a.y*dx - a.x*dy)/norm};
    }
    return 1;
}

static int ModernRender(const RageSceneSnapshot *snapshot,int garage) {


    int menuFrame=garage || (!SessionProviderActive()&&ModernHasUiImages(snapshot)&&
        !GameRenderWorldSceneHas3d((GameSceneId)snapshot->sceneId));
    const RenderWorld *preparedWorld = ModernNativeGpuPreparedWorld();
    int nativeShowroom = menuFrame && MenuStudioScene(snapshot->sceneId) &&
        preparedWorld && preparedWorld->hasCamera && preparedWorld->instanceCount;
    s_overlayHeight=menuFrame&&snapshot->displayHeight==480?480:240;
    SDL_GPUCommandBuffer *cmd;
    SDL_GPUTexture *vram;
    static Uint64 profileBuildNs, profileSubmitNs, profilePrepareNs;
    static Uint64 profileFaces, profileVertices, profileSpans;
    static unsigned profileFrames;
    static Uint64 profileWindowStart, profilePrevious, profileIntervals[120];
    static unsigned long long profilePresented;
    static int profile = -1, profileTrace;
    Uint64 profileStart = 0, profileBuilt = 0;
    bool capturedAtRender=false;
    vram = ModernVramSnapshotForFrame(
        &s_sampledVram, snapshot->frameCounter,
        ModernPresentedTextureRevision(), ModernAssetsGeneration(),
        ModernCaptureVramSnapshot, &capturedAtRender);
    if (vram == NULL) return 0;
    if (profile < 0) {
        profile = RuntimeConfigEnabled("diagnostics.performance");
        profileTrace = RuntimeConfigEnabled("diagnostics.performance_trace");
    }
    if (profile) profileStart = SDL_GetTicksNS();
    ModernUiSetScene(SessionProviderActive()?12:snapshot->sceneId);
    s_hudFrame=snapshot->sceneId==12||snapshot->sceneId==17;
    OverlayLayout menuLayout={0};
    if(menuFrame)ConsoleSettingsLayout(s_targetW,s_targetH,&menuLayout);
    if(menuFrame) {
        Modern2DState state;
        ModernOverlayBatchesReset(&s_overlay,0,MODERN_LAYER_HUD);
        ModernOverlayStateInitHeight(&state,snapshot->displayPageY,s_overlayHeight);
        /* Native transition layers contain transparent 3D viewports. Keep a
         * neutral base behind every route, including its outgoing viewport. */
        if(snapshot->sceneId!=GAME_SCENE_BOOT_LOGO && snapshot->sceneId!=GAME_SCENE_ENTER_ROUND &&
           snapshot->sceneId!=GAME_SCENE_ROUND && snapshot->sceneId!=GAME_SCENE_ENTER_RACE){
         Modern2DState background={0};ModernSpan *span=ModernOverlayBatchesBegin(&s_overlay,0,&background);ModernVertex v[4]={0};
         for(int j=0;j<4;j++){v[j].x=j%2?1:-1;v[j].y=j/2?-1:1;v[j].w=1;v[j].attr=0x8000;v[j].color[0]=j<2?26:50;v[j].color[1]=j<2?30:54;v[j].color[2]=j<2?36:60;v[j].color[3]=255;}ModernOverlayBatchesEmitQuad(&s_overlay,span,v);}
        s_skyPacketCamera=s_skyPresentationCamera=NULL;
        for(int i=0;!garage && i<snapshot->packetCount;i++){
            const RageCapturePacket *packet=&snapshot->packets[i];
            if((nativeShowroom || PortMenuConsoleCoursePreview()) && (packet->flags&RAGE_CAPTURE_PACKET_3D)) continue;
            if((snapshot->sceneId!=GAME_SCENE_MENU&&snapshot->sceneId!=GAME_SCENE_MEMORY_CARD&&!PortConsoleAuxActive())||(snapshot->sceneId==GAME_SCENE_MENU&&PortMenuConsoleActive()&&(packet->flags&RAGE_CAPTURE_PACKET_3D))||(packet->words[0]>>24)>=0xe0) {
                int first=s_overlay.vertexCount, firstSpan=s_overlay.spanCount ? s_overlay.spanCount-1 : 0;
                ModernReplay2DPacket(packet,&state);
                if(snapshot->sceneId==GAME_SCENE_MENU&&(packet->flags&RAGE_CAPTURE_PACKET_3D)){
                    /* Legacy diorama triangles may extend far outside their
                     * viewport during carousel motion, especially in Duel. */
                    float previewRect[4];
                    if(PortMenuConsolePreview(previewRect)) {
                        float fit=menuLayout.scale;
                        SDL_Rect clip={(int)(menuLayout.x+previewRect[0]*fit),
                            (int)(menuLayout.y+previewRect[1]*fit),
                            (int)(previewRect[2]*fit),(int)(previewRect[3]*fit)};
                        for(int j=firstSpan;j<s_overlay.spanCount;j++) {
                            s_overlay.spans[j].hasScissor=1;s_overlay.spans[j].scissor=clip;
                        }
                    }
                    for(int j=first;j<s_overlay.vertexCount;j++){
                        ModernVertex *v=&s_overlay.vertices[j];
                        float px=(v->x+1)*s_logicalW*.5f-s_overscanX,py=(1-v->y)*s_overlayHeight*.5f;
                        float scale=menuLayout.scale;
                        float ox=menuLayout.x,oy=menuLayout.y;
                        int course=PortMenuConsoleCoursePreview();
                        v->x=(ox+(808+(px-(course?180:215))*(course?4.2f:3.0f))*scale)/(s_targetW*.5f)-1;
                        v->y=1-(oy+((course?330:310)+(py-300)*(course?2.1f:1.5f))*scale)/(s_targetH*.5f);
                    }
                }
            }
        }
    }
    else ModernBuildOverlayFrame(snapshot);
    if(nativeShowroom) {
        float rect[4]={garage==2?ONLINE_PAINT_X:ONLINE_GARAGE_X,ONLINE_GARAGE_Y,ONLINE_GARAGE_W,ONLINE_GARAGE_H};
        if(garage || PortMenuConsolePreview(rect)) {
            Modern2DState state={0};
            ModernSpan *span=ModernOverlayBatchesBegin(&s_overlay,0,&state);
            ModernVertex corners[4]={0};
            float scale=menuLayout.scale;
            float ox=menuLayout.x,oy=menuLayout.y;
            /* Continue the studio lighting through the 3D viewport. A soft
             * contact shadow grounds the car without a raised carousel. */
            Vec3 edges[4];
            int hasShadow = StudioShadowEdges(preparedWorld, rect, edges);
            int titlePreview = snapshot->sceneId == GAME_SCENE_FRONTEND;
            float castOffset = titlePreview ? .070f : .045f;
            float castOpacity = titlePreview ? .27f : .34f;
            float contactOpacity = titlePreview ? .28f : .38f;
            for(int row=0;row<20;row++)for(int col=0;col<36;col++) {
                for(int i=0;i<4;i++) {
                    float u=(col+i%2)/36.0f,v=(row+i/2)/20.0f;
                    float x=rect[0]+u*rect[2],y=rect[1]+v*rect[3];
                    float contact = hasShadow, castShadow = hasShadow;
                    for (int j=0;hasShadow && j<4;j++) {
                        float distance=edges[j].x*u*rect[2]+edges[j].y*v*rect[3]+edges[j].z;
                        float weight=fminf(1,fmaxf(0,.5f+distance/(.11f*rect[3])));
                        contact*=weight*weight*(3-2*weight);
                        /* The key is above the near side of the car. Its soft
                         * cast shadow extends past the contact footprint. */
                        float castDistance=distance-edges[j].x*castOffset*rect[2]+edges[j].y*.028f*rect[3];
                        weight=fminf(1,fmaxf(0,.5f+castDistance/(.16f*rect[3])));
                        castShadow*=weight*weight*(3-2*weight);
                    }
                    unsigned shade=(unsigned)(MenuShowroomShade(x/1280,y/720)*(1-contactOpacity*contact)*(1-castOpacity*castShadow));
                    corners[i].x=(ox+x*scale)/(s_targetW*.5f)-1;
                    corners[i].y=1-(oy+y*scale)/(s_targetH*.5f);
                    corners[i].w=1;corners[i].attr=0x8000;
                    corners[i].color[0]=shade;corners[i].color[1]=shade+4;
                    corners[i].color[2]=shade+10;corners[i].color[3]=255;
                }
                ModernOverlayBatchesEmitQuad(&s_overlay,span,corners);
            }
        }
    }
    if (profile) profileBuilt = SDL_GetTicksNS();
    cmd = SDL_AcquireGPUCommandBuffer(s_device);
    if (cmd == NULL) return 0;
    if (s_overlay.vertexCount > 0) {
        SDL_GPUCopyPass *copy;
        void *mapped = SDL_MapGPUTransferBuffer(s_device, s_vertexTransfer,
                                                true);
        if (mapped == NULL) {
            SDL_CancelGPUCommandBuffer(cmd);
            return 0;
        }
        memcpy(mapped, s_overlay.vertices,
               s_overlay.vertexCount * sizeof(ModernVertex));
        SDL_UnmapGPUTransferBuffer(s_device, s_vertexTransfer);
        copy = SDL_BeginGPUCopyPass(cmd);
        if (copy == NULL) {
            SDL_CancelGPUCommandBuffer(cmd);
            return 0;
        }
        {
            const SDL_GPUTransferBufferLocation source = {
                .transfer_buffer = s_vertexTransfer, .offset = 0};
            const SDL_GPUBufferRegion destination = {
                .buffer = s_vertexBuffer,
                .offset = 0,
                .size = (Uint32)(s_overlay.vertexCount * sizeof(ModernVertex))};
            SDL_UploadToGPUBuffer(copy, &source, &destination, true);
        }
        SDL_EndGPUCopyPass(copy);
    }
    if(menuFrame) {
        ModernRenderOverlaySelection(cmd,vram,0,1u<<MODERN_LAYER_HUD,1);
        float rect[4]={garage==2?ONLINE_PAINT_X:ONLINE_GARAGE_X,ONLINE_GARAGE_Y,ONLINE_GARAGE_W,ONLINE_GARAGE_H};
        if(nativeShowroom && (garage || PortMenuConsolePreview(rect))) {
            float scale=menuLayout.scale;
            SDL_GPUViewport viewport={
                menuLayout.x+rect[0]*scale,
                menuLayout.y+rect[1]*scale,
                rect[2]*scale,rect[3]*scale,0,1};
            ModernNativeGpuDrawPreview(cmd,s_target,s_depth,&viewport);
        }
    }
    else {
        static uint64_t reportedIncompleteFrame = UINT64_MAX;
        int nativeSky = SessionProviderActive() ||
            !RuntimeConfigEnabled("diagnostics.legacy_atmosphere");
#ifdef RAGE_FILAMENT_LAB
        if (s_labWorld && snapshot->sceneId==GAME_SCENE_RACE) {
            if (!UploadLabWorld(cmd)) {
                SDL_CancelGPUCommandBuffer(cmd);
                return 0;
            }
        } else
#endif
        {
            if (!nativeSky)
                ModernRenderOverlaySelection(cmd, vram, 0,
                                             1u << MODERN_LAYER_SKY, 1);
            ModernNativeGpuDraw(cmd, s_target, s_depth, nativeSky, nativeSky, s_targetW, s_targetH);
            if (s_config.modernSsao && ModernSsaoReady()) {
                ModernSsaoView view;

                if (ModernNativeGpuMainView(&view))
                    ModernSsaoApply(cmd, s_target, s_depth, &view);
            }
            if (!ModernNativeGpuWorldComplete() &&
                reportedIncompleteFrame != snapshot->frameCounter) {
                reportedIncompleteFrame = snapshot->frameCounter;
                fprintf(stderr,
                        "rage-port: incomplete native world at frame %u; "
                        "legacy 3D fallback is disabled\n",
                        snapshot->frameCounter);
            }
        }
        if (!s_skyOnlyDiagnostic)
            ModernRenderOverlaySelection(cmd, vram, 0,
                                         1u << MODERN_LAYER_HUD, 0);
#ifdef RAGE_FILAMENT_LAB
        if (s_labWorld) {
            if (s_labWorld->hasMirrorCamera && s_labWorld->mirrorActive)
                ModernCompositeNativeMirror(cmd,s_labWorld->mirrorPanelY);
        } else
#endif
        if (!s_skyOnlyDiagnostic && ModernNativeGpuHasMirrorDraws()) {
            ModernNativeGpuDrawMirror(cmd, s_mirrorTarget, s_mirrorDepth,
                                      s_mirrorTargetW, s_mirrorTargetH);
            ModernCompositeNativeMirror(cmd,ModernNativeGpuMirrorPanelY());
        }
        if (!s_skyOnlyDiagnostic)
            ModernRenderOverlaySelection(
                cmd, vram, 1, 1u << MODERN_LAYER_MIRROR_FOREGROUND, 0);
    }

    {
        SDL_GPUTexture *chain = s_target;

        if (s_config.modernPost != RAGE_MODERN_POST_NONE &&
            s_pipePost != NULL && s_postTarget != NULL) {
            SDL_GPUTexture *sources[1];
            sources[0] = chain;
            ModernFullscreenPass(cmd, s_pipePost, s_postTarget, sources, 1, nativeShowroom);
            chain = s_postTarget;
        }
        if (ModernCompositeActive() &&
            s_pipeComposite != NULL && s_finalTarget != NULL) {
            SDL_GPUTexture *sources[1];
            sources[0] = chain;
            ModernFullscreenPass(cmd, s_pipeComposite, s_finalTarget, sources, 1, nativeShowroom);
        }
    }
    if(getenv("PSYZ_HEADLESS")){
    if(!garage && !s_skyOnlyDiagnostic)PortRaceHudRenderTarget(s_device,cmd,ModernPresentTexture(),s_targetW,s_targetH);
    if(!garage && !SessionProviderActive())PortMainMenuRenderTarget(s_device,cmd,ModernPresentTexture(),s_targetW,s_targetH,snapshot->sceneId==GAME_SCENE_MENU);
    }
    if (s_ringEnabled && s_ring[s_ringNext] != NULL) {
        const SDL_GPUBlitInfo blit = {
            .source = {.texture = ModernPresentTexture(),
                       .w = (Uint32)s_targetW,
                       .h = (Uint32)s_targetH},
            .destination = {.texture = s_ring[s_ringNext],
                            .w = (Uint32)s_targetW,
                            .h = (Uint32)s_targetH},
            .load_op = SDL_GPU_LOADOP_DONT_CARE,
            .filter = SDL_GPU_FILTER_NEAREST,
        };
        SDL_BlitGPUTexture(cmd, &blit);
        s_ringFrame[s_ringNext] = snapshot->frameCounter;
        if (!RenderWorldSnapshotCopy(&s_ringWorlds[s_ringNext], ModernPresentedWorld())) {
            RenderWorldSnapshotRelease(&s_ringWorlds[s_ringNext]);
            fprintf(stderr, "rage-port: cannot retain render world for history frame %u\n",
                    snapshot->frameCounter);
        }
        TrackTextureGenerationRelease(s_ringGenerations[s_ringNext]);
        s_ringGenerations[s_ringNext] = NativeAssetImporterRetainTextures(
            ModernPresentedTextureRevision());
        s_ringT[s_ringNext] = -1.0f;
        if (s_ringScene != NULL) {
            memcpy(&s_ringScene[s_ringNext], snapshot, sizeof(*snapshot));
        }
        s_ringNext = (s_ringNext + 1) % MODERN_RING;
    }
    /* All uploads/cache identities above are speculative until submission.
     * Retire the complete presentation resource generation on failure: a
     * texture-cache hit must never refer to an upload that was discarded. */
    static int injectedSubmitFailure, failureConfigured, failureRequested;
    static unsigned long requestedFrame;
    if (!failureConfigured) {
        const char *failFrame = SDL_getenv("RAGE_PORT_MODERN_FAIL_SUBMIT_FRAME");
        char *failEnd = NULL;
        requestedFrame = failFrame != NULL ? strtoul(failFrame, &failEnd, 10) : 0;
        failureRequested = failFrame != NULL && failEnd != failFrame &&
            *failEnd == '\0';
        failureConfigured = 1;
    }
    int inject = !injectedSubmitFailure && failureRequested &&
                 requestedFrame == snapshot->frameCounter;
    int submitted;
    if (inject) {
        injectedSubmitFailure = 1;
        SDL_CancelGPUCommandBuffer(cmd);
        submitted = 0;
        fprintf(stderr, "rage-port: injected modern submit failure frame=%u\n",
                snapshot->frameCounter);
    }
#ifdef RAGE_FILAMENT_LAB
    else if (s_labWorld && LabPipelined()) {
        if (profile && RuntimeConfigEnabled("diagnostics.frame_timing"))
            RenderLabTraceCompletion(cmd,snapshot->frameCounter,snapshot->sceneId,g_PlayerCar.trackPointIndex);
        // Let SDL keep its internal fence until it recycles the command buffer.
        // Releasing a queried SDL fence early can reassign it to a newer frame
        // while the Metal backend still consults it to retire the old one.
        s_labPending=RenderLabRetainCommands(cmd);
        submitted=SDL_SubmitGPUCommandBuffer(cmd);
        if (!submitted) LabReleasePending(false);
    }
#endif
    else if (s_presentOffscreen) {
        /* SDL Vulkan normally retires completed command buffers during a
         * swapchain submission. With a claimed window but no swapchain work
         * (offline captures), that cleanup never runs. Explicitly retire the
         * fence so cycled vertex/VRAM allocations cannot grow every frame. */
        SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
        submitted = fence != NULL;
        if (fence != NULL) {
            Uint64 waitStart = profile ? SDL_GetTicksNS() : 0;
            submitted = SDL_WaitForGPUFences(s_device, true, &fence, 1);
            if (profile) {
                double waitMs = (SDL_GetTicksNS() - waitStart) / 1e6;
                if (waitMs > 20.0)
                    fprintf(stderr, "presentation-stall frame=%u offscreen_fence_ms=%.2f\n",
                            snapshot->frameCounter, waitMs);
            }
            SDL_ReleaseGPUFence(s_device, fence);
        }
    } else {
        submitted = SDL_SubmitGPUCommandBuffer(cmd);
    }
    if (!submitted) {
        fprintf(stderr, "rage-port: modern submit failed frame=%u; rebuilding presentation resources\n",
                snapshot->frameCounter);
        fprintf(stderr, "rage-port: GPU submission error: %s\n",
                inject ? "injected failure" : SDL_GetError());
        ModernDestroyResources();
        return 0;
    }
    ModernNativeGpuSubmitted();
    if (profile) {
        Uint64 finished = SDL_GetTicksNS();
        s_profileLastSubmitNs = finished - profileBuilt;
        static int frameTiming = -1;
        if (frameTiming < 0)
            frameTiming = RuntimeConfigEnabled("diagnostics.frame_timing");
        if (frameTiming
#ifdef RAGE_FILAMENT_LAB
            && !s_labPending
#endif
        )
            fprintf(stderr, "benchmark-frame frame=%u scene=%d point=%d end_ns=%llu window_flags=%llx timer=%u\n",
                    snapshot->frameCounter, snapshot->sceneId,
                    g_PlayerCar.trackPointIndex, (unsigned long long)finished,
                    (unsigned long long)(s_window ? SDL_GetWindowFlags(s_window) : 0),
                    (unsigned)snapshot->sceneTimer);
        if (!profileWindowStart) {
            PsyzVideoStats initialStats = {0};
            Psyz_VideoStats(&initialStats);
            profileWindowStart = profileStart;
            profilePresented = initialStats.presented_frames;
        }
        profileIntervals[profileFrames] = profilePrevious
            ? finished - profilePrevious : finished - profileStart;
        profilePrevious = finished;
        if (profileTrace) {
            const RenderWorld *world = ModernPresentedWorld();
            fprintf(stderr,
                    "modern-frame frame=%u scene=%d point=%d interval_ms=%.3f "
                    "prepare_ms=%.3f build_ms=%.3f submit_ms=%.3f instances=%u end_ns=%llu vram_recapture=%d\n",
                    snapshot->frameCounter, snapshot->sceneId,
                    g_PlayerCar.trackPointIndex,
                    profileIntervals[profileFrames] / 1000000.0,
                    s_profilePrepareNs / 1000000.0,
                    (profileBuilt - profileStart) / 1000000.0,
                    (finished - profileBuilt) / 1000000.0,
                    world != NULL ? (unsigned)world->instanceCount : 0u,
                    (unsigned long long)finished,capturedAtRender);
        }
        profileBuildNs += profileBuilt - profileStart;
        profilePrepareNs += s_profilePrepareNs;
        profileSubmitNs += finished - profileBuilt;
        profileFaces += (Uint64)snapshot->faceCount;
        profileVertices += (Uint64)s_overlay.vertexCount;
        profileSpans += (Uint64)s_overlay.spanCount;
        profileFrames++;
        if (profileFrames == 120) {
            PsyzVideoStats videoStats = {0};
            Psyz_VideoStats(&videoStats);
            qsort(profileIntervals, 120, sizeof(profileIntervals[0]),
                  ModernCompareProfileInterval);
            fprintf(stderr,
                    "%s-profile frames=%u build_ms=%.3f submit_ms=%.3f "
                    "faces=%.0f vertices=%.0f spans=%.0f "
                    "render_fps=%.2f interval_p95_ms=%.3f interval_max_ms=%.3f "
                    "queued_fps=%.2f prepare_ms=%.3f\n",
                    "modern", profileFrames,
                    (double)profileBuildNs / profileFrames / 1000000.0,
                    (double)profileSubmitNs / profileFrames / 1000000.0,
                    (double)profileFaces / profileFrames,
                    (double)profileVertices / profileFrames,
                    (double)profileSpans / profileFrames,
                    120.0e9 / (double)(finished - profileWindowStart),
                    profileIntervals[113] / 1000000.0,
                    profileIntervals[119] / 1000000.0,
                    (videoStats.presented_frames - profilePresented) * 1.0e9 /
                        (double)(finished-profileWindowStart),
                    (double)profilePrepareNs / profileFrames / 1000000.0);
            profilePresented = videoStats.presented_frames;
            profileWindowStart = finished;
            profileBuildNs = profileSubmitNs = profilePrepareNs = 0;
            profileFaces = profileVertices = profileSpans = 0;
            profileFrames = 0;
        }
    }
    s_haveRenderedFrame = 1;
    return 1;
}

static RageModernDiagnosticFrame ModernDiagnosticFrame(void) {
    RageModernDiagnosticFrame frame = {
        .world = ModernPresentedWorld(),
        .device = s_device,
        .texture = ModernPresentTexture(),
        .sampledVram = s_sampledVram.valid ? s_sampledVram.texture : NULL,
        .sampledVramFrame = s_sampledVram.frame,
        .width = s_targetW,
        .height = s_targetH,
        .logicalWidth = s_logicalW,
        .fps = s_config.modernFps,
        .ringTextures = s_ring,
        .ringFrames = s_ringFrame,
        .ringInterpolation = s_ringT,
        .ringScenes = s_ringScene,
        .ringWorlds = s_ringWorlds,
        .ringGenerations = s_ringGenerations,
        .ringCount = s_ringEnabled ? MODERN_RING : 0,
        .ringNext = s_ringNext,
    };
    return frame;
}

/* Diagnostic: write the modern target as a binary PPM when
 * RAGE_PORT_MODERN_DUMP names a path and RAGE_PORT_MODERN_DUMP_FRAME (if
 * set) matches the captured frame counter. */
static void ModernMaybeDump(const RageSceneSnapshot *snapshot) {

    RageModernDiagnosticFrame frame = ModernDiagnosticFrame();
    ModernDiagnosticsMaybeDump(snapshot, &frame);
}

/* Debug marker: pressing M writes markers/marker-N-{modern,compat}.ppm,
 * an info.txt with camera/draw/terrain state and the raw scene snapshot,
 * so a moment the player flags can be analysed offline. Works in menus and
 * attract too (compat image only when the scene has no 3D). */
static void ModernMarkerCheck(const RageSceneSnapshot *snapshot,
                              int haveModernImage) {
    RageModernDiagnosticFrame frame = ModernDiagnosticFrame();
    ModernDiagnosticsCheckMarker(snapshot, &frame, haveModernImage);
}

/* ---- hooks ---- */

static void ModernReleaseDevice(void) {
    PortGraphicsOverlayReleaseGpu();
    if (s_device != NULL) SDL_WaitForGPUIdle(s_device);
    ModernDestroyResources();
    s_device = NULL;
    s_window = NULL;
}

static void ModernOverlayDestroy(void) {
    ModernReleaseDevice();
    /* Device destruction/reset is not the end of the content session. */
    if (s_prev_overlay_destroy) s_prev_overlay_destroy();
}

static void ModernOverlayInit(SDL_Window *window, SDL_GPUDevice *device) {
    if (s_device != NULL && s_device != device) {
        ModernReleaseDevice();
    }
    s_window = window;
    s_device = device;
    if (s_prev_overlay_init) {
        s_prev_overlay_init(window, device);
    }
}

/* Opt-in measurement at presentation rate, including frames between logic ticks. */
static void TraceChasePose(const RenderWorld *world, float t, float aspect, Uint64 now) {
    static int enabled = -1;
    if (enabled < 0) enabled = RuntimeConfigEnabled("diagnostics.chase_trace");
    if (!enabled || !world || CaptureCurrent()->sceneId != GAME_SCENE_RACE ||
        g_RacePhase != RACE_PHASE_ACTIVE || !world->hasCamera) return;
    for (uint32_t i = 0; i < world->instanceCount; ++i) {
        const RenderMeshInstance *body = &world->instances[i];
        if (body->entity != RAGE_RENDER_PLAYER_CAR_ENTITY || body->component != 0 ||
            body->pass != RAGE_RENDER_PASS_MAIN) continue;
        Vec3 pos = body->transform.position, view, clip;
        RenderWorldToView(&world->camera, &pos, &view);
        if (!RenderProject(&world->camera, &view, aspect, &clip)) return;
        RageRoadContact contact;
        const RageRuntimeMesh *mesh = ModernAssetsRoadMesh(TrackAssetIdentityResolve(0));
        if (!RuntimeMeshRoadContact(mesh, pos.x, pos.z, pos.y, &contact)) return;
        RenderInstanceTransform basis = RenderPrepareInstanceTransform(&body->transform);
        Vec3 forward = RenderRotateInstanceVector(&basis, (Vec3){0, 0, 1});
        fprintf(stderr, "chase-pose tick=%u ns=%llu t=%.3f point=%d speed=%d "
                "body_y=%.3f deck_y=%.3f screen_y=%.3f body_x=%.3f body_z=%.3f "
                "screen_x=%.3f camera_x=%.3f camera_z=%.3f body_yaw_deg=%.5f\n",
                CaptureCurrent()->frameCounter, (unsigned long long)now, t,
                g_PlayerCar.trackPointIndex, g_PlayerCar.speed, pos.y,
                contact.height, (1.0f - clip.y) * s_targetH * 0.5f, pos.x, pos.z,
                (clip.x + 1.0f) * s_targetW * 0.5f,
                world->camera.transform.position.x, world->camera.transform.position.z,
                atan2(forward.x, forward.z) * (180.0 / 3.14159265358979323846));
        return;
    }
}

static int ModernWindowOccluded(void) {
    return s_window && (SDL_GetWindowFlags(s_window) &
        (SDL_WINDOW_OCCLUDED | SDL_WINDOW_MINIMIZED)) != 0;
}

static int ModernOffscreenRequested(void) {
    static int requested = -1;
    if (requested < 0)
        requested = RuntimeConfigEnabled("diagnostics.modern_dump_offscreen");
    return requested;
}

static int ModernRenderWhileHidden(void) {
    static int requested = -1;
    if (requested < 0)
        requested = ModernOffscreenRequested() || RuntimeConfigGet("diagnostics.modern_dump") != NULL;
    return requested;
}

static int PrepareRaceOrMenuWorld(const RenderWorld *world,float aspect,int sceneId) {
#ifdef RAGE_FILAMENT_LAB
    s_labWorld = NULL;
    if (sceneId == GAME_SCENE_RACE && world && world->hasCamera) {
        // Lamp positions follow the interpolated car poses. The light array is
        // inline, so preparing this view leaves the simulation snapshot intact.
        static RenderWorld litWorld;
        litWorld = *world;
        if (s_config.carLights)
            RenderCarSpotLightsWithSettings(&litWorld,
                RuntimeConfigInt("lighting.headlight_pitch_degrees", 12, 0, 45),
                RuntimeConfigInt("lighting.cockpit_headlight_recess", 300, 0, 1000));
        s_labWorld = &litWorld;
        if (s_nativeGpuReady) {
            ModernNativeGpuShutdown();
            s_nativeGpuReady = 0;
        }
        return 1;
    }
    /* These SDL views display the loading sequence, menus and results.
     * Upload only their visible materials. The race owns a separate Filament
     * device and cannot reuse an SDL upload of the complete track bank. */
    ModernNativeGpuSetWorldPreload(0);
#else
    (void)sceneId;
#endif
    if (!ModernEnsureNativeGpu()) return 0;
    ModernNativeGpuPrepare(ModernSkyOnlyWorld(world),aspect);
    return 1;
}

static void ModernPresentSource(PsyzPresentSourceInfo *info) {
#ifdef RAGE_FILAMENT_LAB
    s_labWorld = NULL;
    // Presentation still consumes the previous simulation tick on a scene
    // change. Keep the engine until its final race image has been presented.
    if (g_SceneId != GAME_SCENE_RACE && CapturePrevious()->sceneId != GAME_SCENE_RACE) {
        LabReleasePending(true);
        RenderLabReset();
    }
#endif
    const RageSceneSnapshot *snapshot;
    int fpsMode;
    const bool *keys;
        if (s_prev_present_source) {
        s_prev_present_source(info);
    }
    {
        static int pressureInjected;
        int pressureFrame = RuntimeConfigInt("diagnostics.memory_pressure_frame", 0, 0, 10000000);
        if (!pressureInjected && pressureFrame > 0 &&
            CaptureCurrent()->frameCounter >= (uint32_t)pressureFrame) {
            SDL_Event pressure = {0};
            pressure.type = SDL_EVENT_LOW_MEMORY;
            SDL_PushEvent(&pressure);
            pressureInjected = 1;
        }
    }
    /* Watch callbacks may arrive on Android's OS thread. Reclaim GPU resources
     * here, after submission and before another command buffer is acquired. */
    if (MemoryBudgetPoll()) {
        RagePortConfig reduced = s_config;
        MemoryBudgetApplyConfig(&reduced);

        ModernAssetsSetHdPack(NULL, NULL);
        if (!ModernRestartPresentation(&reduced)) {
            fprintf(stderr, "rage-port: low-memory presentation rebuild failed\n");
            return;
        }
    }
    if (MemoryBudgetGet()->tier != RAGE_MEMORY_NORMAL && s_device != NULL)
        SDL_WaitForGPUIdle(s_device);
    /* Opt-in lifecycle exercise at the host callback boundary, after PSY-Z
     * has submitted pending work and before it acquires a swapchain command. */
    {
        static int restartCount = -1, restarted;
        static uint32_t restartFrame;
        if (restartCount < 0) {
            restartCount = RuntimeConfigInt("diagnostics.renderer_restart_count", 0, 0, 10);
            restartFrame = (uint32_t)RuntimeConfigInt(
                "diagnostics.renderer_restart_frame", 500, 1, 1000000);
        }
        if (restarted < restartCount && s_haveRenderedFrame &&
            CaptureCurrent()->frameCounter >= restartFrame) {
            const RenderWorld *world = ModernNativeGpuPreparedWorld();
#ifdef RAGE_FILAMENT_LAB
            if (!world && g_SceneId == GAME_SCENE_RACE)
                world = GameRenderWorldCurrent();
#endif
            RenderMeshInstance probe = {0};
            const RageRuntimeMesh *before = NULL;
            for (uint32_t i = 0; world && i < world->instanceCount && !before; ++i) {
                probe = world->instances[i];
                before = ModernAssetsResidentMeshLookup(NULL, &probe);
            }
            const uint8_t *bytes = before ? before->bytes : NULL;
            uint32_t meshes = ModernAssetsCachedMeshCount();
            int ok = ModernRestartPresentation(&s_config);
            int retained = bytes != NULL &&
                ModernAssetsResidentMeshLookup(NULL, &probe) == before &&
                before->bytes == bytes &&
                ModernAssetsCachedMeshCount() == meshes;
            ok = ok && retained && s_device != NULL;
            fprintf(stderr,
                "rage-port: modern presentation restart index=%d result=%s meshes=%u retained=%d device=%d\n",
                ++restarted, ok ? "ok" : "failed", meshes, retained, s_device != NULL);
            restartFrame += 60;
            if (!ok) { info->skip_present = true; return; }
        }
    }
    keys = SDL_GetKeyboardState(NULL);
    /* Exercise live settings between submitted frames, with real GPU assets
     * resident. Diagnostics must detect a cache/pipeline reset, not just that
     * applying the requested value returned success. */
    if (RuntimeConfigEnabled("diagnostics.settings_sweep") && s_resourcesReady &&
        CapturePrevious()->sceneId == GAME_SCENE_RACE) {
        static int step;
        static uint32_t lastStep;
        static RagePortConfig original;
        uint32_t frame = CaptureCurrent()->frameCounter;
        if (!step && !lastStep)
            lastStep = (uint32_t)RuntimeConfigInt("diagnostics.settings_sweep_frame", 0, 0, 1000000);
        if (step < 12 && frame >= lastStep + 12) {
            if (!step) original = s_config;
            RagePortConfig next = s_config;
            switch (step) {
            case 0: next.modernInternalScale = 2; break;
            case 1: next.modernInternalScale = 3; break;
            case 2: next.modernAspect = RAGE_MODERN_ASPECT_4_3; break;
            case 3: next.modernAspect = RAGE_MODERN_ASPECT_16_9; break;
            case 4: next.modernTextureFilterLinear = 0; break;
            case 5: next.modernTextureFilterLinear = 1; break;
            case 6: next.modernShadows = 0; break;
            case 7: next.modernShadows = 1; break;
            case 8: next.modernShadows = 2; break;
            case 9: next.modernPost = RAGE_MODERN_POST_NONE; next.modernSsao = next.modernGrading = 0; next.modernBrightness = 1.0f / RAGE_MODERN_BRIGHTNESS_BASELINE; break;
            case 10: next.modernPost = RAGE_MODERN_POST_FXAA; next.modernSsao = next.modernGrading = 1; break;
            default: next = original; break;
            }
            unsigned generation = s_resourceGeneration;
            uint64_t revision = ModernNativeGpuTextureRevision();
            Uint64 started = SDL_GetTicksNS();
            int ok = ModernApplyConfig(&next) && generation == s_resourceGeneration &&
                revision == ModernNativeGpuTextureRevision() &&
                memcmp(&next, &s_config, sizeof(next)) == 0;
            fprintf(stderr, "settings-sweep step=%d result=%s ms=%.3f generation=%u\n",
                ++step, ok ? "ok" : "failed", (SDL_GetTicksNS()-started)/1000000.0, generation);
            lastStep = frame;
        }
    }
    /* The mode changes between two complete logic frames. Present the last
     * complete image once while the newly selected renderer builds its first
     * frame; otherwise the two capture paths can be visible in one swap. */

    if (s_markerCaptureEnabled) {
        /* M writes what the modern renderer is showing, with the state that
         * produced it, so a player who can see something wrong can hand over
         * the picture and the place it happened. */
        extern int g_SceneId;
        extern s32 g_SceneTimer;
        static int markWasDown, marks;
        int markDown = keys != NULL && keys[SDL_SCANCODE_M];
        if (markDown && !markWasDown) {
            char directory[1024], path[1200];
            if (!PlatformUserConfigDirectory(directory, sizeof(directory)))
                snprintf(directory, sizeof(directory), ".");
            snprintf(path, sizeof(path), "%s/mark-%02d.ppm", directory, ++marks);
            fprintf(stderr,
                    "rage-port: mark %d scene=%d timer=%d course=%d mirror=%d "
                    "sky_row=%d "
                    "point=%d pos=%d,%d heading=%d camera=%d,%d,%d angle=%d view=%d\n",
                    marks, g_SceneId, g_SceneTimer, g_CourseIndex, g_MirrorMode,
                    g_SkyRowBase,
                    g_PlayerCar.trackPointIndex, g_PlayerCar.x, g_PlayerCar.z,
                    g_PlayerCar.headingAngle, g_Camera.view.x, g_Camera.view.y,
                    g_Camera.view.z, g_Camera.view.angleY, g_Camera.mode);
            if (ModernCaptureFrame(path))
                fprintf(stderr, "rage-port: mark %d written to %s\n", marks, path);
            else
                fprintf(stderr, "rage-port: mark %d could not be written\n", marks);
        }
        markWasDown = markDown;
    }
    if (!ModernPresentationActive() || s_device == NULL) return;
    info->sync_to_display = s_config.modernFps == RAGE_MODERN_FPS_VSYNC;
    int occluded = ModernWindowOccluded();
    if (s_profileTiming) {
        static int previousOccluded = -1;
        if (occluded != previousOccluded) {
            fprintf(stderr, "presentation-window frame=%u occluded=%d\n",
                    CaptureCurrent()->frameCounter, occluded);
            previousOccluded = occluded;
        }
    }
    /* Metal's nominally nonblocking swapchain acquire can still wait in
     * nextDrawable for an occluded window. Keep simulation/input ticking;
     * no display work is useful until the window is visible again. Explicit
     * offline screenshot diagnostics may still render, but never swap. */
    s_presentOffscreen = occluded || ModernOffscreenRequested();
    if (s_presentOffscreen)
        info->skip_present = true;
    bool waitOffscreen=s_presentOffscreen;
#ifdef RAGE_FILAMENT_LAB
    if (s_labPending) {
        if (!RenderLabCommandsFinished(s_labPending)) {
            info->skip_present=true;
            return;
        }
        LabReleasePending(false);
    }
    // The HUD fence limits outstanding race frames. The Metal queue event
    // already orders this frame after all compatibility-renderer commands.
    if (LabPipelined() && CapturePrevious()->sceneId==GAME_SCENE_RACE &&
        (!occluded || ModernRenderWhileHidden()))
        waitOffscreen=false;
#endif
    /* Skipping swaps also removes the compatibility renderer's queue
     * backpressure. Bound its work even in title/480-line scenes, which
     * return below before the native offscreen submission fence is used. */
    if (waitOffscreen) {
        Uint64 waitStart = s_profileTiming ? SDL_GetTicksNS() : 0;
        SDL_WaitForGPUIdle(s_device);
        if (s_profileTiming) {
            double waitMs = (SDL_GetTicksNS() - waitStart) / 1e6;
            if (waitMs > 20.0)
                fprintf(stderr, "presentation-stall frame=%u prior_queue_ms=%.2f\n",
                        CapturePrevious()->frameCounter, waitMs);
        }
    }
    if (occluded && !ModernRenderWhileHidden()) {
        /* The compat GPU still submits each logic frame while hidden. */
        return;
    }
    /* Both modes render the PREVIOUS logic frame - the one compat is
     * presenting during this tick; fps mode moves its transforms toward
     * the newest frame by the wall-clock fraction of the tick. */
    snapshot = CapturePrevious();
    ModernNativeGpuSetWorldPreload(!MenuStudioScene(snapshot->sceneId));
    int garageVariant=OnlineGarageVariant();
    if(garageVariant>=0 && !SessionProviderActive()){
        if(!ModernEnsureResources() || !ModernEnsureNativeGpu()){info->skip_present=true;return;}
        float yaw,pitch;OnlineGarageAngles(&yaw,&pitch);
        int first,second;int editing=OnlineGaragePaint(&first,&second);
        const RenderWorld *garage=GameRenderWorldGaragePreview(garageVariant,yaw,pitch,first,second);
        if(garage){
            ModernNativeGpuSetWorldPreload(0);
            ModernNativeGpuPrepare(garage,(float)ONLINE_GARAGE_W/ONLINE_GARAGE_H);
            if(!ModernRender(snapshot,editing?2:1)){info->skip_present=true;return;}
            const char *path=RuntimeConfigGet("online.capture");
            static int capturedVariant=-1,capturedEditing,capturedFirst,capturedSecond;
            if(path && getenv("PSYZ_HEADLESS") && (garageVariant!=capturedVariant ||
               editing!=capturedEditing || first!=capturedFirst || second!=capturedSecond)){
                SDL_GPUCommandBuffer *cmd=SDL_AcquireGPUCommandBuffer(s_device);
                if(cmd){
                    int ready=PortOnlinePreviewRenderTarget(s_device,cmd,ModernPresentTexture(),s_targetW,s_targetH);
                    SDL_SubmitGPUCommandBuffer(cmd);
                    if(ready && ModernWriteTexturePpm(s_device,ModernPresentTexture(),s_targetW,s_targetH,path)){
                        capturedVariant=garageVariant;capturedEditing=editing;
                        capturedFirst=first;capturedSecond=second;
                    }
                }
            }
            info->texture=ModernPresentTexture();info->w=s_targetW;info->h=s_targetH;
            info->aspect=(4.0f/3.0f)*(s_logicalW/320.0f);info->filter=SDL_GPU_FILTER_LINEAR;
            return;
        }
    }
    if(SessionProviderActive()) {
        if(!ModernEnsureResources() || !ModernEnsureNativeGpu()){info->skip_present=true;return;}
        const RenderWorld *world=SessionProviderWorld((float)s_targetW/(float)s_targetH);
        /* Retain the last native frame while the next race synchronizes.
         * Falling through to the suspended offline frontend flashes its menu. */
        if(world){
            ModernNativeGpuPrepare(world,(float)s_targetW/(float)s_targetH);
            if(!ModernRender(snapshot,0)){info->skip_present=true;return;}
        }
        info->texture=ModernPresentTexture();info->w=(Uint32)s_targetW;info->h=(Uint32)s_targetH;
        info->aspect=(4.0f/3.0f)*(s_logicalW/320.0f);info->filter=SDL_GPU_FILTER_LINEAR;
        const char *capture=RuntimeConfigGet("online.capture");
        static int captured;
        const char *replayPath=RuntimeConfigGet("capture.online_replay");
        static uint64_t replaySeenAt;
        static int replayCaptured;
        if(world && replayPath && !replayCaptured && OnlineReplayActive()){
            if(!replaySeenAt)replaySeenAt=SDL_GetTicks();
            if(SDL_GetTicks()-replaySeenAt>=4000){
                SDL_GPUCommandBuffer *cmd=SDL_AcquireGPUCommandBuffer(s_device);
                if(cmd){
                    int ready=PortOnlinePreviewRenderTarget(s_device,cmd,ModernPresentTexture(),s_targetW,s_targetH);
                    SDL_SubmitGPUCommandBuffer(cmd);
                    if(ready)replayCaptured=ModernWriteTexturePpm(s_device,ModernPresentTexture(),s_targetW,s_targetH,replayPath);
                }
            }
        }
        if(world&&capture&&!captured&&world->frame>(uint64_t)RuntimeConfigInt("online.capture_frame",100,1,1000000)){
            captured=ModernWriteTexturePpm(s_device,ModernPresentTexture(),s_targetW,s_targetH,capture);
        }
        return;
    }
    fpsMode = ModernShouldInterpolate(snapshot);
    /* Scenes with no captured 3D pass through to the compat image, and so
     * do 480-line menu scenes: their double-height buffer follows PS1
     * interlace conventions the compat presenter already handles. */
    /* A scene without a race world (the LOST RACE prompt, for one) can still
     * carry the previous race's captured faces for a frame or two; rendering
     * that through an emptied world drew a black sky and reprojected the
     * old sky through a dead camera (#32). Present the compat image instead. */
    if (!ModernHasUiImages(snapshot)&&(snapshot->faceCount == 0 ||
        !GameRenderWorldSceneHas3d((GameSceneId)snapshot->sceneId))) {
        if (s_markerCaptureEnabled) ModernMarkerCheck(snapshot, 0);
        ModernPresentationClockReset(&s_presentationClock);
        /* Menus and other 2D-only scenes use the compatibility framebuffer,
         * but presentation should still honour the modern texture-filter
         * setting. Filtering the completed framebuffer cannot bleed between
         * atlas entries and avoids exposing native texel stair-steps as
         * apparent splits through large glyphs. */
        if (s_config.modernTextureFilterLinear) {
            info->filter = SDL_GPU_FILTER_LINEAR;
        }
        ModernFmvZoomPresent(s_device, s_window, info);
        return;
    }
    if (snapshot->displayHeight != 0 && snapshot->displayHeight != 240 &&
        !(snapshot->displayHeight==480&&ModernHasUiImages(snapshot)&&
          !GameRenderWorldSceneHas3d((GameSceneId)snapshot->sceneId))) {
        if (s_markerCaptureEnabled) ModernMarkerCheck(snapshot, 0);
        ModernPresentationClockReset(&s_presentationClock);
        return;
    }
    if (!ModernEnsureResources()) { info->skip_present = true; return; }

    if (fpsMode) {
        const RageSceneSnapshot *target = CaptureCurrent();
        Uint64 now = SDL_GetTicksNS();
        Uint64 interval = ModernPresentationInterval();
        float t = 1.0f;
        if (!ModernPresentationClockDue(&s_presentationClock, now, interval)) {
            info->skip_present = true;
            return;
        }
        /* PortAfterSceneHandler timestamps the completed logic frame.
         * Starting interpolation when it is first presented instead made
         * the first repeated frame consume part of the next tick. */
        ModernPresentationClockObserveFrame(&s_presentationClock,
                                            target->frameCounter, now, ModernPhysicsInterval());
        t = ModernPresentationClockFraction(&s_presentationClock, now);
        Uint64 prepareStart = s_profileTiming ? SDL_GetTicksNS() : 0;
        const RenderWorld *world=GameRenderWorldPresentation(t);
        float previewRect[4];
        float aspect=(float)s_targetW/(float)s_targetH;
        if(MenuStudioScene(snapshot->sceneId) && world && world->hasCamera &&
           PortMenuConsolePreview(previewRect)) aspect=previewRect[2]/previewRect[3];
        TraceChasePose(world, t, aspect, now);
        if (!PrepareRaceOrMenuWorld(world,aspect,snapshot->sceneId)) { info->skip_present = true; return; }
        if (s_profileTiming) s_profilePrepareNs = SDL_GetTicksNS() - prepareStart;
        if (!ModernRender(snapshot,0)) {
            info->skip_present = true;
            return;
        }
        if (s_tracePresentation && g_RacePhase == RACE_PHASE_ACTIVE && snapshot->sceneId == GAME_SCENE_RACE) {
            fprintf(stderr, "presentation-sample frame=%u ns=%llu t=%.5f\n",
                    target->frameCounter, (unsigned long long)now, t);
        }
        Uint64 cost = SDL_GetTicksNS() - now;
        s_renderCostNs = cost > s_renderCostNs ? cost : (7 * s_renderCostNs + cost) / 8;
        ModernPresentationClockPresented(&s_presentationClock, now, interval);
        if (s_haveRenderedFrame) ModernMaybeDump(snapshot);
    } else if (snapshot->frameCounter != s_lastRenderedFrame) {
        const RenderWorld *world = GameRenderWorldPrevious();
        if (world == NULL) world = GameRenderWorldCurrent();
        Uint64 prepareStart = s_profileTiming ? SDL_GetTicksNS() : 0;
        float previewRect[4];
        float aspect = (float)s_targetW / (float)s_targetH;
        if(MenuStudioScene(snapshot->sceneId) && world && world->hasCamera &&
           PortMenuConsolePreview(previewRect)) aspect=previewRect[2]/previewRect[3];
        TraceChasePose(world, 0.0f, aspect, SDL_GetTicksNS());
        if (!PrepareRaceOrMenuWorld(world,aspect,snapshot->sceneId)) { info->skip_present = true; return; }
        if (s_profileTiming) s_profilePrepareNs = SDL_GetTicksNS() - prepareStart;
        if (!ModernRender(snapshot,0)) {
            info->skip_present = true;
            return;
        }
        s_lastRenderedFrame = snapshot->frameCounter;
        if (s_haveRenderedFrame) ModernMaybeDump(snapshot);
    }
    /* Capture after this snapshot's render submission. Before rendering, the
     * image, prepared world and sampled VRAM still belonged to the last frame. */
    if (s_markerCaptureEnabled)
        ModernMarkerCheck(snapshot, s_resourcesReady && s_haveRenderedFrame);
    if (!s_haveRenderedFrame) return;
    info->texture = ModernPresentTexture();
    info->w = (Uint32)s_targetW;
    info->h = (Uint32)s_targetH;
    info->aspect = (4.0f / 3.0f) * (s_logicalW / 320.0f);
    info->filter = s_config.modernTextureFilterLinear
                       ? SDL_GPU_FILTER_LINEAR
                       : SDL_GPU_FILTER_NEAREST;
}

#ifdef RAGE_FILAMENT_LAB
void ModernObserveSwapchainFrame(SDL_GPUCommandBuffer *command) {
    static uint64_t session;
    static bool racing;
    if (!s_device || SDL_strcmp(SDL_GetGPUDeviceDriver(s_device), "metal") != 0) return;
    bool active = s_haveRenderedFrame && g_SceneId == GAME_SCENE_RACE &&
                  CapturePrevious()->sceneId == GAME_SCENE_RACE;
    if (active) {
        if (!racing) ++session;
        RenderLabWatchDisplay(command,CapturePrevious()->frameCounter,g_PlayerCar.trackPointIndex,session);
    }
    racing = active;
}
#endif

/* Fill the wait between physics ticks with interpolated presentations.
 * Present directly to keep the extra frames independent of pad sampling. */
void ModernFrameWaitTick(int frameLimit) {
    if (!ModernPresentationActive() || s_device == NULL) return;
    /* A short bounded sleep yields the CPU without tying emulated VBlank
     * to the monitor. The caller rechecks its original logic deadline. */
    SDL_DelayNS(100000u);
#ifdef RAGE_FILAMENT_LAB
    if (s_labPending && !RenderLabCommandsFinished(s_labPending)) return;
#endif
    if (!ModernShouldInterpolate(CaptureCurrent())) return;
    if (ModernWindowOccluded() && !ModernRenderWhileHidden()) return;
    if (CaptureCurrent()->faceCount == 0) return;
    if (frameLimit < 0x180 && (CaptureCurrent()->sceneId != GAME_SCENE_RACE ||
        g_RacePhase != RACE_PHASE_ACTIVE || g_RacePaused)) return;
    Uint64 interval = ModernPresentationInterval();
    /* A live physics step lasts one field. Fill the gap only for displays
     * or explicit presentation rates faster than physics. */
    if (frameLimit < 0x180 && interval >= 1000000000u / RACE_PHYSICS_HZ) return;
    Uint64 now = SDL_GetTicksNS();
    if (!ModernPresentationClockDue(&s_presentationClock, now, interval)) return;
    if (s_raceFieldDeadline && (now >= s_raceFieldDeadline ||
        s_raceFieldDeadline - now <= s_renderCostNs + 250000u)) return;
    Uint64 presentStart = s_profileTiming ? SDL_GetTicksNS() : 0;
    SDL_WindowFlags flagsBefore = s_profileTiming && s_window
        ? SDL_GetWindowFlags(s_window) : 0;
    if (s_profileTiming) {
        s_profileLastSubmitNs = 0;
        s_profilePrepareNs = 0;
    }
    Psyz_VideoPresentIntermediate();
    if (s_profileTiming) {
        Uint64 elapsed = SDL_GetTicksNS() - presentStart;
        if (elapsed > 20000000u) {
            fprintf(stderr, "presentation-stall frame=%u point=%d total_ms=%.3f "
                    "prepare_ms=%.3f submit_ms=%.3f "
                    "window_before=%llx window_after=%llx\n",
                    CaptureCurrent()->frameCounter, g_PlayerCar.trackPointIndex,
                    elapsed / 1000000.0, s_profilePrepareNs / 1000000.0,
                    s_profileLastSubmitNs / 1000000.0,
                    (unsigned long long)flagsBefore,
                    (unsigned long long)(s_window ? SDL_GetWindowFlags(s_window) : 0));
        }
    }
}

/* Keep a small diagnostic for player reports without enabling per-frame
 * tracing. Count completed physics intervals, independent of display FPS. */
static void ObserveRaceCadence(Uint64 now) {
    static Uint64 first, previous, longest;
    static unsigned intervals;
    if (!s_raceFieldDeadline) {
        first = previous = now;
        longest = intervals = 0;
        return;
    }
    Uint64 elapsed = now - previous;
    previous = now;
    if (elapsed > longest) longest = elapsed;
    ++intervals;
    Uint64 window = now - first;
    if (window < 2000000000ull) return;
    double hz = intervals * 1e9 / window;
    if (hz < RACE_PHYSICS_HZ * 0.8)
        fprintf(stderr, "rage-port: slow race lap=%d point=%d logic_hz=%.1f worst_ms=%.1f render_ms=%.1f\n",
                g_PlayerCar.lap, g_PlayerCar.trackPointIndex, hz,
                longest / 1e6, s_renderCostNs / 1e6);
    first = now;
    longest = intervals = 0;
}

/* VSync(0) presents the regular frame before it resets the emulated field
 * counter. Counting a whole field from that reset adds the presentation
 * cost to every physics tick. Keep live racing on a monotonic schedule. */
int PortWaitForRaceField(int frameLimit) {
    Uint64 period = ModernPhysicsInterval();
    if (!period || frameLimit >= 0x180 || !s_device || !ModernPresentationActive() ||
        Psyz_VideoGetVsyncMode() == PSYZ_VSYNC_LIMITLESS) {
        s_raceFieldDeadline = 0;
        return 0;
    }
    Uint64 now = SDL_GetTicksNS();
    ObserveRaceCadence(now);
    s_raceFieldDeadline = TimingNextRaceField(s_raceFieldDeadline, now);
    while (SDL_GetTicksNS() < s_raceFieldDeadline)
        ModernFrameWaitTick(frameLimit);
    return 1;
}

int ModernInit(const RagePortConfig *config) {
    if (s_initialized) {
        return 1;
    }
    if (config == NULL) return 0;
    if (!s_shutdownRegistered) {
        if (atexit(ModernShutdown) != 0) return 0;
        s_shutdownRegistered = 1;
    }
    s_shutdownNeeded = 1;
    s_config = *config;
    MemoryBudgetApplyConfig(&s_config);
    ModernAssetsSetTextureOverridesEnabled(MemoryBudgetAllowHd());

    MemoryBudgetStartWatch();
    if (!isfinite(s_config.modernBrightness) || s_config.modernBrightness < 0.5f ||
        s_config.modernBrightness > 1.5f) s_config.modernBrightness = 1.0f;
    s_tracePresentation = RuntimeConfigEnabled("diagnostics.presentation_trace");
    s_profileTiming = RuntimeConfigEnabled("diagnostics.performance");
    s_skyOnlyDiagnostic = RuntimeConfigEnabled("diagnostics.sky_only");
    if (!ModernAssetsInit()) {
        fprintf(stderr,
                "rage-port: refusing to start modern renderer without "
                "native assets\n");
        return 0;
    }
    s_prev_overlay_init = Psyz_OverlayInit_SDL3GPU(ModernOverlayInit);
    s_prev_present_source = Psyz_PresentSource_SDL3GPU(ModernPresentSource);
    s_prev_overlay_destroy = Psyz_OverlayDestroyCB(ModernOverlayDestroy);
    /* Late attachment must not wait for a device-init event that already
     * happened, nor reinitialize overlays that were attached before us. */
    Psyz_VideoGetPresentationDevice_SDL3GPU(&s_window, &s_device);
    s_initialized = 1;
    ModernPresentationClockReset(&s_presentationClock);
    s_markerCaptureEnabled = RuntimeConfigEnabled("diagnostics.marker_capture");
    PortConfigSetActive(&s_config);
    fprintf(stderr, "rage-port: native modern renderer active\n");
    return 1;
}

static void ModernDetachPresentation(void) {
    ModernReleaseDevice();
    if (s_initialized) {
        Psyz_OverlayInit_SDL3GPU(s_prev_overlay_init);
        Psyz_PresentSource_SDL3GPU(s_prev_present_source);
        Psyz_OverlayDestroyCB(s_prev_overlay_destroy);
    }
    s_prev_overlay_init = NULL;
    s_prev_present_source = NULL;
    s_prev_overlay_destroy = NULL;
    s_initialized = 0;
    ModernPresentationClockReset(&s_presentationClock);
}

int ModernRestartPresentation(const RagePortConfig *config) {
    if (config == NULL || !s_initialized) return 0;
    RagePortConfig next = *config;
    ModernDetachPresentation();
    return ModernInit(&next);
}

/* Resolution changes replace render targets only. SDL retires the old
 * textures after submitted work finishes; no GPU idle wait, shader rebuild,
 * asset re-upload or UI teardown is needed. Allocate before committing so a
 * failed change leaves the current frame and settings intact. */
static int ModernResizePresentation(const RagePortConfig *next) {
    float logicalW = next->modernAspect == RAGE_MODERN_ASPECT_16_9
        ? 320.0f * (16.0f / 9.0f) / (4.0f / 3.0f) : 320.0f;
    float scale = fmaxf(0.5f, next->modernInternalScale);
    int width = (int)(logicalW * scale + 0.5f) & ~1;
    int height = (int)(240.0f * scale + 0.5f) & ~1;
    int mirrorW = (int)(148.0f * scale + 0.5f) & ~1;
    int mirrorH = (int)(36.0f * scale + 0.5f) & ~1;
    SDL_GPUTexture **slots[] = {&s_target, &s_depth, &s_mirrorTarget,
        &s_mirrorDepth, &s_postTarget, &s_finalTarget};
    SDL_GPUTexture *textures[6] = {0};
    for (int i = 0; i < 6; ++i) {
        if (i >= 4 && !*slots[i]) continue;
        SDL_GPUTextureCreateInfo info = {0};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = i == 1 || i == 3 ? SDL_GPU_TEXTUREFORMAT_D32_FLOAT : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        info.usage = i == 1 || i == 3 ? SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET : SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
        if (i != 3) info.usage |= SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.width = (Uint32)(i == 2 || i == 3 ? mirrorW : width);
        info.height = (Uint32)(i == 2 || i == 3 ? mirrorH : height);
        info.layer_count_or_depth = info.num_levels = 1;
        textures[i] = SDL_CreateGPUTexture(s_device, &info);
        if (!textures[i]) goto failed;
    }
    if (ModernSsaoReady() && !ModernSsaoResize(width, height)) goto failed;
#ifdef RAGE_FILAMENT_LAB
    /* The scene, its meshes and its materials survive a target resize. */
    LabReleasePending(true);
    RenderLabDetachTargets();
    if (s_labTransfer) SDL_ReleaseGPUTransferBuffer(s_device,s_labTransfer);
    s_labTransfer=NULL;
#endif
    for (int i = 0; i < 6; ++i) {
        if (*slots[i]) SDL_ReleaseGPUTexture(s_device, *slots[i]);
        *slots[i] = textures[i];
    }
    ModernDisableFrameHistory();
    s_logicalW = logicalW;
    s_overscanX = (logicalW - 320.0f) * 0.5f;
    s_targetW = width; s_targetH = height;
    s_mirrorTargetW = mirrorW; s_mirrorTargetH = mirrorH;
    s_haveRenderedFrame = 0;
    s_lastRenderedFrame = UINT32_MAX;
    return 1;
failed:
    for (int i = 0; i < 6; ++i)
        if (textures[i]) SDL_ReleaseGPUTexture(s_device, textures[i]);
    return 0;
}

/* Switches the screen effects the running device already supports. Resources
 * exist only while an effect is on, so this creates or releases them between
 * frames and leaves the targets and the device alone. */
static void ModernApplyEffects(const RagePortConfig *next) {
    const int live = s_resourcesReady;

    if (next->modernPost != s_config.modernPost) {
        s_config.modernPost = next->modernPost;
        if (live) {
            if (s_config.modernPost == RAGE_MODERN_POST_NONE) ModernDisablePost();
            else ModernEnablePost();
        }
    }
    if (next->modernSsao != s_config.modernSsao) {
        s_config.modernSsao = next->modernSsao;
        if (live) {
            if (s_config.modernSsao) ModernEnableSsao();
            else ModernDisableSsao();
        }
    }
    if (next->modernGrading != s_config.modernGrading ||
        next->modernBrightness != s_config.modernBrightness) {
        s_config.modernBrightness = next->modernBrightness;
        s_config.modernGrading = next->modernGrading;
        if (live) {
            if (ModernCompositeNeeded()) ModernEnableGrading();
            else ModernDisableGrading();
        }
    }
    if (live) ModernReleaseLinearSamplerIfUnused();
}

int ModernApplyConfig(const RagePortConfig *requested) {
    RagePortConfig next;

    if (requested == NULL || !s_initialized) return 0;
    next = *requested;
    MemoryBudgetApplyConfig(&next);
    if (!isfinite(next.modernBrightness) || next.modernBrightness < 0.5f ||
        next.modernBrightness > 1.5f) next.modernBrightness = 1.0f;
    /* Draw distance is read per frame by ModernDepthLimit: no rebuild.
     * Car lights are read when the race world publishes its lamps. */
    s_config.modernDrawDistance = next.modernDrawDistance;
    s_config.modernAtmosphere = next.modernAtmosphere;
    s_config.carLights = next.carLights ? 1 : 0;
    if (next.modernInternalScale != s_config.modernInternalScale ||
        next.modernAspect != s_config.modernAspect) {
        /* Opt-in frame-history captures own a full set of sized targets and
         * snapshots. Keep their existing restart semantics for diagnostics. */
        if (s_ringEnabled) return ModernRestartPresentation(&next);
        if (!s_resourcesReady || ModernResizePresentation(&next)) {
            s_config.modernInternalScale = next.modernInternalScale;
            s_config.modernAspect = next.modernAspect;
        }
    }
    if (next.modernTextureFilterLinear != s_config.modernTextureFilterLinear &&
        (!s_nativeGpuReady || ModernNativeGpuSetTextureFilter(next.modernTextureFilterLinear))) {
        s_config.modernTextureFilterLinear = next.modernTextureFilterLinear;
        if (s_skyAtlasSampler) SDL_ReleaseGPUSampler(s_device, s_skyAtlasSampler);
        s_skyAtlasSampler = NULL;
    }
    if (next.modernShadows != s_config.modernShadows) {
        int tile = next.modernShadows == 0 ? 0 : next.modernShadows == 1 ? 1024 : 2048;
        if (!s_nativeGpuReady || ModernNativeGpuSetShadowResolution(tile)) s_config.modernShadows = next.modernShadows;
    }
    {
        ModernApplyEffects(&next);
        if (s_config.modernFps != next.modernFps) {
            s_config.modernFps = next.modernFps;
            /* Only pacing changes. Keep the GPU resources, last image and
             * measured logic timestamps; render immediately in the new mode. */
            s_presentationClock.pacer = (ModernFramePacer){0};
            s_lastRenderedFrame = UINT32_MAX;
        }
    }
    PortConfigSetActive(&s_config);
    return 1;
}

void ModernShutdown(void) {
    MemoryBudgetStopWatch();
    if (!s_shutdownNeeded) return;
    s_shutdownNeeded = 0;
    ModernDetachPresentation();
    ModernAssetsShutdown();

    if (RuntimeConfigEnabled("diagnostics.renderer_lifecycle"))
        fprintf(stderr, "rage-port: modern session shutdown assets_ready=%d meshes=%u\n",
                ModernAssetsReady(), ModernAssetsCachedMeshCount());
}

int ModernPresentationActive(void) {
    return s_initialized;
}

/* Read back what the modern renderer is presenting. The frame capture the
 * smoke executable uses reads PS1 video memory, which the modern renderer
 * never writes to: it presents a texture of its own. Without this its output
 * cannot be looked at, which is the only way to tell whether the geometry it
 * draws is right. */
int ModernCaptureFrame(const char *path) {
    if (!ModernPresentationActive() || !s_resourcesReady || s_device == NULL || path == NULL ||
        path[0] == '\0') {
        return 0;
    }
    return ModernWriteTexturePpm(s_device, ModernPresentTexture(),
                                     s_targetW, s_targetH, path);
}

float ModernPresentationAspect(void) {
    return ModernPresentationActive() ? (4.0f/3.0f)*(s_logicalW/320.0f) : 4.0f/3.0f;
}

int ModernCullMarginX(void) {
    if (!ModernPresentationActive() || s_config.modernAspect != RAGE_MODERN_ASPECT_16_9) {
        return 0;
    }
    /* Half the widened logical width, rounded up: 320*(16/9)/(4/3) adds
     * ~53.3 columns per side. */
    return 54;
}

int ModernDepthLimit(void) {
    float multiplier;
    multiplier = s_config.modernDrawDistance;
    if (multiplier <= 1.0f) return 0;
    if (multiplier > (float)MODERN_FAR / 448.0f)
        multiplier = (float)MODERN_FAR / 448.0f;
    return (int)(448.0f * multiplier);
}
