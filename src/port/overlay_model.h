#ifndef RAGE_PORT_OVERLAY_MODEL_H
#define RAGE_PORT_OVERLAY_MODEL_H

#include "port_config.h"
#include "session_options.h"

/* The settings panel as data: its pages and rows, what is selected, what is
 * waiting to be applied, and where everything lies. Nothing here knows SDL or
 * the GPU, so every rule can be tested by feeding the model actions. */

typedef struct OverlayValues {
    int hdEnabled;
    int hdBusy;
    RagePortConfig config;
    PortSessionOptions session;
} OverlayValues;

typedef struct OverlaySetting {
    const char *label;
    const char *help;
    int count;
    const char *const *names;
    int (*get)(const OverlayValues *values);
    void (*set)(OverlayValues *values, int index);
    int slider;
} OverlaySetting;

enum {
    OVERLAY_PAGE_GRAPHICS = 0,
    OVERLAY_PAGE_CONTROLS,
    OVERLAY_PAGE_AUDIO,
    OVERLAY_PAGE_VIEW,
    OVERLAY_PAGE_MODS,
    OVERLAY_PAGE_DETAILS,
    OVERLAY_PAGE_GAMEPLAY,
    OVERLAY_PAGE_BINDINGS,
    OVERLAY_PAGE_ACCESSIBILITY,
    OVERLAY_PAGE_COUNT,
    /* Coalesce graphics changes while the player steps through values. */
    OVERLAY_APPLY_DELAY_MS = 300,
};

enum { OVERLAY_CATEGORY_COUNT = 8 };
extern const int g_OverlayCategories[OVERLAY_CATEGORY_COUNT];
const char *OverlayPageName(int page);
/* The settings of a page, or NULL for a page that does not exist. */
const OverlaySetting *OverlayPageSettings(int page, int *count);

typedef enum OverlayAction {
    OVERLAY_NONE = 0,
    OVERLAY_UP,
    OVERLAY_DOWN,
    OVERLAY_LEFT,
    OVERLAY_RIGHT,
    OVERLAY_PAGE_PREV,
    OVERLAY_PAGE_NEXT,
    OVERLAY_ACTIVATE,
    OVERLAY_CLOSE,
    OVERLAY_FOCUS_NEXT,
} OverlayAction;

enum { OVERLAY_RECORD_COURSES = 4, OVERLAY_RECORD_ROWS = 5 };
typedef struct OverlayRecordRow { char driver[9], time[16]; } OverlayRecordRow;
typedef struct OverlayCourseRecords {
    char courses[OVERLAY_RECORD_COURSES][40];
    OverlayRecordRow rows[2][2][OVERLAY_RECORD_COURSES][OVERLAY_RECORD_ROWS]; /* direction, lap, course, rank */
} OverlayCourseRecords;

typedef enum PauseChoice {
    PAUSE_RESUME, PAUSE_RESTART, PAUSE_OPTIONS, PAUSE_SETUP, PAUSE_MAIN, PAUSE_COUNT
} PauseChoice;
typedef enum PauseRaceAction {
    PAUSE_ACTION_NONE, PAUSE_ACTION_RESTART, PAUSE_ACTION_SETUP, PAUSE_ACTION_MAIN
} PauseRaceAction;

typedef struct OverlayModel {
    char recordMode[24];
    int courseRecordsOpen, recordCourse, recordReverse, recordLap;
    OverlayCourseRecords records;
    OverlayValues values, beforeReset;
    int resetUndo;
    int open;
    int page;
    int selected;
    int categoryFocus;
    int fromRaceSetup;
    int sliderDragging; /* captured row + 1, or zero */
    char settingsStatus[128];
    int dirty;         /* the panel needs repainting */
    int configPending; /* values.config differs from what the game runs */
    int sessionPending;
    unsigned changedAtMs;
    int packAction;
    char packStatus[160];
    int packDownloader; /* 0 hidden, 1 working, 2 complete, 3 failed */
    int packPercent, packCanCancel, packProgressKnown;
    unsigned packDownloadedBytes, packTotalBytes;
    char packPhase[48];
    int displayConfirm,displayChoice,displaySeconds,previousFullscreen;unsigned displayDeadline;
    int raceContext,pauseRoot,pauseChoice,pauseConfirm,raceAction;
    int showRecords,randomRace,canStartRace;
    int trophyCount,trophyPlace[11],trophyClears[11];
    int flushInput;    /* closed since the caller last asked */
} OverlayModel;

void OverlayModelOpen(OverlayModel *model, const RagePortConfig *config,
                      const PortSessionOptions *session);
void OverlayModelClose(OverlayModel *model);

void OverlayModelResetPage(OverlayModel *model, unsigned nowMs);

const OverlaySetting *OverlayModelSettings(const OverlayModel *model,int *count);
int OverlayModelSettingCount(const OverlayModel *model);
int OverlayModelRowCount(const OverlayModel *model);

void OverlayModelSetValue(OverlayModel *model,int row,int index,unsigned nowMs);
void OverlayModelSelect(OverlayModel *model, int row);
void OverlayModelSwitchPage(OverlayModel *model, int page);
void OverlayModelDo(OverlayModel *model, OverlayAction action,
                    unsigned nowMs);

typedef struct OverlayPending {
    int config;
    int session;
} OverlayPending;

/* What the caller should apply now. Session options are due at once; a
 * graphics change is due once it has been left alone for the delay, or when
 * the panel is closed. Returns, and forgets, what is due. */
OverlayPending OverlayModelTakePending(OverlayModel *model, unsigned nowMs);

/* Adopts the configuration the game ended up running. */
void OverlayModelAdopt(OverlayModel *model, const RagePortConfig *active);

int OverlayModelTakeClosed(OverlayModel *model);

typedef struct OverlayLayout {
    float scale;
    int x, y, w, h; /* the panel rectangle in window pixels */
} OverlayLayout;

#endif
