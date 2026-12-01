#include "hud_layout.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>
typedef struct Build {HudArtDraw *draws;int count,capacity;float alpha;} Build;
static float Sprite(Build *b,int id,float x,float y,float height,float maxWidth,unsigned color){
 const HudArtRegion *r=HudArtGet(id);if(!r||!r->h||height<=0)return 0;
 float w=height*r->w/r->h;if(maxWidth>0&&w>maxWidth){height*=maxWidth/w;w=maxWidth;}
 if(b&&b->count<b->capacity)b->draws[b->count++]=(HudArtDraw){id,x,y,w,height,color,b->alpha};return w;
}
static int Glyph(int ch){
 if(ch>='0'&&ch<='9')return HUD_ART_WHITE_0+ch-'0';
 switch(ch){case ':':return HUD_ART_COLON;case '.':return HUD_ART_DOT;case '/':return HUD_ART_SLASH;case '-':return HUD_ART_MINUS;case '+':return HUD_ART_PLUS;case '\'':return HUD_ART_APOSTROPHE;case '"':return HUD_ART_QUOTE;default:return -1;}
}
static float Text(Build *b,const char *text,float x,float y,float height,unsigned color){
 float start=x;
 for(const unsigned char *p=(const unsigned char *)text;*p;p++){
  int id=Glyph(*p);if(id<0){x+=height*.3f;continue;}
  float h=height,offset=0,advance=height*1.1f;
  if(*p=='\''||*p=='"'){h*=.32f;offset=height*.02f;advance=height*(*p=='"'?.55f:.27f);}
  else if(*p==':'){h*=.65f;offset=height*.15f;advance=height*.37f;}
  else if(*p=='.'){h*=.22f;offset=height*.78f;advance=height*.28f;}
  else if(*p=='-'){h*=.18f;offset=height*.42f;advance=height*.74f;}
  else if(*p=='+'){h*=.65f;offset=height*.18f;advance=height*.74f;}
  else if(*p=='/'){advance=height*.63f;}
  const HudArtRegion *r=HudArtGet(id);float w=h*r->w/r->h;
  if(w>advance){w=advance;}
  if(b&&b->count<b->capacity)b->draws[b->count++]=(HudArtDraw){id,x+(advance-w)*.5f,y+offset,w,h,color,b->alpha};
  x+=advance;
 }
 return x-start;
}
static void RightText(Build *b,const char *s,float right,float y,float h,unsigned color){float w=Text(NULL,s,0,0,h,color);Text(b,s,right-w,y,h,color);}
static void Time(char *out,size_t size,int ms){
 if(ms<0||ms>=3600000)snprintf(out,size,"-'--\"---");else snprintf(out,size,"%d'%02d\"%03d",ms/60000,ms/1000%60,ms%1000);
}
int HudBuildLayout(const HudRaceState *s,float width,HudArtDraw *out,int capacity){
 if(!s||!s->visible||!out||capacity<=0||width<720)return 0;
 Build b={out,0,capacity,1-(s->fade<0?0:s->fade>255?255:s->fade)/255.0f};
 if(b.alpha<=0)return 0;
 float inset=s->edgeAnchors?25:width>1100?145:25,left=inset,right=width-inset;char text[64];
 if(s->replay){Sprite(&b,HUD_ART_REPLAY,left,28,28,150,0xffffff);return b.count;}
 if(s->entrants>0){
  Sprite(&b,HUD_ART_RANK,left,38,44,180,0xffffff);
  int position=s->position<1?1:s->position>99?99:s->position;
  snprintf(text,sizeof(text),"%02d",position);float x=left;
  for(const char *p=text;*p;p++)x+=Sprite(&b,(position<=3?HUD_ART_GOLD_0:HUD_ART_WHITE_0)+*p-'0',x,94,80,95,0xffffff)+3;
  snprintf(text,sizeof(text),"/%d",s->entrants>99?99:s->entrants);Text(&b,text,x+7,145,29,0xffffff);
 }else{
  Sprite(&b,HUD_ART_TIME_ATTACK,left,38,38,240,0xffffff);
  Sprite(&b,HUD_ART_LAP_TIME,left,94,20,180,0xffffff);Time(text,sizeof(text),s->current);Text(&b,text,left,127,30,0xffffff);
  if(s->showTimes&&s->splitVisible){int64_t value=s->splitDelta;if(value<0)value=-value;if(value>999999)value=999999;
   snprintf(text,sizeof(text),"%c%lld.%03lld",s->splitDelta<0?'-':'+',(long long)value/1000,(long long)value%1000);
   Text(&b,text,left,177,26,s->splitDelta<0?0x9cffb1:0xff8c7e);
  }
 }
 if(s->showTimes){
  const HudArtRegion *record=HudArtGet(HUD_ART_RECORD);float w=44.0f*record->w/record->h;
  Sprite(&b,HUD_ART_RECORD,right-w,38,44,230,0xffffff);Time(text,sizeof(text),s->recordTime);RightText(&b,text,right,95,28,0xffffff);
  int laps=s->laps<1?1:s->laps>6?6:s->laps;
  for(int i=0;i<laps;i++){
   float y=137+i*32.0f;snprintf(text,sizeof(text),"%d:",i+1);Text(&b,text,right-230,y,21,0xffffff);
   Time(text,sizeof(text),i<s->lap?s->lapTimes[i]:-1);RightText(&b,text,right,y,23,0xffffff);
  }
 }
 if(s->showLimit){
  Sprite(&b,HUD_ART_TIME_LIMIT,left,594,26,220,0xffffff);
  int seconds=s->timeRemaining<0?0:s->timeRemaining>5999?5999:s->timeRemaining;
  snprintf(text,sizeof(text),"%d'%02d\"",seconds/60,seconds%60);Text(&b,text,left+26,635,30,seconds<15?0xff9380:0xffffff);
 }
 if(s->countdown>0||s->ready||s->go||s->finished){
  int id=s->finished?HUD_ART_FINISH:s->go?HUD_ART_GO:s->ready?HUD_ART_READY:s->countdown>=3?HUD_ART_THREE:s->countdown==2?HUD_ART_TWO:HUD_ART_ONE;
  float h=s->countdown>0?110:78;const HudArtRegion *r=HudArtGet(id);float w=h*r->w/r->h;
  if(w>width*.60f){h*=width*.60f/w;w=width*.60f;}
  Sprite(&b,id,(width-w)*.5f,246,h,w,0xffffff);
 }else if(s->wrongWay){
  const HudArtRegion *r=HudArtGet(HUD_ART_WRONG_WAY);float h=35,w=h*r->w/r->h;
  Sprite(&b,HUD_ART_WRONG_WAY,(width-w)*.5f,190,h,width*.5f,0xffffff);
 }
 return b.count;
}
