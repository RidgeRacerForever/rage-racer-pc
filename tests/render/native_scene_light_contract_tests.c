#include "render/tunnel_lights.h"
#include "native_texture_frag_spv.h"
#include "native_texture_frag_msl.h"
#include "native_color_frag_spv.h"
#include "native_color_frag_msl.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"failed %s:%d: %s\n",__FILE__,__LINE__,#x);abort();}}while(0)
static uint32_t Word(const unsigned char *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static void Verify(const unsigned char *spv,size_t size,const unsigned char *msl,size_t mslSize){
    enum{lights=RENDER_SPOT_LIGHT_CAPACITY+RAGE_TUNNEL_VISIBLE_LIGHTS};
    const uint32_t offsets[]={0,16,32,48,64,80,96,112,128,320,336,336+lights*48,352+lights*48,368+lights*48};
    CHECK(size%4==0&&size>=20&&Word(spv)==0x07230203);uint32_t id=0,found=0;
    for(size_t at=20;at<size;){uint32_t op=Word(spv+at),n=op>>16;CHECK(n&&n<=(size-at)/4);
        if((op&65535)==5&&n>=3&&memchr(spv+at+8,0,n*4-8)&&!strcmp((const char *)spv+at+8,"NativeSceneLight"))id=Word(spv+at+4);
        at+=n*4;
    }CHECK(id);
    for(size_t at=20;at<size;){uint32_t op=Word(spv+at),n=op>>16;
        if((op&65535)==72&&n==5&&Word(spv+at+4)==id&&Word(spv+at+12)==35){uint32_t member=Word(spv+at+8);CHECK(member<14);CHECK(Word(spv+at+16)==offsets[member]);found|=1u<<member;}
        at+=n*4;
    }CHECK(found==0x3fff);
    CHECK(mslSize>0&&msl[mslSize-1]==0);char declaration[64];snprintf(declaration,sizeof(declaration),"SpotLight spots[%u]",lights);CHECK(strstr((const char *)msl,declaration));
}
int main(void){
    Verify(native_texture_frag_spv,native_texture_frag_spv_len,native_texture_frag_msl,native_texture_frag_msl_len);
    Verify(native_color_frag_spv,native_color_frag_spv_len,native_color_frag_msl,native_color_frag_msl_len);
    CHECK(strstr((const char *)native_texture_frag_msl,"materialTexture [[texture(0)]]"));
    CHECK(strstr((const char *)native_texture_frag_msl,"shadowMap [[texture(1)]]"));
    CHECK(strstr((const char *)native_color_frag_msl,"fs_native_color("));
    puts("native_scene_light_contract: production SPIR-V/Metal offsets, capacity and resource bindings passed");return 0;
}
