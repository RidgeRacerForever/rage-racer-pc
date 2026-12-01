#ifndef RAGE_MENU_CONSOLE_H
#define RAGE_MENU_CONSOLE_H
#include "console_ui.h"
#include "game/scene.h"
static inline int ResultStudioScene(int scene){
    return scene==GAME_SCENE_PRIZE || scene==GAME_SCENE_RECORD_ENTRY || scene==GAME_SCENE_LOST_RACE;
}
static inline int MenuStudioScene(int scene){
    return scene==GAME_SCENE_FRONTEND || scene==GAME_SCENE_MENU || ResultStudioScene(scene);
}
const char *PortMenuModeName(void);
const char *PortGarageMakerName(int model);
int PortMenuConsoleActive(void);
int PortMenuConsoleNameActive(void);
void PortMenuConsoleText(const char *text);
/* Called after pad sampling, before the game's menu state machine. */
void PortMenuConsoleMapPad(void);
void PortMenuConsoleBeforeUpdate(uint64_t nowMs);
void PortMenuConsoleReturnToGarage(void);
/* Coordinates in the shared 1280x720 design space. */
void PortMenuConsolePointer(float x,float y,int click);
void PortMenuConsoleBack(void);
void PortMenuConsoleCycleSection(int direction);
void PortMenuConsoleRotate(float dx);
void PortMenuConsoleDrag(float dx,float dy);
void PortMenuConsoleDragEnd(void);
static inline ConsoleRect MenuDialogRect(void){return (ConsoleRect){400,247,480,226};}
static inline ConsoleRect MenuNameDialogRect(void){return (ConsoleRect){400,238,480,244};}
ConsoleRect PortMenuConsoleDialogBounds(void);
int PortMenuConsoleDialogActive(void);
ConsoleRect PortMenuConsoleDrawerRect(void);
int PortMenuConsoleSection(void);
unsigned PortMenuConsolePresentationKey(void);
int PortMenuConsolePaint(OverlaySurface *surface);
/* The selected diorama/car is rendered by the existing game, without its
 * old 2D chrome, inside this rectangle. Zero when no preview is needed. */
void PortMenuConsoleSetPreviewReady(int ready);
int PortMenuConsolePreview(float rect[4]);
int PortMenuConsoleCoursePreview(void);
unsigned PortMenuConsoleRevision(void);
void PortMenuConsoleReadRecords(OverlayCourseRecords *out);
int PortMenuConsoleTrophies(int place[11],int clears[11]);
void PortMenuConsoleRandomRace(void);
int PortMenuConsoleRaceContext(void);
void PortMenuConsoleRaceAction(int action);
#endif
