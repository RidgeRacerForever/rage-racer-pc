/* Offline, additive, disc-derived building repair for external RRHD packs. */
#include "content/building_shell.h"
#include "content/track_pack.h"
#include "render/rmesh.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct List { RageRuntimeVertex *v; uint32_t n,cap; } List;
static int Push(List *l,RageRuntimeVertex v){
    if(l->n==l->cap){uint32_t cap=l->cap?l->cap*2:64;if(cap>1048576)return 0;
        void *p=realloc(l->v,(size_t)cap*sizeof(v));if(!p)return 0;l->v=p;l->cap=cap;}
    l->v[l->n++]=v;return 1;
}
static void *Read(const char *path,size_t *size){
    FILE *f=fopen(path,"rb");if(!f)return NULL;
    if(fseek(f,0,SEEK_END)){fclose(f);return NULL;}long n=ftell(f);
    if(n<1||n>128*1024*1024||fseek(f,0,SEEK_SET)){fclose(f);return NULL;}
    void *p=malloc((size_t)n);int ok=p&&fread(p,1,(size_t)n,f)==(size_t)n;
    fclose(f);if(!ok){free(p);return NULL;}*size=(size_t)n;return p;
}
static void W32(unsigned char *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(unsigned char)(v>>(8*i));}
static void World(const RageRuntimeVertex *v,const double o[3],double p[3]){
    for(int k=0;k<3;k++)p[k]=v->position[k]*.25+o[k];
}
typedef struct P { double p[3]; } P;
static double Coordinate(P p,const double t[3],int vertical){return vertical?p.p[1]:p.p[0]*t[0]+p.p[2]*t[2];}
static int Clip(const P *in,int n,P *out,const double t[3],int axis,double edge,int greater){
    int count=0;for(int i=0;i<n;i++){
        P a=in[i],b=in[(i+1)%n];double av=Coordinate(a,t,axis)-edge,bv=Coordinate(b,t,axis)-edge;
        int inside=greater?av>=-1e-7:av<=1e-7,next=greater?bv>=-1e-7:bv<=1e-7;
        if(inside)out[count++]=a;
        if(inside!=next){double w=av/(av-bv);P p;for(int k=0;k<3;k++)p.p[k]=a.p[k]+w*(b.p[k]-a.p[k]);out[count++]=p;}
    }return count;
}
static int Triangle(List *out,const double o[3],const P p[3],const RageRuntimeVertex prototype[3],
                    const double origin[3],double width,double height,const double uv[4]){
    double n[3],a[3],b[3];for(int k=0;k<3;k++){a[k]=p[1].p[k]-p[0].p[k];b[k]=p[2].p[k]-p[0].p[k];}
    for(int k=0;k<3;k++)n[k]=a[(k+1)%3]*b[(k+2)%3]-a[(k+2)%3]*b[(k+1)%3];
    double len=sqrt(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]);if(len<1e-5)return 1;
    for(int k=0;k<3;k++)n[k]/=len;
    if(fabs(n[1])>.2){
        for(int i=0;i<3;i++){RageRuntimeVertex v=prototype[0];v.material=RAGE_RUNTIME_MATERIAL_METADATA|RAGE_RUNTIME_MATERIAL_INDEX_MASK|
                (prototype[0].material&(RAGE_RUNTIME_MATERIAL_FOGGED|RAGE_RUNTIME_MATERIAL_FOGGED_NORMAL_ENV));
            v.color[0]=80;v.color[1]=84;v.color[2]=88;v.color[3]=255;
            for(int k=0;k<3;k++){v.position[k]=(float)((p[i].p[k]-o[k])*4);v.normal[k]=(float)n[k];}
            if(!Push(out,v))return 0;}
    return 1;
    }
    double t[3]={-n[2],0,n[0]},anchor=origin[0]*t[0]+origin[2]*t[2];
    double low[2]={INFINITY,INFINITY},high[2]={-INFINITY,-INFINITY};
    for(int i=0;i<3;i++)for(int axis=0;axis<2;axis++){double v=Coordinate(p[i],t,axis);low[axis]=fmin(low[axis],v);high[axis]=fmax(high[axis],v);}
    int firstU=(int)floor((low[0]-anchor)/width),lastU=(int)floor((high[0]-anchor)/width);
    int firstV=(int)floor((low[1]-origin[1])/height),lastV=(int)floor((high[1]-origin[1])/height);
    if(lastU-firstU>128||lastV-firstV>128)return 0;
    for(int u=firstU;u<=lastU;u++)for(int v=firstV;v<=lastV;v++){
        P one[16],two[16];memcpy(one,p,3*sizeof(P));int count=3;
        double x=anchor+u*width,y=origin[1]+v*height;
        count=Clip(one,count,two,t,0,x,1);count=Clip(two,count,one,t,0,x+width,0);
        count=Clip(one,count,two,t,1,y,1);count=Clip(two,count,one,t,1,y+height,0);
        for(int i=1;i+1<count;i++){
            P tri[3]={one[0],one[i],one[i+1]};double e[3],f[3],cross[3];
            for(int k=0;k<3;k++){e[k]=tri[1].p[k]-tri[0].p[k];f[k]=tri[2].p[k]-tri[0].p[k];}
            for(int k=0;k<3;k++)cross[k]=e[(k+1)%3]*f[(k+2)%3]-e[(k+2)%3]*f[(k+1)%3];
            if(cross[0]*cross[0]+cross[1]*cross[1]+cross[2]*cross[2]<1e-8)continue;
            for(int j=0;j<3;j++){RageRuntimeVertex vert=prototype[0];
                /* These are solid new walls, not retail OT overlays or
                 * near-only facade detail. Keep fog and palette semantics. */
                vert.material &= ~((255u<<RAGE_RUNTIME_MATERIAL_DEPTH_BIAS_SHIFT)|RAGE_RUNTIME_MATERIAL_TERRAIN_NEAR_ONLY|RAGE_RUNTIME_MATERIAL_SCROLL_U);
                for(int k=0;k<3;k++){vert.position[k]=(float)((tri[j].p[k]-o[k])*4);vert.normal[k]=(float)n[k];}
                vert.uv[0]=(float)(uv[0]+(Coordinate(tri[j],t,0)-x)/width*(uv[1]-uv[0]));
                vert.uv[1]=(float)(uv[3]-(tri[j].p[1]-y)/height*(uv[3]-uv[2]));
                if(!Push(out,vert))return 0;
            }
        }
    }
    return 1;
}
typedef struct ProtectedBox { double low[3],high[3]; } ProtectedBox;
static int ReadProtected(const char *path,ProtectedBox boxes[64],unsigned *count){
    *count=0;if(!path)return 1;FILE *file=fopen(path,"r");if(!file)return 0;
    int ok=1;for(;;){ProtectedBox b;int fields=fscanf(file," %lf %lf %lf %lf %lf %lf",
        &b.low[0],&b.low[1],&b.low[2],&b.high[0],&b.high[1],&b.high[2]);
        if(fields==EOF)break;if(fields!=6||*count==64){ok=0;break;}
        for(int k=0;k<3;k++)if(!isfinite(b.low[k])||!isfinite(b.high[k])||b.low[k]>=b.high[k])ok=0;
        if(!ok)break;boxes[(*count)++]=b;
    }if(ferror(file))ok=0;fclose(file);return ok&&*count>0;
}
static int Protected(const P triangle[3],const ProtectedBox *boxes,unsigned count){
    for(unsigned i=0;i<count;i++){
        int separated=0;for(int k=0;k<3;k++){
            double low=fmin(triangle[0].p[k],fmin(triangle[1].p[k],triangle[2].p[k]));
            double high=fmax(triangle[0].p[k],fmax(triangle[1].p[k],triangle[2].p[k]));
            if(high<boxes[i].low[k]||low>boxes[i].high[k])separated=1;
        }if(!separated)return 1;
    }return 0;
}
int main(int argc,char **argv){
    if(argc!=6&&argc!=7){fprintf(stderr,"usage: rage-building-shell TRACK.bin ORIGINAL.rmesh BASE.rmesh LOOPS.txt OUTPUT.rmesh [PROTECTED-REGIONS.txt]\n");return 2;}
    size_t rawSize=0,sourceSize=0,baseSize=0;void *raw=Read(argv[1],&rawSize),*sourceBytes=Read(argv[2],&sourceSize),*baseBytes=Read(argv[3],&baseSize);
    TrackBlock blocks[11];Terrain terrain;RageRuntimeMesh source,base,check;List *add=NULL;double (*origins)[3]=NULL;
    ProtectedBox protectedBoxes[64];unsigned protectedCount=0;
    if(!ReadProtected(argc==7?argv[6]:NULL,protectedBoxes,&protectedCount))return 2;
    FILE *plan=NULL;unsigned char *bytes=NULL;int ok=0;unsigned shells=0;uint32_t added=0;
    if(!TrackPackOpen(raw,rawSize,blocks)||!TerrainOpen(blocks[7].data,blocks[7].size,&terrain)||
       !RuntimeMeshOpen(&source,sourceBytes,sourceSize)||!RuntimeMeshOpen(&base,baseBytes,baseSize)||
       source.meshCount!=terrain.models||base.meshCount!=source.meshCount)goto done;
    add=calloc(base.meshCount,sizeof(*add));origins=calloc(base.meshCount,sizeof(*origins));
    unsigned *owners=calloc(base.meshCount,sizeof(*owners));if(!add||!origins||!owners){free(owners);goto done;}
    int unique=1;for(unsigned cell=0;cell<1024;cell++){uint16_t word;if(!TerrainRead(&terrain,cell,&word)){unique=0;break;}unsigned part=word&1023;
        if(part==1023)continue;if(++owners[part]>1){unique=0;break;}
        origins[part][0]=(cell%32)*2048+1024;origins[part][2]=-(double)((31-cell/32)*2048+1024);}
    free(owners);if(!unique)goto done;plan=fopen(argv[4],"r");if(!plan)goto done;
    for(;;){unsigned count,part,at;int fields=fscanf(plan," %u %u %u",&count,&part,&at);if(fields==EOF)break;
        if(fields!=3||count<3||count>128||part>=source.meshCount)goto done;
        uint32_t first,range;if(!RuntimeMeshRange(&source,part,&first,&range)||at<first||at+3>first+range||at%3)goto done;
        RageRuntimeVertex prototype[3];double pp[3][3];
        double uv[4]={INFINITY,-INFINITY,INFINITY,-INFINITY},width=0,height=0;
        for(unsigned k=0;k<3;k++){uint32_t index;if(!RuntimeMeshIndex(&source,at+k,&index)||!RuntimeMeshVertex(&source,index,&prototype[k]))goto done;
            World(&prototype[k],origins[part],pp[k]);uv[0]=fmin(uv[0],prototype[k].uv[0]);uv[1]=fmax(uv[1],prototype[k].uv[0]);uv[2]=fmin(uv[2],prototype[k].uv[1]);uv[3]=fmax(uv[3],prototype[k].uv[1]);}
        for(int k=0;k<3;k++)for(int j=0;j<3;j++){width=fmax(width,hypot(pp[k][0]-pp[j][0],pp[k][2]-pp[j][2]));height=fmax(height,fabs(pp[k][1]-pp[j][1]));}
        if(width<1||height<1||uv[1]<=uv[0]||uv[3]<=uv[2])goto done;
        double p[128][3],origin[3]={0,INFINITY,0};unsigned pointParts[128];
        for(unsigned i=0;i<count;i++){unsigned vertex,endPart,endVertex;double t;if(fscanf(plan," %u %u %u %u %lf %lf %lf %lf",&pointParts[i],&vertex,&endPart,&endVertex,&t,&p[i][0],&p[i][1],&p[i][2])!=8||pointParts[i]>=source.meshCount||endPart>=source.meshCount||!isfinite(t)||t<0||t>1)goto done;
            RageRuntimeVertex v;double q[3];if(!RuntimeMeshVertex(&source,vertex,&v))goto done;World(&v,origins[pointParts[i]],q);
            RageRuntimeVertex end;double endPosition[3];if(!RuntimeMeshVertex(&source,endVertex,&end))goto done;World(&end,origins[endPart],endPosition);
            for(int k=0;k<3;k++)q[k]+=t*(endPosition[k]-q[k]);
            for(int k=0;k<3;k++)if(!isfinite(p[i][k])||fabs(q[k]-p[i][k])>.91)goto done;
            origin[0]+=p[i][0]/count;origin[2]+=p[i][2]/count;origin[1]=fmin(origin[1],p[i][1]);}
        unsigned triangles[126][3];size_t n=0;if(!BuildingShellTriangulate(p,count,triangles,126,&n))goto done;
        for(size_t i=0;i<n;i++){P tri[3];double center[3]={0};for(int j=0;j<3;j++)for(int k=0;k<3;k++){tri[j].p[k]=p[triangles[i][j]][k];center[k]+=tri[j].p[k]/3;}
            double normal[3],ab[3],ac[3],facing=0;for(int k=0;k<3;k++){ab[k]=tri[1].p[k]-tri[0].p[k];ac[k]=tri[2].p[k]-tri[0].p[k];}
            double middleY=0;for(unsigned j=0;j<count;j++)middleY+=p[j][1]/count;
            for(int k=0;k<3;k++){normal[k]=ab[(k+1)%3]*ac[(k+2)%3]-ab[(k+2)%3]*ac[(k+1)%3];facing+=normal[k]*(center[k]-(k==1?middleY:origin[k]));}
            if(facing<0){P temp=tri[0];tri[0]=tri[2];tri[2]=temp;}
            unsigned owner=pointParts[triangles[i][0]];double best=INFINITY;
            for(unsigned j=0;j<count;j++){unsigned candidate=pointParts[j];double d=hypot(center[0]-origins[candidate][0],center[2]-origins[candidate][2]);if(d<best){best=d;owner=candidate;}}
            if(Protected(tri,protectedBoxes,protectedCount)){
                fprintf(stderr,"new geometry intersects protected architectural opening\n");goto done;}
            if(!Triangle(&add[owner],origins[owner],tri,prototype,origin,width,height,uv))goto done;}
        if(++shells>4096)goto done;
    }
    if(ferror(plan)||!shells)goto done;
    for(uint32_t i=0;i<base.meshCount;i++){if(add[i].n>1048576-added)goto done;added+=add[i].n;}
    RageRuntimeMeshLayout layout;if(!RuntimeMeshLayout(base.meshCount,base.vertexCount+added,base.indexCount+added,&layout))goto done;
    bytes=calloc(1,layout.totalSize);if(!bytes||!RuntimeMeshEncodeHeader(bytes,layout.totalSize,base.meshCount,base.vertexCount+added,base.indexCount+added))goto done;
    memcpy(bytes+layout.verticesOffset,base.bytes+base.verticesOffset,(size_t)base.vertexCount*40);
    uint32_t cursor=0,vertex=base.vertexCount;
    for(uint32_t part=0;part<base.meshCount;part++){uint32_t first,count;if(!RuntimeMeshRange(&base,part,&first,&count))goto done;
        W32(bytes+layout.offsetsOffset+part*4,cursor);
        memcpy(bytes+layout.indicesOffset+(size_t)cursor*4,base.bytes+base.indicesOffset+(size_t)first*4,(size_t)count*4);cursor+=count;
        for(uint32_t i=0;i<add[part].n;i++){if(!RuntimeVertexEncode(bytes+layout.verticesOffset+(size_t)vertex*40,40,&add[part].v[i]))goto done;W32(bytes+layout.indicesOffset+(size_t)cursor++*4,vertex++);}}
    W32(bytes+layout.offsetsOffset+base.meshCount*4,cursor);
    if(!RuntimeMeshOpen(&check,bytes,layout.totalSize))goto done;
    /* Verify every pre-existing indexed vertex and its submesh, including all
     * road rounding and protected architecture, survives byte-for-byte. */
    for(uint32_t part=0;part<base.meshCount;part++){uint32_t first,count,newFirst,newCount;
        if(!RuntimeMeshRange(&base,part,&first,&count)||!RuntimeMeshRange(&check,part,&newFirst,&newCount)||newCount!=count+add[part].n)goto done;
        for(uint32_t i=0;i<count;i++){uint32_t oldIndex,newIndex;if(!RuntimeMeshIndex(&base,first+i,&oldIndex)||!RuntimeMeshIndex(&check,newFirst+i,&newIndex)||oldIndex!=newIndex||memcmp(base.bytes+base.verticesOffset+(size_t)oldIndex*40,bytes+layout.verticesOffset+(size_t)newIndex*40,40))goto done;}}
    FILE *output=fopen(argv[5],"wbx");if(!output)goto done;
    ok=fwrite(bytes,1,layout.totalSize,output)==layout.totalSize;if(fclose(output))ok=0;if(!ok)remove(argv[5]);
    if(ok)printf("{\"shells\":%u,\"addedTriangles\":%u,\"sourceTriangles\":%u,\"allOriginalTrianglesUnchanged\":true}\n",shells,added/3,base.indexCount/3);
 done:
    if(!ok)fprintf(stderr,"building repair rejected; no output published\n");
    if(plan)fclose(plan);if(add)for(uint32_t i=0;i<base.meshCount;i++)free(add[i].v);
    free(add);free(origins);free(raw);free(sourceBytes);free(baseBytes);free(bytes);return ok?0:1;
}
