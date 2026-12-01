#include "memory_budget.h"
#include "graphics_overlay.h"
#include "user_settings.h"
#include "hd_pack_ui.h"
#include "main_menu_ui.h"
#include "menu_console.h"
#include "analog_pad.h"
#include "menu_motion.h"
#include "menu_studio.h"
#include "game/scene.h"
#include "race_mods.h"
extern int g_SceneId;
#include "menu_logo.h"
#include "console_ui.h"
#include "console_aux.h"
#include "menu_art.h"
#include "hud_layout.h"
#include "console_settings.h"
#include "online/online.h"
#include "online/model.h"

#include <SDL3/SDL.h>
#include <psyz/overlay_sdl3.h>
#include <psyz/overlay_sdl3_gpu.h>
#include <psyz/present_sdl3_gpu.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "modern/modern_renderer.h"
#include "modern/shaders/overlay_frag_msl.h"
#include "modern/shaders/overlay_frag_spv.h"
#include "modern/shaders/overlay_vert_msl.h"
#include "modern/shaders/overlay_vert_spv.h"
#include "overlay_model.h"
#include "overlay_raster.h"
#include "touch_model.h"
#include "port_config.h"
#include "runtime_config.h"
#include "session_options.h"

/* The SDL side of the settings panel: events become model actions, and the
 * painted panel is uploaded and drawn over the frame. The rules live in
 * overlay_model.c and the pixels in overlay_raster.c. */

static void NativePointerMotion(float *x,float y);
static float PausePointerX(float x);
static int s_installed;
static OverlayModel s_model;
static OverlaySurface s_surface;
static OverlayLayout s_layout;
static SDL_Window *s_window;
static int s_windowW, s_windowH;
static PsyzOverlayEventCB_SDL3 s_prevEvent;
static PsyzOverlayRenderCB_SDL3GPU s_prevRender;
static int s_onlineClosed;

int PortGraphicsOverlayActive(void) { return s_model.open || OnlineActive(); }

int PortGraphicsOverlayTakeClosed(void) {
    int closed = OverlayModelTakeClosed(&s_model) || s_onlineClosed;
    s_onlineClosed = 0;
    return closed;
}

static unsigned NowMs(void) { return (unsigned)SDL_GetTicks(); }

/* ---- input ---- */

static void OpenPanel(void) {
    const RagePortConfig *active = PortActiveConfig();
    PortSessionOptions session;
    SDL_GPUDevice *device = NULL;
    int w = 0, h = 0;

    s_window = NULL;
    if (active == NULL ||
        !Psyz_VideoGetPresentationDevice_SDL3GPU(&s_window, &device)) {
        return;
    }
    PortSessionOptionsRead(&session);
    OverlayModelOpen(&s_model, active, &session);
    s_model.canStartRace=!OnlineActive() && PortMainMenuState().interactive;
    s_model.categoryFocus=s_model.canStartRace;
    s_model.raceContext=PortMenuConsoleRaceContext();s_model.pauseRoot=s_model.raceContext;
    s_model.trophyCount=PortMenuConsoleTrophies(s_model.trophyPlace,s_model.trophyClears);
    if (s_window != NULL) {
        SDL_GetWindowSizeInPixels(s_window, &w, &h);
        if (w > 0 && h > 0) {
            s_windowW = w;
            s_windowH = h;
            ConsoleSettingsLayout(w,h,&s_layout);
        }
    }
}

void PortGraphicsOverlayOpen(void) { if (!s_model.open) OpenPanel(); }

int PortGraphicsOverlayOpenRacePause(void) {
    if (OnlineActive() || !PortMenuConsoleRaceContext()) return 0;
    PortGraphicsOverlayOpen();
    return s_model.open && s_model.pauseRoot;
}

void PortGraphicsOverlayOpenRecords(int course, int reverse, const char *mode) {
    PortGraphicsOverlayOpen();
    if (!s_model.open) return;
    s_model.courseRecordsOpen = 1;
    s_model.recordCourse = course;
    s_model.recordReverse = reverse;
    s_model.recordLap = 0;
    snprintf(s_model.recordMode, sizeof(s_model.recordMode), "%s", mode);
    PortMenuConsoleReadRecords(&s_model.records);
}

void PortGraphicsOverlayOpenControls(void) {
    PortGraphicsOverlayOpen();
    if (!s_model.open) return;
    s_model.fromRaceSetup = 1;
    s_model.categoryFocus = 0;
    OverlayModelSwitchPage(&s_model, OVERLAY_PAGE_CONTROLS);
}

/* Value and page changes act once per press, so holding one must not run
 * through every value. Moving the selection may repeat. */
static OverlayAction KeyAction(SDL_Scancode key, int repeat) {
    switch (key) {
    case SDL_SCANCODE_UP: return OVERLAY_UP;
    case SDL_SCANCODE_DOWN: return OVERLAY_DOWN;
    case SDL_SCANCODE_LEFT: return repeat ? OVERLAY_NONE : OVERLAY_LEFT;
    case SDL_SCANCODE_RIGHT: return repeat ? OVERLAY_NONE : OVERLAY_RIGHT;
    case SDL_SCANCODE_PAGEUP: return repeat ? OVERLAY_NONE : OVERLAY_PAGE_PREV;
    case SDL_SCANCODE_PAGEDOWN: return repeat ? OVERLAY_NONE : OVERLAY_PAGE_NEXT;
    case SDL_SCANCODE_TAB: return repeat ? OVERLAY_NONE : OVERLAY_FOCUS_NEXT;
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_KP_ENTER:
    case SDL_SCANCODE_SPACE: return repeat ? OVERLAY_NONE : OVERLAY_ACTIVATE;
    default: return OVERLAY_NONE;
    }
}

static OverlayAction ButtonAction(SDL_GamepadButton button) {
    switch (button) {
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return OVERLAY_UP;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return OVERLAY_DOWN;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return OVERLAY_LEFT;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return OVERLAY_RIGHT;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return OVERLAY_PAGE_PREV;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return OVERLAY_PAGE_NEXT;
    case SDL_GAMEPAD_BUTTON_SOUTH: return OVERLAY_ACTIVATE;
    case SDL_GAMEPAD_BUTTON_EAST:
    case SDL_GAMEPAD_BUTTON_START: return OVERLAY_CLOSE;
    default: return OVERLAY_NONE;
    }
}

static int TouchEnabled(void);
static void OnTouchEvent(const SDL_Event *event);

static void OnMouse(float windowX, float windowY, int click) {
    float density;
    float x, y;

    if (!s_model.open || s_layout.scale <= 0.0f) return;
    density = s_window != NULL ? SDL_GetWindowPixelDensity(s_window) : 1.0f;
    x = (windowX * density - (float)s_layout.x) / s_layout.scale;
    y = (windowY * density - (float)s_layout.y) / s_layout.scale;

    ConsoleSettingsPointer(&s_model, PausePointerX(x), y, click, NowMs());
}

static void MainMenuMouse(float x, float y, int click) {
    SDL_Window *window=NULL;SDL_GPUDevice *device=NULL;
    if (!Psyz_VideoGetPresentationDevice_SDL3GPU(&window,&device) || !window) return;
    int width,height;SDL_GetWindowSizeInPixels(window,&width,&height);
    float density=SDL_GetWindowPixelDensity(window);
    float aspect=ModernPresentationAspect();
    int contentW=width,contentH=height;
    if (ModernPresentationActive()) {
        if ((float)width/height>aspect) contentW=(int)(height*aspect);
        else contentH=(int)(width/aspect);
    }
    OverlayLayout menu;
    ConsoleSettingsLayout(contentW,contentH,&menu);
    if(menu.scale>0)PortMainMenuPointer(1280,720,(x*density-(width-contentW)*.5f-menu.x)/menu.scale,
                                       (y*density-(height-contentH)*.5f-menu.y)/menu.scale,click);
}

/* Pasted text must never trigger the name editor's keyboard commands. */
static void SingleLineName(char *text){
    char *out=text;
    for(const char *p=text;*p && *p!='\r' && *p!='\n';p++)
        if((unsigned char)*p>=32)*out++=*p;
    *out=0;
}

