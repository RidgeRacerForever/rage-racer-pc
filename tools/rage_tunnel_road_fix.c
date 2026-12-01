/* Register existing rock-tunnel paint quads to the independent asphalt tile.
 * Positions, normals, submeshes and triangle count remain exact. Modern paint
 * can opt out of the retail baked vertex brightness. */
#include "content/track_pack.h"
#include "render/rmesh.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void *Read(const char *path,size_t *size) {
    FILE *f=fopen(path,"rb"); if(!f)return NULL;
    if(fseek(f,0,SEEK_END)){fclose(f);return NULL;}
    long n=ftell(f);if(n<=0||n>128*1024*1024||fseek(f,0,SEEK_SET)){fclose(f);return NULL;}
    void *p=malloc((size_t)n);int ok=p&&fread(p,1,(size_t)n,f)==(size_t)n;
    fclose(f);if(!ok){free(p);return NULL;}*size=(size_t)n;return p;
}
static void U32(unsigned char *p,uint32_t v) {for(unsigned i=0;i<4;i++)p[i]=(unsigned char)(v>>(8*i));}

int main(int argc,char **argv) {
    if(argc!=6&&argc!=7){fprintf(stderr,"usage: rage-tunnel-road-fix TRACK.bin BASE.rmesh OUTPUT.rmesh MARK_MATERIAL ROAD_MATERIAL [--neutral-paint]\n");return 2;}
    int neutral=argc==7;
    if(neutral&&strcmp(argv[6],"--neutral-paint"))return 2;
    unsigned mark,road;char tail;
    if(sscanf(argv[4],"%u%c",&mark,&tail)!=1||mark>65534||
       sscanf(argv[5],"%u%c",&road,&tail)!=1||road>65534)return 2;
    size_t rawSize=0,baseSize=0;void *raw=Read(argv[1],&rawSize),*baseBytes=Read(argv[2],&baseSize);
    TrackBlock blocks[11];Terrain terrain;RageRuntimeMesh mesh,check;
    unsigned char *out=NULL,*affected=NULL;double (*origin)[3]=NULL;unsigned char *owners=NULL;
    uint32_t changed=0;int ok=0;
    if(!TrackPackOpen(raw,rawSize,blocks)||!TerrainOpen(blocks[7].data,blocks[7].size,&terrain)||
       !RuntimeMeshOpen(&mesh,baseBytes,baseSize)||mesh.meshCount!=terrain.models)goto done;
    origin=calloc(mesh.meshCount,sizeof(*origin));owners=calloc(mesh.meshCount,1);
    affected=calloc(mesh.indexCount,1);if(!origin||!owners||!affected)goto done;
    for(unsigned cell=0;cell<1024;cell++){
        uint16_t w;if(!TerrainRead(&terrain,cell,&w))goto done;unsigned part=w&1023;
        if(part==1023)continue;if(part>=mesh.meshCount||owners[part]++)goto done;
        origin[part][0]=(cell%32)*2048+1024;origin[part][2]=-(double)((31-cell/32)*2048+1024);
    }
    for(uint32_t part=0;part<mesh.meshCount;part++){
        uint32_t first,count;if(!RuntimeMeshRange(&mesh,part,&first,&count)||count%3)goto done;
        for(uint32_t at=first;at<first+count;at+=3){
            int match=1;
            for(unsigned k=0;k<3;k++){
                uint32_t index;RageRuntimeVertex v;
                if(!RuntimeMeshIndex(&mesh,at+k,&index)||!RuntimeMeshVertex(&mesh,index,&v))goto done;
                double x=v.position[0]*.25+origin[part][0],y=v.position[1]*.25,z=v.position[2]*.25+origin[part][2];
                if(v.material==UINT32_MAX||(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)!=mark||
                   x<48800||x>50100||y< -6200||y> -4900||z< -34500||z> -25000||
                   v.uv[0]*256<216||v.uv[0]*256>224||v.uv[1]*256<0||v.uv[1]*256>64)match=0;
            }
            if(match){for(unsigned k=0;k<3;k++)affected[at+k]=1;changed++;}
        }
    }
    if(changed!=48){fprintf(stderr,"expected 48 paint triangles, found %u\n",changed);goto done;}
    RageRuntimeMeshLayout layout;
    if(mesh.vertexCount>UINT32_MAX-changed*3||!RuntimeMeshLayout(mesh.meshCount,
        mesh.vertexCount+changed*3,mesh.indexCount,&layout))goto done;
    out=calloc(1,layout.totalSize);
    if(!out||!RuntimeMeshEncodeHeader(out,layout.totalSize,mesh.meshCount,
        mesh.vertexCount+changed*3,mesh.indexCount))goto done;
    memcpy(out+layout.offsetsOffset,mesh.bytes+mesh.offsetsOffset,(mesh.meshCount+1u)*4u);
    memcpy(out+layout.verticesOffset,mesh.bytes+mesh.verticesOffset,(size_t)mesh.vertexCount*40);
    uint32_t next=mesh.vertexCount;
    for(uint32_t at=0;at<mesh.indexCount;at++){
        uint32_t index;if(!RuntimeMeshIndex(&mesh,at,&index))goto done;
        if(affected[at]){
            RageRuntimeVertex v;if(!RuntimeMeshVertex(&mesh,index,&v))goto done;
            /* Sample the centre of the independent tile's bright left line.
             * Its last quarter occupies the road's existing V=192..255 range. */
            v.uv[0]=(19.5f+(v.uv[0]*256-216.5f)/7)/256;
            v.uv[1]+=192.0f/256;
            /* Retail tunnel paint bakes its dark lighting into RGB (as low
             * as 17/255). Modern illumination already shades this surface;
             * use neutral PS1 modulation so it is not darkened twice. */
            if(neutral)v.color[0]=v.color[1]=v.color[2]=127;
            v.material=(v.material&~RAGE_RUNTIME_MATERIAL_INDEX_MASK)|road|
                RAGE_RUNTIME_MATERIAL_REQUIRES_TEXTURE_OVERRIDE;
            if(!RuntimeVertexEncode(out+layout.verticesOffset+(size_t)next*40,40,&v))goto done;
            index=next++;
        }
        U32(out+layout.indicesOffset+(size_t)at*4,index);
    }
    if(next!=mesh.vertexCount+changed*3||!RuntimeMeshOpen(&check,out,layout.totalSize))goto done;
    for(uint32_t at=0;at<mesh.indexCount;at++){
        uint32_t a,b;if(!RuntimeMeshIndex(&mesh,at,&a)||!RuntimeMeshIndex(&check,at,&b))goto done;
        const unsigned char *src=mesh.bytes+mesh.verticesOffset+(size_t)a*40;
        const unsigned char *dst=check.bytes+check.verticesOffset+(size_t)b*40;
        if(memcmp(src,dst,affected[at]?(neutral?24:28):40))goto done;
        if(affected[at]&&neutral&&(dst[24]!=127||dst[25]!=127||dst[26]!=127||dst[27]!=src[27]))goto done;
    }
    FILE *f=fopen(argv[3],"wbx");if(!f)goto done;
    ok=fwrite(out,1,layout.totalSize,f)==layout.totalSize;if(fclose(f))ok=0;
    if(!ok)remove(argv[3]);
    if(ok)printf("{\"paintTriangles\":%u,\"addedTriangles\":0,\"allPositionsNormalsUnchanged\":true,\"allPositionsNormalsColorsUnchanged\":%s,\"paintVertexColorsNeutral\":%s,\"otherVertexAttributesUnchanged\":true}\n",changed,neutral?"false":"true",neutral?"true":"false");
done:
    if(!ok)fprintf(stderr,"tunnel road paint registration failed\n");
    free(out);free(affected);free(origin);free(owners);free(raw);free(baseBytes);return ok?0:1;
}
