/* The settings panel's rules, driven without a window: every row reads back
 * what it wrote, navigation wraps and resets, graphics changes wait for the
 * player to stop stepping while session options apply at once, and the
 * pointer lands on the rows and tabs the layout puts there. */
#include <stdio.h>
#include <math.h>
#include <string.h>

#include "overlay_model.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", \
    __LINE__, #x); return 1; } } while (0)

static void Defaults(RagePortConfig *config, PortSessionOptions *session) {
    memset(config, 0, sizeof(*config));
    memset(session, 0, sizeof(*session));
    config->modernInternalScale = 4.0f;
    config->modernDrawDistance = 1.0f;
    config->modernShadows = 2;
    session->steeringLinearity = 0.5f;
    session->forceFeedbackGain = 55;
    session->music = 15;
    session->effects = 15;
    session->chaseDistance = 1.0f;
    session->chaseHeight = 1.0f;
}

static void Open(OverlayModel *model) {
    RagePortConfig config;
    PortSessionOptions session;

    Defaults(&config, &session);
    OverlayModelOpen(model, &config, &session);
}

/* Every value a row offers must read back as itself, whatever the page. */
static int TestEverySettingRoundTrips(void) {
    int page;

    for (page = 0; page < OVERLAY_PAGE_COUNT; page++) {
        int count = 0;
        const OverlaySetting *settings = OverlayPageSettings(page, &count);
        int row;

        CHECK(settings != NULL && count > 0);
        for (row = 0; row < count; row++) {
            OverlayModel model;
            int index;

            Open(&model);
            CHECK(settings[row].count > 0 && settings[row].names != NULL);
            for (index = 0; index < settings[row].count; index++) {
                settings[row].set(&model.values, index);
                if (settings[row].get(&model.values) != index) {
                    fprintf(stderr, "page %d row %d (%s) value %d reads %d\n",
                            page, row, settings[row].label, index,
                            settings[row].get(&model.values));
                    return 1;
                }
                CHECK(settings[row].names[index] != NULL);
            }
        }
    }
    CHECK(OverlayPageSettings(OVERLAY_PAGE_COUNT, &(int){0}) == NULL);
    return 0;
}

static int TestNavigation(void) {
    OverlayModel model;
    int rows;

    Open(&model);
    rows = OverlayModelRowCount(&model);
    CHECK(model.open && model.page == OVERLAY_PAGE_GRAPHICS &&
          model.selected == 0);
    CHECK(rows == OverlayModelSettingCount(&model) + 2);

    OverlayModelDo(&model, OVERLAY_UP, 0);
    CHECK(model.selected == rows - 1);
    OverlayModelDo(&model, OVERLAY_DOWN, 0);
    CHECK(model.selected == 0);

    /* Paging wraps and starts the new page at its first row. */
    OverlayModelDo(&model, OVERLAY_DOWN, 0);
    OverlayModelDo(&model, OVERLAY_PAGE_PREV, 0);
    CHECK(model.page == OVERLAY_PAGE_MODS && model.selected == 0);
    CHECK(OverlayModelRowCount(&model) != rows);
    OverlayModelDo(&model, OVERLAY_PAGE_NEXT, 0);
    CHECK(model.page == OVERLAY_PAGE_GRAPHICS);

    /* The action rows take no left or right. */
    model.selected = OverlayModelSettingCount(&model);
    OverlayModelDo(&model, OVERLAY_RIGHT, 0);
    CHECK(!model.configPending && !model.sessionPending);
    return 0;
}

