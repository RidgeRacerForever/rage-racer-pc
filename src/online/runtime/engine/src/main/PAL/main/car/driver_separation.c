#include "game/car_collision_internal.h"
#include "game/hull_rotation.h"
#include "game/integer.h"
#include <stdint.h>

/* Retail impulses assume a player hitting an AI car. Two player drivetrains
 * at the same velocity produce a zero impulse and can keep overlapping while
 * losing torque every step. Resolve penetration independently of velocity.
 * Use the actual projected hulls and their shortest separating axis. */
int SeparateDriverContact(PlayerCarRuntime *a, const DriverHull *ah,
                          PlayerCarRuntime *b, const DriverHull *bh) {
    if(!a||!b||a==b||!ah||!bh||!ah->points||!bh->points||!ah->corners||!bh->corners)return 0;
    int64_t height=(int64_t)a->y-b->y;
    if(a->activeFlag==-1||b->activeFlag==-1||height>=60||height<=-60)return 0;
    const PlayerCarRuntime *cars[2]={a,b};const DriverHull *hulls[2]={ah,bh};
    int64_t p[2][4][2];
    for(int c=0;c<2;c++){
        HullAxes axes=BuildHullAxes(cars[c]->bodyPitch,cars[c]->bodyYaw,cars[c]->bodyRoll);
        int minX=0,maxX=0,minZ=0,maxZ=0;
        /* The player outline and the opponent probe differ. Clear their union
         * so the next directional query cannot immediately hit the same pair. */
        for(int i=0;i<10;i++){
            const CarHullPoint *v=i<6?&hulls[c]->points[i]:&hulls[c]->corners[i-6];
            if(v->x<minX)minX=v->x;
            if(v->x>maxX)maxX=v->x;
            if(v->z<minZ)minZ=v->z;
            if(v->z>maxZ)maxZ=v->z;
        }
        for(int i=0;i<4;i++){
            CarHullPoint corner={(s16)(i&1?maxX:minX),(s16)(i&2?minZ:maxZ)};
            LVec v=RotateHullPoint(&axes,&corner);
            p[c][i][0]=(int64_t)cars[c]->x+v.x;p[c][i][1]=(int64_t)cars[c]->z+v.z;
        }
    }
    double best=-1;int64_t bx=0,bz=0,depth=0,denom=1;
    for(int c=0;c<2;c++)for(int edge=1;edge<=2;edge++){
        int64_t nx=-(p[c][edge][1]-p[c][0][1]),nz=p[c][edge][0]-p[c][0][0];
        int64_t length=nx*nx+nz*nz;if(!length)continue;
        int64_t lo[2],hi[2];
        for(int k=0;k<2;k++){
            lo[k]=hi[k]=p[k][0][0]*nx+p[k][0][1]*nz;
            for(int i=1;i<4;i++){int64_t v=p[k][i][0]*nx+p[k][i][1]*nz;if(v<lo[k])lo[k]=v;if(v>hi[k])hi[k]=v;}
        }
        if(hi[0]<=lo[1]||hi[1]<=lo[0])return 0;
        int64_t negative=hi[0]-lo[1],positive=hi[1]-lo[0];
        int64_t d=negative<positive?negative:positive;
        double metric=(double)d*(double)d/(double)length;
        if(best<0||metric<best){best=metric;bx=negative<positive?-nx:nx;bz=negative<positive?-nz:nz;depth=d;denom=length;}
    }
    if(best<0)return 0;
    /* One extra world unit on each axis clears integer rounding and touching
     * boundaries. Apply equal and opposite shifts; preserve speed and inputs. */
    int64_t x=bx*depth/denom,z=bz*depth/denom;
    if(bx)x+=bx>0?2:-2;
    if(bz)z+=bz>0?2:-2;
    int64_t ax=x/2,az=z/2;
    a->x=WrapSigned32((int64_t)a->x+ax);a->z=WrapSigned32((int64_t)a->z+az);
    b->x=WrapSigned32((int64_t)b->x-(x-ax));b->z=WrapSigned32((int64_t)b->z-(z-az));
    return 1;
}
