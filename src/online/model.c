#include "model.h"
#include "recording.h"
#include "core_api.h"
#include "transport.h"
#include "render/session_provider.h"
#include "render/speed_units_poc.h"
#include "SDL3/SDL.h"
#include "yyjson.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <math.h>

typedef struct Settings {char name[64];int classIndex,course,reverse,laps,rivals,maxPlayers;} Settings;
typedef enum RoomPhase { ROOM_WAITING, ROOM_LOADING, ROOM_RACING } RoomPhase;
typedef struct Room {int id,players;RoomPhase phase;Settings settings;} Room;
typedef struct Member {int id,variant,manual,tire,ready,host,spectator,online,ping;char name[48];} Member;
static OnlineView view;
static OnlineTransport *transport;
static char disc[4096],server[512]="https://rageracer.polanka.ovh",name[21]="Racer",password[201],token[256],chat[201];
static int offeredClass,roomModel;
static int loaded,connected,roomId,duel,roomStatus,roomPage,memberCount,roomCount,host,go,gotFrame,offeredRoom;
static int requestedSpeedUnits;static uint32_t hudUnitsRevision;
enum { PAINT_MODELS=10, PAINT_COLOURS=18 };
static int savedPaint[PAINT_MODELS][2],paintKnown,paintPending,paintModel=-1,draftPaint[2];
typedef struct GarageSetup { int chosen,manual,tire; } GarageSetup;
static GarageSetup modelSetup[32],draftSetup,initialSetup;
static int setupVariant,setupRoom,tireSupported;
static float garageYaw;
static int preferredModel=-1,browseModel=-1;
static int lastBrowserRoom=-1;
static OnlineAction lobbyFocus,roomEntryAction;
static Room rooms[ONLINE_ROOMS];static Member members[ONLINE_MEMBERS];static Settings settings,ruleDraft;
static int wantArcade,leavingArcade,pendingSeat=-1,nextVariant=-1,courseVote=-1,classVote=-1;static uint32_t controlAt;
static OnlineScreen chatReturn=OS_ROOMS,profileReturn=OS_PROFILE,playersReturn=OS_ROOM;
static char userName[48];static char *editing;static size_t editCapacity;
static char editOriginal[512],inviteInput[7];
static uint64_t lastClock,lastStep,previousStep,retryAt;static double accumulator,simTime;
static int inputHeld,inputStick,inputThrottle,inputBrake,inputAnalog;
static int rawInputActive;
static int32_t rawInput[8];
static uint8_t inputHistory[4][40];static unsigned inputHistoryCount;
static uint32_t newestTick;static int margins[12],marginCount,marginAt;static uint32_t settleSeq;
static int clockStarted,clockObservation;static uint64_t assetEpoch,frameSerial;
static int (*hasTrack)(uint32_t);
static int (*addTrack)(struct RenderWorld *,uint32_t,int);
void OnlineSetTrackProvider(int (*has)(uint32_t),int (*add)(struct RenderWorld *,uint32_t,int)) {
    hasTrack=has;
    addTrack=add;
}
static RenderWorld world;static RenderMeshInstance instances[4096];
static RageRuntimeCachedMesh meshes[64];static unsigned meshCount;
static SDL_AudioStream *audio;
static int presenting,resultsAvailable,resultCount;
static yyjson_doc *recordedSetup;
static uint8_t replayFrame[65536];
static uint32_t replayNextTick,replayFirstTick;
static int replaySize;
static uint64_t replayStart,replayStep;

static OnlineRow resultRows[ONLINE_ROWS];
static uint64_t resultsAt;
static uint64_t localFinishedAt;
static uint64_t notificationUntil;
static int resultStatus,resultPlace,resultTime,resultVariant;
static void rows(void);
static void showResults(void);
static void openRaceAudio(void);
static void disconnect(int closeUI);
static void fail(const char*text){SDL_strlcpy(view.status,text,sizeof(view.status));}
static void notifyMembers(const Member *before,int count){
    if(!count)return;
    for(int i=0;i<memberCount;i++){
        const Member *m=&members[i];if(m->id==view.userId)continue;
        int online=0;for(int j=0;j<count;j++)if(before[j].id==m->id)online=before[j].online;
        if(online!=m->online){snprintf(view.notification,sizeof(view.notification),"%.48s %s",m->name,m->online?"joined":"disconnected");notificationUntil=SDL_GetTicks()+6000;}
    }
    for(int j=0;j<count;j++){
        if(!before[j].online||before[j].id==view.userId)continue;
        int found=0;for(int i=0;i<memberCount;i++)if(members[i].id==before[j].id)found=1;
        if(!found){snprintf(view.notification,sizeof(view.notification),"%.48s left",before[j].name);notificationUntil=SDL_GetTicks()+6000;}
    }
}
static void ClearChat(void){
    chat[0]=0;view.chatCount=view.chatOffset=0;
    if(view.editing==OA_CHAT)OnlineCancelEditing();
}
static void appendChat(const char *from,const char *text){
    if(view.chatCount==ONLINE_CHAT_LINES){
        memmove(view.messages,view.messages+1,(ONLINE_CHAT_LINES-1)*sizeof(view.messages[0]));
        --view.chatCount;
    }
    OnlineChatMessage *message=&view.messages[view.chatCount++];
    SDL_strlcpy(message->from,from,sizeof(message->from));
    SDL_strlcpy(message->text,text,sizeof(message->text));
    if(view.chatOffset>0 && view.chatOffset<view.chatCount-1)view.chatOffset++;
}
static int integer(yyjson_val*v,const char*k){return (int)yyjson_get_int(yyjson_obj_get(v,k));}
static int boolean(yyjson_val*v,const char*k){return yyjson_is_true(yyjson_obj_get(v,k));}
static const char *string(yyjson_val*v,const char*k){const char*s=yyjson_get_str(yyjson_obj_get(v,k));return s?s:"";}
static int sendObject(yyjson_mut_doc*d){size_t n=0;char*s=yyjson_mut_write(d,0,&n);int ok=s&&OnlineTransportSend(transport,0,s,n);free(s);yyjson_mut_doc_free(d);return ok;}
static yyjson_mut_doc *message(const char*t){yyjson_mut_doc*d=yyjson_mut_doc_new(NULL);if(!d)return NULL;yyjson_mut_val*v=yyjson_mut_obj(d);yyjson_mut_doc_set_root(d,v);yyjson_mut_obj_add_str(d,v,"t",t);return d;}
static int sendSimple(const char*t){yyjson_mut_doc*d=message(t);return d&&sendObject(d);}
static void sendNumber(const char*t,const char*k,int v){yyjson_mut_doc*d=message(t);if(!d)return;yyjson_mut_obj_add_int(d,yyjson_mut_doc_get_root(d),k,v);sendObject(d);}
static void sendBool(const char*t,const char*k,int v){yyjson_mut_doc*d=message(t);if(!d)return;yyjson_mut_obj_add_bool(d,yyjson_mut_doc_get_root(d),k,v!=0);sendObject(d);}
static int sendText(const char*t,const char*k,const char*v){yyjson_mut_doc*d=message(t);if(!d)return 0;yyjson_mut_obj_add_str(d,yyjson_mut_doc_get_root(d),k,v);return sendObject(d);}
static Member *me(void){for(int i=0;i<memberCount;i++)if(members[i].id==view.userId)return &members[i];return NULL;}
static void readSettings(yyjson_val*v,Settings*s){SDL_strlcpy(s->name,string(v,"name"),sizeof(s->name));s->classIndex=integer(v,"classIndex");s->course=integer(v,"course");s->reverse=boolean(v,"reverse");s->laps=integer(v,"laps");s->rivals=boolean(v,"rivals");s->maxPlayers=integer(v,"maxPlayers");}
static int sendSettings(const Settings *rules){
    yyjson_mut_doc*d=message("updateRoom");if(!d)return 0;yyjson_mut_val*v=yyjson_mut_obj(d),*r=yyjson_mut_doc_get_root(d);
    yyjson_mut_obj_add_val(d,r,"settings",v);yyjson_mut_obj_add_str(d,v,"name",rules->name);
    yyjson_mut_obj_add_int(d,v,"classIndex",rules->classIndex);yyjson_mut_obj_add_int(d,v,"course",rules->course);
    yyjson_mut_obj_add_int(d,v,"laps",rules->laps);yyjson_mut_obj_add_int(d,v,"maxPlayers",rules->maxPlayers);
    yyjson_mut_obj_add_bool(d,v,"rivals",rules->rivals!=0);yyjson_mut_obj_add_bool(d,v,"reverse",rules->reverse!=0);return sendObject(d);
}
static void setCar(int variant,int manual,int tire){yyjson_mut_doc*d=message("setCar");if(!d)return;yyjson_mut_val*v=yyjson_mut_doc_get_root(d);
    yyjson_mut_obj_add_int(d,v,"variant",variant);yyjson_mut_obj_add_bool(d,v,"manual",manual!=0);yyjson_mut_obj_add_int(d,v,"tire",tire);sendObject(d);}
static void releaseMeshes(void){for(unsigned i=0;i<meshCount;i++)RuntimeCachedMeshRelease(&meshes[i]);meshCount=0;}
static void discardRecording(void){
    OnlineRecordingClose();
    yyjson_doc_free(recordedSetup);
    recordedSetup=NULL;
}
static void stopRace(void){
    discardRecording();
    view.replaying=0;
    SessionProviderSet(NULL);presenting=resultsAvailable=0;resultsAt=localFinishedAt=0;resultStatus=resultPlace=0;resultTime=-1;view.racing=view.raceReady=view.finishing=0;pendingSeat=-1;controlAt=0;go=gotFrame=0;inputHistoryCount=0;memset(view.hud,0,sizeof(view.hud));memset(rawInput,0,sizeof(rawInput));rawInputActive=0;releaseMeshes();if(audio){SDL_DestroyAudioStream(audio);audio=NULL;}}
