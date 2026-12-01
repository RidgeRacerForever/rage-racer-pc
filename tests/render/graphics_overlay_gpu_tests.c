/* Draws the graphics panel into an offscreen target through the same code the
 * game uses on the swapchain, then reads the image back: the backdrop must
 * dim what is behind the panel, and the panel itself must land centred, at
 * one texel per pixel, with its own text and rows drawn in. */
#include <SDL3/SDL.h>
#include "session_options.h"
#include "console_online.h"
#include "console_controls.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The module under test is compiled into this file so its private state can
 * be driven directly; the host services it calls are replaced below. */
#include "graphics_overlay.c"
int g_SceneId;
static int replayExits;
void RequestReplayExit(void){replayExits++;}
static OnlineView onlineView;
const OnlineView *OnlineViewState(void){return &onlineView;}
int PortFastMenusEnabled(void){return 0;}
unsigned PortMenuConsolePresentationKey(void){return 0;}
ConsoleRect PortMenuConsoleDialogBounds(void){return MenuDialogRect();}
int PortMenuConsoleDialogActive(void){return 0;}
ConsoleRect PortMenuConsoleDrawerRect(void){return (ConsoleRect){0};}
int PortMenuConsoleSection(void){return 0;}
SDL_Gamepad *AnalogActiveGamepad(void){return NULL;}
void OnlineGarageDrag(float dx,float dy){(void)dx;(void)dy;}
void PortMenuConsoleRotate(float dx){(void)dx;}
void PortMenuConsoleDrag(float x,float y){(void)x;(void)y;}
void PortMenuConsoleDragEnd(void){}
#include "modern/scene_capture.h"

static int s_testOnlineActive;
void OnlineOpen(void){s_testOnlineActive=1;}
int OnlineActive(void){return s_testOnlineActive;}
int OnlineRaceActive(void){return 0;}
int OnlinePanelOpen(void){return s_testOnlineActive;}
void OnlineTick(void){}
void OnlineSampleInput(void){}
int OnlineEvent(const SDL_Event *e,SDL_Window *w){
    (void)w;
    if(e->type==SDL_EVENT_KEY_DOWN||e->type==SDL_EVENT_GAMEPAD_BUTTON_DOWN||e->type==SDL_EVENT_MOUSE_BUTTON_DOWN)s_testOnlineActive=0;
    return 1;
}
int OnlinePaint(OverlaySurface*s,int w,int h,OverlayLayout*l){(void)s;(void)w;(void)h;(void)l;return 0;}
void OnlineShutdown(void){s_testOnlineActive=0;}
void OnlineSmokeTick(void){}

const RageMemoryBudget *MemoryBudgetGet(void){static const RageMemoryBudget budget={16384,8192,RAGE_MEMORY_NORMAL};return &budget;}
void HdPackUiTick(struct OverlayModel *model){(void)model;}
MainMenuState PortMainMenuState(void){return (MainMenuState){0};}
void PortMainMenuPointer(int w,int h,float x,float y,int click){(void)w;(void)h;(void)x;(void)y;(void)click;}
void PortMainMenuEdge(int last){(void)last;}
MainMenuRect MainMenuRow(int w,int h,int item,int extraUnlocked){(void)extraUnlocked;(void)w;(void)h;(void)item;return (MainMenuRect){0};}
int MainMenuPaint(OverlaySurface *s,int w,int h,const MainMenuState *state){(void)s;(void)w;(void)h;(void)state;return 0;}
int ModernPresentationActive(void){return 1;}
float ModernPresentationAspect(void){return 16.0f/9.0f;}
static RagePortConfig s_active;

PsyzOverlayEventCB_SDL3 Psyz_OverlayEvent_SDL3(PsyzOverlayEventCB_SDL3 cb) {
    (void)cb;
    return NULL;
}
PsyzOverlayRenderCB_SDL3GPU Psyz_OverlayRender_SDL3GPU(
    PsyzOverlayRenderCB_SDL3GPU cb) {
    (void)cb;
    return NULL;
}
static int s_presentationAvailable;

bool Psyz_VideoGetPresentationDevice_SDL3GPU(SDL_Window **window,
                                             SDL_GPUDevice **device) {
    *window = NULL;
    *device = NULL;
    return s_presentationAvailable != 0;
}
int ModernApplyConfig(const RagePortConfig *config) {
    s_active = *config;
    return 1;
}
const RagePortConfig *PortActiveConfig(void) { return &s_active; }
const char *RuntimeConfigGet(const char *key) {
    (void)key;
    return NULL;
}
int RuntimeConfigInt(const char *key,int fallback,int minimum,int maximum){
    (void)key;(void)minimum;(void)maximum;return fallback;
}
int RuntimeConfigEnabled(const char *key) {
    (void)key;
    return 0;
}
static const char *settingsPath;
const char *RuntimeConfigSettingsPath(void) { return settingsPath; }
static int SavedModeIs(const char *line){
    char *contents=SDL_LoadFile(settingsPath,NULL);
    int matches=contents && strstr(contents,line);
    SDL_free(contents);
    return matches;
}
static PortSessionOptions s_storedSession;
static int s_haveSession;

void PortSessionOptionsRead(PortSessionOptions *options) {
    if (!s_haveSession) {
        memset(&s_storedSession, 0, sizeof(s_storedSession));
        s_storedSession.analog = 1;
        s_storedSession.wheel = 1;
        s_storedSession.steeringLinearity = 0.5f;
        s_storedSession.forceFeedback = 1;
        s_storedSession.forceFeedbackGain = 55;
        s_storedSession.masterPercent = 100;
        s_storedSession.music = 15;
        s_storedSession.effects = 15;
        s_storedSession.hudEdges = 1;
        s_storedSession.showLapTimes = 1;
        s_storedSession.showTimeLimit = 1;
        s_storedSession.chaseDistance = 1.0f;
        s_storedSession.chaseHeight = 1.0f;
        s_haveSession = 1;
    }
    *options = s_storedSession;
}

void PortSessionOptionsApply(const PortSessionOptions *options) {
    s_storedSession = *options;
    s_haveSession = 1;
}

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s: %s\n", \
    __LINE__, #x, SDL_GetError()); return 1; } } while (0)

enum { TARGET_W = 1280, TARGET_H = 820 };

static int menuActive,sectionSteps,raceActive;
static void Press(SDL_Scancode key) {
    SDL_Event event;

    SDL_zero(event);
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.scancode = key;
    OnEvent(&event);
}

static void Repeat(SDL_Scancode key) {
    SDL_Event event;

    SDL_zero(event);
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.scancode = key;
    event.key.repeat = true;
    OnEvent(&event);
}

static int ScaleIndex(void) {
    return OverlayPageSettings(OVERLAY_PAGE_GRAPHICS, &(int){0})[1].get(
        &s_model.values);
}

/* The adapter turns events into model actions and applies what the model says
 * is due. The rules themselves are tested without SDL in overlay_model_tests. */