static void OnEvent(const SDL_Event *event) {
    if (s_prevEvent != NULL) s_prevEvent(event);
    if(event->type==SDL_EVENT_WINDOW_FOCUS_LOST)PortMenuConsoleDragEnd();
    if(OnlineActive()&&!s_model.open){
        SDL_Window*w=NULL;SDL_GPUDevice*d=NULL;Psyz_VideoGetPresentationDevice_SDL3GPU(&w,&d);
        OnlineEvent(event,w);
        /* Flush the pad state before the offline menu resumes, just as when
         * closing settings. Otherwise the same Enter/A opens Online again. */
        if (!OnlineActive()) s_onlineClosed = 1;
        return;
    }
    if (!s_model.open && PortMainMenuState().interactive) {
        if(event->type==SDL_EVENT_KEY_DOWN&&event->key.scancode==SDL_SCANCODE_ESCAPE){
            if(PortMainMenuState().quitDialog && !event->key.repeat){
                MainMenuRect cancel=MainMenuQuitButton(1280,720,0);
                PortMainMenuPointer(1280,720,cancel.x+cancel.w/2,cancel.y+cancel.h/2,1);
            }
            return;
        }
        if(event->type==SDL_EVENT_MOUSE_MOTION) MainMenuMouse(event->motion.x,event->motion.y,0);
        if(event->type==SDL_EVENT_MOUSE_BUTTON_DOWN && event->button.button==SDL_BUTTON_LEFT)
            MainMenuMouse(event->button.x,event->button.y,1);
        if(event->type==SDL_EVENT_KEY_DOWN && !event->key.repeat) {
            if(event->key.scancode==SDL_SCANCODE_HOME) PortMainMenuEdge(0);
            if(event->key.scancode==SDL_SCANCODE_END) PortMainMenuEdge(1);
            if(event->key.scancode==SDL_SCANCODE_SPACE) {
                MainMenuState state=PortMainMenuState();
                MainMenuRect row=state.quitDialog?MainMenuQuitButton(1280,720,state.quitDialog-1):MainMenuRow(1280,720,state.selected,state.extraUnlocked);
                PortMainMenuPointer(1280,720,row.x+row.w/2,row.y+row.h/2,1);
            }
        }
    }
    if(!s_model.open && (PortConsoleAuxNameActive() || PortMenuConsoleNameActive())){
        int team=PortMenuConsoleNameActive();
        void (*edit)(const char *)=team?PortMenuConsoleText:PortConsoleAuxText;
        if(event->type==SDL_EVENT_TEXT_INPUT){edit(event->text.text);return;}
        if(event->type==SDL_EVENT_KEY_DOWN){
            SDL_Scancode key=event->key.scancode;
            int shortcut=(event->key.mod&(SDL_KMOD_CTRL|SDL_KMOD_GUI))!=0;
            if(key==SDL_SCANCODE_BACKSPACE || key==SDL_SCANCODE_DELETE){edit("\b");return;}
            if(key==SDL_SCANCODE_A && shortcut){edit("\x01");return;}
            if(key==SDL_SCANCODE_V && shortcut){
                if(!event->key.repeat){
                    char *clipboard=SDL_GetClipboardText();
                    if(clipboard){
                        SingleLineName(clipboard);
                        edit(clipboard);
                        SDL_free(clipboard);
                    }
                }
                return;
            }
            if(team && key==SDL_SCANCODE_TAB){if(!event->key.repeat)edit(event->key.mod&SDL_KMOD_SHIFT?"\v":"\t");return;}
            if(key==SDL_SCANCODE_RETURN || key==SDL_SCANCODE_KP_ENTER){if(!event->key.repeat)edit("\n");return;}
        }
    }
    if(!s_model.open&&(PortMenuConsoleActive()||PortConsoleAuxActive())) {
        SDL_Window *window=NULL;SDL_GPUDevice *device=NULL;
        if(Psyz_VideoGetPresentationDevice_SDL3GPU(&window,&device)&&window){
            int w,h;SDL_GetWindowSizeInPixels(window,&w,&h);float density=SDL_GetWindowPixelDensity(window);OverlayLayout nativeLayout;ConsoleSettingsLayout(w,h,&nativeLayout);
            if(event->type==SDL_EVENT_MOUSE_MOTION){float x=(event->motion.x*density-nativeLayout.x)/nativeLayout.scale,y=(event->motion.y*density-nativeLayout.y)/nativeLayout.scale;NativePointerMotion(&x,y);(PortMenuConsoleActive()?PortMenuConsolePointer:PortConsoleAuxPointer)(x,y,0);}
            if(event->type==SDL_EVENT_MOUSE_MOTION&&(event->motion.state&SDL_BUTTON_LMASK)&&PortMenuConsoleActive())PortMenuConsoleDrag(event->motion.xrel*density/nativeLayout.scale,event->motion.yrel*density/nativeLayout.scale);
            if(event->type==SDL_EVENT_MOUSE_BUTTON_UP&&event->button.button==SDL_BUTTON_LEFT)PortMenuConsoleDragEnd();
            if(event->type==SDL_EVENT_MOUSE_BUTTON_DOWN&&event->button.button==SDL_BUTTON_LEFT){float x=(event->button.x*density-nativeLayout.x)/nativeLayout.scale,y=(event->button.y*density-nativeLayout.y)/nativeLayout.scale;NativePointerMotion(&x,y);(PortMenuConsoleActive()?PortMenuConsolePointer:PortConsoleAuxPointer)(x,y,1);}
        }
        if(PortMenuConsoleActive() && event->type==SDL_EVENT_KEY_DOWN && event->key.scancode==SDL_SCANCODE_TAB){
            if(!event->key.repeat)PortMenuConsoleCycleSection(event->key.mod&SDL_KMOD_SHIFT?-1:1);
            return;
        }
        if(event->type==SDL_EVENT_KEY_DOWN&&event->key.scancode==SDL_SCANCODE_ESCAPE){if(!event->key.repeat){if(PortMenuConsoleActive())PortMenuConsoleBack();else PortConsoleAuxBack();}return;}
    }
    if (event->type >= SDL_EVENT_FINGER_DOWN && event->type <= SDL_EVENT_FINGER_CANCELED &&
        TouchEnabled()) {
        OnTouchEvent(event);
        return;
    }
    if(!s_model.open&&
       ((event->type==SDL_EVENT_GAMEPAD_BUTTON_DOWN&&event->gbutton.button==SDL_GAMEPAD_BUTTON_START)||
        (event->type==SDL_EVENT_KEY_DOWN&&!event->key.repeat&&event->key.scancode==SDL_SCANCODE_RETURN)) && PortGraphicsOverlayOpenRacePause())return;
    if (event->type == SDL_EVENT_KEY_DOWN) {
        SDL_Scancode key = event->key.scancode;

        if (key == SDL_SCANCODE_ESCAPE) {
            if (event->key.repeat) return;
            if (s_model.open) OverlayModelDo(&s_model,OVERLAY_CLOSE,NowMs());
            else if (g_SceneId == GAME_SCENE_REPLAY) RequestReplayExit();
            else OpenPanel();
        } else if (s_model.open) {
            OverlayModelDo(&s_model, KeyAction(key, event->key.repeat != 0),
                           NowMs());
        }
    } else if (!s_model.open) {
        return;
    } else if (event->type == SDL_EVENT_MOUSE_MOTION) {
        if (TouchEnabled() && event->motion.which == SDL_TOUCH_MOUSEID) return;
        OnMouse(event->motion.x, event->motion.y, (event->motion.state & SDL_BUTTON_LMASK) ? 2 : 0);
    } else if (event->type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
               event->button.button == SDL_BUTTON_LEFT) {
        if (TouchEnabled() && event->button.which == SDL_TOUCH_MOUSEID) return;
        OnMouse(event->button.x, event->button.y, 1);
    } else if (event->type == SDL_EVENT_MOUSE_BUTTON_UP &&
               event->button.button == SDL_BUTTON_LEFT) {
        OnMouse(event->button.x, event->button.y, -1);
    } else if (event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        OverlayModelDo(&s_model, ButtonAction(event->gbutton.button), NowMs());
    }
}

/* ---- GPU ---- */

typedef struct OverlayQuad {
    float rect[4];
    float uv[4];
    float tint[4];
} OverlayQuad;

static SDL_GPUDevice *s_device;
static SDL_GPUGraphicsPipeline *s_pipeline;
static SDL_GPUSampler *s_sampler;
static SDL_GPUTexture *s_texture;
static int s_textureW, s_textureH;
static SDL_GPUTextureFormat s_pipelineFormat;
static SDL_GPUTexture *s_raceArtTexture;
static int s_raceArtW,s_raceArtH;
static SDL_GPUTexture *s_titleTexture;
static OverlaySurface s_titleSurface;
static MainMenuState s_titleState;
static int s_titleW,s_titleH;
static unsigned s_menuRevision;
static int s_titleWasMenu;
static SDL_GPUTexture *s_previousTitle;static int s_previousW,s_previousH;
static MenuMotion s_titleMotion,s_panelMotion;
static SDL_GPUTexture *s_previousLobby;
static SDL_GPUTexture *s_studioBackdrop;
static int s_studioW,s_studioH;
static int s_previousLobbyH,s_lobbyPage;
static int LobbyPage(unsigned key){
    return key==1000u+OS_ROOMS || key==1000u+OS_ROOM || key==1000u+OS_ARCADE;
}
static int s_onlinePauseRows,s_onlineLeaveDialog;
float PortOnlinePanelPointerX(float x,float y){
    if(s_onlinePauseRows || s_onlineLeaveDialog)return x-MenuMotionRead(&s_panelMotion,NowMs(),MenuMotionReduced(RuntimeConfigEnabled("ui.reduced_motion"))).incomingX;
    if(!s_previousLobby || !s_lobbyPage || y<110 || y>=630)return x;
    return x-MenuMotionRead(&s_panelMotion,NowMs(),MenuMotionReduced(RuntimeConfigEnabled("ui.reduced_motion"))).incomingX;
}
static SDL_GPUTexture *s_medalTexture;
static int s_medalW,s_medalH,s_medalPlace,s_medalScene;
static uint64_t s_medalStart;

