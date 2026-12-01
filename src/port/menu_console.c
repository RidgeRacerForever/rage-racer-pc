#include "menu_console.h"
#include "console_controls.h"
#include "console_settings.h"
#include "main_menu_ui.h"
#include "graphics_overlay.h"
#include "game/audio_internal.h"
#include "game/round_screen_internal.h"
#include "game/random.h"
#include "game/screens.h"
#include "game/team_logo.h"
#include "game/asset.h"
#include "game/audio.h"
#include "game/cd.h"
#include <psyz/cd.h>
#include "game/car.h"
#include "game/menu.h"
#include "game/render_internal.h"
#include "rage/menu_animation.h"
#include "game/menu_internal.h"
#include "game/menu_scripts_internal.h"
#include "game/race.h"
#include "game/race_internal.h"
#include "game/save_internal.h"
#include "game/scene.h"
#include "game/state.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

enum { ACT_GAME=0,ACT_SHOP_OFFER,ACT_SHOP_PAGE,ACT_RANK,ACT_END,ACT_CLASS,ACT_GEAR,ACT_RULES,
       ACT_SAVE,ACT_CANCEL,ACT_PAINT,ACT_NAME,ACT_LOGO,ACT_TIRES,ACT_SAMPLES,ACT_LAPS,ACT_RIVALS,ACT_REVERSE,ACT_SAMPLE_CHARACTER,ACT_SAMPLE_BACKGROUND,ACT_APPLY_SAMPLE,ACT_RECORD_RACE,ACT_RECORD_LAP,ACT_TAB,ACT_BACK,ACT_COURSE_PAGE,ACT_COURSE,ACT_CAR,ACT_MUSIC,ACT_OPTIONS };
typedef struct Row {char label[64],value[96];int action,argument,primary;ConsoleRect rect;} Row;
static Row rows[48];static int count,focus[MENU_SCREEN_COUNT],queued=-1,queuedScreen=-1,pendingClick,pendingDirection=1,pendingBack,lastScreen=-1;
static int endPrompt,endChoice,transaction,transactionCar;
static CarEntry savedCar,savedTimeCar;static TeamLogoCanvas savedLogo;static u16 savedClut[16];static u8 savedName[16],savedNameLength;
static int editorSnapshotScreen=-1;static CarEntry editorCar,editorTimeCar;static TeamLogoCanvas editorLogo;static u16 editorClut[16];static u8 editorName[16],editorNameLength;
int PortMenuConsoleRaceContext(void){return g_SceneId==GAME_SCENE_RACE&&g_RacePhase<RACE_PHASE_FINISHED;}
void PortMenuConsoleRaceAction(int action){
    if(g_SceneId!=GAME_SCENE_RACE)return;
    switch(action){
    case PAUSE_ACTION_RESTART: ExitRaceScene(GAME_SCENE_ENTER_RACE); break;
    case PAUSE_ACTION_SETUP:
        PortMenuConsoleReturnToGarage();
        ExitRaceScene(GAME_SCENE_INIT_MENU);
        break;
    case PAUSE_ACTION_MAIN: ExitRaceScene(GAME_SCENE_ENTER_FRONTEND); break;
    }
}
static int shopPage,shopRequest=-1,shopPreviewOpen,shopLeaving,shopExitTab=-1;
static int randomPending;
static int customSwatch;
static uint64_t receiptUntilMs;
static char purchaseReceipt[80];
static void FormatDisplayName(char *out,size_t size,const char *name,int titleCase){
    snprintf(out,size,"%s",name);
    if(titleCase)
        for(size_t i=1;out[i];i++)
            if(out[i-1]!=' ')out[i]=(char)tolower((unsigned char)out[i]);
}
void PortMenuConsoleReadRecords(OverlayCourseRecords *out) {
    for (int course = 0; course < OVERLAY_RECORD_COURSES; course++) {
        FormatDisplayName(out->courses[course],sizeof(out->courses[course]),g_CourseNames[course],1);
        for(int series=0;series<RECORD_SERIES_COUNT;series++){
            for(int lap=0;lap<2;lap++){
                const RaceRecord *records=lap?g_RankingRecords[series][course]:g_TimeRecords[series][course];
                for(int i=0;i<OVERLAY_RECORD_ROWS;i++){
                    OverlayRecordRow *row=&out->rows[series][lap][course][i];
                    snprintf(row->driver,sizeof(row->driver),"%.8s",records[i].driverName);
                    FormatMenuTime(row->time,records[i].raceTime);
                }
            }
        }
    }
}
int PortMenuConsoleTrophies(int place[11],int clears[11]){
    int count=0;
    for(int series=0;series<=(g_ExtraGrandPrixUnlocked!=0);series++){
        for(int grade=0;grade<GRAND_PRIX_CONTENT_CLASS_COUNT;grade++){
            const GrandPrixClassDefinition *def=GrandPrixContentClass(grade);
            int record=def->record[series];
            if(grade==GRAND_PRIX_CONTENT_CLASS_COUNT-1){
                if(!series)continue;
                record=def->record[0]; /* Extra finale shares the standard record. */
            }
            place[count]=g_ClassRecords[record].place;
            clears[count++]=g_ClassRecords[record].clears;
        }
    }
    return count;
}
void PortMenuConsoleRandomRace(void){randomPending=1;MainMenuState state=PortMainMenuState();MainMenuRect r=MainMenuRow(1280,720,TITLE_MENU_CUSTOM,state.extraUnlocked);PortMainMenuPointer(1280,720,r.x+r.w/2,r.y+r.h/2,1);}
static int rulesLaps,rulesRivals,rulesReverse,rankingLap;static TeamLogoCanvas sampleLogo;static u16 sampleClut[16],sampleSwatches[15];
static int sampleCharacter,sampleBackground;
static char notice[160];static int textSaveRequested,modalConfirm,modalScreen,modalBusy;
static int previewReady;
static int setupTab,requestedCar=-1,dragging,tabRequest=-1;
void PortMenuConsoleSetPreviewReady(int ready){previewReady=ready;}
/* A track selection is a draft until the driver confirms it. */
static int tireDragScreen=-1;
static int musicOpen, musicTrack, musicShuffle, musicFocus, musicClick;
static int previewCdTrack,previewUnavailable,musicGridFocus;

