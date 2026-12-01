#include "menu_art.h"
#include <SDL3/SDL.h>
#include "own_menu_png.inc"
static SDL_Surface *s_art;
const uint8_t *MenuArtPixels(int id,int *x,int *y,int *w,int *h,int *stride){
    if(id<0||id>12)return NULL;
    if(!s_art){SDL_Surface *raw=SDL_LoadPNG_IO(SDL_IOFromConstMem(s_menuArtPng,sizeof(s_menuArtPng)),true);if(!raw)return NULL;s_art=SDL_ConvertSurface(raw,SDL_PIXELFORMAT_RGBA32);SDL_DestroySurface(raw);if(!s_art)return NULL;}
    *x=id?((id-1)%3)*512:1536;*y=id?((id-1)/3)*256:0;*w=512;*h=id?256:768;*stride=s_art->pitch;return s_art->pixels;
}