static int TestPanelControls(void) {
    int scale;
    int scaleAfter;
    /* Click near the bottom-right of the Controls tab at each display scale. */
    const int percents[]={90,100,105};
    for(int i=0;i<3;i++){
        PortSessionOptions session={0};
        OverlayModelOpen(&s_model,&s_active,&session);
        ConsoleSetInterfaceScale(percents[i]);
        ConsoleSettingsLayout(1920,1080,&s_layout);
        CHECK(fabsf(s_layout.scale-1.5f*percents[i]/100)<.001f);
        OnMouse(s_layout.x+296*s_layout.scale,s_layout.y+330*s_layout.scale,1);
        CHECK(s_model.page==OVERLAY_PAGE_CONTROLS);
        CHECK(s_layout.y+690*s_layout.scale<=1080);
    }
    ConsoleSetInterfaceScale(100);
    OverlayModelClose(&s_model);


    s_active.modernInternalScale = 4.0f;
    s_presentationAvailable = 1;

    CHECK(!PortGraphicsOverlayActive());
    raceActive=1;
    s_presentationAvailable=0;
    CHECK(!PortGraphicsOverlayOpenRacePause() && !PortGraphicsOverlayActive());
    s_presentationAvailable=1;
    CHECK(PortGraphicsOverlayOpenRacePause() && s_model.pauseRoot);
    Repeat(SDL_SCANCODE_ESCAPE);CHECK(PortGraphicsOverlayActive());
    Press(SDL_SCANCODE_ESCAPE);
    CHECK(!PortGraphicsOverlayActive() && PortGraphicsOverlayTakeClosed());
    Press(SDL_SCANCODE_ESCAPE);CHECK(s_model.open && s_model.pauseRoot);
    Press(SDL_SCANCODE_RETURN);
    CHECK(!s_model.open && PortGraphicsOverlayTakeClosed());
    raceActive=0;
    g_SceneId=GAME_SCENE_REPLAY;
    Press(SDL_SCANCODE_ESCAPE);Repeat(SDL_SCANCODE_ESCAPE);
    CHECK(replayExits==1 && !s_model.open);
    g_SceneId=0;
    menuActive=1;Press(SDL_SCANCODE_TAB);CHECK(sectionSteps==1);
    Repeat(SDL_SCANCODE_TAB);CHECK(sectionSteps==1);
    SDL_Event backTab={0};backTab.type=SDL_EVENT_KEY_DOWN;backTab.key.scancode=SDL_SCANCODE_TAB;
    backTab.key.mod=SDL_KMOD_SHIFT;OnEvent(&backTab);CHECK(sectionSteps==0);
    menuActive=0;
    Press(SDL_SCANCODE_DOWN);
    CHECK(!PortGraphicsOverlayActive() && s_model.selected == 0);
    Press(SDL_SCANCODE_ESCAPE);
    CHECK(PortGraphicsOverlayActive());

    Press(SDL_SCANCODE_DOWN);
    Press(SDL_SCANCODE_RIGHT);
    CHECK(s_model.configPending);
    Press(SDL_SCANCODE_LEFT);

    Press(SDL_SCANCODE_UP);
    Press(SDL_SCANCODE_UP);
    CHECK(s_model.selected == OverlayModelRowCount(&s_model) - 1);
    Press(SDL_SCANCODE_DOWN);
    CHECK(s_model.selected == 0);
    Press(SDL_SCANCODE_DOWN);
    scale = ScaleIndex();
    Press(SDL_SCANCODE_RIGHT);
    scaleAfter = ScaleIndex();
    CHECK(scaleAfter == (scale + 1) % 6);

    /* A held key steps once: each value can rebuild the presentation. */
    Repeat(SDL_SCANCODE_RIGHT);
    CHECK(ScaleIndex() == scaleAfter);

    /* Changes reach the renderer from the main loop once the player has
     * stopped stepping, not from the event and not at once. */
    s_active.modernInternalScale = 0.0f;
    PortGraphicsOverlayTick();
    CHECK(s_active.modernInternalScale == 0.0f && s_model.configPending);
    s_model.changedAtMs -= OVERLAY_APPLY_DELAY_MS;
    PortGraphicsOverlayTick();
    CHECK(s_active.modernInternalScale == 3.0f * 0.0f + (scaleAfter == 0 ? 1.0f :
          scaleAfter == 1 ? 2.0f : scaleAfter == 2 ? 3.0f : scaleAfter == 3 ? 4.0f :
          scaleAfter == 4 ? 6.0f : 8.0f));
    CHECK(!s_model.configPending);

    /* Page Down leaves graphics for controls; a session option applies from
     * the next tick without waiting. */
    Press(SDL_SCANCODE_PAGEDOWN);
    CHECK(s_model.page == OVERLAY_PAGE_DETAILS);
    Press(SDL_SCANCODE_PAGEDOWN);
    CHECK(s_model.page == OVERLAY_PAGE_CONTROLS && s_model.selected == 0);
    Press(SDL_SCANCODE_RIGHT);
    CHECK(s_model.values.session.analog == 0 && s_model.sessionPending);
    PortGraphicsOverlayTick();
    CHECK(s_storedSession.analog == 0 && !s_model.sessionPending);
    Press(SDL_SCANCODE_PAGEDOWN);
    CHECK(s_model.page == OVERLAY_PAGE_AUDIO);
    Press(SDL_SCANCODE_LEFT);
    CHECK(s_model.values.session.masterPercent == 95 && s_model.values.session.music == 15);
    Press(SDL_SCANCODE_DOWN);
    Press(SDL_SCANCODE_LEFT);
    CHECK(s_model.values.session.music == 14);
    PortGraphicsOverlayTick();
    Press(SDL_SCANCODE_PAGEDOWN);
    CHECK(s_model.page == OVERLAY_PAGE_VIEW);
    Press(SDL_SCANCODE_PAGEDOWN);
    CHECK(s_model.page == OVERLAY_PAGE_GAMEPLAY);
    Press(SDL_SCANCODE_PAGEDOWN);
    CHECK(s_model.page == OVERLAY_PAGE_ACCESSIBILITY);
    Press(SDL_SCANCODE_RIGHT);
    PortGraphicsOverlayTick();
    CHECK(s_storedSession.interfaceScale == 105);
    Press(SDL_SCANCODE_DOWN);
    Press(SDL_SCANCODE_RIGHT);
    PortGraphicsOverlayTick();
    CHECK(s_storedSession.highContrast == 1);
    Press(SDL_SCANCODE_PAGEDOWN);
    CHECK(s_model.page == OVERLAY_PAGE_MODS && s_model.selected == 0);
    Press(SDL_SCANCODE_RETURN);
    CHECK(s_model.packAction == 1 && !s_model.configPending &&
          !s_model.sessionPending);
    s_model.packAction = 0;
    Press(SDL_SCANCODE_DOWN);
    Press(SDL_SCANCODE_RETURN);
    CHECK(s_model.packAction == 5);
    s_model.packAction = 0;
    Press(SDL_SCANCODE_DOWN);
    Press(SDL_SCANCODE_RETURN);
    CHECK(s_model.packAction == 2);
    s_model.packAction = 0;
    Press(SDL_SCANCODE_PAGEDOWN);
    CHECK(s_model.page == OVERLAY_PAGE_GRAPHICS && s_model.selected == 0);

    /* Display mode is a host action;
     * it must reach the session adapter without rebuilding the renderer. */
    {
        int count;
        const OverlaySetting *settings = OverlayPageSettings(OVERLAY_PAGE_GRAPHICS, &count);
        int row = 0;
        while (row < count && strcmp(settings[row].label, "Display mode")) ++row;
        CHECK(row < count);
        char path[96];
        snprintf(path,sizeof(path),"graphics-overlay-%llu.ini",(unsigned long long)SDL_GetTicksNS());
        settingsPath=path;
        s_model.selected = row;
        Press(SDL_SCANCODE_RIGHT);
        CHECK(s_model.sessionPending && !s_model.configPending);
        PortGraphicsOverlayTick();
        CHECK(s_storedSession.fullscreen == 1 && s_model.values.session.fullscreen == 1);
        CHECK(SavedModeIs("fullscreen=false\n"));

        Press(SDL_SCANCODE_ESCAPE); /* Revert the pending display confirmation. */
        PortGraphicsOverlayTick();
        CHECK(s_storedSession.fullscreen == 0 && !s_model.displayConfirm);
        CHECK(SavedModeIs("fullscreen=false\n"));
        Press(SDL_SCANCODE_RIGHT);
        PortGraphicsOverlayTick();
        Press(SDL_SCANCODE_RIGHT);
        Press(SDL_SCANCODE_RETURN);
        PortGraphicsOverlayTick();
        CHECK(s_storedSession.fullscreen && SavedModeIs("fullscreen=true\n"));
        CHECK(SDL_RemovePath(path));
        settingsPath=NULL;
    }

    /* Closing and then reading the close flag happens exactly once. */
    Press(SDL_SCANCODE_ESCAPE);
    CHECK(PortGraphicsOverlayActive() && s_model.categoryFocus);
    Press(SDL_SCANCODE_TAB);
    CHECK(!s_model.categoryFocus);
    Press(SDL_SCANCODE_ESCAPE);
    Press(SDL_SCANCODE_ESCAPE);
    CHECK(!PortGraphicsOverlayActive());
    CHECK(PortGraphicsOverlayTakeClosed());
    CHECK(!PortGraphicsOverlayTakeClosed());

    /* Browsing another leaderboard must not become the course for the next race. */
    menuActive=1;
    PortGraphicsOverlayOpenRecords(2,1,"Time Attack");
    Press(SDL_SCANCODE_RIGHT);Press(SDL_SCANCODE_PAGEUP);Press(SDL_SCANCODE_DOWN);
    CHECK(s_model.recordCourse==3 && !s_model.recordReverse && s_model.recordLap);
    Press(SDL_SCANCODE_ESCAPE);
    CHECK(menuActive && !PortGraphicsOverlayActive() && PortGraphicsOverlayTakeClosed());
    PortGraphicsOverlayOpenRecords(2,1,"Time Attack");
    CHECK(s_model.recordCourse==2 && s_model.recordReverse && !s_model.recordLap);
    Press(SDL_SCANCODE_RETURN);
    CHECK(!PortGraphicsOverlayActive() && PortGraphicsOverlayTakeClosed());
    menuActive=0;

    /* The resume row closes it as well. */
    Press(SDL_SCANCODE_ESCAPE);
    s_model.selected = OverlayModelSettingCount(&s_model) + 1;
    Press(SDL_SCANCODE_RETURN);
    CHECK(!PortGraphicsOverlayActive() && PortGraphicsOverlayTakeClosed());

    /* Online must request the same pad flush as settings on every exit path.
     * Without it Enter/A remains a fresh press in the offline main menu. */
    OnlineOpen();
    Press(SDL_SCANCODE_RETURN);
    CHECK(!PortGraphicsOverlayActive() && PortGraphicsOverlayTakeClosed());
    CHECK(!PortGraphicsOverlayTakeClosed());
    OnlineOpen();
    Press(SDL_SCANCODE_ESCAPE);
    CHECK(!PortGraphicsOverlayActive() && PortGraphicsOverlayTakeClosed());
    OnlineOpen();
    SDL_Event leave={0};
    leave.type=SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    leave.gbutton.button=SDL_GAMEPAD_BUTTON_SOUTH;
    OnEvent(&leave);
    CHECK(!PortGraphicsOverlayActive() && PortGraphicsOverlayTakeClosed());
    CHECK(!PortGraphicsOverlayTakeClosed());
    s_presentationAvailable = 0;
    return 0;
}

