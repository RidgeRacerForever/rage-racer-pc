#include "content/arch_model.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"failed %s:%d: %s\n",__FILE__,__LINE__,#x);abort();}}while(0)
static void Cross(const double a[3],const double b[3],double out[3]){for(int i=0;i<3;i++)out[i]=a[(i+1)%3]*b[(i+2)%3]-a[(i+2)%3]*b[(i+1)%3];}
static double Dot(const double a[3],const double b[3]){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
static int Hit(const RageRuntimeVertex *tri,const double origin[3],const double direction[3]){
    double a[3],b[3],p[3],s[3],q[3];for(int k=0;k<3;k++){a[k]=tri[1].position[k]-tri[0].position[k];b[k]=tri[2].position[k]-tri[0].position[k];s[k]=origin[k]-tri[0].position[k];}
    Cross(direction,b,p);double det=Dot(a,p);if(fabs(det)<1e-8)return 0;double u=Dot(s,p)/det;if(u< -1e-6||u>1+1e-6)return 0;Cross(s,a,q);double v=Dot(direction,q)/det;if(v< -1e-6||u+v>1+1e-6)return 0;return Dot(b,q)/det>=0;
}
static int Hits(const RageArchModel *m,double x,double y,int side){double o[3]={x,y,side*1000},d[3]={0,0,-side};for(uint32_t i=0;i<m->count;i+=3)if(Hit(m->vertices+i,o,d))return 1;return 0;}
int main(void){RageArchModel m={0};CHECK(RageArchModelBuild(&m));CHECK(m.count%3==0&&m.count>1000&&m.count<=RAGE_ARCH_TRIANGLE_BUDGET*3u);
    for(uint32_t i=0;i<m.count;i++){const RageRuntimeVertex *v=&m.vertices[i];for(int k=0;k<3;k++){CHECK(isfinite(v->position[k])&&isfinite(v->normal[k]));}CHECK(fabs(v->position[0])<=960&&v->position[1]>=0&&v->position[1]<=1317&&fabs(v->position[2])<=210);CHECK(v->material<5);for(int k=0;k<2;k++)CHECK(v->uv[k]>=-1e-5&&v->uv[k]<=1.00001);}
    for(int side=-1;side<=1;side+=2){for(int x=-330;x<=330;x+=110)for(int y=40;y<=760;y+=120)CHECK(!Hits(&m,x,y,side));CHECK(!Hits(&m,0,930,side));CHECK(Hits(&m,0,1100,side));CHECK(Hits(&m,-726,400,side));CHECK(Hits(&m,726,831,side));}
    const double roofOrigin[3]={0,2000,0},down[3]={0,-1,0};int roof=0;for(uint32_t i=0;i<m.count;i+=3)if(Hit(m.vertices+i,roofOrigin,down))roof=1;CHECK(roof);
    for(uint32_t i=0;i<m.count;i+=3){double a[3],b[3],n[3],average[3]={0};for(int k=0;k<3;k++){a[k]=m.vertices[i+1].position[k]-m.vertices[i].position[k];b[k]=m.vertices[i+2].position[k]-m.vertices[i].position[k];for(int j=0;j<3;j++)average[k]+=m.vertices[i+j].normal[k];}Cross(a,b,n);CHECK(Dot(n,n)>1e-10);CHECK(Dot(n,average)>0);}
    printf("arch_model: %u triangles; open bidirectional passage, solid piers/attic/roof, normals and UV bounds passed\n",m.count/3);RageArchModelFree(&m);CHECK(!m.vertices&&!m.count);return 0;}
