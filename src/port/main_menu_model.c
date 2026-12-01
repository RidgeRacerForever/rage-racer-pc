#include "main_menu_ui.h"
#include <math.h>
#include "console_settings.h"

static MainMenuCar displayCar={24,"AGE","Pegase",TITLE_CAR_USE_GARAGE_PAINT,TITLE_CAR_USE_GARAGE_PAINT};
const MainMenuCar *MainMenuDisplayCar(void){return &displayCar;}
void MainMenuRememberCar(MainMenuCar car){displayCar=car;}

/* One ordered list shared by rendering, pointer hit testing and navigation. */
static const char *const s_labels[TITLE_MENU_ITEM_COUNT] = {
    "Grand Prix", "Extra Grand Prix", "Time Attack", "Custom Race", "Duel",
#ifndef __ANDROID__
    "Online",
#endif
    "Records", "Load / Save", "Options", "Quit"
};
const char *MainMenuLabel(int item) {
    return item >= 0 && item < TITLE_MENU_ITEM_COUNT ? s_labels[item] : "";
}
MainMenuRect MainMenuRow(int width, int height, int item, int extraUnlocked) {
    if (item == TITLE_MENU_EXTRA_GRAND_PRIX && !extraUnlocked)
        return (MainMenuRect){0};
    int rowIndex = item - (!extraUnlocked && item > TITLE_MENU_EXTRA_GRAND_PRIX);
    float scale = fminf(width / 1280.0f, height / 720.0f);
    float offsetX = (width - 1280 * scale) * 0.5f, offsetY = (height - 720 * scale) * 0.5f;
    int utility=item>=TITLE_MENU_RECORDS;
    float x=utility?58+(item-TITLE_MENU_RECORDS)*140.0f:58;
    float y=utility?633:224+rowIndex*60.0f;
    MainMenuRect r={offsetX+x*scale,offsetY+y*scale,(utility?130:325)*scale,(utility?43:52)*scale};
    return r;
}
MainMenuRect MainMenuQuitButton(int width,int height,int choice){
    ConsoleRect box=PauseConfirmButton(choice);
    float scale=fminf(width/1280.f,height/720.f);
    return (MainMenuRect){(width-1280*scale)*.5f+box.x*scale,(height-720*scale)*.5f+box.y*scale,box.w*scale,box.h*scale};
}
int MainMenuHit(int width, int height, float x, float y, int extraUnlocked) {
    if (width <= 0 || height <= 0) return -1;
    for (int i = 0; i < TITLE_MENU_ITEM_COUNT; i++) {
        MainMenuRect r = MainMenuRow(width, height, i, extraUnlocked);
        if (i == TITLE_MENU_EXTRA_GRAND_PRIX && !extraUnlocked) continue;
        if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) return i;
    }
    return -1;
}
