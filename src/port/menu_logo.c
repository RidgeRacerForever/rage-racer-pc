#include "menu_logo.h"
#include "game/menu.h"
#include "game/scene.h"
#include "game/state.h"
#include "psyq/gpu.h"
#include <stdint.h>
static unsigned char rgba[256*176*4];
static int ready;
static void Put(int x,int y,uint16_t color){
    if(x<0||x>=256||y<0||y>=176)return;unsigned char *p=rgba+(y*256+x)*4;
    p[0]=(unsigned char)((color&31)*255/31);p[1]=(unsigned char)(((color>>5)&31)*255/31);p[2]=(unsigned char)(((color>>10)&31)*255/31);p[3]=color?255:0;
}
/* The two mirrored crest tiles have a dark matte which touches the top
 * edge between the wings. Atlas padding can disconnect it from the corners. */
static void ClearMattePixel(int at, uint8_t *seen, uint16_t *queue, int *tail) {
    if (seen[at]) return;
    seen[at] = 1;
    unsigned char *p = rgba + at * 4;
    unsigned brightest = p[0] > p[1] ? p[0] : p[1];
    if (p[2] > brightest) brightest = p[2];
    unsigned threshold = at < 256 * 136 ? 48 : 0;
    if (brightest > threshold) return;
    p[3] = 0;
    queue[(*tail)++] = (uint16_t)at;
}

static void RemoveExteriorMatte(void) {
    enum { width = 256, height = 176 };
    uint8_t seen[width * height] = {0};
    uint16_t queue[width * height];
    int tail = 0;
    for (int x = 0; x < width; ++x) {
        ClearMattePixel(x, seen, queue, &tail);
        ClearMattePixel((height - 1) * width + x, seen, queue, &tail);
    }
    for (int y = 1; y < height - 1; ++y) {
        ClearMattePixel(y * width, seen, queue, &tail);
        ClearMattePixel(y * width + width - 1, seen, queue, &tail);
    }
    for (int head = 0; head < tail; ++head) {
        int at = queue[head], x = at % width;
        if (x > 0) ClearMattePixel(at - 1, seen, queue, &tail);
        if (x + 1 < width) ClearMattePixel(at + 1, seen, queue, &tail);
        if (at >= width) ClearMattePixel(at - width, seen, queue, &tail);
        if (at + width < width * height) ClearMattePixel(at + width, seen, queue, &tail);
    }
}
const unsigned char *PortMenuLogo(int *width,int *height){
    *width=256;*height=176;
    if(!ready&&g_SceneId==GAME_SCENE_FRONTEND){
        u_long atlasWords[64*256/2],paletteWords[128];uint16_t *atlas=(uint16_t *)atlasWords,*pal=(uint16_t *)paletteWords;Rect rect={576,256,64,256};Rect clut={0,504,256,1};
        StoreImage(&rect,atlas);StoreImage(&clut,pal);DrawSync(0);
        for(int y=0;y<136;y++)for(int x=0;x<108;x++){uint16_t word=atlas[y*64+x/2];int index=(word>>((x&1)*8))&255;Put(20+x,y,pal[index]);Put(235-x,y,pal[index]);}
        clut=(Rect){0,503,16,1};StoreImage(&clut,pal);DrawSync(0);
        for(int y=0;y<24;y++)for(int x=0;x<240;x++){int index=(atlas[(136+y)*64+x/4]>>((x&3)*4))&15;Put(8+x,136+y,pal[index]);}
        clut=(Rect){16,503,16,1};StoreImage(&clut,pal);DrawSync(0);
        for(int y=0;y<16;y++)for(int x=0;x<256;x++){int index=(atlas[(240+y)*64+x/4]>>((x&3)*4))&15;Put(x,160+y,pal[index]);}
        RemoveExteriorMatte();
        ready=1;
    }
    return ready?rgba:0;
}