static int TestStepsAndPending(void) {
    OverlayModel model;
    OverlayPending due;
    int before;

    Open(&model);
    before = OverlayPageSettings(OVERLAY_PAGE_GRAPHICS, &(int){0})[1].get(
        &model.values);
    model.selected = 1; /* render resolution */
    OverlayModelDo(&model, OVERLAY_RIGHT, 1000);
    CHECK(OverlayPageSettings(OVERLAY_PAGE_GRAPHICS, &(int){0})[1].get(
              &model.values) == (before + 1) % 6);
    OverlayModelDo(&model, OVERLAY_LEFT, 1100);
    OverlayModelDo(&model, OVERLAY_LEFT, 1200);
    CHECK(model.configPending && !model.sessionPending);

    /* Still being stepped: nothing is due. After the delay it is, once. */
    due = OverlayModelTakePending(&model, 1200 + OVERLAY_APPLY_DELAY_MS - 1);
    CHECK(!due.config && !due.session && model.configPending);
    due = OverlayModelTakePending(&model, 1200 + OVERLAY_APPLY_DELAY_MS);
    CHECK(due.config && !model.configPending);
    due = OverlayModelTakePending(&model, 99999);
    CHECK(!due.config);

    /* Closing the panel applies a waiting change without the delay. */
    OverlayModelDo(&model, OVERLAY_RIGHT, 5000);
    OverlayModelDo(&model, OVERLAY_CLOSE, 5001);
    CHECK(model.categoryFocus && model.open);
    OverlayModelDo(&model, OVERLAY_CLOSE, 5001);
    due = OverlayModelTakePending(&model, 5001);
    CHECK(due.config);

    /* Session options apply on the next take, whatever the delay. */
    Open(&model);
    OverlayModelSwitchPage(&model, OVERLAY_PAGE_CONTROLS);
    OverlayModelDo(&model, OVERLAY_RIGHT, 7000);
    CHECK(model.sessionPending && !model.configPending);
    due = OverlayModelTakePending(&model, 7000);
    CHECK(due.session && !due.config && !model.sessionPending);

    return 0;
}

static int TestAdoptingTheRunningConfig(void) {
    OverlayModel model;
    RagePortConfig running;
    PortSessionOptions session;

    Open(&model);
    Defaults(&running, &session);
    running.modernInternalScale = 2.0f;
    model.dirty = 0;
    OverlayModelAdopt(&model, &running);
    CHECK(model.values.config.modernInternalScale == 2.0f && model.dirty);
    model.dirty = 0;
    OverlayModelAdopt(&model, NULL);
    CHECK(model.dirty);
    return 0;
}

static int TestSettingsBack(void) {
    OverlayModel model;
    int resume;

    Open(&model);
    resume = OverlayModelSettingCount(&model) + 1;
    model.selected = resume;
    OverlayModelDo(&model, OVERLAY_ACTIVATE, 0);
    CHECK(!model.open && OverlayModelTakeClosed(&model));
    CHECK(!OverlayModelTakeClosed(&model));

    Open(&model);
    OverlayModelSwitchPage(&model, OVERLAY_PAGE_MODS);
    CHECK(OverlayModelRowCount(&model)==OverlayModelSettingCount(&model)+1);
    OverlayModelDo(&model,OVERLAY_UP,0);
    OverlayModelDo(&model,OVERLAY_ACTIVATE,0);
    CHECK(!model.open && OverlayModelTakeClosed(&model));

    Open(&model);
    CHECK(!OverlayModelTakeClosed(&model));
    OverlayModelDo(&model, OVERLAY_CLOSE, 0);
    CHECK(model.categoryFocus && model.open);
    OverlayModelDo(&model, OVERLAY_CLOSE, 0);
    CHECK(OverlayModelTakeClosed(&model));
    return 0;
}

static int TestPackActions(void){
 OverlayModel model;Open(&model);OverlayModelSwitchPage(&model,OVERLAY_PAGE_MODS);
 const int actions[]={1,5,2,3};
 for(int row=0;row<4;row++){OverlayModelSelect(&model,row);OverlayModelDo(&model,OVERLAY_ACTIVATE,0);CHECK(model.packAction==actions[row]);CHECK(!model.configPending&&!model.sessionPending);}
 model.packAction=0;
 OverlayModelSwitchPage(&model,OVERLAY_PAGE_GAMEPLAY);
 OverlayModelSelect(&model,1);OverlayModelDo(&model,OVERLAY_ACTIVATE,0);
 CHECK(model.values.session.randomTimeOfDay==1);
 CHECK(model.packAction==0&&!model.configPending&&model.sessionPending);
 OverlayPending pending=OverlayModelTakePending(&model,0);CHECK(pending.session);
 OverlayModelDo(&model,OVERLAY_LEFT,1);CHECK(model.values.session.randomTimeOfDay==0);
 OverlayModelSelect(&model,0);OverlayModelDo(&model,OVERLAY_ACTIVATE,2);
 CHECK(model.values.session.fastMenus==1 && model.sessionPending);
 OverlayModelDo(&model,OVERLAY_LEFT,3);CHECK(model.values.session.fastMenus==0);
 OverlayModelSelect(&model,2);OverlayModelDo(&model,OVERLAY_RIGHT,4);CHECK(model.values.session.reducedMotion&&model.sessionPending);
 OverlayModelDo(&model,OVERLAY_LEFT,5);CHECK(!model.values.session.reducedMotion);
 CHECK(OverlayModelSettingCount(&model)==5);
 OverlayModelSelect(&model,3);OverlayModelDo(&model,OVERLAY_ACTIVATE,6);CHECK(model.showRecords);
 OverlayModelDo(&model,OVERLAY_CLOSE,7);CHECK(!model.showRecords && model.selected==3);
 OverlayModelSelect(&model,4);OverlayModelDo(&model,OVERLAY_RIGHT,8);CHECK(model.values.session.drivingModel==1);
 OverlayModelDo(&model,OVERLAY_RIGHT,8);CHECK(model.values.session.drivingModel==2);
 model.canStartRace=1;CHECK(OverlayModelSettingCount(&model)==6);
 OverlayModelSelect(&model,5);OverlayModelDo(&model,OVERLAY_ACTIVATE,8);CHECK(model.randomRace);
 return 0;
}