static void showResults(void){
    int returningFromReplay=view.replaying;
    if(view.editing==OA_CHAT)OnlineCancelEditing();
    view.replaying=0;
    SessionProviderSet(NULL);
    view.hasGarageCar=resultVariant>=0;
    view.racing=view.finishing=0;view.screen=OS_RESULTS;view.panel=1;
    view.count=resultCount;memcpy(view.rows,resultRows,(size_t)resultCount*sizeof(resultRows[0]));
    view.selected=view.resultDrivers;
    if(returningFromReplay){
        for(int i=view.resultDrivers;i<view.count;i++)if(view.rows[i].action==OA_REPLAY){
            view.selected=i;
            break;
        }
    }
    SDL_strlcpy(view.title,"Race results",sizeof(view.title));
    rw_audio_enable(0);if(audio){SDL_DestroyAudioStream(audio);audio=NULL;}
}
static const RageRuntimeCachedMesh *mesh(void*ctx,const RenderMeshInstance*i){
    (void)ctx;unsigned key=i->assetKey&0xffffu;
    for(unsigned n=0;n<meshCount;n++)if(meshes[n].assetKey==key&&meshes[n].assetSet==i->assetSet)return &meshes[n];
    if(meshCount>=64)return NULL;size_t size=0;const void*bytes=on_mesh_bytes((unsigned)i->assetSet,key,&size);if(!bytes)return NULL;
    RageRuntimeCachedMesh*c=&meshes[meshCount];memset(c,0,sizeof(*c));c->assetKey=key;c->assetSet=i->assetSet;
    if(!RuntimeCachedMeshAdopt(c,bytes,size,NULL,NULL))return NULL;++meshCount;return c;
}
static int material(void*ctx,const RenderMeshInstance*i,uint32_t m,uint8_t variant,RageRenderMaterial*d,void**pixels,uint32_t*w,uint32_t*h){
    (void)ctx;uint8_t*p=SDL_malloc(256u*256u*4u);if(!p)return 0;
    unsigned originalEntity=(i->assetKey>>16)&255u;
    if(!on_material((unsigned)i->assetSet,i->assetKey&0xffffu,originalEntity,m,variant,i->hasCarPaint,i->carPaintColor1,i->carPaintColor2,p,256u*256u*4u)){SDL_free(p);return 0;}
    RenderMaterialDefault(d);d->roughness=i->assetSet==RAGE_RENDER_ASSET_TERRAIN?0.96f:0.5f;
    *pixels=p;*w=*h=256;return 1;
}
static int sky(void*ctx,void**pixels,uint32_t*w,uint32_t*h){
    (void)ctx;int width=rw_sky_width(),height=rw_sky_height();if(width<=0||height<=0||width>2048||height>1024)return 0;
    uint8_t*p=SDL_malloc((size_t)width*(size_t)height*4u);if(!p)return 0;if(!rw_decode_sky(p)){SDL_free(p);return 0;}
    *pixels=p;*w=(uint32_t)width;*h=(uint32_t)height;return 1;
}
static uint64_t revision(void*ctx){(void)ctx;return assetEpoch;}
static uint64_t contentRevision(void*ctx){(void)ctx;return ((uint64_t)rw_palette_hash()<<1)|(unsigned)rw_texture_page();}
static uint64_t materialRevision(void*ctx,const RenderMeshInstance*i,uint32_t m,uint8_t v){(void)ctx;return on_material_revision((unsigned)i->assetSet,i->assetKey&0xffffu,m,v);}
static const RenderWorld *scene(void*ctx,float aspect){
    (void)ctx;if(!presenting||!view.raceReady)return NULL;
    double interval=lastStep>previousStep?(double)(lastStep-previousStep):40.0;
    float fraction=(float)((simTime+accumulator-(double)lastStep)/interval);if(fraction<0)fraction=0;if(fraction>1)fraction=1;
    if(on_prepare(aspect,fraction)<0)return NULL;
    if(on_camera_size()!=(int)sizeof(RenderCamera)||on_instance_size()!=(int)sizeof(RenderMeshInstance)){fail("Online renderer ABI mismatch.");return NULL;}
    RenderWorldInit(&world,instances,4096);RenderWorldBeginFrame(&world,++frameSerial);
    if(!on_copy_camera(&world.camera,(int)sizeof(world.camera))||!on_copy_light(&world.light,(int)sizeof(world.light)))return NULL;
    world.camera.inCarView=0;world.hasCamera=1;
    int n=on_world_count();if(n<0||n>4096)return NULL;
    int submittedTrack=0;
    for(int at=0;at<n;at++){
        RenderMeshInstance item;if(!on_copy_instance(at,&item,(int)sizeof(item)))return NULL;
        int externalCourse = item.assetSet==RAGE_RENDER_ASSET_COURSE && hasTrack && hasTrack(item.assetKey);
        if (item.assetSet==RAGE_RENDER_ASSET_TERRAIN && hasTrack && hasTrack(item.assetKey)) {
            if (!submittedTrack && !addTrack(&world,item.assetKey,item.materialVariant&1)) return NULL;
            submittedTrack=1;
            continue;
        }
        if (externalCourse && item.entity>=0x10000u && item.entity<0x20000u) continue;
        unsigned seat=item.entity;

        unsigned appearance=item.assetSet==RAGE_RENDER_ASSET_MODEL_BANK?seat&255u:0;
        if (!externalCourse) item.assetKey=(item.assetKey&0xffffu)|(appearance<<16)|0x80000000u;
        unsigned flags=item.flags;item.flags&=~((1u<<7)|(1u<<8)|(1u<<10));if(flags&(1u<<7))item.flags|=RAGE_RENDER_INSTANCE_SHADOW_ONLY;
        if (!externalCourse) item.flags|=RAGE_SESSION_INSTANCE;
        if(view.localSeat>=0){if(item.entity==(uint32_t)view.localSeat)item.entity=RAGE_RENDER_PLAYER_CAR_ENTITY;else if(item.entity==RAGE_RENDER_PLAYER_CAR_ENTITY)item.entity=(uint32_t)view.localSeat;}
        if(!RenderWorldSubmitMesh(&world,&item))return NULL;
    }
    return &world;
}
static int tachometer(void *ctx,RageRetailTachometer *frame){
    (void)ctx;if(view.replaying||!view.racing||!view.raceReady||(view.localSeat<0&&(pendingSeat<0||view.lateJoin)))return 0;
    uint32_t current=rw_hud_atlas_revision();
    if(requestedSpeedUnits&&current!=hudUnitsRevision){
        uint8_t snapshot[RAGE_HUD_UNIT_BYTES];RageHudUnitDiff diff;
        int variant=on_hud_unit_snapshot(snapshot,sizeof(snapshot))-1;
        int model=variant>=0?rw_car_model(variant):-1;
        if(model>=0&&RageSpeedUnitsRetailDiff((unsigned)model,&diff)&&
           RageHudUnitDiffApply(&diff,(unsigned)model,requestedSpeedUnits==RAGE_UNITS_MPH,snapshot))
            on_hud_apply_units(snapshot,sizeof(snapshot),requestedSpeedUnits==RAGE_UNITS_MPH);
        hudUnitsRevision=rw_hud_atlas_revision();
    }
    const int32_t *words=rw_tachometer();const uint8_t *atlas=rw_hud_atlas();
    if(!words||!atlas||!words[RAGE_TACHO_VISIBLE])return 0;
    memcpy(frame->words,words,sizeof(frame->words));frame->atlas=atlas;
    frame->revision=(assetEpoch<<32)|rw_hud_atlas_revision();return 1;
}
static int retailHud(void *ctx,RageSessionHud *hud){(void)ctx;if(view.replaying||!view.raceReady||!on_copy_hud(hud,sizeof(*hud)))return 0;hud->revision^=assetEpoch<<32;return 1;}
static void registerProvider(void){RageSessionProvider p={.world=scene,.mesh=mesh,.material=material,.sky=sky,.revision=revision,.tachometer=tachometer,.contentRevision=contentRevision,.materialRevision=materialRevision,.hud=retailHud};SessionProviderSet(&p);}
static void connectAs(const char*action){
    if(transport){if(!OnlineTransportDone(transport)){fail("Finishing previous connection...");return;}OnlineTransportFree(transport);transport=NULL;}
    if(strcmp(action,"resume"))memset(modelSetup,0,sizeof(modelSetup));
    paintKnown=paintPending=view.customizing=0;paintModel=-1;
    if(!loaded){on_native_client();if(!disc[0]||!rw_load_disc(disc)){fail("Cannot load the selected game image for online play.");return;}loaded=1;}
    yyjson_mut_doc*d=yyjson_mut_doc_new(NULL);if(!d)return;yyjson_mut_val*v=yyjson_mut_obj(d);yyjson_mut_doc_set_root(d,v);
    if(!strcmp(action,"resume"))yyjson_mut_obj_add_str(d,v,"token",token);
    else{if(name[0])yyjson_mut_obj_add_str(d,v,"name",name);if(strcmp(action,"guest"))yyjson_mut_obj_add_str(d,v,"password",password);}
    char*json=yyjson_mut_write(d,0,NULL);transport=json?OnlineTransportStart(server,action,json):NULL;
    if(json){memset(json,0,strlen(json));free(json);}yyjson_mut_doc_free(d);memset(password,0,sizeof(password));
    connected=0;view.screen=OS_CONNECTING;view.panel=1;view.selected=0;fail(transport?"Connecting...":"Invalid server address or connection could not start.");
    if(!transport)view.screen=OS_PROFILE;
}
static void decodeLogo(const char*text,uint8_t*out,size_t capacity){
    unsigned bits=0,count=0;size_t used=0;memset(out,0,capacity);
    const char*alphabet="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for(const char*p=text;*p&&*p!='=';p++){const char*c=strchr(alphabet,*p);if(!c)return;bits=(bits<<6)|(unsigned)(c-alphabet);count+=6;if(count>=8){count-=8;if(used>=capacity)return;out[used++]=(uint8_t)(bits>>count);}}
}
static int prepareField(yyjson_val *root,int local){
    Settings rules;readSettings(yyjson_obj_get(root,"settings"),&rules);
    yyjson_val*seats=yyjson_obj_get(root,"seats");int humans=integer(root,"humans");
    int32_t setup[36]={0};if(humans<1||humans>12||local>=humans||local< -1)return 0;
    for(int i=0;i<humans;i++){
        yyjson_val*seat=yyjson_arr_get(seats,(size_t)i);if(!yyjson_is_obj(seat))return 0;
        setup[i*3]=integer(seat,"variant");setup[i*3+1]=boolean(seat,"manual");setup[i*3+2]=integer(seat,"tire");
        yyjson_val*paint=yyjson_obj_get(seat,"paint");int a=-1,b=-1;
        if(yyjson_arr_size(paint)==2){a=(int)yyjson_get_int(yyjson_arr_get(paint,0));b=(int)yyjson_get_int(yyjson_arr_get(paint,1));}
        uint8_t logo[2080];const char*text=string(seat,"logo");if(*text)decodeLogo(text,logo,sizeof(logo));
        rw_set_look(i,a,b,*text?logo:NULL,string(seat,"name"));
    }
    return rw_start_net_race(rules.classIndex,rules.course,rules.reverse,rules.laps,rules.rivals,humans,setup,local);
}
static void raceStart(yyjson_val*root){
    stopRace();readSettings(yyjson_obj_get(root,"settings"),&settings);
    snprintf(view.resultEvent,sizeof(view.resultEvent),"%s    CLASS %d",rw_course_name(settings.course),settings.classIndex+1);
    view.arcade=boolean(root,"arcade");view.arcadeEpoch=integer(root,"epoch");view.lateJoin=0;view.takeoverSeconds=0;
    int local=integer(root,"localSeat");
    int ok=prepareField(root,local);
    if(view.arcade){yyjson_mut_doc *d=message("arcadeLoaded");if(d){yyjson_mut_val *v=yyjson_mut_doc_get_root(d);yyjson_mut_obj_add_int(d,v,"epoch",view.arcadeEpoch);yyjson_mut_obj_add_bool(d,v,"ok",ok!=0);sendObject(d);}}
    else sendBool("loaded","ok",ok);
    if(!ok){fail("Could not prepare the online race.");view.screen=view.arcade?OS_ARCADE:OS_ROOM;return;}
    if(view.arcade)rw_set_view_seat(integer(root,"viewSeat"));
    if(view.editing==OA_CHAT)OnlineCancelEditing();
    view.localSeat=local;view.racing=presenting=1;view.panel=0;view.screen=OS_RACE;view.selected=0;
    lastClock=SDL_GetTicks();lastStep=previousStep=0;accumulator=simTime=0;newestTick=0;clockStarted=0;marginAt=marginCount=0;settleSeq=0;
    ++assetEpoch;registerProvider();openRaceAudio();
    fail(view.arcade?"Preparing your car...":"Waiting for the other drivers...");
}
static void RestoreBrowserFocus(OnlineAction action,int id){
    if(action==OA_JOIN || action==OA_DRIVER_SETUP){
        int room=action==OA_JOIN?id:lastBrowserRoom;
        for(int i=0;i<roomCount;i++)if(rooms[i].id==room){
            roomPage=i/6;
            break;
        }
    }
    rows();
    /* A vanished room must not redirect a pending Enter to another race. */
    view.selected=-1;
    for(int i=0;i<view.count;i++){
        const OnlineRow *row=&view.rows[i];
        if(row->enabled && row->action==action && (action!=OA_JOIN || row->argument==id)){
            view.selected=i;
            break;
        }
    }
}
static void handleText(const uint8_t*bytes,size_t size){
    yyjson_doc*d=yyjson_read((const char*)bytes,size,0);if(!d)return;yyjson_val*r=yyjson_doc_get_root(d);const char*t=string(r,"t");
    Member before[ONLINE_MEMBERS];int beforeCount=memberCount;memcpy(before,members,sizeof(before));
    if(!strcmp(t,"arcadeLeft")){leavingArcade=0;view.arcade=wantArcade=0;stopRace();view.screen=OS_ROOMS;view.panel=1;yyjson_doc_free(d);return;}
    if(leavingArcade&&(!strncmp(t,"arcade",6)||(!strcmp(t,"raceStart")&&boolean(r,"arcade")))){yyjson_doc_free(d);return;}
    if(!strcmp(t,"welcome")){
        view.lobbyCodes=boolean(r,"lobbyCodes");tireSupported=boolean(r,"tireBalance");
        yyjson_val*u=yyjson_obj_get(r,"user");view.userId=integer(u,"id");SDL_strlcpy(userName,string(u,"name"),sizeof(userName));
        if(strcmp(rw_disc_id(),string(r,"discId"))){fail("Your game image differs from the server's release.");OnlineTransportStop(transport);token[0]=0;view.screen=OS_PROFILE;}
        else{connected=1;OnlineTransportUseRtc(transport);view.screen=roomId?OS_ROOM:OS_ROOMS;view.selected=0;fail("");if(wantArcade)sendSimple("joinArcade");}
    }else if(!strcmp(t,"rooms")){
        OnlineAction selectedAction=OA_NONE;
        int selectedRoom=0;
        if(view.screen==OS_ROOMS && view.selected>=0){
            rows();
            selectedAction=view.rows[view.selected].action;
            selectedRoom=view.rows[view.selected].argument;
        }
        roomCount=0;yyjson_val*list=yyjson_obj_get(r,"rooms");size_t idx,max;yyjson_val*item;
        yyjson_arr_foreach(list,idx,max,item){if(roomCount>=ONLINE_ROOMS)break;Room*room=&rooms[roomCount++];room->id=integer(item,"id");room->players=integer(item,"players");const char *phase=string(item,"status");room->phase=!strcmp(phase,"lobby")?ROOM_WAITING:!strcmp(phase,"loading")?ROOM_LOADING:ROOM_RACING;readSettings(yyjson_obj_get(item,"settings"),&room->settings);}
        if(selectedAction!=OA_NONE)RestoreBrowserFocus(selectedAction,selectedRoom);
    }else if(!strcmp(t,"room")){
        yyjson_val*room=yyjson_obj_get(r,"room");int wasHost=host;
        int preserveFocus=view.screen==OS_ROOM && roomId && roomId==integer(room,"id");
        OnlineAction focused=OA_NONE;
        if(preserveFocus){
            rows();
            if(view.selected>=0 && view.selected<view.count)focused=view.rows[view.selected].action;
        }
        memberCount=0;host=0;
        if(!yyjson_is_obj(room)){
            int previousRoom=roomId;
            if(roomId)ClearChat();
            roomId=offeredRoom=0;
            if(!view.racing){
                view.screen=OS_ROOMS;
                if(previousRoom)RestoreBrowserFocus(roomEntryAction,previousRoom);
            }
        }
        else{
            if(view.screen==OS_JOIN_CODE){roomEntryAction=OA_JOIN_BY_CODE;view.textSelected=0;view.editing=0;editing=NULL;}
            SDL_strlcpy(view.lobbyCode,string(room,"inviteCode"),sizeof(view.lobbyCode));
            int previousRoom=roomId;roomId=integer(room,"id");
            if(previousRoom!=roomId){ClearChat();view.status[0]=0;}
            roomStatus=strcmp(string(room,"status"),"lobby")!=0;readSettings(yyjson_obj_get(room,"settings"),&settings);
            view.roomDrivers=integer(room,"players");view.roomCapacity=settings.maxPlayers;
            duel=yyjson_is_obj(yyjson_obj_get(room,"duel"));
            yyjson_val*list=yyjson_obj_get(room,"members");size_t idx,max;yyjson_val*item;
            yyjson_arr_foreach(list,idx,max,item){if(memberCount>=ONLINE_MEMBERS)break;Member*m=&members[memberCount++];m->id=integer(item,"userId");m->variant=integer(item,"variant");m->manual=boolean(item,"manual");m->tire=integer(item,"tire");m->ready=boolean(item,"ready");m->host=boolean(item,"host");m->spectator=boolean(item,"spectator");m->online=boolean(item,"online");m->ping=-1;SDL_strlcpy(m->name,string(item,"name"),sizeof(m->name));}
            if(previousRoom==roomId){
                for(int i=0;i<memberCount;i++)for(int j=0;j<beforeCount;j++){
                    if(members[i].online && before[j].online && members[i].id==before[j].id){
                        members[i].ping=before[j].ping;
                        break;
                    }
                }
            }
            Member*m=me();host=m&&m->host;
            if(view.screen==OS_ROOM_SETTINGS && (!wasHost || previousRoom!=roomId))ruleDraft=settings;
            if(m&&!m->spectator&&!roomStatus&&!duel&&(offeredRoom!=roomId || offeredClass!=settings.classIndex)){
                if(offeredRoom!=roomId)roomModel=preferredModel;
                int variant=rw_class_car(settings.classIndex,roomModel);
                if(variant<0 && m->variant<0){
                    for(int model=0;model<rw_car_models()&&variant<0;model++)
                        variant=rw_class_car(settings.classIndex,model);
                }
                if(variant>=0){
                    GarageSetup pref=modelSetup[rw_car_model(variant)];
                    int manual=!rw_car_automatic(variant)||(pref.chosen?pref.manual:variant==m->variant&&m->manual);
                    int tire=pref.chosen && tireSupported?pref.tire:m->tire;
                    if(variant!=m->variant || manual!=m->manual || tire!=m->tire)setCar(variant,manual,tire);
                }
                offeredClass=settings.classIndex;offeredRoom=roomId;
            }
            if(!view.racing&&view.screen!=OS_RESULTS&&view.screen!=OS_PLAYERS&&view.screen!=OS_ROOM_SETTINGS&&view.screen!=OS_DRIVER_SETUP&&view.screen!=OS_CHAT){
                if(view.screen!=OS_ROOM)lobbyFocus=roomStatus?OA_WATCH:host&&!duel?OA_START:m&&m->spectator?OA_DRIVER_SETUP:OA_READY;
                view.screen=OS_ROOM;
                if(preserveFocus){view.selected=-1;lobbyFocus=focused;}
            }
        }
    }else if(!strcmp(t,"arcadeState")){
        view.arcade=1;wantArcade=1;view.nextRaceSeconds=(integer(r,"nextInMs")+999)/1000;view.nextCourse=integer(r,"nextCourse");view.nextClass=integer(r,"nextClass");
        courseVote=classVote=-1;
        memberCount=0;yyjson_val *list=yyjson_obj_get(r,"members"),*item;size_t idx,max;
        yyjson_arr_foreach(list,idx,max,item){if(memberCount>=ONLINE_MEMBERS)break;Member *m=&members[memberCount++];memset(m,0,sizeof(*m));m->id=integer(item,"userId");m->variant=-1;m->spectator=integer(item,"seat")<0;m->online=boolean(item,"online");m->ping=-1;SDL_strlcpy(m->name,string(item,"name"),sizeof(m->name));
            if(m->id==view.userId){
                yyjson_val *cv=yyjson_obj_get(item,"courseVote"),*cl=yyjson_obj_get(item,"classVote");
                if(yyjson_is_int(cv)&&integer(item,"courseVote")>=0&&integer(item,"courseVote")<4)courseVote=integer(item,"courseVote");
                if(yyjson_is_int(cl)&&integer(item,"classVote")>=0&&integer(item,"classVote")<6)classVote=integer(item,"classVote");
            }
        }
        if(!view.racing&&view.screen!=OS_RESULTS&&view.screen!=OS_CHAT){view.screen=OS_ARCADE;view.panel=1;}
    }else if(!strcmp(t,"arcadeControl")){
        if(view.arcade&&!resultsAvailable&&integer(r,"epoch")==view.arcadeEpoch){pendingSeat=integer(r,"seat");controlAt=(uint32_t)integer(r,"activateAt");view.lateJoin=boolean(r,"late");if(pendingSeat>=0&&pendingSeat<12){rw_set_view_seat(pendingSeat);on_prepare_driver_hud(pendingSeat);}}
    }else if(!strcmp(t,"arcadeChat")){
        view.chatCount=view.chatOffset=0;yyjson_val *list=yyjson_obj_get(r,"lines"),*item;size_t idx,max;
        yyjson_arr_foreach(list,idx,max,item)appendChat(string(item,"from"),string(item,"text"));
    }else if(!strcmp(t,"raceStart")){
        raceStart(r);
        if(view.racing){recordedSetup=d;d=NULL;OnlineRecordingOpen();}
    }
    else if(!strcmp(t,"raceGo")){go=1;view.status[0]=0;}
    else if(!strcmp(t,"latency")){
        yyjson_val*pings=yyjson_obj_get(r,"latency");for(int i=0;i<memberCount;i++){char key[24];snprintf(key,sizeof(key),"%d",members[i].id);yyjson_val*p=yyjson_obj_get(pings,key);members[i].ping=yyjson_is_num(p)?(int)yyjson_get_int(p):-1;}
    }else if(!strcmp(t,"chat")){appendChat(string(r,"from"),string(r,"text"));}
    else if(!strcmp(t,"error")){
        fail(string(r,"message"));
        if(view.screen==OS_JOIN_CODE){
            view.selected=view.count-3;
            OnlineActionDo(OA_CODE_INPUT,0,0);
            OnlineSelectText();
        }
    }
    else if(!strcmp(t,"raceEvent")){yyjson_val*e=yyjson_obj_get(r,"event");snprintf(view.status,sizeof(view.status),"%.40s: %.40s",string(e,"name"),string(e,"kind"));}
    else if(!strcmp(t,"results")){
        if(resultsAvailable){yyjson_doc_free(d);return;}
        resultsAvailable=1;resultCount=0;resultsAt=localFinishedAt?localFinishedAt+2500:SDL_GetTicks()+2500;
        view.finishing=presenting;pendingSeat=-1;view.takeoverSeconds=0;
        if(presenting)on_end_presentation();
        yyjson_val*list=yyjson_obj_get(r,"results");size_t idx,max;yyjson_val*item;
        view.localResultNumber=0;resultVariant=-1;
        yyjson_arr_foreach(list,idx,max,item){
            if(resultCount>=ONLINE_PLAYERS)break;
            OnlineRow *row=&resultRows[resultCount++];
            memset(row,0,sizeof(*row));
            const char *status=string(item,"status");
            int finished=!strcmp(status,"finished");
            yyjson_val *time=yyjson_obj_get(item,"timeMs");
            int ms=yyjson_is_int(time)?integer(item,"timeMs"):-1;
            row->argument=finished?integer(item,"place"):0;
            SDL_strlcpy(row->label,string(item,"name"),sizeof(row->label));
            if(finished && ms>=0)
                snprintf(row->value,sizeof(row->value),"%d′%02d″%03d",ms/60000,ms/1000%60,ms%1000);
            else if(finished)
                SDL_strlcpy(row->value,yyjson_is_true(yyjson_obj_get(item,"joinedLate"))?"Joined in progress":"Time unavailable",sizeof(row->value));
            else
                SDL_strlcpy(row->value,!strcmp(status,"retired")?"Retired":"Did not finish",sizeof(row->value));
            if(yyjson_is_int(yyjson_obj_get(item,"userId")) && integer(item,"userId")==view.userId){
                view.localResultNumber=resultCount;
                if(yyjson_is_int(yyjson_obj_get(item,"variant")))resultVariant=integer(item,"variant");
                resultStatus=finished?2:3;resultPlace=integer(item,"place");resultTime=ms;
            }
        }
        view.resultDrivers=resultCount;
        resultRows[resultCount++]=(OnlineRow){.label="Return to Lobby",.action=OA_BACK,.enabled=1};
        if(OnlineRecordingReady())resultRows[resultCount++]=(OnlineRow){.label="Replay",.action=OA_REPLAY,.enabled=1};
        if(view.arcade || roomId){
            OnlineRow *setup=&resultRows[resultCount++];
            *setup=(OnlineRow){.action=OA_RESULT_SETUP,.enabled=1};
            SDL_strlcpy(setup->label,view.arcade || host?"Change Course / Car":"Change Car",sizeof(setup->label));
        }
        resultRows[resultCount++]=(OnlineRow){.label="Main Menu",.action=OA_MAIN_MENU,.enabled=1};
        if(!presenting||view.panel||SDL_GetTicks()>=resultsAt)showResults();
    }
    if(!strcmp(t,"room")||!strcmp(t,"arcadeState"))notifyMembers(before,beforeCount);
    yyjson_doc_free(d);
}
static uint32_t u32(const uint8_t*p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static void handleFrame(const uint8_t*p,size_t size){
    if(!view.racing||view.replaying||size<6)return;
    unsigned base=6;
    if(p[0]==4||p[0]==5){if((p[0]==5)!=!!view.arcade||size<10||u32(p+1)!=(uint32_t)view.arcadeEpoch)return;base=10;}
    else if(view.arcade||p[0]!=2)return;
    uint32_t tick=u32(p+base-5);unsigned players=p[base-1];size_t header=base+players*12u;
    if(players>12||size<header||tick<=newestTick)return;
    uint32_t sequence=0,applied=0;int margin=0;
    if(view.localSeat>=0){if((unsigned)view.localSeat>=players)return;const uint8_t*ack=p+base+(unsigned)view.localSeat*12;sequence=u32(ack);applied=u32(ack+4);margin=(int32_t)u32(ack+8);}
    if(rw_apply_frame(p+header,(int)(size-header),sequence,applied)==INT32_MIN){fail("Server race frame is incompatible.");return;}
    OnlineRecordingAppend(tick,p+header,size-header);
    if(!gotFrame)lastClock=SDL_GetTicks();
    newestTick=tick;gotFrame=1;
    if(!resultsAvailable&&view.arcade&&pendingSeat>=0&&pendingSeat<12&&tick>=controlAt){
        if(on_local_seat(pendingSeat)){view.localSeat=pendingSeat;inputHistoryCount=0;view.takeoverSeconds=0;lastClock=SDL_GetTicks();accumulator=0;clockStarted=clockObservation=marginCount=marginAt=0;settleSeq=0;fail(view.lateJoin?"Joined in progress; full race time is not ranked.":"");}
        pendingSeat=-1;
    }
    view.takeoverSeconds=pendingSeat>=0&&controlAt>tick?(int)((controlAt-tick+49)/50):0;
    if(view.localSeat>=0&&sequence>=settleSeq){margins[marginAt++%12]=margin;if(marginCount<12)++marginCount;clockObservation=1;}
}
static void openRaceAudio(void){
    int enabled=SDL_getenv("PSYZ_HEADLESS")==NULL;
    rw_audio_enable(enabled);
    if(enabled){
        SDL_AudioSpec spec={SDL_AUDIO_S16,2,44100};
        audio=SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,&spec,NULL,NULL);
        if(audio)SDL_ResumeAudioStreamDevice(audio);
    }
}
static void pumpAudio(void){
    if(audio){int frames=rw_audio_take();if(frames>0&&SDL_GetAudioStreamQueued(audio)<44100*4)SDL_PutAudioStreamData(audio,rw_audio_data(),frames*4);}
}
static void advanceReplay(void){
    uint64_t elapsed=SDL_GetTicks()-replayStart;
    while(replayStep<=elapsed){
        while(replaySize && (uint64_t)(replayNextTick-replayFirstTick)*20<=replayStep){
            if(rw_apply_frame(replayFrame,replaySize,0,0)==INT32_MIN){showResults();return;}
            replaySize=OnlineRecordingRead(&replayNextTick,replayFrame,sizeof(replayFrame));
        }
        if(rw_tick()<0){showResults();return;}
        if(rw_last_tick_stepped()){previousStep=lastStep;lastStep=replayStep;}
        pumpAudio();
        replayStep+=20;
        if(!replaySize && replayStep>=(uint64_t)(replayNextTick-replayFirstTick)*20+400){showResults();return;}
    }
    simTime=(double)elapsed;
}
static void startReplay(void){
    if(!recordedSetup || !OnlineRecordingRewind())return;
    replaySize=OnlineRecordingRead(&replayNextTick,replayFrame,sizeof(replayFrame));
    yyjson_val *setup=yyjson_doc_get_root(recordedSetup);
    if(!replaySize)return;
    /* Mesh descriptors borrow the current field's geometry bytes. */
    releaseMeshes();
    if(!prepareField(setup,-1))return;
    on_replay_camera(view.localSeat>=0?view.localSeat:integer(setup,"viewSeat"));
    replayFirstTick=replayNextTick;replayStart=SDL_GetTicks();replayStep=0;
    lastStep=previousStep=0;accumulator=simTime=0;
    view.racing=view.replaying=view.raceReady=1;view.panel=view.hasGarageCar=0;view.screen=OS_RACE;
    ++assetEpoch;registerProvider();openRaceAudio();advanceReplay();
}
static void sampleTick(void){
    int blocked=view.panel||resultsAvailable||view.hud[9]>=2;
    rw_set_pad(blocked?0:inputHeld,blocked?0:inputStick,blocked?0:inputThrottle,blocked?0:inputBrake,inputAnalog);
    if(rawInputActive){int32_t words[8];memcpy(words,rawInput,sizeof(words));if(blocked){memset(words,0,sizeof(words));words[0]=1;}on_set_input(words);rawInput[6]=rawInput[7]=0;}
    if(view.localSeat>=0&&!resultsAvailable&&view.hud[9]<2){int32_t*words=rw_take_input();uint8_t packet[161],latest[40];packet[0]=1;
        uint32_t values[10]={rw_input_seq(),rw_input_tick()};for(int i=0;i<8;i++)values[i+2]=(uint32_t)words[i];
        for(unsigned i=0;i<10;i++)for(unsigned b=0;b<4;b++)latest[i*4+b]=(uint8_t)(values[i]>>(b*8));
        if(inputHistoryCount==4)memmove(inputHistory,inputHistory+1,3*sizeof(inputHistory[0]));else ++inputHistoryCount;
        memcpy(inputHistory[inputHistoryCount-1],latest,sizeof(latest));memcpy(packet+1,inputHistory,inputHistoryCount*40u);
        OnlineTransportSend(transport,1,packet,1+inputHistoryCount*40u);
    }
    if(rw_tick()>=0)view.raceReady=1;simTime+=20;
    if(rw_last_tick_stepped()){previousStep=lastStep;lastStep=(uint64_t)simTime;}
    pumpAudio();
}
static void add(const char*label,const char*value,OnlineAction action,int arg,int enabled,int edit){
    if(view.count>=ONLINE_ROWS)return;OnlineRow*r=&view.rows[view.count++];memset(r,0,sizeof(*r));SDL_strlcpy(r->label,label,sizeof(r->label));if(value)SDL_strlcpy(r->value,value,sizeof(r->value));r->action=action;r->argument=arg;r->enabled=enabled;r->editable=edit;
}