static void StopMusicPreview(void){
    if(!previewCdTrack)return;
    PauseCdAudio();
    RefreshSequenceVolumeScale();
    previewCdTrack=0;
}
static void PreviewMusicTrack(int choice){
    int track=BgmCdTrack(choice-1);
    previewUnavailable=Psyz_CdGetTrackSector(track)<0;
    if(previewUnavailable){StopMusicPreview();return;}
    if(previewCdTrack==track)return;
    SetSequenceVolume(0);
    RequestCdTrack(track);
    StartCdAudio();
    previewCdTrack=track;
}
enum { MUSIC_PLAYBACK = BGM_PLAYABLE_TRACK_COUNT + 1, MUSIC_APPLY, MUSIC_BACK };
static ConsoleRect MusicControl(int id){
    if(id==MUSIC_BACK)return (ConsoleRect){54,647,84,43};
    if(id==MUSIC_APPLY)return (ConsoleRect){1042,647,184,43};
    if(id==MUSIC_PLAYBACK)return (ConsoleRect){54,447,392,48};
    return (ConsoleRect){54+((id-1)%5)*99,306+((id-1)/5)*44,95,39};
}
enum { NAME_FIELD, NAME_CANCEL, NAME_APPLY };
static const ConsoleRect nameField={433,335,414,43};
enum { EMBLEM_PRESETS=3, EMBLEM_CANCEL=3, EMBLEM_APPLY=4 };
static const char *const emblemLabels[]={"01 / RR","02 / AGE","03 / R"};
static int emblemDialog,emblemChoice,emblemFocus,emblemClick=-1;
static int nameDialog,nameFocus,nameSelection,nameClick=-1;
static unsigned revision;static int actionFocus,paintChannel,emblemTool,keyboardClick,pendingClass;
static const char *const screenNames[MENU_SCREEN_COUNT]={"Preparing menu","Course Select","RECORDS","Car Select","Car Select","Customize","Customize","Emblem Editor","Emblem Samples","Team Name","Body Colour","Car Shop","Engineer Shop","Race Settings"};
static int Screen(void){return MenuRuntimeCurrent()->activeScreen;}
int PortMenuConsoleActive(void){return g_SceneId==GAME_SCENE_MENU;}
static int Busy(void);
static unsigned Hash(unsigned h,const void *data,size_t size){const unsigned char *p=data;while(size--)h=(h^*p++)*16777619u;return h;}
static int CustomizeChanged(void){
    if(!transaction || !g_CarTable)return 0;
    return memcmp(&g_CarTable[transactionCar],&savedCar,sizeof(savedCar)) ||
           memcmp(&g_TimeAttackCars[transactionCar],&savedTimeCar,sizeof(savedTimeCar)) ||
           g_TeamNameLength!=savedNameLength ||
           memcmp(g_TeamNameChars,savedName,sizeof(savedName)) ||
           memcmp(&g_TeamLogoCanvas,&savedLogo,sizeof(savedLogo)) ||
           memcmp(g_TeamLogoClut,savedClut,sizeof(savedClut));
}
unsigned PortMenuConsoleRevision(void){
    unsigned h=2166136261u^revision;
    int state[]={receiptUntilMs>0,shopPage,shopRequest,musicOpen,musicTrack,musicShuffle,musicFocus,previewUnavailable,setupTab,requestedCar,g_CarSwapToIndex,g_CarSwapFromIndex,g_BgmSelection,previewReady,Screen(),Busy(),g_GrandPrixClass,g_CourseIndex,g_PlayerCarIndex,g_PlayerMoney,emblemDialog,emblemChoice,emblemFocus,nameDialog,nameFocus,nameSelection,endPrompt,endChoice,paintChannel,emblemTool,GameMenuCursor,actionFocus,rankingLap,rulesLaps,rulesRivals,rulesReverse};
    if(Screen()==MENU_SCREEN_CUSTOMIZE)h^=(unsigned)CustomizeChanged();
    h=Hash(h,state,sizeof(state));h=Hash(h,focus,sizeof(focus));h=Hash(h,notice,sizeof(notice));
    if(g_CarTable)h=Hash(h,g_CarTable,GAME_CAR_COUNT*sizeof(*g_CarTable));h=Hash(h,MenuCarBrowse(),sizeof(CarBrowse));h=Hash(h,MenuCarSpecGraph()->bars,sizeof(MenuCarSpecGraph()->bars));
    h=Hash(h,g_TeamNameChars,16);h=Hash(h,&g_TeamNameLength,sizeof(g_TeamNameLength));
    if(Screen()==MENU_SCREEN_TEAM_LOGO||Screen()==MENU_SCREEN_LOGO_SAMPLE){h=Hash(h,&g_TeamLogoCanvas,sizeof(g_TeamLogoCanvas));h=Hash(h,g_TeamLogoClut,32);h=Hash(h,&MenuTeamLogo()->cursorX,2*sizeof(s32));h=Hash(h,&MenuTeamLogo()->penColor,sizeof(s32));}
    if(Busy()<0){h=Hash(h,&MenuCarShop()->modalCursor,sizeof(s32));h=Hash(h,&MenuEngineerShop()->modalCursor,sizeof(s32));h=Hash(h,&MenuCourseSelect()->modalCursor,sizeof(s32));}return h;
}
static void Add(const char *label,const char *value,int action,int argument){if(count>=48)return;Row *r=&rows[count];snprintf(r->label,sizeof(r->label),"%s",label);snprintf(r->value,sizeof(r->value),"%s",value?value:"");r->action=action;r->argument=argument;r->primary=0;r->rect=(ConsoleRect){62,126+count*53.0f,290,43};count++;}
static int MaxClass(void);
static int coursePage,coursePageCourse=-1;
static int CanChangeTransmission(void){
    return g_CarTable && (unsigned)g_PlayerCarIndex<GAME_CAR_COUNT &&
           g_CarModelAsset && g_CarModelAsset->transmissionAvailable;
}
static void MusicTitle(char *out,size_t size,int track){
    const char *name=g_BgmTrackNames[track];
    size_t length=strlen(name);
    if(length>=2 && name[0]=='"' && name[length-1]=='"'){name++;length-=2;}
    snprintf(out,size,"%.*s",(int)length,name);
}
static int CanChangeDirection(void){
    if(g_RaceSession.kind!=RACE_SESSION_TIME_ATTACK)return 1;
    int step=CourseSeries(g_CourseIndex)?-COURSE_SLOT_COUNT:COURSE_SLOT_COUNT;
    return SelectableCourseStep(g_CourseIndex,step)==g_CourseIndex+step;
}
static int FixedSetting(int action){
    return (action==ACT_CLASS && MaxClass()==0) ||
           (action==ACT_PAINT && (!g_CarTable || (unsigned)g_PlayerCarIndex>=CUSTOM_PAINT_CAR_COUNT)) ||
           (action==ACT_REVERSE && !CanChangeDirection()) ||
           (action==ACT_GEAR && !CanChangeTransmission());
}
static int SetupValueRow(int action){
    return setupTab && Screen()==MENU_SCREEN_CAR_SELECT &&
           (action==ACT_GEAR || action==ACT_REVERSE || action==ACT_RIVALS || action==ACT_LAPS);
}
static const char *const gearbox[]={"AT","MT"};
static int RowChoices(const Row *r,const char *const **names,int *value){
    static const char *const toggle[]={"Off","On"};
    static const char *const classes[]={"1","2","3"},*const records[]={"Race","Lap"};
    if(r->action==ACT_RECORD_RACE){*names=records;*value=rankingLap;return 2;}
    if(r->action==ACT_CLASS){int count=MaxClass()+1;*names=classes;*value=g_GrandPrixClass;return count<=3?count:0;}
    if(r->action==ACT_GEAR){*names=gearbox;*value=g_CarTable?g_CarTable[g_PlayerCarIndex].transmission!=0:0;return CanChangeTransmission()?2:1;}
    if(r->action==ACT_REVERSE){
        static const char *const directions[]={"Forward","Reverse"};
        *names=directions;*value=rulesReverse;return CanChangeDirection()?2:1;
    }
    if(r->action==ACT_RIVALS){*names=toggle;*value=rulesRivals;return 2;}
    return 0;
}
static int MaxClass(void){return g_RaceSession.kind!=RACE_SESSION_STANDARD?GRAND_PRIX_FINAL_CLASS_INDEX:g_RaceProgress?AddClampedMenuValue(g_RaceProgress->maxClassReached,0,0,GRAND_PRIX_FINAL_CLASS_INDEX):0;}
const char *PortMenuModeName(void){
    if(g_DuelEnabled)return "Duel";
    if(g_RaceSession.kind==RACE_SESSION_CUSTOM)return "Custom Race";
    if(g_GrandPrixMode)return g_SeriesSelection?"Extra Grand Prix":"Grand Prix";
    return "Time Attack";
}
static int Busy(void){int s=Screen();return s==MENU_SCREEN_CAR_SELECT?MenuRuntimeScreenState(s):GameMenuBusy;}
static void Enter(int screen){MenuActivateScreen(screen);GameMenuBusy=0;g_UiScriptProgress=0;g_UiScriptProgress2=0;g_MenuViewOffset=0;g_MenuViewOffsetTarget=0;g_MenuOverlayPattern=-1;}
static void Snapshot(void){if(!g_CarTable||(unsigned)g_PlayerCarIndex>=GAME_CAR_COUNT)return;transaction=1;transactionCar=g_PlayerCarIndex;savedCar=g_CarTable[transactionCar];customSwatch=savedCar.paintColor1;focus[MENU_SCREEN_CUSTOMIZE]=-1;savedTimeCar=g_TimeAttackCars[transactionCar];savedLogo=g_TeamLogoCanvas;memcpy(savedClut,g_TeamLogoClut,sizeof(savedClut));memcpy(savedName,g_TeamNameChars,sizeof(savedName));savedNameLength=g_TeamNameLength;}
static void RestoreVisuals(void){UploadTeamLogoClut();LoadImage(&g_TeamLogoRect,&g_TeamLogoCanvas);UploadTeamNameTexture(g_TeamNameChars,g_TeamNameLength);if(g_CarTable&&(unsigned)g_PlayerCarIndex<CUSTOM_PAINT_CAR_COUNT){SetPrimaryBodyColor(g_CarTable[g_PlayerCarIndex].paintColor1);SetSecondaryBodyColor(g_CarTable[g_PlayerCarIndex].paintColor2);}}
static void FinishCustomize(int save){if(transaction&&!save&&g_CarTable){g_CarTable[transactionCar]=savedCar;g_TimeAttackCars[transactionCar]=savedTimeCar;g_TeamLogoCanvas=savedLogo;memcpy(g_TeamLogoClut,savedClut,sizeof(savedClut));memcpy(g_TeamNameChars,savedName,sizeof(savedName));g_TeamNameLength=savedNameLength;RestoreVisuals();}transaction=0;Enter(MENU_SCREEN_CAR_SELECT);MenuRuntimeSetScreenState(MENU_SCREEN_CAR_SELECT,0);}
static void EditorSnapshot(int screen){editorSnapshotScreen=screen;editorCar=g_CarTable[g_PlayerCarIndex];editorTimeCar=g_TimeAttackCars[g_PlayerCarIndex];editorLogo=g_TeamLogoCanvas;memcpy(editorClut,g_TeamLogoClut,sizeof(editorClut));memcpy(editorName,g_TeamNameChars,sizeof(editorName));editorNameLength=g_TeamNameLength;}
static void FinishEditor(int save){nameDialog=0;textSaveRequested=0;nameClick=-1;if(!save&&editorSnapshotScreen>=0){g_CarTable[g_PlayerCarIndex]=editorCar;g_TimeAttackCars[g_PlayerCarIndex]=editorTimeCar;g_TeamLogoCanvas=editorLogo;memcpy(g_TeamLogoClut,editorClut,sizeof(editorClut));memcpy(g_TeamNameChars,editorName,sizeof(editorName));g_TeamNameLength=editorNameLength;RestoreVisuals();}if(save&&editorSnapshotScreen==MENU_SCREEN_PAINT_COLOR&&g_RaceSession.kind!=RACE_SESSION_CUSTOM){g_TimeAttackCars[g_PlayerCarIndex].paintColor1=g_CarTable[g_PlayerCarIndex].paintColor1;g_TimeAttackCars[g_PlayerCarIndex].paintColor2=g_CarTable[g_PlayerCarIndex].paintColor2;}RestoreVisuals();editorSnapshotScreen=-1;Enter(MENU_SCREEN_CUSTOMIZE);}
static void AddAt(const char *label,const char *value,int action,int argument,ConsoleRect rect){int index=count;Add(label,value,action,argument);if(count>index)rows[index].rect=rect;}
static void AddBackFooter(int action){
    int cancel=action==ACT_CANCEL;
    AddAt(cancel?"Cancel":"Back",NULL,action,0,(ConsoleRect){54,647,cancel?100:84,43});
}
static void AddPrimaryFooter(const char *label,int action,int argument){
    int index=count;
    AddAt(label,NULL,action,argument,(ConsoleRect){1042,647,184,43});
    if(count>index)rows[index].primary=1;
}
static int SelectionScreen(void){int s=Screen();return s==MENU_SCREEN_COURSE_SELECT||s==MENU_SCREEN_CAR_SELECT||s==MENU_SCREEN_ENTER_CAR_SELECT;}
static int CurrentSection(void){return Screen()==MENU_SCREEN_COURSE_SELECT?0:setupTab?2:1;}
static int CarList(int *ids,int capacity){int n=0;if(!g_CarTable)return 0;int total=g_RaceSession.kind==RACE_SESSION_CUSTOM?CustomRaceModelCount(g_RaceSession.classIndex):GAME_CAR_COUNT;for(int i=0;i<total&&n<capacity;i++)if(g_RaceSession.kind==RACE_SESSION_CUSTOM||g_CarTable[i].enabled==1)ids[n++]=i;return n;}
static int SelectedCar(void){return g_RaceSession.kind==RACE_SESSION_CUSTOM?g_RaceSession.model:g_PlayerCarIndex;}
static int GarageSelection(void){
    return requestedCar>=0?requestedCar:SelectedCar();
}
static int DisplayedGarageModel(void){
    return g_RaceSession.kind==RACE_SESSION_CUSTOM?MenuCarBrowse()->displayedModel:g_CarSwapFromIndex;
}
static int AdjacentGarageCar(int direction){
    int ids[CUSTOM_RACE_MODEL_COUNT],n=CarList(ids,CUSTOM_RACE_MODEL_COUNT);
    if(n<2)return -1;
    int selected=GarageSelection();
    for(int i=0;i<n;i++)if(ids[i]==selected)return ids[(i+direction+n)%n];
    return direction>0?ids[0]:ids[n-1];
}
static void SelectionTabs(void){static const char *const labels[]={"Course","Car","Setup"};for(int i=0;i<3;i++)AddAt(labels[i],NULL,ACT_TAB,i,(ConsoleRect){54+i*133.0f,116,105,47});}
static int ShopDrawer(int screen);
static int StepFocus(int current,int direction) {
    for(int visited=0;visited<count;++visited) {
        current=(current+direction+count)%count;
        int action=rows[current].action;
        /* Shoulder buttons switch sections, left/right browses, and Back
         * has a dedicated input. Vertical navigation visits unique actions. */
        if((ShopDrawer(Screen()) || Screen()==MENU_SCREEN_CUSTOMIZE) && (action==ACT_TAB || action==ACT_BACK))continue;
        if(FixedSetting(action))continue;
        if(!SelectionScreen() || (action!=ACT_TAB && action!=ACT_CAR &&
            action!=ACT_BACK) || current==0) break;
    }
    return current;
}
static void InitRules(void){rulesLaps=RaceConfiguredLapCount(g_CourseIndex);rulesRivals=!g_RaceSession.customNoRivals;rulesReverse=CourseSeries(g_CourseIndex)!=0;}
static int TirePosition(void){
    /* Saved compound indices run from drift to grip, opposite the UI axis. */
    int compound=g_CarTable?g_CarTable[g_PlayerCarIndex].tireCompound:2;
    return CAR_TIRE_COMPOUND_COUNT-1-AddClampedMenuValue(compound,0,0,CAR_TIRE_COMPOUND_COUNT-1);
}
static void ApplyRaceDirection(void){
    int slot=CourseSlot(g_CourseIndex);
    int seriesSize=slot>=EXTRA_COURSE_SLOT_BASE?EXTRA_COURSE_SLOT_COUNT:COURSE_SLOT_COUNT;
    g_CourseIndex=slot+(rulesReverse?seriesSize:0);
    if(g_RaceSession.kind==RACE_SESSION_CUSTOM)g_RaceSession.course=g_CourseIndex;
    MenuCourseSelect()->displayedCourse=g_CourseIndex;
}
static ConsoleRect SetupRow(int row){
    /* Seven Custom Race rows share the space above the persistent footer. */
    float h=g_RaceSession.kind==RACE_SESSION_CUSTOM && !g_DuelEnabled?48:54;
    return (ConsoleRect){54,248+h*row+(row>1?82-h:0),575,row==1?82:h};
}
static ConsoleRect SetupActionButton(ConsoleRect row,int direction){
    return (ConsoleRect){row.x+row.w-(direction<0?136:50),row.y+(row.h-38)*.5f,42,38};
}
static ConsoleTireStyle TireStyle(void){
    return Screen()==MENU_SCREEN_CUSTOMIZE?CONSOLE_TIRE_DRAWER:CONSOLE_TIRE_SETUP;
}
static void SetTirePosition(int pos){
    if(!g_CarTable||(unsigned)g_PlayerCarIndex>=GAME_CAR_COUNT)return;
    int compound=CAR_TIRE_COMPOUND_COUNT-1-AddClampedMenuValue(pos,0,0,CAR_TIRE_COMPOUND_COUNT-1);
    g_CarTable[g_PlayerCarIndex].tireCompound=(u8)compound;
    if(g_RaceSession.kind!=RACE_SESSION_CUSTOM)g_TimeAttackCars[g_PlayerCarIndex].tireCompound=(u8)compound;
}
static const ConsoleRect engineerCost={925,326,277,52};
static int ShopDrawer(int screen){
    return screen==MENU_SCREEN_CAR_SHOP || screen==MENU_SCREEN_ENGINEER_SHOP;
}
static int PreparationDialog(int screen,int busy){
    return busy<0 && (ShopDrawer(screen) || screen==MENU_SCREEN_COURSE_SELECT || screen==MENU_SCREEN_CAR_SELECT);
}
static ConsoleRect DialogClassCell(int index){
    return (ConsoleRect){432+70*index,346,65,42};
}
static void PaintSelectionCell(ConsoleCanvas *c,ConsoleRect r,const char *label,int chosen){
    ConsoleRectFill(c,r,0x485360,255);
    ConsoleRectFill(c,(ConsoleRect){r.x+1,r.y+1,r.w-2,r.h-2},chosen?0xd8dfe6:0x273342,255);
    float width=ConsoleTextWidth(label,16,0);
    ConsoleText(c,r.x+(r.w-width)/2,r.y+(r.h-18)/2,16,r.w,label,chosen?0x14202d:0xc6cfda,0);
}
static ConsoleRect DialogButton(int i){
    if(endPrompt || notice[0])return PauseConfirmButton(i);
    if(emblemDialog)return (ConsoleRect){433+i*212,410,202,43};
    if(nameDialog)return (ConsoleRect){433+i*212,406,202,43};
    if(ShopDrawer(Screen()))return (ConsoleRect){433+i*212,397,202,43};
    return (ConsoleRect){432+i*217,405,200,44};
}
static ConsoleRect EmblemControl(int i){
    if(i>=EMBLEM_CANCEL)return DialogButton(i-EMBLEM_CANCEL);
    return (ConsoleRect){433+139*i,353,136,34};
}
static void MakeEmblem(int design,TeamLogoCanvas *canvas){
    /* Block lettering fitted to the 64-pixel transparent team decal. */
    static const u8 letters[][7]={
        {30,17,17,30,20,18,17}, /* R */
        {14,17,17,31,17,17,17}, /* A */
        {14,17,16,23,17,17,14}, /* G */
        {31,16,16,30,16,16,31}  /* E */
    };
    static const u8 words[][3]={{0,0},{1,2,3},{0}};
    static const int lengths[]={2,3,1};
    int length=lengths[design],scale=design==1?3:5;
    int left=(64-(6*length-1)*scale)/2,top=(64-7*scale)/2;
    memset(canvas,0,sizeof(*canvas));
    for(int i=0;i<length;i++)for(int y=0;y<7*scale;y++)for(int x=0;x<5*scale;x++){
        if(letters[words[design][i]][y/scale] & (16>>(x/scale)))
            SetTeamLogoCanvasPixel(canvas,left+i*6*scale+x,top+y,1);
    }
}
static ShopPrice DisplayPrice(int screen);
static void BuildShopOffers(void){
    int ids[GAME_CAR_COUNT],available=0;
    for(int car=0;car<GAME_CAR_COUNT;car++){
        if(IsCarOnOffer(car) && LookupShopPrice(g_CarPriceTable,CAR_PRICE_COUNT,GetOwnedCarAssetIndex(car)).available)
            ids[available++]=car;
    }
    int pages=(available+3)/4;
    if(shopPage>=pages)shopPage=0;
    for(int i=shopPage*4;i<available && i<shopPage*4+4;i++){
        int car=ids[i];
        int cost=g_CarPriceTable[GetOwnedCarAssetIndex(car)];
        char price[32],name[64];
        ConsoleFormatCredits(price,cost);
        FormatDisplayName(name,sizeof(name),g_CarNames[car],1);
        AddAt(name,price,ACT_SHOP_OFFER,car,(ConsoleRect){925,257+(i%4)*52,277,52});
    }
    if(pages>1)AddAt("More cars",NULL,ACT_SHOP_PAGE,(shopPage+1)%pages,(ConsoleRect){925,467,277,38});
    float bottom=count?rows[count-1].rect.y+rows[count-1].rect.h:301;
    AddAt("Close",NULL,ACT_GAME,1,(ConsoleRect){925,bottom+23,277,42});
}
static const ConsoleRect courseClasses={54,225,283,40};
static ConsoleRect CourseClassCell(int index){return (ConsoleRect){54+48.0f*index,225,43,40};}
static ConsoleRect CourseChoiceRect(int row){
    return (ConsoleRect){54,285+74.0f*row,322,66};
}
static int CourseStep(int course,int direction){
    int next=SelectableCourseStep(course,direction);
    while(next>=0 && CourseSeries(next)!=CourseSeries(course))
        next=SelectableCourseStep(next,direction);
    return next;
}
static void SelectCourse(int course){
    g_CourseIndex=course;
    if(g_RaceSession.kind==RACE_SESSION_CUSTOM)g_RaceSession.course=course;
    MenuCourseSelect()->displayedCourse=course;
    MenuCourseSelect()->pendingCourse=-1;
    MenuCourseSelect()->cardPendingGrade=g_CourseProgress?g_CourseProgress->bestPlace[SeriesCourseIndexFor(course)]:0;
    g_MenuViewAngle=g_MenuViewAngleTarget=MENU_COURSE_VIEW_REBASE_SPAN;
    focus[MENU_SCREEN_COURSE_SELECT]=0;
}
static void BuildScreenRows(void){
    count=0;int s=Screen();char a[96];
    if(SelectionScreen()){
        int section=CurrentSection();AddPrimaryFooter(section==0?"Choose Car":"Start Race",section==0?ACT_TAB:ACT_GAME,section==0?1:0);
        AddBackFooter(ACT_BACK);SelectionTabs();
        if(section==0){
            snprintf(a,sizeof(a),"%d",g_GrandPrixClass+1);
            AddAt("Class",a,ACT_CLASS,0,courseClasses);
            int ids[CUSTOM_PHYSICAL_COURSE_COUNT],n=0,first=g_CourseIndex;
            for(int prev;(prev=CourseStep(first,-1))>=0;)first=prev;
            for(int id=first;id>=0&&n<CUSTOM_PHYSICAL_COURSE_COUNT;id=CourseStep(id,1))ids[n++]=id;
            int selected=0;for(int i=0;i<n;i++)if(ids[i]==g_CourseIndex)selected=i;
            if(coursePageCourse!=g_CourseIndex || coursePage*4>=n){coursePage=selected/4;coursePageCourse=g_CourseIndex;}
            int start=coursePage*4;
            for(int i=start;i<n&&i<start+4;i++){
                int slot=CourseSlot(ids[i]);
                const char *name=slot<4?g_CourseNames[slot]:ExtraCourseName(slot);
                AddAt(name,NULL,ACT_COURSE,ids[i],CourseChoiceRect(i-start));
            }
            if(n>4){
                int pages=(n+3)/4;
                snprintf(a,sizeof(a),"More courses   %d / %d",coursePage+1,pages);
                AddAt(a,NULL,ACT_COURSE_PAGE,(coursePage+1)%pages,(ConsoleRect){54,588,322,36});
            }
            AddAt("Records",NULL,ACT_RANK,0,(ConsoleRect){896,647,126,43});
        }else if(section==1){
            AddAt("Customize",NULL,ACT_GAME,1,(ConsoleRect){g_GrandPrixMode?860:1106,124,120,42});
            if(g_GrandPrixMode){
                AddAt("Car Shop",NULL,ACT_GAME,2,(ConsoleRect){994,124,112,42});
                AddAt("Engineer",NULL,ACT_GAME,3,(ConsoleRect){1114,124,112,42});
            }
            int ids[CUSTOM_RACE_MODEL_COUNT];
            int n=CarList(ids,CUSTOM_RACE_MODEL_COUNT),selected=0;
            for(int i=0;i<n;i++)if(ids[i]==GarageSelection())selected=i;
            int visible=n<GAME_CAR_COUNT?n:GAME_CAR_COUNT;
            int start=(int)fmaxf(0,fminf(selected-visible/2,n-visible));
            if(visible){
                float width=fminf(190,(1172-(visible-1)*5.0f)/visible);
                for(int i=start;i<start+visible;i++){
                    char name[64];
                    if(ids[i]<GAME_CAR_COUNT)snprintf(name,sizeof(name),"%s",g_CarNames[ids[i]]);
                    else snprintf(name,sizeof(name),"CPU Rival %02d",ids[i]-GAME_CAR_COUNT+1);
                    if(n==1)snprintf(name,sizeof(name),"%s  ·  1/1",g_CarNames[ids[i]]);
                    AddAt(name,NULL,ACT_CAR,ids[i],(ConsoleRect){54+(i-start)*(width+5),547,width,65});
                }
            }
            AddAt("Race Setup",NULL,ACT_TAB,2,(ConsoleRect){896,647,126,43});
        }else{
            int row=0;
            AddAt("Transmission",g_CarTable&&g_CarTable[g_PlayerCarIndex].transmission?"Manual":"Automatic",ACT_GEAR,0,SetupRow(row++));
            int tire=TirePosition();
            snprintf(a,sizeof(a),"%d / 5   ·   %s",tire+1,tire<2?"Grip":tire>2?"Drift":"Balanced");
            AddAt("Tire balance",a,ACT_TIRES,0,SetupRow(row++));
            int track=WrapRoundBgmSelection(g_BgmSelection,ClampBgmTrackCount(g_BgmTrackCount));
            MusicTitle(a,sizeof(a),track);
            AddAt("Music",g_BgmTrackCount<=0?"Unavailable":track?a:"Shuffle",ACT_MUSIC,0,SetupRow(row++));
            if(g_RaceSession.kind==RACE_SESSION_CUSTOM || g_RaceSession.kind==RACE_SESSION_TIME_ATTACK){
                snprintf(a,sizeof(a),"%d",rulesLaps);
                AddAt("Laps",a,ACT_LAPS,0,SetupRow(row++));
                AddAt("Direction",!CanChangeDirection()?"Forward · Reverse locked":rulesReverse?"Reverse":"Forward",ACT_REVERSE,0,SetupRow(row++));
                if(g_RaceSession.kind==RACE_SESSION_CUSTOM && !g_DuelEnabled)AddAt("CPU rivals",rulesRivals?"On":"Off",ACT_RIVALS,0,SetupRow(row++));
            }
            AddAt("Controls",NULL,ACT_OPTIONS,0,SetupRow(row));
            if(s==MENU_SCREEN_CAR_SELECT && focus[s]<0)focus[s]=StepFocus(0,1);

        }return;
    }
    switch(s){
    case MENU_SCREEN_CUSTOMIZE:case MENU_SCREEN_DESIGN_MODE:
        AddPrimaryFooter("Save Changes",ACT_SAVE,0);AddBackFooter(ACT_CANCEL);
        AddAt("Body Colour",NULL,ACT_PAINT,0,(ConsoleRect){925,256,277,64});
        if(g_CarTable){
            AddAt("Transmission",g_CarTable[g_PlayerCarIndex].transmission?"MT":"AT",ACT_GEAR,0,(ConsoleRect){925,330,277,58});
            snprintf(a,sizeof(a),"%d / 5",TirePosition()+1);
            AddAt("Tire balance",a,ACT_TIRES,0,(ConsoleRect){925,398,277,82});
        }
        AddAt("Team Name",NULL,ACT_NAME,0,(ConsoleRect){925,484,277,52});
        AddAt("Emblem",NULL,ACT_LOGO,0,(ConsoleRect){925,536,210,52});
        AddAt("Edit",NULL,ACT_LOGO,1,(ConsoleRect){1143,536,59,52});
        SelectionTabs();
        if(focus[s]<0)focus[s]=StepFocus(1,1);
        break;
    case MENU_SCREEN_PAINT_COLOR:AddPrimaryFooter("Save Colour",ACT_SAVE,0);AddBackFooter(ACT_CANCEL);break;
    case MENU_SCREEN_TEAM_NAME:AddPrimaryFooter("Save Name",ACT_SAVE,0);AddBackFooter(ACT_CANCEL);break;
    case MENU_SCREEN_TEAM_LOGO:AddPrimaryFooter("Save Emblem",ACT_SAVE,0);AddBackFooter(ACT_CANCEL);AddAt("Edit Emblem",NULL,ACT_GAME,1,(ConsoleRect){54,195,300,43});AddAt("Samples",NULL,ACT_SAMPLES,0,(ConsoleRect){54,248,300,43});break;
    case MENU_SCREEN_LOGO_SAMPLE:snprintf(a,sizeof(a),"%d",MenuLogoSample()->character+1);Add("Character",a,ACT_SAMPLE_CHARACTER,0);snprintf(a,sizeof(a),"%d",MenuLogoSample()->background+1);Add("Background",a,ACT_SAMPLE_BACKGROUND,0);Add("Apply Sample",NULL,ACT_APPLY_SAMPLE,0);Add("Cancel",NULL,ACT_CANCEL,0);break;
    case MENU_SCREEN_CAR_SHOP:BuildShopOffers();AddBackFooter(ACT_BACK);SelectionTabs();break;
    case MENU_SCREEN_ENGINEER_SHOP:{
        ShopPrice price=DisplayPrice(s);
        int affordable=price.available && g_PlayerMoney>=price.amount;
        if(affordable){
            AddAt("Upgrade",NULL,ACT_GAME,0,(ConsoleRect){1018,401,184,43});
            rows[count-1].primary=1;
        }
        AddAt("Close",NULL,ACT_GAME,1,(ConsoleRect){925,affordable?401:427,affordable?83:277,43});
        AddBackFooter(ACT_BACK);
        SelectionTabs();
        break;
    }
    case MENU_SCREEN_CUSTOM_RACE:snprintf(a,sizeof(a),"%d",rulesLaps);Add("Laps",a,ACT_LAPS,0);Add("Direction",rulesReverse?"Reverse":"Forward",ACT_REVERSE,0);if(!g_DuelEnabled)Add("CPU rivals",rulesRivals?"On":"Off",ACT_RIVALS,0);Add("Save Settings",NULL,ACT_SAVE,0);Add("Cancel",NULL,ACT_CANCEL,0);break;
    case MENU_SCREEN_RANKING:
        if(CourseSlot(g_CourseIndex)<COURSE_SLOT_COUNT)
            AddAt("Record type",rankingLap?"Lap":"Race",ACT_RECORD_RACE,0,(ConsoleRect){54,185,475,46});
        AddPrimaryFooter("Done",ACT_CANCEL,0);
        break;
    default:break;
    }
}

