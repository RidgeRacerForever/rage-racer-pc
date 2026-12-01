#include "r4_pack.h"
#include "disc_cue.h"
#include "disc_iso.h"
#include "disc_raw_file.h"
#include "platform_paths.h"
#include "runtime_config.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const releases[]={"SCES_017.06","SCUS_944.03","SLPS_018.00"};

static int storePath(char *out,size_t size) {
    const char *configured=RuntimeConfigGet("r4.store");
    if(configured)return SDL_strlcpy(out,configured,size)<size && out[0];
    return PlatformUserConfigPath("track-packs/R4",out,size);
}

static const char *recognizeDisc(const char *path) {
    char bin[4096];
    long offset=0;
    const char *extension=strrchr(path,'.');
    if(extension && !SDL_strcasecmp(extension,".cue")){
        if(!DiscCueResolveDataTrack(path,bin,sizeof(bin),&offset))return NULL;
        path=bin;
    }
    DiscRawFile raw={fopen(path,"rb"),offset};
    if(!raw.file)return NULL;
    DiscIsoReader iso;
    DiscIsoFile archive,config,exe;
    const char *release=NULL;
    if(DiscIsoOpen(&iso,DiscRawFileReadSector,&raw) && DiscIsoFindFile(&iso,"R4.BIN",&archive) &&
       archive.size>65536 && DiscIsoFindFile(&iso,"SYSTEM.CNF",&config) && config.size<2048){
        unsigned char bytes[2049]={0};
        if(DiscIsoReadUserSector(&iso,config.lba,bytes)){
            bytes[config.size]=0;
            for(size_t i=0;i<sizeof(releases)/sizeof(*releases);i++)
                if(strstr((char *)bytes,releases[i]) && DiscIsoFindFile(&iso,releases[i],&exe))release=releases[i];
        }
    }
    fclose(raw.file);
    return release;
}

int R4PackInstalled(HdPackState *state,char *error,size_t capacity) {
    char store[1400],path[1450];
    if(!storePath(store,sizeof(store)))return 0;
    snprintf(path,sizeof(path),"%s/r4-disc.txt",store);
    char id[16]={0};
    FILE *file=fopen(path,"rb");
    if(!file)return 0;
    size_t n=fread(id,1,sizeof(id),file);fclose(file);
    int recognized=0;
    for(size_t i=0;i<sizeof(releases)/sizeof(*releases);i++)
        if(n==strlen(releases[i]) && !memcmp(id,releases[i],n))recognized=1;
    return recognized && HdPackReadState(store,"PAL",state) && state->enabled &&
        HdPackMatchesId(state->directory,"r4-helter-skelter") && HdPackVerify(store,state,NULL,NULL,error,capacity);
}

int R4PackInstall(const char *disc,HdDownloadProgress progress,void *context,char *error,size_t capacity) {
    const char *release=disc?recognizeDisc(disc):NULL;
    if(!release){snprintf(error,capacity,"Choose a Ridge Racer Type 4 game disc (CUE or data BIN).");return 0;}
    char store[1400],path[1450],temp[1460];
    const char *server=RuntimeConfigGet("r4.server");
    HdPackState installed;
    if(!server && R4PackInstalled(&installed,error,capacity))return 1;
    if(!storePath(store,sizeof(store)) ||
       !HdDownloadInstallWithId(server?server:"https://rage-hd.polanka.ovh/r4",store,"PAL","r4-helter-skelter",progress,context,error,capacity))return 0;
    snprintf(path,sizeof(path),"%s/r4-disc.txt",store);
    snprintf(temp,sizeof(temp),"%s/r4-disc-%llu.tmp",store,(unsigned long long)SDL_GetPerformanceCounter());
    if(!SDL_SaveFile(temp,release,strlen(release)) || !SDL_RenamePath(temp,path)){
        SDL_RemovePath(temp);snprintf(error,capacity,"Cannot save R4 disc registration.");return 0;
    }
    return 1;
}