static int RoomCarStep(int variant,int direction){
    for(int i=0;i<32;i++){
        variant=(variant+direction+32)%32;
        if(rw_car_allowed(settings.classIndex,variant))return variant;
    }
    return -1;
}
static int FirstCarClass(int model){
    if(model>=0)for(int c=0;c<6;c++)if(rw_class_car(c,model)>=0)return c;
    return -1;
}
static void rows(void){
    view.hasGarageCar=OnlineGarageVariant()>=0;
    int rulesRow=view.selected-view.rulesFirst;
    int dialogRow=view.screen==OS_JOIN_CODE?view.selected-(view.count-3):0;
    if(view.screen==OS_RESULTS){if(view.arcade)snprintf(view.subtitle,sizeof(view.subtitle),"Next race in %d second%s",view.nextRaceSeconds,view.nextRaceSeconds==1?"":"s");else view.subtitle[0]=0;return;}view.count=0;char value[256];
    view.fastTransport=OnlineTransportFast(transport);
    int driversOnly=memberCount>ONLINE_PLAYERS && (view.screen==OS_ROOM || view.screen==OS_ROOM_SETTINGS || view.screen==OS_ARCADE);
    view.participantCount=view.hiddenSpectators=0;
    for(int i=0;i<memberCount;i++){
        Member *member=&members[i];
        if(driversOnly && member->spectator){view.hiddenSpectators++;continue;}
        if(view.participantCount==ONLINE_PLAYERS)continue;
        OnlineParticipant *p=&view.participants[view.participantCount++];
        SDL_strlcpy(p->name,member->name,sizeof(p->name));
        int model=member->variant>=0?rw_car_model(member->variant):-1;
        SDL_strlcpy(p->car,model>=0?rw_car_name(model):"Choosing car",sizeof(p->car));
        p->spectator=member->spectator;p->online=member->online;p->ping=member->ping;p->host=member->host;
        p->ready=member->ready;p->local=member->id==view.userId;
    }
    view.cpuCount=0;
    SDL_strlcpy(view.title,view.screen==OS_PROFILE?"Online":view.screen==OS_ROOMS?"Online rooms":view.screen==OS_PLAYERS?"Players":"Online",sizeof(view.title));
    SDL_strlcpy(view.subtitle,connected?userName:"Jump into a race. No account needed.",sizeof(view.subtitle));
    if(view.screen==OS_PROFILE){
        add("Play online","Join the next race",OA_ARCADE,0,1,0);
        add("Play with friends","Rooms",OA_GUEST,0,1,0);
        add("Profile & settings","",OA_PROFILE_OPTIONS,0,1,0);
        add("Back to game","",OA_BACK,0,1,0);
    }else if(view.screen==OS_PROFILE_OPTIONS){
        SDL_strlcpy(view.title,"Profile & settings",sizeof(view.title));
        add("Name",name,OA_NAME,0,1,1);
        add("Account","Optional",OA_ACCOUNT,0,1,0);
        add("Connection settings","",OA_CONNECTION,0,1,0);
        add("Back","",OA_BACK,0,1,0);
    }else if(view.screen==OS_ACCOUNT){
        SDL_strlcpy(view.title,"Account",sizeof(view.title));
        SDL_strlcpy(view.subtitle,"Log in to use your existing racer profile.",sizeof(view.subtitle));
        add("Name",name,OA_NAME,0,1,1);char hidden[24];size_t n=strlen(password);if(n>20)n=20;memset(hidden,'*',n);hidden[n]=0;add("Password",hidden,OA_PASSWORD,0,1,1);
        add("Log in","",OA_LOGIN,0,1,0);add("Create account","",OA_REGISTER,0,1,0);add("Back","",OA_BACK,0,1,0);
    }else if(view.screen==OS_CONNECTION){
        SDL_strlcpy(view.title,"Connection settings",sizeof(view.title));
        SDL_strlcpy(view.subtitle,"The default server is ready to play.",sizeof(view.subtitle));
        add("Server",server,OA_SERVER,0,1,1);add("Back","",OA_BACK,0,1,0);
    }else if(view.screen==OS_CONNECTING){add("Connecting...","",OA_NONE,0,0,0);add("Cancel","",OA_BACK,0,1,0);}
    else if(view.screen==OS_ROOMS || view.screen==OS_JOIN_CODE){
        add("Find a Race","Auto-join / continuous racing",OA_ARCADE,0,1,0);
        int first=roomPage*6;if(first>=roomCount)first=roomPage=0;
        for(int i=first;i<roomCount&&i<first+6;i++){
            const Room *room=&rooms[i];
            snprintf(value,sizeof(value),"%d / %d",room->players,room->settings.maxPlayers);
            add(room->settings.name,value,OA_JOIN,room->id,1,0);
            OnlineRow *row=&view.rows[view.count-1];
            row->spectatorOnly=room->phase!=ROOM_WAITING || room->players>=room->settings.maxPlayers;
            snprintf(row->detail,sizeof(row->detail),"%s  /  Class %d  /  %s",
                     rw_course_name(room->settings.course),room->settings.classIndex+1,
                     room->phase==ROOM_RACING?"Racing  /  Spectate":room->phase==ROOM_LOADING?"Starting  /  Spectate":row->spectatorOnly?"Grid full  /  Spectate":"Waiting");
        }
        if(roomCount>6){
            snprintf(value,sizeof(value),"%d / %d",roomPage+1,(roomCount+5)/6);
            add("Page",value,OA_NEXT_ROOMS,0,1,0);
        }
        add("Create Lobby","",OA_QUICK_ROOM,0,1,0);
        if(view.lobbyCodes)add("Join by Code","",OA_JOIN_BY_CODE,0,1,0);
        add("Profile & settings","",OA_PROFILE_OPTIONS,0,1,0);
        add("Change Car",preferredModel<0?"Auto-select":rw_car_name(preferredModel),OA_DRIVER_SETUP,0,1,0);
        OnlineRow *car=&view.rows[view.count-1];
        int firstClass=FirstCarClass(preferredModel);
        if(firstClass>=0){
            int variant=rw_class_car(firstClass,preferredModel);
            int manual=modelSetup[preferredModel].manual || !rw_car_automatic(variant);
            snprintf(car->detail,sizeof(car->detail),"Class %d%s  /  %s",firstClass+1,
                     firstClass<5?"+":"",manual?"MT":"AT");
        }else SDL_strlcpy(car->detail,"The lobby selects a car for its class.",sizeof(car->detail));
        add("Back","",OA_BACK,0,1,0);
        if(view.screen==OS_JOIN_CODE){
            add("Lobby code",inviteInput,OA_CODE_INPUT,0,1,1);
            add("Cancel","",OA_BACK,0,1,0);
            add("Join Lobby","",OA_CODE_SUBMIT,0,1,0);
            view.selected=view.count-3+SDL_clamp(dialogRow,0,2);
        }
    }else if(view.screen==OS_ROOM || view.screen==OS_ROOM_SETTINGS){
        SDL_strlcpy(view.title,settings.name,sizeof(view.title));
        SDL_strlcpy(view.subtitle,rw_course_name(settings.course),sizeof(view.subtitle));
        view.roomClass=settings.classIndex+1;
        Member*m=me();
        if(view.hiddenSpectators)add("All players","",OA_PLAYERS,0,1,0);
        add("Race Settings","",OA_ROOM_SETTINGS,0,1,0);
        if(settings.rivals&&!duel){
            int drivers=0;for(int i=0;i<memberCount;i++)if(!members[i].spectator)drivers++;
            view.cpuCount=drivers<ONLINE_PLAYERS?ONLINE_PLAYERS-drivers:0;
        }
        if(m){
            add("Change Car","",OA_DRIVER_SETUP,0,!roomStatus,0);
            if(!roomStatus && !m->spectator && (!host || duel))
                add(m->ready?"Cancel Ready":"Ready","",OA_READY,0,m->variant>=0,0);
        }
        if(roomStatus)add("Watch race","",OA_WATCH,0,1,0);
        else if(host){
            int drivers=0,ready=1;
            for(int i=0;i<memberCount;i++){
                if(members[i].spectator)continue;
                drivers++;
                if(!members[i].ready||members[i].variant<0||!members[i].online)ready=0;
            }
            int canStart=ready&&drivers>=(duel?2:1);
            add("Start Race","",OA_START,0,canStart,0);
            if(!canStart)SDL_strlcpy(view.rows[view.count-1].detail,
                drivers<(duel?2:1)?"Waiting for a driver to join the grid.":"Waiting for all drivers to be ready.",
                sizeof(view.rows[0].detail));
        }
        add("Write message",chat,OA_CHAT,0,1,1);
        add("Leave room","",OA_LEAVE_ROOM,0,1,0);
        if(view.screen==OS_ROOM_SETTINGS){
            view.rulesFirst=view.count;
            int editable=host&&!duel&&!roomStatus;
            const Settings *rules=editable?&ruleDraft:&settings;
            add("Course",rw_course_name(rules->course),OA_COURSE,0,editable,0);
            snprintf(value,sizeof(value),"%d",rules->classIndex+1);
            add("Class",value,OA_CLASS,0,editable,0);
            snprintf(value,sizeof(value),"%d",rules->laps);
            add("Laps",value,OA_LAPS,0,editable,0);
            if(!duel){
                snprintf(value,sizeof(value),"%d",rules->maxPlayers);
                add("Grid size",value,OA_MAX_PLAYERS,0,editable,0);
            }
            add("Direction",rules->reverse?"Reverse":"Forward",OA_REVERSE,0,editable,0);
            add("CPU rivals",rules->rivals?"On":"Off",OA_RIVALS,0,editable,0);
            if(editable)add("Cancel","",OA_BACK,0,1,0);
            add("Done","",OA_RULES_DONE,0,1,0);
            view.selected=editable?view.rulesFirst+SDL_clamp(rulesRow,0,view.count-view.rulesFirst-1):view.count-1;
        }
    }else if(view.screen==OS_DRIVER_SETUP){
        SDL_strlcpy(view.title,"Car Select",sizeof(view.title));
        SDL_strlcpy(view.subtitle,roomId?settings.name:"Preferred lobby car",sizeof(view.subtitle));
        if(!roomId){
            int count=1+rw_car_models();
            int prev=(browseModel+count)%count-1,next=(browseModel+2)%count-1;
            add(prev<0?"Auto-select":rw_car_name(prev),browseModel<0?"Auto-select":rw_car_name(browseModel),OA_BROWSE_MODEL,browseModel,1,0);
            SDL_strlcpy(view.rows[view.count-1].detail,next<0?"Auto-select":rw_car_name(next),sizeof(view.rows[0].detail));
            add("Select Car","",OA_PREFERRED_CAR,browseModel,1,0);
        }
        Member *m=me();
        int variant=OnlineGarageVariant();
        int model=rw_car_model(variant);
        view.garageTire=m?m->tire:model>=0?modelSetup[model].tire:0;
        view.garageGrade=variant>=0?1+rw_car_grade(variant):0;
        view.garageManual=m?m->manual:model>=0 && (modelSetup[model].manual || !rw_car_automatic(variant));
        if(m){
            int model=rw_car_model(m->variant);
            int prev=RoomCarStep(m->variant,-1), next=RoomCarStep(m->variant,1);
            int adjustable=!roomStatus && !duel && !m->spectator && next>=0 && next!=m->variant;
            add(adjustable?rw_car_name(rw_car_model(prev)):"",model>=0?rw_car_name(model):"Choose car",OA_CAR,m->variant,adjustable,0);
            if(adjustable)SDL_strlcpy(view.rows[view.count-1].detail,rw_car_name(rw_car_model(next)),sizeof(view.rows[0].detail));
            if(!duel)add("Role",m->spectator?"Spectator":"Driver",OA_SPECTATOR,0,!roomStatus,0);

        }
        if(view.customizing && model!=paintModel){view.customizing=0;view.selected=0;}
        if(view.customizing){
            view.count=0;
            SDL_strlcpy(view.subtitle,rw_car_name(model),sizeof(view.subtitle));
            for(int i=0;i<PAINT_COLOURS;i++){
                const uint8_t *rgb=rw_paint_swatch(i);
                view.swatches[i]=(rgb[0]<<16)|(rgb[1]<<8)|rgb[2];
            }
            memcpy(view.paint,draftPaint,sizeof(view.paint));
            view.setupChanged=draftSetup.manual!=initialSetup.manual || draftSetup.tire!=initialSetup.tire ||
                ((unsigned)model<PAINT_MODELS && memcmp(savedPaint[model],draftPaint,sizeof(draftPaint))!=0);
            if((unsigned)model<PAINT_MODELS){
                add("Body colour","",OA_PAINT_BODY,0,!paintPending,0);
                add("Accent colour","",OA_PAINT_ACCENT,1,!paintPending,0);
                add("Factory colours","",OA_FACTORY,0,!paintPending,0);
            }
            int editable=!paintPending && (!m || (!roomStatus && !m->spectator));
            add("Transmission",draftSetup.manual?"Manual":"Automatic",OA_GEARBOX,0,editable && rw_car_automatic(variant),0);
            view.garageTire=draftSetup.tire;
            if(tireSupported || duel)add("Tire balance","",OA_TIRE_BALANCE,4-draftSetup.tire,editable,0);
            add("Cancel","",OA_BACK,0,!paintPending,0);
            add(paintPending?"Saving...":"Apply","",OA_APPLY_PAINT,0,!paintPending,0);
            return;
        }
        if(model>=0)add("Customize","",OA_CUSTOMIZE,model,1,0);
        add(roomId?"Done":"Back to Lobby","",OA_BACK,0,1,0);
    }else if(view.screen==OS_PLAYERS){
        snprintf(view.subtitle,sizeof(view.subtitle),"%d members",memberCount);
        add("Connection",view.fastTransport?"WebRTC DataChannel / UDP":"WebSocket fallback",OA_NONE,0,0,0);
        for(int i=0;i<memberCount;i++){
            Member *m=&members[i];char ping[24]="";
            if(m->online && m->ping>=0)snprintf(ping,sizeof(ping),"  ·  %d ms",m->ping);
            snprintf(value,sizeof(value),"%s%s%s",m->host?"Host  ·  ":"",
                     !m->online?"Offline":m->spectator?"Spectator":m->ready?"Ready":"Connected",ping);
            add(m->name,value,OA_NONE,0,0,0);
        }
        add("Back","",OA_BACK,0,1,0);view.selected=view.count-1;
    }else if(view.screen==OS_RACE || view.screen==OS_CONFIRM_LEAVE){
        int active=view.screen==OS_RACE;
        add("Resume","",OA_RESUME,0,active,0);
        if(view.arcade)add("Arcade lobby","Next car / votes / chat",OA_ARCADE_LOBBY,0,active,0);
        add("Options","",OA_SETTINGS,0,active,0);
        add("Players / ping","",OA_PLAYERS,0,active,0);
        add("Chat","",OA_OPEN_CHAT,0,active,0);
        add(view.arcade?"Leave Online Arcade":"Leave race","",OA_ASK_LEAVE,0,active,0);
        if(!active){
            add("Keep Racing","",OA_BACK,0,1,0);
            add("Leave Race","",view.arcade?OA_LEAVE_ARCADE:OA_LEAVE_RACE,0,1,0);
        }
    }
    else if(view.screen==OS_ARCADE){
        SDL_strlcpy(view.title,"Online Arcade",sizeof(view.title));
        int drivers=0;
        for(int i=0;i<memberCount;i++)if(members[i].online&&!members[i].spectator)drivers++;
        view.cpuCount=drivers<ONLINE_PLAYERS?ONLINE_PLAYERS-drivers:0;
        snprintf(value,sizeof(value),"%d connected",memberCount);add("Players / ping",value,OA_PLAYERS,0,1,0);
        if(view.racing)add(view.localSeat>=0?"Return to Race":"Join Race","",OA_RESUME,0,1,0);
        else{
            if(view.nextRaceSeconds>0)snprintf(value,sizeof(value),"%d s",view.nextRaceSeconds);
            else SDL_strlcpy(value,"Starting…",sizeof(value));
            add("Next automatic start",value,OA_NONE,0,0,0);
        }
        snprintf(value,sizeof(value),"%s",nextVariant>=0&&rw_car_allowed(view.nextClass,nextVariant)?rw_car_name(rw_car_model(nextVariant)):"Automatic selection");add("Car for next race",value,OA_ARCADE_CAR,0,1,0);
        int nextCourse=view.nextCourse>=0&&view.nextCourse<4?view.nextCourse:0;
        SDL_strlcpy(view.subtitle,rw_course_name(view.racing?settings.course:nextCourse),sizeof(view.subtitle));
        view.roomClass=(view.racing?settings.classIndex:view.nextClass)+1;
        snprintf(value,sizeof(value),"Class %d%s",(classVote>=0?classVote:view.nextClass)+1,classVote>=0?"":" (no vote)");add("Vote next class",value,OA_ARCADE_CLASS_VOTE,0,1,0);
        snprintf(value,sizeof(value),"%s%s",rw_course_name(courseVote>=0?courseVote:nextCourse),courseVote>=0?"":" (no vote)");add("Vote next course",value,OA_ARCADE_VOTE,0,1,0);
        add("Write message",chat,OA_CHAT,0,1,1);
        add("Leave Online Arcade","",OA_LEAVE_ARCADE,0,1,0);
    }else if(view.screen==OS_CHAT){
        SDL_strlcpy(view.title,view.arcade?"Arcade community chat":"Lobby chat",sizeof(view.title));
        SDL_strlcpy(view.subtitle,view.arcade?"Online Arcade community":"Lobby members",sizeof(view.subtitle));
        add("Write message",chat,OA_CHAT,0,1,1);
        add("Back","",OA_BACK,0,1,0);
    }
    if(lobbyFocus){
        for(int i=0;i<view.count;i++)if(view.rows[i].action==lobbyFocus&&view.rows[i].enabled){
            view.selected=i;break;
        }
        lobbyFocus=OA_NONE;
    }
    if(view.selected>=view.count)view.selected=view.count?view.count-1:0;
}
void OnlineSetDisc(const char*path){if(!view.active)SDL_strlcpy(disc,path?path:"",sizeof(disc));}
void OnlineSetServer(const char*url){if(!view.active&&url)SDL_strlcpy(server,url,sizeof(server));}
void OnlineSetSpeedUnits(const char*units){if(!view.active){requestedSpeedUnits=units&&!strcmp(units,"mph")?RAGE_UNITS_MPH:units&&!strcmp(units,"kmh")?RAGE_UNITS_KMH:0;hudUnitsRevision=0;}}
const OnlineView *OnlineViewState(void){rows();return &view;}
void OnlineOpen(void){if(view.active)return;view.active=1;view.panel=1;view.screen=OS_PROFILE;view.selected=0;view.status[0]=0;rows();}
void OnlineOpenLobby(void){OnlineOpen();if(view.screen==OS_PROFILE)connectAs("guest");}
int OnlineActive(void){return view.active;}
int OnlineRaceActive(void){return view.racing;}
int OnlineReplayActive(void){return view.replaying;}
void OnlineGarageAngles(float *yaw,float *pitch){
    if(view.screen==OS_RESULTS){*yaw=0;*pitch=0;return;}
    *yaw=garageYaw;
    *pitch=0;
}
void OnlineGarageDrag(float dx,float dy){
    if(OnlineGarageVariant()<0)return;
    (void)dy;
    garageYaw=fmodf(garageYaw-dx*.35f,360.f);
}
int OnlineGarageVariant(void){
    if(!view.active || view.racing)return -1;
    if(view.screen==OS_RESULTS)return resultVariant;
    if(view.screen!=OS_DRIVER_SETUP)return -1;
    if(roomId){Member *m=me();return m&&!m->spectator?m->variant:-1;}
    return rw_class_car(FirstCarClass(browseModel),browseModel);
}
int OnlineGaragePaint(int *first,int *second){
    int model=rw_car_model(OnlineGarageVariant());
    *first=*second=-1;
    if(!paintKnown || (unsigned)model>=PAINT_MODELS)return view.customizing && paintModel==model;
    int editing=view.customizing && paintModel==model;
    const int *paint=editing?draftPaint:savedPaint[model];
    *first=paint[0];*second=paint[1];
    return editing;
}
static int readGarage(const uint8_t *data,size_t size){
    yyjson_doc *doc=yyjson_read((const char *)data,size,0);
    if(!doc)return 0;
    yyjson_val *paints=yyjson_obj_get(yyjson_doc_get_root(doc),"paints");
    int ok=yyjson_is_obj(paints),updated[PAINT_MODELS][2];
    for(int i=0;i<PAINT_MODELS && ok;i++){
        char key[8];snprintf(key,sizeof(key),"%d",i);
        yyjson_val *pair=yyjson_obj_get(paints,key);
        for(int c=0;c<2;c++){
            yyjson_val *v=yyjson_arr_get(pair,c);
            int64_t color=yyjson_get_sint(v);
            if(pair && (yyjson_arr_size(pair)!=2 || !yyjson_is_int(v) || color<0 || color>=PAINT_COLOURS))ok=0;
            updated[i][c]=pair?(int)color:-1;
        }
    }
    if(ok){memcpy(savedPaint,updated,sizeof(savedPaint));paintKnown=1;}
    yyjson_doc_free(doc);return ok;
}
int OnlinePanelOpen(void){return view.panel;}
static int BrowserRow(const OnlineView *v,OnlineAction action,int last){
    for(int i=0;i<v->count;i++){
        int row=last?v->count-1-i:i;
        if(v->rows[row].enabled && v->rows[row].action==action)return row;
    }
    return -1;
}

