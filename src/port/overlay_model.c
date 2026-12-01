#include "overlay_model.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

/* ---- settings ---- */

/* A getter and setter pair over one value. */
#define ACCESSORS(Name, read, write)                                  \
    static int Get##Name(const OverlayValues *v) { return (read); }   \
    static void Set##Name(OverlayValues *v, int i) { write; }

static int NearestIndex(const float *values, int count, float value) {
    int best = 0;
    int i;

    for (i = 1; i < count; i++) {
        if (fabsf(values[i] - value) < fabsf(values[best] - value)) best = i;
    }
    return best;
}

static int ClampIndex(int index, int count) {
    if (index < 0) return 0;
    if (index >= count) return count - 1;
    return index;
}

#define COUNT_OF(array) ((int)(sizeof(array) / sizeof((array)[0])))
#define SETTING(label, help, names, Name) \
    {label, help, COUNT_OF(names), names, Get##Name, Set##Name, 0}

static const char *const kSwitchNames[] = {"Off", "On"};

/* graphics */

static const float kScales[] = {1.0f, 2.0f, 3.0f, 4.0f, 6.0f, 8.0f};
static const char *const kScaleNames[] = {"1x", "2x", "3x", "4x", "6x", "8x"};
ACCESSORS(Scale, NearestIndex(kScales, COUNT_OF(kScales), v->config.modernInternalScale),
          v->config.modernInternalScale = kScales[i])

static const char *const kAspectNames[] = {"Match window", "Classic 4:3",
                                           "Widescreen 16:9"};
ACCESSORS(Aspect, (int)v->config.modernAspect,
          v->config.modernAspect = (RageModernAspect)i)

static const float kFpsValues[] = {(float)RAGE_MODERN_FPS_VSYNC,
                                   (float)RAGE_MODERN_FPS_LOGIC, 60.0f,
                                   120.0f, 144.0f};
static const char *const kFpsNames[] = {"Display sync", "Original timing",
                                        "60 fps", "120 fps", "144 fps"};
ACCESSORS(Fps, NearestIndex(kFpsValues, COUNT_OF(kFpsValues), (float)v->config.modernFps),
          v->config.modernFps = (int)kFpsValues[i])

static const char *const kFilterNames[] = {"Crisp pixels", "Smooth"};
ACCESSORS(Filter, v->config.modernTextureFilterLinear != 0,
          v->config.modernTextureFilterLinear = i)

static const char *const kPostNames[] = {"Off", "FXAA"};
ACCESSORS(Post, v->config.modernPost == RAGE_MODERN_POST_FXAA,
          v->config.modernPost = i ? RAGE_MODERN_POST_FXAA : RAGE_MODERN_POST_NONE)

static const char *const kGradingNames[] = {"Off", "Vibrant"};
ACCESSORS(Grading, v->config.modernGrading != 0, v->config.modernGrading = i)

static const char *const kShadowNames[] = {"Off", "Standard", "High"};
ACCESSORS(Shadows, v->config.modernShadows, v->config.modernShadows = i)

ACCESSORS(Atmosphere, v->config.modernAtmosphere != 0, v->config.modernAtmosphere = i)
ACCESSORS(Ssao, v->config.modernSsao != 0, v->config.modernSsao = i)
ACCESSORS(CarLights, v->config.carLights != 0, v->config.carLights = i)

static const float kDistances[] = {0.5f, 1.0f, 1.5f, 2.0f, 3.0f, 4.0f};
static const char *const kDistanceNames[] = {"0.5x", "1x", "1.5x",
                                             "2x",   "3x", "4x"};
ACCESSORS(Distance, NearestIndex(kDistances, COUNT_OF(kDistances), v->config.modernDrawDistance),
          v->config.modernDrawDistance = kDistances[i])

static const char *const kBrightnessNames[] = {
    "50%", "55%", "60%", "65%", "70%", "75%", "80%", "85%", "90%", "95%",
    "100%", "105%", "110%", "115%", "120%", "125%", "130%", "135%", "140%", "145%", "150%"};
ACCESSORS(Brightness, ClampIndex((int)lroundf((v->config.modernBrightness - 0.5f) / 0.05f), 21),
          v->config.modernBrightness = 0.5f + i * 0.05f)
static const char *const kWindowNames[] = {"Windowed", "Full screen"};
ACCESSORS(Fullscreen, v->session.fullscreen != 0, v->session.fullscreen = i)

static const OverlaySetting kGraphics[] = {
    SETTING("Display mode", "Switch between a window and full screen. Shortcut: F4.",
            kWindowNames, Fullscreen),
    SETTING("Render resolution", "Higher values increase image detail and GPU load.",
            kScaleNames, Scale),
    SETTING("Frame rate", "Display sync follows your monitor. Original timing disables interpolation.",
            kFpsNames, Fps),
    {"Brightness", "100% is the default, calibrated for a brighter image.",
     COUNT_OF(kBrightnessNames), kBrightnessNames, GetBrightness, SetBrightness, 1},
    SETTING("Shadows", "Sun shadow detail. High uses the sharpest shadow maps.",
            kShadowNames, Shadows),
    SETTING("Atmosphere", "Distance haze and low-lying fog on the course.", kSwitchNames, Atmosphere),
};

static const OverlaySetting kGraphicsDetail[] = {
    SETTING("Aspect ratio", "Menus keep their original layout.", kAspectNames, Aspect),
    SETTING("Texture filtering", "Choose crisp pixels or smoother transitions.",
            kFilterNames, Filter),
    SETTING("Anti-aliasing", "FXAA softens jagged edges.", kPostNames, Post),
    SETTING("Color grading", "A more vibrant palette.", kGradingNames, Grading),
    SETTING("Ambient occlusion", "Soft contact shadows in creases and under cars.",
            kSwitchNames, Ssao),
    SETTING("Car lights", "Headlights, tail lamps and brake lights. On follows day, night and tunnels.",
            kSwitchNames, CarLights),
    SETTING("Draw distance", "Values above 1x may expose unfinished track geometry.",
            kDistanceNames, Distance),
};

/* controls */

ACCESSORS(Analog, v->session.analog != 0, v->session.analog = i)
ACCESSORS(Wheel, v->session.wheel != 0, v->session.wheel = i)

static const float kLinearity[] = {0.5f, 1.0f, 1.5f, 2.0f};
static const char *const kLinearityNames[] = {"0.5", "1.0", "1.5", "2.0"};
ACCESSORS(Linearity, NearestIndex(kLinearity, COUNT_OF(kLinearity), v->session.steeringLinearity),
          v->session.steeringLinearity = kLinearity[i])

static const char *const kGainNames[] = {
    "Off",  "5%",  "10%", "15%", "20%", "25%", "30%", "35%", "40%", "45%", "50%",
    "55%",  "60%", "65%", "70%", "75%", "80%", "85%", "90%", "95%", "100%"};
ACCESSORS(Gain, ClampIndex((v->session.forceFeedbackGain + 2) / 5, COUNT_OF(kGainNames)),
          v->session.forceFeedbackGain = i * 5)
ACCESSORS(Feedback, v->session.forceFeedback != 0, v->session.forceFeedback = i)


/* audio */

static const char *const kVolumeNames[] = {
    "Off", "7%", "13%", "20%", "27%", "33%", "40%", "47%",
    "53%", "60%", "67%", "73%", "80%", "87%", "93%", "100%"};
ACCESSORS(Music, ClampIndex(v->session.music, COUNT_OF(kVolumeNames)),
          v->session.music = i)
ACCESSORS(Effects, ClampIndex(v->session.effects, COUNT_OF(kVolumeNames)),
          v->session.effects = i)

static const char *const kMasterNames[] = {
    "Off","5%","10%","15%","20%","25%","30%","35%","40%","45%","50%",
    "55%","60%","65%","70%","75%","80%","85%","90%","95%","100%"
};
ACCESSORS(Master, ClampIndex((v->session.masterPercent+2)/5, COUNT_OF(kMasterNames)),
          v->session.masterPercent = i*5)
static const OverlaySetting kAudio[] = {
    {"Master volume", "Overall game volume.", COUNT_OF(kMasterNames), kMasterNames, GetMaster, SetMaster, 1},
    {"Music", "In-game music volume.", COUNT_OF(kVolumeNames), kVolumeNames, GetMusic, SetMusic, 1},
    {"Sound effects", "Engine, skids and menu sounds.", COUNT_OF(kVolumeNames), kVolumeNames, GetEffects, SetEffects, 1},
};

/* view */

static const char *const kAnchorNames[] = {"Edges", "Center"};
ACCESSORS(Anchor, v->session.hudEdges ? 0 : 1, v->session.hudEdges = i == 0)
ACCESSORS(LapTimes, v->session.showLapTimes != 0, v->session.showLapTimes = i)
ACCESSORS(TimeLimit, v->session.showTimeLimit != 0, v->session.showTimeLimit = i)

static const float kChaseDistance[] = {0.75f, 1.0f, 1.5f, 2.0f, 3.0f};
static const char *const kChaseDistanceNames[] = {"0.75x", "1x", "1.5x", "2x", "3x"};
ACCESSORS(ChaseDistance, NearestIndex(kChaseDistance, COUNT_OF(kChaseDistance), v->session.chaseDistance),
          v->session.chaseDistance = kChaseDistance[i])

static const float kChaseHeight[] = {0.75f, 1.0f, 1.25f, 1.5f, 2.0f};
static const char *const kChaseHeightNames[] = {"0.75x", "1x", "1.25x", "1.5x", "2x"};
ACCESSORS(ChaseHeight, NearestIndex(kChaseHeight, COUNT_OF(kChaseHeight), v->session.chaseHeight),
          v->session.chaseHeight = kChaseHeight[i])

/* Lookahead 1 is about 30 degrees at full lock. These steps keep a tenth of
 * that and a twentieth of the old half step, about 3 and 0.7 degrees. */
static const float kLookahead[] = {0.0f, 0.025f, 0.1f};
static const char *const kLookaheadNames[] = {"Off", "Half", "Full"};
ACCESSORS(Lookahead, NearestIndex(kLookahead, COUNT_OF(kLookahead), v->session.chaseLookahead),
          v->session.chaseLookahead = kLookahead[i])

static const OverlaySetting kView[] = {
    SETTING("HUD alignment", "Edges follow a 16:9 picture. Center keeps the original layout.",
            kAnchorNames, Anchor),
    SETTING("Lap times", "Show the lap-time stack on the race HUD.",
            kSwitchNames, LapTimes),
    SETTING("Time limit", "Show the remaining time on the race HUD.",
            kSwitchNames, TimeLimit),
    SETTING("Chase distance", "How far behind the car the chase camera sits.",
            kChaseDistanceNames, ChaseDistance),
    SETTING("Chase height", "How high above the car the chase camera sits.",
            kChaseHeightNames, ChaseHeight),
    SETTING("Corner look", "Slightly turns the chase camera into the steering.",
            kLookaheadNames, Lookahead),
};

static int HdGet(const OverlayValues *v){return v->hdEnabled;}
static int HdZero(const OverlayValues *v){(void)v;return 0;}
static void HdToggleSet(OverlayValues *v,int i){v->hdEnabled=i;}
static void HdSet(OverlayValues *v,int i){(void)v;(void)i;}
static const char *const kHdToggle[]={"Off","On"};
static const char *const kHdInstall[]={"Choose file"};
static const char *const kHdVerify[]={"Verify"};
static const char *const kHdDownload[]={"Open downloader"};
ACCESSORS(RandomTimeOfDay, v->session.randomTimeOfDay != 0,
          v->session.randomTimeOfDay = i)
static const char *const drivingNames[]={"Rage Racer","R4 Drift","R4 Grip"};
ACCESSORS(DrivingModel, v->session.drivingModel, v->session.drivingModel = i)
ACCESSORS(FastMenus, v->session.fastMenus != 0, v->session.fastMenus = i)
ACCESSORS(ReducedMotion, v->session.reducedMotion != 0, v->session.reducedMotion = i)
ACCESSORS(HighContrast, v->session.highContrast != 0, v->session.highContrast = i)
static const char *const contrastNames[]={"Standard","High"};
static const char *const interfaceScaleNames[]={"90%","100%","105%"};
static const int interfaceScales[]={90,100,105};
ACCESSORS(InterfaceScale, v->session.interfaceScale==90?0:v->session.interfaceScale==105?2:1,
          v->session.interfaceScale=interfaceScales[i])
static const OverlaySetting accessibility[]={
    SETTING("Interface scale","Resize menus and their controls to fit your display.",interfaceScaleNames,InterfaceScale),
    SETTING("Text contrast","Increase contrast for menu text.",contrastNames,HighContrast),
    SETTING("Reduced motion","Short fades without menu movement.",kSwitchNames,ReducedMotion),
};
static const OverlaySetting kMods[]={
 {"Rage Racer HD","Enable installed HD textures and models.",2,kHdToggle,HdGet,HdToggleSet,0},
 {"Download pack","Download or update Rage Racer HD.",1,kHdDownload,HdZero,HdSet,0},
 {"Install local pack","Choose a Rage Racer HD (.rrhd) pack.",1,kHdInstall,HdZero,HdSet,0},
 {"Verify pack","Check all installed file checksums.",1,kHdVerify,HdZero,HdSet,0},
 {"Add R4 disc","Choose your R4 game disc to download Helter Skelter.",1,kHdInstall,HdZero,HdSet,0},
};

static const char *const kPresetNames[]={"1","2","3","4","5","6","7","8"};
static const char *const kCalibrationNames[]={"1","2","3","4"};
static const char *const kOpenNames[]={"Open"};
ACCESSORS(PadPreset,ClampIndex(v->session.padPreset,8),v->session.padPreset=i)
ACCESSORS(NegconPreset,ClampIndex(v->session.negconPreset,8),v->session.negconPreset=i)
ACCESSORS(SteerRange,ClampIndex(v->session.steerRange,4),v->session.steerRange=i)
ACCESSORS(DeadZone,ClampIndex(v->session.steerDeadZone,4),v->session.steerDeadZone=i)
static const OverlaySetting kBindings[]={
SETTING("Controller preset","Original gamepad button layouts. Saved with game progress.",kPresetNames,PadPreset),
SETTING("Analog preset","Original NeGcon / wheel action layouts.",kPresetNames,NegconPreset),
SETTING("Steering range","Original analog steering-range preset.",kCalibrationNames,SteerRange),
SETTING("Steering dead zone","Original analog neutral-zone preset.",kCalibrationNames,DeadZone)};
static const char *const kPageNames[OVERLAY_PAGE_COUNT] = {
    "Graphics", "Controls", "Audio", "HUD & Camera", "Packs & Data", "Graphics Detail", "Gameplay", "Control Setup", "Accessibility"};

const int g_OverlayCategories[OVERLAY_CATEGORY_COUNT] = {
    OVERLAY_PAGE_GRAPHICS, OVERLAY_PAGE_DETAILS, OVERLAY_PAGE_CONTROLS,
    OVERLAY_PAGE_AUDIO, OVERLAY_PAGE_VIEW, OVERLAY_PAGE_GAMEPLAY, OVERLAY_PAGE_ACCESSIBILITY, OVERLAY_PAGE_MODS
};

static void StepCategory(OverlayModel *model,int direction){
    int page=model->page==OVERLAY_PAGE_BINDINGS?OVERLAY_PAGE_CONTROLS:model->page;
    for(int i=0;i<OVERLAY_CATEGORY_COUNT;i++){
        if(g_OverlayCategories[i]!=page)continue;
        int next=(i+direction+OVERLAY_CATEGORY_COUNT)%OVERLAY_CATEGORY_COUNT;
        OverlayModelSwitchPage(model,g_OverlayCategories[next]);
        return;
    }
}

const char *OverlayPageName(int page) {
    return page >= 0 && page < OVERLAY_PAGE_COUNT ? kPageNames[page] : "";
}

static const OverlaySetting kControls[] = {
    SETTING("Analog steering", "Use a gamepad stick or wheel. Keyboard bindings stay in rage-port.ini.",
            kSwitchNames, Analog),
    SETTING("Racing wheel", "A wheel replaces the gamepad while it is connected.",
            kSwitchNames, Wheel),
    SETTING("Steering feel", "Higher values soften the middle of the stick. 0.5 is the default.",
            kLinearityNames, Linearity),
    SETTING("Force feedback", "Steering forces on a wheel, rumble on a gamepad.",
            kSwitchNames, Feedback),
    SETTING("Feedback strength", "Remembered with the pause-menu force feedback switch.",
            kGainNames, Gain),
    {"Control Setup", "Controller mapping and analog calibration presets.",
     1, kOpenNames, HdZero, HdSet, 0},
};

enum { GAMEPLAY_TROPHIES = 3, GAMEPLAY_DRIVING_MODEL, GAMEPLAY_RANDOM_RACE };
static const OverlaySetting kGameplay[] = {
    SETTING("Fast menus", "Menu transitions and selection animations run at 2x speed.",
            kSwitchNames, FastMenus),
    SETTING("Random time of day", "GP / EX GP only. Applies next race; lasts until quit.",
            kSwitchNames, RandomTimeOfDay),
    SETTING("Reduced motion", "Short fades without menu movement.", kSwitchNames, ReducedMotion),
    [GAMEPLAY_TROPHIES] = {"Trophies", "View your best championship results.",
                            1, kOpenNames, HdZero, HdSet, 0},
    [GAMEPLAY_DRIVING_MODEL] = SETTING("Driving physics","Player handling for the next single-player race.", drivingNames, DrivingModel),
    [GAMEPLAY_RANDOM_RACE] = {"Random Race", "Choose a random Custom Race from the main menu.",
                               1, kOpenNames, HdZero, HdSet, 0},
};

const OverlaySetting *OverlayPageSettings(int page, int *count) {
    switch (page) {
    case OVERLAY_PAGE_GRAPHICS:
        *count = COUNT_OF(kGraphics);
        return kGraphics;
    case OVERLAY_PAGE_CONTROLS:
        *count = COUNT_OF(kControls);
        return kControls;
    case OVERLAY_PAGE_AUDIO:
        *count = COUNT_OF(kAudio);
        return kAudio;
    case OVERLAY_PAGE_MODS:
        *count = COUNT_OF(kMods);
        return kMods;
    case OVERLAY_PAGE_ACCESSIBILITY:*count=COUNT_OF(accessibility);return accessibility;
    case OVERLAY_PAGE_DETAILS:*count=COUNT_OF(kGraphicsDetail);return kGraphicsDetail;
    case OVERLAY_PAGE_GAMEPLAY:
        *count = COUNT_OF(kGameplay);
        return kGameplay;
    case OVERLAY_PAGE_BINDINGS:*count=COUNT_OF(kBindings);return kBindings;
    case OVERLAY_PAGE_VIEW:
        *count = COUNT_OF(kView);
        return kView;
    default:
        *count = 0;
        return NULL;
    }
}

const OverlaySetting *OverlayModelSettings(const OverlayModel *model,int *count){
    const OverlaySetting *settings=OverlayPageSettings(model->page,count);
    /* Random Race hands control to the interactive offline title menu. */
    if(model->page==OVERLAY_PAGE_GAMEPLAY && !model->canStartRace)(*count)--;
    return settings;
}

static void ConfirmDisplayChange(OverlayModel *model,int previous,unsigned nowMs){
    if(model->values.session.fullscreen==previous)return;
    model->previousFullscreen=previous;
    model->displayConfirm=1;
    model->displayChoice=0;
    model->displaySeconds=10;
    model->displayDeadline=nowMs+10000;
}

void OverlayModelResetPage(OverlayModel *model, unsigned nowMs) {
    OverlayValues defaults = {0};
    defaults.config = PortConfigDefaultValues();
    defaults.session = (PortSessionOptions){
        .analog=1, .wheel=1, .steeringLinearity=0.5f,
        .forceFeedback=1, .forceFeedbackGain=55, .masterPercent=100, .music=15, .effects=15,
        .hudEdges=1, .showLapTimes=1, .showTimeLimit=1,
        .chaseDistance=1.0f, .chaseHeight=1.0f};
    int count;
    const OverlaySetting *settings = OverlayModelSettings(model, &count);
    RagePortConfig beforeConfig = model->values.config;
    PortSessionOptions beforeSession = model->values.session;
    if(model->resetUndo) defaults=model->beforeReset;
    else model->beforeReset=model->values;
    model->resetUndo=!model->resetUndo;
    for (int row = 0; row < count; ++row) {
        if(settings[row].count==1)continue;
        /* Pack installation/activation is managed by the pack store. */
        if (model->page == OVERLAY_PAGE_MODS && row < 5) continue;
        settings[row].set(&model->values, settings[row].get(&defaults));
    }
    if (memcmp(&beforeConfig, &model->values.config, sizeof(beforeConfig))) {
        model->configPending = 1;
        model->changedAtMs = nowMs;
    }
    ConfirmDisplayChange(model,beforeSession.fullscreen,nowMs);
    if (memcmp(&beforeSession, &model->values.session, sizeof(beforeSession)))
        model->sessionPending = 1;
    model->sliderDragging = 0;
    model->dirty = 1;
}

/* ---- state ---- */

int OverlayModelSettingCount(const OverlayModel *model) {
    int count = 0;

    (void)OverlayModelSettings(model, &count);
    return count;
}

int OverlayModelRowCount(const OverlayModel *model) {
    return OverlayModelSettingCount(model) + (model->page == OVERLAY_PAGE_MODS ? 1 : 2);
}

void OverlayModelOpen(OverlayModel *model, const RagePortConfig *config,
                      const PortSessionOptions *session) {
    *model = (OverlayModel){0};
    model->values.config = *config;
    model->values.session = *session;
    model->open = 1;
    model->dirty = 1;
}

void OverlayModelClose(OverlayModel *model) {
    model->sliderDragging = 0;
    model->open = 0;
    model->flushInput = 1;
}

void OverlayModelSelect(OverlayModel *model, int row) {
    if (model->categoryFocus) { model->categoryFocus = 0; model->dirty = 1; }
    if (row < 0 || row >= OverlayModelRowCount(model) || row == model->selected)
        return;
    model->selected = row;
    model->dirty = 1;
}

void OverlayModelSwitchPage(OverlayModel *model, int page) {
    if (page < 0 || page >= OVERLAY_PAGE_COUNT || page == model->page) return;
    model->resetUndo=0;
    model->page = page;
    model->sliderDragging = 0;
    model->selected = 0;
    model->dirty = 1;
}

static void Step(OverlayModel *model, int row, int direction, unsigned nowMs) {
    if (row < 0 || row >= OverlayModelSettingCount(model)) return;
    if(model->page==OVERLAY_PAGE_CONTROLS&&row==COUNT_OF(kControls)-1){OverlayModelSwitchPage(model,OVERLAY_PAGE_BINDINGS);return;}
    if(model->page==OVERLAY_PAGE_GAMEPLAY){
        if(row==GAMEPLAY_TROPHIES){model->showRecords=1;model->dirty=1;return;}
        if(row==GAMEPLAY_RANDOM_RACE){model->randomRace=1;model->dirty=1;return;}
    }
    if(model->page==OVERLAY_PAGE_MODS && row<5){static const int actions[]={1,5,2,3,7};model->packAction=actions[row];model->dirty=1;return;}
    int count = 0;
    const OverlaySetting *setting =
        OverlayModelSettings(model, &count) + row;
    RagePortConfig beforeConfig = model->values.config;
    int index = setting->get(&model->values);
    int beforeFullscreen=model->values.session.fullscreen;

    index = setting->slider ? ClampIndex(index + direction, setting->count)
        : (index + direction + setting->count) % setting->count;
    if(index!=setting->get(&model->values))model->resetUndo=0;
    setting->set(&model->values, index);
    ConfirmDisplayChange(model,beforeFullscreen,nowMs);
    if (memcmp(&beforeConfig, &model->values.config, sizeof(beforeConfig)) != 0) {
        model->configPending = 1;
        model->changedAtMs = nowMs;
    } else {
        model->sessionPending = 1;
    }
    model->dirty = 1;
}

void OverlayModelSetValue(OverlayModel *model,int row,int index,unsigned nowMs){
    int count;
    const OverlaySetting *settings=OverlayModelSettings(model,&count);
    if(row<0 || row>=count || settings[row].count<=1)return;
    int delta=ClampIndex(index,settings[row].count)-settings[row].get(&model->values);
    if(delta)Step(model,row,delta,nowMs);
}

static void BackFromSettings(OverlayModel *model) {
    if (model->page == OVERLAY_PAGE_BINDINGS) {
        OverlayModelSwitchPage(model, OVERLAY_PAGE_CONTROLS);
        OverlayModelSelect(model, OverlayModelSettingCount(model) - 1);
    } else if (model->raceContext) {
        model->pauseRoot = 1;
        model->pauseChoice = PAUSE_OPTIONS;
        model->dirty = 1;
    } else {
        OverlayModelClose(model);
    }
}

static void Activate(OverlayModel *model, int row, unsigned nowMs) {
    int settings = OverlayModelSettingCount(model);

    if (row == settings && model->page != OVERLAY_PAGE_MODS) {
        OverlayModelResetPage(model, nowMs);
    } else if (row == OverlayModelRowCount(model) - 1) {
        BackFromSettings(model);
    } else if (row >= 0 && row < settings) {
        Step(model, row, 1, nowMs);
    }
}

void OverlayModelDo(OverlayModel *model, OverlayAction action,
                    unsigned nowMs) {
    if(model->displayConfirm){
        if(action==OVERLAY_UP||action==OVERLAY_DOWN||action==OVERLAY_LEFT||action==OVERLAY_RIGHT){model->displayChoice=!model->displayChoice;model->dirty=1;}
        if(action==OVERLAY_CLOSE||action==OVERLAY_ACTIVATE){
            if(action==OVERLAY_CLOSE||!model->displayChoice)
                model->values.session.fullscreen=model->previousFullscreen;
            model->sessionPending=1;
            model->displayConfirm=0;
            model->dirty=1;
        }
        return;
    }

    if (model->courseRecordsOpen) {
        if (action == OVERLAY_LEFT || action == OVERLAY_RIGHT) {
            model->recordCourse = (model->recordCourse +
                (action == OVERLAY_LEFT ? OVERLAY_RECORD_COURSES - 1 : 1)) % OVERLAY_RECORD_COURSES;
            model->dirty = 1;
        }
        if(action==OVERLAY_UP || action==OVERLAY_DOWN){
            model->recordLap=action==OVERLAY_DOWN;
            model->dirty=1;
        }
        if(action==OVERLAY_PAGE_PREV || action==OVERLAY_PAGE_NEXT){
            model->recordReverse=action==OVERLAY_PAGE_NEXT;
            model->dirty=1;
        }
        if (action == OVERLAY_CLOSE || action == OVERLAY_ACTIVATE) OverlayModelClose(model);
        return;
    }
    if(model->pauseRoot){
        int count=model->pauseConfirm?2:PAUSE_COUNT;
        if(model->pauseConfirm && (action==OVERLAY_LEFT || action==OVERLAY_RIGHT)){
            model->pauseChoice=action==OVERLAY_RIGHT;
            model->dirty=1;
        }
        if(action==OVERLAY_UP||action==OVERLAY_DOWN){model->pauseChoice=(model->pauseChoice+(action==OVERLAY_UP?count-1:1))%count;model->dirty=1;}
        if(model->pauseConfirm && (action==OVERLAY_CLOSE || (action==OVERLAY_ACTIVATE && !model->pauseChoice))){
            model->pauseChoice=model->pauseConfirm==PAUSE_ACTION_RESTART?PAUSE_RESTART:
                               model->pauseConfirm==PAUSE_ACTION_SETUP?PAUSE_SETUP:PAUSE_MAIN;
            model->pauseConfirm=0;
            model->dirty=1;
            return;
        }
        if(action==OVERLAY_CLOSE)OverlayModelClose(model);
        if(action==OVERLAY_ACTIVATE){
            if(model->pauseConfirm){model->raceAction=model->pauseConfirm;OverlayModelClose(model);}
            else if(model->pauseChoice==0)OverlayModelClose(model);
            else if(model->pauseChoice==PAUSE_OPTIONS){model->pauseRoot=0;model->selected=0;model->categoryFocus=1;}
            else{model->pauseConfirm=model->pauseChoice==PAUSE_RESTART?PAUSE_ACTION_RESTART:
                    model->pauseChoice==PAUSE_SETUP?PAUSE_ACTION_SETUP:PAUSE_ACTION_MAIN;model->pauseChoice=0;}
            model->dirty=1;
        }
        return;
    }

    if(model->showRecords){if(action==OVERLAY_CLOSE||action==OVERLAY_ACTIVATE){model->showRecords=0;model->dirty=1;}return;}
    if (model->packDownloader) {
        if (model->packDownloader == 1) {
            if ((action == OVERLAY_ACTIVATE || action == OVERLAY_CLOSE) && model->packCanCancel)
                model->packAction = 4;
        } else if (action == OVERLAY_ACTIVATE || action == OVERLAY_CLOSE) {
            model->packDownloader = 0;
            model->packAction = 6;
            model->dirty = 1;
        }
        return;
    }
    int rows = OverlayModelRowCount(model);

    if (action == OVERLAY_FOCUS_NEXT) {
        model->categoryFocus = !model->categoryFocus;
        model->sliderDragging = 0;
        model->dirty = 1;
        return;
    }
    if (model->categoryFocus) {
        if (action == OVERLAY_UP || action == OVERLAY_DOWN) {
            StepCategory(model,action==OVERLAY_UP?-1:1);
        } else if (action == OVERLAY_ACTIVATE || action == OVERLAY_RIGHT) {
            model->categoryFocus = 0;
            model->dirty = 1;
        } else if (action == OVERLAY_CLOSE) {
            BackFromSettings(model);
        } else if (action == OVERLAY_PAGE_PREV || action == OVERLAY_PAGE_NEXT) {
            StepCategory(model,action==OVERLAY_PAGE_PREV?-1:1);
        }
        return;
    }

    int count;
    const OverlaySetting *settings = OverlayModelSettings(model, &count);
    int adjustable = model->selected < count && settings[model->selected].count > 1;

    switch (action) {
    case OVERLAY_UP:
        OverlayModelSelect(model, (model->selected + rows - 1) % rows);
        break;
    case OVERLAY_DOWN:
        OverlayModelSelect(model, (model->selected + 1) % rows);
        break;
    case OVERLAY_LEFT:
        if (adjustable) Step(model, model->selected, -1, nowMs);
        break;
    case OVERLAY_RIGHT:
        if (adjustable) Step(model, model->selected, 1, nowMs);
        break;
    case OVERLAY_PAGE_PREV:
        StepCategory(model,-1);
        break;
    case OVERLAY_PAGE_NEXT:
        StepCategory(model,1);
        break;
    case OVERLAY_ACTIVATE:
        Activate(model, model->selected, nowMs);
        break;
    case OVERLAY_CLOSE:
        if (model->page == OVERLAY_PAGE_BINDINGS || model->fromRaceSetup) BackFromSettings(model);
        else model->categoryFocus = 1;
        model->sliderDragging = 0;
        model->dirty = 1;
        break;
    case OVERLAY_FOCUS_NEXT:
    case OVERLAY_NONE:
        break;
    }
}

/* ---- applying ---- */

OverlayPending OverlayModelTakePending(OverlayModel *model, unsigned nowMs) {
    OverlayPending due = {0, 0};
    if(model->displayConfirm){
        int remaining=(int)(model->displayDeadline-nowMs);
        if(remaining<=0){
            OverlayModelDo(model,OVERLAY_CLOSE,nowMs);
        }else{
            int seconds=(remaining+999)/1000;
            if(model->displaySeconds!=seconds){
                model->displaySeconds=seconds;
                model->dirty=1;
            }
        }
    }

    if (model->sessionPending) {
        due.session = 1;
        model->sessionPending = 0;
    }
    if (model->configPending &&
        (!model->open || nowMs - model->changedAtMs >= OVERLAY_APPLY_DELAY_MS)) {
        due.config = 1;
        model->configPending = 0;
    }
    return due;
}

void OverlayModelAdopt(OverlayModel *model, const RagePortConfig *active) {
    if (active != NULL) model->values.config = *active;
    model->dirty = 1;
}

int OverlayModelTakeClosed(OverlayModel *model) {
    int closed = model->flushInput && !model->open;

    if (closed) model->flushInput = 0;
    return closed;
}
