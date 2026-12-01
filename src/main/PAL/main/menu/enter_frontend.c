#include "game/cd.h"
#include "game/asset.h"
#include <psyz/audio.h>
#include "game/audio.h"
#include "game/frontend_internal.h"
#include "game/menu.h"
#include "game/race.h"

/* Scene 2: reset title/menu state, then hand over to UpdateFrontend. */
void EnterFrontend(void) {
    Frontend *frontend = MenuFrontend();

    StopCdAudio();
    SetDispMask(0);
    CloseLoadedAudioSlots();
    /* The native menu can return here without the old sequence fade states. */
    Psyz_PcmMusicStop();
    ResetTrackTextureSwap();
    UploadLoadBufferImage();

    g_FrameSyncThreshold = 0x80;
    g_SceneId = 4;
    g_SceneTimer = 0;
    RefreshClassWinState();
    s32 selection=frontend->selection;
    if((u32)selection>=TITLE_MENU_ITEM_COUNT ||
       (selection==TITLE_MENU_EXTRA_GRAND_PRIX && !g_ExtraGrandPrixUnlocked))
        selection=TITLE_MENU_GRAND_PRIX;
    *frontend = (Frontend){
        .selection = selection,
        .state = FRONTEND_STATE_MENU_OPENING,
        .attractTimer = -1,
    };

    SetDefaultReverbDepth();
}
