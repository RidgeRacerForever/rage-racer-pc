/* Mirror shading normals of already symmetric, deindexed car paint. Preserve
 * geometry, corner UVs, materials and lettering; do not mirror texture data. */
#include "render/rmesh.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Key {int64_t p[9];uint32_t face;} Key;
static int Compare(const void *a,const void *b){const Key *x=a,*y=b;for(unsigned k=0;k<9;k++)if(x->p[k]!=y->p[k])return x->p[k]<y->p[k]?-1:1;return 0;}
static void U32(unsigned char *p,uint32_t v){for(unsigned k=0;k<4;k++)p[k]=(unsigned char)(v>>(k*8));}
static void Float(unsigned char *p,float v){uint32_t bits;memcpy(&bits,&v,4);U32(p,bits);}
static Key MakeKey(const RageRuntimeVertex *v,int mirror,uint32_t face){Key key={{0},face};for(unsigned k=0;k<3;k++)for(unsigned a=0;a<3;a++)key.p[k*3+a]=(int64_t)llround((double)v[k].position[a]*(mirror&&a==0?-1000:1000));for(unsigned a=0;a<3;a++)for(unsigned b=a+1;b<3;b++){int cmp=0;for(unsigned k=0;k<3&&!cmp;k++)if(key.p[a*3+k]!=key.p[b*3+k])cmp=key.p[a*3+k]<key.p[b*3+k]?-1:1;if(cmp>0)for(unsigned k=0;k<3;k++){int64_t t=key.p[a*3+k];key.p[a*3+k]=key.p[b*3+k];key.p[b*3+k]=t;}}return key;}
int main(int argc,char **argv){
    if(argc!=4){fprintf(stderr,"usage: rage-mesh-symmetric-normals INPUT.rmesh OUTPUT.rmesh SURFACE_STRIDE\n");return 2;}
    unsigned stride;char extra;if(sscanf(argv[3],"%u%c",&stride,&extra)!=1||(stride!=64&&stride!=4096))return 2;
    FILE *f=fopen(argv[1],"rb");if(!f)return 1;long length;unsigned char *bytes=NULL,*out=NULL;RageRuntimeVertex *v=NULL;Key *keys=NULL;int ok=0;
    if(fseek(f,0,SEEK_END)||(length=ftell(f))<=0||length>128*1024*1024||fseek(f,0,SEEK_SET))goto done;
    bytes=malloc((size_t)length);out=malloc((size_t)length);if(!bytes||!out||fread(bytes,1,(size_t)length,f)!=(size_t)length)goto done;
    RageRuntimeMesh mesh;if(!RuntimeMeshOpen(&mesh,bytes,(size_t)length)||mesh.meshCount!=1||mesh.vertexCount!=mesh.indexCount||mesh.indexCount%3)goto done;
    v=calloc(mesh.vertexCount,sizeof(*v));keys=calloc(mesh.indexCount/3,sizeof(*keys));if(!v||!keys)goto done;
    for(uint32_t i=0;i<mesh.vertexCount;i++){uint32_t index;if(!RuntimeMeshIndex(&mesh,i,&index)||index!=i||!RuntimeMeshVertex(&mesh,i,&v[i]))goto done;for(unsigned k=0;k<3;k++)if(fabsf(v[i].position[k])>1000000)goto done;}
    memcpy(out,bytes,(size_t)length);unsigned paint=0,matched=0,unmatched=0,changed=0;float before=0,after=0;
    for(uint32_t at=0;at<mesh.vertexCount;at+=3)if(v[at].material!=UINT32_MAX&&(v[at].material&65535)/stride==8)keys[paint++]=MakeKey(v+at,0,at);
    qsort(keys,paint,sizeof(*keys),Compare);
    for(uint32_t at=0;at<mesh.vertexCount;at+=3){if(v[at].material==UINT32_MAX||(v[at].material&65535)/stride!=8)continue;
        Key key=MakeKey(v+at,1,at);const Key *pair=bsearch(&key,keys,paint,sizeof(*keys),Compare);
        if(!pair){unmatched++;continue;}matched++;
        float cx=(v[at].position[0]+v[at+1].position[0]+v[at+2].position[0])/3;
        for(unsigned k=0;k<3;k++){
            unsigned other=3;for(unsigned j=0;j<3;j++)if(fabsf(v[at+k].position[0]+v[pair->face+j].position[0])<.0011f&&fabsf(v[at+k].position[1]-v[pair->face+j].position[1])<.0011f&&fabsf(v[at+k].position[2]-v[pair->face+j].position[2])<.0011f)other=j;
            if(other==3)goto done;
            float n[3]={-v[pair->face+other].normal[0],v[pair->face+other].normal[1],v[pair->face+other].normal[2]};
            float error=0;for(unsigned a=0;a<3;a++){float d=n[a]-v[at+k].normal[a];error+=d*d;}if(sqrtf(error)>before)before=sqrtf(error);
            if(cx>1e-5f||(fabsf(cx)<=1e-5f&&v[at+k].position[0]>1e-5f)){if(fabsf(v[at+k].position[0])>=1e-5f)continue;memcpy(n,v[at+k].normal,sizeof(n));}
            if(fabsf(v[at+k].position[0])<1e-5f){n[0]=0;float len=hypotf(n[1],n[2]);if(len>1e-8f){n[1]/=len;n[2]/=len;}}
            if(memcmp(n,v[at+k].normal,sizeof(n))){for(unsigned a=0;a<3;a++)Float(out+mesh.verticesOffset+(size_t)(at+k)*40+12+a*4,n[a]);changed++;}
        }
    }
    RageRuntimeMesh result;if(!RuntimeMeshOpen(&result,out,(size_t)length)||!paint||unmatched){fprintf(stderr,"paint=%u matched=%u unmatched=%u\n",paint,matched,unmatched);goto done;}
    /* Independent output pass: exact reflected corner normals at each paired
     * paint face, including hard edges; all other bytes remain untouched. */
    for(uint32_t at=0;at<mesh.vertexCount;at+=3){if(v[at].material==UINT32_MAX||(v[at].material&65535)/stride!=8)continue;Key key=MakeKey(v+at,1,at);const Key *pair=bsearch(&key,keys,paint,sizeof(*keys),Compare);if(!pair)goto done;
        for(unsigned k=0;k<3;k++)for(unsigned j=0;j<3;j++)if(fabsf(v[at+k].position[0]+v[pair->face+j].position[0])<.0011f&&fabsf(v[at+k].position[1]-v[pair->face+j].position[1])<.0011f&&fabsf(v[at+k].position[2]-v[pair->face+j].position[2])<.0011f){RageRuntimeVertex a,b;if(!RuntimeMeshVertex(&result,at+k,&a)||!RuntimeMeshVertex(&result,pair->face+j,&b))goto done;float error=hypotf(a.normal[0]+b.normal[0],hypotf(a.normal[1]-b.normal[1],a.normal[2]-b.normal[2]));if(error>after)after=error;}
    }
    if(after>.0001f){fprintf(stderr,"remaining delta=%f matched=%u changed=%u\n",after,matched,changed);goto done;}
    for(size_t i=0;i<(size_t)length;i++)if(bytes[i]!=out[i]){if(i<mesh.verticesOffset||i>=mesh.indicesOffset||(i-mesh.verticesOffset)%40<12||(i-mesh.verticesOffset)%40>=24)goto done;}
    FILE *dest=fopen(argv[2],"wbx");if(!dest)goto done;ok=fwrite(out,1,(size_t)length,dest)==(size_t)length;if(fclose(dest))ok=0;if(!ok)remove(argv[2]);
    if(ok)printf("{\"triangles\":%u,\"paintFaces\":%u,\"matchedFaces\":%u,\"changedNormals\":%u,\"maxMirrorNormalDeltaBefore\":%.8f,\"maxMirrorNormalDeltaAfter\":%.8f,\"onlyNormalsChanged\":true}\n",mesh.indexCount/3,paint,matched,changed,before,after);
 done:if(!ok)fprintf(stderr,"normal symmetry validation failed; output not published\n");fclose(f);free(bytes);free(out);free(v);free(keys);return ok?0:1;
}
