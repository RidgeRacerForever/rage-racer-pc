/* Native browsing swaps only at the asset-ready boundary. Presentation no
 * longer forces a full carousel revolution before another selection. */
#include "game/asset.h"
#include "game/audio.h"
#include "game/menu.h"
#include "game/menu_internal.h"
int MenuCarViewSettled(void){return g_CarSwapToIndex<0;}
void MenuSpinToCar(s32 *shownCar,s32 fromIndex,s32 toIndex,s32 newTarget){
    (void)newTarget;if(!shownCar||(u32)toIndex>=GAME_CAR_COUNT)return;
    if(!RequestCarModel(toIndex))return;
    PlaySoundCue(8);*shownCar=toIndex;g_CarSwapFromIndex=fromIndex;g_CarSwapToIndex=toIndex;
    g_MenuViewAngle=g_MenuViewAngleTarget=0;MenuWidgetState()->lowerAltPanelStep=-1;
}
void MenuSpinBackToPlayerCar(s32 shownCar){
    if((u32)g_PlayerCarIndex>=GAME_CAR_COUNT)return;
    s32 selected=g_PlayerCarIndex;MenuSpinToCar(&selected,shownCar,g_PlayerCarIndex,0);
}