static int Differs(const uint8_t *a, const uint8_t *b) {
    return a[0] != b[0] || a[1] != b[1] || a[2] != b[2];
}

static int s_testBackdrop;
static float s_testReveal;
static int TestInputAndSwatches(void){
    OverlaySurface surface={0};ConsoleCanvas canvas;CHECK(ConsoleBegin(&canvas,&surface));
    OverlaySurface baseline={0};ConsoleCanvas base;CHECK(ConsoleBegin(&base,&baseline));
    ConsoleRect box={62,120,340,43};
    ConsoleInput(&canvas,box,"Server","https://example.invalid/a/very/long/path/zażółć-gęślą-jaźń","Type here...",1,1);
    int visible=0;for(int y=120;y<163;y++)for(int x=403;x<430;x++){const unsigned char *p=surface.pixels+((size_t)y*surface.w+x)*4;CHECK(!memcmp(p,baseline.pixels+((size_t)y*baseline.w+x)*4,4));}
    for(int y=125;y<158;y++)for(int x=240;x<385;x++){const unsigned char *p=surface.pixels+((size_t)y*surface.w+x)*4;visible+=p[0]>100;}
    CHECK(visible>50);OverlaySurfaceRelease(&baseline);
    ConsoleSwatch(&canvas,(ConsoleRect){500,200,58,25},0x004080,1,1);
    const unsigned char *pixel=surface.pixels+((size_t)210*surface.w+510)*4;CHECK(pixel[0]==0&&pixel[1]==0x40&&pixel[2]==0x80);
    pixel=surface.pixels+((size_t)198*surface.w+510)*4;CHECK(pixel[0]>200&&pixel[1]>200&&pixel[2]>200);
    OverlaySurfaceRelease(&surface);return 0;
}