static void BuildRows(void){
    if(!endPrompt && !notice[0]){BuildScreenRows();return;}
    count=0;
    AddAt(notice[0]?"Back":"Cancel",NULL,ACT_CANCEL,0,DialogButton(0));
    if(endPrompt){
        AddAt(endPrompt==2?"Change Class":"Main Menu",NULL,ACT_END,1,DialogButton(1));
        rows[1].primary=1;
    }
}

static ConsoleSegments GearSegments(ConsoleRect row){
    return (ConsoleSegments){row,gearbox,2,CONSOLE_SEGMENTS_STACKED};
}
static ConsoleRect PaintChannelRect(void){return(ConsoleRect){440,500,750,42};}
enum { GARAGE_SWATCH_COUNT = 6 };
static const int garagePresetColors[GARAGE_SWATCH_COUNT]={3,2,11,8,12,16};
static int GarageSwatchIndex(int color){
    for(int i=0;i<GARAGE_SWATCH_COUNT-1;i++)if(color==garagePresetColors[i])return i;
    return GARAGE_SWATCH_COUNT-1;
}
static int GarageSwatchColor(int index,int current){
    /* Keep the latest palette colour available while browsing the presets. */
    if(index==GARAGE_SWATCH_COUNT-1){
        if((unsigned)current<MENU_PAINT_COLOR_COUNT && GarageSwatchIndex(current)==index)return current;
        if((unsigned)customSwatch<MENU_PAINT_COLOR_COUNT && GarageSwatchIndex(customSwatch)==index)return customSwatch;
    }
    return garagePresetColors[index];
}
static void ApplyGarageSwatch(int index){
    int current=g_CarTable[g_PlayerCarIndex].paintColor1;
    if(GarageSwatchIndex(current)==GARAGE_SWATCH_COUNT-1)customSwatch=current;
    int color=GarageSwatchColor(index,current);
    g_CarTable[g_PlayerCarIndex].paintColor1=(u8)color;
    if(g_RaceSession.kind!=RACE_SESSION_CUSTOM)g_TimeAttackCars[g_PlayerCarIndex].paintColor1=(u8)color;
    SetPrimaryBodyColor(color);
}
static ConsoleRect GarageSwatch(int index){return (ConsoleRect){925+index*37,286,29,29};}
static ConsoleRect PaintSwatch(int color){return(ConsoleRect){450+(color%9)*78,554+(color/9)*35,58,25};}
static ConsoleRect EmblemToolRect(void){return(ConsoleRect){440,500,750,43};}
static ConsoleRect EmblemInkRect(int color){int i=color-1;return(ConsoleRect){940+(i%4)*41,190+(i/4)*41,30,30};}
static unsigned LogoRgb(unsigned color){return ((color&31)*255/31<<16)|(((color>>5)&31)*255/31<<8)|((color>>10)&31)*255/31;}
static const ConsoleRect garageArrows[]={{360,365,43,46},{1187,365,43,46}};
void PortMenuConsolePointer(float x,float y,int click){if(!PortMenuConsoleActive())return;
    if(dragging && !click)return;
    /* SDL can deliver motion after a press in the same game tick. */
    if(!click && pendingClick && queued>=0 && queuedScreen==Screen())return;
    if(musicOpen){
        int tracks=ClampBgmTrackCount(g_BgmTrackCount);
        for(int id=1;id<=MUSIC_BACK;id++){
            if(id>tracks&&id<MUSIC_PLAYBACK)continue;
            if(!ConsoleContains(MusicControl(id),x,y))continue;
            musicFocus=id;
            if(id<=tracks)musicGridFocus=id;
            if(click && id==MUSIC_PLAYBACK){
                int choice=ConsoleChoiceHit(MusicControl(id),2,x,y);
                if(choice>=0)musicShuffle=choice;
            }else if(click)musicClick=id;
            break;
        }
        return;
    }
    if(click)PortMenuConsoleDragEnd();
    if(emblemDialog){
        for(int i=0;i<=EMBLEM_APPLY;i++)if(ConsoleContains(EmblemControl(i),x,y)){
            emblemFocus=i;if(click)emblemClick=i;break;
        }
        return;
    }
    if(nameDialog){
        int target=ConsoleContains(nameField,x,y)?NAME_FIELD:
            ConsoleContains(DialogButton(0),x,y)?NAME_CANCEL:
            ConsoleContains(DialogButton(1),x,y)?NAME_APPLY:-1;
        if(click && target>=0){nameFocus=target;if(target!=NAME_FIELD)nameClick=target;}
        return;
    }
    if(endPrompt || notice[0]){
        BuildRows();
        for(int i=0;i<count;i++)if(ConsoleContains(rows[i].rect,x,y)){
            queued=i;queuedScreen=Screen();pendingClick=click;break;
        }
        return;
    }
    if(click && Busy()==0 && !endPrompt && !notice[0] &&
       Screen()==MENU_SCREEN_CAR_SELECT && !setupTab){
        for(int i=0;i<2;i++) {
            int neighbour=AdjacentGarageCar(i?1:-1);
            if(neighbour>=0 && ConsoleContains(garageArrows[i],x,y)){
                focus[Screen()]=0;
                requestedCar=neighbour;
                return;
            }
        }
    }
    int screen=Screen();int busy=Busy();
    if(PreparationDialog(screen,busy)){
        if(screen==MENU_SCREEN_COURSE_SELECT){
            if(busy==COURSE_SELECT_CLASS_PROMPT){
                for(int i=0;i<=MaxClass();i++)
                    if(click && ConsoleContains(DialogClassCell(i),x,y)){
                        MenuCourseSelect()->modalCursor=i;return;
                    }
            }else if(busy!=COURSE_SELECT_SAVE_PROMPT)return;
        }
        int buttons=screen==MENU_SCREEN_CAR_SELECT?1:2;
        if(screen==MENU_SCREEN_CAR_SHOP)
            buttons=busy==CAR_SHOP_BUY_PROMPT?2:busy==CAR_SHOP_NO_FUNDS?1:0;
        else if(screen==MENU_SCREEN_ENGINEER_SHOP)
            buttons=busy==ENGINEER_SHOP_TUNE_UP_PROMPT?2:busy==ENGINEER_SHOP_NO_FUNDS?1:0;
        for(int i=0;i<buttons;i++)if(ConsoleContains(DialogButton(i),x,y)){
            if(screen==MENU_SCREEN_COURSE_SELECT && busy==COURSE_SELECT_CLASS_PROMPT){
                if(click){if(i==0)pendingBack=1;else{modalConfirm=1;modalScreen=screen;modalBusy=busy;}}
                return;
            }
            if(screen==MENU_SCREEN_COURSE_SELECT)MenuCourseSelect()->modalCursor=i;
            else if(screen==MENU_SCREEN_CAR_SHOP)MenuCarShop()->modalCursor=i;
            else if(screen==MENU_SCREEN_ENGINEER_SHOP)MenuEngineerShop()->modalCursor=i;
            if(click){modalConfirm=1;modalScreen=screen;modalBusy=busy;}revision++;return;
        }
        return;
    }
    if(click&&screen==MENU_SCREEN_TEAM_NAME&&ConsoleContains((ConsoleRect){440,206,748,240},x,y)){GameMenuCursor=(int)((y-206)/60)*11+(int)((x-440)/68);keyboardClick=1;actionFocus=0;return;}
    if(click && screen==MENU_SCREEN_CUSTOMIZE && busy==0 && !notice[0] &&
       !endPrompt && g_CarTable && (unsigned)g_PlayerCarIndex<CUSTOM_PAINT_CAR_COUNT){
        for(int i=0;i<GARAGE_SWATCH_COUNT;i++){
            if(!ConsoleContains(GarageSwatch(i),x,y))continue;
            ApplyGarageSwatch(i);
            BuildRows();
            for(int row=0;row<count;row++)if(rows[row].action==ACT_PAINT)focus[screen]=row;
            queued=-1;
            return;
        }
    }
    if(click&&screen==MENU_SCREEN_PAINT_COLOR){
        int channel=ConsoleChoiceHit(PaintChannelRect(),2,x,y);
        if(channel>=0){paintChannel=channel;actionFocus=0;return;}
        for(int color=0;color<MENU_PAINT_COLOR_COUNT;color++)if(g_CarTable&&ConsoleContains(PaintSwatch(color),x,y)){
            if(paintChannel){g_CarTable[g_PlayerCarIndex].paintColor2=(u8)color;SetSecondaryBodyColor(color);}else{g_CarTable[g_PlayerCarIndex].paintColor1=(u8)color;SetPrimaryBodyColor(color);}return;
        }
    }
    if(click&&screen==MENU_SCREEN_TEAM_LOGO){
        int tool=ConsoleChoiceHit(EmblemToolRect(),2,x,y);if(tool>=0){emblemTool=tool;actionFocus=0;return;}
        for(int color=1;color<16;color++)if(ConsoleContains(EmblemInkRect(color),x,y)){MenuTeamLogo()->penColor=color;emblemTool=0;actionFocus=0;return;}
        if(ConsoleContains((ConsoleRect){570,160,320,320},x,y)){
            TeamLogo *l=MenuTeamLogo();l->cursorX=(int)((x-570)/5);l->cursorY=(int)((y-160)/5);
            SetTeamLogoCanvasPixel(&g_TeamLogoCanvas,l->cursorX,l->cursorY,emblemTool?0:(u32)l->penColor);LoadImage(&g_TeamLogoRect,&g_TeamLogoCanvas);return;
        }
    }
    BuildRows();
    if(click && MaxClass()>0 && ConsoleContains(courseClasses,x,y)){
        for(int row=0;row<count;row++)if(rows[row].action==ACT_CLASS){
            for(int cls=0;cls<=MaxClass();cls++)if(ConsoleContains(CourseClassCell(cls),x,y)){
                queued=row;queuedScreen=Screen();pendingClick=cls!=g_GrandPrixClass;pendingDirection=cls-g_GrandPrixClass;
                break;
            }
            return;
        }
    }
    int costHit=screen==MENU_SCREEN_ENGINEER_SHOP && ConsoleContains(engineerCost,x,y);
    for(int i=0;i<count;i++)if((costHit && rows[i].primary && rows[i].action==ACT_GAME) ||
            (tireDragScreen==screen&&rows[i].action==ACT_TIRES)||ConsoleContains(rows[i].rect,x,y)){
        if(tireDragScreen==screen&&rows[i].action!=ACT_TIRES)continue;
        if(FixedSetting(rows[i].action))return;
        queued=i;queuedScreen=Screen();pendingClick=click;pendingDirection=1;if((click||tireDragScreen==screen)&&rows[i].action==ACT_TIRES){
            ConsoleRect rail=ConsoleTireRail(rows[i].rect,TireStyle());
            int pos=ConsoleSliderIndex(rail,x,CAR_TIRE_COMPOUND_COUNT);
            tireDragScreen=screen; SetTirePosition(pos); pendingClick=0;
        }else if(click && rows[i].action==ACT_LAPS){
            ConsoleRect row=rows[i].rect;
            pendingDirection=ConsoleContains(SetupActionButton(row,-1),x,y)?-1:ConsoleContains(SetupActionButton(row,1),x,y)?1:0;
            pendingClick=pendingDirection!=0;
        }else if(click && screen==MENU_SCREEN_CUSTOMIZE && rows[i].action==ACT_GEAR){
            int manual=g_CarTable[g_PlayerCarIndex].transmission!=0;
            pendingClick=ConsoleSegmentsHit(GearSegments(rows[i].rect),x,y)==!manual;
            pendingDirection=manual?-1:1;
        }else if(click && !SetupValueRow(rows[i].action) && rows[i].value[0] &&
                 rows[i].action!=ACT_MUSIC && rows[i].action!=ACT_SHOP_OFFER){
            const char *const *names;
            int current;
            int choices=RowChoices(&rows[i],&names,&current);
            if(choices){
                int target=ConsoleChoiceHit(rows[i].rect,choices,x,y);
                pendingClick=target>=0 && target!=current;
                if(pendingClick)pendingDirection=target-current;
            }else{
                pendingDirection=ConsoleSelectorDirection(rows[i].rect,x,y);
                pendingClick=pendingDirection!=0;
            }
        }
        return;
    }
    if(click && screen==MENU_SCREEN_CAR_SELECT && !setupTab){
        float preview[4];
        if(PortMenuConsolePreview(preview) && ConsoleContains((ConsoleRect){preview[0],preview[1],preview[2],preview[3]},x,y)){
            dragging=1;
            queued=-1;
        }
    }
}
void PortMenuConsoleBack(void){if(PortMenuConsoleActive())pendingBack=1;}
static void RequestSection(int section){
    if(ShopDrawer(Screen())){
        shopExitTab=section;
        pendingBack=1;
    }else{
        if(Screen()==MENU_SCREEN_CUSTOMIZE)FinishCustomize(0);
        tabRequest=section;
    }
}
static void CancelLogoSample(void){
    g_TeamLogoCanvas=sampleLogo;
    memcpy(g_TeamLogoClut,sampleClut,sizeof(sampleClut));
    memcpy(MenuTeamLogo()->swatches,sampleSwatches,sizeof(sampleSwatches));
    MenuLogoSample()->character=sampleCharacter;
    MenuLogoSample()->background=sampleBackground;
    UploadTeamLogoClut();
    LoadImage(&g_TeamLogoRect,&g_TeamLogoCanvas);
    Enter(MENU_SCREEN_TEAM_LOGO);
}
static void Activate(Row *r,int direction){
    if(r->action==ACT_COURSE_PAGE){
        coursePage=r->argument;BuildRows();
        for(int i=0;i<count;i++)if(rows[i].action==ACT_COURSE_PAGE)focus[Screen()]=i;
        revision++;return;
    }
    if(r->action==ACT_TAB){RequestSection(r->argument);return;}
    if(r->action==ACT_SHOP_OFFER){shopRequest=r->argument;return;}
    if(r->action==ACT_SHOP_PAGE){shopPage=r->argument;focus[MENU_SCREEN_CAR_SHOP]=0;return;}
    int s=Screen();if(r->action==ACT_BACK){pendingBack=1;return;}if(r->action==ACT_CAR){requestedCar=r->argument;return;}if(r->action==ACT_COURSE){
        SelectCourse(r->argument);
        return;
    }if(r->action==ACT_OPTIONS){PortGraphicsOverlayOpenControls();return;}if(r->action==ACT_MUSIC){
        if(!ClampBgmTrackCount(g_BgmTrackCount)){snprintf(notice,sizeof(notice),"No soundtrack tracks available.");return;}
        int choice=WrapRoundBgmSelection(g_BgmSelection,g_BgmTrackCount);
        musicOpen=1; musicClick=0; musicShuffle=choice==0; musicTrack=choice?choice:1; musicGridFocus=musicFocus=musicTrack;previewUnavailable=0;
        return;
    }
    if(notice[0]){notice[0]=0;return;}if(endPrompt){if(r->action==ACT_END){if(endPrompt==2){MenuCourseSelect()->modalCursor=pendingClass;MenuCourseSelect()->confirmTimer=0;MenuCourseSelect()->classChangeApplied=0;GameMenuBusy=COURSE_SELECT_CLASS_CHANGE;g_UiScriptProgress2=0;}else {g_SceneId=GAME_SCENE_ENTER_FRONTEND;}}endPrompt=0;return;}
    if(r->action==ACT_CLASS){
        int next=AddClampedMenuValue(g_GrandPrixClass,direction,0,MaxClass());
        if(next==g_GrandPrixClass)return;
        PlaySoundCue(1);
        if(g_RaceSession.kind==RACE_SESSION_CUSTOM){
            g_RaceSession.classIndex=next;
            g_RaceSession.course=g_CourseIndex;
            ApplyCustomRaceSelection();
            SelectCourse(g_RaceSession.course);
            focus[Screen()]=(int)(r-rows);
        }else if(g_RaceSession.kind==RACE_SESSION_TIME_ATTACK){
            g_GrandPrixClass=next;
            if(next<2 && CourseSlot(g_CourseIndex)==COURSE_LONG_SLOT){
                SelectCourse(g_CourseIndex-COURSE_LONG_SLOT);
                focus[Screen()]=(int)(r-rows);
            }
        }else{
            pendingClass=next;endPrompt=2;endChoice=0;
        }
        return;
    }
    if(r->action==ACT_RANK){
        int slot=CourseSlot(g_CourseIndex);
        if(slot<OVERLAY_RECORD_COURSES){
            PortGraphicsOverlayOpenRecords(slot,CourseSeries(g_CourseIndex),PortMenuModeName());
        }else{
            GameMenuBusy=COURSE_SELECT_TO_RANKING;
            g_MenuOverlayPattern=1;
        }
        return;
    }
    if(r->action==ACT_RULES){rulesLaps=RaceConfiguredLapCount(g_CourseIndex);rulesRivals=!g_RaceSession.customNoRivals;rulesReverse=CourseSeries(g_CourseIndex)!=0;Enter(MENU_SCREEN_CUSTOM_RACE);return;}
    if(r->action==ACT_LAPS){rulesLaps=setupTab?1+WrapMenuIndex(rulesLaps-1,direction,6):AddClampedMenuValue(rulesLaps,direction,1,6);if(setupTab)g_RaceSession.customLaps=rulesLaps;return;}
    if(r->action==ACT_RIVALS){rulesRivals=!rulesRivals;if(setupTab)g_RaceSession.customNoRivals=!rulesRivals;return;}
    if(r->action==ACT_REVERSE){if(!CanChangeDirection())return;rulesReverse=!rulesReverse;if(setupTab)ApplyRaceDirection();return;}
    if(r->action==ACT_RECORD_LAP||r->action==ACT_RECORD_RACE){rankingLap=r->action==ACT_RECORD_LAP?1:!rankingLap;return;}
    if(r->action==ACT_SAMPLE_CHARACTER||r->action==ACT_SAMPLE_BACKGROUND){LogoSample *sample=MenuLogoSample();s32 *value=r->action==ACT_SAMPLE_CHARACTER?&sample->character:&sample->background;*value=WrapMenuIndex(*value,direction,20);ComposeSampleTeamLogo(MenuTeamLogo(),sample->character,sample->background);return;}
    if(r->action==ACT_APPLY_SAMPLE){Enter(MENU_SCREEN_TEAM_LOGO);return;}
    if(r->action==ACT_GEAR){
        if(CanChangeTransmission()){
            g_CarTable[g_PlayerCarIndex].transmission^=1;
            if(g_RaceSession.kind!=RACE_SESSION_CUSTOM)
                g_TimeAttackCars[g_PlayerCarIndex].transmission=g_CarTable[g_PlayerCarIndex].transmission;
            PlaySoundCue(1);
        }
        return;
    }
    if(r->action==ACT_TIRES){SetTirePosition(TirePosition()+direction);return;}
    if(r->action==ACT_LOGO && r->argument==0){
        emblemChoice=0;
        TeamLogoCanvas candidate;
        for(int i=0;i<EMBLEM_PRESETS;i++){
            MakeEmblem(i,&candidate);
            if(!memcmp(&candidate,&g_TeamLogoCanvas,sizeof(candidate))){emblemChoice=i;break;}
        }
        emblemFocus=emblemChoice;emblemDialog=1;emblemClick=-1;return;
    }
    if(r->action==ACT_PAINT||r->action==ACT_NAME||r->action==ACT_LOGO){if(r->action==ACT_PAINT&&g_PlayerCarIndex>=CUSTOM_PAINT_CAR_COUNT){snprintf(notice,sizeof(notice),"Body colour is fixed for this car.");return;}int dest=r->action==ACT_PAINT?MENU_SCREEN_PAINT_COLOR:r->action==ACT_NAME?MENU_SCREEN_TEAM_NAME:MENU_SCREEN_TEAM_LOGO;EditorSnapshot(dest);
        if(dest==MENU_SCREEN_TEAM_NAME){nameDialog=1;nameSelection=0;nameFocus=NAME_FIELD;nameClick=-1;return;}
        if(dest==MENU_SCREEN_TEAM_LOGO)emblemTool=0;Enter(dest);GameMenuCursor=0;GameMenuCursorAnim=-1;MenuTeamName()->charModel=0;return;}
    if(r->action==ACT_SAMPLES){
        sampleLogo=g_TeamLogoCanvas;
        memcpy(sampleClut,g_TeamLogoClut,sizeof(sampleClut));
        memcpy(sampleSwatches,MenuTeamLogo()->swatches,sizeof(sampleSwatches));
        sampleCharacter=MenuLogoSample()->character;
        sampleBackground=MenuLogoSample()->background;
        Enter(MENU_SCREEN_LOGO_SAMPLE);
        return;
    }
    if(r->action==ACT_SAVE||r->action==ACT_CANCEL){if(s==MENU_SCREEN_CUSTOMIZE||s==MENU_SCREEN_DESIGN_MODE)FinishCustomize(r->action==ACT_SAVE);else if(s==MENU_SCREEN_LOGO_SAMPLE)CancelLogoSample();else if(s==MENU_SCREEN_RANKING||s==MENU_SCREEN_CUSTOM_RACE){if(s==MENU_SCREEN_CUSTOM_RACE&&r->action==ACT_SAVE){g_RaceSession.customLaps=rulesLaps;g_RaceSession.customNoRivals=!rulesRivals;ApplyRaceDirection();}Enter(MENU_SCREEN_COURSE_SELECT);}else FinishEditor(r->action==ACT_SAVE);return;}
    if(r->action==ACT_GAME){
        if(s==MENU_SCREEN_CAR_SHOP && r->argument==1){shopLeaving=1;return;}
        if(s==MENU_SCREEN_COURSE_SELECT)MenuCourseSelect()->option=r->argument;
        else if(s==MENU_SCREEN_CAR_SELECT){MenuCarSelect()->cursor=r->argument;}
        else if(s==MENU_SCREEN_CAR_SHOP)MenuCarShop()->option=r->argument;
        else if(s==MENU_SCREEN_ENGINEER_SHOP)MenuEngineerShop()->option=r->argument;
        else if(s==MENU_SCREEN_TEAM_LOGO)MenuTeamLogo()->option=r->argument;
        g_PadPressed|=PAD_CONFIRM;
    }
}
static int garageFocus;
static void SwitchSection(int section){
    if(!SelectionScreen()||section<0||section>2)return;int current=CurrentSection();if(current==section)return;
    if(current==1)garageFocus=focus[MENU_SCREEN_CAR_SELECT];
    setupTab=section==2;
    if(setupTab){
        InitRules();
        /* Resolve focus when the destination car and its settings are ready. */
        focus[MENU_SCREEN_CAR_SELECT]=-1;
    }else focus[MENU_SCREEN_CAR_SELECT]=section==1 && current==2?garageFocus:0;
    if(current==0){MenuCourseSelect()->option=COURSE_SELECT_OPTION_CAR_SELECT;g_PadPressed=PAD_CONFIRM;}
    else if(section==0){setupTab=0;MenuCarSelect()->cursor=g_GrandPrixMode?4:2;g_PadPressed=PAD_CONFIRM;}
}
void PortMenuConsoleCycleSection(int direction){
    int s=Screen();
    if(!PortMenuConsoleActive() || Busy() || musicOpen || endPrompt || notice[0] || nameDialog || emblemDialog)return;
    if(!SelectionScreen() && !ShopDrawer(s) && s!=MENU_SCREEN_CUSTOMIZE)return;
    RequestSection((CurrentSection()+(direction<0?2:1))%3);
}
static void UpdateRequestedCar(void){
    if(requestedCar<0||g_CarSwapToIndex>=0)return;int requested=requestedCar;
    if(requested==SelectedCar() && requested==DisplayedGarageModel()){
        requestedCar=-1;
        return;
    }
    int car=g_RaceSession.kind==RACE_SESSION_CUSTOM?CustomRacePreviewCar(requested):requested;
    int before=g_PlayerCarIndex;MenuSpinToCar(&g_PlayerCarIndex,before,car,0);
    if(g_CarSwapToIndex!=car)return;
    if(g_RaceSession.kind==RACE_SESSION_CUSTOM){
        g_RaceSession.model=requested;
        MenuCarBrowse()->targetModel=requested;
    }
    requestedCar=-1;
}
void PortMenuConsoleRotate(float dx){
    static float remainder;
    if(!PortMenuConsoleActive() || Screen()!=MENU_SCREEN_CAR_SELECT || setupTab ||
       Busy() || musicOpen || PortMenuConsoleDialogActive()){
        remainder=0;
        return;
    }
    float yaw=dx*9+remainder;
    int step=(int)yaw;
    remainder=yaw-step;
    OrbitMenuCar(step);
}
void PortMenuConsoleDrag(float dx,float dy){(void)dy;if(dragging&&PortMenuConsoleActive()&&!setupTab)OrbitMenuCar((int)(dx*9));}
void PortMenuConsoleDragEnd(void){
    dragging=0;
    tireDragScreen=-1;
}
ConsoleRect PortMenuConsoleDrawerRect(void){
    if(PortMenuConsoleActive()){
        switch(Screen()){
        case MENU_SCREEN_CUSTOMIZE:return (ConsoleRect){901,188,325,408};
        case MENU_SCREEN_ENGINEER_SHOP:return (ConsoleRect){901,188,325,count && rows[0].primary?280:306};
        case MENU_SCREEN_CAR_SHOP:
            for(int i=0;i<count;i++)if(rows[i].action==ACT_GAME)
                return (ConsoleRect){901,188,325,rows[i].rect.y+rows[i].rect.h+22-188};
            break;
        }
    }
    return (ConsoleRect){0};
}
int PortMenuConsoleSection(void){return SelectionScreen()?CurrentSection():-1;}
ConsoleRect PortMenuConsoleDialogBounds(void){
    if(endPrompt || notice[0])return PauseConfirmationBounds();
    if(emblemDialog)return (ConsoleRect){400,234,480,252};
    if(nameDialog)return MenuNameDialogRect();
    return MenuDialogRect();
}
int PortMenuConsoleDialogActive(void){return PortMenuConsoleActive() && (emblemDialog || nameDialog || endPrompt || notice[0] || PreparationDialog(Screen(),Busy()));}
unsigned PortMenuConsolePresentationKey(void){
    /* Changing the contents of an open dialog keeps the same backdrop. */
    return (unsigned)(Screen()+1)*32+(setupTab && SelectionScreen()?1u:0u)+
           (musicOpen?2u:0u)+(PortMenuConsoleDialogActive()?4u:0u);
}
static void Consume(void){g_PadPressed=0;g_PadPressedRepeat=0;g_PadHeld&=(u16)~(PAD_CONFIRM|PAD_CANCEL|PAD_DPAD);}
static void ApplyPaint(int direction){CarEntry *car=&g_CarTable[g_PlayerCarIndex];u8 *paint=paintChannel?&car->paintColor2:&car->paintColor1;*paint=(u8)WrapMenuIndex(*paint,direction,MENU_PAINT_COLOR_COUNT);if(paintChannel)SetSecondaryBodyColor(*paint);else SetPrimaryBodyColor(*paint);}
static const char nameAlphabet[]="0123456789 ABCDEFGHIJKLMNOPQRSTUVWXYZ.-!?@";
static char NameChar(int k){return k>=0 && k<(int)sizeof(nameAlphabet)-1?nameAlphabet[k]:'?';}
static void NameKey(void){if(GameMenuCursor==43){FinishEditor(1);return;}if(GameMenuCursor==42){if(g_TeamNameLength)g_TeamNameChars[--g_TeamNameLength]=0;return;}if(g_TeamNameLength<MENU_TEAM_NAME_MAX_LENGTH)g_TeamNameChars[g_TeamNameLength++]=(u8)GameMenuCursor;}
/* The original handlers bind Circle to confirm. Modern screens label the
 * east face button Back, including dialogs delegated to those handlers. */