static int TestDownloader(void){
 OverlayModel model;Open(&model);OverlayModelSwitchPage(&model,OVERLAY_PAGE_MODS);
 model.packDownloader=1;model.packCanCancel=0;
 OverlayModelDo(&model,OVERLAY_CLOSE,0);CHECK(model.open&&model.packDownloader==1);
 OverlayModelDo(&model,OVERLAY_PAGE_NEXT,0);CHECK(model.page==OVERLAY_PAGE_MODS);
 OverlayModelDo(&model,OVERLAY_ACTIVATE,0);CHECK(model.packAction==0);
 model.packCanCancel=1;OverlayModelDo(&model,OVERLAY_ACTIVATE,0);CHECK(model.packAction==4);
 model.packAction=0;OverlayModelDo(&model,OVERLAY_CLOSE,0);CHECK(model.packAction==4 && model.packDownloader==1);
 model.packAction=0;
 model.packDownloader=2;model.packCanCancel=0;
 OverlayModelDo(&model,OVERLAY_CLOSE,0);CHECK(model.open&&!model.packDownloader&&model.packAction==6);
 return 0;
}

static int TestBrightnessAndDisplay(void) {
    OverlayModel model;
    int count, brightness = -1, display = -1;
    const OverlaySetting *settings = OverlayPageSettings(OVERLAY_PAGE_GRAPHICS, &count);
    Open(&model);
    for (int i = 0; i < count; ++i) {
        if (!strcmp(settings[i].label, "Brightness")) brightness = i;
        if (!strcmp(settings[i].label, "Display mode")) display = i;
    }
    CHECK(brightness >= 0 && display >= 0 && settings[brightness].slider);
    OverlayModelSelect(&model, brightness);
    for(int i=0;i<20;i++)OverlayModelDo(&model,OVERLAY_RIGHT,20);
    CHECK(fabsf(model.values.config.modernBrightness-1.5f)<0.001f);
    for(int i=0;i<30;i++)OverlayModelDo(&model,OVERLAY_LEFT,50);
    CHECK(fabsf(model.values.config.modernBrightness-0.5f)<0.001f);
    CHECK(OverlayModelTakePending(&model,400).config);
    OverlayModelSelect(&model, display);
    OverlayModelDo(&model, OVERLAY_ACTIVATE, 500);
    CHECK(model.values.session.fullscreen == 1);
    OverlayPending pending = OverlayModelTakePending(&model, 500);
    CHECK(pending.session && !pending.config);
    return 0;
}