int OnlineBrowserMove(const OnlineView *v,int horizontal,int direction){
    if(v->screen!=OS_ROOMS)return -1;
    if((unsigned)v->selected>=(unsigned)v->count){
        int first=BrowserRow(v,OA_JOIN,0);
        return first>=0?first:BrowserRow(v,OA_QUICK_ROOM,0);
    }
    const OnlineRow *row=&v->rows[v->selected];
    OnlineAction a=row->action;
    int left=direction<0;
    int first=BrowserRow(v,OA_JOIN,0),last=BrowserRow(v,OA_JOIN,1);
    int create=BrowserRow(v,OA_QUICK_ROOM,0);
    int footer=a==OA_QUICK_ROOM || a==OA_JOIN_BY_CODE || a==OA_PROFILE_OPTIONS;
    if(horizontal){
        if(a==OA_JOIN && !left){
            lastBrowserRoom=row->argument;
            return BrowserRow(v,OA_DRIVER_SETUP,0);
        }
        if(a==OA_ARCADE && left)return create;
        if(a==OA_BACK && left)return first>=0?first:create;
        if(a==OA_DRIVER_SETUP && left){
            for(int i=first;i>=0 && i<=last;i++)
                if(v->rows[i].argument==lastBrowserRoom)return i;
            return first>=0?first:create;
        }
        if(footer){
            int end=BrowserRow(v,OA_PROFILE_OPTIONS,0);
            return SDL_clamp(v->selected+(left?-1:1),create,end);
        }
        return -1;
    }
    OnlineAction next=OA_NONE;
    if(a==OA_ARCADE)next=left?OA_DRIVER_SETUP:OA_BACK;
    if(a==OA_BACK)next=left?OA_ARCADE:OA_DRIVER_SETUP;
    if(a==OA_DRIVER_SETUP)next=left?OA_BACK:OA_ARCADE;
    if(a==OA_JOIN){
        if(left && v->selected==first)next=BrowserRow(v,OA_NEXT_ROOMS,0)>=0?OA_NEXT_ROOMS:OA_BACK;
        else if(!left && v->selected==last)return create;
        else return v->selected+(left?-1:1);
    }
    if(footer)return left && last>=0?last:BrowserRow(v,left?OA_BACK:OA_ARCADE,0);
    if(a==OA_NEXT_ROOMS)return left?BrowserRow(v,OA_BACK,0):first;
    return BrowserRow(v,next,0);
}