static u16 MenuPadButtons(u16 buttons){
    if(!(buttons&PAD_CIRCLE))return buttons;
    return (u16)((buttons&~PAD_CONFIRM)|PAD_TRIANGLE);
}
void PortMenuConsoleMapPad(void){
    g_PadPressed=MenuPadButtons(g_PadPressed);
    g_PadPressedRepeat=MenuPadButtons(g_PadPressedRepeat);
    g_PadHeld=MenuPadButtons(g_PadHeld);
}
static int returnToGarage;
void PortMenuConsoleReturnToGarage(void){returnToGarage=1;}
void PortMenuConsoleBeforeUpdate(uint64_t nowMs){
    if(g_SceneId==GAME_SCENE_ENTER_FRONTEND || g_SceneId==GAME_SCENE_FRONTEND)returnToGarage=0;
    if(dragging && (!PortMenuConsoleActive() || Screen()!=MENU_SCREEN_CAR_SELECT || setupTab))dragging=0;
    if(previewCdTrack && (!PortMenuConsoleActive() || Screen()!=MENU_SCREEN_CAR_SELECT))StopMusicPreview();
    if(!PortMenuConsoleActive()){receiptUntilMs=0;coursePageCourse=-1;shopExitTab=-1;musicOpen=0;emblemDialog=0;emblemClick=-1;nameDialog=0;nameClick=-1;textSaveRequested=0;endPrompt=0;notice[0]=0;tireDragScreen=-1;lastScreen=-1;queued=-1;pendingBack=0;requestedCar=-1;setupTab=0;dragging=0;tabRequest=-1;return;}
    int s=Screen();if(s<0||s>=MENU_SCREEN_COUNT)return;
    if(s!=MENU_SCREEN_CAR_SELECT || setupTab || nowMs>=receiptUntilMs)receiptUntilMs=0;
    if(s==MENU_SCREEN_CAR_SELECT){
        CarShop *shop=MenuCarShop();
        EngineerShop *engineer=MenuEngineerShop();
        if((shop->purchaseCompleted || engineer->purchaseCompleted) &&
           g_CarTable && (unsigned)g_PlayerCarIndex<GAME_CAR_COUNT){
            const char *name=g_CarNames[g_PlayerCarIndex];
            if(engineer->purchaseCompleted)
                snprintf(purchaseReceipt,sizeof(purchaseReceipt),"%s upgraded to Grade %d",name,g_CarTable[g_PlayerCarIndex].modelVariant+1);
            else snprintf(purchaseReceipt,sizeof(purchaseReceipt),"%s added to your garage",name);
            receiptUntilMs=nowMs+2100;
        }
        shop->purchaseCompleted=engineer->purchaseCompleted=0;
    }
    if(returnToGarage){

        /* Course select accepts input only after its intro. Stop requesting
         * the transition once accepted, including if a later asset load fails. */
        if(s==MENU_SCREEN_COURSE_SELECT){
            if(Busy()==COURSE_SELECT_TO_CAR_SELECT)returnToGarage=0;
            else if(!Busy())tabRequest=1;
        }
        if(s==MENU_SCREEN_ENTER_CAR_SELECT || s==MENU_SCREEN_CAR_SELECT)returnToGarage=0;
    }
    if(s!=MENU_SCREEN_CAR_SELECT)musicOpen=0;
    if(s==MENU_SCREEN_CAR_SELECT && shopExitTab>=0 && Busy()==0){tabRequest=shopExitTab;shopExitTab=-1;}
    if(s!=lastScreen){coursePageCourse=-1;shopPreviewOpen=0;shopLeaving=0;shopPage=0;shopRequest=-1;if(ShopDrawer(s))focus[s]=0;tireDragScreen=-1;if(s==MENU_SCREEN_DESIGN_MODE){Enter(MENU_SCREEN_CUSTOMIZE);s=MENU_SCREEN_CUSTOMIZE;}if(s==MENU_SCREEN_CUSTOMIZE&&!transaction)Snapshot();if(s==MENU_SCREEN_TEAM_LOGO)MenuTeamLogo()->penColor=AddClampedMenuValue(MenuTeamLogo()->penColor,0,1,15);actionFocus=s==MENU_SCREEN_TEAM_LOGO && lastScreen==MENU_SCREEN_LOGO_SAMPLE;lastScreen=s;if(queuedScreen!=s){queued=-1;pendingClick=0;}}
    if(emblemDialog){
        u16 keys=g_PadPressed;
        if(pendingBack){keys|=PAD_CANCEL;pendingBack=0;}
        if(emblemClick>=0){emblemFocus=emblemClick;emblemClick=-1;keys|=PAD_CROSS;}
        if(keys&(PAD_CANCEL|PAD_CIRCLE))emblemDialog=0;
        else if(keys&PAD_CONFIRM){
            if(emblemFocus<EMBLEM_PRESETS)emblemChoice=emblemFocus;
            else{
                if(emblemFocus==EMBLEM_APPLY){
                    MakeEmblem(emblemChoice,&g_TeamLogoCanvas);
                    g_TeamLogoClut[0]=0;
                    g_TeamLogoClut[1]=0x7fff;
                    UploadTeamLogoClut();LoadImage(&g_TeamLogoRect,&g_TeamLogoCanvas);
                }
                emblemDialog=0;
            }
        }else if(keys&PAD_UP)emblemFocus=emblemChoice;
        else if(keys&PAD_DOWN)emblemFocus=EMBLEM_APPLY;
        else if(keys&(PAD_LEFT|PAD_RIGHT)){
            int direction=keys&PAD_LEFT?-1:1;
            if(emblemFocus<EMBLEM_PRESETS)
                emblemChoice=emblemFocus=WrapMenuIndex(emblemFocus,direction,EMBLEM_PRESETS);
            else emblemFocus=direction<0?EMBLEM_CANCEL:EMBLEM_APPLY;
        }
        Consume();return;
    }
    if(nameDialog){
        u16 keys=g_PadPressed;
        if(pendingBack){keys|=PAD_CANCEL;pendingBack=0;}
        if(nameClick>=0){nameFocus=nameClick;nameClick=-1;keys|=PAD_CROSS;}
        if(keys&PAD_CANCEL)FinishEditor(0);
        else if(textSaveRequested)FinishEditor(nameFocus!=NAME_CANCEL);
        else if(keys&PAD_START)FinishEditor(1);
        else if(keys&PAD_CONFIRM){
            if(nameFocus==NAME_FIELD){
                nameDialog=0;Enter(MENU_SCREEN_TEAM_NAME);GameMenuCursor=0;
                GameMenuCursorAnim=-1;MenuTeamName()->charModel=0;
            }else FinishEditor(nameFocus==NAME_APPLY);
        }else if(keys&PAD_UP)nameFocus=NAME_FIELD;
        else if(keys&PAD_DOWN)nameFocus=NAME_APPLY;
        else if(nameFocus!=NAME_FIELD && (keys&(PAD_LEFT|PAD_RIGHT)))
            nameFocus=keys&PAD_LEFT?NAME_CANCEL:NAME_APPLY;
        Consume();return;
    }
    if(musicOpen){
        int tracks=ClampBgmTrackCount(g_BgmTrackCount);
        u16 keys=g_PadPressed;
        if(pendingBack){keys|=PAD_CANCEL;pendingBack=0;}
        if(musicClick){musicFocus=musicClick;musicClick=0;keys|=PAD_CONFIRM;}
        if(keys&PAD_CANCEL)musicOpen=0;
        else if(keys&PAD_CONFIRM){
            if(musicFocus==MUSIC_APPLY){g_BgmSelection=musicShuffle?0:musicTrack;musicOpen=0;}
            else if(musicFocus==MUSIC_BACK)musicOpen=0;
            else if(musicFocus==MUSIC_PLAYBACK)musicShuffle=!musicShuffle;
            else{musicTrack=musicFocus;musicShuffle=0;PreviewMusicTrack(musicTrack);}
        }else if(keys&(PAD_LEFT|PAD_RIGHT)){
            int dir=keys&PAD_LEFT?-1:1;
            if(musicFocus<=tracks){
                int first=1+((musicFocus-1)/5)*5;
                int columns=AddClampedMenuValue(tracks-first+1,0,1,5);
                musicFocus=first+(musicFocus-first+dir+columns)%columns;
            }
            else if(musicFocus==MUSIC_PLAYBACK)musicShuffle=dir>0;
            else musicFocus=dir>0?MUSIC_APPLY:MUSIC_BACK;
        }else if(keys&PAD_DOWN){
            if(musicFocus<=tracks){
                int nextRow=(musicFocus-1)/5*5+6;
                musicFocus=nextRow>tracks?MUSIC_PLAYBACK:AddClampedMenuValue(musicFocus,5,1,tracks);
            }
            else musicFocus=musicFocus==MUSIC_PLAYBACK?MUSIC_APPLY:musicGridFocus;
        }else if(keys&PAD_UP){
            if(musicFocus<=tracks)musicFocus=musicFocus>5?musicFocus-5:MUSIC_APPLY;
            else musicFocus=musicFocus==MUSIC_PLAYBACK?musicGridFocus:MUSIC_PLAYBACK;
        }
        if(musicFocus<=tracks)musicGridFocus=musicFocus;
        if(!musicOpen || musicShuffle){StopMusicPreview();previewUnavailable=0;}
        Consume();
        return;
    }
    if(randomPending&&s==MENU_SCREEN_COURSE_SELECT){randomPending=0;g_RaceSession.classIndex=RandomIndex(6);g_RaceSession.course=RandomIndex(g_RaceSession.classIndex<2?3:4);ApplyCustomRaceSelection();g_CourseIndex=g_RaceSession.course;MenuCourseSelect()->displayedCourse=g_CourseIndex;}
    if(s==MENU_SCREEN_CAR_SELECT)UpdateRequestedCar();
    if(tabRequest>=0){int tab=tabRequest;tabRequest=-1;SwitchSection(tab);queued=-1;return;}
    BuildRows();int *f=(endPrompt||notice[0])?&endChoice:&focus[s];if(*f>=count)*f=0;
    if(pendingBack){g_PadPressed|=PAD_CANCEL;pendingBack=0;}
    if(modalConfirm){if(modalScreen==s&&modalBusy==Busy())g_PadPressed|=PAD_CONFIRM;modalConfirm=0;}
    if(s==MENU_SCREEN_BOOTSTRAP||s==MENU_SCREEN_ENTER_CAR_SELECT)return;
    if(endPrompt||notice[0]){
        u16 input=g_PadPressed;
        if(queued>=0&&queuedScreen==s&&queued<count){*f=queued;if(pendingClick)input|=PAD_CONFIRM;queued=-1;pendingClick=0;}
        if(input&(PAD_LEFT|PAD_UP))*f=0;
        else if(input&(PAD_RIGHT|PAD_DOWN))*f=count-1;
        if(input&PAD_CANCEL){endPrompt=0;notice[0]=0;}else if((input&PAD_CONFIRM)&&count)Activate(&rows[*f],1);
        Consume();return;
    }
    int editor=s==MENU_SCREEN_TEAM_NAME||s==MENU_SCREEN_PAINT_COLOR||s==MENU_SCREEN_TEAM_LOGO;
    if(s==MENU_SCREEN_RANKING)GameMenuBusy=0;

    if(!Busy() && (ShopDrawer(s)||s==MENU_SCREEN_CUSTOMIZE) && (g_PadPressed&(PAD_L1|PAD_R1))){
        PortMenuConsoleCycleSection(g_PadPressed&PAD_L1?-1:1);
        Consume();return;
    }
    if(textSaveRequested&&s==MENU_SCREEN_TEAM_NAME){textSaveRequested=0;FinishEditor(1);Consume();return;}
    if(s==MENU_SCREEN_CAR_SHOP){
        if(Busy()!=CAR_SHOP_IDLE)shopLeaving=0;
        else if(g_PadPressed&PAD_CANCEL)shopLeaving=1;
        if(shopLeaving){
            /* The native shop can still be settling the model or closing its
             * dialog. Keep Back pending until the shop accepts the exit. */
            shopRequest=-1;
            queued=-1;
            pendingClick=0;
            Consume();
            if(g_CarSwapToIndex<0)g_PadPressed=PAD_CANCEL;
            return;
        }
        if(Busy()==CAR_SHOP_BUY_PROMPT || Busy()==CAR_SHOP_NO_FUNDS)shopPreviewOpen=1;
        if(Busy()==CAR_SHOP_IDLE && shopPreviewOpen){
            CarBrowse *browse=MenuCarBrowse();
            if(browse->cursor!=g_PlayerCarIndex && g_CarSwapToIndex<0)
                MenuSpinToCar(&browse->cursor,browse->cursor,g_PlayerCarIndex,0);
            shopPreviewOpen=0;
        }
        if(Busy()!=CAR_SHOP_IDLE || (g_PadPressed&PAD_CANCEL) || (pendingClick && queued>=0))shopRequest=-1;
        if(Busy()==CAR_SHOP_IDLE){
            g_PadHeld&=(u16)~(PAD_LEFT|PAD_RIGHT);
            if(shopRequest>=0){
                CarBrowse *browse=MenuCarBrowse();
                if(g_CarSwapToIndex<0){
                    if(browse->cursor!=shopRequest){
                        MenuSpinToCar(&browse->cursor,browse->cursor,shopRequest,0);
                        if(browse->cursor!=shopRequest){shopRequest=-1;snprintf(notice,sizeof(notice),"Car preview unavailable.");}
                    }else if(g_CarSwapFromIndex==shopRequest){
                        MenuCarShop()->option=0;g_PadPressed|=PAD_CONFIRM;
                    }else{
                        browse->cursor=g_CarSwapFromIndex;shopRequest=-1;
                        snprintf(notice,sizeof(notice),"Car preview unavailable.");
                    }
                }
                return;
            }
        }
    }
    if(s==MENU_SCREEN_COURSE_SELECT && Busy()==COURSE_SELECT_SAVE_PROMPT &&
       (g_PadPressed&(PAD_LEFT|PAD_RIGHT))){
        MenuCourseSelect()->modalCursor=(g_PadPressed&PAD_RIGHT)!=0;
        g_PadPressed&=(u16)~(PAD_LEFT|PAD_RIGHT);
    }
    if(s==MENU_SCREEN_COURSE_SELECT && Busy()==COURSE_SELECT_CLASS_PROMPT &&
       (g_PadPressed&(PAD_LEFT|PAD_RIGHT))){
        CourseSelectScreen *course=MenuCourseSelect();
        course->modalCursor=WrapMenuIndex(course->modalCursor,g_PadPressed&PAD_RIGHT?1:-1,MaxClass()+1);
        g_PadPressed&=(u16)~(PAD_LEFT|PAD_RIGHT);
    }
    if((s==MENU_SCREEN_CAR_SHOP && Busy()==CAR_SHOP_BUY_PROMPT) ||
       (s==MENU_SCREEN_ENGINEER_SHOP && Busy()==ENGINEER_SHOP_TUNE_UP_PROMPT)){
        s32 *choice=s==MENU_SCREEN_CAR_SHOP?&MenuCarShop()->modalCursor:&MenuEngineerShop()->modalCursor;
        if(g_PadPressed&(PAD_LEFT|PAD_RIGHT)){
            *choice=(g_PadPressed&PAD_RIGHT)!=0;
            g_PadPressed&=(u16)~(PAD_LEFT|PAD_RIGHT);
        }
    }
    if(Busy()!=0&&!endPrompt&&!editor){queued=-1;return;}
    u16 pressed=g_PadPressed,repeat=g_PadPressedRepeat;
    if(SelectionScreen()&&(pressed&(PAD_L1|PAD_R1))){SwitchSection((CurrentSection()+((pressed&PAD_L1)?2:1))%3);return;}
    if(s==MENU_SCREEN_CAR_SELECT && !setupTab && ((pressed|repeat)&(PAD_LEFT|PAD_RIGHT))){
        const u16 arrows=PAD_LEFT|PAD_RIGHT;
        requestedCar=AdjacentGarageCar((pressed|repeat)&PAD_LEFT?-1:1);
        UpdateRequestedCar();
        g_PadPressed&=(u16)~arrows;
        g_PadPressedRepeat&=(u16)~arrows;
        g_PadHeld&=(u16)~arrows;
        pressed&=(u16)~arrows;
        repeat&=(u16)~arrows;
    }

    int pointerDirection=1;
    int pointerAction=queued>=0&&queuedScreen==s&&queued<count;
    if(pointerAction){
        if(pendingClick || (!pressed && (!editor || actionFocus))){
            pointerDirection=pendingDirection;*f=queued;actionFocus=1;
            if(pendingClick)pressed=PAD_CROSS;
        }
        queued=-1;pendingClick=0;
    }
    if(editor&&(pressed&PAD_START)){FinishEditor(1);Consume();return;}
    if(editor&&(pressed&PAD_L1)){actionFocus=!actionFocus;Consume();return;}
    if(editor&&!actionFocus){
        u16 cancelMask=s==MENU_SCREEN_TEAM_LOGO?(PAD_TRIANGLE|PAD_CIRCLE):PAD_CANCEL;
        if(pressed&cancelMask){FinishEditor(0);Consume();return;}
        if(s==MENU_SCREEN_PAINT_COLOR){if(pressed&(PAD_UP|PAD_DOWN))paintChannel^=1;if(repeat&PAD_LEFT)ApplyPaint(-1);if(repeat&PAD_RIGHT)ApplyPaint(1);}
        if(s==MENU_SCREEN_TEAM_NAME){int x=GameMenuCursor%11,y=GameMenuCursor/11;if(repeat&PAD_LEFT)x=(x+10)%11;if(repeat&PAD_RIGHT)x=(x+1)%11;if(repeat&PAD_UP)y=(y+3)%4;if(repeat&PAD_DOWN)y=(y+1)%4;GameMenuCursor=y*11+x;if((pressed&PAD_CONFIRM)||keyboardClick)NameKey();keyboardClick=0;}
        if(s==MENU_SCREEN_TEAM_LOGO){TeamLogo *logo=MenuTeamLogo();if(pressed&PAD_L2)emblemTool^=1;if(repeat&PAD_LEFT)logo->cursorX=(logo->cursorX+63)%64;if(repeat&PAD_RIGHT)logo->cursorX=(logo->cursorX+1)%64;if(repeat&PAD_UP)logo->cursorY=(logo->cursorY+63)%64;if(repeat&PAD_DOWN)logo->cursorY=(logo->cursorY+1)%64;if(pressed&PAD_R1){logo->penColor=1+(logo->penColor%15);emblemTool=0;}if(pressed&(PAD_CONFIRM|PAD_SQUARE)){SetTeamLogoCanvasPixel(&g_TeamLogoCanvas,logo->cursorX,logo->cursorY,((pressed&PAD_SQUARE)||emblemTool)?0:(u32)logo->penColor);LoadImage(&g_TeamLogoRect,&g_TeamLogoCanvas);}}
        Consume();return;
    }
    if(s==MENU_SCREEN_ENGINEER_SHOP && rows[*f].action==ACT_GAME && (pressed&(PAD_LEFT|PAD_RIGHT))){
        int option=(pressed&PAD_LEFT)?1:0;
        for(int i=0;i<count;i++)if(rows[i].action==ACT_GAME && rows[i].argument==option)*f=i;
        Consume();return;
    }
    if(count && (pressed&(PAD_UP|PAD_DOWN))) *f=StepFocus(*f,(pressed&PAD_UP)?-1:1);
    g_PadPressed&=(u16)~(PAD_UP|PAD_DOWN|PAD_CONFIRM|PAD_CANCEL);
    if(pressed&PAD_CANCEL){
        if(s==MENU_SCREEN_CAR_SELECT && setupTab)SwitchSection(1);
        else if(s==MENU_SCREEN_COURSE_SELECT){
            if(g_GrandPrixMode){endPrompt=1;endChoice=0;}
            else g_SceneId=GAME_SCENE_ENTER_FRONTEND;
        }else if(s==MENU_SCREEN_CUSTOMIZE || s==MENU_SCREEN_DESIGN_MODE)FinishCustomize(0);
        else if(s==MENU_SCREEN_LOGO_SAMPLE)CancelLogoSample();
        else if(editor)FinishEditor(0);
        else if(s==MENU_SCREEN_CUSTOM_RACE || s==MENU_SCREEN_RANKING)Enter(MENU_SCREEN_COURSE_SELECT);
        else{g_PadPressed|=PAD_CANCEL;return;}
        Consume();return;
    }
    if(count && rows[*f].action==ACT_PAINT && !FixedSetting(ACT_PAINT) && (pressed&(PAD_LEFT|PAD_RIGHT))){
        int current=g_CarTable[g_PlayerCarIndex].paintColor1;
        int step=pressed&PAD_LEFT?-1:1;
        ApplyGarageSwatch(WrapMenuIndex(GarageSwatchIndex(current),step,GARAGE_SWATCH_COUNT));
        Consume();return;
    }
    if(count&&rows[*f].action!=ACT_MUSIC&&rows[*f].action!=ACT_SHOP_OFFER&&rows[*f].value[0]&&(pressed&(PAD_LEFT|PAD_RIGHT))){
        const char *const *names;int current=0,direction=pressed&PAD_LEFT?-1:1;
        int choices=RowChoices(&rows[*f],&names,&current);
        if(!choices || (current+direction>=0 && current+direction<choices))Activate(&rows[*f],direction);
        Consume();return;
    }
    /* The course cards form a vertical list. Keep horizontal input away
     * from the underlying carousel after handling the class selector. */
    if(s==MENU_SCREEN_COURSE_SELECT){
        const u16 arrows=PAD_LEFT|PAD_RIGHT;
        g_PadPressed&=(u16)~arrows;
        g_PadPressedRepeat&=(u16)~arrows;
        g_PadHeld&=(u16)~arrows;
    }
    /* The car screen under Setup also reads held/repeating arrows. */
    if (s==MENU_SCREEN_CAR_SELECT && setupTab) {
        g_PadHeld &= (u16)~PAD_DPAD;
        g_PadPressedRepeat &= (u16)~PAD_DPAD;
        g_PadPressed &= (u16)~PAD_DPAD;
    }
    if((pressed&PAD_CONFIRM)&&count)Activate(&rows[*f],pointerDirection);
}
int PortMenuConsolePreview(float rect[4]){
    if (ResultStudioScene(g_SceneId)) { rect[0]=480;rect[1]=130;rect[2]=745;rect[3]=465;return 1; }
    if (PortMainMenuState().active) { MainMenuRect r=MainMenuStudioRect();rect[0]=r.x;rect[1]=r.y;rect[2]=r.w;rect[3]=r.h;return 1; }
    if(!PortMenuConsoleActive()||!previewReady)return 0;int s=Screen();if(s==MENU_SCREEN_BOOTSTRAP||s==MENU_SCREEN_TEAM_LOGO||s==MENU_SCREEN_LOGO_SAMPLE||s==MENU_SCREEN_TEAM_NAME||s==MENU_SCREEN_CUSTOM_RACE||s==MENU_SCREEN_RANKING)return 0;
    rect[0]=350;rect[1]=164;rect[2]=856;rect[3]=386;
    if(s==MENU_SCREEN_COURSE_SELECT)return 0;
    else if(ShopDrawer(s)||s==MENU_SCREEN_CUSTOMIZE){rect[0]=328;rect[1]=181;rect[2]=650;rect[3]=410;}
    else if(s==MENU_SCREEN_PAINT_COLOR){rect[0]=298;rect[2]=590;}
    else if(setupTab){rect[0]=385;rect[1]=195;rect[2]=834;rect[3]=398;}
    else if(s==MENU_SCREEN_CAR_SELECT){rect[0]=390;rect[1]=176;rect[2]=832;rect[3]=370;}
    return 1;
}
int PortMenuConsoleCoursePreview(void){return PortMenuConsoleActive()&&Screen()==MENU_SCREEN_COURSE_SELECT;}
static ShopPrice DisplayPrice(int screen){
    int car=screen==MENU_SCREEN_CAR_SHOP?MenuCarBrowse()->cursor:g_PlayerCarIndex;
    if(!g_CarTable||(unsigned)car>=GAME_CAR_COUNT)return (ShopPrice){0,0};
    int index=GetOwnedCarAssetIndex(car);
    ShopPrice p=screen==MENU_SCREEN_CAR_SHOP?LookupShopPrice(g_CarPriceTable,CAR_PRICE_COUNT,index):LookupShopPrice(g_CarTuneUpPriceTable,CAR_TUNE_UP_PRICE_COUNT,index);
    if(screen==MENU_SCREEN_ENGINEER_SHOP&&g_CarTable[car].modelVariant==UINT8_MAX)p.available=0;
    return p;
}
const char *PortGarageMakerName(int car){
    static const char *const names[CAR_MAKER_COUNT]={"GNADE","AGE","LIZARD","ASSOLUTO"};
    return (unsigned)car<GAME_CAR_COUNT?names[GetCarMaker(car)]:"CPU RIVAL";
}
static void PaintCourseCard(ConsoleCanvas *c,ConsoleRect rect,int slot,const char *name,int chosen,int focused,int locked){
    static const char *const terrain[]={"COAST / CITY / TUNNELS","CITY / CLIMB","LAKESIDE / TECHNICAL","HIGH SPEED OVAL"};
    if(focused)ConsoleFocusRing(c,rect);
    unsigned border=chosen?0xdbe1e8:0xffffff;
    int alpha=chosen?255:locked?12:32;
    ConsoleRectFill(c,(ConsoleRect){rect.x,rect.y,rect.w,1},border,alpha);
    ConsoleRectFill(c,(ConsoleRect){rect.x,rect.y+rect.h-1,rect.w,1},border,alpha);
    ConsoleRectFill(c,(ConsoleRect){rect.x,rect.y+1,1,rect.h-2},border,alpha);
    ConsoleRectFill(c,(ConsoleRect){rect.x+rect.w-1,rect.y+1,1,rect.h-2},border,alpha);
    ConsoleRect face={rect.x+1,rect.y+1,rect.w-2,rect.h-2};
    if(chosen){
        for(int x=0;x<(int)face.w;x++){
            float t=x/(face.w-1);
            unsigned r=214-69*t,g=219-64*t,b=225-58*t;
            ConsoleRectFill(c,(ConsoleRect){face.x+x,face.y,1,face.h},(r<<16)|(g<<8)|b,255);
        }
        ConsoleRectFill(c,(ConsoleRect){rect.x,rect.y,4,rect.h},0xc03135,255);
    }else ConsoleRectFill(c,face,focused?0x354456:0x17202b,focused?255:locked?65:186);
    char number[12];
    snprintf(number,sizeof(number),"%02d",slot+1);
    ConsoleText(c,rect.x+18,rect.y+12,34,48,number,chosen?0x586574:locked?0x4d5662:0x798899,1);
    const char *subtitle=locked?"AVAILABLE FROM CLASS 3":(unsigned)slot<4?terrain[slot]:"CUSTOM COURSE";
    char cardName[64];
    FormatDisplayName(cardName,sizeof(cardName),name,(unsigned)slot<COURSE_SLOT_COUNT);
    ConsoleText(c,rect.x+71,rect.y+10,23,rect.w-83,cardName,chosen?0x111923:locked?0x79828e:0xdce1e7,1);
    ConsoleText(c,rect.x+71,rect.y+40,14,rect.w-83,subtitle,chosen?0x465364:locked?0x9aa4b0:0xb1bdc9,0);
}
static void PaintRows(ConsoleCanvas *c,int selected){
    for(int i=0;i<count;i++){
        Row *r=&rows[i];
        if(r->primary){ConsolePrimaryButton(c,r->rect,r->label,i==selected);continue;}
        if(i==selected&&(r->action==ACT_TAB||r->action==ACT_CAR||r->action==ACT_CLASS))ConsoleRectFill(c,(ConsoleRect){r->rect.x,r->rect.y-3,r->rect.w,2},0xf2f5f8,255);
        if(r->action==ACT_TAB && r->rect.y<180){
            int active=CurrentSection()==r->argument;
            ConsoleRect tab=r->rect;
            if(r->argument==0)ConsoleRectFill(c,(ConsoleRect){tab.x,tab.y+tab.h-1,371,1},0xa8b1bb,64);
            char step[4];snprintf(step,sizeof(step),"%02d",r->argument+1);
            ConsoleText(c,tab.x,tab.y+9,14,19,step,0x8e9aa9,0);
            ConsoleText(c,tab.x+22,tab.y+5,21,tab.w-22,r->label,active?0xffffff:0xa9b1bc,CONSOLE_TEXT_BOLD);
            if(active)ConsoleRectFill(c,(ConsoleRect){tab.x,tab.y+tab.h-3,tab.w,3},0xd74040,255);
            continue;
        }
        if(r->action==ACT_PAINT && FixedSetting(ACT_PAINT)){
            ConsoleValue(c,r->rect,"Body colour","Factory finish",0,0,-1);
            continue;
        }
        if(r->action==ACT_PAINT && g_CarTable && (unsigned)g_PlayerCarIndex<CUSTOM_PAINT_CAR_COUNT){
            int current=g_CarTable[g_PlayerCarIndex].paintColor1;
            ConsoleText(c,925,259,18,215,"Body colour",0xc2ccd6,0);
            ConsoleDialogButton(c,(ConsoleRect){1145,281,57,38},"Edit",0,0);
            if(i==selected)ConsoleRectFill(c,(ConsoleRect){r->rect.x-5,r->rect.y,3,r->rect.h},0xdce3e9,255);
            for(int k=0;k<GARAGE_SWATCH_COUNT;k++){
                int color=GarageSwatchColor(k,current);
                Rgb col=g_PaintColorTable[color];
                ConsoleRoundSwatch(c,GarageSwatch(k),(col.r<<16)|(col.g<<8)|col.b,color==current);
            }
            continue;
        }
        if(r->action==ACT_NAME){
            char team[17]={0};
            for(int k=0;k<16&&k<g_TeamNameLength;k++)team[k]=NameChar(g_TeamNameChars[k]);
            ConsoleValue(c,r->rect,r->label,team[0]?team:"Edit",i==selected,0,-1);
            continue;
        }
        if(r->action==ACT_CLASS){
            for(int j=0;j<=GRAND_PRIX_FINAL_CLASS_INDEX;j++){
                char text[8];snprintf(text,sizeof(text),"%d",j+1);
                ConsoleRect cell=CourseClassCell(j);
                int active=g_GrandPrixClass==j;
                ConsoleRectFill(c,cell,active?0xe1e5e9:0x3e4753,255);
                ConsoleRectFill(c,(ConsoleRect){cell.x+1,cell.y+1,cell.w-2,cell.h-2},active?0xe1e5e9:0x141d29,255);
                float w=ConsoleTextWidth(text,20,0);
                ConsoleText(c,cell.x+(cell.w-w)*.5f,cell.y+10,20,w+1,text,active?0x121a25:0xb6c0cb,0);
                if(j>MaxClass())ConsoleRectFill(c,cell,0x161c24,150);
            }
            continue;
        }
        if(r->action==ACT_CAR){
            ConsoleRect tile=r->rect;
            int chosen=r->argument==GarageSelection();
            ConsoleCarTile(c,tile,PortGarageMakerName(r->argument),r->label,chosen);
            continue;
        }
        if(r->action==ACT_COURSE){
            PaintCourseCard(c,r->rect,CourseSlot(r->argument),r->label,r->argument==g_CourseIndex,i==selected,0);
            continue;
        }
        const char *const *names;int value;int choices=RowChoices(r,&names,&value);
        if(r->action==ACT_GEAR && Screen()==MENU_SCREEN_CUSTOMIZE && choices==2){
            ConsoleDrawSegments(c,GearSegments(r->rect),r->label,value,i==selected);
            continue;
        }
        if(r->action==ACT_TIRES){
            ConsoleDrawTires(c,r->rect,TireStyle(),r->label,r->value,TirePosition(),
                             CAR_TIRE_COMPOUND_COUNT,i==selected,1);
            continue;
        }
        if(r->action==ACT_LAPS){
            ConsoleValueRow(c,r->rect,r->label,i==selected,1);
            ConsoleDialogButton(c,SetupActionButton(r->rect,-1),"−",0,0);
            ConsoleDialogButton(c,SetupActionButton(r->rect,1),"+",0,0);
            ConsoleText(c,r->rect.x+r->rect.w-78,r->rect.y+(r->rect.h-21)*.5f,21,27,r->value,0xe5ebf0,0);
            continue;
        }
        if(r->action==ACT_SHOP_OFFER || SetupValueRow(r->action) || (setupTab && (r->action==ACT_OPTIONS||r->action==ACT_MUSIC))){
            const char *value=r->action==ACT_OPTIONS?"Configure":r->value;
            float valueWidth=fminf(r->rect.w*.60f,ConsoleTextWidth(value,21,0));
            ConsoleRect row=r->rect;
            if(r->action==ACT_SHOP_OFFER)ConsoleRectFill(c,row,0x111924,184);
            if(i==selected){
                ConsoleRectFill(c,row,0x8493a5,30);
                ConsoleRectFill(c,(ConsoleRect){row.x,row.y,3,row.h},0xdce3e9,255);
            }
            ConsoleRectFill(c,(ConsoleRect){row.x,row.y+row.h-1,row.w,1},0x687581,80);
            ConsoleText(c,row.x+18,row.y+(row.h-21)*.5f,21,row.w*.40f,r->label,0xd5dce3,0);
            int opensPage=r->action==ACT_OPTIONS || r->action==ACT_MUSIC;
            if(opensPage)ConsoleDialogButton(c,SetupActionButton(row,1),"›",0,0);
            ConsoleText(c,r->rect.x+r->rect.w-(opensPage?62:18)-valueWidth,r->rect.y+(r->rect.h-21)*.5f,21,valueWidth,value,0xe5ebf0,0);
        }
        else if(r->action==ACT_MUSIC)ConsoleValue(c,r->rect,r->label,r->value,i==selected,0,-1);
        else if(choices>=2)ConsoleChoice(c,r->rect,r->label,names,choices,value,i==selected);
        else if(r->value[0])ConsoleValue(c,r->rect,r->label,r->value,i==selected,choices!=1,-1);
        else if(SelectionScreen() || r->action==ACT_BACK || r->action==ACT_CANCEL ||
                (ShopDrawer(Screen()) && r->action==ACT_GAME))ConsoleDialogButton(c,r->rect,r->label,0,i==selected);
        else ConsoleButton(c,r->rect,r->label,i==selected,0);

    }
}
static void SetupSummaryLine(ConsoleCanvas *c,float y,float size,const char *text,unsigned color,int display){
    float width=fminf(260,ConsoleTextWidth(text,size,display));
    ConsoleText(c,1226-width,y,size,width,text,color,display);
}
static void PaintCourseContext(ConsoleCanvas *c){
    int slot=CourseSlot(g_CourseIndex);
    char name[64];
    FormatDisplayName(name,sizeof(name),slot<4?g_CourseNames[slot]:ExtraCourseName(slot),(unsigned)slot<COURSE_SLOT_COUNT);
    char classLabel[16];
    snprintf(classLabel,sizeof(classLabel),"CLASS %d",g_GrandPrixClass+1);
    float classX=1226-ConsoleTextWidth(classLabel,18,0);
    float nameWidth=fminf(360,ConsoleTextWidth(name,18,0));
    ConsoleText(c,classX-24-nameWidth,47,18,nameWidth,name,0xc6ced7,0);
    ConsoleText(c,classX,47,18,128,classLabel,0xc6ced7,0);
}
static void PaintMusic(ConsoleCanvas *c){
    ConsoleFrame(c,"MUSIC SELECT",PortMenuModeName(),"");
    float preview[4];
    if(PortMenuConsolePreview(preview))
        ConsoleStudioWindow(c,(ConsoleRect){preview[0],preview[1],preview[2],preview[3]});
    ConsoleStudioWireframe(c);
    PaintCourseContext(c);
    int tracks=ClampBgmTrackCount(g_BgmTrackCount);
    int overTrack=musicFocus>=1 && musicFocus<=tracks;
    int selectedTrack=musicShuffle?0:musicTrack;
    ConsoleText(c,54,183,16,490,"RACE SOUNDTRACK",0xc8d1db,CONSOLE_TEXT_EYEBROW);
    char title[96];
    if(selectedTrack)MusicTitle(title,sizeof(title),selectedTrack);
    else snprintf(title,sizeof(title),"Shuffle");
    float titleSize=68;
    float width=ConsoleTextWidth(title,titleSize,1);
    if(width>493)titleSize*=493/width;
    ConsoleText(c,54,226,titleSize,493,title,0xf2f4f7,1);
    if(overTrack)ConsoleFocusRing(c,MusicControl(musicFocus));
    for(int i=1;i<=tracks;i++){
        char label[12];
        snprintf(label,sizeof(label),"BGM %02d",i);
        ConsoleRect r=MusicControl(i);
        PaintSelectionCell(c,r,label,!musicShuffle && musicTrack==i);
    }
    char status[128];
    if(overTrack && musicFocus!=selectedTrack){
        char name[96];
        MusicTitle(name,sizeof(name),musicFocus);
        snprintf(status,sizeof(status),"BGM %02d  /  %s",musicFocus,name);
    }else if(previewUnavailable)snprintf(status,sizeof(status),"Preview unavailable for this disc image");
    else snprintf(status,sizeof(status),"%s  /  CD soundtrack",musicShuffle?"Shuffle":"Manual selection");
    ConsoleText(c,54,411,19,490,status,0xc3ced9,0);
    static const char *const playback[]={"Manual","Shuffle"};
    ConsoleRectFill(c,MusicControl(MUSIC_PLAYBACK),0x111924,255);
    ConsoleChoice(c,MusicControl(MUSIC_PLAYBACK),"Playback",playback,2,musicShuffle,musicFocus==MUSIC_PLAYBACK);
    ConsoleRect apply=MusicControl(MUSIC_APPLY);
    ConsolePrimaryButton(c,apply,musicShuffle?"Use Shuffle":"Use This Track",musicFocus==MUSIC_APPLY);
    ConsoleDialogButton(c,MusicControl(MUSIC_BACK),"Back",0,musicFocus==MUSIC_BACK);

}
int PortMenuConsolePaint(OverlaySurface *surface){
    if(!PortMenuConsoleActive())return 0;int s=Screen();if(s<0||s>=MENU_SCREEN_COUNT)return 0;ConsoleCanvas c;float preview[4];
    int hasPreview=PortMenuConsolePreview(preview);
    if(!(hasPreview?ConsoleBeginShowroom(&c,surface):ConsoleBegin(&c,surface)))return 0;
    if(musicOpen){PaintMusic(&c);return 1;}BuildScreenRows();char text[128];
    int hub=SelectionScreen(),section=hub?CurrentSection():-1;
    int canBrowse=section==1 && AdjacentGarageCar(1)>=0;
    ConsoleFrame(&c,hub||s==MENU_SCREEN_CUSTOMIZE||ShopDrawer(s)?"RACE SETUP":screenNames[s],PortMenuModeName(),requestedCar>=0||g_CarSwapToIndex>=0?"Preparing car...":"");
    if(receiptUntilMs && section==1){
        float width=fminf(ConsoleTextWidth(purchaseReceipt,19,0)+32,448);
        ConsoleRect badge={(1280-width)*.5f,39,width,42};
        ConsoleRectFill(&c,badge,0xd7dfe8,255);
        ConsoleText(&c,badge.x+16,badge.y+10,19,width-30,purchaseReceipt,0x12202f,0);
    }
    if(hasPreview)ConsoleStudioWindow(&c,(ConsoleRect){preview[0],preview[1],preview[2],preview[3]});
    ConsoleStudioWireframe(&c);
    if(s==MENU_SCREEN_CUSTOMIZE && CustomizeChanged())ConsoleText(&c,174,665,19,360,"Unsaved car setup",0xc4cdd7,0);
    if(ShopDrawer(s))ConsoleText(&c,160,662,17,120,"Garage",0xc2cbd5,0);
    if(hub||ShopDrawer(s)||s==MENU_SCREEN_CUSTOMIZE||s==MENU_SCREEN_RANKING)PaintCourseContext(&c);
    int car=(section==1 || s==MENU_SCREEN_CAR_SHOP)?g_CarSwapFromIndex:g_PlayerCarIndex;
    if(((s==MENU_SCREEN_CAR_SELECT&&!setupTab)||s==MENU_SCREEN_CUSTOMIZE||s==MENU_SCREEN_PAINT_COLOR||s==MENU_SCREEN_CAR_SHOP||s==MENU_SCREEN_ENGINEER_SHOP)&&(unsigned)car<GAME_CAR_COUNT&&g_CarTable){
        int model=section==1?DisplayedGarageModel():g_RaceSession.kind==RACE_SESSION_CUSTOM?SelectedCar():car;
        const char *name=g_CarNames[car];
        if(model>=GAME_CAR_COUNT){snprintf(text,sizeof(text),"CPU Rival %02d",model-GAME_CAR_COUNT+1);name=text;}
        ConsoleText(&c,54,188,16,290,PortGarageMakerName(model),0xd0d7df,0);
        ConsoleText(&c,54,207,59,310,name,0xf1f3f6,1);
        const char *availability="";
        if(s==MENU_SCREEN_CAR_SELECT || s==MENU_SCREEN_CUSTOMIZE || ShopDrawer(s))
            availability=g_GrandPrixMode && g_RaceSession.kind!=RACE_SESSION_CUSTOM && g_CarTable[car].enabled==1?"  /  OWNED":"  /  AVAILABLE";
        char grade[64];
        snprintf(grade,sizeof(grade),"GRADE %d  /  %s%s",g_CarTable[car].modelVariant+1,g_CarTable[car].transmission?"MT":"AT",availability);
        ConsoleText(&c,54,274,19,290,grade,0xb9c4d0,0);
    }
    if(section==0){
        ConsoleCourseMap(&c,g_CourseIndex,g_GrandPrixClass);
        ConsoleText(&c,54,188,16,322,g_GrandPrixMode?"CHAMPIONSHIP":"SELECT COURSE",0xb7c1cb,CONSOLE_TEXT_EYEBROW);
        int ovalLocked=g_GrandPrixClass<2 && (g_GrandPrixMode ||
            (g_RaceSession.kind==RACE_SESSION_CUSTOM && !g_RaceSession.extraCourseMask));
        if(g_RaceSession.kind==RACE_SESSION_TIME_ATTACK){
            int thirdCourse=CourseSeries(g_CourseIndex)*COURSE_SLOT_COUNT+2;
            ovalLocked=CourseStep(thirdCourse,1)<0;
        }
        if(ovalLocked)PaintCourseCard(&c,CourseChoiceRect(3),3,g_CourseNames[3],0,0,1);
        int course=CourseSlot(g_CourseIndex);const char *name=course<4?g_CourseNames[course]:ExtraCourseName(course);
        ConsoleText(&c,430,454,49,760,name,0xf1f3f6,1);
        char laps[12];
        int lapCount=RaceConfiguredLapCount(g_CourseIndex);
        snprintf(laps,sizeof(laps),"%d",lapCount);
        const char *labels[]={"FORMAT","LAPS","DIRECTION"};
        const char *values[]={g_GrandPrixMode?"Championship":g_DuelEnabled?"1 vs 1":
            g_RaceSession.kind==RACE_SESSION_CUSTOM?"Single race":"Solo time trial",
            laps,CourseSeries(g_CourseIndex)?"Reverse":"Forward"};
        float x=430;
        for(int i=0;i<3;i++){
            ConsoleText(&c,x,509,17,185,labels[i],0xaebac6,0);
            ConsoleText(&c,x,534,24,185,values[i],0xe5ebf1,0);
            x+=fmaxf(ConsoleTextWidth(labels[i],17,0),ConsoleTextWidth(values[i],24,0))+32;
        }
    }
    if(section==1||s==MENU_SCREEN_CUSTOMIZE||s==MENU_SCREEN_CAR_SHOP||s==MENU_SCREEN_ENGINEER_SHOP){
        ConsoleCarRatings(&c,MenuCarSpecGraph()->bars);
    }
    if(section==2){
        ConsoleRect panel=SetupRow(0);
        ConsoleRect lastRow=rows[count-1].rect;
        panel.h=lastRow.y+lastRow.h-panel.y;
        ConsoleRectFill(&c,panel,0x111924,190);
        ConsoleText(&c,54,193,34,575,"RACE SETTINGS",0xf1f3f6,1);
        int slot=CourseSlot(g_CourseIndex),model=SelectedCar();
        SetupSummaryLine(&c,198,16,"YOUR SELECTION",0xc3cdd8,CONSOLE_TEXT_EYEBROW);
        SetupSummaryLine(&c,242,31,slot<4?g_CourseNames[slot]:ExtraCourseName(slot),0xe5ebf1,1);
        if((unsigned)model<GAME_CAR_COUNT)snprintf(text,sizeof(text),"%s %s",PortGarageMakerName(model),g_CarNames[model]);
        else snprintf(text,sizeof(text),"CPU RIVAL %02d",model-GAME_CAR_COUNT+1);
        SetupSummaryLine(&c,305,19,text,0xe5ebf1,0);
        snprintf(text,sizeof(text),"Class %d   /   %s",g_GrandPrixClass+1,
                 g_CarTable&&g_CarTable[g_PlayerCarIndex].transmission?"MT":"AT");
        SetupSummaryLine(&c,328,18,text,0xe5ebf1,0);
        if(RaceHasRivals())snprintf(text,sizeof(text),"%d CPU opponents",RACE_CAR_SLOT_COUNT);
        SetupSummaryLine(&c,351,18,g_DuelEnabled?"1 CPU opponent":RaceHasRivals()?text:"No opponents",0xe5ebf1,0);
        if(g_RaceSession.kind==RACE_SESSION_TIME_ATTACK && rulesLaps!=CourseLapCount(g_CourseIndex)){
            snprintf(text,sizeof(text),"Course records require %d laps",CourseLapCount(g_CourseIndex));
            ConsoleText(&c,66,panel.y+panel.h+6,17,panel.w-24,text,0xc3cdd8,0);
        }
    }
    if(s==MENU_SCREEN_CUSTOMIZE){ConsoleRectFill(&c,PortMenuConsoleDrawerRect(),0x101925,250);ConsoleText(&c,925,209,29,277,"CUSTOMIZE",0xe8edf2,1);}
    if(ShopDrawer(s)){
        int engineer=s==MENU_SCREEN_ENGINEER_SHOP;
        ConsoleRect drawer=PortMenuConsoleDrawerRect();
        ConsoleRectFill(&c,drawer,0x404853,255);
        ConsoleRectFill(&c,(ConsoleRect){drawer.x+1,drawer.y+1,drawer.w-2,drawer.h-2},0x101823,248);
        ConsoleText(&c,drawer.x+24,209,29,280,engineer?"ENGINEER SHOP":"CAR SHOP",0xe8edf2,1);
        ConsoleFormatCredits(text,g_PlayerMoney);
        float creditWidth=fminf(122,ConsoleTextWidth(text,18,0));
        if(!engineer)ConsoleText(&c,1202-creditWidth,216,18,creditWidth,text,0xb9c5d2,0);
        if(!engineer && count && rows[0].action==ACT_GAME)
            ConsoleText(&c,925,264,20,277,"No cars on offer.",0xc3cdd8,0);
        if(engineer && g_CarTable && (unsigned)car<GAME_CAR_COUNT){
            ShopPrice price=DisplayPrice(s);
            int grade=g_CarTable[car].modelVariant+1;
            snprintf(text,sizeof(text),"%s  /  GRADE %d",g_CarNames[car],grade);
            ConsoleText(&c,925,261,16,277,text,0xc3cdd8,CONSOLE_TEXT_EYEBROW);
            snprintf(text,sizeof(text),"Upgrade to Grade %d",grade+1);
            ConsoleText(&c,925,292,20,277,price.available?text:"No further upgrade available",0xc3cdd8,0);
            ConsoleFormatCredits(text,price.amount);
            ConsoleRectFill(&c,engineerCost,0x111924,184);
            ConsoleValueRow(&c,engineerCost,"Upgrade cost",0,0);
            const char *amount=price.available?text:"—";
            float width=ConsoleTextWidth(amount,21,0);
            ConsoleText(&c,engineerCost.x+engineerCost.w-18-width,engineerCost.y+13,21,width+1,amount,0xe5ebf0,0);
            if(price.available && g_PlayerMoney<price.amount){
                char shortfall[32];
                ConsoleFormatCredits(shortfall,price.amount-g_PlayerMoney);
                snprintf(text,sizeof(text),"%s more needed",shortfall);
                ConsoleText(&c,925,389,19,277,text,0xe4c3a2,0);
            }
        }
    }
    int selected=(emblemDialog||nameDialog||endPrompt||notice[0])?-1:focus[s];if((s==MENU_SCREEN_TEAM_NAME||s==MENU_SCREEN_PAINT_COLOR||s==MENU_SCREEN_TEAM_LOGO)&&!actionFocus&&!notice[0])selected=-1;
    PaintRows(&c,selected);
    if(canBrowse){
        ConsoleChevron(&c,garageArrows[0],-1,1);
        ConsoleChevron(&c,garageArrows[1],1,1);
    }
    if(s==MENU_SCREEN_RANKING){
        int course=CourseSlot(g_CourseIndex),series=CourseSeries(g_CourseIndex);
        ConsoleText(&c,54,264,29,1172,rankingLap?"LAP RECORDS":"COURSE RECORDS",0xe7edf1,1);
        if(course<COURSE_SLOT_COUNT){
            const RaceRecord *records=rankingLap?g_RankingRecords[series][course]:g_TimeRecords[series][course];
            for(int i=0;i<OVERLAY_RECORD_ROWS;i++){
                char time[16];
                FormatMenuTime(time,records[i].raceTime);
                ConsoleRecordRow(&c,i,records[i].driverName,time);
            }
        }else ConsoleText(&c,72,330,21,1100,"Records are unavailable for this course.",0xc3cdd7,0);
    }
    if(s==MENU_SCREEN_PAINT_COLOR){
        static const char *const channels[]={"Primary","Secondary"};ConsoleChoice(&c,PaintChannelRect(),"Colour",channels,2,paintChannel,0);
        int current=paintChannel?g_CarTable[g_PlayerCarIndex].paintColor2:g_CarTable[g_PlayerCarIndex].paintColor1;
        for(int i=0;i<MENU_PAINT_COLOR_COUNT;i++){Rgb v=g_PaintColorTable[i];ConsoleSwatch(&c,PaintSwatch(i),(unsigned)(v.r<<16)|(unsigned)(v.g<<8)|v.b,i==current,!actionFocus);}
    }
    if(s==MENU_SCREEN_TEAM_NAME){char name[17];for(int i=0;i<g_TeamNameLength&&i<16;i++){int k=g_TeamNameChars[i];name[i]=NameChar(k);name[i+1]=0;}if(!g_TeamNameLength)name[0]=0;ConsoleInput(&c,(ConsoleRect){440,126,748,60},NULL,name,"Enter team name",!actionFocus,!actionFocus);for(int i=0;i<44;i++){char key[8];if(i==10||i==42||i==43)snprintf(key,sizeof(key),"%s",i==10?"SPC":i==42?"DEL":"END");else snprintf(key,sizeof(key),"%c",NameChar(i));ConsoleButton(&c,(ConsoleRect){440+(i%11)*68,206+(i/11)*60,60,43},key,GameMenuCursor==i,0);}}
    if(s==MENU_SCREEN_TEAM_LOGO||s==MENU_SCREEN_LOGO_SAMPLE){
        for(int y=0;y<64;y++)for(int x=0;x<64;x++){unsigned color=g_TeamLogoClut[GetTeamLogoCanvasPixel(&g_TeamLogoCanvas,x,y)];ConsoleRectFill(&c,(ConsoleRect){570+x*5.0f,160+y*5.0f,5,5},LogoRgb(color),255);}
        if(s==MENU_SCREEN_TEAM_LOGO){
            TeamLogo *l=MenuTeamLogo();ConsoleRectFill(&c,(ConsoleRect){570+l->cursorX*5.0f,160+l->cursorY*5.0f,5,5},0xffffff,160);
            ConsoleText(&c,940,153,20,180,"INK",0x99a6b5,0);
            for(int color=1;color<16;color++)ConsoleSwatch(&c,EmblemInkRect(color),LogoRgb(g_TeamLogoClut[color]),color==l->penColor,!actionFocus);
            static const char *const tools[]={"Paint","Erase"};ConsoleChoice(&c,EmblemToolRect(),"Tool",tools,2,emblemTool,0);
        }
    }
    if(s==MENU_SCREEN_BOOTSTRAP)ConsoleText(&c,445,280,34,740,"Preparing game data...",0xdce6ce,1);
    if(PreparationDialog(s,Busy())){
        int busy=Busy();const char *title="Confirm selection";const char *description="Choose an option.";int working=0,refusal=0;
        if(s==MENU_SCREEN_COURSE_SELECT){
            switch(busy){
            case COURSE_SELECT_SAVE_PROMPT:title="Save before racing?";description="Save Grand Prix progress or continue to the race.";break;
            case COURSE_SELECT_CLASS_PROMPT:title="Select class";description="Choose a championship class.";break;
            case COURSE_SELECT_SAVE_DISMISSED:title="Returning to course selection...";working=1;break;
            case COURSE_SELECT_SAVE_COUNTDOWN:title=MenuCourseSelect()->modalCursor?"Opening save slots...":"Preparing race...";working=1;break;
            case COURSE_SELECT_CLASS_CHANGE:
                snprintf(text,sizeof(text),"Changing to Class %d...",MenuCourseSelect()->modalCursor+1);
                title=text;working=1;break;
            }
        }
        if(s==MENU_SCREEN_CAR_SELECT){title=busy==-1?"CAR SHOP UNAVAILABLE":"UPGRADE UNAVAILABLE";description=busy==-1?"No cars are on offer.":"No upgrade for this car in the current class.";refusal=1;}
        char upgradeReason[96];
        if(s==MENU_SCREEN_CAR_SELECT && busy==-2 && g_CarModelAsset && g_CarTable &&
           (unsigned)g_PlayerCarIndex<GAME_CAR_COUNT){
            int grade=g_CarTable[g_PlayerCarIndex].modelVariant+1;
            if(!g_CarModelAsset->upgradesAvailable){
                snprintf(upgradeReason,sizeof(upgradeReason),"%s is at its final grade (Grade %d).",g_CarNames[g_PlayerCarIndex],grade);
                description=upgradeReason;
            }else if(g_RaceProgress){
                int required=GetCarUnlockLevel(g_PlayerCarIndex);
                if(required>g_RaceProgress->maxClassReached){
                    snprintf(upgradeReason,sizeof(upgradeReason),"Reach Class %d to upgrade this car to Grade %d.",required+1,grade+1);
                    description=upgradeReason;
                }
            }
        }
        if(s==MENU_SCREEN_CAR_SELECT){
            ConsoleDialogBackdrop(&c,MenuDialogRect());
            ConsoleText(&c,433,273,34,414,title,0xeaf0f6,1);
            ConsoleText(&c,433,327,20,414,description,0xc3cdd7,0);
            ConsoleDialogButton(&c,DialogButton(0),"Back",1,1);
            return 1;
        }
        if(s==MENU_SCREEN_CAR_SHOP){title=busy==CAR_SHOP_NO_FUNDS?"Not enough credits":busy==CAR_SHOP_SALE_COUNTDOWN?"Completing purchase...":"Buy this car?";refusal=busy==CAR_SHOP_NO_FUNDS;working=busy==CAR_SHOP_SALE_COUNTDOWN;}
        if(s==MENU_SCREEN_ENGINEER_SHOP){title=busy==ENGINEER_SHOP_NO_FUNDS?"Upgrade unavailable":busy==ENGINEER_SHOP_TUNE_UP_COUNTDOWN?"Upgrading car...":"Upgrade this car?";refusal=busy==ENGINEER_SHOP_NO_FUNDS;working=busy==ENGINEER_SHOP_TUNE_UP_COUNTDOWN;description=refusal?"Check your credits and this car's maximum grade.":"The selected upgrade is permanent.";}
        if(ShopDrawer(s)){
            int upgrade=s==MENU_SCREEN_ENGINEER_SHOP;
            char heading[96],detail[96],priceText[32],balance[32];
            ShopPrice price=DisplayPrice(s);
            int model=upgrade?g_PlayerCarIndex:MenuCarBrowse()->cursor;
            if(refusal && !price.available)description="No purchase is available for this model and grade.";
            if(!working && g_CarTable && (unsigned)model<GAME_CAR_COUNT && price.available){
                ConsoleFormatCredits(priceText,price.amount);
                if(refusal)snprintf(heading,sizeof(heading),"%s",title);
                else if(upgrade)snprintf(heading,sizeof(heading),"Upgrade to Grade %d?",g_CarTable[model].modelVariant+2);
                else snprintf(heading,sizeof(heading),"Buy %s?",g_CarNames[model]);
                if(refusal)snprintf(detail,sizeof(detail),"%s  /  %s",g_CarNames[model],priceText);
                else if(upgrade)snprintf(detail,sizeof(detail),"Upgrade %s for %s?",g_CarNames[model],priceText);
                else snprintf(detail,sizeof(detail),"%s will be deducted.",priceText);
                title=heading;description=detail;
            }
            int shortfall=g_PlayerMoney<price.amount;
            ConsoleFormatCredits(balance,shortfall?price.amount-g_PlayerMoney:g_PlayerMoney-price.amount);
            ConsoleDialogBackdrop(&c,MenuDialogRect());
            char upper[96];
            snprintf(upper,sizeof(upper),"%s",title);
            for(char *p=upper;*p;p++)*p=(char)toupper((unsigned char)*p);
            ConsoleText(&c,433,273,34,414,upper,0xeaf0f6,1);
            if(!working)ConsoleText(&c,433,327,20,414,description,0xc3cdd7,0);
            if(!working && price.available && (shortfall || !refusal)){
                snprintf(text,sizeof(text),"%s: %s",shortfall?"Credits needed":"Balance after purchase",balance);
                ConsoleText(&c,433,350,20,414,text,0xc3cdd7,0);
            }
            int choice=upgrade?MenuEngineerShop()->modalCursor:MenuCarShop()->modalCursor;
            if(!working){
                ConsoleDialogButton(&c,DialogButton(0),refusal?"Back":"Cancel",refusal,refusal||!choice);
                if(!refusal)ConsoleDialogButton(&c,DialogButton(1),upgrade?"Upgrade":"Buy Car",1,choice!=0);
            }
            return 1;
        }
        ConsoleRectFill(&c,(ConsoleRect){0,0,1280,720},0x040910,105);
        ConsoleRectFill(&c,MenuDialogRect(),0x141f2c,255);
        ConsoleText(&c,432,274,32,416,title,0xeaf0f6,1);
        if(!working){
            int classPrompt=s==MENU_SCREEN_COURSE_SELECT && busy==COURSE_SELECT_CLASS_PROMPT;
            ConsoleText(&c,432,classPrompt?313:328,21,416,description,0xc3cdd7,0);
            if(classPrompt){
                for(int i=0;i<=MaxClass();i++){
                    char label[8];snprintf(label,sizeof(label),"%d",i+1);
                    ConsoleButton(&c,DialogClassCell(i),label,i==MenuCourseSelect()->modalCursor,0);
                }
            }
            int save=s==MENU_SCREEN_COURSE_SELECT && busy==COURSE_SELECT_SAVE_PROMPT;
            ConsoleButton(&c,DialogButton(0),refusal?"Back":save?"Skip Save":"Cancel",
                          refusal || (save && !MenuCourseSelect()->modalCursor),0);
            if(!refusal)ConsolePrimaryButton(&c,DialogButton(1),save?"Save":"Apply",
                                             classPrompt || MenuCourseSelect()->modalCursor!=0);
        }
    }
    if(emblemDialog){
        ConsoleDialogBackdrop(&c,PortMenuConsoleDialogBounds());
        ConsoleText(&c,433,266,34,414,"TEAM EMBLEM",0xeaf0f6,1);
        ConsoleText(&c,433,311,19,414,"Select a starting design.",0xc3cdd7,0);
        if(emblemFocus<EMBLEM_PRESETS)ConsoleFocusRing(&c,EmblemControl(emblemFocus));
        for(int i=0;i<EMBLEM_PRESETS;i++){
            ConsoleRect r=EmblemControl(i);
            PaintSelectionCell(&c,r,emblemLabels[i],i==emblemChoice);
        }
        ConsoleDialogButton(&c,EmblemControl(EMBLEM_CANCEL),"Cancel",0,emblemFocus==EMBLEM_CANCEL);
        ConsoleDialogButton(&c,EmblemControl(EMBLEM_APPLY),"Apply",1,emblemFocus==EMBLEM_APPLY);
    }
    if(nameDialog){
        char name[MENU_TEAM_NAME_MAX_LENGTH+1]={0};
        for(int i=0;i<g_TeamNameLength && i<MENU_TEAM_NAME_MAX_LENGTH;i++)name[i]=NameChar(g_TeamNameChars[i]);
        ConsoleDialogBackdrop(&c,MenuNameDialogRect());
        ConsoleText(&c,433,264,34,414,"TEAM NAME",0xeaf0f6,1);
        if(nameFocus==NAME_FIELD)ConsoleFocusRing(&c,nameField);
        ConsoleInput(&c,nameField,NULL,name,"Enter team name",nameFocus==NAME_FIELD,nameFocus==NAME_FIELD?(nameSelection?2:1):0);
        ConsoleDialogButton(&c,DialogButton(0),"Cancel",0,nameFocus==NAME_CANCEL);
        ConsoleDialogButton(&c,DialogButton(1),"Apply",1,nameFocus==NAME_APPLY);
    }
    if(endPrompt || notice[0]){
        const char *title="RACE SETUP",*detail=notice;
        if(endPrompt==2){
            snprintf(text,sizeof(text),"CHANGE TO CLASS %d?",pendingClass+1);
            title=text;
            detail="Current series progress will reset.";
        }else if(endPrompt){
            title=g_SeriesSelection?"LEAVE EXTRA GRAND PRIX?":"LEAVE GRAND PRIX?";
            detail="Return to the main menu.";
        }
        BuildRows();
        ConsoleConfirmation(&c,title,detail,rows[0].label,count>1?rows[1].label:NULL,endChoice);
    }
    return 1;
}

