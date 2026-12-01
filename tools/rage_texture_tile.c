/* Register an authored texture tile to an existing native UV repeat period. */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>

static int Number(const char *s, int low, int high, int *value) {
    char *end; errno=0;
    long n=strtol(s,&end,10);
    if (errno || !*s || *end || n<low || n>high) return 0;
    *value=(int)n; return 1;
}
static int Patch(int argc, char **argv) {
    int scale,ok=0,patches=(argc-5)/5;
    if (argc<10 || (argc-5)%5 || !Number(argv[4],1,16,&scale)) return 2;
    SDL_Surface *input=SDL_LoadPNG(argv[2]), *source=NULL, *out=NULL;
    unsigned char *changed=NULL;
    if (!input) goto done;
    source=SDL_ConvertSurface(input,SDL_PIXELFORMAT_RGBA32);
    if (!source || source->w>4096/scale || source->h>4096/scale) goto done;
    changed=calloc((size_t)source->w*source->h,1);
    out=SDL_CreateSurface(source->w*scale,source->h*scale,SDL_PIXELFORMAT_RGBA32);
    if (!changed || !out || !SDL_SetSurfaceBlendMode(source,SDL_BLENDMODE_NONE) ||
        !SDL_BlitSurfaceScaled(source,NULL,out,NULL,SDL_SCALEMODE_NEAREST)) goto done;
    for (int i=0;i<patches;++i) {
        int at=5+i*5,x,y,w,h;
        if (!Number(argv[at+1],0,source->w-1,&x) || !Number(argv[at+2],0,source->h-1,&y) ||
            !Number(argv[at+3],1,source->w-x,&w) || !Number(argv[at+4],1,source->h-y,&h)) goto done;
        SDL_Surface *patch=SDL_LoadPNG(argv[at]);
        SDL_Rect rect={x*scale,y*scale,w*scale,h*scale};
        int copied=patch && SDL_SetSurfaceBlendMode(patch,SDL_BLENDMODE_NONE) &&
            SDL_BlitSurfaceScaled(patch,NULL,out,&rect,SDL_SCALEMODE_LINEAR);
        SDL_DestroySurface(patch);
        if (!copied) goto done;
        for (int py=y;py<y+h;++py) memset(changed+(size_t)py*source->w+x,1,(size_t)w);
    }
    size_t protected=0;
    for (int y=0;y<out->h;++y) for (int x=0;x<out->w;++x) {
        int sx=x/scale,sy=y/scale;
        if (changed[(size_t)sy*source->w+sx]) continue;
        const unsigned char *a=(const unsigned char *)source->pixels+sy*source->pitch+sx*4;
        const unsigned char *b=(const unsigned char *)out->pixels+y*out->pitch+x*4;
        if (memcmp(a,b,4)) goto done;
        ++protected;
    }
    ok=SDL_SavePNG(out,argv[3]);
    if (ok) printf("{\"width\":%d,\"height\":%d,\"scale\":%d,\"patches\":%d,\"protectedPixels\":%zu,\"protectedPixelsUnchanged\":true}\n",
        out->w,out->h,scale,patches,protected);
done:
    if (!ok) fprintf(stderr,"atlas patch failed: %s\n",SDL_GetError());
    SDL_DestroySurface(out); SDL_DestroySurface(source); SDL_DestroySurface(input); free(changed);
    return ok?0:1;
}
int main(int argc, char **argv) {
    if (argc>1 && !strcmp(argv[1],"--patch")) return Patch(argc,argv);
    if (argc!=7 && argc!=11) {
        fprintf(stderr,"usage: rage-texture-tile INPUT.png OUTPUT.png TILE_W TILE_H COLUMNS ROWS [CROP_X CROP_Y CROP_W CROP_H]\n");
        return 2;
    }
    int w,h,columns,rows,ok=0;
    if (!Number(argv[3],1,2048,&w) || !Number(argv[4],1,2048,&h) ||
        !Number(argv[5],1,256,&columns) || !Number(argv[6],1,256,&rows) ||
        w*columns>4096 || h*rows>4096) return 2;
    SDL_Surface *source=SDL_LoadPNG(argv[1]), *tile=NULL, *page=NULL;
    if (!source) goto done;
    SDL_Rect crop={0,0,source->w,source->h};
    if (argc==11 && (!Number(argv[7],0,source->w-1,&crop.x) ||
        !Number(argv[8],0,source->h-1,&crop.y) ||
        !Number(argv[9],1,source->w-crop.x,&crop.w) ||
        !Number(argv[10],1,source->h-crop.y,&crop.h))) goto done;
    tile=SDL_CreateSurface(w,h,SDL_PIXELFORMAT_RGBA32);
    page=SDL_CreateSurface(w*columns,h*rows,SDL_PIXELFORMAT_RGBA32);
    if (!tile || !page || !SDL_SetSurfaceBlendMode(source,SDL_BLENDMODE_NONE) ||
        !SDL_BlitSurfaceScaled(source,&crop,tile,NULL,SDL_SCALEMODE_LINEAR) ||
        !SDL_SetSurfaceBlendMode(tile,SDL_BLENDMODE_NONE)) goto done;
    for (int y=0;y<rows;++y) for (int x=0;x<columns;++x) {
        SDL_Rect rect={x*w,y*h,w,h};
        if (!SDL_BlitSurface(tile,NULL,page,&rect)) goto done;
    }
    /* Authoring output must remain opaque; windows are dark surface artwork. */
    for (int y=0;y<page->h;++y) {
        unsigned char *p=(unsigned char *)page->pixels+y*page->pitch;
        for (int x=0;x<page->w;++x) p[x*4+3]=255;
    }
    ok=SDL_SavePNG(page,argv[2]);
    if (ok) printf("{\"width\":%d,\"height\":%d,\"tile\":[%d,%d],\"repeat\":[%d,%d],\"crop\":[%d,%d,%d,%d]}\n",
        page->w,page->h,w,h,columns,rows,crop.x,crop.y,crop.w,crop.h);
done:
    if (!ok) fprintf(stderr,"texture registration failed: %s\n",SDL_GetError());
    SDL_DestroySurface(page); SDL_DestroySurface(tile); SDL_DestroySurface(source);
    return ok?0:1;
}