/* Pointer coverage belongs to the native layout, not the removed 600px panel. */
static int TestCourseRecords(void){
    OverlayModel m = {.open=1,.courseRecordsOpen=1};
    OverlayModelDo(&m,OVERLAY_LEFT,0);
    CHECK(m.recordCourse==3);
    OverlayModelDo(&m,OVERLAY_RIGHT,0);
    CHECK(m.recordCourse==0);
    ConsoleSettingsPointer(&m,685,169,1,0);
    CHECK(m.recordCourse==2 && m.open);
    OverlayModelDo(&m,OVERLAY_PAGE_NEXT,0);
    OverlayModelDo(&m,OVERLAY_DOWN,0);
    CHECK(m.recordReverse && m.recordLap && m.recordCourse==2);
    ConsoleSettingsPointer(&m,90,215,1,0);
    CHECK(!m.recordReverse && m.recordLap);
    ConsoleSettingsPointer(&m,330,215,1,0);
    CHECK(!m.recordReverse && !m.recordLap);
    ConsoleSettingsPointer(&m,1080,669,1,0);
    CHECK(!m.open && OverlayModelTakeClosed(&m));
    return 0;
}
static int TestNativeSettingsPointer(void){
    OverlayModel model;PortSessionOptions session;PortSessionOptionsRead(&session);
    OverlayModelOpen(&model,&s_active,&session);
    const int pages[]={OVERLAY_PAGE_GRAPHICS,OVERLAY_PAGE_DETAILS,OVERLAY_PAGE_CONTROLS,OVERLAY_PAGE_AUDIO,OVERLAY_PAGE_VIEW,OVERLAY_PAGE_GAMEPLAY,OVERLAY_PAGE_ACCESSIBILITY,OVERLAY_PAGE_MODS};
    for(unsigned i=0;i<sizeof(pages)/sizeof(pages[0]);i++){
        int before=model.page;ConsoleSettingsPointer(&model,90,205+i*51,0,0);CHECK(model.page==before);
        ConsoleSettingsPointer(&model,90,205+i*51,1,0);CHECK(model.page==pages[i]);
        int count=OverlayModelSettingCount(&model);
        ConsoleSettingsPointer(&model,420,246,0,0);CHECK(model.categoryFocus);
        ConsoleSettingsPointer(&model,1100,190,0,0);CHECK(model.categoryFocus);
        ConsoleSettingsPointer(&model,85,665,0,0);CHECK(model.categoryFocus);
        OverlayModelDo(&model,OVERLAY_RIGHT,0);CHECK(!model.categoryFocus);
        for(int row=0;row<count;row++){ConsoleSettingsPointer(&model,420,240+row*(model.page==OVERLAY_PAGE_AUDIO?68:model.page==OVERLAY_PAGE_GRAPHICS?62:48),0,0);CHECK(model.selected==row);}
    }
    model.page=OVERLAY_PAGE_GAMEPLAY;OverlayModelSelect(&model,0);
    ConsoleSettingsPointer(&model,420,240+4*48,1,1);
    CHECK(!model.randomRace && model.selected==0);
    model.canStartRace=1;ConsoleSettingsPointer(&model,420,240+4*48,1,2);
    CHECK(model.randomRace && model.selected==4);
    model.page=OVERLAY_PAGE_GRAPHICS;int count;const OverlaySetting *settings=OverlayPageSettings(model.page,&count);
    int brightness=-1;for(int i=0;i<count;i++)if(!strcmp(settings[i].label,"Brightness"))brightness=i;
    CHECK(brightness>=0);ConsoleRect rail=ConsoleSliderRail((ConsoleRect){334,230+brightness*62,892,62});
    float bar=rail.x,y=rail.y;
    ConsoleSettingsPointer(&model,bar+rail.w*.5f,y,1,10);CHECK(fabsf(model.values.config.modernBrightness-1.0f)<.001f);
    ConsoleSettingsPointer(&model,bar+rail.w+100,y+70,2,20);CHECK(fabsf(model.values.config.modernBrightness-1.5f)<.001f);
    ConsoleSettingsPointer(&model,bar-100,y-70,2,30);CHECK(fabsf(model.values.config.modernBrightness-.5f)<.001f);
    ConsoleSettingsPointer(&model,0,0,-1,40);CHECK(!model.sliderDragging);
    float saved=model.values.config.modernBrightness;ConsoleSettingsPointer(&model,bar+rail.w*.5f,y,2,50);CHECK(model.values.config.modernBrightness==saved);
    OverlayModelSwitchPage(&model,OVERLAY_PAGE_AUDIO);
    ConsoleSettingsPointer(&model,bar+rail.w+2,251,1,51);
    ConsoleSettingsPointer(&model,bar-20,251,2,52);
    ConsoleSettingsPointer(&model,0,0,-1,53);
    ConsoleSettingsPointer(&model,bar+rail.w*.5f,332,1,54);
    CHECK(model.values.session.masterPercent==0 && model.values.session.music==8);
    ConsoleSettingsPointer(&model,0,0,-1,54);
    ConsoleSettingsPointer(&model,bar+rail.w*.5f,400,1,55);
    CHECK(model.values.session.effects==8);
    ConsoleSettingsPointer(&model,0,0,-1,55);
    model.page=OVERLAY_PAGE_CONTROLS;
    ConsoleSettingsPointer(&model,450,251+5*48,1,55);
    CHECK(model.page==OVERLAY_PAGE_BINDINGS);
    model.raceContext=1;
    ConsoleSettingsPointer(&model,105,669,1,55);
    CHECK(model.open && !model.pauseRoot && model.page==OVERLAY_PAGE_CONTROLS && model.selected==5);
    OverlayModelDo(&model,OVERLAY_RIGHT,55);
    CHECK(model.page==OVERLAY_PAGE_CONTROLS);
    OverlayModelDo(&model,OVERLAY_ACTIVATE,55);
    CHECK(model.page==OVERLAY_PAGE_BINDINGS);
    OverlayModelDo(&model,OVERLAY_CLOSE,55);
    CHECK(model.page==OVERLAY_PAGE_CONTROLS && model.selected==5 && !model.categoryFocus);
    model.showRecords=1;
    ConsoleSettingsPointer(&model,90,550,1,56);CHECK(model.showRecords);
    ConsoleSettingsPointer(&model,90,669,1,57);CHECK(!model.showRecords && model.open);
    model.packDownloader=1;model.packCanCancel=1;ConsoleSettingsPointer(&model,500,505,1,60);CHECK(!model.packAction);
    ConsoleSettingsPointer(&model,640,463,1,61);CHECK(model.packAction==4);
    return 0;
}
static int TestSegmentedSelectors(void){
    ConsoleRect box={100,100,300,84};
    ConsoleSegments gears={box,(const char *const[]){"AT","MT"},2,CONSOLE_SEGMENTS_STACKED};
    CHECK(ConsoleSegmentsHit(gears,175,150)==0 && ConsoleSegmentsHit(gears,325,150)==1);
    CHECK(ConsoleSegmentsHit(gears,250,150)==-1 && ConsoleSegmentsHit(gears,175,110)==-1);
    for(int style=CONSOLE_TIRE_SETUP;style<=CONSOLE_TIRE_ONLINE;style++){
        ConsoleRect rail=ConsoleTireRail(box,style);
        CHECK(ConsoleSliderIndex(rail,rail.x-30,5)==0);
        CHECK(ConsoleSliderIndex(rail,rail.x+rail.w+30,5)==4);
        for(int i=0;i<5;i++)CHECK(ConsoleSliderIndex(rail,rail.x+rail.w*i/4,5)==i);
    }
    OverlayModel model;PortSessionOptions session;PortSessionOptionsRead(&session);
    OverlayModelOpen(&model,&s_active,&session);model.page=OVERLAY_PAGE_GAMEPLAY;
    int count;const OverlaySetting *settings=OverlayPageSettings(model.page,&count);
    CHECK(count>0&&settings[0].count==2);
    ConsoleRect row={334,230,892,48};float left=row.x+row.w*.52f-12,width=row.w*.48f+4;
    CHECK(ConsoleChoiceHit(row,2,left+width*.25f,251)==0);
    CHECK(ConsoleChoiceHit(row,2,left+width*.75f,251)==1);
    CHECK(ConsoleChoiceHit(row,2,row.x+20,251)==-1);
    ConsoleSettingsPointer(&model,1200,251,1,0);CHECK(settings[0].get(&model.values)==1);
    ConsoleSettingsPointer(&model,1200,251,1,0);CHECK(settings[0].get(&model.values)==1);
    ConsoleSettingsPointer(&model,row.x+20,251,1,0);CHECK(settings[0].get(&model.values)==1);
    ConsoleSettingsPointer(&model,1145,251,1,0);CHECK(settings[0].get(&model.values)==0);
    model.page=OVERLAY_PAGE_GRAPHICS;settings=OverlayPageSettings(model.page,&count);CHECK(settings[4].count==3);
    row.y=278;ConsoleSettingsPointer(&model,1200,496,1,0);CHECK(settings[4].get(&model.values)==2);
    ConsoleSettingsPointer(&model,1200,496,1,0);CHECK(settings[4].get(&model.values)==2);
    OverlayModelDo(&model,OVERLAY_LEFT,0);CHECK(settings[4].get(&model.values)==1);
    ConsoleSettingsPointer(&model,1190,318,1,0);
    CHECK(model.values.config.modernInternalScale==8.0f);
    ConsoleSettingsPointer(&model,1190,377,1,0);
    CHECK(model.values.config.modernFps==144);
    OverlayModelDo(&model,OVERLAY_LEFT,0);CHECK(model.values.config.modernFps==120);
    CHECK(ConsoleSelectorDirection(row,left+4,299)==-1);
    CHECK(ConsoleSelectorDirection(row,left+width-4,299)==1);
    CHECK(!ConsoleSelectorDirection(row,left+width*.5f,299));
    OnlineRow online={.action=OA_GEARBOX};snprintf(online.value,sizeof(online.value),"Manual");
    const char *const *names;int value;CHECK(ConsoleOnlineChoices(&online,&names,&value)==2&&value==1);
    CHECK(!ConsoleOnlineAdjustable(OA_JOIN)&&!ConsoleOnlineAdjustable(OA_PLAYERS));
    CHECK(ConsoleOnlineAdjustable(OA_COURSE));return 0;
}

