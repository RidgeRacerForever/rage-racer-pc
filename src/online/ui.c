#include "online.h"
#include "game/asset.h"
#include "core_api.h"
#include "rage/render_world_game.h"
#include "port/menu_console.h"
#include "port/menu_studio.h"
#include "model.h"
#include "port/analog_pad.h"
#include "game/state.h"
#include "game/input_internal.h"
#include "game/car.h"
#include "game/car_internal.h"
#include "port/graphics_overlay.h"
#include "port/port_config.h"
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "port/runtime_config.h"
#include "port/main_menu_ui.h"
#include "port/console_online.h"
#include "port/console_controls.h"
#include "port/console_settings.h"
#include "game/audio.h"
#include "psyz/audio.h"
void PortUpdateForceFeedback(void);
static OverlayLayout layout;
static int garageDragging,tireDragging;
static void activate(SDL_Window*w,int direction){
    const OnlineView*v=OnlineViewState();if(v->selected<0||v->selected>=v->count)return;
    const OnlineRow*r=&v->rows[v->selected];if(!r->enabled)return;
    OnlineAction action=r->action;int argument=r->argument;
    if(v->editing==(int)action&&r->editable)return;
    if(v->editing){if(action==OA_BACK || v->editing==OA_CHAT)OnlineCancelEditing();else OnlineFinishEditing();if(w)SDL_StopTextInput(w);}
    if(!direction && (action==OA_PAINT_BODY || action==OA_PAINT_ACCENT))action=OA_PALETTE;
    if(direction==0 && v->screen==OS_DRIVER_SETUP){
        if(action==OA_BROWSE_MODEL)action=OA_PREFERRED_CAR;
        if(action==OA_CAR)action=OA_BACK;
    }
    if(action==OA_SETTINGS){PortGraphicsOverlayOpen();return;}
    OnlineActionDo(action,argument,direction);
    if(OnlineViewState()->editing&&w){if(action!=OA_CHAT && action!=OA_CODE_SUBMIT)OnlineSelectText();SDL_StartTextInput(w);}
}
static void adjust(SDL_Window *w,const OnlineView *v,int direction){

    int target=OnlineBrowserMove(v,1,direction);
    if(target>=0){OnlineSelect(target);return;}
    if(v->selected>=0 && v->selected<v->count && v->rows[v->selected].action==OA_CHAT){
        OnlineActionDo(OA_CHAT_SCROLL,0,direction);return;
    }
    if(v->screen==OS_ROOM_SETTINGS && v->selected>=v->rulesFirst &&
       (v->rows[v->selected].action==OA_BACK || v->rows[v->selected].action==OA_RULES_DONE)){
        OnlineSelect(v->count-(direction<0 && v->rows[v->rulesFirst].enabled?2:1));
        return;
    }
    if(v->screen==OS_CONFIRM_LEAVE)OnlineSelect(v->count-(direction<0?2:1));
    else if(v->selected>=0 && v->selected<v->count && ConsoleOnlineAdjustable(v->rows[v->selected].action))
        activate(w,direction);
}
int OnlineEvent(const SDL_Event*e,SDL_Window*w){
    if(!OnlineActive())return 0;const OnlineView*v=OnlineViewState();
    if(v->screen!=OS_DRIVER_SETUP || !v->hasGarageCar ||
       e->type==SDL_EVENT_WINDOW_FOCUS_LOST || e->type==SDL_EVENT_MOUSE_BUTTON_UP)
        garageDragging=tireDragging=0;
    if(e->type==SDL_EVENT_KEY_DOWN){
        SDL_Scancode key=e->key.scancode;
        if(key==SDL_SCANCODE_ESCAPE){if(!e->key.repeat)OnlinePauseMenu();if(w&&!OnlineViewState()->editing)SDL_StopTextInput(w);return 1;}
        if((v->screen==OS_ROOM || v->screen==OS_CHAT || v->screen==OS_ARCADE) &&
           (key==SDL_SCANCODE_PAGEUP || key==SDL_SCANCODE_PAGEDOWN)){
            OnlineActionDo(OA_CHAT_SCROLL,0,key==SDL_SCANCODE_PAGEUP?-1:1);return 1;
        }
        if(v->screen==OS_JOIN_CODE && key==SDL_SCANCODE_TAB){
            if(e->key.repeat)return 1;
            if(v->editing){OnlineFinishEditing();if(w)SDL_StopTextInput(w);}
            int first=v->count-3;
            int next=(v->selected-first+((e->key.mod&SDL_KMOD_SHIFT)?2:1))%3;
            OnlineSelect(first+next);
            if(next==0)activate(w,0);
            return 1;
        }
        if(v->editing){
            if((e->key.mod&(SDL_KMOD_CTRL|SDL_KMOD_GUI))&&key==SDL_SCANCODE_A){OnlineSelectText();return 1;}
            if((e->key.mod&(SDL_KMOD_CTRL|SDL_KMOD_GUI))&&key==SDL_SCANCODE_V){char*p=SDL_GetClipboardText();if(p){OnlineText(p);SDL_free(p);}return 1;}
            if(key==SDL_SCANCODE_BACKSPACE)OnlineBackspace();
            if(key==SDL_SCANCODE_RETURN||key==SDL_SCANCODE_KP_ENTER){if(e->key.repeat)return 1;int code=v->editing==OA_CODE_INPUT;OnlineFinishEditing();if(code)OnlineActionDo(OA_CODE_SUBMIT,0,1);if(w && !v->editing)SDL_StopTextInput(w);}return 1;
        }
        if(v->panel){if(key==SDL_SCANCODE_UP)OnlineSelect(OnlineNextRow(v,-1));
            else if(key==SDL_SCANCODE_DOWN)OnlineSelect(OnlineNextRow(v,1));
            else if(!e->key.repeat&&(key==SDL_SCANCODE_LEFT||key==SDL_SCANCODE_RIGHT))adjust(w,v,key==SDL_SCANCODE_LEFT?-1:1);
            else if(!e->key.repeat&&(key==SDL_SCANCODE_RETURN||key==SDL_SCANCODE_KP_ENTER||key==SDL_SCANCODE_SPACE))activate(w,0);return 1;}
    }else if(e->type==SDL_EVENT_TEXT_INPUT&&v->editing){OnlineText(e->text.text);return 1;}
    else if(e->type==SDL_EVENT_GAMEPAD_BUTTON_DOWN){
        if(e->gbutton.button==SDL_GAMEPAD_BUTTON_START||e->gbutton.button==SDL_GAMEPAD_BUTTON_EAST){OnlinePauseMenu();if(w&&!OnlineViewState()->editing)SDL_StopTextInput(w);return 1;}
        if(v->panel){switch(e->gbutton.button){case SDL_GAMEPAD_BUTTON_DPAD_UP:OnlineSelect(OnlineNextRow(v,-1));break;case SDL_GAMEPAD_BUTTON_DPAD_DOWN:OnlineSelect(OnlineNextRow(v,1));break;case SDL_GAMEPAD_BUTTON_DPAD_LEFT:case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:adjust(w,v,e->gbutton.button==SDL_GAMEPAD_BUTTON_DPAD_LEFT?-1:1);break;case SDL_GAMEPAD_BUTTON_SOUTH:activate(w,0);break;default:break;}return 1;}
    }else if(v->panel && e->type==SDL_EVENT_MOUSE_WHEEL && layout.scale>0 &&
             (v->screen==OS_ROOM || v->screen==OS_ARCADE || v->screen==OS_CHAT)){
        float density=w?SDL_GetWindowPixelDensity(w):1;
        float y=(e->wheel.mouse_y*density-layout.y)/layout.scale;
        float x=PortOnlinePanelPointerX((e->wheel.mouse_x*density-layout.x)/layout.scale,y);
        ConsoleRect chatBox=OnlineChatPanel(v);
        if(ConsoleContains(chatBox,x,y)){
            int ticks=SDL_clamp(e->wheel.integer_y,-ONLINE_CHAT_LINES,ONLINE_CHAT_LINES);
            if(e->wheel.direction==SDL_MOUSEWHEEL_FLIPPED)ticks=-ticks;
            for(int i=0;i<SDL_abs(ticks);i++)OnlineActionDo(OA_CHAT_SCROLL,0,ticks>0?-1:1);
        }
        return 1;
    }else if(v->panel&&(e->type==SDL_EVENT_MOUSE_MOTION||e->type==SDL_EVENT_MOUSE_BUTTON_DOWN)){
        float density=w?SDL_GetWindowPixelDensity(w):1;float x=(e->type==SDL_EVENT_MOUSE_MOTION?e->motion.x:e->button.x)*density;
        float y=(e->type==SDL_EVENT_MOUSE_MOTION?e->motion.y:e->button.y)*density;
        if(layout.scale<=0)return 1;
        float localX=(x-layout.x)/layout.scale,localY=(y-layout.y)/layout.scale;
        localX=PortOnlinePanelPointerX(localX,localY);
        if(!v->customizing)tireDragging=0;
        if(tireDragging && e->type==SDL_EVENT_MOUSE_MOTION){
            if(e->motion.state&SDL_BUTTON_LMASK){
                ConsoleRect box=ConsoleOnlineRow(v,v->selected);
                OnlineActionDo(OA_TIRE_BALANCE,ConsoleSliderIndex(ConsoleTireRail(box,CONSOLE_TIRE_ONLINE),localX,5),0);
                return 1;
            }
            tireDragging=0;
        }
        if(e->type==SDL_EVENT_MOUSE_MOTION && garageDragging){
            if(e->motion.state&SDL_BUTTON_LMASK){
                OnlineGarageDrag(e->motion.xrel*density/layout.scale,e->motion.yrel*density/layout.scale);
                return 1;
            }
            garageDragging=0;
        }
        if(v->screen==OS_DRIVER_SETUP && !v->customizing && v->count && v->rows[0].enabled){
            int dir=ConsoleContains(OnlineGarageArrow(-1),localX,localY)?-1:
                    ConsoleContains(OnlineGarageArrow(1),localX,localY)?1:0;
            if(dir){
                OnlineSelect(0);
                if(e->type==SDL_EVENT_MOUSE_BUTTON_DOWN && e->button.button==SDL_BUTTON_LEFT)activate(w,dir);
                return 1;
            }
        }
        ConsoleRect carView={v->customizing?ONLINE_PAINT_X:ONLINE_GARAGE_X,ONLINE_GARAGE_Y,ONLINE_GARAGE_W,548-ONLINE_GARAGE_Y};
        if(v->screen==OS_DRIVER_SETUP && v->hasGarageCar){
            if(e->type==SDL_EVENT_MOUSE_BUTTON_DOWN && e->button.button==SDL_BUTTON_LEFT &&
               ConsoleContains(carView,localX,localY)){
                garageDragging=1;return 1;
            }
        }
        for(int row=0;row<v->count;row++){
            ConsoleRect box=ConsoleOnlineRow(v,row);
            if(!ConsoleContains(box,localX,localY))continue;
            if((v->screen==OS_PLAYERS || v->screen==OS_ROOM_SETTINGS || v->screen==OS_RESULTS) && !v->rows[row].enabled)return 1;
            if((v->screen==OS_JOIN_CODE || v->editing==OA_CHAT) && v->editing && e->type==SDL_EVENT_MOUSE_MOTION)return 1;
            OnlineSelect(row);
            if(e->type==SDL_EVENT_MOUSE_BUTTON_DOWN && e->button.button==SDL_BUTTON_LEFT){
                const OnlineRow *r=&v->rows[row];
                const char *const *names;int current;
                int choices=ConsoleOnlineChoices(r,&names,&current);
                if(r->action==OA_PAINT_BODY || r->action==OA_PAINT_ACCENT){
                    if(r->enabled && localY<box.y+44){
                        OnlineActionDo(OA_PALETTE,r->argument,0);
                    }else if(r->enabled && v->openPalette==r->argument){
                        for(int k=0;k<18;k++)if(ConsoleContains(ConsoleOnlineSwatch(box,k),localX,localY)){
                            OnlineActionDo(r->action,k,0);
                            OnlineActionDo(OA_PALETTE,r->argument,0);
                            break;
                        }
                    }
                }else if(r->action==OA_TIRE_BALANCE && r->enabled){
                    tireDragging=1;
                    OnlineActionDo(r->action,ConsoleSliderIndex(ConsoleTireRail(box,CONSOLE_TIRE_ONLINE),localX,5),0);
                }else if(v->screen==OS_DRIVER_SETUP && (r->action==OA_BROWSE_MODEL || r->action==OA_CAR)){
                    int tile=(int)((localX-box.x)*3/box.w);
                    activate(w,tile-1);
                }else if(v->screen==OS_ROOM_SETTINGS){
                    activate(w,1);
                }else if(choices){
                    int target=ConsoleChoiceHit(box,choices,localX,localY);
                    if(target>=0 && target!=current)activate(w,target>current?1:-1);
                }else if(ConsoleOnlineAdjustable(r->action)){
                    int direction=ConsoleSelectorDirection(box,localX,localY);
                    if(direction)activate(w,direction);
                }else activate(w,1);
            }
            break;
        }
        return 1;
    }
    return v->panel;
}
int OnlinePaint(OverlaySurface*s,int width,int height,OverlayLayout*out){
    const OnlineView*v=OnlineViewState();if(!v->active||width<=0||height<=0)return 0;
    if(v->replaying){
        float scale=fminf(width/1280.f,height/720.f);
        layout=(OverlayLayout){.scale=scale,.x=(int)(54*scale),.y=(int)(95*scale),.w=(int)(300*scale)+1,.h=(int)(40*scale)+1};
    }else if(OnlineViewJoining(v)&&!v->raceReady&&!v->panel){float scale=fminf((float)height/820.0f,(float)width/520.0f);if(scale>2)scale=2;layout.scale=scale;layout.w=(int)(440*scale);layout.h=(int)(208*scale);layout.x=(width-layout.w)/2;layout.y=(height-layout.h)/2;}
    else if(v->racing&&!v->panel){float scale=fminf((float)height/820.0f,2.0f);if(scale<0.5f)scale=0.5f;layout.scale=scale;layout.w=(int)(460*scale);layout.h=(int)(64*scale);layout.x=20;layout.y=height-layout.h-20;}
    else ConsoleSettingsLayout(width,height,&layout);
    if(v->panel||!v->racing){
        s->rasterDensity=ConsoleRasterDensity(width,height);
        if(v->screen==OS_DRIVER_SETUP && v->hasGarageCar){
            OnlineView garage=*v;
            int variant=OnlineGarageVariant();
            const CarModelAsset *header=GameGarageCarHeader(variant);
            if(header){
                for(int i=0;i<3;i++)garage.garageRatings[i]=header->performanceRatings[i];
                garage.garageRatings[3]=10+20*garage.garageTire;
                SDL_strlcpy(garage.garageMaker,PortGarageMakerName(rw_car_model(variant)),sizeof(garage.garageMaker));
            }
            ConsolePaintOnline(s,&garage);
        }else ConsolePaintOnline(s,v);
    }else{
        if(!OverlaySurfaceResize(s,layout.w,layout.h))return 0;
        OverlayPaintOnlineRace(s,v,layout.scale);
    }
    *out=layout;return 1;
}

