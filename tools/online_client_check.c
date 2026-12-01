#include "online/model.h"
#include "online/core_api.h"
#include "render/session_provider.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
void OnlineOpen(void);void OnlineTick(void);void OnlineShutdown(void);
static int LobbyLaps(int *editable){
    const OnlineView *v=OnlineViewState();
    for(int i=v->rulesFirst;i<v->count;i++)if(v->rows[i].action==OA_LAPS){
        *editable=v->rows[i].enabled;
        return atoi(v->rows[i].value);
    }
    return -1;
}
static int CheckGaragePaint(int body,int accent){
    OnlineActionDo(OA_CUSTOMIZE,0,0);
    uint64_t deadline=SDL_GetTicks()+3000;
    while(!OnlineViewState()->customizing && SDL_GetTicks()<deadline){OnlineTick();SDL_Delay(2);}
    if(!OnlineViewState()->customizing)return 0;
    if(OnlineViewState()->openPalette!=-1 || OnlineViewState()->setupChanged)return 0;
    OnlineActionDo(OA_PALETTE,0,0);
    if(OnlineViewState()->openPalette!=0)return 0;
    OnlineActionDo(OA_PALETTE,1,0);
    if(OnlineViewState()->openPalette!=1)return 0;
    OnlinePauseMenu();
    if(!OnlineViewState()->customizing || OnlineViewState()->openPalette!=-1)return 0;
    OnlineActionDo(OA_TIRE_BALANCE,body-5,0);
    OnlineActionDo(OA_GEARBOX,0,1);
    OnlineActionDo(OA_PAINT_BODY,body,0);
    OnlineActionDo(OA_PAINT_ACCENT,accent,0);
    if(!OnlineViewState()->setupChanged)return 0;
    OnlineActionDo(OA_APPLY_PAINT,0,0);
    deadline=SDL_GetTicks()+3000;
    while(OnlineViewState()->customizing && SDL_GetTicks()<deadline){OnlineTick();SDL_Delay(2);}
    int a,b;
    if(OnlineGaragePaint(&a,&b) || a!=body || b!=accent)return 0;
    OnlineActionDo(OA_CUSTOMIZE,0,0);
    if(OnlineViewState()->setupChanged)return 0;
    OnlineActionDo(OA_FACTORY,0,0);
    if(!OnlineGaragePaint(&a,&b) || a!=-1 || b!=-1)return 0;
    OnlineActionDo(OA_PAINT_BODY,0,-1);
    if(!OnlineGaragePaint(&a,&b) || a!=17 || b!=17)return 0;
    OnlinePauseMenu();
    return !OnlineGaragePaint(&a,&b) && a==body && b==accent;
}
int main(int argc,char**argv){
    if(argc<4){fprintf(stderr,"usage: online-client-check DISC SERVER host|join|arcade|arcade-cycle [seconds] [lifecycle|flow|lobby]\n");return 2;}
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER,"dummy");if(!SDL_Init(SDL_INIT_EVENTS|SDL_INIT_AUDIO))return 2;
    int arcade=!strncmp(argv[3],"arcade",6),cycle=!strcmp(argv[3],"arcade-cycle"),firstEpoch=0;
    if(strcmp(argv[3],"host")&&strcmp(argv[3],"join")&&!arcade){fprintf(stderr,"Unknown multiplayer mode.\n");SDL_Quit();return 2;}
    OnlineSetDisc(argv[1]);OnlineSetServer(argv[2]);OnlineOpen();OnlineActionDo(arcade?OA_ARCADE:OA_GUEST,0,0);
    uint64_t start=SDL_GetTicks();int roomRequested=0,ready=0,started=0,frames=0;unsigned long ticks=0;int racing=0,left=0,results=0;
    int lobby=argc>5&&!strcmp(argv[5],"lobby"),preferred=0,sentChat=0,sawPeer=0,checkedDriver=0;
    int lifecycle=argc>5&&!strcmp(argv[5],"lifecycle");
    int flow=argc>5&&!strcmp(argv[5],"flow"),startSeen=0,coastSeen=0,voted=0;
    int replayRuns=0,replayMoving=0;
    int spectating=argc>5&&!strcmp(argv[5],"spectate");
    int rulesSent=0,rulesChecked=0,sawLocalPaint=0,sawPeerPaint=0;
    int hostMode=!strcmp(argv[3],"host");
    char anchoredChat[sizeof(((OnlineView *)0)->messages[0])]="";
    uint64_t finishSeenAt=0;Vec3 coastStart={0};float coastDistance=0;
    uint64_t until=start+(uint64_t)(argc>4?atoi(argv[4]):30)*1000u;
    while(SDL_GetTicks()<until){
        OnlineTick();const OnlineView*v=OnlineViewState();
        if(v->replaying){
            int32_t *hud=rw_hud();
            if(!SessionProviderWorld(16.0f/9.0f) || !hud)return 1;
            if(hud[7]>0)replayMoving=1;
            if(!spectating && replayRuns==1 && hud[11]>15)OnlinePauseMenu();
            SDL_Delay(4);continue;
        }
        if(flow&&!voted&&v->arcade&&v->raceReady&&v->localSeat>=0){
            OnlinePauseMenu();
            if(!v->panel || v->screen!=OS_RACE)return 1;
            OnlineActionDo(OA_PLAYERS,0,1);
            OnlinePauseMenu();
            if(!v->panel || v->screen!=OS_RACE)return 1;
            OnlineActionDo(OA_OPEN_CHAT,0,1);
            v=OnlineViewState();
            OnlineActionDo(OA_CHAT,0,0);
            OnlineText("  ");
            OnlineFinishEditing();
            OnlineSelectText();
            OnlineText("  Ready to race  ");
            OnlineFinishEditing();
            v=OnlineViewState();
            if(v->editing!=OA_CHAT || v->rows[0].value[0])return 1;
            OnlineText("Draft");
            OnlinePauseMenu();
            v=OnlineViewState();
            if(v->screen!=OS_CHAT || v->editing || v->rows[v->selected].action!=OA_BACK ||
               strcmp(v->rows[0].value,"Draft"))return 1;
            OnlinePauseMenu();
            v=OnlineViewState();
            if(!v->panel || v->screen!=OS_RACE || v->rows[v->selected].action!=OA_OPEN_CHAT)return 1;
            OnlineActionDo(OA_ASK_LEAVE,0,1);
            if(OnlineViewState()->screen!=OS_CONFIRM_LEAVE || v->rows[v->selected].action!=OA_BACK)return 1;
            for(int i=0;i<v->count-2;i++)if(v->rows[i].enabled)return 1;
            OnlineSelect(v->selected-1);
            if(v->rows[v->selected].action!=OA_LEAVE_ARCADE)return 1;
            OnlineSelect(0);
            if(v->rows[v->selected].action!=OA_BACK)return 1;
            OnlinePauseMenu();
            if(OnlineViewState()->rows[v->selected].action!=OA_ASK_LEAVE)return 1;
            if(!v->panel || v->screen!=OS_RACE || !v->racing)return 1;
            OnlineActionDo(OA_ARCADE_LOBBY,0,0);
            v=OnlineViewState();int classRow=0;
            for(int i=0;i<v->count;i++)if(v->rows[i].action==OA_ARCADE_CLASS_VOTE)classRow=1;
            if(!classRow)return 1;
            OnlineActionDo(OA_ARCADE_CLASS_VOTE,0,1);OnlineActionDo(OA_ARCADE_CLASS_VOTE,0,1);
            OnlineActionDo(OA_ARCADE_VOTE,0,1);OnlineActionDo(OA_ARCADE_VOTE,0,1);
            v=OnlineViewState();int selected=0;
            for(int i=0;i<v->count;i++)if(v->rows[i].action==OA_ARCADE_CLASS_VOTE&&strstr(v->rows[i].value,"Class 3"))selected=1;
            if(!selected)return 1;
            OnlineActionDo(OA_RESUME,0,0);voted=1;
        }
        if(v->arcadeEpoch&&!firstEpoch)firstEpoch=v->arcadeEpoch;
        if(cycle&&v->arcadeEpoch>firstEpoch&&v->localSeat>=0){if((flow&&v->finishing)||(spectating&&(!replayMoving||v->replaying)))return 1;printf("ARCADE next round: epoch=%d seat=%d udp=%d\n",v->arcadeEpoch,v->localSeat,v->fastTransport);break;}
        if(flow&&v->racing&&v->raceReady&&v->localSeat<0&&v->takeoverSeconds>0&&!v->lateJoin){
            RageRetailTachometer t;if(!SessionProviderTachometer(&t))return 1;startSeen=1;
        }
        if(v->finishing&&!finishSeenAt)finishSeenAt=SDL_GetTicks();
        if(!arcade&&v->screen==OS_ROOMS&&!roomRequested){
            if(lobby&&!preferred){
                OnlineActionDo(OA_DRIVER_SETUP,0,1);
                v=OnlineViewState();
                for(int i=0;i<=rw_car_models();i++){
                    if(!strcmp(v->rows[0].value,"ESPERANZA"))break;
                    OnlineActionDo(OA_BROWSE_MODEL,0,1);v=OnlineViewState();
                }
                if(OnlineGarageVariant()<0)return 1;
                float yaw,pitch;
                OnlineGarageDrag(-240,800);
                OnlineGarageAngles(&yaw,&pitch);
                if(yaw!=84 || pitch!=0)return 1;
                OnlineGarageDrag(0,800);
                OnlineGarageAngles(&yaw,&pitch);
                if(yaw!=84 || pitch!=0)return 1;
                if(!CheckGaragePaint(hostMode?7:6,3)){fprintf(stderr,"Garage paint check failed: %s\n",v->status);return 1;}
                v=OnlineViewState();
                if(v->count<2 || v->rows[1].action!=OA_PREFERRED_CAR)return 1;
                OnlineActionDo(OA_PREFERRED_CAR,v->rows[1].argument,1);
                v=OnlineViewState();
                for(int i=0;i<v->count;i++)if(v->rows[i].action==OA_DRIVER_SETUP&&!strcmp(v->rows[i].value,"ESPERANZA") &&
                    !strcmp(v->rows[i].detail,"Class 1+  /  MT"))preferred=1;
                if(!preferred)return 1;
            }
            if(!strcmp(argv[3],"host")){OnlineActionDo(OA_QUICK_ROOM,0,0);roomRequested=1;}
            else for(int i=0;i<v->count;i++)if(v->rows[i].action==OA_JOIN&&v->rows[i].enabled&&!v->rows[i].spectatorOnly){OnlineActionDo(OA_JOIN,v->rows[i].argument,0);roomRequested=1;break;}
        }
        if(v->screen==OS_ROOM){
            if(lobby){
                if(hostMode && !rulesSent && v->participantCount<2){SDL_Delay(4);continue;}
                if(!rulesChecked){
                    int editable=0;
                    OnlineActionDo(OA_ROOM_SETTINGS,0,0);
                    int laps=LobbyLaps(&editable);
                    if(editable!=hostMode)return 1;
                    if(hostMode && !rulesSent){
                        OnlineActionDo(OA_LAPS,0,1);
                        if(LobbyLaps(&editable)!=4)return 1;
                        OnlinePauseMenu();
                        OnlineActionDo(OA_ROOM_SETTINGS,0,0);
                        if(LobbyLaps(&editable)!=3)return 1;
                        OnlineActionDo(OA_LAPS,0,1);
                        OnlineActionDo(OA_CLASS,0,1);
                        OnlineActionDo(OA_RULES_DONE,0,1);
                        rulesSent=1;
                    }else{
                        if(!hostMode){
                            OnlineActionDo(OA_LAPS,0,1);
                            if(LobbyLaps(&editable)!=laps)return 1;
                        }
                        OnlineActionDo(OA_BACK,0,1);
                        rulesChecked=laps==4;
                    }
                    v=OnlineViewState();
                    if(v->screen!=OS_ROOM || v->rows[v->selected].action!=OA_ROOM_SETTINGS)return 1;
                    if(!rulesChecked){SDL_Delay(4);continue;}
                }
                int hasStart=0,hasReady=0,driversReady=1;
                for(int i=0;i<v->participantCount;i++)
                    if(!v->participants[i].spectator && !v->participants[i].ready)driversReady=0;
                for(int i=0;i<v->count;i++){
                    const OnlineRow *row=&v->rows[i];
                    if(row->action==OA_START){
                        hasStart=1;
                        if(row->enabled!=driversReady || (!row->enabled&&!row->detail[0]))return 1;
                    }
                    if(row->action==OA_READY)hasReady=1;
                }
                if(hasStart!=hostMode || hasReady==hostMode)return 1;
                if(!checkedDriver){
                    OnlineActionDo(OA_DRIVER_SETUP,0,1);v=OnlineViewState();
                    if(v->screen!=OS_DRIVER_SETUP)return 1;
                    if(v->garageTire!=(hostMode?2:3)){
                        OnlineActionDo(OA_BACK,0,0);SDL_Delay(4);continue;
                    }
                    int car=0,gear=0,role=0;
                    for(int i=0;i<v->count;i++){
                        car|=v->rows[i].action==OA_CAR;gear|=v->rows[i].action==OA_GEARBOX;role|=v->rows[i].action==OA_SPECTATOR;
                    }
                    if(!car||gear||!role || OnlineGarageVariant()!=rw_class_car(1,rw_car_model(OnlineGarageVariant())) ||
                       v->garageGrade!=2 || !v->garageManual)return 1;
                    OnlineActionDo(OA_CUSTOMIZE,0,0);v=OnlineViewState();
                    for(int i=0;i<v->count;i++)if(v->rows[i].action==OA_GEARBOX && !strcmp(v->rows[i].value,"Manual"))gear=1;
                    if(!gear || v->garageTire!=(hostMode?2:3))return 1;
                    OnlineActionDo(OA_BACK,0,0);
                    OnlineActionDo(OA_BACK,0,1);v=OnlineViewState();
                    if(v->screen!=OS_ROOM||v->rows[v->selected].action!=OA_DRIVER_SETUP)return 1;
                    checkedDriver=1;
                }
                const char *mine=!strcmp(argv[3],"host")?"Host in lobby":"Guest in lobby";
                const char *peer=!strcmp(argv[3],"host")?"Guest in lobby":"Host in lobby";
                int hasCar=0;
                for(int i=0;i<v->participantCount;i++)
                    if(v->participants[i].local&&!strcmp(v->participants[i].car,"ESPERANZA"))hasCar=1;
                if(v->participantCount>=2&&hasCar&&!sentChat){
                    if(v->chatCount>=2){
                        OnlineActionDo(OA_CHAT_SCROLL,0,-1);
                        if(v->chatOffset!=1)return 1;
                        SDL_strlcpy(anchoredChat,v->messages[v->chatCount-2].text,sizeof(anchoredChat));
                    }
                    OnlineActionDo(OA_CHAT,0,0);OnlineText(mine);OnlinePauseMenu();
                    v=OnlineViewState();
                    if(v->screen!=OS_ROOM || v->editing || !v->rows[v->selected].enabled ||
                       (hostMode?v->rows[v->selected].action!=OA_START && v->rows[v->selected].action!=OA_ROOM_SETTINGS:
                        v->rows[v->selected].action!=OA_READY))return 1;
                    OnlineActionDo(OA_CHAT,0,0);OnlineFinishEditing();sentChat=1;
                }
                for(int i=0;i<v->chatCount;i++)if(strstr(v->messages[i].text,peer))sawPeer=1;
                if(!sentChat||!sawPeer){SDL_Delay(4);continue;}
                int measuredDrivers=0;
                for(int i=0;i<v->participantCount;i++){
                    const OnlineParticipant *p=&v->participants[i];
                    if(!p->spectator && p->online && p->ping>=0)measuredDrivers++;
                }
                if(measuredDrivers<2){SDL_Delay(4);continue;}
                if(anchoredChat[0] && strcmp(anchoredChat,v->messages[v->chatCount-1-v->chatOffset].text))return 1;
            }
            if(!ready){for(int i=0;i<v->count;i++)if(v->rows[i].action==OA_READY&&v->rows[i].enabled){OnlineActionDo(OA_READY,0,0);ready=1;break;}}
            if(!started&&!strcmp(argv[3],"host")){
                int players=v->roomDrivers;
                for(int i=0;i<v->count;i++)if(players>=2&&v->rows[i].action==OA_START&&v->rows[i].enabled){OnlineActionDo(OA_START,0,0);started=1;}
            }
        }
        if(v->racing){
            int32_t input[8]={1,0,0,0,256,0,0,0};OnlineSetDriverInput(0,input);racing=1;
            const RenderWorld*w=SessionProviderWorld(16.0f/9.0f);
            if(flow&&v->finishing&&v->hud[9]==2&&w){
                if(!coastSeen){coastStart=w->camera.transform.position;coastSeen=1;}
                Vec3 p=w->camera.transform.position;float dx=p.x-coastStart.x,dy=p.y-coastStart.y,dz=p.z-coastStart.z;
                float distance=sqrtf(dx*dx+dy*dy+dz*dz);if(distance>coastDistance)coastDistance=distance;
            }
            if(lobby && w){
                for(uint32_t i=0;i<w->instanceCount;i++){
                    const RenderMeshInstance *item=&w->instances[i];
                    if(!item->hasCarPaint || item->carPaintColor2!=3)continue;
                    if(item->entity==RAGE_RENDER_PLAYER_CAR_ENTITY)sawLocalPaint|=item->carPaintColor1==(hostMode?7:6);
                    else sawPeerPaint|=item->carPaintColor1==(hostMode?6:7);
                }
            }
            if(w){frames++;for(uint32_t i=0;i<w->instanceCount;i++){if(!SessionProviderMesh(&w->instances[i])){fprintf(stderr,"missing mesh %u\n",i);OnlineShutdown();return 1;}}}
            if((unsigned long)v->hud[11]>ticks+100){ticks=(unsigned long)v->hud[11];printf("tick=%lu speed=%d position=%d lap=%d/%d render_frames=%d seat=%d udp=%d epoch=%d\n",ticks,v->hud[7],v->hud[4],v->hud[2],v->hud[3],frames,v->localSeat,v->fastTransport,v->arcadeEpoch);fflush(stdout);}
        }
        if(lifecycle&&v->racing&&ticks>500&&!left){OnlineActionDo(OA_LEAVE_RACE,0,0);left=1;}
        if(v->screen==OS_RESULTS){
            if(v->rows[v->selected].action!=(replayRuns?OA_REPLAY:OA_BACK)){
                fprintf(stderr,"Unexpected result action after %d replays\n",replayRuns);
                return 1;
            }
            if(flow&&(!startSeen||!finishSeenAt||SDL_GetTicks()-finishSeenAt<2400||!coastSeen||coastDistance<1||v->racing||SessionProviderActive()||OnlineGarageVariant()<0||v->localResultNumber!=1)){fprintf(stderr,"invalid finish transition: start=%d delay=%llu coast=%f\n",startSeen,(unsigned long long)(SDL_GetTicks()-finishSeenAt),coastDistance);return 1;}
            if(flow || spectating){
                int minutes,seconds,milliseconds,used=0;
                if(v->resultDrivers<1 || sscanf(v->rows[0].value,"%d′%2d″%3d%n",&minutes,&seconds,&milliseconds,&used)!=3 ||
                   seconds>=60 || v->rows[0].value[used]){
                    fprintf(stderr,"Invalid finish time: %s\n",v->rows[0].value);
                    return 1;
                }
            }
            if(spectating){
                if(v->localResultNumber || v->localSeat>=0 || replayRuns)return 1;
                results=1;
            }
            if(spectating || (flow && replayRuns<2)){
                OnlineSelect(v->resultDrivers+1);
                if(v->rows[v->selected].action!=OA_REPLAY)return 1;
                OnlineActionDo(OA_REPLAY,0,0);
                if(!v->replaying || rw_hud()[11]>30)return 1;
                ++replayRuns;continue;
            }
            if(flow && !replayMoving)return 1;
            OnlineSelect(v->resultDrivers);
            OnlineSelect(OnlineNextRow(v,-1));
            if(v->rows[v->selected].action!=OA_MAIN_MENU)return 1;
            if(!strcmp(argv[3],"arcade-exit")){
                OnlineActionDo(v->rows[v->selected].action,0,0);
                results=1;
                if(v->active || v->racing || SessionProviderActive())return 1;
                break;
            }
            OnlineSelect(0);
            if(v->rows[v->selected].action!=OA_BACK)return 1;
            printf("RESULTS received: %d rows, coast=%f\n",v->count,coastDistance);results=1;
            if(flow)OnlineSelect(v->selected+2);
            OnlineActionDo(v->rows[v->selected].action,0,0);
            v=OnlineViewState();
            if(v->screen!=(arcade?OS_ARCADE:OS_ROOM))return 1;
            if(flow && v->rows[v->selected].action!=OA_ARCADE_CAR)return 1;
            if(!cycle)break;
        }
        SDL_Delay(4);
    }
    const OnlineView*v=OnlineViewState();printf("native online: screen=%d status=%s racing=%d frames=%d tick=%lu\n",v->screen,v->status,racing,frames,ticks);
    int success=(!lobby||(preferred&&sawLocalPaint&&sawPeerPaint&&sentChat&&sawPeer&&(hostMode||ready)))&&racing&&frames>10&&ticks>100&&(!lifecycle||results)&&(!cycle||(results&&v->arcadeEpoch>firstEpoch&&v->localSeat>=0));
    OnlineShutdown();SDL_Quit();return success?0:1;
}
