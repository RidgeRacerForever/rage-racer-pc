/* Deterministic own UI atlas assembly. No generated/car/disc image input. */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>
int main(int argc,char **argv){
    if(argc!=4){fprintf(stderr,"usage: rage-menu-art-build WIREFRAME RANK_DIRECTORY OUTPUT.png\n");return 2;}
    SDL_Surface *atlas=SDL_CreateSurface(2048,1024,SDL_PIXELFORMAT_RGBA32);if(!atlas)return 1;
    SDL_ClearSurface(atlas,0,0,0,0);int ok=1;
    for(int id=0;id<=12&&ok;id++){
        char file[1600];SDL_Rect dst;
        if(!id){snprintf(file,sizeof(file),"%s",argv[1]);dst=(SDL_Rect){1536,0,512,768};}
        else{const char *suffix=id==1?"st-v3":id==2?"nd-v3":id==3?"rd-v3":"th-v2";snprintf(file,sizeof(file),"%s/race-results-%d%s.png",argv[2],id,suffix);dst=(SDL_Rect){((id-1)%3)*512,((id-1)/3)*256,512,256};}
        SDL_IOStream *io=SDL_IOFromFile(file,"rb");SDL_Surface *src=io?SDL_LoadPNG_IO(io,true):NULL;
        if(!src){fprintf(stderr,"%s: %s\n",file,SDL_GetError());ok=0;break;}
        SDL_SetSurfaceBlendMode(src,SDL_BLENDMODE_NONE);
        ok=SDL_BlitSurfaceScaled(src,NULL,atlas,&dst,SDL_SCALEMODE_LINEAR);SDL_DestroySurface(src);
    }
    if(ok)ok=SDL_SavePNG(atlas,argv[3]);if(!ok)fprintf(stderr,"%s\n",SDL_GetError());SDL_DestroySurface(atlas);return ok?0:1;
}
