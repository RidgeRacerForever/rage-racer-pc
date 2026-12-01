/* Semantic values only. The own HUD never borrows or mutates offline VRAM. */
#include "port/hud_layout.h"
#include "render/session_provider.h"
#include "game/race.h"
#include "game/race_internal.h"
#include "game/race_hud_internal.h"
#include "game/player_car_internal.h"
#include "game/scene_runtime.h"
#include "game/state.h"
#include "game/render.h"
#include "rage/hud_config.h"
#include <string.h>
static int CurrentLapTime(const HudRaceState *state){
 int lap=state->lap;if(lap>state->laps)lap=state->laps;if(lap>6)lap=6;
 return lap>=1?state->lapTimes[lap-1]:0;
}
int PortRaceHudRead(
HudRaceState *out){
 if(!out)return 0;memset(out,0,sizeof(*out));out->showTimes=HudShowLapTimes();out->edgeAnchors=HudAnchorEdges();
 if(SessionProviderActive()){
  RageSessionHud h;if(!SessionProviderHud(&h))return 0;
  out->visible=1;out->countdown=h.countdown?(int)((h.countdown+49)/50):0;
  out->go=h.phase==2&&h.elapsed<50;out->finished=h.finished||h.phase==3;
  out->lap=h.lap;out->laps=h.laps;out->position=h.position;out->entrants=h.entrants;
  out->recordTime=h.bestLap;out->wrongWay=h.wrongWay;out->total=h.total;
  memcpy(out->lapTimes,h.lapTimes,sizeof(out->lapTimes));
  out->current=CurrentLapTime(out);return 1;
 }
 if(g_SceneId!=12&&g_SceneId!=17)return 0;
 out->visible=1;out->replay=g_SceneId==17;out->fade=out->replay?g_FadeLevel:0;
 out->lap=g_PlayerCar.lap;out->laps=g_LapCount;out->position=g_PlayerCar.drive.racePosition;
 out->entrants=RaceHasRivals()?(g_DuelRaceActive?2:12):0;out->total=g_RaceTotalTime;
 memcpy(out->lapTimes,g_PlayerCar.lapTimes.table.milliseconds,sizeof(out->lapTimes));
 out->current=CurrentLapTime(out);
 if(!out->replay){
  RaceScene *race=SceneRuntimeRace();out->recordTime=race->timing.bestLap;
  out->showLimit=RaceHasRivals()&&HudShowTimeLimit();out->timeRemaining=race->timeRemaining/RACE_FRAMES_PER_SECOND;
  out->splitVisible=!RaceHasRivals()&&SplitDeltaVisible(race->timing.splitTimer,race->timing.sectorIndex,race->timing.splitSign,g_LapCount,g_PlayerCar.lap);
  out->splitDelta=race->timing.splitDelta*(race->timing.splitSign>0?-1:1);
  if(g_RacePhase==RACE_PHASE_COUNTDOWN&&g_SceneTimer>=120&&g_SceneTimer<211)out->countdown=(209-g_SceneTimer)/30+1;
  out->ready=g_RacePhase==RACE_PHASE_COUNTDOWN&&g_SceneTimer>=105&&g_SceneTimer<120;
  out->go=g_RacePhase==RACE_PHASE_ACTIVE&&g_SceneTimer>=211&&g_SceneTimer<241;
  out->finished=g_RacePhase==RACE_PHASE_FINISHED;if(out->finished)out->fade=race->fadeTimer*2;
  out->wrongWay=g_PlayerCar.facingBackwards!=g_RaceSeries&&g_WrongWayTimer>10;
 }
 return 1;
}
