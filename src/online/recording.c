#include "recording.h"
#include <stdio.h>
#ifdef _WIN32
#include <windows.h>
#elif defined(__ANDROID__)
#include <SDL3/SDL.h>
#include <unistd.h>
#include <stdlib.h>
#endif

/* Only the current race is retained. Keep checkpoints off the game's heap. */
static FILE *file;
static unsigned frames;
static uint32_t frameSize;

void OnlineRecordingClose(void){
    if(file)fclose(file);
    file=NULL;frames=frameSize=0;
}

void OnlineRecordingOpen(void){
    OnlineRecordingClose();
#ifdef _WIN32
    wchar_t dir[MAX_PATH+1],path[MAX_PATH+1];
    DWORD length=GetTempPathW(MAX_PATH,dir);
    if(length && length<MAX_PATH && GetTempFileNameW(dir,L"rrp",0,path)){
        file=_wfopen(path,L"w+bD");
        if(!file)DeleteFileW(path);
    }
#elif defined(__ANDROID__)
    char *dir=SDL_GetPrefPath("Rage Racer","Replay");
    if(dir){
        char *path=NULL;
        if(SDL_asprintf(&path,"%srecording-XXXXXX",dir)>=0){
            int fd=mkstemp(path);
            if(fd>=0){unlink(path);file=fdopen(fd,"w+b");if(!file)close(fd);}
            SDL_free(path);
        }
        SDL_free(dir);
    }
#else
    file=tmpfile();
#endif
}

void OnlineRecordingAppend(uint32_t tick,const uint8_t *frame,size_t size){
    if(!file)return;
    if(!frames)frameSize=(uint32_t)size;
    if(size!=frameSize || fwrite(&tick,sizeof(tick),1,file)!=1 || fwrite(frame,1,size,file)!=size){
        OnlineRecordingClose();
        return;
    }
    ++frames;
}
int OnlineRecordingReady(void){return frames>=2;}
int OnlineRecordingRewind(void){return OnlineRecordingReady() && fseek(file,0,SEEK_SET)==0;}
int OnlineRecordingRead(uint32_t *tick,uint8_t *frame,size_t capacity){
    if(!file || frameSize>capacity || fread(tick,sizeof(*tick),1,file)!=1 ||
       fread(frame,1,frameSize,file)!=frameSize)return 0;
    return (int)frameSize;
}
