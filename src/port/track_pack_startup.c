#include "track_pack_startup.h"
#include "game/car_track_internal.h"
#include "render/road_surface.h"
#include "rage/track_asset_identity.h"
#include "hd_download.h"
#include "r4_pack.h"
#include "hd_pack_ui.h"
#include "mod_assets.h"
#include "modern/modern_assets.h"
#include "platform_paths.h"
#include "rage/render_world_game.h"
#include "runtime_config.h"
#ifndef __ANDROID__
#include "online/model.h"
#include "online/core_api.h"
#endif
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef RAGE_TRACK_PACK_ORIGIN
#define RAGE_TRACK_PACK_ORIGIN "https://rage-hd.polanka.ovh/tracks"
#endif

static unsigned long long roadHits,roadMisses,spanHits,spanMisses;
static int traceContact;
static void LogRoadContact(void){
    fprintf(stderr,"rage-port: mesh contacts %llu hits %llu misses, width samples %llu hits %llu misses\n",
            roadHits,roadMisses,spanHits,spanMisses);
}

static int SampleMountedRoad(s32 x,s32 z,s32 referenceY,s32 *height,s32 *dx,s32 *dz) {
    int found=RoadGameHeight(ModernAssetsRoadMesh(TrackAssetIdentityResolve(0)),x,z,referenceY,height,dx,dz);
    if(traceContact){if(found)roadHits++;else roadMisses++;}
    return found;
}
static int SampleMountedWidths(s32 x,s32 z,s32 referenceY,s32 lateral,s32 heading,s16 *left,s16 *right) {
    int found=RoadGameWidths(ModernAssetsRoadMesh(TrackAssetIdentityResolve(0)),x,z,referenceY,lateral,
                          rsin(heading),rcos(heading),left,right);
    if(traceContact){if(found)spanHits++;else spanMisses++;}
    return found;
}

static int MountR4(void) {
    static char mountedHash[65];
    HdPackState state;
    char error[160]={0};
    if(!R4PackInstalled(&state,error,sizeof(error)))return 0;
    if(mountedHash[0])return !strcmp(mountedHash,state.hash);
    RageModManifest *manifest=HdPackReadManifest(state.directory);
    if(!ModernAssetsMountR4Pack(manifest,state.directory)){free(manifest);return 0;}
    ModAssetsRegisterR4(state.directory);
    SDL_strlcpy(mountedHash,state.hash,sizeof(mountedHash));
    fprintf(stderr,"rage-port: mounted R4 Helter Skelter %s\n",state.version);
    return 1;
}

int TrackPackStart(const char *region,char *error,size_t capacity) {
    const char *server=RuntimeConfigGet("tracks.server");
    const char *store=RuntimeConfigGet("tracks.store");
    char directory[1400];
    if (!server) server=RAGE_TRACK_PACK_ORIGIN;
    if (!region) return 0;
    /* The model edition is independent of the gameplay disc. All 22 road
     * and placement blocks match across PAL, NTSC-U and NTSC-J. */
    const char *edition="PAL";
    if (!store) {
        if (!PlatformUserConfigPath("track-packs/PAL",directory,sizeof(directory))) return 0;
        store=directory;
    }
    HdPackState state;
    int mounted=0;
    for(int attempt=0;attempt<2;attempt++){
        if(attempt){
            if(!*server){
                snprintf(error,capacity,"No usable Rage Racer track pack is installed and track downloads are disabled.");
                return 0;
            }
            char detail[256]={0};
            if(!HdDownloadInstallWithId(server,store,edition,"rage-track-models",NULL,NULL,detail,sizeof(detail))){
                snprintf(error,capacity,"Could not install the Rage Racer track pack from %s. %s",server,detail);
                return 0;
            }
        }
        if(!HdPackReadState(store,edition,&state) || !HdPackVerify(store,&state,NULL,NULL,error,capacity))continue;
        RageModManifest *manifest=HdPackReadManifest(state.directory);
        mounted=ModernAssetsMountTrackPack(manifest,state.directory);
        if(mounted)break;
        free(manifest);
    }
    if(!mounted){
        snprintf(error,capacity,"A track model pack with drivable road geometry is required.");
        return 0;
    }
    HdPackUiSetR4Mount(MountR4);
    const char *disc=RuntimeConfigGet("r4.disc");
    if(disc && *disc && !R4PackInstall(disc,NULL,NULL,error,capacity))return 0;
    MountR4();
    traceContact=RuntimeConfigEnabled("diagnostics.road_contact");
    if(traceContact)atexit(LogRoadContact);
    SetCarRoadSampler(SampleMountedRoad,SampleMountedWidths);
    GameRenderWorldSetTrackProvider(ModernAssetsTrackChunks);
#ifndef __ANDROID__
    on_set_road_provider(ModernAssetsRoadMesh);
    OnlineSetTrackProvider(GameRenderWorldHasTrackModel,GameRenderWorldAddTrackModel);
#endif
    fprintf(stderr,"rage-port: mounted external track pack %s (%s)\n",state.version,region);
    return 1;
}