static int s_pauseShown,s_pauseClosing,s_pauseConfirm,s_pauseSubpage;
static float s_closeAlpha=1,s_closeX;
static MenuMotionFrame PanelMotion(void){
    return MenuMotionRead(&s_panelMotion,NowMs(),MenuMotionReduced(RuntimeConfigEnabled("ui.reduced_motion")));
}
static float PausePointerX(float x){
    return s_model.open && s_model.pauseRoot && (!s_pauseSubpage || s_pauseConfirm)?x-PanelMotion().incomingX:x;
}
static ConsoleRect s_drawer,s_previousDrawer,s_dialogBounds;
static int s_garage,s_prep,s_drawerTransition,s_dialog,s_dialogTransition;
static float s_bodyTop=110;
static OnlineView s_lastOnlineView;
static int s_onlinePaintValid,s_onlinePaintW,s_onlinePaintH;
static void NativePointerMotion(float *x,float y){
    MenuMotionFrame m=MenuMotionRead(&s_titleMotion,NowMs(),MenuMotionReduced(RuntimeConfigEnabled("ui.reduced_motion")));
    if(!m.active)return;
    if(s_dialogTransition || s_drawerTransition){
        ConsoleRect r=s_dialogTransition?s_dialogBounds:s_drawer;
        if((s_dialogTransition?s_dialogTransition:s_drawerTransition)>0 &&
           y>=r.y && y<r.y+r.h && *x>=r.x && *x<r.x+r.w+m.incomingX)*x-=m.incomingX;
    }else if(y>=s_bodyTop&&y<630)*x-=m.incomingX;
}

static TouchState s_touch;
static TouchLayout s_touchLayout;
static OverlaySurface s_atlas;
static SDL_GPUTexture *s_atlasTexture;
static int s_atlasW, s_atlasH;
static int s_touchW, s_touchH;
static SDL_Rect s_touchSafe;
static int s_touchEnabled = -1;

void PortGraphicsOverlayReleaseGpu(void) {
    if (s_device != NULL) {
        if(s_previousLobby)SDL_ReleaseGPUTexture(s_device,s_previousLobby);
        if(s_studioBackdrop)SDL_ReleaseGPUTexture(s_device,s_studioBackdrop);
        if(s_medalTexture)SDL_ReleaseGPUTexture(s_device,s_medalTexture);
        if(s_raceArtTexture)SDL_ReleaseGPUTexture(s_device,s_raceArtTexture);
        if (s_titleTexture != NULL) SDL_ReleaseGPUTexture(s_device,s_titleTexture);
        if(s_previousTitle)SDL_ReleaseGPUTexture(s_device,s_previousTitle);
        if (s_texture != NULL) SDL_ReleaseGPUTexture(s_device, s_texture);
        if (s_atlasTexture != NULL) SDL_ReleaseGPUTexture(s_device, s_atlasTexture);
        if (s_sampler != NULL) SDL_ReleaseGPUSampler(s_device, s_sampler);
        if (s_pipeline != NULL) SDL_ReleaseGPUGraphicsPipeline(s_device, s_pipeline);
    }
    s_onlinePaintValid=0;
    s_previousLobby=NULL;s_lobbyPage=0;
    s_studioBackdrop=NULL;s_studioW=s_studioH=0;
    s_medalTexture=NULL;s_medalScene=0;s_medalPlace=0;
    s_raceArtTexture=NULL;s_raceArtW=s_raceArtH=0;
    s_titleTexture=NULL;s_titleW=s_titleH=0;s_previousTitle=NULL;s_previousW=s_previousH=0;memset(&s_titleMotion,0,sizeof(s_titleMotion));
    s_atlasTexture = NULL;
    s_touchW = s_touchH = 0;
    s_texture = NULL;
    s_sampler = NULL;
    s_pipeline = NULL;
    s_device = NULL;
    s_textureW = s_textureH = 0;
    s_model.dirty = 1;
}

static SDL_GPUShader *CreateShader(SDL_GPUDevice *device, SDL_GPUShaderStage stage,
                                   const unsigned char *spirv, size_t spirvSize,
                                   const unsigned char *msl, size_t mslSize,
                                   const char *mslEntry, Uint32 samplers,
                                   Uint32 uniforms) {
    SDL_GPUShaderFormat formats = SDL_GetGPUShaderFormats(device);
    SDL_GPUShaderCreateInfo info;

    SDL_zero(info);
    info.stage = stage;
    info.num_samplers = samplers;
    info.num_uniform_buffers = uniforms;
    if (formats & SDL_GPU_SHADERFORMAT_SPIRV) {
        info.code = spirv;
        info.code_size = spirvSize;
        info.entrypoint = "main";
        info.format = SDL_GPU_SHADERFORMAT_SPIRV;
    } else if (formats & SDL_GPU_SHADERFORMAT_MSL) {
        info.code = msl;
        info.code_size = mslSize;
        info.entrypoint = mslEntry;
        info.format = SDL_GPU_SHADERFORMAT_MSL;
    } else {
        return NULL;
    }
    return SDL_CreateGPUShader(device, &info);
}

static int EnsurePipeline(SDL_GPUDevice *device, SDL_GPUTextureFormat format) {
    SDL_GPUShader *vertex, *fragment;
    SDL_GPUColorTargetDescription color;
    SDL_GPUGraphicsPipelineCreateInfo info;
    SDL_GPUSamplerCreateInfo sampler;

    if (s_device != NULL && s_device != device) PortGraphicsOverlayReleaseGpu();
    if (s_pipeline != NULL && s_pipelineFormat != format) {
        SDL_ReleaseGPUGraphicsPipeline(device,s_pipeline);s_pipeline=NULL;
        if(s_sampler){SDL_ReleaseGPUSampler(device,s_sampler);s_sampler=NULL;}
    }
    if (s_pipeline != NULL && s_sampler != NULL) return 1;
    s_pipelineFormat=format;
    s_device = device;
    vertex = CreateShader(device, SDL_GPU_SHADERSTAGE_VERTEX, overlay_vert_spv,
                          overlay_vert_spv_len, overlay_vert_msl,
                          overlay_vert_msl_len, "vs_overlay", 0, 1);
    fragment = CreateShader(device, SDL_GPU_SHADERSTAGE_FRAGMENT, overlay_frag_spv,
                            overlay_frag_spv_len, overlay_frag_msl,
                            overlay_frag_msl_len, "fs_overlay", 1, 0);
    if (vertex == NULL || fragment == NULL) {
        if (vertex != NULL) SDL_ReleaseGPUShader(device, vertex);
        if (fragment != NULL) SDL_ReleaseGPUShader(device, fragment);
        fprintf(stderr, "rage-port: graphics overlay shaders failed: %s\n",
                SDL_GetError());
        return 0;
    }
    SDL_zero(color);
    color.format = format;
    color.blend_state.enable_blend = true;
    color.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    color.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    color.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
    color.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    color.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    color.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    SDL_zero(info);
    info.vertex_shader = vertex;
    info.fragment_shader = fragment;
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    info.target_info.color_target_descriptions = &color;
    info.target_info.num_color_targets = 1;
    s_pipeline = SDL_CreateGPUGraphicsPipeline(device, &info);
    SDL_ReleaseGPUShader(device, vertex);
    SDL_ReleaseGPUShader(device, fragment);
    SDL_zero(sampler);
    sampler.min_filter = SDL_GPU_FILTER_LINEAR;
    sampler.mag_filter = SDL_GPU_FILTER_LINEAR;
    sampler.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sampler.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    s_sampler = SDL_CreateGPUSampler(device, &sampler);
    if (s_pipeline == NULL || s_sampler == NULL) {
        fprintf(stderr, "rage-port: graphics overlay pipeline failed: %s\n",
                SDL_GetError());
        PortGraphicsOverlayReleaseGpu();
        return 0;
    }
    return 1;
}

