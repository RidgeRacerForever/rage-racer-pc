#include "rage/menu_animation.h"
#include "game/asset.h"
#include "game/audio.h"
#include "game/car.h"
#include "game/frontend_internal.h"
#include "game/menu.h"
#include "game/menu_internal.h"
#include "game/race.h"
#include "game/render_internal.h"
#include "game/save_internal.h"
#include "game/screens.h"
#include "game/scene.h"
#include <string.h>
#include "main_menu_ui.h"
#include "graphics_overlay.h"

enum { MAIN_MENU_OPEN_FRAMES = 16 };

void UpdateMainMenuOpen(void) {
    Frontend *frontend = MenuFrontend();

    frontend->menuSlide = AddClampedMenuValue(
        frontend->menuSlide, 0, 0, MAIN_MENU_OPEN_FRAMES);
    frontend->menuSlide = AddClampedMenuValue(
        frontend->menuSlide, PortMenuAnimationStep(1), 0, MAIN_MENU_OPEN_FRAMES);
    if (frontend->menuSlide >= MAIN_MENU_OPEN_FRAMES) {
        frontend->state = FRONTEND_STATE_MENU_INPUT;
    }

}

static void SelectGrandPrixSave(CarEntry *cars, GameRaceProgress *progress,
                                CourseProgressState *courseProgress,
                                s16 series) {
    g_CarTable = cars;
    g_RaceProgress = progress;
    g_CourseProgress = courseProgress;
    g_SeriesSelection = series;
    if (progress->maxClassReached == -1) {
        g_GrandPrixClass = 0;
        g_CourseIndex = 3;
        RequestCourseTextureAssets();
    } else {
        RequestSelectBgmAssetsKeepAudioSlots();
    }
}

void ResumeLoadedGrandPrix(void) {
    MenuFrontend()->selection = TITLE_MENU_GRAND_PRIX;
    g_RaceSession.kind = RACE_SESSION_STANDARD;
    g_DuelEnabled = g_DuelConfigEnabled;
    g_GrandPrixMode = 1;
    if (g_GrandPrixSave.maxClassReached < 0) g_GrandPrixSave.maxClassReached = 0;
    SelectGrandPrixSave(g_GrandPrixCars, &g_GrandPrixSave, &g_GrandPrixCourseProgress, 0);
    g_SceneId = GAME_SCENE_INIT_MENU;
}

void UpdateMainMenuInput(void) {
    Frontend *frontend = MenuFrontend();
    s32 oldSelection;
    s32 direction = 0;
    u16 pressed = g_PadPressed;

    int target=frontend->selection;
    int nativeInput=PortMainMenuTakeInput(&target);
    if(frontend->quitDialog){
        frontend->idleTimer=0;
        if(nativeInput&1)frontend->quitDialog=target?2:1;
        if(pressed&PAD_LEFT)frontend->quitDialog=1;
        if(pressed&PAD_RIGHT)frontend->quitDialog=2;
        if(pressed&PAD_CANCEL)frontend->quitDialog=0;
        else if((pressed&PAD_CONFIRM) || (nativeInput&2)){
            if(frontend->quitDialog==2)PortMainMenuRequestQuit();
            frontend->quitDialog=0;
        }
        return;
    }
    frontend->selection=target;
    if (nativeInput & 2) pressed |= PAD_CONFIRM;
    if (pressed != 0 || nativeInput) frontend->idleTimer = 0;
    oldSelection = frontend->selection;
    if (pressed & PAD_UP) {
        direction = -1;
    } else if (pressed & PAD_DOWN) {
        direction = 1;
    }

    s32 selectionBeforeNavigation=oldSelection;
    if(oldSelection>=TITLE_MENU_RECORDS&&(pressed&(PAD_LEFT|PAD_RIGHT))){
        const int utilities = TITLE_MENU_ITEM_COUNT - TITLE_MENU_RECORDS;
        oldSelection = TITLE_MENU_RECORDS + (oldSelection - TITLE_MENU_RECORDS +
            ((pressed & PAD_LEFT) ? utilities - 1 : 1)) % utilities;
        direction=0;
    }
    frontend->selection = MoveTitleMenuSelection(
        oldSelection, direction, g_ExtraGrandPrixUnlocked != 0);
    if (selectionBeforeNavigation != frontend->selection) PlaySoundCue(1);

    if (pressed & PAD_CONFIRM) {
        PlaySoundCue(2);
#ifndef __ANDROID__
        if(frontend->selection==TITLE_MENU_ONLINE){PortMainMenuRequestOnline();return;}
#endif
        if (frontend->selection == TITLE_MENU_QUIT) {
            frontend->quitDialog=1;
            return;
        }
        if (frontend->selection == TITLE_MENU_RECORDS) { PortGraphicsOverlayOpenRecords(0, 0, "Arcade"); return; }
        if(frontend->selection==TITLE_MENU_OPTIONS){PortGraphicsOverlayOpen();return;}
        if (!AssetLoadCompletedSuccessfully()) ResetAssetLoader();
        ShuffleBgmOrder();
        g_RaceSession.kind = RACE_SESSION_STANDARD;
        g_DuelEnabled = g_DuelConfigEnabled;
        switch (frontend->selection) {
        case TITLE_MENU_GRAND_PRIX:
            SelectGrandPrixSave(g_GrandPrixCars, &g_GrandPrixSave,
                                &g_GrandPrixCourseProgress, 0);
            break;
        case TITLE_MENU_EXTRA_GRAND_PRIX:
            SelectGrandPrixSave(g_ExtraGrandPrixCars, &g_ExtraGrandPrixSave,
                                &g_ExtraGrandPrixCourseProgress, 1);
            break;
        case TITLE_MENU_TIME_ATTACK:
            g_RaceSession.kind = RACE_SESSION_TIME_ATTACK;
            g_RaceSession.customLaps = 0;
            g_DuelEnabled = 0;
            g_CarTable = g_TimeAttackCars;
            g_RaceProgress = &g_TimeAttackSave;
            g_SeriesSelection = 0;
            RequestSelectBgmAssetsKeepAudioSlots();
            break;
        case TITLE_MENU_CUSTOM:
        case TITLE_MENU_DUEL:
            g_RaceSession.kind = RACE_SESSION_CUSTOM;
            g_RaceSession.course = 0;
            g_RaceSession.classIndex = 0;
            g_RaceSession.model = 3;
            g_RaceSession.customLaps=0;g_RaceSession.customNoRivals=0;
            memcpy(g_RaceSession.cars, g_TimeAttackCars,
                   sizeof(g_RaceSession.cars));
            for (s32 car = 0; car < GAME_CAR_COUNT; ++car) {
                g_RaceSession.cars[car].enabled = 1;
            }
            g_CarTable = g_RaceSession.cars;
            g_RaceProgress = &g_TimeAttackSave;
            g_CourseProgress = NULL;
            g_SeriesSelection = 0;
            g_DuelEnabled = frontend->selection == TITLE_MENU_DUEL;
            RequestSelectBgmAssetsKeepAudioSlots();
            break;
        case TITLE_MENU_LOAD_SAVE:
            RequestSaveScreenAssets();
            break;
        case TITLE_MENU_OPTIONS:
            RequestOptionScreenAssets();
            MenuOption()->cursor = 0;
            break;
        case TITLE_MENU_QUIT:
            break;
        }
        frontend->pulse = 0;
        frontend->state = FRONTEND_STATE_MENU_EXIT;
    }

}