static int TestAwardEligibility(void){
    OverlaySurface surface={0};ConsoleCanvas c;CHECK(ConsoleBegin(&c,&surface));
    size_t bytes=(size_t)surface.w*surface.h*4;
    unsigned char *empty=malloc(bytes);CHECK(empty);memcpy(empty,surface.pixels,bytes);
    const int absent[]={-1,0,4,255};
    for(unsigned i=0;i<sizeof(absent)/sizeof(absent[0]);i++)ConsoleAward(&c,(ConsoleRect){100,100,160,100},absent[i],1);
    CHECK(!memcmp(empty,surface.pixels,bytes));
    ConsoleAward(&c,(ConsoleRect){100,100,160,100},1,0);CHECK(!memcmp(empty,surface.pixels,bytes));
    ConsoleAward(&c,(ConsoleRect){100,100,160,100},1,1);CHECK(memcmp(empty,surface.pixels,bytes));
    free(empty);OverlaySurfaceRelease(&surface);return 0;
}
static int TestBlueprintRaster(void) {
    OverlaySurface surface={0};ConsoleCanvas canvas;
    for(int density=1;density<=3;density++){
        surface.rasterDensity=density;CHECK(ConsoleBegin(&canvas,&surface));
        size_t bytes=(size_t)surface.w*surface.h*4;unsigned char *baseline=malloc(bytes);CHECK(baseline);memcpy(baseline,surface.pixels,bytes);
        ConsoleArtwork(&canvas,(ConsoleRect){710,130,320,480},0,.13f);
        ConsoleArtwork(&canvas,(ConsoleRect){54,174,280,140},1,1);
        int changed=0;for(int y=0;y<surface.h;y++)for(int x=0;x<surface.w;x++){
            size_t offset=((size_t)y*surface.w+x)*4;int diff=memcmp(surface.pixels+offset,baseline+offset,4)!=0;
            if(x<54*density||x>=1030*density||y<130*density||y>=610*density)CHECK(!diff);changed+=diff;
        }
        CHECK(changed>1000);memcpy(baseline,surface.pixels,bytes);
        ConsoleArtwork(&canvas,(ConsoleRect){54,174,280,140},1,0);
        ConsoleArtwork(&canvas,(ConsoleRect){54,174,280,140},13,1);
        CHECK(!memcmp(baseline,surface.pixels,bytes));free(baseline);
    }
    OverlaySurfaceRelease(&surface);return 0;
}
static int TestOwnHud(SDL_GPUDevice *device,SDL_GPUTexture *target,SDL_GPUTransferBuffer *transfer){
    RageCapturePacket p={.size=3,.words={0x62808080u,0,320u|(240u<<16)}};
    CHECK(CapturePacketKeepForOwnHud(&p));p.words[2]=8u|(16u<<16);CHECK(!CapturePacketKeepForOwnHud(&p));p.flags=RAGE_CAPTURE_PACKET_INSTRUMENT;CHECK(CapturePacketKeepForOwnHud(&p));
    CHECK(PrepareRaceArt(device,SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM));SDL_GPUTexture *saved=s_raceArtTexture;
    CHECK(PrepareRaceArt(device,SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM)&&saved==s_raceArtTexture);
    SDL_GPUCommandBuffer *cmd=SDL_AcquireGPUCommandBuffer(device);CHECK(cmd);
    SDL_GPUColorTargetInfo color={0};color.texture=target;color.load_op=SDL_GPU_LOADOP_CLEAR;color.store_op=SDL_GPU_STOREOP_STORE;color.clear_color=(SDL_FColor){.2f,.3f,.4f,1};
    SDL_GPURenderPass *pass=SDL_BeginGPURenderPass(cmd,&color,1,NULL);CHECK(pass);
    HudRaceState hud={.visible=1,.edgeAnchors=1,.position=1,.entrants=12,.lap=2,.laps=3,.recordTime=60123,.showTimes=1,.showLimit=1,.timeRemaining=584};hud.lapTimes[0]=60123;hud.lapTimes[1]=9876;
    DrawRaceArt(cmd,pass,TARGET_W,TARGET_H,&hud);SDL_EndGPURenderPass(pass);
    SDL_GPUCopyPass *copy=SDL_BeginGPUCopyPass(cmd);SDL_GPUTextureRegion region={0};region.texture=target;region.w=TARGET_W;region.h=TARGET_H;region.d=1;
    SDL_GPUTextureTransferInfo dest={0};dest.transfer_buffer=transfer;SDL_DownloadFromGPUTexture(copy,&region,&dest);SDL_EndGPUCopyPass(copy);
    SDL_GPUFence *fence=SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);CHECK(fence&&SDL_WaitForGPUFences(device,true,&fence,1));SDL_ReleaseGPUFence(device,fence);
    const unsigned char *pixels=SDL_MapGPUTransferBuffer(device,transfer,false);CHECK(pixels);
    const unsigned char *center=pixels+((size_t)400*TARGET_W+640)*4,*instrument=pixels+((size_t)650*TARGET_W+1100)*4;
    CHECK(center[0]==51&&center[2]==102&&instrument[0]==51&&instrument[2]==102);
    int red=0,gold=0,white=0;for(int y=0;y<TARGET_H;y++)for(int x=0;x<TARGET_W;x++){const unsigned char *p=pixels+((size_t)y*TARGET_W+x)*4;red+=p[0]>150&&p[1]<60&&p[2]<60;gold+=p[0]>190&&p[1]>130&&p[1]<240&&p[2]<120;white+=p[0]>215&&p[1]>215&&p[2]>215;}
    CHECK(red>500&&gold>500&&white>500);
    if(getenv("RAGE_TEST_OWN_HUD_DUMP")){OverlaySurface surface={.pixels=(unsigned char *)pixels,.w=TARGET_W,.h=TARGET_H+1};CHECK(OverlaySurfaceDump(&surface,getenv("RAGE_TEST_OWN_HUD_DUMP")));}
    SDL_UnmapGPUTransferBuffer(device,transfer);return 0;
}
static int TestNativeMenuMatte(SDL_GPUDevice *device,SDL_GPUTexture *target,SDL_GPUTransferBuffer *transfer){
    OverlaySurface surface={0};ConsoleCanvas c;OverlayLayout layout;
    CHECK(ConsoleBegin(&c,&surface));CHECK(UploadTo(device,&s_titleTexture,&s_titleW,&s_titleH,&surface));
    OverlaySurfaceRelease(&surface);ConsoleSettingsLayout(TARGET_W,TARGET_H,&layout);
    SDL_GPUCommandBuffer *command=SDL_AcquireGPUCommandBuffer(device);CHECK(command);
    SDL_GPUColorTargetInfo color={0};color.texture=target;color.clear_color=(SDL_FColor){0,1,0,1};color.load_op=SDL_GPU_LOADOP_CLEAR;color.store_op=SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass *pass=SDL_BeginGPURenderPass(command,&color,1,NULL);CHECK(pass);
    DrawNativeMenuMatte(command,pass,TARGET_W,TARGET_H,&layout);SDL_EndGPURenderPass(pass);
    SDL_GPUCopyPass *copy=SDL_BeginGPUCopyPass(command);CHECK(copy);
    SDL_GPUTextureRegion region={0};region.texture=target;region.w=TARGET_W;region.h=TARGET_H;region.d=1;
    SDL_GPUTextureTransferInfo destination={0};destination.transfer_buffer=transfer;
    SDL_DownloadFromGPUTexture(copy,&region,&destination);SDL_EndGPUCopyPass(copy);
    SDL_GPUFence *fence=SDL_SubmitGPUCommandBufferAndAcquireFence(command);CHECK(fence);
    CHECK(SDL_WaitForGPUFences(device,true,&fence,1));SDL_ReleaseGPUFence(device,fence);
    const unsigned char *pixels=SDL_MapGPUTransferBuffer(device,transfer,false);CHECK(pixels);
    for(int y=0;y<TARGET_H;y++)for(int x=0;x<TARGET_W;x++){
        const unsigned char *p=pixels+((size_t)y*TARGET_W+x)*4;
        int inside=x>=layout.x&&x<layout.x+layout.w&&y>=layout.y&&y<layout.y+layout.h;
        CHECK(p[0]==0&&p[2]==0&&p[1]==(inside?255:0));
    }
    SDL_UnmapGPUTransferBuffer(device,transfer);return 0;
}
static int TestBlueprintGpu(SDL_GPUDevice *device,SDL_GPUTexture *target,SDL_GPUTransferBuffer *transfer){
    OverlaySurface surface={0};OverlayLayout layout;
    ConsoleCanvas canvas;CHECK(ConsoleBegin(&canvas,&surface));
    ConsoleArtwork(&canvas,(ConsoleRect){710,130,320,480},0,.20f);
    ConsoleArtwork(&canvas,(ConsoleRect){54,174,280,140},1,1);
    CHECK(UploadTo(device,&s_titleTexture,&s_titleW,&s_titleH,&surface));
    OverlaySurfaceRelease(&surface);ConsoleSettingsLayout(TARGET_W,TARGET_H,&layout);
    unsigned checksum[2]={0};s_testBackdrop=1;
    for(int frame=0;frame<2;frame++){
        s_testReveal=(float)frame;
        SDL_GPUCommandBuffer *command=SDL_AcquireGPUCommandBuffer(device);CHECK(command);
        SDL_GPUColorTargetInfo color={0};color.texture=target;color.clear_color=(SDL_FColor){0,0,0,1};color.load_op=SDL_GPU_LOADOP_CLEAR;color.store_op=SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass *pass=SDL_BeginGPURenderPass(command,&color,1,NULL);CHECK(pass);
        SDL_GPUViewport viewport={(float)layout.x,(float)layout.y,(float)layout.w,(float)layout.h,0,1};
        SDL_SetGPUViewport(pass,&viewport);SDL_BindGPUGraphicsPipeline(pass,s_pipeline);
        DrawTitleRegion(command,pass,s_titleTexture,s_titleH,0,0,1280,720,frame?0:44,frame?1:.25f);SDL_EndGPURenderPass(pass);
        SDL_GPUCopyPass *copy=SDL_BeginGPUCopyPass(command);CHECK(copy);
        SDL_GPUTextureRegion region={0};region.texture=target;region.w=TARGET_W;region.h=TARGET_H;region.d=1;
        SDL_GPUTextureTransferInfo destination={0};destination.transfer_buffer=transfer;
        SDL_DownloadFromGPUTexture(copy,&region,&destination);SDL_EndGPUCopyPass(copy);
        SDL_GPUFence *fence=SDL_SubmitGPUCommandBufferAndAcquireFence(command);CHECK(fence);
        CHECK(SDL_WaitForGPUFences(device,true,&fence,1));SDL_ReleaseGPUFence(device,fence);
        const unsigned char *pixels=SDL_MapGPUTransferBuffer(device,transfer,false);CHECK(pixels);
        int visible=0;
        for(int y=0;y<TARGET_H;y++)for(int x=0;x<TARGET_W;x++){
            const unsigned char *p=pixels+((size_t)y*TARGET_W+x)*4;
            visible+=p[0]>0;checksum[frame]=checksum[frame]*33u+p[0];
        }
        CHECK(visible>100);SDL_UnmapGPUTransferBuffer(device,transfer);
    }
    CHECK(checksum[0]!=checksum[1]);s_testBackdrop=0;return 0;
}

