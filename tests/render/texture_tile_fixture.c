#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>
static const unsigned char pixels[4][4]={{12,34,56,255},{78,90,12,0},
                                       {120,130,140,128},{200,210,220,255}};
static const unsigned char patch[4]={240,15,30,255};
int main(int argc,char **argv) {
    if (argc!=3) return 2;
    char *base=NULL,*insert=NULL,*result=NULL;
    SDL_asprintf(&base,"%s/base.png",argv[1]);
    SDL_asprintf(&insert,"%s/patch.png",argv[1]);
    SDL_asprintf(&result,"%s/out.png",argv[1]);
    if (!base||!insert||!result) return 1;
    int ok=0;
    if (!strcmp(argv[2],"create")) {
        SDL_Surface *a=SDL_CreateSurfaceFrom(2,2,SDL_PIXELFORMAT_RGBA32,(void *)pixels,8);
        SDL_Surface *b=SDL_CreateSurfaceFrom(1,1,SDL_PIXELFORMAT_RGBA32,(void *)patch,4);
        ok=a&&b&&SDL_SavePNG(a,base)&&SDL_SavePNG(b,insert);
        SDL_DestroySurface(a);SDL_DestroySurface(b);
    } else {
        SDL_Surface *raw=SDL_LoadPNG(result);
        SDL_Surface *s=raw?SDL_ConvertSurface(raw,SDL_PIXELFORMAT_RGBA32):NULL;
        ok=s&&s->w==4&&s->h==4;
        if (ok) for(int y=0;y<4;y++)for(int x=0;x<4;x++) {
            const unsigned char *expected=(x<2&&y<2)?patch:pixels[(y/2)*2+x/2];
            const unsigned char *actual=(const unsigned char *)s->pixels+y*s->pitch+x*4;
            if(memcmp(actual,expected,4))ok=0;
        }
        SDL_DestroySurface(s);SDL_DestroySurface(raw);
    }
    SDL_free(base);SDL_free(insert);SDL_free(result);
    return ok?0:1;
}