int OnlineNextRow(const OnlineView *v,int direction){
    if(v->screen==OS_ROOMS)return OnlineBrowserMove(v,0,direction);
    int first=0;
    if(v->screen==OS_RESULTS)first=v->resultDrivers;
    if(v->screen==OS_ROOM_SETTINGS)first=v->rulesFirst;
    if(v->screen==OS_CONFIRM_LEAVE)first=v->count-2;
    if(v->screen==OS_JOIN_CODE)first=v->count-3;
    first=SDL_max(0,first);
    int row=v->selected;
    if(row<first || row>=v->count)row=direction<0?first:v->count-1;
    for(int i=first;i<v->count;i++){
        row+=direction<0?-1:1;
        if(row<first)row=v->count-1;
        if(row>=v->count)row=first;
        if(v->rows[row].enabled)return row;
    }
    return -1;
}
void OnlineSelect(int row){
    if(row<0)return;
    rows();
    if(view.screen==OS_RESULTS && row<view.resultDrivers)
        row=view.selected==view.resultDrivers?view.count-1:view.resultDrivers;
    if(view.screen==OS_ROOM_SETTINGS && row<view.rulesFirst)
        row=view.selected==view.count-1?view.rulesFirst:view.count-1;
    if(view.screen==OS_CONFIRM_LEAVE && row<view.count-2)
        row=view.selected==view.count-1?view.count-2:view.count-1;
    if(view.screen==OS_JOIN_CODE && row<view.count-3)
        row=view.selected==view.count-1?view.count-3:view.count-1;
    if(row>=0&&row<view.count)view.selected=row;
}
void OnlineSetInput(int held,int stick,int throttle,int brake,int analog){inputHeld=held;inputStick=stick;inputThrottle=throttle;inputBrake=brake;inputAnalog=analog;rawInputActive=0;}
int OnlineForceFeedback(int32_t values[8]){return view.racing&&!resultsAvailable&&connected&&!view.panel&&on_feedback(values);}
void OnlineEffectsVolume(float gain){
    uint64_t fadeAt=view.replaying?0:localFinishedAt?localFinishedAt+2500:resultsAvailable?resultsAt:0,now=SDL_GetTicks();
    if(fadeAt){float remaining=fadeAt>now?(float)(fadeAt-now)/2500.0f:0;if(remaining<1)gain*=remaining;}
    if(audio)SDL_SetAudioStreamGain(audio,gain);
}
void OnlineSetDriverInput(int held,const int32_t words[8]){int up=rawInput[6],down=rawInput[7];memcpy(rawInput,words,sizeof(rawInput));rawInput[6]|=up;rawInput[7]|=down;inputHeld=held;inputStick=inputThrottle=inputBrake=inputAnalog=0;rawInputActive=1;}
static void disconnect(int closeUI){ClearChat();stopRace();connected=0;token[0]=0;roomId=memberCount=offeredRoom=wantArcade=view.arcade=0;courseVote=classVote=-1;OnlineTransportStop(transport);if(loaded){on_release();loaded=0;}view.screen=OS_PROFILE;view.panel=1;view.active=!closeUI;view.textSelected=0;view.editing=0;editing=NULL;}
void OnlineSetCarLightsEnabled(int enabled){on_lights_enabled(enabled);}
static void finishGarageSetup(void){
    Member *m=me();
    modelSetup[paintModel]=draftSetup;
    if(m && setupRoom==roomId && setupVariant==m->variant && !m->spectator && !roomStatus &&
       (draftSetup.manual!=m->manual || draftSetup.tire!=m->tire))
        setCar(m->variant,draftSetup.manual,draftSetup.tire);
    view.customizing=0;lobbyFocus=OA_CUSTOMIZE;fail("");
}
void OnlineActionDo(OnlineAction action,int arg,int direction){
    Member*m=me();int step=direction<0?-1:1;
    if(view.screen==OS_DRIVER_SETUP && view.customizing){
        if(paintPending)return;
        if(action==OA_PALETTE && (unsigned)arg<2 && (unsigned)paintModel<PAINT_MODELS)
            view.openPalette=view.openPalette==arg?-1:arg;
        else if(action==OA_BACK){view.customizing=0;lobbyFocus=OA_CUSTOMIZE;fail("");}
        else if(action==OA_TIRE_BALANCE && (tireSupported || duel) && (!m || (!m->spectator && !roomStatus)))
            draftSetup.tire=SDL_clamp(direction?draftSetup.tire-step:4-arg,0,4);
        else if(action==OA_GEARBOX && rw_car_automatic(setupVariant) && (!m || (!m->spectator && !roomStatus)))
            draftSetup.manual=direction?direction>0:!draftSetup.manual;
        else if(action==OA_FACTORY)draftPaint[0]=draftPaint[1]=-1;
        else if(action==OA_PAINT_BODY || action==OA_PAINT_ACCENT){
            int c=action==OA_PAINT_ACCENT;
            int colour=arg;
            if(direction){
                int start=draftPaint[c]<0 && step<0?0:draftPaint[c];
                colour=(start+step+PAINT_COLOURS)%PAINT_COLOURS;
            }
            if((unsigned)colour<PAINT_COLOURS){
                if(draftPaint[c]<0)draftPaint[1-c]=colour;
                draftPaint[c]=colour;
            }
        }else if(action==OA_APPLY_PAINT){
            if((unsigned)paintModel>=PAINT_MODELS || !memcmp(savedPaint[paintModel],draftPaint,sizeof(draftPaint)))finishGarageSetup();
            else if(OnlineTransportGarage(transport,token,paintModel,draftPaint[0],draftPaint[1])){
                paintPending=2;fail("");
            }else fail("Could not start saving. Try Apply again.");
        }
        return;
    }
    if(action==OA_CUSTOMIZE && view.screen==OS_DRIVER_SETUP){
        int model=rw_car_model(OnlineGarageVariant());
        if((unsigned)model>=sizeof(modelSetup)/sizeof(modelSetup[0]) || !connected)return;
        if(!paintKnown && (unsigned)model<PAINT_MODELS){
            if(!paintPending)paintPending=OnlineTransportGarage(transport,token,-1,0,0);
            fail(paintPending?"Loading saved colours...":"Could not load colours. Try again.");
            paintModel=model;
            return;
        }
        paintModel=model;setupVariant=OnlineGarageVariant();setupRoom=roomId;
        draftSetup=m?(GarageSetup){1,m->manual,m->tire}:modelSetup[model];
        draftSetup.chosen=1;
        if(!rw_car_automatic(setupVariant))draftSetup.manual=1;
        initialSetup=draftSetup;
        if((unsigned)model<PAINT_MODELS)memcpy(draftPaint,savedPaint[model],sizeof(draftPaint));
        view.customizing=1;view.openPalette=-1;view.selected=0;fail("");return;
    }
    if(action==OA_JOIN_BY_CODE && view.screen==OS_ROOMS && view.lobbyCodes){
        inviteInput[0]=0;
        view.status[0]=0;
        view.screen=OS_JOIN_CODE;
        rows();
        view.selected=view.count-3;
        action=OA_CODE_INPUT;
    }
    if(view.screen==OS_JOIN_CODE){
        if(action==OA_BACK){
            OnlineCancelEditing();
            view.screen=OS_ROOMS;
            lobbyFocus=OA_JOIN_BY_CODE;
            view.status[0]=0;
        }else if(action==OA_CODE_INPUT){
            editing=inviteInput;editCapacity=sizeof(inviteInput);
            SDL_strlcpy(editOriginal,inviteInput,sizeof(editOriginal));
            view.editing=OA_CODE_INPUT;view.textSelected=0;
        }else if(action==OA_CODE_SUBMIT){
            if(strlen(inviteInput)!=6 || strspn(inviteInput,"ABCDEFGHIJKLMNOPQRSTUVWXYZ23456789")!=6){
                fail("Use six letters or digits 2-9.");
                view.selected=view.count-3;
                OnlineActionDo(OA_CODE_INPUT,0,0);
            }else{
                if(sendText("joinByCode","code",inviteInput))fail("Joining lobby...");
                else{
                    fail("Could not send the code. Try again.");
                    view.selected=view.count-3;
                    OnlineActionDo(OA_CODE_INPUT,0,0);
                }
            }
        }
        return;
    }
    if(action==OA_DRIVER_SETUP){
        paintModel=-1;view.customizing=0;
        if(!paintKnown && !paintPending)paintPending=OnlineTransportGarage(transport,token,-1,0,0);
        garageYaw=0;
        browseModel=preferredModel;view.screen=OS_DRIVER_SETUP;view.selected=0;
        rows();
        if(view.count && !view.rows[0].enabled)view.selected=view.count-1;
        return;
    }
    if(action==OA_BACK&&view.screen==OS_ROOM){sendSimple("leaveRoom");return;}
    if(action==OA_ROOM_SETTINGS && view.screen==OS_ROOM){
        ruleDraft=settings;view.status[0]=0;view.screen=OS_ROOM_SETTINGS;view.rulesFirst=view.selected=0;rows();return;
    }
    if(view.screen==OS_ROOM_SETTINGS && action!=OA_BACK){
        int editable=host&&!duel&&!roomStatus;
        if(action==OA_RULES_DONE){
            if(editable && memcmp(&ruleDraft,&settings,sizeof(settings)) && !sendSettings(&ruleDraft)){
                fail("Could not send the lobby rules.");return;
            }
            action=OA_BACK;
        }else{
            if(!editable)return;
            Settings next=ruleDraft;
            switch(action){
            case OA_COURSE:
                for(int attempt=0;attempt<4;attempt++){
                    next.course=(next.course+step+4)%4;
                    if(rw_course_allowed(next.classIndex,next.course))break;
                }
                break;
            case OA_CLASS:
                next.classIndex=(next.classIndex+step+6)%6;
                if(!rw_course_allowed(next.classIndex,next.course))next.course=0;
                break;
            case OA_LAPS:next.laps=(next.laps+step+5)%6+1;break;
            case OA_REVERSE:next.reverse=!next.reverse;break;
            case OA_RIVALS:next.rivals=!next.rivals;break;
            case OA_MAX_PLAYERS:break;
            default:return;
            }
            int capacity=rw_max_humans(next.classIndex,next.course,next.reverse);
            int minimum=SDL_max(1,view.roomDrivers);
            if(capacity<minimum){fail("This course has too few grid places.");return;}
            next.maxPlayers=SDL_clamp(next.maxPlayers,minimum,capacity);
            if(action==OA_MAX_PLAYERS){
                int range=capacity-minimum+1;
                next.maxPlayers=minimum+(next.maxPlayers-minimum+step+range)%range;
            }
            ruleDraft=next;view.status[0]=0;return;
        }
    }
    if(action==OA_BACK&&(view.screen==OS_ROOM_SETTINGS||view.screen==OS_DRIVER_SETUP)){lobbyFocus=view.screen==OS_DRIVER_SETUP?OA_DRIVER_SETUP:OA_ROOM_SETTINGS;view.screen=roomId?OS_ROOM:OS_ROOMS;view.selected=0;return;}
    if(action==OA_PROFILE_OPTIONS||action==OA_ACCOUNT||action==OA_CONNECTION){if(action==OA_PROFILE_OPTIONS)profileReturn=view.screen==OS_ROOMS?OS_ROOMS:OS_PROFILE;view.screen=action==OA_PROFILE_OPTIONS?OS_PROFILE_OPTIONS:action==OA_ACCOUNT?OS_ACCOUNT:OS_CONNECTION;view.selected=0;return;}
    if(action==OA_BACK&&(view.screen==OS_PROFILE_OPTIONS||view.screen==OS_ACCOUNT||view.screen==OS_CONNECTION)){view.screen=view.screen==OS_PROFILE_OPTIONS?profileReturn:OS_PROFILE_OPTIONS;view.selected=0;return;}
    if(action==OA_SERVER||action==OA_NAME||action==OA_PASSWORD||action==OA_CHAT){editing=action==OA_SERVER?server:action==OA_NAME?name:action==OA_PASSWORD?password:chat;editCapacity=action==OA_SERVER?sizeof(server):action==OA_NAME?sizeof(name):action==OA_PASSWORD?sizeof(password):sizeof(chat);SDL_strlcpy(editOriginal,editing,sizeof(editOriginal));view.editing=(int)action;view.textSelected=0;return;}
    if(action==OA_GUEST||action==OA_LOGIN||action==OA_REGISTER){connectAs(action==OA_GUEST?"guest":action==OA_LOGIN?"login":"register");return;}
    if(action==OA_ARCADE){ClearChat();leavingArcade=0;view.arcade=wantArcade=1;if(!connected){connectAs("guest");return;}sendSimple("joinArcade");view.screen=OS_ARCADE;view.panel=1;return;}
    if(view.screen==OS_RESULTS && action==OA_REPLAY){startReplay();return;}
    if(view.screen==OS_RESULTS && action==OA_RESULT_SETUP){
        discardRecording();
        view.screen=view.arcade?OS_ARCADE:roomId?OS_ROOM:OS_ROOMS;
        lobbyFocus=view.arcade?OA_ARCADE_CAR:host?OA_ROOM_SETTINGS:OA_DRIVER_SETUP;
        view.selected=0;
        return;
    }
    if(view.screen==OS_RESULTS && action==OA_MAIN_MENU){
        if(connected && (roomId || view.arcade))OnlineTransportLeave(transport,view.arcade);
        disconnect(1);
        return;
    }
    if(action==OA_BACK && view.screen==OS_CONFIRM_LEAVE){view.screen=OS_RACE;lobbyFocus=OA_ASK_LEAVE;return;}
    if(action==OA_BACK){if(view.screen==OS_CHAT){view.screen=chatReturn;lobbyFocus=OA_OPEN_CHAT;view.selected=0;return;}if(view.screen==OS_RESULTS){discardRecording();view.screen=view.arcade?OS_ARCADE:roomId?OS_ROOM:OS_ROOMS;view.selected=0;return;}if(view.screen==OS_PLAYERS){view.screen=playersReturn;lobbyFocus=OA_PLAYERS;view.selected=0;return;}if(view.arcade&&view.screen==OS_ARCADE&&view.racing){view.panel=0;view.screen=OS_RACE;return;}disconnect(view.screen==OS_PROFILE||view.screen==OS_ROOMS);return;}
    if(!connected)return;
    switch(action){
    case OA_LEAVE_ARCADE:sendSimple("leaveArcade");leavingArcade=1;stopRace();view.arcade=wantArcade=0;pendingSeat=-1;controlAt=0;view.screen=OS_ROOMS;view.panel=1;view.selected=0;break;
    case OA_ARCADE_LOBBY:view.screen=OS_ARCADE;view.panel=1;view.selected=0;break;
    case OA_OPEN_CHAT:chatReturn=view.screen;view.screen=OS_CHAT;view.panel=1;view.selected=0;break;
    case OA_CHAT_SCROLL:if(!view.chatCount)break;view.chatOffset-=step;if(view.chatOffset<0)view.chatOffset=0;if(view.chatOffset>view.chatCount-1)view.chatOffset=view.chatCount-1;break;
    case OA_ARCADE_CAR:for(int i=0;i<32;i++){nextVariant=(nextVariant+step+32)%32;if(rw_car_allowed(view.nextClass,nextVariant)){sendNumber("arcadeCar","variant",nextVariant);break;}}break;
    case OA_ARCADE_CLASS_VOTE:classVote=((classVote>=0?classVote:view.nextClass)+step+6)%6;sendNumber("arcadeClassVote","classIndex",classVote);break;
    case OA_ARCADE_VOTE:courseVote=((courseVote>=0?courseVote:view.nextCourse)+step+4)%4;if(courseVote==3&&view.nextClass<2)courseVote=step>0?0:2;sendNumber("arcadeVote","course",courseVote);break;
    case OA_BROWSE_MODEL:
        if(view.screen==OS_DRIVER_SETUP&&!roomId){
            int count=1+rw_car_models();
            browseModel=(browseModel+1+step+count)%count-1;
        }
        break;
    case OA_PREFERRED_CAR:{
        if(view.screen!=OS_DRIVER_SETUP||roomId||arg< -1||arg>=rw_car_models())break;
        preferredModel=arg;view.screen=OS_ROOMS;lobbyFocus=OA_DRIVER_SETUP;
        break;
    }
    case OA_QUICK_ROOM:roomEntryAction=OA_QUICK_ROOM;sendSimple("quickRoom");break;
    case OA_SPECTATOR:if(m&&!duel)sendBool("setSpectator","spectator",!m->spectator);break;
    case OA_JOIN:roomEntryAction=OA_JOIN;sendNumber("joinRoom","roomId",arg);break;
    case OA_READY:if(m && !roomStatus && !m->spectator && (!host || duel) && m->variant>=0)sendBool("setReady","ready",!m->ready);break;
    case OA_START:sendSimple("startRace");break;
    case OA_LEAVE_ROOM:sendSimple("leaveRoom");break;
    case OA_LEAVE_RACE:sendSimple("leaveRace");stopRace();view.screen=OS_ROOM;view.panel=1;break;
    case OA_WATCH:sendSimple("watchRace");break;
    case OA_RESUME:view.panel=0;view.screen=OS_RACE;break;
    case OA_ASK_LEAVE:view.screen=OS_CONFIRM_LEAVE;rows();view.selected=view.count-2;break;
    case OA_PLAYERS:playersReturn=view.screen;view.screen=OS_PLAYERS;view.panel=1;view.selected=0;break;
    case OA_NEXT_ROOMS:
        if(roomCount>6){
            roomPage=(roomPage+step+(roomCount+5)/6)%((roomCount+5)/6);
            lobbyFocus=OA_NEXT_ROOMS;
        }
        break;
    case OA_CAR:
        if(m && !duel && !roomStatus && !m->spectator){
            int variant=RoomCarStep(m->variant,step);
            if(variant>=0 && variant!=m->variant){
                roomModel=rw_car_model(variant);
                GarageSetup pref=modelSetup[rw_car_model(variant)];
                setCar(variant,!rw_car_automatic(variant)||(pref.chosen?pref.manual:m->manual),
                       tireSupported && pref.chosen?pref.tire:m->tire);
            }
        }
        break;
    default:break;
    }
}
void OnlineSelectText(void){view.textSelected=editing && *editing;}
void OnlineText(const char*text){if(!editing||!text||!*text)return;
    if(view.editing==OA_CODE_INPUT){
        size_t used=view.textSelected?0:strlen(inviteInput);
        size_t length=strlen(text);
        while(length && strchr(" \t\r\n",text[length-1]))length--;
        while(length && strchr(" \t\r\n",*text)){text++;length--;}
        if(!length)return;
        if(length>=sizeof(inviteInput)-used ||
           strspn(text,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz23456789")<length){
            fail("Use six letters or digits 2-9.");return;
        }
        for(size_t i=0;i<length;i++){
            char c=text[i];inviteInput[used++]=c>='a'&&c<='z'?(char)(c-'a'+'A'):c;
        }
        inviteInput[used]=0;view.textSelected=0;view.status[0]=0;return;
    }
    size_t have=view.textSelected?0:strlen(editing),n=strlen(text);
    if(n<editCapacity-have){memcpy(editing+have,text,n+1);view.textSelected=0;}
}
void OnlineBackspace(void){if(!editing)return;size_t n=strlen(editing);if(!n)return;
    if(view.textSelected)n=0;
    else do{--n;}while(n&&((unsigned char)editing[n]&0xc0)==0x80);
    view.textSelected=0;editing[n]=0;if(view.editing==OA_CODE_INPUT)view.status[0]=0;}
void OnlineFinishEditing(void){
    if(view.editing==OA_CHAT){
        char message[sizeof(chat)];
        const char *start=chat+strspn(chat," \t\r\n");
        size_t length=strlen(start);
        while(length && strchr(" \t\r\n",start[length-1]))length--;
        if(!length)return;
        memcpy(message,start,length);
        message[length]=0;
        if(!sendText("chat","text",message)){fail("Could not send message.");return;}
        chat[0]=0;view.textSelected=0;
        return;
    }
    view.textSelected=0;view.editing=0;editing=NULL;memset(editOriginal,0,sizeof(editOriginal));
}
void OnlineCancelEditing(void){if(editing && view.editing!=OA_CHAT)SDL_strlcpy(editing,editOriginal,editCapacity);view.textSelected=0;view.editing=0;editing=NULL;memset(editOriginal,0,sizeof(editOriginal));}
static void LeaveChatField(void){
    OnlineCancelEditing();
    /* Prefer the footer action. Otherwise focus an available lobby control. */
    OnlineAction primary=OA_BACK;
    if(view.screen==OS_ROOM)primary=roomStatus?OA_WATCH:host&&!duel?OA_START:OA_READY;
    if(view.screen==OS_ARCADE)primary=OA_RESUME;
    for(int i=0;i<view.count;i++){
        if(!view.rows[i].enabled)continue;
        if(view.rows[i].action==OA_PLAYERS || view.rows[i].action==OA_ROOM_SETTINGS)view.selected=i;
        if(view.rows[i].action==primary){view.selected=i;break;}
    }
}
void OnlinePauseMenu(void){if(view.replaying){showResults();return;}if(view.screen==OS_DRIVER_SETUP && view.customizing && view.openPalette>=0){view.openPalette=-1;return;}if(view.screen==OS_JOIN_CODE){OnlineActionDo(OA_BACK,0,0);return;}if(view.editing==OA_CHAT){LeaveChatField();return;}if(view.editing){OnlineCancelEditing();return;}if(view.finishing){showResults();return;}if(view.panel && (view.screen==OS_CHAT || view.screen==OS_PLAYERS || view.screen==OS_CONFIRM_LEAVE)){OnlineActionDo(OA_BACK,0,0);return;}if(view.racing){view.panel=!view.panel;view.screen=OS_RACE;view.selected=0;}else OnlineActionDo(OA_BACK,0,0);}
void OnlineTick(void){
    if(!view.active)return;static uint8_t packet[65537];int type;size_t size;
    if(notificationUntil&&SDL_GetTicks()>=notificationUntil){view.notification[0]=0;notificationUntil=0;}
    /* Only free a worker known to have finished before draining its queue.
     * Otherwise it can enqueue a last token/error between Poll and Done. */
    int transportDone=transport&&OnlineTransportDone(transport);
    while(transport&&OnlineTransportPoll(transport,&type,packet,sizeof(packet),&size)){
        if(type==ONLINE_TEXT)handleText(packet,size);else if(type==ONLINE_FRAME)handleFrame(packet,size);
        else if(type==ONLINE_GARAGE || type==ONLINE_GARAGE_ERROR){
            int saving=paintPending==2;
            paintPending=0;
            if(type==ONLINE_GARAGE && readGarage(packet,size)){
                if(view.screen==OS_DRIVER_SETUP && paintModel>=0){
                    if(saving && view.customizing)finishGarageSetup();
                    else if(!saving && !view.customizing && paintModel==rw_car_model(OnlineGarageVariant()))OnlineActionDo(OA_CUSTOMIZE,0,0);
                }
            }else if(view.screen==OS_DRIVER_SETUP && paintModel>=0)
                fail(saving?"Could not save colours. Try Apply again.":"Could not load colours. Select Customize to retry.");
        }
        else if(type==ONLINE_AUTH){yyjson_doc*d=yyjson_read((char*)packet,size,0);if(d){SDL_strlcpy(token,string(yyjson_doc_get_root(d),"token"),sizeof(token));yyjson_doc_free(d);}}
        else if(type==ONLINE_REPLACED){token[0]=0;retryAt=0;connected=0;stopRace();view.panel=1;view.screen=OS_PROFILE;fail((char*)packet);}
        else if(type==ONLINE_ERROR||type==ONLINE_CLOSED){fail((char*)packet);if(token[0])retryAt=SDL_GetTicks()+1000;connected=0;view.panel=1;view.screen=OS_PROFILE;}
    }
    if(transport&&transportDone){
        OnlineTransportFree(transport);transport=NULL;
        if(connected){connected=0;retryAt=token[0]?SDL_GetTicks()+1000:0;
            fail("Connection ended. Reconnecting...");view.panel=1;view.screen=OS_PROFILE;}
    }
    if(!transport&&!connected&&token[0]&&retryAt&&SDL_GetTicks()>=retryAt){retryAt=0;connectAs("resume");}
    if(view.replaying){if(!connected)stopRace();else advanceReplay();}
    else if(presenting&&gotFrame&&connected && view.racing){
        uint64_t now=SDL_GetTicks();double delta=(double)(now-lastClock);lastClock=now;if(delta>250)delta=250;accumulator+=delta;
        if(!resultsAvailable&&view.localSeat>=0&&marginCount&&clockObservation){clockObservation=0;int low=margins[0];for(int i=1;i<marginCount;i++)if(margins[i]<low)low=margins[i];
            if(!clockStarted){clockStarted=1;marginCount=marginAt=0;}
            else if(low<0||low>10){accumulator+=(2-low)*20;settleSeq=rw_input_seq()+1;marginCount=marginAt=0;}
            else if(low<2)accumulator+=1;else if(low>3)accumulator-=1;
        }
        int steps=0;while(accumulator>=20&&steps++<16){sampleTick();accumulator-=20;}
        int32_t*h=rw_hud();if(h)memcpy(view.hud,h,sizeof(view.hud));
        if(view.localSeat>=0&&view.hud[9]==2&&!localFinishedAt)localFinishedAt=SDL_GetTicks();
        if(resultsAvailable&&resultStatus){view.hud[9]=resultStatus;view.hud[4]=resultPlace;if(resultTime>=0)view.hud[6]=resultTime;}
    }
    if(view.finishing&&SDL_GetTicks()>=resultsAt)showResults();
    rows();
}
void OnlineShutdown(void){disconnect(1);if(transport){OnlineTransportFree(transport);transport=NULL;}}