static int TestLobbyTransition(SDL_GPUDevice *device,SDL_GPUTexture *target,SDL_GPUTransferBuffer *transfer){
    s_model.open=0;
    onlineView=(OnlineView){.active=1,.panel=1,.screen=OS_ROOMS};
    ConsolePaintOnline(&s_surface,&onlineView);CHECK(UploadSurface(device));
    onlineView.screen=OS_ROOM;
    snprintf(onlineView.title,sizeof(onlineView.title),"Mythical Coast");
    snprintf(onlineView.subtitle,sizeof(onlineView.subtitle),"Race lobby");
    ConsolePaintOnline(&s_surface,&onlineView);CHECK(UploadSurface(device));
    CHECK(s_previousLobby && s_panelMotion.duration==240);
    uint64_t start=s_panelMotion.start;
    onlineView.participants[0]=(OnlineParticipant){.name="Driver",.car="Pegase",.local=1,.online=1};
    onlineView.participantCount=1;
    onlineView.chatCount=1;
    onlineView.messages[0]=(OnlineChatMessage){"Driver","Ready to race."};
    onlineView.selected=1;
    ConsolePaintOnline(&s_surface,&onlineView);
    CHECK(UploadSurface(device));CHECK(start==s_panelMotion.start);
    const int times[]={0,30,90,240};
    unsigned firstHeader=0,firstBody=0;
    for(size_t i=0;i<4;i++){
        MenuMotionFrame motion=MenuMotionRead(&s_panelMotion,start+times[i],0);
        SDL_GPUCommandBuffer *cmd=SDL_AcquireGPUCommandBuffer(device);CHECK(cmd);
        SDL_GPUColorTargetInfo color={.texture=target,.load_op=SDL_GPU_LOADOP_CLEAR,.store_op=SDL_GPU_STOREOP_STORE};
        SDL_GPURenderPass *pass=SDL_BeginGPURenderPass(cmd,&color,1,NULL);CHECK(pass);
        DrawPanelFrame(cmd,pass,motion);SDL_EndGPURenderPass(pass);
        SDL_GPUCopyPass *copy=SDL_BeginGPUCopyPass(cmd);CHECK(copy);
        SDL_GPUTextureRegion region={.texture=target,.w=TARGET_W,.h=TARGET_H,.d=1};
        SDL_GPUTextureTransferInfo dst={.transfer_buffer=transfer};SDL_DownloadFromGPUTexture(copy,&region,&dst);
        SDL_EndGPUCopyPass(copy);SDL_GPUFence *fence=SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);CHECK(fence);
        CHECK(SDL_WaitForGPUFences(device,true,&fence,1));SDL_ReleaseGPUFence(device,fence);
        unsigned char *pixels=SDL_MapGPUTransferBuffer(device,transfer,false);CHECK(pixels);
        unsigned header=0,body=0;
        for(int y=40;y<300;y+=3)for(int x=54;x<1100;x+=3){
            unsigned pixel=pixels[((size_t)(s_layout.y+y)*TARGET_W+x)*4];
            if(y<95)header=header*33+pixel;
            if(y>160)body=body*33+pixel;
        }
        if(i==0){firstHeader=header;firstBody=body;}
        else{CHECK(header==firstHeader);CHECK(body!=firstBody);}
        const char *prefix=getenv("RAGE_TEST_LOBBY_FRAMES");
        if(prefix){
            char path[512];snprintf(path,sizeof(path),"%s-%d.ppm",prefix,times[i]);
            OverlaySurface frame={.pixels=pixels+(size_t)s_layout.y*TARGET_W*4,.w=TARGET_W,.h=721};
            CHECK(OverlaySurfaceDump(&frame,path));
        }
        SDL_UnmapGPUTransferBuffer(device,transfer);
    }
    onlineView.screen=OS_ROOMS;CHECK(UploadSurface(device));CHECK(s_panelMotion.duration==190 && s_panelMotion.direction==-1);
    return 0;
}

static int TestPauseGpu(SDL_GPUDevice *device,SDL_GPUTexture *target,SDL_GPUTransferBuffer *transfer){
    s_model.open=s_model.pauseRoot=s_model.raceContext=1;
    s_model.pauseConfirm=s_model.pauseChoice=0;
    ConsolePaintSettings(&s_surface,&s_model);
    CHECK(UploadSurface(device));
    uint64_t opened=s_panelMotion.start;
    unsigned pauseKey=s_panelMotion.key;
    OverlayModelDo(&s_model,OVERLAY_DOWN,NowMs());
    OverlayModelDo(&s_model,OVERLAY_DOWN,NowMs());
    CHECK(s_model.pauseChoice==PAUSE_OPTIONS);
    ConsolePaintSettings(&s_surface,&s_model);CHECK(UploadSurface(device));
    CHECK(s_panelMotion.start==opened && s_panelMotion.key==pauseKey);
    OverlayModelDo(&s_model,OVERLAY_ACTIVATE,NowMs());
    CHECK(!s_model.pauseRoot && s_model.categoryFocus);
    ConsolePaintSettings(&s_surface,&s_model);CHECK(UploadSurface(device));
    CHECK(s_panelMotion.start==opened && s_panelMotion.key==pauseKey);
    int page=s_model.page;
    OverlayModelDo(&s_model,OVERLAY_DOWN,NowMs());
    CHECK(s_model.page!=page);
    ConsolePaintSettings(&s_surface,&s_model);CHECK(UploadSurface(device));
    CHECK(s_panelMotion.start==opened && !MenuMotionRead(&s_panelMotion,opened+160,0).active);
    OverlayModelDo(&s_model,OVERLAY_CLOSE,NowMs());
    CHECK(s_model.pauseRoot);
    ConsolePaintSettings(&s_surface,&s_model);CHECK(UploadSurface(device));
    CHECK(s_panelMotion.start==opened);
    const int elapsed[]={0,16,48,96,160,16,48,96,160,160,160,160};
    for(size_t i=0;i<sizeof(elapsed)/sizeof(elapsed[0]);i++){
        if(i>=10){
            s_model.open=0;
            onlineView=(OnlineView){.active=1,.panel=1,.racing=1,.screen=i==10?OS_RACE:OS_CONFIRM_LEAVE,.count=i==10?6:8,.selected=i==10?0:6};
            const char *rows[]={"Resume","Arcade lobby","Options","Players / ping","Chat","Leave Online Arcade"};
            for(int j=0;j<6;j++)SDL_strlcpy(onlineView.rows[j].label,rows[j],sizeof(onlineView.rows[j].label));
            if(i==11){
                for(int j=0;j<6;j++)CHECK(ConsoleOnlineRow(&onlineView,j).w==0);
                CHECK(ConsoleContains(ConsoleOnlineRow(&onlineView,6),470,410));
                CHECK(ConsoleContains(ConsoleOnlineRow(&onlineView,7),690,410));
                CHECK(!ConsoleContains(ConsoleOnlineRow(&onlineView,6),470,430));
                CHECK(!ConsoleContains(ConsoleOnlineRow(&onlineView,7),640,410));
            }
            ConsolePaintOnline(&s_surface,&onlineView);CHECK(UploadSurface(device));
        }
        if(i==9){
            s_model.pauseConfirm=PAUSE_ACTION_RESTART;
            ConsolePaintSettings(&s_surface,&s_model);CHECK(UploadSurface(device));
        }
        s_pauseClosing=i>=5 && i<=8;
        MenuMotion motion={.start=0,.duration=160,.direction=s_pauseClosing?-1:1,.travel=12};
        MenuMotionFrame frame=MenuMotionRead(&motion,elapsed[i],0);
        SDL_GPUCommandBuffer *cmd=SDL_AcquireGPUCommandBuffer(device);CHECK(cmd);
        SDL_GPUColorTargetInfo color={.texture=target,.load_op=SDL_GPU_LOADOP_CLEAR,.store_op=SDL_GPU_STOREOP_STORE};
        SDL_GPURenderPass *pass=SDL_BeginGPURenderPass(cmd,&color,1,NULL);CHECK(pass);
        DrawPanelFrame(cmd,pass,frame);
        SDL_EndGPURenderPass(pass);
        SDL_GPUCopyPass *copy=SDL_BeginGPUCopyPass(cmd);CHECK(copy);
        SDL_GPUTextureRegion region={.texture=target,.w=TARGET_W,.h=TARGET_H,.d=1};
        SDL_GPUTextureTransferInfo dst={.transfer_buffer=transfer};
        SDL_DownloadFromGPUTexture(copy,&region,&dst);SDL_EndGPUCopyPass(copy);
        SDL_GPUFence *fence=SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);CHECK(fence);
        CHECK(SDL_WaitForGPUFences(device,true,&fence,1));SDL_ReleaseGPUFence(device,fence);
        const unsigned char *pixels=SDL_MapGPUTransferBuffer(device,transfer,false);CHECK(pixels);
        float alpha=s_pauseClosing?frame.outgoingAlpha:frame.incomingAlpha;
        CHECK(abs((int)pixels[3]-(int)((i==9||i==11?157:72)*alpha+.5f))<=1);
        int x=s_layout.x+60,y=s_layout.y+158;
        if(i==10 || i==11)CHECK(pixels[((size_t)(s_layout.y+540)*TARGET_W+s_layout.x+80)*4+3]>240);
        if(i==9 || i==11)CHECK(pixels[((size_t)(s_layout.y+260)*TARGET_W+s_layout.x+420)*4+3]==255);
        if(i==4)CHECK(pixels[((size_t)y*TARGET_W+x)*4+3]>240);
        if(i==0 || i==8)CHECK(!pixels[((size_t)y*TARGET_W+x)*4+3]);
        const char *prefix=getenv("RAGE_TEST_PAUSE_FRAMES");
        if(prefix){
            char path[512];snprintf(path,sizeof(path),"%s-%zu.rgba",prefix,i);
            FILE *f=fopen(path,"wb");CHECK(f);
            CHECK(fwrite(pixels,4,TARGET_W*TARGET_H,f)==TARGET_W*TARGET_H);CHECK(fclose(f)==0);
        }
        SDL_UnmapGPUTransferBuffer(device,transfer);
    }
    s_pauseClosing=s_pauseShown=0;
    return 0;
}