static int TestResetScope(void) {
    OverlayModel model;
    Open(&model);
    model.values.config.modernBrightness = 1.4f;
    model.values.session.analog = 0;
    model.values.session.chaseDistance = 3;
    model.values.session.music = 2;
    model.values.session.fullscreen = 1;
    OverlayModelSwitchPage(&model, OVERLAY_PAGE_VIEW);
    OverlayModelSelect(&model, OverlayModelSettingCount(&model));
    OverlayModelDo(&model, OVERLAY_ACTIVATE, 10);
    CHECK(model.values.session.chaseDistance == 1);
    CHECK(model.values.session.music == 2 && model.values.session.analog == 0);
    CHECK(fabsf(model.values.config.modernBrightness - 1.4f) < 0.001f);
    CHECK(model.sessionPending && !model.configPending);
    OverlayModelSwitchPage(&model, OVERLAY_PAGE_GRAPHICS);
    OverlayModelResetPage(&model, 20);
    CHECK(model.values.config.modernBrightness == 1 && model.configPending);
    CHECK(!model.values.session.fullscreen && model.values.session.analog == 0);
    OverlayModelSwitchPage(&model, OVERLAY_PAGE_CONTROLS);
    OverlayModelResetPage(&model, 30);
    CHECK(model.values.session.analog == 1);
    CHECK(model.values.session.music == 2);
    OverlayModelSwitchPage(&model, OVERLAY_PAGE_AUDIO);
    OverlayModelResetPage(&model, 40);
    CHECK(model.values.session.masterPercent == 100 && model.values.session.music == 15 && model.values.session.effects == 15);
    OverlayModelSwitchPage(&model, OVERLAY_PAGE_MODS);
    model.values.hdEnabled = 1;
    model.values.session.randomTimeOfDay = 1;
    OverlayModelResetPage(&model, 50);
    CHECK(model.values.hdEnabled && !model.packAction && model.values.session.randomTimeOfDay);
    OverlayModelSwitchPage(&model, OVERLAY_PAGE_GAMEPLAY);
    OverlayModelResetPage(&model, 60);
    CHECK(!model.values.session.randomTimeOfDay && model.resetUndo);
    OverlayModelResetPage(&model, 61);
    CHECK(model.values.session.randomTimeOfDay && !model.resetUndo);

    Open(&model);
    int count;
    const OverlaySetting *settings = OverlayPageSettings(OVERLAY_PAGE_GRAPHICS, &count);
    CHECK(strcmp(settings[0].label,"Display mode")==0 && strcmp(settings[1].label,"Render resolution")==0);
    for(int row=0;row<count;++row){
        CHECK(strcmp(settings[row].label,"Renderer")!=0);
    }
    return 0;
}

