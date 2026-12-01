#include "building_shell.h"
#include <math.h>
#include <stdlib.h>

static double Area(const double a[3],const double b[3],const double c[3],const double (*points)[3],size_t count) {
    double u[3],v[3],n[3];
    for(int k=0;k<3;k++){u[k]=b[k]-a[k];v[k]=c[k]-a[k];}
    for(int k=0;k<3;k++)n[k]=u[(k+1)%3]*v[(k+2)%3]-u[(k+2)%3]*v[(k+1)%3];
    double length=sqrt(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]);
    double low=fmin(a[1],fmin(b[1],c[1])),high=fmax(a[1],fmax(b[1],c[1]));
    /* Imported roofs have up to one PS1 world-unit rounding variation. */
    double loopLow=INFINITY,loopHigh=-INFINITY;
    for(size_t i=0;i<count;i++){loopLow=fmin(loopLow,points[i][1]);loopHigh=fmax(loopHigh,points[i][1]);}
    /* A shallow warped foundation return may require a narrow side sliver. */
    if(loopHigh-loopLow<=10)return length*.5;
    if(length>0.0001 && high-low>1.0 && !(high-low<=20 && fabs(n[1])>length*.98)){
        /* Walls and sloping roof returns require an exterior supporting
         * plane; arbitrary diagonals through the building are rejected. */
        int positive=0,negative=0;
        if(fabs(n[1])<=length*0.05){
            /* Each horizontal slice of a simple missing wall has two
             * boundary endpoints. Use their actual plane, including a
             * concave building joined to a second tower. This prevents
             * a shorter diagonal from cutting into a recessed facade. */
            int tested=0;
            for(size_t band=0;band<=count;band++){
                double lower=band==count?low:points[band][1];
                if(lower<low||lower>=high)continue;
                double upper=high;for(size_t j=0;j<count;j++)if(points[j][1]>lower&&points[j][1]<upper)upper=points[j][1];
                if(upper-lower<0.001)continue;double y=(lower+upper)*.5;
                unsigned crossings=0;int onPlane=1;
                for(size_t j=0;j<count;j++){
                    const double *p=points[j],*q=points[(j+1)%count];
                    if((p[1]<y)==(q[1]<y))continue;
                    double t=(y-p[1])/(q[1]-p[1]),d=0;
                    for(int k=0;k<3;k++)d+=n[k]*(p[k]+t*(q[k]-p[k])-a[k]);
                    if(fabs(d)>length*3)onPlane=0;crossings++;
                }
                if(crossings==2){if(!onPlane)return INFINITY;tested=1;}
            }
            if(tested)return length*.5;
        }
        for(size_t i=0;i<count;i++){
            const double *start=points[i],*end=points[(i+1)%count];
            double t0=0,t1=1,dy=end[1]-start[1];
            if(fabs(n[1])<=length*0.05){
                /* A cornice above this wall may overhang it. Test the
                 * actual wall height band, including crossing loop edges. */
                double lower=low+0.0001,upper=high-0.0001;
                if(fabs(dy)<1e-10){if(start[1]<lower||start[1]>upper)continue;}
                else {double u=(lower-start[1])/dy,v=(upper-start[1])/dy;
                    t0=fmax(0,fmin(u,v));t1=fmin(1,fmax(u,v));if(t0>t1)continue;}
            }
            for(int sample=0;sample<2;sample++){double t=sample?t1:t0,d=0;
                for(int k=0;k<3;k++)d+=n[k]*(start[k]+t*(end[k]-start[k])-a[k]);
                if(d>length)positive=1;if(d<-length)negative=1;}
        }
        if(positive&&negative)return INFINITY;
    }
    return length*0.5;
}
static int Emit(const double (*p)[3],size_t n,const unsigned *split,
                 unsigned i,unsigned j,unsigned (*out)[3],size_t *used) {
    if(j<=i+1)return 1;
    unsigned k=split[(size_t)i*n+j];
    if(k<=i||k>=j)return 0;
    if(!Emit(p,n,split,i,k,out,used)||!Emit(p,n,split,k,j,out,used))return 0;
    if(Area(p[i],p[k],p[j],p,n)>0.0001){out[*used][0]=j;out[*used][1]=k;out[*used][2]=i;(*used)++;}
    return 1;
}
int BuildingShellTriangulate(const double (*p)[3],size_t n,
                             unsigned (*out)[3],size_t capacity,size_t *used) {
    if(used)*used=0;
    if(!p||!out||!used||n<3||n>128||capacity<n-2)return 0;
    for(size_t i=0;i<n;i++)for(int k=0;k<3;k++)if(!isfinite(p[i][k])||fabs(p[i][k])>10000000)return 0;
    for(size_t i=0;i<n;i++)for(size_t j=i+1;j<n;j++){
        double d=0;for(int k=0;k<3;k++)d+=(p[i][k]-p[j][k])*(p[i][k]-p[j][k]);
        if(d<0.0001)return 0;
    }
    double *cost=malloc(n*n*sizeof(*cost));unsigned *split=calloc(n*n,sizeof(*split));
    if(!cost||!split){free(cost);free(split);return 0;}
    for(size_t i=0;i<n*n;i++)cost[i]=INFINITY;
    for(size_t i=0;i+1<n;i++)cost[i*n+i+1]=0;
    for(size_t gap=2;gap<n;gap++)for(size_t i=0;i+gap<n;i++){
        size_t j=i+gap;
        for(size_t k=i+1;k<j;k++){
            double c=cost[i*n+k]+cost[k*n+j]+Area(p[i],p[k],p[j],p,n);
            if(c<cost[i*n+j]){cost[i*n+j]=c;split[i*n+j]=(unsigned)k;}
        }
    }
    int ok=isfinite(cost[n-1])&&Emit(p,n,split,0,(unsigned)n-1,out,used);
    free(cost);free(split);return ok;
}