static int TestCompactPause(void) {
    OverlayModel model;
    OverlaySurface surface = {0};
    PortSessionOptions session;
    PortSessionOptionsRead(&session);
    OverlayModelOpen(&model, &s_active, &session);
    model.raceContext = model.pauseRoot = 1;
    ConsolePaintSettings(&surface, &model);
    CHECK(ConsoleFitLine("Łódź Grand Prix",19,ConsoleTextWidth("Łódź G",19,0))==strlen("Łódź"));
    CHECK(ConsoleFitLine("ŹŹŹ",19,1)==strlen("Ź"));
    CHECK(surface.pixels[((size_t)360*surface.w+1000)*4+3] == 72);
    CHECK(surface.pixels[((size_t)160*surface.w+70)*4+3] >= 240);
    if (getenv("RAGE_TEST_PAUSE_DUMP"))
        CHECK(OverlaySurfaceDump(&surface, getenv("RAGE_TEST_PAUSE_DUMP")));
    ConsoleSettingsPointer(&model, 1000, 360, 1, 0);
    CHECK(model.open && model.pauseRoot && model.pauseChoice == 0);
    ConsoleSettingsPointer(&model, 150, 365, 1, 0);
    CHECK(model.open && model.categoryFocus && !model.pauseRoot);
    OverlayModelDo(&model, OVERLAY_ACTIVATE, 0);
    CHECK(!model.categoryFocus);
    OverlayModelDo(&model, OVERLAY_CLOSE, 0);
    CHECK(model.open && model.categoryFocus && !model.pauseRoot);
    ConsoleSettingsPointer(&model,460,270,0,0);
    OverlayModelDo(&model, OVERLAY_CLOSE, 0);
    CHECK(model.open && model.pauseRoot);
    ConsoleSettingsPointer(&model, 150, 310, 1, 0);
    CHECK(model.pauseConfirm == 1);
    model.dirty=0;
    ConsoleSettingsPointer(&model,690,410,2,0);
    ConsoleSettingsPointer(&model,690,410,-1,0);
    CHECK(model.pauseChoice==0 && !model.dirty);
    ConsoleSettingsPointer(&model,690,410,0,0);
    CHECK(model.pauseChoice==1 && model.dirty);
    model.dirty=0;
    ConsoleSettingsPointer(&model,691,410,0,0);
    CHECK(model.pauseChoice==1 && !model.dirty);
    ConsoleSettingsPointer(&model, 470, 410, 1, 0);
    CHECK(model.open && model.pauseRoot && !model.pauseConfirm);
    CHECK(model.pauseChoice == PAUSE_RESTART && !model.raceAction);
    OverlayModelDo(&model, OVERLAY_ACTIVATE, 0);
    CHECK(model.pauseConfirm == PAUSE_ACTION_RESTART);
    OverlayModelDo(&model, OVERLAY_CLOSE, 0);
    CHECK(model.open && model.pauseRoot && !model.pauseConfirm);
    CHECK(model.pauseChoice == PAUSE_RESTART && !model.raceAction);
    ConsoleSettingsPointer(&model, 150, 255, 1, 0);
    CHECK(!model.open);
    OverlaySurfaceRelease(&surface);
    return 0;
}

#include "ui_gallery_capture.h"

