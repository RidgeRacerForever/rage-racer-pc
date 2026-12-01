/* Register both tunnel roads to the outdoor asphalt atlas and remove retail
 * baked RGB tints. Every position, normal, index and triangle is retained. */
#include "render/rmesh.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc,char **argv){
    if(argc!=6&&argc!=8){fprintf(stderr,"usage: rage-tunnel-surface-refine INPUT OUTPUT ROCK_ROAD CITY_ROAD CITY_PAINT [APPROACH_ROAD CITY_PORTAL]\n");return 2;}
    unsigned rock,city,paint;char tail;if(sscanf(argv[3],"%u%c",&rock,&tail)!=1||rock>65534||sscanf(argv[4],"%u%c",&city,&tail)!=1||city>65534||sscanf(argv[5],"%u%c",&paint,&tail)!=1||paint>65534||rock==city||rock==paint||city==paint)return 2;
    unsigned approach=UINT32_MAX,portal=UINT32_MAX;if(argc==8&&(sscanf(argv[6],"%u%c",&approach,&tail)!=1||approach>65534||sscanf(argv[7],"%u%c",&portal,&tail)!=1||portal>65534))return 2;
    FILE *f=fopen(argv[1],"rb");if(!f)return 1;long size;unsigned char *bytes=NULL,*out=NULL,*seen=NULL;int ok=0;unsigned floorVertices=0,paintVertices=0,rockFaces=0,cityFaces=0,paintFaces=0;
    if(fseek(f,0,SEEK_END)||(size=ftell(f))<=0||size>128*1024*1024||fseek(f,0,SEEK_SET))goto done;
    bytes=malloc((size_t)size);out=malloc((size_t)size);if(!bytes||!out||fread(bytes,1,(size_t)size,f)!=(size_t)size)goto done;
    RageRuntimeMesh mesh,check;if(!RuntimeMeshOpen(&mesh,bytes,(size_t)size)||mesh.indexCount%3)goto done;
    seen=calloc(mesh.vertexCount,1);if(!seen)goto done;memcpy(out,bytes,(size_t)size);
    for(uint32_t at=0;at<mesh.indexCount;at+=3){RageRuntimeVertex v[3];uint32_t index[3];for(unsigned k=0;k<3;k++)if(!RuntimeMeshIndex(&mesh,at+k,&index[k])||!RuntimeMeshVertex(&mesh,index[k],&v[k]))goto done;
        unsigned mat=v[0].material&65535;int type=0;
        if(v[0].material==UINT32_MAX)continue;
        for(unsigned k=1;k<3;k++)if((v[k].material&65535)!=mat)goto next;
        if(mat==rock){int narrow=1;for(unsigned k=0;k<3;k++)if(v[k].uv[0]*256<19||v[k].uv[0]*256>21)narrow=0;type=narrow?3:1;for(unsigned k=0;k<3;k++)if(v[k].uv[1]*256<192||v[k].uv[1]*256>256)type=0;}
        if(mat==city){type=2;for(unsigned k=0;k<3;k++)if(v[k].uv[1]*256<0||v[k].uv[1]*256>64)type=0;}
        if(mat==approach){type=1;for(unsigned k=0;k<3;k++)if(v[k].uv[1]*256<192||v[k].uv[1]*256>256)type=0;}
        if(mat==portal){type=2;for(unsigned k=0;k<3;k++)if(v[k].uv[1]*256<128||v[k].uv[1]*256>192)type=0;}
        if(mat==paint){type=4;for(unsigned k=0;k<3;k++)if(v[k].uv[0]*256<216||v[k].uv[0]*256>224||v[k].uv[1]*256<0||v[k].uv[1]*256>64)type=0;}
        if(!type)continue;if(type==1)rockFaces++;else if(type==2)cityFaces++;else paintFaces++;
        for(unsigned k=0;k<3;k++){
            if(seen[index[k]]){if(seen[index[k]]!=(unsigned)type)goto done;continue;}seen[index[k]]=(unsigned char)type;
            v[k].color[0]=v[k].color[1]=v[k].color[2]=127;
            v[k].material|=RAGE_RUNTIME_MATERIAL_METADATA|RAGE_RUNTIME_MATERIAL_TERRAIN_ENV_CLUT|RAGE_RUNTIME_MATERIAL_REQUIRES_TEXTURE_OVERRIDE;
            if(type>=3){float u=v[k].uv[0]*256,w=v[k].uv[1]*256;float t=(u-(type==3?19.5f:216.5f))/(type==3?1.0f:7.0f);v[k].uv[0]=(128+t)/256;v[k].uv[1]=(80+(w-(type==3?192.5f:.5f))*32/63)/256;v[k].material=(v[k].material&~65535u)|rock|RAGE_RUNTIME_MATERIAL_REQUIRES_TEXTURE_OVERRIDE;paintVertices++;}else floorVertices++;
            if(!RuntimeVertexEncode(out+mesh.verticesOffset+(size_t)index[k]*40,40,&v[k]))goto done;
        }
      next:;
    }
    if(!rockFaces||!cityFaces||paintFaces<48||!RuntimeMeshOpen(&check,out,(size_t)size))goto done;
    for(size_t i=0;i<(size_t)size;i++)if(bytes[i]!=out[i]){if(i<mesh.verticesOffset||i>=mesh.indicesOffset)goto done;size_t vertex=(i-mesh.verticesOffset)/40,component=(i-mesh.verticesOffset)%40;if(!seen[vertex]||component<24||component==27||(seen[vertex]<3&&component>=28&&component<36))goto done;}
    FILE *dest=fopen(argv[2],"wbx");if(!dest)goto done;ok=fwrite(out,1,(size_t)size,dest)==(size_t)size;if(fclose(dest))ok=0;if(!ok)remove(argv[2]);
    if(ok)printf("{\"rockRoadTriangles\":%u,\"cityRoadTriangles\":%u,\"paintTriangles\":%u,\"neutralFloorVertices\":%u,\"neutralPaintVertices\":%u,\"addedTriangles\":0,\"positionsNormalsIndicesUnchanged\":true}\n",rockFaces,cityFaces,paintFaces,floorVertices,paintVertices);
 done:if(!ok)fprintf(stderr,"tunnel road registration failed\n");fclose(f);free(bytes);free(out);free(seen);return ok?0:1;
}