int PortMenuConsoleNameActive(void){return PortMenuConsoleActive()&&(nameDialog||Screen()==MENU_SCREEN_TEAM_NAME);}
void PortMenuConsoleText(const char *text){
    if(!PortMenuConsoleNameActive() || !text)return;
    for(const unsigned char *p=(const unsigned char *)text;*p;p++){
        if(*p=='\n'){textSaveRequested=1;break;}
        if(nameDialog && (*p=='\t' || *p=='\v')){nameFocus=(nameFocus+(*p=='\t'?1:2))%3;continue;}
        if(nameDialog && *p==1){nameFocus=NAME_FIELD;nameSelection=1;continue;}
        if(nameDialog && nameFocus!=NAME_FIELD)continue;
        unsigned char ch=(*p>='a' && *p<='z')?*p-'a'+'A':*p;
        const char *match=strchr(nameAlphabet,ch);
        int key=match?(int)(match-nameAlphabet):-1;
        if(key<0 && *p!='\b')continue;
        if(nameSelection && nameDialog){g_TeamNameLength=0;nameSelection=0;}
        if(*p=='\b'){
            if(g_TeamNameLength)g_TeamNameChars[--g_TeamNameLength]=0;
        }else if(g_TeamNameLength<MENU_TEAM_NAME_MAX_LENGTH)
            g_TeamNameChars[g_TeamNameLength++]=(u8)key;
    }
    revision++;
}