int main(void) {
    char pastedName[]="RA\bC\tER\r\nNEXT";
    SingleLineName(pastedName);
    CHECK(strcmp(pastedName,"RACER")==0);
    SDL_GPUDevice *device;
    SDL_GPUTexture *target;
    SDL_GPUTextureCreateInfo textureInfo;
    SDL_GPUColorTargetInfo color;
    SDL_GPUTransferBufferCreateInfo transferInfo;
    SDL_GPUTransferBuffer *transfer;
    SDL_GPUCommandBuffer *command;
    SDL_GPURenderPass *pass;
    SDL_GPUCopyPass *copy;
    SDL_GPUTextureRegion region;
    SDL_GPUTextureTransferInfo destination;
    SDL_GPUFence *fence;
    const uint8_t *pixels;
    uint8_t corner[4], inside[4];
    int panelPixels = 0, rowHighlight = 0, x, y;

    if (TestCourseRecords() || CapturePanelGallery() || TestPanelControls() || TestNativeSettingsPointer() || TestCompactPause() || TestAwardEligibility() || TestBlueprintRaster() || TestSegmentedSelectors() || TestInputAndSwatches()) return 1;
    if (!SDL_Init(SDL_INIT_VIDEO)) return 77;
    device = SDL_CreateGPUDevice(
        SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_MSL, false, NULL);
    if (device == NULL) { SDL_Quit(); return 77; }

    {
        PortSessionOptions session;

        PortSessionOptionsRead(&session);

        s_active.modernBrightness = 1.0f;
        OverlayModelOpen(&s_model, &s_active, &session);
    }
    s_windowW = TARGET_W;
    s_windowH = TARGET_H;
    ConsoleSettingsLayout(TARGET_W,TARGET_H,&s_layout);
    CHECK(s_layout.h <= TARGET_H && s_layout.w <= TARGET_W);
    CHECK(OverlayFontReady());
    CHECK(OverlaySurfaceResize(&s_surface, s_layout.w, s_layout.h));
    ConsolePaintSettings(&s_surface, &s_model);
    if (getenv("RAGE_TEST_OVERLAY_DUMP")) {
        CHECK(OverlaySurfaceDump(&s_surface, getenv("RAGE_TEST_OVERLAY_DUMP")));
    }
    CHECK(EnsurePipeline(device, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM));
    CHECK(UploadSurface(device));
    CHECK(s_panelMotion.duration==160);
    s_panelMotion.duration=0; /* Inspect the settled panel below; motion is tested separately. */

    SDL_zero(textureInfo);
    textureInfo.type = SDL_GPU_TEXTURETYPE_2D;
    textureInfo.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    textureInfo.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    textureInfo.width = TARGET_W;
    textureInfo.height = TARGET_H;
    textureInfo.layer_count_or_depth = 1;
    textureInfo.num_levels = 1;
    target = SDL_CreateGPUTexture(device, &textureInfo);
    CHECK(target);
    SDL_zero(transferInfo);
    transferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    transferInfo.size = TARGET_W * TARGET_H * 4;
    transfer = SDL_CreateGPUTransferBuffer(device, &transferInfo);
    CHECK(transfer);

    command = SDL_AcquireGPUCommandBuffer(device);
    CHECK(command);
    SDL_zero(color);
    color.texture = target;
    color.clear_color = (SDL_FColor){0.5f, 0.5f, 0.5f, 1.0f};
    color.load_op = SDL_GPU_LOADOP_CLEAR;
    color.store_op = SDL_GPU_STOREOP_STORE;
    pass = SDL_BeginGPURenderPass(command, &color, 1, NULL);
    CHECK(pass);
    DrawPanel(command, pass);
    SDL_EndGPURenderPass(pass);
    copy = SDL_BeginGPUCopyPass(command);
    SDL_zero(region);
    region.texture = target;
    region.w = TARGET_W;
    region.h = TARGET_H;
    region.d = 1;
    SDL_zero(destination);
    destination.transfer_buffer = transfer;
    SDL_DownloadFromGPUTexture(copy, &region, &destination);
    SDL_EndGPUCopyPass(copy);
    fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command);
    CHECK(fence);
    CHECK(SDL_WaitForGPUFences(device, true, &fence, 1));
    SDL_ReleaseGPUFence(device, fence);
    pixels = (const uint8_t *)SDL_MapGPUTransferBuffer(device, transfer, false);
    CHECK(pixels);

    /* The clear is mid-grey; the backdrop must darken it everywhere, even
     * outside the panel. */
    memcpy(corner, pixels, 4);
    CHECK(corner[0] < 0x70 && corner[0] > 0x20);
    CHECK(corner[0] == corner[1] && corner[1] == corner[2]);

    /* Inside the panel the dark panel colour replaces the grey, which the
     * backdrop alone could not produce, and only within the panel rectangle. */
    memcpy(inside, pixels + ((size_t)(s_layout.y + 6) * TARGET_W +
                             (size_t)(s_layout.x + s_layout.w / 2)) * 4u, 4);
    CHECK(inside[2] >= inside[1]);
    CHECK(inside[2] > inside[0] + 5); /* studio backdrop has a cool tint */
    for (y = 0; y < TARGET_H; y++) {
        for (x = 0; x < TARGET_W; x++) {
            const uint8_t *p = pixels + ((size_t)y * TARGET_W + (size_t)x) * 4u;
            int within = x >= s_layout.x && x < s_layout.x + s_layout.w &&
                         y >= s_layout.y && y < s_layout.y + s_layout.h;

            if (!within) {
                CHECK(!Differs(p, corner));
            } else if (Differs(p, corner)) {
                panelPixels++;
            }
            /* The selected row carries the accent bar and arrows in blue. */
            if (within && p[0] > 200 && p[1] > 200 && p[2] > 150) rowHighlight++;
        }
    }
    CHECK(panelPixels > s_layout.w * s_layout.h / 2);
    CHECK(rowHighlight > 100);

    /* The panel keeps its margins: the middle of the top edge is outside. */
    CHECK(s_layout.x == 0 && s_layout.y > 0);

    SDL_UnmapGPUTransferBuffer(device, transfer);
    /* Options is fully visible here. Neither pointer nor pad navigation
     * should expose the title screen under the panel on the first frame. */
    ConsoleSettingsPointer(&s_model,90,205+3*51,1,NowMs());
    CHECK(s_model.page==OVERLAY_PAGE_AUDIO);
    ConsolePaintSettings(&s_surface,&s_model);CHECK(UploadSurface(device));
    CHECK(PanelMotion().incomingAlpha==1.0f);
    OverlayModelDo(&s_model,OVERLAY_UP,NowMs());
    CHECK(s_model.page!=OVERLAY_PAGE_AUDIO);
    ConsolePaintSettings(&s_surface,&s_model);CHECK(UploadSurface(device));
    CHECK(PanelMotion().incomingAlpha==1.0f);
    if(TestBlueprintGpu(device,target,transfer))return 1;
    s_titleMotion=(MenuMotion){.start=NowMs(),.duration=260,.direction=1,.travel=32};
    s_drawer=(ConsoleRect){886,188,320,376};s_drawerTransition=1;
    float fixed=70,header=935,button=935;
    NativePointerMotion(&fixed,300);NativePointerMotion(&header,130);NativePointerMotion(&button,300);
    CHECK(fixed==70 && header==935 && button<935 && button>=903);
    s_drawerTransition=-1;
    button=935;NativePointerMotion(&button,300);CHECK(button==935);
    s_drawerTransition=0;s_titleMotion=(MenuMotion){0};
    if(TestOwnHud(device,target,transfer))return 1;
    if(TestNativeMenuMatte(device,target,transfer))return 1;
    if(TestPauseGpu(device,target,transfer))return 1;
    if(TestLobbyTransition(device,target,transfer))return 1;
    SDL_ReleaseGPUTransferBuffer(device, transfer);
    SDL_ReleaseGPUTexture(device, target);
    PortGraphicsOverlayReleaseGpu();
    SDL_DestroyGPUDevice(device);
    SDL_Quit();
    puts("graphics overlay draws a dimmed backdrop and a centred panel");
    return 0;
}

int PortMenuConsoleActive(void){return menuActive;}
int PortMenuConsoleFocus(float r[4]){(void)r;return 0;}
int PortMenuConsoleBackdrop(float *reveal,unsigned char pattern[6]){*reveal=s_testReveal;memset(pattern,0x81,6);return s_testBackdrop;}
void PortMenuConsoleSetPreviewReady(int ready){(void)ready;}
void PortMenuConsolePointer(float x,float y,int click){(void)x;(void)y;(void)click;}
void PortMenuConsoleBack(void){}
void PortMenuConsoleCycleSection(int direction){sectionSteps+=direction;}
int PortMenuConsolePaint(OverlaySurface *surface){(void)surface;return 0;}
unsigned PortMenuConsoleRevision(void){return 0;}
int PortConsoleAuxNameActive(void){return 0;}
void PortConsoleAuxText(const char *text){(void)text;}
int PortRaceHudRead(HudRaceState *out){(void)out;return 0;}
int PortConsoleAuxActive(void){return 0;}
int PortConsoleResultPlace(void){return 0;}
int PortConsoleAuxPaint(OverlaySurface *surface){(void)surface;return 0;}
void PortConsoleAuxPointer(float x,float y,int click){(void)x;(void)y;(void)click;}
void PortConsoleAuxBack(void){}
const unsigned char *PortMenuLogo(int *w,int *h){*w=*h=0;return NULL;}
void MainMenuSetLogo(const unsigned char *rgba,int w,int h){(void)rgba;(void)w;(void)h;}

void PortMenuConsoleReadRecords(OverlayCourseRecords *out){memset(out,0,sizeof(*out));}
int PortMenuConsoleTrophies(int place[11],int clears[11]){memset(place,0,11*sizeof(int));memset(clears,0,11*sizeof(int));return 5;}
void PortMenuConsoleRandomRace(void){}

int PortMenuConsoleRaceContext(void){return raceActive;}
void PortMenuConsoleRaceAction(int action){(void)action;}

int PortMenuConsoleNameActive(void){return 0;}
void PortMenuConsoleText(const char *text){(void)text;}

unsigned PortConsoleAuxRevision(void){return 0;}
