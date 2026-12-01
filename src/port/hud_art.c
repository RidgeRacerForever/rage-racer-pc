#include "hud_art.h"
#include "own_hud_png.inc"
#include "../../assets/ui/hud/runtime/regions.inc"
SDL_Surface *HudArtLoad(void){
 SDL_IOStream *stream=SDL_IOFromConstMem(s_hudPng,sizeof(s_hudPng));
 SDL_Surface *raw=stream?SDL_LoadPNG_IO(stream,true):NULL;if(!raw)return NULL;
 SDL_Surface *rgba=SDL_ConvertSurface(raw,SDL_PIXELFORMAT_RGBA32);SDL_DestroySurface(raw);return rgba;
}
const HudArtRegion *HudArtGet(int id){return id>=0&&id<HUD_ART_COUNT?&s_regions[id]:NULL;}