static int UploadTo(SDL_GPUDevice *device, SDL_GPUTexture **texture,
                    int *textureW, int *textureH,
                    const OverlaySurface *surface) {
    SDL_GPUTransferBufferCreateInfo transferInfo;
    SDL_GPUTransferBuffer *transfer;
    SDL_GPUCommandBuffer *command;
    SDL_GPUCopyPass *copy;
    SDL_GPUTextureTransferInfo source;
    SDL_GPUTextureRegion destination;
    Uint32 bytes = (Uint32)((size_t)surface->w * (size_t)surface->h * 4u);
    void *mapped;

    if (*texture == NULL || *textureW != surface->w ||
        *textureH != surface->h) {
        SDL_GPUTextureCreateInfo info;

        if (*texture != NULL) SDL_ReleaseGPUTexture(device, *texture);
        SDL_zero(info);
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.width = (Uint32)surface->w;
        info.height = (Uint32)surface->h;
        info.layer_count_or_depth = 1;
        info.num_levels = 1;
        *texture = SDL_CreateGPUTexture(device, &info);
        *textureW = surface->w;
        *textureH = surface->h;
        if (*texture == NULL) return 0;
    }
    SDL_zero(transferInfo);
    transferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    transferInfo.size = bytes;
    transfer = SDL_CreateGPUTransferBuffer(device, &transferInfo);
    if (transfer == NULL) return 0;
    mapped = SDL_MapGPUTransferBuffer(device, transfer, false);
    if (mapped == NULL) {
        SDL_ReleaseGPUTransferBuffer(device, transfer);
        return 0;
    }
    memcpy(mapped, surface->pixels, bytes);
    SDL_UnmapGPUTransferBuffer(device, transfer);
    command = SDL_AcquireGPUCommandBuffer(device);
    if (command == NULL) {
        SDL_ReleaseGPUTransferBuffer(device, transfer);
        return 0;
    }
    copy = SDL_BeginGPUCopyPass(command);
    SDL_zero(source);
    source.transfer_buffer = transfer;
    source.pixels_per_row = (Uint32)surface->w;
    source.rows_per_layer = (Uint32)surface->h;
    SDL_zero(destination);
    destination.texture = *texture;
    destination.w = (Uint32)surface->w;
    destination.h = (Uint32)surface->h;
    destination.d = 1;
    SDL_UploadToGPUTexture(copy, &source, &destination, false);
    SDL_EndGPUCopyPass(copy);
    SDL_SubmitGPUCommandBuffer(command);
    SDL_ReleaseGPUTransferBuffer(device, transfer);
    return 1;
}

static void PrepareStudioBackdrop(SDL_GPUDevice *device){
    if(s_studioBackdrop)return;
    enum { width=64,height=36 };
    unsigned char pixels[height+1][width][4]={0};
    for(int y=0;y<height+1;y++)for(int x=0;x<width;x++){
        MenuStudioColor color=MenuStudioBackdrop((x+.5f)/width,(y+.5f)/height);
        unsigned char *p=pixels[y][x];
        p[0]=color.r;p[1]=color.g;p[2]=color.b;p[3]=255;
    }
    OverlaySurface image={.w=width,.h=height+1,.pixels=&pixels[0][0][0]};
    if(!UploadTo(device,&s_studioBackdrop,&s_studioW,&s_studioH,&image) && s_studioBackdrop){
        SDL_ReleaseGPUTexture(device,s_studioBackdrop);
        s_studioBackdrop=NULL;
    }
}

static int UploadSurface(SDL_GPUDevice *device) {
    const OnlineView *online=OnlineViewState();
    unsigned key=1000u+(unsigned)online->screen;
    /* A category change repaints the open Options panel in place. Restarting
     * its entrance fade would expose the title screen beneath it. */
    if(s_model.open)
        key=s_model.raceContext?500u+(unsigned)s_model.pauseConfirm:100u;
    int wasOnlineLeave=s_onlineLeaveDialog;
    s_onlinePauseRows=!s_model.open && online->screen==OS_RACE && online->panel?online->count:0;
    s_onlineLeaveDialog=!s_model.open && online->panel && online->screen==OS_CONFIRM_LEAVE;
    if(s_onlineLeaveDialog)s_onlinePauseRows=online->count-2;
    if(s_onlinePauseRows)key+=1000;
    if(!s_panelMotion.initialized){s_panelMotion.initialized=1;s_panelMotion.key=0;}
    int changed=MenuMotionObserve(&s_panelMotion,key,NowMs(),key<s_panelMotion.key,
                                  PortFastMenusEnabled(),MenuMotionReduced(RuntimeConfigEnabled("ui.reduced_motion")));
    int lobby=!s_model.open && OnlineViewState()->panel && LobbyPage(key);
    if(changed && lobby && s_lobbyPage && s_texture){
        PrepareStudioBackdrop(device);
        if(s_previousLobby)SDL_ReleaseGPUTexture(device,s_previousLobby);
        s_previousLobby=s_texture;s_previousLobbyH=s_textureH;
        s_texture=NULL;s_textureW=s_textureH=0;
    }else if(changed){
        s_panelMotion.duration=(MenuMotionReduced(RuntimeConfigEnabled("ui.reduced_motion"))?70u:160u)/(PortFastMenusEnabled()?2u:1u);
        if(s_previousLobby){SDL_ReleaseGPUTexture(device,s_previousLobby);s_previousLobby=NULL;}
    }
    s_lobbyPage=lobby;
    if(!s_pauseShown)s_pauseSubpage=0;
    else if(s_pauseConfirm!=s_model.pauseConfirm)s_pauseSubpage=1;
    s_pauseShown=s_model.open && s_model.pauseRoot && !s_model.displayConfirm && !s_model.courseRecordsOpen;
    s_pauseClosing=0;
    s_pauseConfirm=s_model.pauseConfirm;
    if(s_onlinePauseRows || s_onlineLeaveDialog){s_pauseConfirm=s_pauseSubpage=0;s_panelMotion.travel=12;}
    /* Dismissing the dialog reveals the pause list already on screen. */
    if(wasOnlineLeave && s_onlinePauseRows && !s_onlineLeaveDialog)s_panelMotion.duration=0;
    if(s_pauseShown)s_panelMotion.travel=s_pauseConfirm?44:12;
    int uploaded=UploadTo(device,&s_texture,&s_textureW,&s_textureH,&s_surface);
    if(changed && uploaded)s_panelMotion.start=NowMs();
    return uploaded;
}

/* Repaints and uploads the panel when the model or the window changed. */
static void RefreshSurface(SDL_GPUDevice *device, SDL_Window *window) {
    int w = 0, h = 0;
    OverlayLayout layout;

    SDL_GetWindowSizeInPixels(window, &w, &h);
    if (w <= 0 || h <= 0 || !OverlayFontReady()) return;
    ConsoleSettingsLayout(w,h,&layout);
    s_surface.rasterDensity=ConsoleRasterDensity(w,h);
    if (w != s_windowW || h != s_windowH || layout.w != s_layout.w ||
        layout.h != s_layout.h) {
        s_model.dirty = 1;
    }
    s_windowW = w;
    s_windowH = h;
    s_layout = layout;
    if (!s_model.dirty) return;

    ConsolePaintSettings(&s_surface,&s_model);
    if (EnsurePipeline(device, SDL_GetGPUSwapchainTextureFormat(device, window))) {
        UploadSurface(device);
    }
    {
        const char *dump = RuntimeConfigGet("diagnostics.overlay_dump");
        if (dump && *dump) {
            int page=RuntimeConfigInt("diagnostics.overlay_dump_page",-1,-1,OVERLAY_PAGE_COUNT-1);
            if(page<0 || page==s_model.page)OverlaySurfaceDump(&s_surface,dump);
        }
    }
    s_model.dirty = 0;
}

