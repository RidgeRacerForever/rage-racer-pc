#ifndef RAGE_MAIN_MENU_UI_H
#define RAGE_MAIN_MENU_UI_H
#include "overlay_raster.h"
#include "rage/title_menu.h"

typedef struct MainMenuState {
    int active, interactive, selected, extraUnlocked;
    float opacity;
    int quitDialog;
} MainMenuState;
enum { TITLE_CAR_USE_GARAGE_PAINT=-2 };
typedef struct MainMenuCar {
    unsigned bank;
    const char *maker, *name;
    int bodyColour, accentColour;
} MainMenuCar;
const MainMenuCar *MainMenuDisplayCar(void);
void MainMenuRememberCar(MainMenuCar car);
typedef struct MainMenuRect { float x, y, w, h; } MainMenuRect;
static inline MainMenuRect MainMenuStudioRect(void) { return (MainMenuRect){385,142,851,425}; }
const char *MainMenuLabel(int item);
MainMenuRect MainMenuRow(int width, int height, int item, int extraUnlocked);
MainMenuRect MainMenuQuitButton(int width,int height,int choice);
int MainMenuHit(int width, int height, float x, float y, int extraUnlocked);
void MainMenuSetLogo(const unsigned char *rgba,int width,int height);
int MainMenuPaint(OverlaySurface *surface, int width, int height,
                  const MainMenuState *state);
MainMenuState PortMainMenuState(void);
void PortMainMenuPointer(int width, int height, float x, float y, int click);
void PortMainMenuEdge(int last);
/* Bits: 1 selection changed, 2 activate. Input is consumed once. */
int PortMainMenuTakeInput(int *selection);
void PortMainMenuRequestQuit(void);
void PortMainMenuRequestOnline(void);
#endif