#include "port/input_config.h"
void OnlineSampleInput(void){
    static int wasRacing;
    int racing=OnlineRaceActive();
    if(racing&&!wasRacing)Psyz_PcmMusicStop();
    if(!racing&&wasRacing){Psyz_PcmMusicStop();PortUpdateForceFeedback();}
    wasRacing=racing;
    if(!OnlineActive())return;
    OnlineSetCarLightsEnabled(PortActiveConfig()->carLights);
    RageInputConfig config;InputConfigDefaults(&config);InputConfigApplyRuntime(&config);
    const bool*keys=SDL_GetKeyboardState(NULL);unsigned held=0;
    for(unsigned i=0;i<16;i++){SDL_Scancode key=SDL_GetScancodeFromName(config.keys[i]);if(key!=SDL_SCANCODE_UNKNOWN&&keys[key])held|=1u<<i;}
    /* Fresh keyboard packet, then the existing calibrated wheel/pad layer. */
    memset(g_PadBuffers,0,8);g_PadBuffers[1]=0x41;g_PadBuffers[2]=(uint8_t)~(held>>8);g_PadBuffers[3]=(uint8_t)~held;
    PortSampleAnalogPad();UpdatePadState();
    int32_t words[8]={0};int base=g_PadType==PAD_TYPE_NEGCON?8:0;
    words[0]=base?2:1;words[1]=(g_PadHeld&PAD_LEFT)!=0;words[2]=(g_PadHeld&PAD_RIGHT)!=0;
    if(base){int range=GetNegconSteerRange();words[3]=range?g_NegconSteer*(13*512)/range:0;if(words[3]>13*512)words[3]=13*512;if(words[3]<-13*512)words[3]=-13*512;words[1]=words[2]=0;}
    words[4]=(g_PadHeld&g_PadButtonMapping[base+2])?256:0;words[5]=(g_PadHeld&g_PadButtonMapping[base+3])?256:0;
    if(base){switch(g_NegconMappingIndex){case 0:case 5:words[4]=g_NegconAnalogI*256/106;words[5]=g_NegconAnalogII*256/106;break;case 1:case 6:words[4]=g_NegconAnalogII*256/106;words[5]=g_NegconAnalogI*256/106;break;case 2:words[5]=g_NegconAnalogL*256/106;break;case 3:words[4]=g_NegconAnalogII*256/106;words[5]=g_NegconAnalogL*256/106;break;default:break;}}
    for(int i=4;i<=5;i++){if(words[i]<0)words[i]=0;if(words[i]>256)words[i]=256;}
    words[6]=(g_PadPressed&g_PadButtonMapping[base+4])!=0;words[7]=(g_PadPressed&g_PadButtonMapping[base+5])!=0;
    OnlineSetDriverInput(g_PadHeld,words);
    OnlineEffectsVolume((Psyz_AudioOutputVolume()/100.0f) * ClampAudioSetting(g_SfxVolumeSetting)/AUDIO_SETTING_MAX);
    static uint64_t feedbackAt;
    uint64_t now=SDL_GetTicks();if(now-feedbackAt>=20){PortUpdateForceFeedback();feedbackAt=now;}
}