static int PrepareMedal(SDL_GPUDevice *device,int place){
    if(s_medalTexture && s_medalPlace==place)return 1;
    int x,y,w,h,stride;
    const unsigned char *pixels=MenuArtPixels(place,&x,&y,&w,&h,&stride);
    if(!pixels)return 0;
    OverlaySurface image={.w=w,.h=h,.pixels=SDL_malloc((size_t)w*h*4)};
    if(!image.pixels)return 0;
    int ok=SDL_PremultiplyAlpha(w,h,SDL_PIXELFORMAT_RGBA32,pixels+y*stride+x*4,stride,
                                SDL_PIXELFORMAT_RGBA32,image.pixels,w*4,false) &&
           UploadTo(device,&s_medalTexture,&s_medalW,&s_medalH,&image);
    SDL_free(image.pixels);
    if(ok)s_medalPlace=place;
    return ok;
}
static int RefreshMainMenu(SDL_GPUDevice *device, SDL_GPUTextureFormat format,
                           int width, int height) {
    MainMenuState state = PortMainMenuState();
    int menu=PortMenuConsoleActive()?1:PortConsoleAuxActive()?2:0;
    if ((!state.active&&!menu)||width<=0||height<=0) return 0;
    if (!EnsurePipeline(device,format)) return 0;
    unsigned key=menu==1?100+PortMenuConsolePresentationKey():menu==2?4096+(unsigned)g_SceneId:1;
    int reduced=MenuMotionReduced(RuntimeConfigEnabled("ui.reduced_motion"));
    int back=menu==1 && s_titleMotion.key>=100 && s_titleMotion.key<4096 && s_titleMotion.key>key;
    int section=menu==1?PortMenuConsoleSection():-1;
    int garage=section==1;
    int previousPrep=s_prep;
    s_prep=section>=0;
    int dialog=menu==1 && PortMenuConsoleDialogActive();
    int previousDialog=s_dialog;
    if(dialog)s_dialogBounds=PortMenuConsoleDialogBounds();
    s_dialog=dialog;
    int previousGarage=s_garage;
    s_garage=garage;
    int changed=MenuMotionObserve(&s_titleMotion,key,NowMs(),back,PortFastMenusEnabled(),reduced);
    if(changed && s_titleTexture){
        s_bodyTop=s_prep && previousPrep?164:110;
        s_dialogTransition=s_titleWasMenu==1 && menu==1?dialog-previousDialog:0;
        s_previousDrawer=s_drawer;
        s_drawerTransition=previousGarage?1:garage && s_previousDrawer.w>0?-1:0;
        SDL_GPUTexture *texture=s_previousTitle;int tw=s_previousW,th=s_previousH;s_previousTitle=s_titleTexture;s_previousW=s_titleW;s_previousH=s_titleH;s_titleTexture=texture;s_titleW=tw;s_titleH=th;
        s_titleWasMenu=-1;
    }
    int density=MemoryBudgetGet()->tier==RAGE_MEMORY_NORMAL?ConsoleRasterDensity(width,height):1;
    if(s_titleSurface.rasterDensity!=density){s_titleSurface.rasterDensity=density;s_titleWasMenu=-1;}
    if (!s_titleTexture||menu!=s_titleWasMenu||
        (menu?s_menuRevision!=(menu==2?PortConsoleAuxRevision():PortMenuConsoleRevision()):state.quitDialog!=s_titleState.quitDialog||state.selected!=s_titleState.selected||state.extraUnlocked!=s_titleState.extraUnlocked||state.opacity!=s_titleState.opacity)) {
        int painted=menu==2?PortConsoleAuxPaint(&s_titleSurface):menu==1?PortMenuConsolePaint(&s_titleSurface):MainMenuPaint(&s_titleSurface,1280,720,&state);
        s_drawer=menu==1?PortMenuConsoleDrawerRect():(ConsoleRect){0};
        if(s_drawerTransition==1 && s_drawer.w==0)s_drawerTransition=0;
        if(changed && s_dialogTransition){
            s_titleMotion.direction=s_dialogTransition;
            s_titleMotion.duration=(reduced?70u:160u)/(PortFastMenusEnabled()?2u:1u);
        }else if(changed && s_drawerTransition){
            s_titleMotion.direction=s_drawerTransition;
            MenuMotionSetDrawer(&s_titleMotion,PortFastMenusEnabled(),reduced);
        }
        if(!painted||!UploadTo(device,&s_titleTexture,&s_titleW,&s_titleH,&s_titleSurface))return 0;
        /* Rasterizing the new destination can take longer than a short fade. */
        if(changed)s_titleMotion.start=NowMs();
        s_titleState=state;s_menuRevision=menu==2?PortConsoleAuxRevision():PortMenuConsoleRevision();s_titleWasMenu=menu;
    }
    int place=menu==2?PortConsoleResultPlace():0;
    if(place && PrepareMedal(device,place)){
        if(s_medalScene!=g_SceneId)s_medalStart=SDL_GetTicks();
        s_medalScene=g_SceneId;
    }else s_medalScene=0;
    return 1;
}
/* Native menus own the full display, including their letterbox/pillarbox.
 * Otherwise the retired framebuffer chrome can show around a 16:9 menu. */
static void DrawNativeMenuMatte(SDL_GPUCommandBuffer *command,SDL_GPURenderPass *pass,
                                int width,int height,const OverlayLayout *layout){
    SDL_GPUViewport viewport={0,0,(float)width,(float)height,0,1};
    SDL_Rect scissor={0,0,width,height};
    SDL_GPUTextureSamplerBinding binding={s_titleTexture,s_sampler};
    const SDL_Rect bars[]={
        {0,0,width,layout->y},
        {0,layout->y+layout->h,width,height-layout->y-layout->h},
        {0,layout->y,layout->x,layout->h},
        {layout->x+layout->w,layout->y,width-layout->x-layout->w,layout->h}
    };
    OverlayQuad q={{0},{.5f/s_titleW,((float)s_titleH-.5f)/s_titleH,.5f/s_titleW,((float)s_titleH-.5f)/s_titleH},{1,1,1,1}};
    SDL_SetGPUViewport(pass,&viewport);SDL_SetGPUScissor(pass,&scissor);
    SDL_BindGPUGraphicsPipeline(pass,s_pipeline);SDL_BindGPUFragmentSamplers(pass,0,&binding,1);
    for(unsigned i=0;i<sizeof(bars)/sizeof(bars[0]);i++){
        SDL_Rect r=bars[i];if(r.w<=0||r.h<=0)continue;
        q.rect[0]=2.0f*r.x/width-1;q.rect[1]=1-2.0f*r.y/height;
        q.rect[2]=2.0f*(r.x+r.w)/width-1;q.rect[3]=1-2.0f*(r.y+r.h)/height;
        SDL_PushGPUVertexUniformData(command,0,&q,sizeof(q));SDL_DrawGPUPrimitives(pass,6,1,0,0);
    }
}
static void DrawTitleRegion(SDL_GPUCommandBuffer *command,SDL_GPURenderPass *pass,SDL_GPUTexture *texture,int th,float left,float top,float right,float bottom,float dx,float alpha){
    if(!texture||th<2||alpha<=0||right<=left||bottom<=top)return;SDL_GPUTextureSamplerBinding binding={texture,s_sampler};SDL_BindGPUFragmentSamplers(pass,0,&binding,1);
    float maxV=(float)(th-1)/th;OverlayQuad q={{(left+dx)/640-1,1-top/360,(right+dx)/640-1,1-bottom/360},{left/1280,top/720*maxV,right/1280,bottom/720*maxV},{alpha,alpha,alpha,alpha}};
    SDL_PushGPUVertexUniformData(command,0,&q,sizeof(q));SDL_DrawGPUPrimitives(pass,6,1,0,0);
}
static void DrawResultMedal(SDL_GPUCommandBuffer *command,SDL_GPURenderPass *pass){
    if(!s_medalScene || !s_medalTexture)return;
    uint64_t elapsed=SDL_GetTicks()-s_medalStart;
    float reveal=MenuMedalReveal(elapsed,PortFastMenusEnabled(),MenuMotionReduced(RuntimeConfigEnabled("ui.reduced_motion")));
    if(reveal<=0)return;
    float scale=.96f+.04f*reveal;
    float w=260*scale,h=130*scale;
    float x=184-w*.5f,y=249-h*.5f+12*(1-reveal);
    OverlayQuad quad={{x/640-1,1-y/360,(x+w)/640-1,1-(y+h)/360},{0,0,1,1},{reveal,reveal,reveal,reveal}};
    SDL_GPUTextureSamplerBinding binding={s_medalTexture,s_sampler};
    SDL_BindGPUFragmentSamplers(pass,0,&binding,1);
    SDL_PushGPUVertexUniformData(command,0,&quad,sizeof(quad));
    SDL_DrawGPUPrimitives(pass,6,1,0,0);
}
static void DrawMainMenuNative(SDL_GPUCommandBuffer *command,SDL_GPURenderPass *pass,int width,int height){
    OverlayLayout layout;ConsoleSettingsLayout(width,height,&layout);DrawNativeMenuMatte(command,pass,width,height,&layout);
    SDL_GPUViewport viewport={(float)layout.x,(float)layout.y,(float)layout.w,(float)layout.h,0,1};SDL_Rect clip={SDL_max(0,layout.x),SDL_max(0,layout.y),SDL_min(width,layout.w),SDL_min(height,layout.h)};
    SDL_SetGPUViewport(pass,&viewport);SDL_SetGPUScissor(pass,&clip);SDL_BindGPUGraphicsPipeline(pass,s_pipeline);
    MenuMotionFrame motion=MenuMotionRead(&s_titleMotion,NowMs(),MenuMotionReduced(RuntimeConfigEnabled("ui.reduced_motion")));
    if(motion.active && s_previousTitle && (s_dialogTransition || s_drawerTransition)){
        int opening=(s_dialogTransition?s_dialogTransition:s_drawerTransition)>0;
        ConsoleRect r=s_dialogTransition?s_dialogBounds:(opening?s_drawer:s_previousDrawer);
        float right=r.x+r.w,bottom=r.y+r.h;
        if(opening){
            DrawTitleRegion(command,pass,s_titleTexture,s_titleH,0,0,1280,r.y,0,1);
            DrawTitleRegion(command,pass,s_titleTexture,s_titleH,0,bottom,1280,720,0,1);
            DrawTitleRegion(command,pass,s_titleTexture,s_titleH,0,r.y,r.x,bottom,0,1);
            DrawTitleRegion(command,pass,s_titleTexture,s_titleH,right,r.y,1280,bottom,0,1);
            DrawTitleRegion(command,pass,s_previousTitle,s_previousH,r.x,r.y,right,bottom,0,1);
            DrawTitleRegion(command,pass,s_titleTexture,s_titleH,r.x,r.y,right,bottom,motion.incomingX,motion.incomingAlpha);
        }else{
            DrawTitleRegion(command,pass,s_titleTexture,s_titleH,0,0,1280,720,0,1);
            DrawTitleRegion(command,pass,s_previousTitle,s_previousH,r.x,r.y,right,bottom,motion.outgoingX,motion.outgoingAlpha);
        }
        return;
    }
    DrawTitleRegion(command,pass,s_titleTexture,s_titleH,0,0,1280,s_bodyTop,0,1);
    if(motion.active&&s_previousTitle)DrawTitleRegion(command,pass,s_previousTitle,s_previousH,0,s_bodyTop,1280,630,motion.outgoingX,motion.outgoingAlpha);
    DrawTitleRegion(command,pass,s_titleTexture,s_titleH,0,s_bodyTop,1280,630,motion.incomingX,motion.incomingAlpha);
    DrawTitleRegion(command,pass,s_titleTexture,s_titleH,0,630,1280,720,0,1);
    DrawResultMedal(command,pass);
}
int PortOnlinePreviewRenderTarget(SDL_GPUDevice *device,SDL_GPUCommandBuffer *command,
                                SDL_GPUTexture *target,int width,int height){
    if(!s_onlinePaintValid || (!s_lastOnlineView.hasGarageCar && !s_lastOnlineView.replaying) || !s_texture ||
       !EnsurePipeline(device,SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM))return 0;
    SDL_GPUColorTargetInfo color={.texture=target,.load_op=SDL_GPU_LOADOP_LOAD,.store_op=SDL_GPU_STOREOP_STORE};
    SDL_GPURenderPass *pass=SDL_BeginGPURenderPass(command,&color,1,NULL);
    if(!pass)return 0;
    OverlayLayout l;ConsoleSettingsLayout(width,height,&l);
    if(s_lastOnlineView.replaying && s_windowW>0 && s_windowH>0){
        l.x=s_layout.x*width/s_windowW;l.y=s_layout.y*height/s_windowH;
        l.w=s_layout.w*width/s_windowW;l.h=s_layout.h*height/s_windowH;
    }
    SDL_GPUViewport viewport={l.x,l.y,l.w,l.h,0,1};
    SDL_SetGPUViewport(pass,&viewport);
    SDL_BindGPUGraphicsPipeline(pass,s_pipeline);
    DrawTitleRegion(command,pass,s_texture,s_textureH,0,0,1280,720,0,1);
    SDL_EndGPURenderPass(pass);
    return 1;
}

