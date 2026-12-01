#include "common.h"
#include "game/car.h"
#include "game/frontend_internal.h"
#include "game/menu.h"
#include "game/race.h"
#include "game/render_internal.h"
#include "game/save_internal.h"
#include "game/screens.h"
#include "game/scene.h"

#include <limits.h>
#include <stdio.h>

extern int g_TestMenuAnimationTicks;

static Frontend s_frontend;

static OptionMenu s_optionMenu;

CarEntry g_GrandPrixCars[GAME_CAR_COUNT];
CarEntry g_ExtraGrandPrixCars[GAME_CAR_COUNT];
CarEntry g_TimeAttackCars[GAME_CAR_COUNT];
CarEntry *g_CarTable;
CourseProgressState g_GrandPrixCourseProgress;
CourseProgressState g_ExtraGrandPrixCourseProgress;
CourseProgressState *g_CourseProgress;
GameRaceProgress g_GrandPrixSave;
GameRaceProgress g_ExtraGrandPrixSave;
GameRaceProgress g_TimeAttackSave;
GameRaceProgress *g_RaceProgress;
GameFrameContext *g_DrawBuffer;
GameRenderState g_RenderState;
s32 g_CourseIndex;
s32 g_SceneId;
s16 g_GrandPrixMode;
s16 g_ExtraGrandPrixUnlocked;
s32 g_GrandPrixClass;
u16 g_PadPressed;
s16 g_SeriesSelection;
RaceSession g_RaceSession;
s32 g_DuelConfigEnabled;
s32 g_DuelEnabled;

static GameFrameContext s_frame;
static s32 s_assetComplete;
static s32 s_courseRequests;
static s32 s_optionRequests;
static s32 s_resetCalls;
static s32 s_saveRequests;
static s32 s_selectBgmRequests;
static s32 s_shuffleCalls;
static int s_quitRequested,s_nativeSelection=-1,s_nativeActivate;
static int s_onlineRequested;
void PortMainMenuRequestOnline(void){s_onlineRequested++;}
void PortMainMenuRequestQuit(void){s_quitRequested++;}
int PortMainMenuTakeInput(int *selection){int flags=0;if(s_nativeSelection>=0){*selection=s_nativeSelection;s_nativeSelection=-1;flags=1;}if(s_nativeActivate){flags|=2;s_nativeActivate=0;}return flags;}

