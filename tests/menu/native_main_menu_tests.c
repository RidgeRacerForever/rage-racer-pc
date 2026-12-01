#include "console_ui.h"
#include "main_menu_ui.h"
#include "game/frontend_internal.h"
#include "game/menu.h"
#include "game/race.h"
#include "game/scene.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>
static Frontend s_frontend;
s32 g_SceneId;
s16 g_ExtraGrandPrixUnlocked;

const char *HostDiscImagePath(void){return "";}
const char *RuntimeConfigGet(const char *key){(void)key;return NULL;}
void OnlineSetDisc(const char *path){(void)path;}
void OnlineSetServer(const char *url){(void)url;}
void OnlineSetSpeedUnits(const char *units){(void)units;}
void OnlineOpen(void){}
void OnlineOpenLobby(void){}

Frontend *MenuFrontend(void) { return &s_frontend; }

#define CHECK(x) do { if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);return 1;} } while(0)
int main(void) {
    CHECK(SDL_Init(SDL_INIT_EVENTS));
    const int dimensions[][2]={{320,240},{960,720},{1280,720},{2560,720},{1920,1080}};
    for(unsigned d=0;d<sizeof(dimensions)/sizeof(dimensions[0]);d++){
        int w=dimensions[d][0],h=dimensions[d][1];
        for(int i=0;i<TITLE_MENU_ITEM_COUNT;i++){
            MainMenuRect r=MainMenuRow(w,h,i,1);
            CHECK(r.y>=0&&r.y+r.h<h);
            CHECK(MainMenuHit(w,h,r.x+r.w/2,r.y+r.h/2,1)==i);
            MainMenuRect locked=MainMenuRow(w,h,i,0);
            if(i==TITLE_MENU_EXTRA_GRAND_PRIX) CHECK(locked.h==0);
            else CHECK(MainMenuHit(w,h,locked.x+locked.w/2,locked.y+locked.h/2,0)==i);
        }
        CHECK(MainMenuHit(w,h,0,0,1)==-1);
    }
    CHECK(MoveTitleMenuSelection(TITLE_MENU_EXTRA_GRAND_PRIX,0,0)==TITLE_MENU_GRAND_PRIX);
    int current=0;
    for(int i=1;i<=TITLE_MENU_ITEM_COUNT;i++){
        current=MoveTitleMenuSelection(current,1,1);
        CHECK(current==i%TITLE_MENU_ITEM_COUNT);
    }
    CHECK(MoveTitleMenuSelection(TITLE_MENU_OPTIONS,1,0)==TITLE_MENU_QUIT);
    CHECK(MoveTitleMenuSelection(TITLE_MENU_GRAND_PRIX,-1,0)==TITLE_MENU_QUIT);
    g_SceneId=GAME_SCENE_FRONTEND;g_ExtraGrandPrixUnlocked=1;
    s_frontend.state=FRONTEND_STATE_MENU_INPUT;
    MainMenuRect r=MainMenuRow(1280,720,TITLE_MENU_QUIT,1);
    PortMainMenuPointer(1280,720,r.x+r.w/2,r.y+r.h/2,1);
    int selection=-1;
    CHECK(PortMainMenuTakeInput(&selection)==3&&selection==TITLE_MENU_QUIT);
    CHECK(PortMainMenuTakeInput(&selection)==0);
    PortMainMenuEdge(0);CHECK(PortMainMenuTakeInput(&selection)==1&&selection==0);
    PortMainMenuEdge(1);CHECK(PortMainMenuTakeInput(&selection)==1&&selection==TITLE_MENU_QUIT);
    s_frontend.quitDialog=1;
    PortMainMenuPointer(1280,720,r.x+10,r.y+10,1);CHECK(!PortMainMenuTakeInput(&selection));
    MainMenuRect confirm=MainMenuQuitButton(960,720,1);
    PortMainMenuPointer(960,720,confirm.x+5,confirm.y+5,1);
    PortMainMenuEdge(0);CHECK(PortMainMenuTakeInput(&selection)==3 && selection==1);
    s_frontend.quitDialog=0;
    s_frontend.state=FRONTEND_STATE_MENU_EXIT;
    PortMainMenuPointer(1280,720,r.x+r.w/2,r.y+r.h/2,1);
    CHECK(PortMainMenuTakeInput(&selection)==0);
    PortMainMenuRequestQuit();SDL_Event quit;CHECK(SDL_PollEvent(&quit)&&quit.type==SDL_EVENT_QUIT);
    OverlaySurface surface={0};MainMenuState state={1,1,TITLE_MENU_QUIT,1,1,0};
    CHECK(MainMenuPaint(&surface,1280,720,&state));
    CHECK(surface.pixels[3]==255); /* native screen owns its background */
    r=MainMenuRow(1280,720,TITLE_MENU_QUIT,1);
    unsigned char *p=surface.pixels+(((int)r.y-2)*surface.w+(int)r.x+5)*4;
    CHECK(p[0]==0xe6&&p[1]==0xc8&&p[2]==0x7e&&p[3]==255);
    CHECK(!strcmp(MainMenuLabel(TITLE_MENU_LOAD_SAVE),"Load / Save"));
    CHECK(!strcmp(MainMenuLabel(TITLE_MENU_OPTIONS),"Options"));
    CHECK(!strcmp(MainMenuLabel(TITLE_MENU_QUIT),"Quit"));
    state.extraUnlocked=0;
    CHECK(MainMenuPaint(&surface,1280,720,&state));
    /* Utility actions keep a stable position when Extra GP unlocks. */
    r=MainMenuRow(1280,720,TITLE_MENU_QUIT,0);
    p=surface.pixels+(((int)r.y-2)*surface.w+(int)r.x+5)*4;
    CHECK(p[0]==0xe6&&p[1]==0xc8&&p[2]==0x7e&&p[3]==255);
surface.rasterDensity=2;CHECK(MainMenuPaint(&surface,2560,1440,&state));
CHECK(surface.w==2560&&surface.h==1441);
ConsoleCanvas canvas;CHECK(ConsoleBegin(&canvas,&surface));
ConsoleClearRect(&canvas,(ConsoleRect){10,10,20,20});
CHECK(surface.pixels[((size_t)20*surface.w+20)*4+3]==0);
CHECK(surface.pixels[((size_t)19*surface.w+20)*4+3]==255);
ConsoleRectFill(&canvas,(ConsoleRect){10,10,1,1},0xffffff,255);
CHECK(surface.pixels[((size_t)21*surface.w+21)*4]==255);
CHECK(ConsoleRasterDensity(3840,2160)==3&&ConsoleRasterDensity(1920,1080)==2);
OverlaySurfaceRelease(&surface);

    puts("Native menu: all rows, pointer routing, navigation, quit and text rendering passed");
    return 0;
}