void PortMainMenuRenderTarget(SDL_GPUDevice *device, SDL_GPUCommandBuffer *command,
                              SDL_GPUTexture *target, int width, int height, int capturedMenu) {
    PortMenuConsoleSetPreviewReady(capturedMenu);
    if (!RefreshMainMenu(device,SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,width,height)) return;
    SDL_GPUColorTargetInfo color = {0};
    color.texture=target;
    color.load_op=SDL_GPU_LOADOP_LOAD;
    color.store_op=SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass *pass=SDL_BeginGPURenderPass(command,&color,1,NULL);
    if (pass) { DrawMainMenuNative(command,pass,width,height);SDL_EndGPURenderPass(pass); }
}


#include "hud_gpu.inc"

/* ---- touch pad ---- */

/* The phone build always has it; elsewhere it is for trying the pad out. */
static int TouchEnabled(void) {
    if (s_touchEnabled < 0) {
#ifdef __ANDROID__
        s_touchEnabled = 1;
#else
        s_touchEnabled = RuntimeConfigEnabled("controls.touch");
#endif
    }
    return s_touchEnabled;
}

uint32_t PortTouchHeldControls(void) {
    return TouchEnabled() && !s_model.open ? TouchHeldMask(&s_touch) : 0u;
}

static void OnTouchPressed(uint32_t pressed) {
    if (pressed & (1u << TOUCH_SETTINGS)) {
        TouchReleaseAll(&s_touch);
        OpenPanel();
    }
}

static void OnTouchEvent(const SDL_Event *event) {
    const float x = event->tfinger.x * (float)s_touchW;
    const float y = event->tfinger.y * (float)s_touchH;
    const int64_t id = (int64_t)event->tfinger.fingerID;

    if (s_model.open) {
        TouchReleaseAll(&s_touch);
        if ((event->type == SDL_EVENT_FINGER_DOWN ||
             event->type == SDL_EVENT_FINGER_MOTION ||
             event->type == SDL_EVENT_FINGER_UP || event->type == SDL_EVENT_FINGER_CANCELED) &&
            s_windowW > 0 && s_windowH > 0 && s_layout.scale > 0.0f) {
            float px = event->tfinger.x * (float)s_windowW;
            float py = event->tfinger.y * (float)s_windowH;
            ConsoleSettingsPointer(&s_model,
                                PausePointerX((px - (float)s_layout.x) / s_layout.scale),
                                (py - (float)s_layout.y) / s_layout.scale,
                                (event->type == SDL_EVENT_FINGER_UP || event->type == SDL_EVENT_FINGER_CANCELED) ? -1 :
                                event->type == SDL_EVENT_FINGER_DOWN ? 1 : 2, NowMs());
        }
        return;
    }
    if (s_touchW <= 0) {
        TouchReleaseAll(&s_touch);
        return;
    }
    switch (event->type) {
    case SDL_EVENT_FINGER_DOWN:
        OnTouchPressed(TouchFingerDown(&s_touch, &s_touchLayout, id, x, y));
        break;
    case SDL_EVENT_FINGER_MOTION:
        OnTouchPressed(TouchFingerMove(&s_touch, &s_touchLayout, id, x, y));
        break;
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED:
        TouchFingerUp(&s_touch, id);
        break;
    default:
        break;
    }
}

/* Lays the pad out for the window and repaints its atlas when that changed. */
static void RefreshTouch(SDL_GPUDevice *device, SDL_Window *window) {
    int w = 0, h = 0, lw = 0, lh = 0, atlasW, atlasH;
    SDL_Rect safe = {0};

    SDL_GetWindowSizeInPixels(window, &w, &h);
    if (w <= 0 || h <= 0 || !OverlayFontReady()) return;
    SDL_GetWindowSize(window, &lw, &lh);
    SDL_GetWindowSafeArea(window, &safe);
    if (w != s_touchW || h != s_touchH) {
        fprintf(stderr, "rage-port: touch pad window=%dx%d logical=%dx%d safe=%d,%d %dx%d\n",
                w, h, lw, lh, safe.x, safe.y, safe.w, safe.h);
    }
    if (safe.w > 0 && safe.h > 0 && lw > 0 && lh > 0 &&
        (w != lw || h != lh)) {
        float sx = (float)w / (float)lw;
        float sy = (float)h / (float)lh;
        safe.x = (int)((float)safe.x * sx + 0.5f);
        safe.y = (int)((float)safe.y * sy + 0.5f);
        safe.w = (int)((float)safe.w * sx + 0.5f);
        safe.h = (int)((float)safe.h * sy + 0.5f);
    }
    if (safe.w <= 0 || safe.h <= 0) safe = (SDL_Rect){0, 0, w, h};
    if (w == s_touchW && h == s_touchH && s_atlasTexture != NULL &&
        memcmp(&safe, &s_touchSafe, sizeof(safe)) == 0) return;
    s_touchSafe = safe;
    s_touchW = w;
    s_touchH = h;
    TouchComputeLayout(safe.x, safe.y, safe.w, safe.h, &s_touchLayout);
    TouchAtlasSize(&s_touchLayout, &atlasW, &atlasH);
    if (!OverlaySurfaceResize(&s_atlas, atlasW, atlasH)) return;
    OverlayPaintTouchAtlas(&s_atlas, &s_touchLayout);
    if (EnsurePipeline(device, SDL_GetGPUSwapchainTextureFormat(device, window))) {
        UploadTo(device, &s_atlasTexture, &s_atlasW, &s_atlasH, &s_atlas);
    }
}

static void DrawTouch(SDL_GPUCommandBuffer *command, SDL_GPURenderPass *pass) {
    const uint32_t held = TouchHeldMask(&s_touch);
    SDL_GPUTextureSamplerBinding binding;
    SDL_GPUViewport viewport;
    SDL_Rect scissor;
    int control;

    if (s_pipeline == NULL || s_atlasTexture == NULL || s_touchW <= 0) return;
    viewport = (SDL_GPUViewport){0.0f, 0.0f, (float)s_touchW, (float)s_touchH,
                                 0.0f, 1.0f};
    scissor = (SDL_Rect){0, 0, s_touchW, s_touchH};
    SDL_SetGPUViewport(pass, &viewport);
    SDL_SetGPUScissor(pass, &scissor);
    SDL_BindGPUGraphicsPipeline(pass, s_pipeline);
    binding.texture = s_atlasTexture;
    binding.sampler = s_sampler;
    SDL_BindGPUFragmentSamplers(pass, 0, &binding, 1);
    for (control = 0; control < TOUCH_CONTROL_COUNT; control++) {
        const TouchRect *rect = &s_touchLayout.rect[control];
        OverlayQuad quad;
        int ox, oy;

        TouchAtlasOrigin(&s_touchLayout, control, (held >> control) & 1u, &ox,
                         &oy);
        quad.rect[0] = rect->x / (float)s_touchW * 2.0f - 1.0f;
        quad.rect[1] = 1.0f - rect->y / (float)s_touchH * 2.0f;
        quad.rect[2] = (rect->x + rect->w) / (float)s_touchW * 2.0f - 1.0f;
        quad.rect[3] = 1.0f - (rect->y + rect->h) / (float)s_touchH * 2.0f;
        quad.uv[0] = (float)ox / (float)s_atlasW;
        quad.uv[1] = (float)oy / (float)s_atlasH;
        quad.uv[2] = ((float)ox + rect->w) / (float)s_atlasW;
        quad.uv[3] = ((float)oy + rect->h) / (float)s_atlasH;
        quad.tint[0] = quad.tint[1] = quad.tint[2] = quad.tint[3] = 1.0f;
        SDL_PushGPUVertexUniformData(command, 0, &quad, sizeof(quad));
        SDL_DrawGPUPrimitives(pass, 6, 1, 0, 0);
    }
}