s32 AssetLoadCompletedSuccessfully(void) { return s_assetComplete; }
void ResetAssetLoader(void) { s_resetCalls++; }
void ShuffleBgmOrder(void) { s_shuffleCalls++; }
s32 RequestCourseTextureAssets(void) {
    s_courseRequests++;
    return 1;
}
s32 RequestOptionScreenAssets(void) {
    s_optionRequests++;
    return 1;
}
s32 RequestSaveScreenAssets(void) {
    s_saveRequests++;
    return 1;
}
s32 RequestSelectBgmAssetsKeepAudioSlots(void) {
    s_selectBgmRequests++;
    return 1;
}
void PlaySoundCue(s32 cue) { (void)cue; }
#define CHECK(condition)                                                       \
    do {                                                                       \
        if (!(condition)) {                                                    \
            fprintf(stderr, "check failed at line %d: %s\n", __LINE__,       \
                    #condition);                                               \
            return 1;                                                          \
        }                                                                      \
    } while (0)

static void ResetState(s32 selection) {
    g_DrawBuffer = &s_frame;
    g_RenderState.draw.packetCursor = s_frame.layout.primitiveBuffer;
    s_frontend.selection = selection;
    g_PadPressed = PAD_CONFIRM;
    s_frontend.state = FRONTEND_STATE_MENU_INPUT;
    s_frontend.idleTimer = 99;
    s_frontend.pulse = 129;
    s_optionMenu.cursor = 7;
    g_GrandPrixClass = 5;
    g_CourseIndex = 2;
    s_assetComplete = 0;
    s_courseRequests = 0;
    s_optionRequests = 0;
    s_resetCalls = 0;
    s_saveRequests = 0;
    s_selectBgmRequests = 0;
    s_shuffleCalls = 0;
}

static int CheckCommonConfirmation(void) {
    CHECK(s_frontend.state == FRONTEND_STATE_MENU_EXIT);
    CHECK(s_frontend.idleTimer == 0 && s_frontend.pulse == 0);
    CHECK(s_shuffleCalls == 1 && s_resetCalls == 1);
    return 0;
}

static int s_recordsOpened;
int main(void) {
    g_GrandPrixSave.maxClassReached = 1;
    ResetState(TITLE_MENU_GRAND_PRIX);
    UpdateMainMenuInput();
    if (CheckCommonConfirmation()) return 1;
    CHECK(g_CarTable == g_GrandPrixCars && g_RaceProgress == &g_GrandPrixSave);
    CHECK(g_CourseProgress == &g_GrandPrixCourseProgress);
    CHECK(g_SeriesSelection == 0 && s_selectBgmRequests == 1);

    g_GrandPrixSave.maxClassReached = -1;
    ResetState(TITLE_MENU_GRAND_PRIX);
    UpdateMainMenuInput();
    CHECK(s_courseRequests == 1 && s_selectBgmRequests == 0);
    CHECK(g_GrandPrixClass == 0 && g_CourseIndex == 3);

    g_ExtraGrandPrixSave.maxClassReached = 1;
    ResetState(TITLE_MENU_EXTRA_GRAND_PRIX);
    g_ExtraGrandPrixUnlocked=1;
    UpdateMainMenuInput();
    CHECK(g_CarTable == g_ExtraGrandPrixCars &&
          g_RaceProgress == &g_ExtraGrandPrixSave);
    CHECK(g_CourseProgress == &g_ExtraGrandPrixCourseProgress);
    CHECK(g_SeriesSelection == 1 && s_selectBgmRequests == 1);

    g_ExtraGrandPrixSave.maxClassReached = -1;
    ResetState(TITLE_MENU_EXTRA_GRAND_PRIX);
    UpdateMainMenuInput();
    CHECK(s_courseRequests == 1 && s_selectBgmRequests == 0);
    CHECK(g_GrandPrixClass == 0 && g_CourseIndex == 3);

    ResetState(TITLE_MENU_TIME_ATTACK);
    UpdateMainMenuInput();
    CHECK(g_CarTable == g_TimeAttackCars && g_RaceProgress == &g_TimeAttackSave);
    CHECK(g_SeriesSelection == 0 && s_selectBgmRequests == 1);

    ResetState(TITLE_MENU_GRAND_PRIX);
    s_frontend.state = FRONTEND_STATE_MENU_OPENING;
    s_frontend.menuSlide = 0;
    g_TestMenuAnimationTicks = 2;
    for (int i = 0; i < 7; ++i) UpdateMainMenuOpen();
    CHECK(s_frontend.menuSlide == 14);
    CHECK(s_frontend.state == FRONTEND_STATE_MENU_OPENING);
    UpdateMainMenuOpen();
    CHECK(s_frontend.menuSlide == 16);
    CHECK(s_frontend.state == FRONTEND_STATE_MENU_INPUT);
    g_TestMenuAnimationTicks = 1;

    ResetState(TITLE_MENU_CUSTOM);
    g_DuelConfigEnabled = 1;
    UpdateMainMenuInput();
    CHECK(s_frontend.state == FRONTEND_STATE_MENU_EXIT);
    CHECK(g_RaceSession.kind == RACE_SESSION_CUSTOM);
    CHECK(g_DuelEnabled == 0);
    g_DuelConfigEnabled = 0;
    CHECK(g_RaceSession.course == 0 && g_RaceSession.classIndex == 0 &&
          g_RaceSession.model == 3);
    CHECK(g_CarTable == g_RaceSession.cars &&
          g_RaceProgress == &g_TimeAttackSave);
    CHECK(s_selectBgmRequests == 1);

    ResetState(TITLE_MENU_ONLINE);
    UpdateMainMenuInput();
    CHECK(s_onlineRequested==1 && s_frontend.state==FRONTEND_STATE_MENU_INPUT);
    CHECK(s_resetCalls==0 && s_shuffleCalls==0);

    ResetState(TITLE_MENU_DUEL);
    UpdateMainMenuInput();
    CHECK(s_frontend.state == FRONTEND_STATE_MENU_EXIT);
    CHECK(g_RaceSession.kind == RACE_SESSION_CUSTOM);
    CHECK(g_DuelEnabled == 1);
    CHECK(g_RaceSession.course == 0 && g_RaceSession.classIndex == 0 &&
          g_RaceSession.model == 3);
    CHECK(g_CarTable == g_RaceSession.cars &&
          g_RaceProgress == &g_TimeAttackSave);
    CHECK(s_selectBgmRequests == 1);

    ResetState(TITLE_MENU_LOAD_SAVE);
    UpdateMainMenuInput();
    CHECK(s_saveRequests == 1);
    CHECK(g_DuelEnabled == 0);

    ResetState(TITLE_MENU_OPTIONS);
    UpdateMainMenuInput();
    CHECK(s_optionRequests == 0);
    CHECK(s_frontend.state == FRONTEND_STATE_MENU_INPUT);

    ResetState(TITLE_MENU_OPTIONS);
    s_assetComplete = 1;
    UpdateMainMenuInput();
    CHECK(s_resetCalls == 0);

    ResetState(TITLE_MENU_GRAND_PRIX);
    g_PadPressed = 0;
    s_frontend.state = FRONTEND_STATE_MENU_OPENING;
    s_frontend.menuSlide = INT_MAX;
    UpdateMainMenuOpen();
    CHECK(s_frontend.menuSlide == 16);
    CHECK(s_frontend.state == FRONTEND_STATE_MENU_INPUT);

    s_frontend.state = FRONTEND_STATE_MENU_OPENING;
    s_frontend.menuSlide = INT_MIN;
    UpdateMainMenuOpen();
    CHECK(s_frontend.menuSlide == 1);
    CHECK(s_frontend.state == FRONTEND_STATE_MENU_OPENING);

    ResetState(TITLE_MENU_CUSTOM);
    g_PadPressed = 0;
    s_nativeSelection = TITLE_MENU_LOAD_SAVE;s_nativeActivate=1;
    UpdateMainMenuInput();CHECK(s_saveRequests==1);
    g_GrandPrixSave.classIndex=3;
    g_GrandPrixSave.maxClassReached=4;
    g_RaceSession.kind=RACE_SESSION_CUSTOM;
    ResumeLoadedGrandPrix();
    CHECK(g_SceneId==GAME_SCENE_INIT_MENU && g_GrandPrixMode==1 && g_SeriesSelection==0);
    CHECK(g_RaceSession.kind==RACE_SESSION_STANDARD && s_frontend.selection==TITLE_MENU_GRAND_PRIX);
    CHECK(g_CarTable==g_GrandPrixCars && g_RaceProgress==&g_GrandPrixSave &&
          g_CourseProgress==&g_GrandPrixCourseProgress);
    CHECK(g_RaceProgress->classIndex==3 && g_RaceProgress->maxClassReached==4);
    ResetState(TITLE_MENU_GRAND_PRIX);g_PadPressed=0;
    s_nativeSelection=TITLE_MENU_QUIT;s_nativeActivate=1;
    UpdateMainMenuInput();CHECK(s_frontend.quitDialog==1 && !s_quitRequested);
    g_PadPressed=PAD_RIGHT;UpdateMainMenuInput();CHECK(s_frontend.quitDialog==2);
    g_PadPressed=PAD_CANCEL;UpdateMainMenuInput();CHECK(!s_frontend.quitDialog && !s_quitRequested);
    g_PadPressed=PAD_CONFIRM;UpdateMainMenuInput();CHECK(s_frontend.quitDialog==1);
    g_PadPressed=PAD_CONFIRM;UpdateMainMenuInput();CHECK(!s_frontend.quitDialog && !s_quitRequested);
    UpdateMainMenuInput();g_PadPressed=PAD_RIGHT;UpdateMainMenuInput();
    g_PadPressed=PAD_CONFIRM;UpdateMainMenuInput();CHECK(s_quitRequested==1);

    ResetState(TITLE_MENU_RECORDS); g_PadPressed=PAD_CONFIRM;
    UpdateMainMenuInput(); CHECK(s_recordsOpened==1 && s_frontend.state!=FRONTEND_STATE_MENU_EXIT);
    ResetState(TITLE_MENU_RECORDS);g_PadPressed=PAD_LEFT;
    UpdateMainMenuInput();CHECK(s_frontend.selection==TITLE_MENU_QUIT);
    g_PadPressed=PAD_RIGHT;UpdateMainMenuInput();CHECK(s_frontend.selection==TITLE_MENU_RECORDS);
    return 0;
}

OptionMenu *MenuOption(void) { return &s_optionMenu; }

Frontend *MenuFrontend(void) { return &s_frontend; }

void PortGraphicsOverlayOpenRecords(int course, int reverse, const char *mode) { (void)mode; if (!course && !reverse) s_recordsOpened++; }
void PortGraphicsOverlayOpen(void) {}
