#include "console_aux.h"
#include "menu_console.h"
#include "console_ui.h"
#include "game/menu.h"
#include "game/replay_internal.h"
#include "game/track_internal.h"
#include "game/cd.h"
#include "game/car_track_internal.h"
#include "game/records_internal.h"
#include "game/menu_internal.h"
#include "game/asset.h"
#include "game/race.h"
#include "game/race_internal.h"
#include "game/audio_internal.h"
#include "game/save_internal.h"
#include "game/screens.h"
#include "game/memcard.h"
#include "game/memcard_internal.h"
#include "game/scene_runtime.h"
#include "game/player_car_internal.h"
#include "game/scene.h"
#include "game/state.h"
#include <stdio.h>
#include <string.h>
static int queue=-1,queueClick,backPending,cardConfirm,queuedScene=-1;
static char nameDraft[RECORD_NAME_LENGTH+1];
static int nameStep=-1,nameSubmit,nameReplace,resultChoice;
typedef enum ResultAction { RESULT_CONTINUE, RESULT_REPLAY, RESULT_SETUP, RESULT_MAIN } ResultAction;
static int replayReturnScene,finishClock;
static RecordEntry savedRecord;
static int ChoosingResult(void){return g_SceneId==GAME_SCENE_RECORD_ENTRY&&SceneRuntimeRecordEntry()->step==RECORD_ENTRY_STATE_WAIT_TO_FINISH;}
static int ResultChoices(void){
    if(ChoosingResult() || g_SceneId==GAME_SCENE_PRIZE)return ReplayHasRecording()?4:3;
    return g_SceneId==GAME_SCENE_LOST_RACE?2:1;
}
static ResultAction ResultActionAt(int row){
    return (ResultAction)(row>0 && !ReplayHasRecording()?row+1:row);
}
static const char *ResultLabel(ResultAction action){
    if(action==RESULT_CONTINUE)return g_SceneId==GAME_SCENE_PRIZE?"Continue Championship":"Race Again";
    if(action==RESULT_REPLAY)return "Replay";
    if(action==RESULT_SETUP)return "Change Course / Car";
    return "Main Menu";
}
static void WatchResultReplay(void){
    replayReturnScene=g_SceneId;
    if(ChoosingResult())savedRecord=*SceneRuntimeRecordEntry();
    g_SceneId=GAME_SCENE_REPLAY;
    SceneRuntimeBeforeDispatch(g_SceneId);
    BeginReplayAtClock(finishClock);
    RequestCdTrack(ReplayMusicTrack(g_GrandPrixMode,g_SeriesCleared));
    StartCdAudio();
    g_PadPressed&=(u16)~PAD_CONFIRM;
    queue=-1;
    queueClick=0;
}
static void ResumeReplayResult(void){
    /* Bypass entry handlers: they insert records and initialise a fresh payout. */
    if(!replayReturnScene)return;
    if(g_SceneId==GAME_SCENE_REPLAY)return;
    if((replayReturnScene==GAME_SCENE_PRIZE && g_SceneId==GAME_SCENE_ENTER_PRIZE) ||
       (replayReturnScene==GAME_SCENE_RECORD_ENTRY && g_SceneId==GAME_SCENE_ENTER_RECORD_ENTRY)){
        g_SceneId=replayReturnScene;
        SceneRuntimeBeforeDispatch(g_SceneId);
        if(g_SceneId==GAME_SCENE_RECORD_ENTRY)*SceneRuntimeRecordEntry()=savedRecord;
        resultChoice=ReplayHasRecording()?RESULT_REPLAY:RESULT_CONTINUE;
        g_PadPressed&=(u16)~PAD_CONFIRM;
    }
    replayReturnScene=0;
}
static int slotDialog, slotAction, slotClick, slotBack;
static ConsoleRect SlotCard(int i){return (ConsoleRect){54+396*i,282,380,235};}
static const ConsoleRect cardBack={54,648,84,42};
static const ConsoleRect slotDone={1042,647,184,43};
static int SlotHasLoad(const MemoryCardSession *m){
    return m->fromLoadMenu && MemoryCardSaveSlotValid(m->slot) && (m->slots.usedMask&(1<<m->slot));
}
static int SlotCanSave(const MemoryCardSession *m){
    if(!MemoryCardSaveSlotValid(m->slot))return 0;
    return m->freeBlocks>0 || (m->slots.usedMask&(0x10001<<m->slot));
}
static ConsoleRect SlotActionButton(const MemoryCardSession *m,int index){
    int choices=slotDialog?1+SlotCanSave(m)+SlotHasLoad(m):2;
    float width=(414-(choices-1)*10.0f)/choices;
    return (ConsoleRect){433+index*(width+10),386,width,46};
}
static void SlotName(const MemoryCardSession *m,int slot,char name[SAVE_TEAM_NAME_CAPACITY+1]){
    const GameSaveHeaderRow *header=&m->slots.headers[slot];
    int length=0;
    if(m->slots.usedMask&(1<<slot)){
        while(length<header->fields.nameLength && length<SAVE_TEAM_NAME_CAPACITY){
            name[length]=DecodeSaveNameCharacter(header->fields.name[length]);
            length++;
        }
    }
    name[length]=0;
}
static int ConfirmingCard(const MemoryCardSession *m){
    return m->menuPage==1 && m->phase>=MC_PROMPT_FORMAT_ASK && m->phase<MC_PROMPT_ACCESSING;
}
static int SaveGridReady(const MemoryCardSession *m){return m->menuState==MC_MENU_STATE_READY;}
static void CardGridPointer(MemoryCardSession *m,float x,float y,int click){
    if(!click && (slotClick || cardConfirm))return;
    if(m->menuPage==1 && ConfirmingCard(m)){
        for(int i=0;i<2;i++)if(ConsoleContains(SlotActionButton(m,i),x,y)){
            m->action.confirmChoice=i;
            if(click)cardConfirm=1;
        }
        return;
    }
    if(m->menuPage==1 && (m->phase==MC_PROMPT_CARD_FULL || m->phase==MC_PROMPT_NO_FILE)){
        if(click && ConsoleContains(SlotActionButton(m,0),x,y))cardConfirm=1;
        return;
    }
    if(m->menuPage!=0 || m->fadeStep!=0)return;
    if(slotDialog){
        for(int i=0;i<1+SlotCanSave(m)+SlotHasLoad(m);i++)if(ConsoleContains(SlotActionButton(m,i),x,y)){
            slotAction=i;
            if(click)slotClick=1;
        }
        return;
    }
    if(click && (ConsoleContains(cardBack,x,y) || ConsoleContains(slotDone,x,y))){slotBack=1;return;}
    for(int i=0;i<MEMORY_CARD_SAVE_SLOT_COUNT;i++)if(ConsoleContains(SlotCard(i),x,y)){
        m->slot=i;
        if(click)slotClick=1;
    }
}
static void UpdateSaveGrid(MemoryCardSession *m){
    if(m->menuPage==1){
        /* A declined overwrite returns the operation to its picker. */
        if(m->action.state==0){
            m->menuPage=0;
            m->phase=MC_PROMPT_NONE;
            g_PadPressed&=(u16)~(PAD_CONFIRM|PAD_CANCEL);
        }
        else if(cardConfirm)g_PadPressed|=PAD_CONFIRM;
        cardConfirm=0;
        return;
    }
    int confirm=(g_PadPressed&PAD_CONFIRM)||slotClick;
    int cancel=(g_PadPressed&PAD_CANCEL)||slotBack;
    int direction=(g_PadPressed&PAD_RIGHT)?1:(g_PadPressed&PAD_LEFT)?-1:0;
    slotClick=slotBack=0;
    g_PadPressed&=(u16)~(PAD_CONFIRM|PAD_CANCEL);
    g_PadPressedRepeat&=(u16)~PAD_DPAD;
    if(m->fadeStep!=0)return;
    if(!MemoryCardSaveSlotValid(m->slot))m->slot=0;
    if(!slotDialog){
        m->slot=(m->slot+direction+MEMORY_CARD_SAVE_SLOT_COUNT)%MEMORY_CARD_SAVE_SLOT_COUNT;
        if(cancel)g_PadPressed|=PAD_CANCEL;
        else if(confirm){slotDialog=1;slotAction=0;}
        return;
    }
    int choices=1+SlotCanSave(m)+SlotHasLoad(m);
    slotAction=(slotAction+direction+choices)%choices;
    if(!confirm && !cancel)return;
    slotDialog=0;
    if(cancel || slotAction==0)return;
    m->menuRow=m->saveMode=(slotAction==1 && SlotHasLoad(m));
    m->menuPage=1;
    m->action=(MemoryCardAction){0};
    g_PadPressed|=PAD_CONFIRM;
}
int PortConsoleAuxActive(void){return g_SceneId==GAME_SCENE_MEMORY_CARD||g_SceneId==GAME_SCENE_LOST_RACE||g_SceneId==GAME_SCENE_RACE_END||g_SceneId==GAME_SCENE_PRIZE||g_SceneId==GAME_SCENE_RECORD_ENTRY;}
unsigned PortConsoleAuxRevision(void){unsigned h=2166136261u;int state[]={slotDialog,slotAction,resultChoice,g_SceneId,g_BgmSelection,g_FadeLevel,g_GrandPrixClass,g_PlayerCarIndex,g_PlayerCar.drive.racePosition,g_RaceTotalTime};const unsigned char *p=(const unsigned char *)state;for(size_t i=0;i<sizeof(state);i++)h=(h^p[i])*16777619u;const void *data=NULL;size_t size=0;if(g_SceneId==GAME_SCENE_MEMORY_CARD){data=SceneRuntimeMemoryCard();size=sizeof(MemoryCardSession);}else if(g_SceneId==GAME_SCENE_PRIZE){data=MenuPrizeScreen();size=sizeof(PrizeScreen);}else if(g_SceneId==GAME_SCENE_RECORD_ENTRY){data=SceneRuntimeRecordEntry();size=sizeof(RecordEntry);}else if(g_SceneId==GAME_SCENE_LOST_RACE){data=SceneRuntimeLostRace();size=sizeof(LostRace);}p=data;for(size_t i=0;i<size;i++)h=(h^p[i])*16777619u;for(size_t i=0;i<sizeof(nameDraft);i++)h=(h^(unsigned char)nameDraft[i])*16777619u;return h;}
static ConsoleRect ResultRow(int i){return(ConsoleRect){916,225+i*63.0f,310,54};}
static int EditingRecord(void){return g_SceneId==GAME_SCENE_RECORD_ENTRY&&(SceneRuntimeRecordEntry()->step==RECORD_ENTRY_STATE_EDIT_LAP_NAME||SceneRuntimeRecordEntry()->step==RECORD_ENTRY_STATE_EDIT_RACE_NAME);}
int PortConsoleAuxNameActive(void){return EditingRecord();}
static void SyncName(void){
    if(!EditingRecord()){nameStep=-1;return;}
    RecordEntry *e=SceneRuntimeRecordEntry();if(nameStep==(int)e->step)return;
    nameStep=e->step;nameSubmit=0;nameReplace=1;
    int lap=e->step==RECORD_ENTRY_STATE_EDIT_LAP_NAME,row=lap?e->rankingRow:e->timeRow;
    nameDraft[0]=0;
    if((unsigned)g_GrandPrixSeries<RECORD_SERIES_COUNT&&(unsigned)row<RECORD_TABLE_LENGTH){
        RaceRecord *r=lap?&g_RankingRecords[g_GrandPrixSeries][SeriesCourseIndex()][row]:&g_TimeRecords[g_GrandPrixSeries][SeriesCourseIndex()][row];
        memcpy(nameDraft,r->driverName,RECORD_NAME_LENGTH);nameDraft[RECORD_NAME_LENGTH]=0;
        for(int n=RECORD_NAME_LENGTH;n>0&&nameDraft[n-1]==' ';n--)nameDraft[n-1]=0;
    }
}
void PortConsoleAuxText(const char *text){
    if(!EditingRecord()||!text)return;SyncName();
    for(const unsigned char *p=(const unsigned char *)text;*p;p++){
        if(*p=='\n'){nameSubmit=1;break;}
        if(*p==1){nameReplace=1;continue;}
        size_t n=strlen(nameDraft);
        if(*p=='\b'){if(nameReplace){nameDraft[0]=0;nameReplace=0;}else if(n)nameDraft[n-1]=0;continue;}
        unsigned char ch=*p;if(ch>='a'&&ch<='z')ch-=32;
        if(!((ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')||strchr(" .-!?@",ch)))continue;
        if(nameReplace){nameDraft[0]=0;nameReplace=0;n=0;}
        if(n<RECORD_NAME_LENGTH){nameDraft[n]=ch;nameDraft[n+1]=0;}
    }
}
void PortConsoleAuxBack(void){backPending=1;}
void PortConsoleAuxPointer(float x,float y,int click){
    if(g_SceneId==GAME_SCENE_LOST_RACE && g_SceneTimer>=0)return;
    if(PortConsoleAuxActive() && g_SceneId!=GAME_SCENE_MEMORY_CARD){
        if(!click && queue>=0 && queueClick && queuedScene==g_SceneId)return;
        int choices=ResultChoices();
        for(int i=0;i<choices;i++)if(ConsoleContains(ResultRow(i),x,y)){
            queue=i;
            queueClick=click;
            queuedScene=g_SceneId;
            break;
        }
        return;
    }
    if(g_SceneId==GAME_SCENE_MEMORY_CARD){MemoryCardSession *m=SceneRuntimeMemoryCard();
        if(SaveGridReady(m) || ConfirmingCard(m)){CardGridPointer(m,x,y,click);return;}
        if(!click)return;
        if(ConsoleContains(cardBack,x,y)){backPending=1;return;}
        if(m->menuState==MC_MENU_STATE_UNFORMATTED && !m->action.busy && ConsoleContains(SlotActionButton(m,0),x,y)){
            m->menuRow=0;
            cardConfirm=1;
        }
    }
}
/* The replay drives the cars again. Keep the order at the player's finish
 * before it can overwrite the race world. Rivals have no official times. */
static int finishOrder[RACE_CAR_SLOT_COUNT],finishRivals,finishPlace;
static void CaptureFinishOrder(void){
    if(g_SceneId!=GAME_SCENE_RACE)return;
    if(g_RacePhase!=RACE_PHASE_FINISHED && g_RacePhase!=RACE_PHASE_RETIRED){
        finishPlace=0;
        finishRivals=0;
        return;
    }
    if(finishPlace || !RaceHasRivals() || g_PlayerCar.lap<=g_LapCount)return;
    int place=g_PlayerCar.drive.racePosition;
    if(!IsValidRaceResultPlace(place))return;
    for(int slot=0;slot<RACE_CAR_SLOT_COUNT;slot++){
        if(g_Cars[slot].activeFlag==-1)continue;
        int pos=finishRivals;
        while(pos>0 && CarRaceProgress(&g_Cars[finishOrder[pos-1]])<CarRaceProgress(&g_Cars[slot])){
            finishOrder[pos]=finishOrder[pos-1];
            pos--;
        }
        finishOrder[pos]=slot;
        finishRivals++;
    }
    if(place<=finishRivals+1)finishPlace=place;
    else finishRivals=0;
}
static void PaintPrizeRow(ConsoleCanvas *c,float y,const char *label,s32 credits){
    ConsoleRect row={54,y,580,30};
    char amount[64];
    ConsoleFormatCredits(amount,credits);
    ConsoleRectFill(c,row,0x16212d,225);
    ConsoleText(c,row.x+16,y+5,20,335,label,0xdbe2eb,0);
    ConsoleText(c,row.x+row.w-16-ConsoleTextWidth(amount,20,0),y+5,20,220,amount,0xe6edf3,0);
}
static void PaintFinishOrder(ConsoleCanvas *c,int top,int stride){

    int count=finishRivals+1;
    int first=g_DuelEnabled?finishPlace:finishPlace>3?finishPlace-2:1;
    int rows=g_DuelEnabled?1:3;

    for(int rank=first;rank<=count && rank<first+rows;rank++){
        int you=rank==finishPlace;
        char label[48],value[64]="";
        if(you){
            int length=0;
            while(length<g_TeamNameLength && length<SAVE_TEAM_NAME_CAPACITY){
                label[length]=DecodeSaveNameCharacter(g_TeamNameChars[length]);
                length++;
            }
            while(length && label[length-1]==' ')length--;
            snprintf(label+length,sizeof(label)-length,"%sYOU",length?" · ":"");
            if(g_RaceTotalTime>0)FormatMenuTime(value,g_RaceTotalTime);
        }else{
            int slot=finishOrder[rank-(rank>finishPlace?2:1)];
            snprintf(label,sizeof(label),"CPU %02d",slot+1);
        }
        ConsoleRect row={54,top+(rank-first)*stride,580,stride-1};
        ConsoleRectFill(c,row,you?0x203044:0x16212d,225);
        if(you)ConsoleRectFill(c,(ConsoleRect){row.x,row.y,3,row.h},0xd14241,255);
        if(rank<=3)ConsoleArtwork(c,(ConsoleRect){row.x+12,row.y+(row.h-28)/2,56,28},rank,1);
        else {
            char position[8];
            snprintf(position,sizeof(position),"%d",rank);
            ConsoleText(c,row.x+16,row.y+11,19,50,position,0xdbe2eb,1);
        }
        float textY=row.y+(row.h-22)/2;
        ConsoleText(c,row.x+81,textY,20,280,label,0xe6edf3,you);
        ConsoleText(c,row.x+row.w-16-ConsoleTextWidth(value,20,0),textY,20,180,value,0xe6edf3,0);
    }
}
void PortConsoleAuxBeforeUpdate(void){
    ResumeReplayResult();
    if(g_SceneId!=GAME_SCENE_MEMORY_CARD || !SaveGridReady(SceneRuntimeMemoryCard()))slotDialog=slotAction=slotClick=slotBack=0;
    if(g_SceneId==GAME_SCENE_RACE)finishClock=g_EnvScriptClock;
    CaptureFinishOrder();
    if(g_SceneId!=GAME_SCENE_RECORD_ENTRY && g_SceneId!=GAME_SCENE_PRIZE)resultChoice=0;
    if(!PortConsoleAuxActive()){queue=-1;backPending=0;cardConfirm=0;nameStep=-1;return;}
    if(queuedScene!=g_SceneId){queue=-1;}
    if(g_SceneId==GAME_SCENE_MEMORY_CARD && ConfirmingCard(SceneRuntimeMemoryCard())){
        MemoryCardSession *m=SceneRuntimeMemoryCard();
        if((g_PadPressed|g_PadPressedRepeat)&PAD_LEFT)m->action.confirmChoice=0;
        if((g_PadPressed|g_PadPressedRepeat)&PAD_RIGHT)m->action.confirmChoice=1;
        g_PadPressedRepeat&=(u16)~(PAD_LEFT|PAD_RIGHT);
    }
    if(backPending){g_PadPressed|=PAD_CANCEL;backPending=0;}
if(g_SceneId==GAME_SCENE_RECORD_ENTRY){
    RecordEntry *entry=SceneRuntimeRecordEntry();
    if(entry->step==RECORD_ENTRY_STATE_WAIT_AFTER_LAP_NAME){
        /* The lap editor has already copied the name into both new records. */
        if((unsigned)g_GrandPrixSeries<RECORD_SERIES_COUNT &&
           (unsigned)entry->rankingRow>=RECORD_TABLE_LENGTH && (unsigned)entry->timeRow<RECORD_TABLE_LENGTH){
            entry->step=RECORD_ENTRY_STATE_EDIT_RACE_NAME;
            entry->nameCursor=0;
            entry->nameCharacter=g_TimeRecordNameCodes[0];
        }else{
            entry->step=RECORD_ENTRY_STATE_WAIT_TO_FINISH;
        }
        queue=-1;
        g_PadPressed&=(u16)~PAD_CONFIRM;
    }
}
if(ChoosingResult() || g_SceneId==GAME_SCENE_PRIZE){
    if(g_SceneId==GAME_SCENE_PRIZE && MenuPrizeScreen()->continueRequested){
        queue=-1;
        return;
    }
    int choices=ResultChoices();
    if(g_PadPressed&PAD_UP)resultChoice=(resultChoice+choices-1)%choices;
    if(g_PadPressed&PAD_DOWN)resultChoice=(resultChoice+1)%choices;
    if(queue>=0 && queue<choices)resultChoice=queue;
    if((g_PadPressed&PAD_CONFIRM)||(queue>=0 && queueClick)){
        ResultAction action=ResultActionAt(resultChoice);
        if(action==RESULT_REPLAY){
            WatchResultReplay();
            return;
        }
        if(action==RESULT_SETUP)PortMenuConsoleReturnToGarage();
        if(g_SceneId==GAME_SCENE_PRIZE){
            ContinuePrizeScreen(action==RESULT_MAIN?PRIZE_MAIN_MENU:action==RESULT_SETUP?PRIZE_CHANGE_CAR:PRIZE_NEXT_COURSE);
            queue=-1;
            return;
        }
        if(ChoosingResult()){
            RecordEntry *entry=SceneRuntimeRecordEntry();
            entry->exit=action==RESULT_SETUP?RECORD_EXIT_SETUP:action==RESULT_MAIN?RECORD_EXIT_MAIN_MENU:RECORD_EXIT_RACE_AGAIN;
        }
    }
}
SyncName();
if(EditingRecord()){
    int confirm=nameSubmit||(g_PadPressed&PAD_CONFIRM)||(queue>=0&&queueClick);
    int cancel=(g_PadPressed&PAD_CANCEL)!=0;
    g_PadPressed&=~(PAD_LEFT|PAD_RIGHT|PAD_CONFIRM|PAD_CANCEL);
    g_PadPressedRepeat&=~(PAD_LEFT|PAD_RIGHT|PAD_CONFIRM|PAD_CANCEL);
    if(confirm||cancel){
        RecordEntry *e=SceneRuntimeRecordEntry();u8 *codes=e->step==RECORD_ENTRY_STATE_EDIT_LAP_NAME?g_RankingNameCodes:g_TimeRecordNameCodes;
        if(confirm&&nameDraft[0])EncodeRecordDriverName(codes,nameDraft);
        e->nameCursor=RECORD_NAME_LENGTH;nameSubmit=0;
    }
    queue=-1;queueClick=0;return;
}
if(g_SceneId==GAME_SCENE_MEMORY_CARD){
    MemoryCardSession *m=SceneRuntimeMemoryCard();
    if(SaveGridReady(m))UpdateSaveGrid(m);
    else{
        if(m->menuState==MC_MENU_STATE_UNFORMATTED && m->menuPage==0){
            if(g_PadPressed&PAD_LEFT)m->menuRow=MemoryCardMenuRowCount(m)-1;
            if(g_PadPressed&PAD_RIGHT)m->menuRow=0;
            g_PadPressedRepeat&=(u16)~PAD_DPAD;
        }
        if(cardConfirm)g_PadPressed|=PAD_CONFIRM;
        cardConfirm=0;
    }
    return;
}
    if(queue>=0){if(g_SceneId==GAME_SCENE_LOST_RACE)SceneRuntimeLostRace()->choice=queue;if(queueClick)g_PadPressed|=PAD_CONFIRM;queue=-1;}
    if(g_SceneId==GAME_SCENE_LOST_RACE&&(g_PadPressed&PAD_CONFIRM))g_PadPressed|=PAD_START;
}

static const char *Prompt(int phase){switch(phase){
case MC_PROMPT_NONE:return "Choose an action.";case MC_PROMPT_SELECT_SAVE:return "Select a slot to save.";case MC_PROMPT_SELECT_LOAD:return "Select a save to load.";case MC_PROMPT_NO_CARD:return "Save storage is unavailable.";case MC_PROMPT_CARD_FULL:return "Save storage is full.";case MC_PROMPT_NO_DATA:case MC_PROMPT_NO_FILE:return "No save data in this slot.";case MC_PROMPT_NEW_CARD:return "New save storage detected.";case MC_PROMPT_FORMAT_ASK:case MC_PROMPT_FORMAT_ASK+1:return "Format save storage? Existing contents will be lost.";case MC_PROMPT_ACCESSING:return "Accessing save data...";case MC_PROMPT_CARD_ERROR:return "Save operation failed. Please retry.";case MC_PROMPT_LOAD_OK:return "Game loaded.";case MC_PROMPT_SAVE_OK:return "Game saved.";case MC_PROMPT_FORMAT_OK:return "Save storage prepared.";default:return "Overwrite this save?";}}
static void PaintSaveGrid(ConsoleCanvas *c,const MemoryCardSession *m){
    int picking=m->menuPage==0 && !slotDialog;
    int overwrite=ConfirmingCard(m);
    char text[96];
    ConsoleFrame(c,"LOAD / SAVE","Arcade","");
    ConsoleText(c,1226-ConsoleTextWidth("LOCAL SAVE DATA",18,0),47,18,180,"LOCAL SAVE DATA",0xc2cbd5,0);
    ConsoleStudioWireframe(c);
    ConsoleText(c,54,210,38,900,"SELECT A SLOT",0xe6ebf0,CONSOLE_TEXT_BOLD_ITALIC);
    for(int i=0;i<MEMORY_CARD_SAVE_SLOT_COUNT;i++){
        ConsoleRect r=SlotCard(i);
        int focused=picking && i==m->slot;
        ConsoleRectFill(c,r,0x152234,217);
        int edge=focused?2:1;
        unsigned ink=focused?0xe6c87e:0xffffff;
        int alpha=focused?255:64;
        ConsoleRectFill(c,(ConsoleRect){r.x,r.y,r.w,edge},ink,alpha);
        ConsoleRectFill(c,(ConsoleRect){r.x,r.y+r.h-edge,r.w,edge},ink,alpha);
        ConsoleRectFill(c,(ConsoleRect){r.x,r.y+edge,edge,r.h-2*edge},ink,alpha);
        ConsoleRectFill(c,(ConsoleRect){r.x+r.w-edge,r.y+edge,edge,r.h-2*edge},ink,alpha);

        const GameSaveHeaderRow *h=&m->slots.headers[i];
        int used=m->slots.usedMask&(1<<i),error=m->slots.usedMask&(0x10000<<i);
        char name[SAVE_TEAM_NAME_CAPACITY+1]={0};
        SlotName(m,i,name);
        const SaveSlotSummary *summary=used?MemoryCardSlotSummary(i):NULL;
        float top=r.y+(summary?35:61);
        snprintf(text,sizeof(text),"SLOT %02d",i+1);
        ConsoleText(c,r.x+24,top,17,r.w-48,text,0xb7c4d1,CONSOLE_TEXT_EYEBROW);
        ConsoleText(c,r.x+24,top+36,29,r.w-48,error?"FILE ERROR":used?(name[0]?name:"SAVED GAME"):"EMPTY",0xf0f2f5,CONSOLE_TEXT_BOLD_ITALIC);
        if(summary){
            snprintf(text,sizeof(text),"Grand Prix  /  Class %d",summary->classNumber);
            ConsoleText(c,r.x+24,top+83,21,r.w-48,text,0xcbd4df,0);
            char credits[32];
            ConsoleFormatCredits(credits,summary->credits);
            snprintf(text,sizeof(text),"%d %s  /  %s",summary->cars,summary->cars==1?"car":"cars",credits);
            ConsoleText(c,r.x+24,top+111,21,r.w-48,text,0xb8c6d3,0);
        }
        if(used){
            char elapsed[SAVE_ELAPSED_TIME_CAPACITY];
            snprintf(text,sizeof(text),"Play time   %s",FormatSaveElapsedTime(elapsed,h->fields.saveCounter));
        }else snprintf(text,sizeof(text),"%s",error?"Unreadable save":"No save data");
        ConsoleText(c,r.x+24,top+(summary?139:83),21,r.w-48,text,0xb8c6d3,0);
    }
    ConsoleDialogButton(c,cardBack,"Back",0,0);
    ConsolePrimaryButton(c,slotDone,"Back",0);
    if(picking){
        return;
    }
    ConsoleDialogBackdrop(c,(ConsoleRect){400,246,480,222});
    char name[SAVE_TEAM_NAME_CAPACITY+1]={0};
    if(MemoryCardSaveSlotValid(m->slot))SlotName(m,m->slot,name);
    snprintf(text,sizeof(text),"SLOT %02d%s%s",m->slot+1,name[0]?"  /  ":"",name);
    ConsoleText(c,433,274,32,414,overwrite?"OVERWRITE SAVE?":text,0xe9edf2,1);
    if(slotDialog){
        if(!SlotCanSave(m)){
            ConsoleText(c,433,323,21,414,"There is no free space for a new save.",0xc2cdd7,0);
            ConsoleDialogButton(c,SlotActionButton(m,0),"Back",0,1);
            return;
        }
        int load=SlotHasLoad(m);
        const SaveSlotSummary *summary=MemoryCardSlotSummary(m->slot);
        if(summary){
            char credits[32];ConsoleFormatCredits(credits,summary->credits);
            snprintf(text,sizeof(text),"Grand Prix  /  Class %d  /  %d %s  /  %s",
                     summary->classNumber,summary->cars,summary->cars==1?"car":"cars",credits);
        }else snprintf(text,sizeof(text),"%s",m->slots.usedMask&(0x10000<<m->slot)?"Unreadable save":load?"Saved game":"Save current progress to this slot?");
        ConsoleText(c,433,323,21,414,text,0xc2cdd7,0);
        ConsoleDialogButton(c,SlotActionButton(m,0),"Cancel",0,!slotAction);
        if(load)ConsoleDialogButton(c,SlotActionButton(m,1),"Load",0,slotAction==1);
        ConsoleDialogButton(c,SlotActionButton(m,1+load),"Save",1,slotAction==1+load);
    }else{
        const char *message=Prompt(m->phase);
        if(overwrite && MemoryCardSaveSlotValid(m->slot)){
            const char *old=m->slots.usedMask&(0x10000<<m->slot)?"the unreadable save":name[0]?name:"the saved game";
            snprintf(text,sizeof(text),"Replace %s in Slot %d with current progress?",old,m->slot+1);
            message=text;
        }
        ConsoleText(c,433,323,23,414,message,0xd5dee7,0);
        if(overwrite){
            ConsoleDialogButton(c,SlotActionButton(m,0),"Cancel",0,!m->action.confirmChoice);
            ConsoleDialogButton(c,SlotActionButton(m,1),"Overwrite",1,m->action.confirmChoice==1);
        }
        if(m->phase==MC_PROMPT_CARD_FULL || m->phase==MC_PROMPT_NO_FILE)
            ConsoleDialogButton(c,SlotActionButton(m,0),"Back",0,1);
    }
}
int PortConsoleResultPlace(void){
    if(!ResultStudioScene(g_SceneId) || !(RaceHasRivals() || g_DuelEnabled))return 0;
    int place=finishPlace?finishPlace:g_PlayerCar.drive.racePosition;
    return IsValidRaceResultPlace(place)?place:0;
}
int PortConsoleAuxPaint(OverlaySurface *surface){
    if(!PortConsoleAuxActive())return 0;ConsoleCanvas c;if(!(ResultStudioScene(g_SceneId)?ConsoleBeginShowroom(&c,surface):ConsoleBegin(&c,surface)))return 0;char text[128];
    if(g_SceneId!=GAME_SCENE_MEMORY_CARD){
        const char *title=g_DuelEnabled?"DUEL RESULTS":g_SceneId==GAME_SCENE_LOST_RACE?"Race Lost":g_GrandPrixMode?"RACE RESULTS":g_SceneId==GAME_SCENE_RECORD_ENTRY&&g_RaceSession.kind!=RACE_SESSION_CUSTOM?"SESSION RESULTS":"RACE RESULTS";
        ConsoleFrame(&c,title,PortMenuModeName(),"");
        float studio[4];
        if(PortMenuConsolePreview(studio))ConsoleStudioWindow(&c,(ConsoleRect){studio[0],studio[1],studio[2],studio[3]});
        ConsoleStudioWireframe(&c);
        int selected=g_SceneId==GAME_SCENE_LOST_RACE?SceneRuntimeLostRace()->choice:0;
        int editing=EditingRecord();
        if(ChoosingResult() || g_SceneId==GAME_SCENE_PRIZE){
            for(int i=0;i<ResultChoices();i++){
                const char *label=ResultLabel(ResultActionAt(i));
                ConsoleResultButton(&c,ResultRow(i),label,i==0,resultChoice==i);
            }
        }else if(g_SceneId==GAME_SCENE_LOST_RACE){
            ConsoleResultButton(&c,ResultRow(0),"Try Again",1,selected==0);
            ConsoleResultButton(&c,ResultRow(1),"Return to Race Setup",0,selected==1);
            if(g_CourseProgress){
                ConsoleRect row={916,354,310,44};
                ConsoleRectFill(&c,row,0x16212d,225);
                ConsoleValueRow(&c,row,"Retries remaining",0,0);
                snprintf(text,sizeof(text),"%d",g_CourseProgress->retriesRemaining);
                float width=ConsoleTextWidth(text,21,0);
                ConsoleText(&c,row.x+row.w-16-width,row.y+11,21,width+1,text,0xe8edf3,0);
            }
        }else ConsolePrimaryButton(&c,ResultRow(0),editing?"Save Name":"Continue",selected==0);
        int soloResults=g_SceneId==GAME_SCENE_RECORD_ENTRY && !g_DuelEnabled &&
                        !RaceHasRivals();
        int prizeTop=412;
        if(finishPlace){
            int top=g_SceneId==GAME_SCENE_PRIZE || g_DuelEnabled?412:406;
            int stride=g_DuelEnabled?59:44;
            if(g_SceneId==GAME_SCENE_PRIZE){
                int rows=finishRivals<2?finishRivals+1:3;
                int payments=1+(MenuPrizeScreen()->earnedBonus!=0)+(g_RaceProgress!=NULL);
                stride=(632-top-payments*31)/rows;
                if(stride>59)stride=59;
                prizeTop=top+rows*stride;
            }
            PaintFinishOrder(&c,top,stride);
        }
        char time[64];
        if(g_RaceTotalTime>0){
            FormatMenuTime(time,g_RaceTotalTime);
            ConsoleText(&c,54,soloResults?224:326,62,580,time,0xe8edf2,CONSOLE_TEXT_BOLD);
        }
        const char *course=CourseSlot(g_CourseIndex)<4?g_CourseNames[CourseSlot(g_CourseIndex)]:ExtraCourseName(CourseSlot(g_CourseIndex));
        snprintf(text,sizeof(text),"%s    CLASS %d",course,g_GrandPrixClass+1);
        ConsoleText(&c,1226-ConsoleTextWidth(text,18,0),48,18,600,text,0xc3cedb,0);
        if(g_SceneId==GAME_SCENE_PRIZE){
            const PrizeScreen *prize=MenuPrizeScreen();
            PaintPrizeRow(&c,prizeTop,"Prize",prize->earnedPrize);
            if(prize->earnedBonus)
                PaintPrizeRow(&c,prizeTop+31,"Promotion bonus",prize->earnedBonus);
            if(g_RaceProgress){
                s32 balance=CreditPrizeMoney(g_RaceProgress->money,prize->prize);
                balance=CreditPrizeMoney(balance,prize->bonus);
                PaintPrizeRow(&c,prizeTop+(prize->earnedBonus?62:31),"Balance after race",balance);
            }
        }
        if(g_SceneId==GAME_SCENE_RECORD_ENTRY){
            RecordEntry *entry=SceneRuntimeRecordEntry();
            int lap=entry->step<=RECORD_ENTRY_STATE_WAIT_AFTER_LAP_NAME;
            int series=g_GrandPrixSeries,course=SeriesCourseIndex();
            if(!g_DuelEnabled){
                if((entry->timeRow==0 || entry->rankingRow==0) && g_RaceTotalTime>0){
                    float tagX=soloResults?54:334;
                    ConsoleRectFill(&c,(ConsoleRect){tagX,soloResults?184:210,196,28},0xb52a2d,255);
                    ConsoleText(&c,tagX+10,soloResults?189:215,18,176,entry->timeRow==0?"NEW COURSE RECORD":"NEW LAP RECORD",0xffffff,1);
                }
                FastestLap best=FindFastestLap(g_PlayerCar.lapTimes.table.milliseconds,RaceConfiguredLapCount(g_CourseIndex));
                if(best.time>0){
                    FormatMenuTime(time,best.time);
                    ConsoleRect row={54,soloResults?300:finishPlace?540:389,580,soloResults?54:40};
                    ConsoleRectFill(&c,row,0x141e2a,220);
                    ConsoleValueRow(&c,row,"Best lap",0,0);
                    float width=ConsoleTextWidth(time,21,0);
                    ConsoleText(&c,616-width,row.y+(row.h-21)/2,21,width+1,time,0xe5ebf0,0);
                }
            }
            if(!editing && !finishPlace && (unsigned)series<RECORD_SERIES_COUNT && CourseSlot(g_CourseIndex)<COURSE_SLOT_COUNT){
                ConsoleText(&c,54,445,19,400,lap?"Best laps":"Course times",0xc3cedb,1);
                for(int i=0;i<RECORD_TABLE_LENGTH;i++){
                    RaceRecord *record=lap?&g_RankingRecords[series][course][i]:&g_TimeRecords[series][course][i];
                    FormatMenuTime(time,record->raceTime);
                    snprintf(text,sizeof(text),"%02d    %.*s",i+1,RECORD_NAME_LENGTH,record->driverName);
                    ConsoleRect row={54,466+i*32.0f,580,32};
                    int current=i==(lap?entry->rankingRow:entry->timeRow);
                    ConsoleRectFill(&c,row,current?0x203044:0x16212d,225);
                    if(current)ConsoleRectFill(&c,(ConsoleRect){row.x,row.y,3,row.h},0xd14241,255);
                    ConsoleText(&c,row.x+16,row.y+6,20,335,text,0xdbe2eb,current);
                    float width=ConsoleTextWidth(time,20,0);
                    ConsoleText(&c,row.x+row.w-16-width,row.y+6,20,width+1,time,0xe6edf3,0);
                }
            }
            if(editing){
                SyncName();
                if(soloResults || finishPlace){
                    int top=soloResults?354:580;
                    int height=soloResults?72:52;
                    ConsoleRectFill(&c,(ConsoleRect){54,top,580,height},0x141e2a,220);
                    ConsoleText(&c,72,top+(height-21)/2,21,260,"Driver name",0xd5dce3,0);
                    ConsoleInput(&c,(ConsoleRect){416,top+(height-46)/2,200,46},NULL,nameDraft,"YOUR NAME",1,nameReplace?2:1);
                }else{
                    float labelY=495;
                    ConsoleText(&c,54,labelY,20,350,"Driver name",0xc3cedb,1);
                    ConsoleInput(&c,(ConsoleRect){54,labelY+28,350,52},NULL,nameDraft,"YOUR NAME",1,nameReplace?2:1);
                }
            }
        }
        return 1;
    }
    MemoryCardSession *m=SceneRuntimeMemoryCard();
    if(SaveGridReady(m)){PaintSaveGrid(&c,m);return 1;}
    int unformatted=m->menuState==MC_MENU_STATE_UNFORMATTED;
    int confirmation=ConfirmingCard(m);
    ConsoleFrame(&c,"LOAD / SAVE","Arcade","");
    ConsoleText(&c,1226-ConsoleTextWidth("LOCAL SAVE DATA",18,0),47,18,180,"LOCAL SAVE DATA",0xc2cbd5,0);
    const char *status=unformatted&&m->menuPage==0?"New save storage detected.":
        m->menuState==MC_MENU_STATE_BUSY||m->menuState==MC_MENU_STATE_WORKING?"Checking local saves...":Prompt(m->phase);
    ConsoleText(&c,54,190,28,1170,status,0xd9e1ea,1);
    if(confirmation){
        for(int i=0;i<2;i++)ConsoleDialogButton(&c,SlotActionButton(m,i),i?"Format":"Cancel",i,m->action.confirmChoice==i);
    }else{
        if(unformatted && !m->action.busy && (m->menuPage==0 || m->phase==MC_PROMPT_NEW_CARD))
            ConsoleDialogButton(&c,SlotActionButton(m,0),"Prepare storage",0,m->menuPage!=0||m->menuRow==0);
        ConsoleDialogButton(&c,cardBack,"Back",0,unformatted&&m->menuPage==0&&m->menuRow!=0);
    }
    return 1;
}