static void SavePreferences(void) {
    const char *path = RuntimeConfigSettingsPath();
    PortSessionOptions session;
    if (!path) return;
    PortSessionOptionsRead(&session);
    if (s_model.displayConfirm) session.fullscreen = s_model.previousFullscreen;
    if (!UserSettingsSave(path, PortActiveConfig(), &session)) {
        snprintf(s_model.settingsStatus, sizeof(s_model.settingsStatus),
                 "Could not save settings. Changes apply until quit.");
        fprintf(stderr, "rage-port: cannot save settings %s: %s\n", path, SDL_GetError());
    } else s_model.settingsStatus[0] = '\0';
    s_model.dirty = 1;
}

static void RestoreAndTrackDisplayMode(void) {
    static int lastFullscreen = -1;
    SDL_Window *window;
    SDL_GPUDevice *device;
    if (!Psyz_VideoGetPresentationDevice_SDL3GPU(&window, &device) || !window) return;
    PortSessionOptions session;
    PortSessionOptionsRead(&session);
    if (lastFullscreen < 0) {
        if (RuntimeConfigGet("video.fullscreen")) {
            session.fullscreen = RuntimeConfigEnabled("video.fullscreen");
            PortSessionOptionsApply(&session);
            PortSessionOptionsRead(&session);
        }
    } else if (lastFullscreen != session.fullscreen && !s_model.sessionPending) SavePreferences();
    lastFullscreen = session.fullscreen;
}

static void RotateGarageWithStick(void){
    static Uint64 previous;
    Uint64 now=SDL_GetTicksNS();
    float dt=previous?SDL_min((now-previous)/1e9f,.05f):0;
    previous=now;
    SDL_Gamepad *pad=AnalogActiveGamepad();
    if(!pad || s_model.open || (s_window && !(SDL_GetWindowFlags(s_window)&SDL_WINDOW_INPUT_FOCUS)))return;
    float axis=SDL_GetGamepadAxis(pad,SDL_GAMEPAD_AXIS_RIGHTX)/32768.f;
    if(SDL_fabsf(axis)<=.2f)return;
    float dx=SDL_copysignf((SDL_fabsf(axis)-.2f)/.8f,axis)*300.f*dt;
    if(!OnlineActive())PortMenuConsoleRotate(dx);
    else{
        const OnlineView *v=OnlineViewState();
        if(v->screen==OS_DRIVER_SETUP && v->hasGarageCar && !v->customizing)OnlineGarageDrag(dx,0);
    }
}
void PortGraphicsOverlayTick(void) {
    RotateGarageWithStick();

    static int restoredAppearance;
    if(!restoredAppearance){
        ConsoleSetHighContrast(RuntimeConfigEnabled("ui.high_contrast"));
        ConsoleSetInterfaceScale(RuntimeConfigInt("ui.interface_scale",100,90,105));
        restoredAppearance=1;
    }
    if(!ResultStudioScene(g_SceneId))s_medalScene=0;
    if(s_titleMotion.initialized && (g_SceneId==GAME_SCENE_RACE || g_SceneId==GAME_SCENE_REPLAY)){
        s_titleMotion=(MenuMotion){0};
        s_titleWasMenu=-1;
    }
    int logoW,logoH;const unsigned char *logo=PortMenuLogo(&logoW,&logoH);
    if(logo)MainMenuSetLogo(logo,logoW,logoH);
    if(s_previousLobby && (!OnlineActive() || !PanelMotion().active)){SDL_ReleaseGPUTexture(s_device,s_previousLobby);s_previousLobby=NULL;}
    if(!OnlineActive())s_lobbyPage=0;
    OnlineSmokeTick();
    OnlineSampleInput();
    if(s_model.open||!OnlineActive())s_onlinePaintValid=0;
    if(OnlineActive())OnlineTick();
    static int wasTextEntry;
    const OnlineView *onlineView=OnlineActive()?OnlineViewState():NULL;
    int textEntry=onlineView?onlineView->editing!=0:
        PortMenuConsoleNameActive() || PortConsoleAuxNameActive();
    if(textEntry || wasTextEntry){
        SDL_Window *window=NULL;SDL_GPUDevice *device=NULL;
        if(Psyz_VideoGetPresentationDevice_SDL3GPU(&window,&device) && window){
            if(textEntry!=SDL_TextInputActive(window)){
                if(textEntry)SDL_StartTextInput(window);else SDL_StopTextInput(window);
            }
            wasTextEntry=textEntry;
        }
    }
    if(OnlineActive()){
        if(!s_model.open){
            SDL_Window*w=NULL;SDL_GPUDevice*d=NULL;
            if(Psyz_VideoGetPresentationDevice_SDL3GPU(&w,&d)&&w){
                SDL_GetWindowSizeInPixels(w,&s_windowW,&s_windowH);
/* Lobby UI changes on input/network messages, not every racing tick. */
OnlineView paintView=*onlineView;if(paintView.panel)memset(paintView.hud,0,sizeof(paintView.hud));
int repaint=!s_onlinePaintValid||s_onlinePaintW!=s_windowW||s_onlinePaintH!=s_windowH||memcmp(&paintView,&s_lastOnlineView,sizeof(paintView));
if(repaint&&OnlinePaint(&s_surface,s_windowW,s_windowH,&s_layout)&&EnsurePipeline(d,SDL_GetGPUSwapchainTextureFormat(d,w))&&UploadSurface(d)){
    s_lastOnlineView=paintView;s_onlinePaintW=s_windowW;s_onlinePaintH=s_windowH;s_onlinePaintValid=1;
}
if(!getenv("PSYZ_HEADLESS")){HudRaceState hud;if(PortRaceHudRead(&hud))PrepareRaceArt(d,SDL_GetGPUSwapchainTextureFormat(d,w));}
            }
            return;
        }
    }
    if (MemoryBudgetGet()->tier != RAGE_MEMORY_NORMAL && !s_model.settingsStatus[0]) {
        SDL_strlcpy(s_model.settingsStatus,"Low memory: graphics capped and HD assets suspended.",sizeof(s_model.settingsStatus));
        s_model.dirty = 1;
    }
    /* The headless menu sweep exercises the same native pages as players. */
    if (RuntimeConfigEnabled("hooks.option_sweep") && s_model.open) {
        static int sweepTick;
        int page = sweepTick++ / 4;
        if (page < OVERLAY_PAGE_COUNT) {
            if (sweepTick % 4 == 1) {
                s_model.page = page;
                s_model.selected = 0;
                s_model.dirty = 1;
                fprintf(stderr, "smoke native options page=%d\n", page);
            }
        } else OverlayModelClose(&s_model);
    }
    RestoreAndTrackDisplayMode();
    HdPackUiTick(&s_model);
    SDL_GPUDevice *device = NULL;
    SDL_Window *window = NULL;
    OverlayPending due = OverlayModelTakePending(&s_model, NowMs());

    if (due.config) {
        if (!ModernApplyConfig(&s_model.values.config))
            fprintf(stderr, "rage-port: graphics settings could not be applied\n");
        OverlayModelAdopt(&s_model, PortActiveConfig());
    }
    if (due.session) {
        if(ConsoleHighContrast()!=s_model.values.session.highContrast || ConsoleInterfaceScale()!=s_model.values.session.interfaceScale){s_titleWasMenu=-1;s_onlinePaintValid=0;}
        PortSessionOptionsApply(&s_model.values.session);
        PortSessionOptionsRead(&s_model.values.session);
        s_model.dirty = 1;
    }
    if (due.config || due.session) SavePreferences();
    if(s_model.raceAction){int action=s_model.raceAction;s_model.raceAction=0;PortMenuConsoleRaceAction(action);}
    if(s_model.randomRace){s_model.randomRace=0;OverlayModelClose(&s_model);PortMenuConsoleRandomRace();}
/* UI resolution follows the physical display, independently of 3D scale.
 * Headless captures are composited into their offscreen target instead. */
if(!getenv("PSYZ_HEADLESS")){
    SDL_Window *uiWindow=NULL;SDL_GPUDevice *uiDevice=NULL;
    if(Psyz_VideoGetPresentationDevice_SDL3GPU(&uiWindow,&uiDevice)&&uiWindow){
        int w,h;SDL_GetWindowSizeInPixels(uiWindow,&w,&h);
        SDL_GPUTextureFormat format=SDL_GetGPUSwapchainTextureFormat(uiDevice,uiWindow);
        PortMenuConsoleSetPreviewReady(PortMenuConsoleActive());
        RefreshMainMenu(uiDevice,format,w,h);
        HudRaceState hud;if(PortRaceHudRead(&hud))PrepareRaceArt(uiDevice,format);

    }
}
if(!s_model.open && s_pauseShown){
    s_pauseShown=0;
    if(PortMenuConsoleRaceContext()){
        int reduced=MenuMotionReduced(RuntimeConfigEnabled("ui.reduced_motion"));
        MenuMotionFrame current=PanelMotion();
        s_closeAlpha=s_pauseSubpage?1:current.incomingAlpha;
        s_closeX=s_pauseSubpage?0:current.incomingX;
        MenuMotionObserve(&s_panelMotion,0,NowMs(),1,PortFastMenusEnabled(),reduced);
        s_panelMotion.duration=(reduced?70u:160u)/(PortFastMenusEnabled()?2u:1u);
        s_panelMotion.travel=12;
        s_pauseClosing=1;
    }
}
if(s_pauseClosing){
    if(!s_model.open && PortMenuConsoleRaceContext() && PanelMotion().active)return;
    s_pauseClosing=0;
}
if (!s_model.open && !TouchEnabled()){memset(&s_panelMotion,0,sizeof(s_panelMotion));return;}
    if (!Psyz_VideoGetPresentationDevice_SDL3GPU(&window, &device)) return;
    if (!s_model.open) {
        RefreshTouch(device, window);
        return;
    }
    s_window = window;
    RefreshSurface(device, window);
}