static int TestPauseAndDisplayConfirmation(void){
    OverlayModel model;Open(&model);model.raceContext=model.pauseRoot=1;
    OverlayModelDo(&model,OVERLAY_DOWN,0);
    OverlayModelDo(&model,OVERLAY_DOWN,0);OverlayModelDo(&model,OVERLAY_ACTIVATE,0);CHECK(!model.pauseRoot&&model.open&&model.categoryFocus);
    OverlayModelDo(&model,OVERLAY_ACTIVATE,0);CHECK(!model.categoryFocus);
    OverlayModelDo(&model,OVERLAY_CLOSE,0);CHECK(model.categoryFocus&&!model.pauseRoot&&model.open);
    OverlayModelDo(&model,OVERLAY_CLOSE,0);CHECK(model.pauseRoot&&model.pauseChoice==PAUSE_OPTIONS&&model.open);
    OverlayModelDo(&model,OVERLAY_UP,0);OverlayModelDo(&model,OVERLAY_ACTIVATE,0);CHECK(model.pauseConfirm==1&&model.pauseChoice==0);
    OverlayModelDo(&model,OVERLAY_RIGHT,0);CHECK(model.pauseChoice==1);
    OverlayModelDo(&model,OVERLAY_LEFT,0);CHECK(model.pauseChoice==0);
    OverlayModelDo(&model,OVERLAY_CLOSE,0);CHECK(!model.pauseConfirm&&model.open&&!model.raceAction&&model.pauseChoice==PAUSE_RESTART);
    model.pauseChoice=3;OverlayModelDo(&model,OVERLAY_ACTIVATE,0);OverlayModelDo(&model,OVERLAY_DOWN,0);OverlayModelDo(&model,OVERLAY_ACTIVATE,0);CHECK(!model.open&&model.raceAction==2&&OverlayModelTakeClosed(&model));
    Open(&model);int n;const OverlaySetting *settings=OverlayPageSettings(model.page,&n);int display=0;while(display<n&&strcmp(settings[display].label,"Display mode"))display++;CHECK(display<n);model.selected=display;
    OverlayModelDo(&model,OVERLAY_RIGHT,100);CHECK(model.displayConfirm&&model.values.session.fullscreen);(void)OverlayModelTakePending(&model,100);model.dirty=0;(void)OverlayModelTakePending(&model,1100);CHECK(model.displaySeconds==9 && model.dirty);CHECK(!OverlayModelTakePending(&model,10099).session && model.displaySeconds==1);CHECK(OverlayModelTakePending(&model,10100).session);CHECK(!model.displayConfirm&&!model.values.session.fullscreen);
    OverlayModelDo(&model,OVERLAY_RIGHT,12000);OverlayModelDo(&model,OVERLAY_DOWN,12001);OverlayModelDo(&model,OVERLAY_ACTIVATE,12002);CHECK(!model.displayConfirm&&model.values.session.fullscreen);(void)OverlayModelTakePending(&model,12002);CHECK(!OverlayModelTakePending(&model,23000).session&&model.values.session.fullscreen);
    OverlayModelResetPage(&model,24000);
    CHECK(model.displayConfirm && model.displaySeconds==10 && !model.values.session.fullscreen);
    OverlayModelDo(&model,OVERLAY_CLOSE,24001);
    CHECK(!model.displayConfirm && model.values.session.fullscreen);
    return 0;
}
static int TestCategoryFocus(void) {
    OverlayModel model;
    Open(&model);
    OverlayValues before = model.values;
    OverlayModelDo(&model, OVERLAY_CLOSE, 0);
    CHECK(model.open && model.categoryFocus);
    OverlayModelDo(&model, OVERLAY_LEFT, 0);
    CHECK(!memcmp(&before, &model.values, sizeof(before)));
    static const int pages[] = {OVERLAY_PAGE_DETAILS, OVERLAY_PAGE_CONTROLS,
        OVERLAY_PAGE_AUDIO, OVERLAY_PAGE_VIEW, OVERLAY_PAGE_GAMEPLAY,
        OVERLAY_PAGE_ACCESSIBILITY, OVERLAY_PAGE_MODS, OVERLAY_PAGE_GRAPHICS};
    for (int i = 0; i < OVERLAY_CATEGORY_COUNT; ++i) {
        OverlayModelDo(&model, OVERLAY_DOWN, 0);
        CHECK(model.page == pages[i] && model.categoryFocus);
    }
    CHECK(!model.configPending && !model.sessionPending);
    CHECK(!memcmp(&before, &model.values, sizeof(before)));
    OverlayModelDo(&model, OVERLAY_UP, 0);
    CHECK(model.page == OVERLAY_PAGE_MODS);
    OverlayModelDo(&model, OVERLAY_DOWN, 0);
    OverlayModelDo(&model, OVERLAY_RIGHT, 0);
    CHECK(!model.categoryFocus && !model.configPending);
    OverlayModelDo(&model, OVERLAY_DOWN, 9);
    OverlayModelDo(&model, OVERLAY_RIGHT, 10);
    CHECK(model.configPending);
    OverlayModelDo(&model, OVERLAY_FOCUS_NEXT, 11);
    CHECK(model.categoryFocus);
    OverlayModelDo(&model, OVERLAY_ACTIVATE, 12);
    CHECK(!model.categoryFocus);
    model.categoryFocus = 1;
    OverlayModelSelect(&model, model.selected);
    CHECK(!model.categoryFocus);
    return 0;
}

static int TestRaceSetupControlsBack(void) {
    OverlayModel model;
    Open(&model);
    model.fromRaceSetup = 1;
    OverlayModelSwitchPage(&model, OVERLAY_PAGE_CONTROLS);
    OverlayModelSelect(&model, OverlayModelSettingCount(&model) - 1);
    OverlayModelDo(&model, OVERLAY_ACTIVATE, 0);
    CHECK(model.page == OVERLAY_PAGE_BINDINGS);
    OverlayModelDo(&model, OVERLAY_CLOSE, 1);
    CHECK(model.open && model.page == OVERLAY_PAGE_CONTROLS);
    OverlayModelDo(&model, OVERLAY_CLOSE, 2);
    CHECK(!model.open && OverlayModelTakeClosed(&model));
    return 0;
}

int main(void) {

    if(TestCategoryFocus())return 1;
    if(TestRaceSetupControlsBack())return 1;
    if(TestPauseAndDisplayConfirmation())return 1;
    if (TestResetScope()) return 1;
    if (TestBrightnessAndDisplay()) return 1;
    if(TestDownloader())return 1;
    if(TestPackActions())return 1;
    if (TestEverySettingRoundTrips()) return 1;
    if (TestNavigation()) return 1;
    if (TestStepsAndPending()) return 1;
    if (TestAdoptingTheRunningConfig()) return 1;
    if (TestSettingsBack()) return 1;
    puts("overlay model rules hold");
    return 0;
}
