#include "game/car_collision_internal.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(void){
    DriverHull hull={g_PlayerHullPoints,g_OpponentHullCorners};
    for(int yaw=0;yaw<4096;yaw+=512){
        PlayerCarRuntime a={0},b={0};a.bodyYaw=b.bodyYaw=(s16)yaw;
        a.speed=b.speed=500;a.drive.drivetrainTorque=b.drive.drivetrainTorque=10000;
        b.x=10;
        DriverContact hit=FindDriverContact(&a,&hull,&b,&hull,100000);
        CHECK(hit.firstRegion||hit.secondRegion);
        CHECK(SeparateDriverContact(&a,&hull,&b,&hull));
        hit=FindDriverContact(&a,&hull,&b,&hull,100000);
        CHECK(!hit.firstRegion&&!hit.secondRegion);
        CHECK(a.speed==500&&b.speed==500&&a.drive.drivetrainTorque==10000&&b.drive.drivetrainTorque==10000);
        PlayerCarRuntime previous=a;
        for(int i=0;i<100;i++)CHECK(!SeparateDriverContact(&a,&hull,&b,&hull));
        CHECK(!memcmp(&a,&previous,sizeof(a)));
    }
    PlayerCarRuntime a={0},b={0};
    CHECK(SeparateDriverContact(&a,&hull,&b,&hull)); // even zero relative velocity, same centre
    CHECK(!SeparateDriverContact(&a,&hull,&b,&hull));
    a=(PlayerCarRuntime){0};b=(PlayerCarRuntime){.y=100};
    CHECK(!SeparateDriverContact(&a,&hull,&b,&hull)); // an overpass is not a car contact
    puts("overlap clears without a velocity impulse, torque loss or repeated drift");return 0;
}