static void DrawPanelFrame(SDL_GPUCommandBuffer *command, SDL_GPURenderPass *pass,MenuMotionFrame motion) {
    OverlayQuad quad;
    SDL_GPUTextureSamplerBinding binding;
    SDL_GPUViewport viewport;
    SDL_Rect scissor;
    float w, h;

    if (s_pipeline == NULL || s_texture == NULL || s_windowW <= 0) {
        return;
    }
    w = (float)s_windowW;
    h = (float)s_windowH;
    viewport = (SDL_GPUViewport){0.0f, 0.0f, w, h, 0.0f, 1.0f};
    scissor = (SDL_Rect){0, 0, s_windowW, s_windowH};
    SDL_SetGPUViewport(pass, &viewport);
    SDL_SetGPUScissor(pass, &scissor);
    SDL_BindGPUGraphicsPipeline(pass, s_pipeline);
    binding.texture = s_texture;
    binding.sampler = s_sampler;
    SDL_BindGPUFragmentSamplers(pass, 0, &binding, 1);

    if(s_pauseShown || s_pauseClosing || s_onlinePauseRows || s_onlineLeaveDialog){
        float alpha=s_pauseClosing?s_closeAlpha*motion.outgoingAlpha:motion.incomingAlpha;
        float dx=s_pauseClosing?s_closeX+motion.outgoingX:motion.incomingX;
        int fixedPanel=(s_pauseSubpage || s_onlineLeaveDialog) && !s_pauseClosing;
        float baseAlpha=fixedPanel?1:alpha;
        /* The stationary scrim is the corner texel of the pause surface. */
        OverlayQuad scrim={{-1,1,1,-1},{.5f/s_textureW,.5f/s_textureH,.5f/s_textureW,.5f/s_textureH},{baseAlpha,baseAlpha,baseAlpha,baseAlpha}};
        SDL_PushGPUVertexUniformData(command,0,&scrim,sizeof(scrim));
        SDL_DrawGPUPrimitives(pass,6,1,0,0);
        ConsoleRect r=ConsolePauseBounds(s_onlinePauseRows?s_onlinePauseRows:PAUSE_COUNT);
        SDL_GPUViewport content={(float)s_layout.x,(float)s_layout.y,(float)s_layout.w,(float)s_layout.h,0,1};
        SDL_SetGPUViewport(pass,&content);
        DrawTitleRegion(command,pass,s_texture,s_textureH,r.x,r.y,r.x+r.w,r.y+r.h,fixedPanel?0:dx,baseAlpha);
        if(s_pauseConfirm || s_onlineLeaveDialog){
            ConsoleRect dialog=PauseConfirmationBounds();
            DrawTitleRegion(command,pass,s_texture,s_textureH,dialog.x,dialog.y,dialog.x+dialog.w,dialog.y+dialog.h,dx,alpha);
        }
        return;
    }
    /* Backdrop: the solid texel, dimmed. */
    quad.rect[0] = -1.0f; quad.rect[1] = 1.0f;
    quad.rect[2] = 1.0f;  quad.rect[3] = -1.0f;
    quad.uv[0] = quad.uv[2] = 0.5f / (float)s_textureW;
    quad.uv[1] = quad.uv[3] = ((float)s_textureH - 0.5f) / (float)s_textureH;
    quad.tint[0] = quad.tint[1] = quad.tint[2] = 1.0f;
    quad.tint[3] = s_model.open && s_model.pauseRoot ? 0.0f : 0.62f;
    if((s_model.open || !s_lastOnlineView.hasGarageCar) && (!OnlineRaceActive()||OnlinePanelOpen()||s_model.open)){
        SDL_PushGPUVertexUniformData(command, 0, &quad, sizeof(quad));
        SDL_DrawGPUPrimitives(pass, 6, 1, 0, 0);
    }

    if(s_previousLobby && s_lobbyPage && motion.active){
        SDL_GPUViewport content={(float)s_layout.x,(float)s_layout.y,(float)s_layout.w,(float)s_layout.h,0,1};
        SDL_SetGPUViewport(pass,&content);
        DrawTitleRegion(command,pass,s_texture,s_textureH,0,0,1280,110,0,1);
        DrawTitleRegion(command,pass,s_studioBackdrop,s_studioH,0,110,1280,630,0,1);
        DrawTitleRegion(command,pass,s_previousLobby,s_previousLobbyH,0,110,1280,630,motion.outgoingX,motion.outgoingAlpha);
        DrawTitleRegion(command,pass,s_texture,s_textureH,0,110,1280,630,motion.incomingX,motion.incomingAlpha);
        DrawTitleRegion(command,pass,s_texture,s_textureH,0,630,1280,720,0,1);
        return;
    }
    /* The panel at one texel per pixel. */
    quad.rect[0] = (float)s_layout.x / w * 2.0f - 1.0f;
    quad.rect[1] = 1.0f - (float)s_layout.y / h * 2.0f;
    quad.rect[2] = (float)(s_layout.x + s_layout.w) / w * 2.0f - 1.0f;
    quad.rect[3] = 1.0f - (float)(s_layout.y + s_layout.h) / h * 2.0f;
    quad.uv[0] = 0.0f;
    quad.uv[1] = 0.0f;
    quad.uv[2] = 1.0f;
    quad.uv[3] = (float)(s_textureH - 1) / (float)s_textureH;
    float opacity=motion.incomingAlpha;
    quad.tint[0]=quad.tint[1]=quad.tint[2]=quad.tint[3]=opacity;
    SDL_PushGPUVertexUniformData(command, 0, &quad, sizeof(quad));
    SDL_DrawGPUPrimitives(pass, 6, 1, 0, 0);
}

static void DrawPanel(SDL_GPUCommandBuffer *command,SDL_GPURenderPass *pass){
    DrawPanelFrame(command,pass,PanelMotion());
}

static void OnRender(SDL_GPUCommandBuffer *command, SDL_GPURenderPass *pass) {
#ifdef RAGE_FILAMENT_LAB
    // This is the final Metal drawable. The race/HUD render target is offscreen.
    ModernObserveSwapchainFrame(command);
#endif
    if (s_prevRender != NULL) s_prevRender(command, pass);
if(!getenv("PSYZ_HEADLESS")){
    SDL_Window *window=NULL;SDL_GPUDevice *device=NULL;
    if(Psyz_VideoGetPresentationDevice_SDL3GPU(&window,&device)&&window){
        int w,h;SDL_GetWindowSizeInPixels(window,&w,&h);
        HudRaceState hud;if(s_raceArtTexture&&PortRaceHudRead(&hud))DrawRaceArt(command,pass,w,h,&hud);
        if(!OnlineActive()&&s_titleTexture&&(PortMainMenuState().active||PortMenuConsoleActive()||PortConsoleAuxActive()))DrawMainMenuNative(command,pass,w,h);
    }
}
if (s_model.open||OnlineActive()||s_pauseClosing) DrawPanel(command, pass);
    else if (TouchEnabled()) DrawTouch(command, pass);
}

void PortGraphicsOverlayInstall(void) {
    if (s_installed) return;
    s_installed = 1;
    atexit(OnlineShutdown);
    s_prevEvent = Psyz_OverlayEvent_SDL3(OnEvent);
    s_prevRender = Psyz_OverlayRender_SDL3GPU(OnRender);
}
