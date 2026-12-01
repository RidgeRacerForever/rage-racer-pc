#include "game/car.h"
#include "game/menu_internal.h"
#include <stdio.h>
static MenuWidgets widgets;MenuWidgets *MenuWidgetState(void){return &widgets;}
s32 g_CarSwapFromIndex,g_CarSwapToIndex,g_MenuViewAngle,g_MenuViewAngleTarget,g_PlayerCarIndex;
static int ready=1,requests,sounds;static s32 requested;
s32 RequestCarModel(s32 car){requests++;requested=car;return ready;}
void PlaySoundCue(s32 cue){if(cue==8)sounds++;}
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(void){s32 shown=2;g_CarSwapToIndex=-1;CHECK(MenuCarViewSettled());MenuSpinToCar(&shown,2,6,1200000);CHECK(shown==6&&requested==6&&g_CarSwapFromIndex==2&&g_CarSwapToIndex==6);CHECK(g_MenuViewAngle==0&&g_MenuViewAngleTarget==0&&!MenuCarViewSettled()&&sounds==1);g_CarSwapToIndex=-1;ready=0;MenuSpinToCar(&shown,6,3,0);CHECK(shown==6&&g_CarSwapToIndex==-1);int old=requests;MenuSpinToCar(NULL,2,3,0);MenuSpinToCar(&shown,2,-1,0);MenuSpinToCar(&shown,2,GAME_CAR_COUNT,0);CHECK(requests==old);ready=1;g_PlayerCarIndex=1;MenuSpinBackToPlayerCar(6);CHECK(g_CarSwapFromIndex==6&&g_CarSwapToIndex==1&&g_MenuViewAngle==0);puts("Showroom: asset-ready swap, zero compulsory rotation and invalid request preservation passed");return 0;}
