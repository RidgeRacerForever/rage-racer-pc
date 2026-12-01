#include "game/race_grid.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(void){
 const char *disc=getenv("RAGE_TEST_DISC");if(!disc||!*disc)return 77;
 RaceData *data=LoadRaceDisc(disc);CHECK(data);
 TrackData *track=CopyRaceTrack(data,0,0);CHECK(track);
 RaceEntrant entrants[DRIVER_SEAT_LIMIT]={0};
 for(int i=0;i<2;i++)entrants[i]=(RaceEntrant){.kind=RACE_SEAT_HUMAN,.grid=i,.model=0,.seed=123u+(u32)i};
 RaceSim race;CHECK(InitRaceGrid(&race,data,track,entrants,NULL,3,0));
 race.drivers[1].car=race.drivers[0].car; // same place and velocity: the reported lock
 int startX=race.drivers[0].car.x,startZ=race.drivers[0].car.z;
 CHECK(StartRaceSim(&race,0));
 DriverInput input={.steering={.mode=STEERING_AUTOMATIC},.throttle=256};
 for(int tick=0;tick<1500;tick++){
  // Automatic steering is server-authored; network input validation rejects it.
  race.drivers[0].input=race.drivers[1].input=input;CHECK(StepRaceSim(&race));
 }
 for(int i=0;i<2;i++){
  PlayerCarRuntime *car=&race.drivers[i].car;
  int64_t dx=(int64_t)car->x-startX,dz=(int64_t)car->z-startZ;
  printf("seat=%d speed=%d distanceSquared=%lld\n",i,car->speed,(long long)(dx*dx+dz*dz));
  CHECK(car->speed>80&&dx*dx+dz*dz>250000);
 }
 int64_t separationX=(int64_t)race.drivers[0].car.x-race.drivers[1].car.x;
 int64_t separationZ=(int64_t)race.drivers[0].car.z-race.drivers[1].car.z;
 CHECK(separationX*separationX+separationZ*separationZ>4096);
 FreeTrackData(track);FreeRaceData(data);return 0;
}
