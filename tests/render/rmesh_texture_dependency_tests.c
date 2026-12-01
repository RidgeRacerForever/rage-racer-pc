#include "render/rmesh.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"failed %s:%d: %s\n",__FILE__,__LINE__,#x);abort();}}while(0)
static void U32(unsigned char *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(unsigned char)(v>>(8*i));}
int main(void){RageRuntimeMeshLayout layout;RageRuntimeMesh mesh;CHECK(RuntimeMeshLayout(1,4,3,&layout));unsigned char *bytes=calloc(1,layout.totalSize);CHECK(bytes&&RuntimeMeshEncodeHeader(bytes,layout.totalSize,1,4,3));U32(bytes+layout.offsetsOffset+4,3);RageRuntimeVertex v={0};v.normal[1]=1;for(unsigned i=0;i<4;i++){v.position[0]=(float)i;v.material=i==3?RAGE_RUNTIME_MATERIAL_METADATA|RAGE_RUNTIME_MATERIAL_REQUIRES_TEXTURE_OVERRIDE|7:0;CHECK(RuntimeVertexEncode(bytes+layout.verticesOffset+i*40,40,&v));}for(unsigned i=0;i<3;i++)U32(bytes+layout.indicesOffset+i*4,i);CHECK(RuntimeMeshOpen(&mesh,bytes,layout.totalSize));CHECK(!RuntimeMeshNeedsTextureOverrides(&mesh));U32(bytes+layout.verticesOffset+40+36,UINT32_MAX);CHECK(!RuntimeMeshNeedsTextureOverrides(&mesh));U32(bytes+layout.indicesOffset+8,3);CHECK(RuntimeMeshNeedsTextureOverrides(&mesh));U32(bytes+layout.indicesOffset+8,2);CHECK(!RuntimeMeshNeedsTextureOverrides(&mesh));CHECK(!RuntimeMeshNeedsTextureOverrides(NULL));free(bytes);puts("rmesh_texture_dependency: referenced, unused and untextured flags passed");return 0;}
