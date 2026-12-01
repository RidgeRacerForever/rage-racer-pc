#ifndef RAGE_ONLINE_MODEL_H
#define RAGE_ONLINE_MODEL_H
#include <stddef.h>
#include <stdint.h>
enum { ONLINE_ROOMS=64, ONLINE_PLAYERS=12, ONLINE_MEMBERS=24, ONLINE_ROWS=ONLINE_MEMBERS+2, ONLINE_CHAT_LINES=32 };
typedef enum OnlineAction {
    OA_NONE,OA_BACK,OA_SERVER,OA_NAME,OA_PASSWORD,OA_GUEST,OA_LOGIN,OA_REGISTER,
    OA_QUICK_ROOM,OA_JOIN,OA_COURSE,OA_CLASS,OA_LAPS,OA_REVERSE,OA_RIVALS,
    OA_CAR,OA_GEARBOX,OA_READY,OA_START,OA_LEAVE_ROOM,OA_LEAVE_RACE,
    OA_RESUME,OA_PLAYERS,OA_WATCH,OA_CHAT,OA_NEXT_ROOMS,OA_SETTINGS,
    OA_SPECTATOR,OA_MAX_PLAYERS,
    OA_ARCADE,OA_LEAVE_ARCADE,OA_ARCADE_LOBBY,OA_ARCADE_CAR,OA_ARCADE_VOTE,OA_OPEN_CHAT,OA_CHAT_SCROLL,
    OA_PROFILE_OPTIONS,OA_ACCOUNT,OA_CONNECTION,OA_ARCADE_CLASS_VOTE,OA_ROOM_SETTINGS,OA_PREFERRED_CAR,OA_DRIVER_SETUP,OA_ASK_LEAVE,OA_JOIN_BY_CODE,OA_CODE_INPUT,OA_CODE_SUBMIT,OA_RULES_DONE,OA_BROWSE_MODEL,OA_CUSTOMIZE,OA_PALETTE,OA_PAINT_BODY,OA_PAINT_ACCENT,OA_TIRE_BALANCE,OA_FACTORY,OA_APPLY_PAINT,OA_RESULT_SETUP,OA_MAIN_MENU,OA_REPLAY
} OnlineAction;
typedef enum OnlineScreen { OS_PROFILE,OS_CONNECTING,OS_ROOMS,OS_ROOM,OS_RACE,OS_RESULTS,OS_PLAYERS,OS_ARCADE,OS_CHAT,OS_PROFILE_OPTIONS,OS_ACCOUNT,OS_CONNECTION,OS_ROOM_SETTINGS,OS_DRIVER_SETUP,OS_CONFIRM_LEAVE,OS_JOIN_CODE } OnlineScreen;
typedef struct OnlineRow {char label[96],value[256],detail[96];OnlineAction action;int argument,enabled,editable,spectatorOnly;} OnlineRow;
typedef struct OnlineParticipant {char name[48],car[48];int ready,local,spectator,online,ping,host;} OnlineParticipant;
typedef struct OnlineChatMessage {char from[96],text[608];} OnlineChatMessage;
typedef struct OnlineView {
    OnlineParticipant participants[ONLINE_PLAYERS];int participantCount,hiddenSpectators,cpuCount,roomDrivers,roomCapacity;
    OnlineScreen screen;int active,racing,panel,selected,count,editing,textSelected,localSeat,userId,roomClass;
    int garageRatings[4],garageTire,garageGrade,garageManual;char garageMaker[32];
    int customizing,openPalette,setupChanged,paint[2];unsigned swatches[18];
    int hasGarageCar,raceReady,finishing,lobbyCodes,rulesFirst;
    char lobbyCode[7],resultEvent[96];
    char title[96],subtitle[160],status[256];OnlineRow rows[ONLINE_ROWS];
    int32_t hud[16];
    int replaying,resultDrivers,localResultNumber; /* One-based row in the final classification, zero for spectators. */
    int arcade,arcadeEpoch,nextRaceSeconds,nextCourse,nextClass,lateJoin,takeoverSeconds;
    int fastTransport,chatCount,chatOffset;
    /* Up to 200 UTF-16 units of chat plus the sender. */
    OnlineChatMessage messages[ONLINE_CHAT_LINES];
    char notification[256];
} OnlineView;
static inline int OnlineViewJoining(const OnlineView *v){
    return v->racing && !v->finishing && (!v->raceReady || (v->arcade && v->localSeat<0));
}
static inline int OnlineViewStarting(const OnlineView *v){
    return v->racing&&v->raceReady&&!v->finishing&&!v->lateJoin&&v->hud[0]==1;
}
struct RenderWorld;
void OnlineSetTrackProvider(int (*has)(uint32_t), int (*add)(struct RenderWorld *,uint32_t,int));
void OnlineSetDisc(const char *path);
void OnlineSetServer(const char *url);
void OnlineSetSpeedUnits(const char *units);
int OnlineGarageVariant(void);
int OnlineGaragePaint(int *first,int *second);
void OnlineGarageAngles(float *yaw,float *pitch);
void OnlineGarageDrag(float dx,float dy);
const OnlineView *OnlineViewState(void);
void OnlineActionDo(OnlineAction action,int argument,int direction);
void OnlineSelect(int row);
int OnlineBrowserMove(const OnlineView *v,int horizontal,int direction);
int OnlineNextRow(const OnlineView *v, int direction);
void OnlineText(const char *utf8);
void OnlineBackspace(void);
void OnlineSelectText(void);
void OnlineFinishEditing(void);
void OnlineCancelEditing(void);
void OnlinePauseMenu(void);
void OnlineSetInput(int held,int stick,int throttle,int brake,int analog);
void OnlineSetDriverInput(int held,const int32_t words[8]);
int OnlineForceFeedback(int32_t values[8]);
void OnlineEffectsVolume(float gain);
void OnlineSetCarLightsEnabled(int enabled);
#endif
