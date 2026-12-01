/* Replaces only the audited Mythical Coast triumphal arch in an existing
 * terrain mesh. Generated disc-derived content belongs in external RRHD mods. */
#include "content/arch_model.h"
#include "content/track_pack.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct Indices {uint32_t *v,n,cap;} Indices;
static int Push(Indices *l,uint32_t v){if(l->n==l->cap){uint32_t cap=l->cap?l->cap*2:128;void *p=realloc(l->v,(size_t)cap*sizeof(v));if(!p)return 0;l->v=p;l->cap=cap;}l->v[l->n++]=v;return 1;}
static void *Read(const char *path,size_t *size){FILE *f=fopen(path,"rb");if(!f)return NULL;if(fseek(f,0,SEEK_END)){fclose(f);return NULL;}long n=ftell(f);if(n<1||n>128*1024*1024||fseek(f,0,SEEK_SET)){fclose(f);return NULL;}void *p=malloc((size_t)n);int ok=p&&fread(p,1,(size_t)n,f)==(size_t)n;fclose(f);if(!ok){free(p);return NULL;}*size=(size_t)n;return p;}
static void W32(unsigned char *p,uint32_t v){for(int i=0;i<4;i++)p[i]=(unsigned char)(v>>(8*i));}
static int ArchTriangle(const RageRuntimeMesh *mesh,uint32_t at,const double origin[3],const unsigned material[5]){
    for(unsigned k=0;k<3;k++){uint32_t i;RageRuntimeVertex v;if(!RuntimeMeshIndex(mesh,at+k,&i)||!RuntimeMeshVertex(mesh,i,&v))return -1;
        unsigned m=v.material&65535;int match=0;for(int j=0;j<5;j++)if(m==material[j])match=1;if(!match)return 0;
        double x=v.position[0]*.25+origin[0],y=v.position[1]*.25,z=v.position[2]*.25+origin[2];
        if(x<25007||x>25561||y< -6006||y> -4678||z< -11392||z> -9436)return -1;
    }return 1;
}
int main(int argc,char **argv){
    if(argc!=9){fprintf(stderr,"usage: rage-arch-remesh TRACK.bin BASE.rmesh OUTPUT.rmesh MATERIAL0 MATERIAL1 MATERIAL2 MATERIAL3 MATERIAL4\n");return 2;}
    unsigned materials[5];for(int i=0;i<5;i++){char end;if(sscanf(argv[4+i],"%u%c",&materials[i],&end)!=1||materials[i]>65534)return 2;}
    size_t rawSize=0,baseSize=0;void *raw=Read(argv[1],&rawSize),*baseBytes=Read(argv[2],&baseSize);TrackBlock blocks[11];Terrain terrain;RageRuntimeMesh base,check;RageArchModel model={0};
    double (*origins)[3]=NULL;Indices *parts=NULL;unsigned *owners=NULL;unsigned char *bytes=NULL;uint8_t *archParts=NULL;int ok=0;uint32_t removed=0,indexCount=0;
    if(!TrackPackOpen(raw,rawSize,blocks)||!TerrainOpen(blocks[7].data,blocks[7].size,&terrain)||!RuntimeMeshOpen(&base,baseBytes,baseSize)||base.meshCount!=terrain.models||!RageArchModelBuild(&model))goto done;
    origins=calloc(base.meshCount,sizeof(*origins));parts=calloc(base.meshCount,sizeof(*parts));owners=calloc(base.meshCount,sizeof(*owners));archParts=calloc(base.meshCount,1);if(!origins||!parts||!owners||!archParts)goto done;
    for(unsigned cell=0;cell<1024;cell++){uint16_t w;if(!TerrainRead(&terrain,cell,&w))goto done;unsigned p=w&1023;if(p==1023)continue;if(p>=base.meshCount)goto done;if(++owners[p]>1)goto done;origins[p][0]=(cell%32)*2048+1024;origins[p][2]=-(double)((31-cell/32)*2048+1024);}
    for(uint32_t p=0;p<base.meshCount;p++){uint32_t first,count;if(!RuntimeMeshRange(&base,p,&first,&count)||count%3)goto done;for(uint32_t at=first;at<first+count;at+=3){int arch=ArchTriangle(&base,at,origins[p],materials);if(arch<0)goto done;if(arch){removed++;archParts[p]=1;continue;}for(unsigned k=0;k<3;k++){uint32_t i;if(!RuntimeMeshIndex(&base,at+k,&i)||!Push(&parts[p],i))goto done;}}}
    if(removed!=108){fprintf(stderr,"expected 108 original arch triangles, got %u\n",removed);goto done;}
    const double a=.105,b=sqrt(1-a*a);uint32_t *newParts=malloc((size_t)model.count/3*sizeof(*newParts));if(!newParts)goto done;
    for(uint32_t at=0;at<model.count;at+=3){double x=0,z=0;for(unsigned k=0;k<3;k++){const RageRuntimeVertex *v=&model.vertices[at+k];x+=(25283.5+a*v->position[0]+b*v->position[2])/3;z+=(-10414.375+b*v->position[0]-a*v->position[2])/3;}
        uint32_t part=UINT32_MAX;double distance=INFINITY;for(uint32_t p=0;p<base.meshCount;p++)if(archParts[p]){double d=hypot(x-origins[p][0],z-origins[p][2]);if(d<distance){distance=d;part=p;}}if(part==UINT32_MAX){free(newParts);goto done;}newParts[at/3]=part;
        }
    /* All five materials are opaque. Group the authored faces within each
     * terrain cell in material order. The renderer performs its own batching;
     * this keeps the authored index stream coherent. Source faces stay ordered. */
    for(unsigned material=0;material<5;material++)for(uint32_t at=0;at<model.count;at+=3){
        if(model.vertices[at].material!=material)continue;uint32_t part=newParts[at/3];
        for(unsigned k=0;k<3;k++)if(!Push(&parts[part],base.vertexCount+at+2-k)){free(newParts);goto done;}
    }
    for(uint32_t p=0;p<base.meshCount;p++)indexCount+=parts[p].n;
    RageRuntimeMeshLayout layout;if(!RuntimeMeshLayout(base.meshCount,base.vertexCount+model.count,indexCount,&layout)){free(newParts);goto done;}bytes=calloc(1,layout.totalSize);
    if(!bytes||!RuntimeMeshEncodeHeader(bytes,layout.totalSize,base.meshCount,base.vertexCount+model.count,indexCount)){free(newParts);goto done;}
    memcpy(bytes+layout.verticesOffset,base.bytes+base.verticesOffset,(size_t)base.vertexCount*40);
    for(uint32_t i=0;i<model.count;i++){RageRuntimeVertex v=model.vertices[i];uint32_t p=newParts[i/3];double x=v.position[0],y=v.position[1],z=v.position[2],nx=v.normal[0],nz=v.normal[2];
        v.position[0]=(float)((25283.5+a*x+b*z-origins[p][0])*4);v.position[1]=(float)((-6000.5+y)*4);v.position[2]=(float)((-10414.375+b*x-a*z-origins[p][2])*4);
        v.normal[0]=(float)(a*nx+b*nz);v.normal[2]=(float)(b*nx-a*nz);
        v.material=materials[v.material]|RAGE_RUNTIME_MATERIAL_REQUIRES_TEXTURE_OVERRIDE|RAGE_RUNTIME_MATERIAL_METADATA|RAGE_RUNTIME_MATERIAL_FOGGED|RAGE_RUNTIME_MATERIAL_TERRAIN_ENV_CLUT;
        if(!RuntimeVertexEncode(bytes+layout.verticesOffset+(size_t)(base.vertexCount+i)*40,40,&v)){free(newParts);goto done;}}
    free(newParts);uint32_t cursor=0;for(uint32_t p=0;p<base.meshCount;p++){W32(bytes+layout.offsetsOffset+p*4,cursor);for(uint32_t i=0;i<parts[p].n;i++)W32(bytes+layout.indicesOffset+(size_t)cursor++*4,parts[p].v[i]);}W32(bytes+layout.offsetsOffset+base.meshCount*4,cursor);
    if(!RuntimeMeshOpen(&check,bytes,layout.totalSize))goto done;
    /* Every unaffected indexed source record must remain exact and in its
     * original submesh/order; only the 108 audited arch faces can disappear. */
    for(uint32_t p=0;p<base.meshCount;p++){uint32_t first,count,dest,destCount;if(!RuntimeMeshRange(&base,p,&first,&count)||!RuntimeMeshRange(&check,p,&dest,&destCount))goto done;
        for(uint32_t at=first;at<first+count;at+=3){if(ArchTriangle(&base,at,origins[p],materials))continue;for(unsigned k=0;k<3;k++){uint32_t oldIndex,newIndex;if(!RuntimeMeshIndex(&base,at+k,&oldIndex)||!RuntimeMeshIndex(&check,dest++,&newIndex)||oldIndex!=newIndex||memcmp(base.bytes+base.verticesOffset+(size_t)oldIndex*40,bytes+layout.verticesOffset+(size_t)newIndex*40,40))goto done;}}}
    FILE *out=fopen(argv[3],"wbx");if(!out)goto done;ok=fwrite(bytes,1,layout.totalSize,out)==layout.totalSize;if(fclose(out))ok=0;if(!ok)remove(argv[3]);
    if(ok)printf("{\"replacedOriginalTriangles\":%u,\"newArchTriangles\":%u,\"archSegments\":48,\"allOtherTrianglesUnchanged\":true}\n",removed,model.count/3);
 done:
    if(!ok)fprintf(stderr,"arch replacement failed; no output published\n");
    if(parts)for(uint32_t p=0;p<base.meshCount;p++)free(parts[p].v);free(parts);free(origins);free(owners);free(archParts);free(bytes);free(raw);free(baseBytes);RageArchModelFree(&model);return ok?0:1;
}
