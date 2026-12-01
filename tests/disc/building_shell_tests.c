#include "content/building_shell.h"
#include <stdlib.h>
#define CHECK(x) do { if(!(x)) { fprintf(stderr,"failed: %s at %d\n",#x,__LINE__); abort(); } } while(0)
#include <math.h>
#include <stdio.h>
static double Area(const double a[3],const double b[3],const double c[3]){
    double u[3],v[3],n[3];for(int k=0;k<3;k++){u[k]=b[k]-a[k];v[k]=c[k]-a[k];}
    for(int k=0;k<3;k++)n[k]=u[(k+1)%3]*v[(k+2)%3]-u[(k+2)%3]*v[(k+1)%3];
    return sqrt(n[0]*n[0]+n[1]*n[1]+n[2]*n[2])*.5;
}
int main(void){
    const double p[][3]={{0,0,3},{0,0,0},{4,0,0},{4,0,3},{4,3,3},
                         {4,6,3},{4,6,0},{0,6,0},{0,6,3},{0,3,3}};
    unsigned t[126][3],reverse[126][3];size_t n=0,rn=0;
    CHECK(BuildingShellTriangulate(p,10,t,126,&n)&&n>0);
    double area=0;for(size_t i=0;i<n;i++)area+=Area(p[t[i][0]],p[t[i][1]],p[t[i][2]]);
    CHECK(fabs(area-48)<1e-9); /* two 12-unit caps and a 24-unit rear wall */
    double back[10][3];for(int i=0;i<10;i++)for(int k=0;k<3;k++)back[i][k]=p[9-i][k];
    CHECK(BuildingShellTriangulate(back,10,reverse,126,&rn));
    double ra=0;for(size_t i=0;i<rn;i++)ra+=Area(back[reverse[i][0]],back[reverse[i][1]],back[reverse[i][2]]);
    CHECK(fabs(area-ra)<1e-9);
    /* Translation cannot change triangulation or area. */
    for(int i=0;i<10;i++)for(int k=0;k<3;k++)back[i][k]=p[i][k]+20000;
    CHECK(BuildingShellTriangulate(back,10,reverse,126,&rn)&&rn==n);
    for(size_t i=0;i<n;i++)for(int k=0;k<3;k++)CHECK(t[i][k]==reverse[i][k]);
    /* A recessed entrance must not pull the missing rear wall inward.
     * Only the original rear boundary plane may receive vertical faces. */
    const double footprint[8][2]={{0,3},{0,0},{1,0},{1,1},{3,1},{3,0},{4,0},{4,3}};
    double notched[16][3];for(int i=0;i<8;i++){
        notched[i][0]=footprint[i][0]*20;notched[i][1]=0;notched[i][2]=footprint[i][1]*20;
        notched[15-i][0]=footprint[i][0]*20;notched[15-i][1]=120;notched[15-i][2]=footprint[i][1]*20;}
    CHECK(BuildingShellTriangulate(notched,16,t,126,&n));double na=0;
    for(size_t i=0;i<n;i++){
        const double *a=notched[t[i][0]],*b=notched[t[i][1]],*c=notched[t[i][2]];
        na+=Area(a,b,c);
        if(fmax(a[1],fmax(b[1],c[1]))-fmin(a[1],fmin(b[1],c[1]))>1)
            CHECK(a[2]==60&&b[2]==60&&c[2]==60);
    }
    CHECK(fabs(na-17600)<1e-9);
    const double sloped[][3]={{0,0,0},{4,1,0},{2,4,3}};
    CHECK(BuildingShellTriangulate(sloped,3,t,126,&n)&&n==1);
    const double concave[][3]={{0,0,0},{3,0,0},{3,0,1},{1,0,1},{1,0,3},{0,0,3}};
    CHECK(BuildingShellTriangulate(concave,6,t,126,&n));double ca=0;
    for(size_t i=0;i<n;i++)ca+=Area(concave[t[i][0]],concave[t[i][1]],concave[t[i][2]]);
    CHECK(fabs(ca-5)<1e-9);
    const double duplicate[][3]={{0,0,0},{1,0,0},{0,0,0}};
    CHECK(!BuildingShellTriangulate(duplicate,3,t,126,&n));
    CHECK(!BuildingShellTriangulate(p,10,t,2,&n));
    back[0][0]=NAN;CHECK(!BuildingShellTriangulate(back,10,t,126,&n));
    puts("building_shell: rear wall and roof/floor closure, winding, translation, invalid geometry passed");
    return 0;
}