void OnlineSmokeTick(void){
    const char *mode=RuntimeConfigGet("hooks.online");
    if(!mode)return;
    static uint64_t start;static int opened,requested,ready,started;
    if(!opened&&PortMainMenuState().interactive){
        opened=1;start=SDL_GetTicks();PortMainMenuRequestOnline();
        if(!strncmp(mode,"arcade",6))OnlineActionDo(OA_ARCADE,0,0);
    }
    if(!opened)return;
    const OnlineView *v=OnlineViewState();
    const char *captures=RuntimeConfigGet("capture.online_lifecycle");static unsigned capturedPhases;
    if(captures){
        unsigned phase=OnlineViewStarting(v)&&v->takeoverSeconds<=2?1u:v->finishing&&v->hud[0]==3?2u:v->screen==OS_RESULTS?4u:0;
        if(phase&&!(capturedPhases&phase)){
            OverlaySurface surface={0};OverlayLayout l;char path[4096];
            snprintf(path,sizeof(path),"%s-%s.ppm",captures,phase==1?"start":phase==2?"finish":"results");
            if(OnlinePaint(&surface,1280,960,&l)){OverlaySurfaceDump(&surface,path);capturedPhases|=phase;}OverlaySurfaceRelease(&surface);
        }
    }
    if(!strcmp(mode,"arcade-lobby")&&v->racing&&v->localSeat>=0){OnlineActionDo(OA_ARCADE_LOBBY,0,0);}
    static int watchedReplay;
    if(!watchedReplay && v->screen==OS_RESULTS && !strcmp(mode,"arcade-replay")){
        for(int i=v->resultDrivers;i<v->count;i++)if(v->rows[i].action==OA_REPLAY){
            OnlineSelect(i);
            SDL_Event enter={.type=SDL_EVENT_KEY_DOWN};enter.key.scancode=SDL_SCANCODE_RETURN;
            OnlineEvent(&enter,NULL);watchedReplay=1;break;
        }
    }
    static uint64_t inviteOpenedAt;
    if(v->screen==OS_JOIN_CODE && inviteOpenedAt && SDL_GetTicks()-inviteOpenedAt>3000){
        SDL_Event enter={.type=SDL_EVENT_KEY_DOWN};enter.key.scancode=SDL_SCANCODE_RETURN;
        OnlineEvent(&enter,NULL);inviteOpenedAt=0;
    }
    int browserCarSmoke=!strcmp(mode,"browser-car");
    int paletteSmoke=!strcmp(mode,"garage-palette");
    int paintSmoke=paletteSmoke || !strcmp(mode,"garage-paint");
    if(v->screen==OS_ROOMS&&!requested){
        if(!strcmp(mode,"garage") || !strcmp(mode,"garage-inspect") || paintSmoke || browserCarSmoke){
            OnlineActionDo(OA_DRIVER_SETUP,0,1);
            SDL_Event key={.type=SDL_EVENT_KEY_DOWN};
            key.key.scancode=SDL_SCANCODE_RIGHT;
            for(int i=0;i<3;i++)OnlineEvent(&key,NULL);
            key.key.scancode=SDL_SCANCODE_RETURN;OnlineEvent(&key,NULL);
            OnlineActionDo(OA_DRIVER_SETUP,0,1);
            key.key.scancode=SDL_SCANCODE_LEFT;OnlineEvent(&key,NULL);
            key.key.scancode=SDL_SCANCODE_ESCAPE;OnlineEvent(&key,NULL);
            OnlineActionDo(OA_DRIVER_SETUP,0,1);
            if(browserCarSmoke)OnlineActionDo(OA_BACK,0,0);
            if(paintSmoke)OnlineActionDo(OA_CUSTOMIZE,0,0);
            if(!strcmp(mode,"garage-inspect")){
                SDL_Event drag={.type=SDL_EVENT_MOUSE_BUTTON_DOWN};
                drag.button.button=SDL_BUTTON_LEFT;
                drag.button.x=layout.x+800*layout.scale;drag.button.y=layout.y+360*layout.scale;
                OnlineEvent(&drag,NULL);
                drag.type=SDL_EVENT_MOUSE_MOTION;drag.motion.state=SDL_BUTTON_LMASK;
                drag.motion.x=layout.x+460*layout.scale;drag.motion.y=layout.y+380*layout.scale;
                drag.motion.xrel=-340*layout.scale;drag.motion.yrel=20*layout.scale;
                OnlineEvent(&drag,NULL);
                drag.type=SDL_EVENT_MOUSE_BUTTON_UP;OnlineEvent(&drag,NULL);
            }
            requested=1;
        }
        if(!strcmp(mode,"invite") && v->lobbyCodes){
            OnlineActionDo(OA_JOIN_BY_CODE,0,1);
            const char *code=RuntimeConfigGet("hooks.online_invite");
            if(code){SDL_Event typed={.type=SDL_EVENT_TEXT_INPUT};typed.text.text=code;OnlineEvent(&typed,NULL);}
            inviteOpenedAt=SDL_GetTicks();requested=1;
        }
        if(!strcmp(mode,"host") || !strcmp(mode,"host-rules") || !strcmp(mode,"garage-room")){OnlineActionDo(OA_QUICK_ROOM,0,0);requested=1;}
        else if(!strcmp(mode,"join"))for(int i=0;i<v->count;i++)if(v->rows[i].action==OA_JOIN&&v->rows[i].enabled&&!v->rows[i].spectatorOnly){OnlineActionDo(OA_JOIN,v->rows[i].argument,0);requested=1;break;}
    }
    if(paintSmoke && v->customizing && v->paint[0]!=9){
        OnlineActionDo(OA_TIRE_BALANCE,2,0);OnlineActionDo(OA_PAINT_BODY,9,0);OnlineActionDo(OA_PAINT_ACCENT,3,0);
        if(paletteSmoke){
            SDL_Event key={.type=SDL_EVENT_KEY_DOWN};
            key.key.scancode=SDL_SCANCODE_RETURN;OnlineEvent(&key,NULL);
        }
    }
    if(v->screen==OS_ROOM){
        static int reportedInvite;
        if(!reportedInvite && v->lobbyCode[0]){
            fprintf(stderr,"online smoke: joined lobby code=%s\n",v->lobbyCode);
            reportedInvite=1;
        }
        if(!strcmp(mode,"garage-room")){OnlineActionDo(OA_DRIVER_SETUP,0,1);return;}
        if(!strcmp(mode,"host-rules")){OnlineActionDo(OA_ROOM_SETTINGS,0,1);return;}
        if(!ready)for(int i=0;i<v->count;i++)if(v->rows[i].action==OA_READY&&v->rows[i].enabled){OnlineActionDo(OA_READY,0,0);ready=1;break;}
        if(!started&&!strcmp(mode,"host")){
            int players=0;for(int i=0;i<v->count;i++)if(v->rows[i].action==OA_PLAYERS)players=atoi(v->rows[i].value);
            for(int i=0;i<v->count;i++)if(players>=2&&v->rows[i].action==OA_START&&v->rows[i].enabled){OnlineActionDo(OA_START,0,0);started=1;}
        }
    }
    if(v->racing){int32_t input[8]={1,0,0,0,256,0,0,0};OnlineSetDriverInput(0,input);}
    const char *panel=RuntimeConfigGet("capture.online_panel");static int panelCaptured;
    if(panel&&!panelCaptured&&SDL_GetTicks()-start>(!strcmp(mode,"arcade-lobby")?7000u:2000u)){OverlaySurface surface={0};OverlayLayout l;
        if(OnlinePaint(&surface,1280,960,&l)){OverlaySurfaceDump(&surface,panel);panelCaptured=1;}OverlaySurfaceRelease(&surface);
    }
    if(SDL_GetTicks()-start>(uint64_t)RuntimeConfigInt("hooks.online_seconds",30,1,600)*1000){
        fprintf(stderr,"online smoke: screen=%d tick=%d speed=%d status=%s\n",v->screen,v->hud[11],v->hud[7],v->status);
        SDL_Event event;SDL_zero(event);event.type=SDL_EVENT_QUIT;SDL_PushEvent(&event);
    }
}
