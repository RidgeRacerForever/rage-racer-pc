#include "hud_layout.h"
#include <stdio.h>
#include <math.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,#x);return 1;}}while(0)
static int Find(const HudArtDraw *d,int n,int art){for(int i=0;i<n;i++)if(d[i].art==art)return 1;return 0;}
int main(void){
 SDL_Surface *image=HudArtLoad();CHECK(image&&image->w==2048&&image->h==2048&&image->format==SDL_PIXELFORMAT_RGBA32);
 for(int i=0;i<HUD_ART_COUNT;i++){
  const HudArtRegion *a=HudArtGet(i);CHECK(a&&a->x>=4&&a->y>=4&&a->w>0&&a->h>0&&a->x+a->w<image->w&&a->y+a->h<image->h);
  int visible=0;for(int y=a->y;y<a->y+a->h;y++)for(int x=a->x;x<a->x+a->w;x++){const unsigned char *p=(const unsigned char *)image->pixels+y*image->pitch+x*4;CHECK(p[0]<=p[3]&&p[1]<=p[3]&&p[2]<=p[3]);visible+=p[3]>64;}CHECK(visible>10);
  for(int j=0;j<i;j++){const HudArtRegion *b=HudArtGet(j);CHECK(a->x>=b->x+b->w||a->x+a->w<=b->x||a->y>=b->y+b->h||a->y+a->h<=b->y);}
 }
 CHECK(!HudArtGet(-1)&&!HudArtGet(HUD_ART_COUNT));SDL_DestroySurface(image);
 HudRaceState state={.visible=1,.position=1,.entrants=12,.lap=2,.laps=3,.recordTime=60123,.showTimes=1,.showLimit=1,.timeRemaining=584,.edgeAnchors=1};
 state.lapTimes[0]=61234;state.lapTimes[1]=9876;HudArtDraw draws[HUD_DRAW_CAPACITY];
 int count=HudBuildLayout(&state,1280,draws,HUD_DRAW_CAPACITY);CHECK(count>30&&count<HUD_DRAW_CAPACITY);CHECK(draws[0].art==HUD_ART_RANK&&draws[1].art==HUD_ART_GOLD_0&&draws[2].art==HUD_ART_GOLD_0+1);CHECK(Find(draws,count,HUD_ART_RECORD)&&Find(draws,count,HUD_ART_TIME_LIMIT));
 state.position=12;count=HudBuildLayout(&state,1280,draws,HUD_DRAW_CAPACITY);CHECK(draws[1].art==HUD_ART_WHITE_0+1&&draws[2].art==HUD_ART_WHITE_0+2);
 for(int aspect=0;aspect<2;aspect++)for(int laps=1;laps<=6;laps++)for(int anchors=0;anchors<2;anchors++){
  state.laps=laps;state.edgeAnchors=anchors;float width=aspect?1280:960;count=HudBuildLayout(&state,width,draws,HUD_DRAW_CAPACITY);
  for(int i=0;i<count;i++)CHECK(isfinite(draws[i].x)&&draws[i].x>=0&&draws[i].y>=0&&draws[i].x+draws[i].w<=width+.1f&&draws[i].y+draws[i].h<=720);
 }
 state.showTimes=state.showLimit=0;count=HudBuildLayout(&state,1280,draws,HUD_DRAW_CAPACITY);CHECK(!Find(draws,count,HUD_ART_RECORD)&&!Find(draws,count,HUD_ART_TIME_LIMIT));
 state.entrants=0;state.showTimes=1;state.splitVisible=1;state.splitDelta=-1234;count=HudBuildLayout(&state,1280,draws,HUD_DRAW_CAPACITY);CHECK(Find(draws,count,HUD_ART_TIME_ATTACK)&&Find(draws,count,HUD_ART_MINUS)&&!Find(draws,count,HUD_ART_RANK));
 state.ready=1;count=HudBuildLayout(&state,1280,draws,HUD_DRAW_CAPACITY);CHECK(Find(draws,count,HUD_ART_READY));state.ready=0;
 state.countdown=3;count=HudBuildLayout(&state,1280,draws,HUD_DRAW_CAPACITY);CHECK(Find(draws,count,HUD_ART_THREE));
 state.countdown=0;state.go=1;count=HudBuildLayout(&state,1280,draws,HUD_DRAW_CAPACITY);CHECK(Find(draws,count,HUD_ART_GO));
 state.go=0;state.wrongWay=1;count=HudBuildLayout(&state,1280,draws,HUD_DRAW_CAPACITY);CHECK(Find(draws,count,HUD_ART_WRONG_WAY));
 state.finished=1;count=HudBuildLayout(&state,1280,draws,HUD_DRAW_CAPACITY);CHECK(Find(draws,count,HUD_ART_FINISH)&&!Find(draws,count,HUD_ART_WRONG_WAY));
 state.replay=1;state.fade=128;count=HudBuildLayout(&state,1280,draws,HUD_DRAW_CAPACITY);CHECK(count==1&&draws[0].art==HUD_ART_REPLAY&&draws[0].alpha>.49f&&draws[0].alpha<.51f);
 state.fade=255;CHECK(!HudBuildLayout(&state,1280,draws,HUD_DRAW_CAPACITY));state.fade=0;state.visible=0;CHECK(!HudBuildLayout(&state,1280,draws,HUD_DRAW_CAPACITY));
 puts("own HUD: complete embedded atlas, premultiplication, semantic counters, aspect/anchors, visibility, announcements, fade and replay passed");return 0;
}
