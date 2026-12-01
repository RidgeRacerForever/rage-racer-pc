/* Drive the native menu against game-shaped state. Asset, sound and raster
 * boundaries are inert; cancellation must preserve the real save structures. */
#include "../../src/port/menu_console.c"
static uint64_t nowMs;
static void UpdateMenu(void){PortMenuConsoleBeforeUpdate(nowMs);}
static MenuRuntime runtime;
static int cdTrack,cdStarts,cdStops,menuVolume=100,discAudio=1;
s32 BgmCdTrack(s32 track){return track+3;}
int Psyz_CdGetTrackSector(int track){return discAudio?track*1000:-1;}
void RequestCdTrack(s32 track){cdTrack=track;}
void StartCdAudio(void){cdStarts++;}
void PauseCdAudio(void){cdStops++;}
void SetSequenceVolume(s32 volume){menuVolume=volume;}
void RefreshSequenceVolumeScale(void){menuVolume=100;}
s32 g_CarSwapFromIndex,g_CarSwapToIndex=-1,g_MenuViewAngle,g_MenuViewAngleTarget,g_BgmSelection,g_BgmTrackCount=3;
char *g_BgmTrackNames[]={"Shuffle","Track 1","Track 2","Track 3"};
s32 ClampBgmTrackCount(s32 n){return n;}
s32 WrapRoundBgmSelection(s32 n,s32 count){return (n+count+1)%(count+1);}
s32 CustomRaceModelCount(s32 cls){(void)cls;return GAME_CAR_COUNT;}
s32 CustomRacePreviewCar(s32 n){return n;}
s16 g_ExtraGrandPrixUnlocked;
s32 g_MaxClassReached[GRAND_PRIX_SERIES_COUNT];
void MenuSpinToCar(s32 *shown,s32 from,s32 to,s32 target){g_CarSwapFromIndex=from;(void)target;*shown=to;g_CarSwapToIndex=to;}
CarMaker GetCarMaker(s32 model){(void)model;return CAR_MAKER_AGE;}
static int orbitYaw;
void OrbitMenuCar(int yaw){orbitYaw+=yaw;}
static int openedCourse=-1,openedReverse;
static const char *openedMode;
void PortGraphicsOverlayOpenRecords(int course,int reverse,const char *mode){
    openedCourse=course;openedReverse=reverse;openedMode=mode;
}
void PortGraphicsOverlayOpenControls(void){}
static int s_choiceHit=-1;
int PortMenuAnimationTicks(void){return 1;}
static CarShop shop;
static CarModelAsset asset;
static CarEntry cars[GAME_CAR_COUNT];
static GameRaceProgress progress;
s32 g_SceneId,g_GrandPrixClass,g_CourseIndex,g_PlayerCarIndex,g_PlayerMoney;
s16 g_GrandPrixMode,g_SeriesSelection,g_RacePhase;
s32 g_DuelEnabled,g_UiScriptProgress,g_UiScriptProgress2,g_MenuViewOffset,g_MenuViewOffsetTarget,g_MenuOverlayPattern,GameMenuBusy,GameMenuCursor,GameMenuCursorAnim;
u16 g_PadPressed,g_PadPressedRepeat,g_PadHeld;
RaceSession g_RaceSession;
GameRaceProgress *g_RaceProgress=&progress;
CourseProgressState *g_CourseProgress;
CarEntry *g_CarTable=cars,g_TimeAttackCars[GAME_CAR_COUNT];
CarModelAsset *g_CarModelAsset=&asset;
TeamLogoCanvas g_TeamLogoCanvas;
u16 g_TeamLogoClut[16];
u8 g_TeamNameChars[16],g_TeamNameLength;
Rect g_TeamLogoRect;
Rgb g_PaintColorTable[MENU_PAINT_COLOR_COUNT];
ScoreRecord g_ClassRecords[CLASS_RECORD_COUNT];
s32 g_CarPriceTable[CAR_PRICE_COUNT],g_CarTuneUpPriceTable[CAR_TUNE_UP_PRICE_COUNT];
RaceRecord g_RankingRecords[2][4][5],g_TimeRecords[2][4][5];
const char *g_NativeCarNames[GAME_CAR_COUNT];
char *g_CourseNames[4];
const MenuRuntime *MenuRuntimeCurrent(void){return &runtime;}
void MenuActivateScreen(s32 screen){runtime.activeScreen=screen;}
s32 MenuRuntimeScreenState(s32 screen){return runtime.screenState[screen];}
void MenuRuntimeSetScreenState(s32 screen,s32 state){runtime.screenState[screen]=state;}
CarBrowse *MenuCarBrowse(void){return &runtime.carBrowse;}
CarSelect *MenuCarSelect(void){return &runtime.carSelect;}
CourseSelectScreen *MenuCourseSelect(void){return &runtime.courseSelect;}
EngineerShop *MenuEngineerShop(void){return &runtime.engineerShop;}
CarSpecGraph *MenuCarSpecGraph(void){return &runtime.carSpecGraph;}
TeamLogo *MenuTeamLogo(void){return &runtime.teamLogo;}
TeamName *MenuTeamName(void){return &runtime.teamName;}
LogoSample *MenuLogoSample(void){return &runtime.logoSample;}
CarShop *MenuCarShop(void){return &shop;}
void ExitRaceScene(s32 scene){g_SceneId=scene;}
void ApplyCustomRaceSelection(void){}
s32 RandomIndex(s32 count){return count?0:0;}
static int soundCueCount;
void PlaySoundCue(s32 cue){(void)cue;soundCueCount++;}
void UploadTeamLogoClut(void){}
void UploadTeamNameTexture(const u8 *name,s32 length){(void)name;(void)length;}
void SetPrimaryBodyColor(s32 color){(void)color;}
void SetSecondaryBodyColor(s32 color){(void)color;}
s32 IsCarOnOffer(s32 index){return (unsigned)index<GAME_CAR_COUNT && !cars[index].enabled;}
s32 GetOwnedCarAssetIndex(s32 model){return model;}
void ComposeSampleTeamLogo(TeamLogo *logo,s32 character,s32 background){(void)logo;(void)character;(void)background;}
void FormatMenuTime(char *dst,s32 time){snprintf(dst,32,"%d",time);}
MainMenuState PortMainMenuState(void){return (MainMenuState){0};}
MainMenuRect MainMenuRow(int w,int h,int item,int unlocked){(void)w;(void)h;(void)item;(void)unlocked;return (MainMenuRect){0};}
void PortMainMenuPointer(int w,int h,float x,float y,int click){(void)w;(void)h;(void)x;(void)y;(void)click;}
#undef LoadImage
int LoadImage(RECT *rect,u_long *pixels){(void)rect;(void)pixels;return 0;}
int ConsoleContains(ConsoleRect r,float x,float y){return x>=r.x&&x<r.x+r.w&&y>=r.y&&y<r.y+r.h;}
int ConsoleBeginShowroom(ConsoleCanvas *c,OverlaySurface *s){return ConsoleBegin(c,s);}
int ConsoleBegin(ConsoleCanvas *c,OverlaySurface *s){(void)c;(void)s;return 0;}
float ConsoleTextWidth(const char *s,float size,int display){(void)display;return strlen(s)*size*.5f;}
void ConsoleText(ConsoleCanvas *c,float x,float y,float z,float w,const char *s,unsigned color,int display){(void)c;(void)x;(void)y;(void)z;(void)w;(void)s;(void)color;(void)display;}
void ConsoleCourseMap(ConsoleCanvas *c,int course,int raceClass){(void)c;(void)course;(void)raceClass;}
void ConsoleStudioWindow(ConsoleCanvas *c,ConsoleRect r){(void)c;(void)r;}
void ConsoleCarRatings(ConsoleCanvas *c,const int ratings[4]){(void)c;(void)ratings;}
void ConsoleStudioWireframe(ConsoleCanvas *c){(void)c;}
void ConsolePrimaryButton(ConsoleCanvas *c,ConsoleRect r,const char *s,int focused){(void)c;(void)r;(void)s;(void)focused;}
void ConsoleButton(ConsoleCanvas *c,ConsoleRect r,const char *s,int selected,int title){(void)c;(void)r;(void)s;(void)selected;(void)title;}
void ConsoleValueRow(ConsoleCanvas *c,ConsoleRect r,const char *s,int f,int a){(void)c;(void)r;(void)s;(void)f;(void)a;}
void ConsoleValue(ConsoleCanvas *c,ConsoleRect r,const char *label,const char *value,int selected,int adjustable,float fraction){(void)c;(void)r;(void)label;(void)value;(void)selected;(void)adjustable;(void)fraction;}
void ConsoleInput(ConsoleCanvas *c,ConsoleRect r,const char *l,const char *v,const char *p,int f,int e){(void)c;(void)r;(void)l;(void)v;(void)p;(void)f;(void)e;}
void ConsoleRoundSwatch(ConsoleCanvas *c,ConsoleRect r,unsigned rgb,int selected){(void)c;(void)r;(void)rgb;(void)selected;}
void ConsoleSwatch(ConsoleCanvas *c,ConsoleRect r,unsigned rgb,int v,int f){(void)c;(void)r;(void)rgb;(void)v;(void)f;}
void ConsoleChevron(ConsoleCanvas *c,ConsoleRect r,int d,int s){(void)c;(void)r;(void)d;(void)s;}
void ConsoleChoice(ConsoleCanvas *c,ConsoleRect r,const char *label,const char *const *names,int n,int value,int focused){(void)c;(void)r;(void)label;(void)names;(void)n;(void)value;(void)focused;}
int ConsoleChoiceHit(ConsoleRect r,int n,float x,float y){(void)n;return ConsoleContains(r,x,y)?s_choiceHit:-1;}
int ConsoleSelectorDirection(ConsoleRect r,float x,float y){(void)r;(void)x;(void)y;return 1;}
void ConsoleRecordRow(ConsoleCanvas *c,int i,const char *driver,const char *time){(void)c;(void)i;(void)driver;(void)time;}
void ConsoleRectFill(ConsoleCanvas *c,ConsoleRect r,unsigned color,int alpha){(void)c;(void)r;(void)color;(void)alpha;}
void ConsoleFormatCredits(char out[32],unsigned credits){snprintf(out,32,"Cr. %u",credits);}
void ConsoleFrame(ConsoleCanvas *c,const char *title,const char *mode,const char *help){(void)c;(void)title;(void)mode;(void)help;}
void ConsoleArtwork(ConsoleCanvas *c,ConsoleRect r,int id,float alpha){(void)c;(void)r;(void)id;(void)alpha;}
void ConsoleAward(ConsoleCanvas *c,ConsoleRect r,int p,float t){(void)c;(void)r;(void)p;(void)t;}
void ConsoleEconomy(ConsoleCanvas *c,ConsoleRect r,int m,int p,int a,float t){(void)c;(void)r;(void)m;(void)p;(void)a;(void)t;}
void ConsoleCollection(ConsoleCanvas *c,ConsoleRect r,int n,int t){(void)c;(void)r;(void)n;(void)t;}
void ConsoleEngine(ConsoleCanvas *c,ConsoleRect r,int p,int pr,int t,int tf,int tr){(void)c;(void)r;(void)p;(void)pr;(void)t;(void)tf;(void)tr;}
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);return 1;}}while(0)
static void Frame(int screen){runtime.activeScreen=screen;g_SceneId=GAME_SCENE_MENU;g_PadPressed=g_PadHeld=g_PadPressedRepeat=0;UpdateMenu();}
static void Click(float x,float y){PortMenuConsolePointer(x,y,1);UpdateMenu();g_PadPressed=g_PadHeld=g_PadPressedRepeat=0;}
static void Reset(void){memset(&runtime,0,sizeof(runtime));runtime.teamLogo.penColor=1;memset(cars,0,sizeof(cars));memset(g_TimeAttackCars,0,sizeof(g_TimeAttackCars));memset(&g_TeamLogoCanvas,0,sizeof(g_TeamLogoCanvas));memset(g_TeamNameChars,0,16);memset(focus,0,sizeof(focus));lastScreen=-1;setupTab=0;requestedCar=-1;tabRequest=-1;g_CarSwapToIndex=-1;paintChannel=emblemTool=0;s_choiceHit=-1;transaction=0;editorSnapshotScreen=-1;endPrompt=0;notice[0]=0;queued=-1;g_PlayerCarIndex=0;g_GrandPrixMode=1;g_RaceSession=(RaceSession){0};g_GrandPrixClass=1;g_CourseIndex=0;g_PlayerMoney=500;progress.maxClassReached=3;cars[0]=(CarEntry){.paintColor1=1,.paintColor2=3,.enabled=1};g_TimeAttackCars[0]=cars[0];g_TeamNameChars[0]=24;g_TeamNameLength=1;asset.transmissionAvailable=1;GameMenuBusy=0;Frame(MENU_SCREEN_CUSTOMIZE);}
static void ActionClick(int action,int argument){BuildRows();for(int i=0;i<count;i++)if(rows[i].action==action&&rows[i].argument==argument){ConsoleRect r=rows[i].rect;Click(r.x+15,r.y+15);return;}fprintf(stderr,"missing action %d/%d\n",action,argument);}
int main(void){
    {
        OverlayCourseRecords records;
        for(int course=0;course<4;course++)g_CourseNames[course]="Test course";
        g_CourseNames[2]="LAKESIDE GATE";
        memcpy(g_RankingRecords[1][2][4].driverName,"RACER123",8);
        g_RankingRecords[1][2][4].raceTime=54321;
        g_TimeRecords[0][2][4].raceTime=123456;
        PortMenuConsoleReadRecords(&records);
        CHECK(!strcmp(records.courses[2],"Lakeside Gate"));
        CHECK(!strcmp(records.rows[1][1][2][4].driver,"RACER123"));
        CHECK(!strcmp(records.rows[1][1][2][4].time,"54321"));
        CHECK(!strcmp(records.rows[0][0][2][4].time,"123456"));
        CHECK(!strcmp(records.rows[1][0][2][4].time,"0"));
    }
    Reset();g_RaceSession.kind=RACE_SESSION_TIME_ATTACK;g_GrandPrixMode=0;
    Frame(MENU_SCREEN_CAR_SELECT);SwitchSection(2);BuildRows();
    int lapRow=-1,reverseRow=-1;
    for(int i=0;i<count;i++){
        CHECK(rows[i].action!=ACT_RIVALS);
        if(rows[i].action==ACT_LAPS)lapRow=i;
        if(rows[i].action==ACT_REVERSE)reverseRow=i;
    }
    CHECK(lapRow>=0 && reverseRow>=0);
    Activate(&rows[lapRow],1);CHECK(RaceConfiguredLapCount(0)==4);
    ConsoleRect laps=rows[lapRow].rect,plus=SetupActionButton(laps,1),minus=SetupActionButton(laps,-1);
    Click(laps.x+20,laps.y+20);CHECK(RaceConfiguredLapCount(0)==4);
    Click(minus.x+20,minus.y+20);CHECK(RaceConfiguredLapCount(0)==3);
    for(int i=0;i<4;i++)Click(plus.x+20,plus.y+20);
    CHECK(RaceConfiguredLapCount(0)==1);
    g_PadPressed=PAD_LEFT;UpdateMenu();CHECK(RaceConfiguredLapCount(0)==6);
    int places[11],wins[11];
    g_ClassRecords[5]=(ScoreRecord){2,0};g_ClassRecords[6]=(ScoreRecord){3,0};
    g_ClassRecords[10]=(ScoreRecord){1,4};
    g_ExtraGrandPrixUnlocked=0;
    CHECK(PortMenuConsoleTrophies(places,wins)==5);
    Activate(&rows[reverseRow],1);CHECK(g_CourseIndex==0 && FixedSetting(ACT_REVERSE));
    g_ExtraGrandPrixUnlocked=1;
    CHECK(PortMenuConsoleTrophies(places,wins)==11 && places[5]==3 && places[9]==1 && wins[9]==4 && places[10]==2);
    Activate(&rows[reverseRow],1);CHECK(g_CourseIndex==4 && !FixedSetting(ACT_REVERSE));
    Frame(MENU_SCREEN_COURSE_SELECT);
    BuildRows();
    int courses=0;
    for(int i=0;i<count;i++){
        CHECK(rows[i].action!=ACT_COURSE_PAGE);
        if(rows[i].action==ACT_COURSE)CHECK(rows[i].argument==4+courses++);
    }
    CHECK(courses==3);
    Click(CourseClassCell(5).x+8,courseClasses.y+8);
    CHECK(g_GrandPrixClass==5 && !endPrompt && progress.maxClassReached==3);
    CHECK(CourseStep(6,1)==7);
    ActionClick(ACT_COURSE,7);
    ActionClick(ACT_RANK,0);
    CHECK(openedCourse==3 && openedReverse==1 && !strcmp(openedMode,"Time Attack"));
    int courseCues=soundCueCount;
    g_PadPressed=PAD_LEFT;UpdateMenu();CHECK(g_CourseIndex==7 && rows[focus[Screen()]].action==ACT_RANK && soundCueCount==courseCues);
    g_PadPressed=PAD_CONFIRM;UpdateMenu();CHECK(openedCourse==3 && openedReverse==1);
    g_PadPressed=PAD_RIGHT;UpdateMenu();
    CHECK(Screen()==MENU_SCREEN_COURSE_SELECT && !GameMenuBusy && g_CourseIndex==7);
    Click(CourseClassCell(1).x+8,courseClasses.y+8);
    CHECK(g_GrandPrixClass==1 && g_CourseIndex==4 && CourseStep(6,1)<0);
    CHECK(rows[focus[Screen()]].action==ACT_CLASS);
    focus[Screen()]=0;
    g_PadHeld=g_PadPressedRepeat=PAD_LEFT;UpdateMenu();
    CHECK(g_CourseIndex==4 && !g_PadHeld && !g_PadPressedRepeat);
    g_PadHeld=g_PadPressedRepeat=PAD_RIGHT;UpdateMenu();
    CHECK(g_CourseIndex==4 && MenuCourseSelect()->displayedCourse==4);
    g_PadHeld=g_PadPressedRepeat=PAD_RIGHT;UpdateMenu();
    CHECK(g_CourseIndex==4 && MenuCourseSelect()->displayedCourse==4);
    Frame(MENU_SCREEN_CAR_SELECT);SwitchSection(2);BuildRows();
    Activate(&rows[reverseRow],-1);CHECK(g_CourseIndex==0);
    g_ExtraGrandPrixUnlocked=0;
    Reset();g_RaceSession.kind=RACE_SESSION_CUSTOM;g_GrandPrixMode=0;
    Frame(MENU_SCREEN_CAR_SELECT);SwitchSection(2);BuildRows();
    int gearRow=-1;
    for(int i=0;i<count;i++)if(rows[i].action==ACT_GEAR)gearRow=i;
    CHECK(gearRow>=0 && focus[Screen()]==gearRow);
    for(int i=0;i<2;i++){g_PadPressed=PAD_RIGHT;UpdateMenu();}
    CHECK(cars[0].transmission==1 && g_TimeAttackCars[0].transmission==0);
    asset.transmissionAvailable=0;
    const char *const *gearNames;int gear;
    CHECK(RowChoices(&rows[gearRow],&gearNames,&gear)==1);
    CHECK(StepFocus(gearRow-1,1)!=gearRow);
    SwitchSection(1);SwitchSection(2);BuildRows();
    CHECK(rows[focus[Screen()]].action==ACT_TIRES);
    g_PadPressed=PAD_UP;UpdateMenu();CHECK(rows[focus[Screen()]].primary);
    SetTirePosition(0);CHECK(cars[0].tireCompound==4 && g_TimeAttackCars[0].tireCompound==0);
    g_RaceSession.customLaps=99;InitRules();CHECK(rulesLaps==CourseLapCount(g_CourseIndex));
    Reset();Frame(MENU_SCREEN_COURSE_SELECT);
    PortMenuConsolePointer(1070,670,0);
    g_PadPressed=g_PadHeld=g_PadPressedRepeat=PAD_CIRCLE;
    PortMenuConsoleMapPad();UpdateMenu();
    CHECK(endPrompt==1 && tabRequest==-1);
    g_PadPressed=PAD_RIGHT;UpdateMenu();CHECK(endChoice==1);
    g_PadPressed=PAD_CIRCLE;PortMenuConsoleMapPad();UpdateMenu();
    CHECK(!endPrompt && g_SceneId==GAME_SCENE_MENU);
    PortMenuConsoleBack();UpdateMenu();
    Click(746,403);CHECK(!endPrompt && g_SceneId==GAME_SCENE_ENTER_FRONTEND);
    Reset();Frame(MENU_SCREEN_COURSE_SELECT);g_GrandPrixMode=0;g_RaceSession.kind=RACE_SESSION_TIME_ATTACK;
    PortMenuConsoleBack();UpdateMenu();CHECK(!endPrompt && g_SceneId==GAME_SCENE_ENTER_FRONTEND);
    Reset();Frame(MENU_SCREEN_CAR_SHOP);
    shop.purchaseCompleted=1;
    Frame(MENU_SCREEN_CAR_SELECT);
    CHECK(receiptUntilMs && strstr(purchaseReceipt,"added to your garage") && !shop.purchaseCompleted);
    CHECK(!PortMenuConsoleDialogActive());
    nowMs+=2099;Frame(MENU_SCREEN_CAR_SELECT);
    CHECK(receiptUntilMs);
    nowMs++;Frame(MENU_SCREEN_CAR_SELECT);
    CHECK(!receiptUntilMs);
    Frame(MENU_SCREEN_ENGINEER_SHOP);
    MenuEngineerShop()->purchaseCompleted=1;cars[0].modelVariant=1;
    Frame(MENU_SCREEN_CAR_SELECT);
    CHECK(receiptUntilMs && strstr(purchaseReceipt,"Grade 2") && !MenuEngineerShop()->purchaseCompleted);
    Reset();Frame(MENU_SCREEN_CAR_SHOP);GameMenuBusy=CAR_SHOP_BUY_PROMPT;

    shop.modalCursor=1;
    g_PadPressed=g_PadHeld=g_PadPressedRepeat=PAD_CIRCLE|PAD_CROSS;
    PortMenuConsoleMapPad();UpdateMenu();
    CHECK(g_PadPressed==PAD_TRIANGLE && g_PadHeld==PAD_TRIANGLE && g_PadPressedRepeat==PAD_TRIANGLE);
    g_PadPressed=PAD_CROSS;PortMenuConsoleMapPad();UpdateMenu();
    CHECK(g_PadPressed==PAD_CROSS);
    Reset();g_CourseIndex=EXTRA_COURSE_SLOT_BASE;Frame(MENU_SCREEN_RANKING);
    BuildRows();CHECK(count==1 && rows[0].action==ACT_CANCEL);
    ActionClick(ACT_CANCEL,0);CHECK(Screen()==MENU_SCREEN_COURSE_SELECT && g_CourseIndex==EXTRA_COURSE_SLOT_BASE);
    Reset();g_RaceSession.kind=RACE_SESSION_CUSTOM;g_GrandPrixMode=0;
    g_RaceSession.extraCourseMask=3;Frame(MENU_SCREEN_COURSE_SELECT);
    CHECK(CourseStep(2,1)==EXTRA_COURSE_SLOT_BASE);
    ActionClick(ACT_COURSE_PAGE,1);ActionClick(ACT_COURSE,EXTRA_COURSE_SLOT_BASE+1);
    CHECK(g_CourseIndex==EXTRA_COURSE_SLOT_BASE+1 && g_RaceSession.course==g_CourseIndex);
    g_CourseIndex=4;Frame(MENU_SCREEN_COURSE_SELECT);BuildRows();
    for(int i=0;i<count;i++)if(rows[i].action==ACT_COURSE)CHECK(CourseSeries(rows[i].argument)==1);
    g_PadHeld=g_PadPressedRepeat=PAD_LEFT;UpdateMenu();
    CHECK(g_CourseIndex==4 && !g_PadHeld && !g_PadPressedRepeat);
    Reset();Frame(MENU_SCREEN_COURSE_SELECT);progress.maxClassReached=0;
    g_PadPressed=PAD_DOWN;UpdateMenu();
    g_PadPressed=PAD_DOWN;UpdateMenu();
    CHECK(rows[focus[Screen()]].action==ACT_COURSE && rows[focus[Screen()]].argument==1);
    g_PadPressed=PAD_CONFIRM;UpdateMenu();
    CHECK(g_CourseIndex==1 && MenuCourseSelect()->displayedCourse==1 && focus[Screen()]==0);
    g_PadPressed=PAD_CONFIRM;UpdateMenu();
    CHECK(tabRequest==1);
    g_PadPressed=0;UpdateMenu();
    CHECK(MenuCourseSelect()->option==COURSE_SELECT_OPTION_CAR_SELECT && (g_PadPressed&PAD_CONFIRM));
    Reset();Frame(MENU_SCREEN_COURSE_SELECT);
    ConsoleRect secondCourse = CourseChoiceRect(1);
    ConsoleRect chooseCar = rows[0].rect;
    courseCues=soundCueCount;
    PortMenuConsolePointer(secondCourse.x+8,secondCourse.y+8,0);UpdateMenu();
    CHECK(rows[focus[Screen()]].argument==1 && g_CourseIndex==0 && soundCueCount==courseCues);
    PortMenuConsolePointer(secondCourse.x+8,secondCourse.y+8,1);
    PortMenuConsolePointer(chooseCar.x+8,chooseCar.y+8,0);
    UpdateMenu();
    CHECK(g_CourseIndex==1 && MenuCourseSelect()->displayedCourse==1 && tabRequest==-1);
    PortMenuConsolePointer(chooseCar.x+8,chooseCar.y+8,1);
    PortMenuConsolePointer(secondCourse.x+8,secondCourse.y+8,0);
    UpdateMenu();
    CHECK(tabRequest==1);
    Reset();Frame(MENU_SCREEN_CAR_SELECT);
    g_RaceSession.kind=RACE_SESSION_CUSTOM;
    g_CourseIndex=EXTRA_COURSE_SLOT_BASE+3;
    SwitchSection(2);
    s_choiceHit=1;ActionClick(ACT_REVERSE,0);
    CHECK(g_CourseIndex==EXTRA_COURSE_SLOT_BASE+3+EXTRA_COURSE_SLOT_COUNT &&
          g_RaceSession.course==g_CourseIndex && MenuCourseSelect()->displayedCourse==g_CourseIndex);
    s_choiceHit=0;ActionClick(ACT_REVERSE,0);
    CHECK(g_CourseIndex==EXTRA_COURSE_SLOT_BASE+3 && !rulesReverse);
    g_SceneId=GAME_SCENE_RACE;PortMenuConsoleRaceAction(PAUSE_ACTION_MAIN);CHECK(g_SceneId==GAME_SCENE_ENTER_FRONTEND);
    Reset();Frame(MENU_SCREEN_CAR_SELECT);
    PortMenuConsoleCycleSection(1);UpdateMenu();CHECK(setupTab);
    PortMenuConsoleCycleSection(-1);UpdateMenu();CHECK(!setupTab);
    Frame(MENU_SCREEN_CUSTOMIZE);PortMenuConsoleCycleSection(1);CHECK(Screen()==MENU_SCREEN_CAR_SELECT && tabRequest==2);
    UpdateMenu();CHECK(setupTab && tabRequest==-1);
    Reset();Frame(MENU_SCREEN_ENGINEER_SHOP);g_PadPressed=PAD_L1;UpdateMenu();
    CHECK(shopExitTab==0 && pendingBack && !g_PadPressed);
    UpdateMenu();CHECK(g_PadPressed&PAD_CANCEL);
    Frame(MENU_SCREEN_CAR_SELECT);CHECK(shopExitTab==-1 && MenuCarSelect()->cursor==4);
    Reset();Frame(MENU_SCREEN_CAR_SHOP);ActionClick(ACT_SHOP_OFFER,2);
    UpdateMenu();CHECK(MenuCarBrowse()->cursor==2 && g_PlayerCarIndex==0);
    CHECK(!cars[2].enabled && g_PlayerMoney==500);
    g_CarSwapFromIndex=g_CarSwapToIndex;g_CarSwapToIndex=-1;UpdateMenu();CHECK(g_PadPressed&PAD_CONFIRM);
    GameMenuBusy=CAR_SHOP_BUY_PROMPT;Frame(MENU_SCREEN_CAR_SHOP);CHECK(shopRequest==-1);
    shop.modalCursor=0;PortMenuConsolePointer(720,428,0);CHECK(shop.modalCursor==1);
    GameMenuBusy=CAR_SHOP_NO_FUNDS;shop.modalCursor=0;modalConfirm=0;
    PortMenuConsolePointer(720,428,1);CHECK(shop.modalCursor==0 && !modalConfirm);
    PortMenuConsolePointer(510,428,1);CHECK(modalConfirm);modalConfirm=0;
    GameMenuBusy=CAR_SHOP_SALE_COUNTDOWN;
    PortMenuConsolePointer(510,428,1);CHECK(!modalConfirm);
    Reset();Frame(MENU_SCREEN_CAR_SHOP);ActionClick(ACT_SHOP_OFFER,2);Frame(Screen());
    CHECK(g_CarSwapToIndex==2);g_PadPressed=PAD_R1;UpdateMenu();
    CHECK(shopExitTab==2 && pendingBack);Frame(Screen());
    CHECK(shopLeaving && shopRequest==-1 && !g_PadPressed);
    g_CarSwapFromIndex=2;g_CarSwapToIndex=-1;Frame(Screen());
    CHECK(g_PadPressed==PAD_CANCEL && g_PlayerCarIndex==0);
    Frame(Screen());CHECK(g_PadPressed==PAD_CANCEL);
    GameMenuBusy=CAR_SHOP_LEAVE;Frame(Screen());CHECK(!shopLeaving);
    GameMenuBusy=0;Frame(MENU_SCREEN_CAR_SELECT);CHECK(setupTab && shopExitTab==-1);
    Reset();Frame(MENU_SCREEN_CAR_SHOP);ActionClick(ACT_SHOP_OFFER,2);Frame(Screen());
    g_CarSwapToIndex=-1;Frame(Screen());
    CHECK(shopRequest==-1 && MenuCarBrowse()->cursor==g_CarSwapFromIndex && notice[0] && !(g_PadPressed&PAD_CONFIRM));
    Reset();Frame(MENU_SCREEN_COURSE_SELECT);GameMenuBusy=COURSE_SELECT_CLASS_PROMPT;
    PortMenuConsolePointer(600,370,1);CHECK(MenuCourseSelect()->modalCursor==2 && !modalConfirm);
    g_PadPressed=PAD_LEFT;UpdateMenu();CHECK(MenuCourseSelect()->modalCursor==1);
    PortMenuConsolePointer(510,428,1);UpdateMenu();
    CHECK((g_PadPressed&PAD_CANCEL) && !(g_PadPressed&PAD_CONFIRM));
    GameMenuBusy=COURSE_SELECT_SAVE_PROMPT;g_PadPressed=PAD_RIGHT;UpdateMenu();
    CHECK(MenuCourseSelect()->modalCursor==1 && !(g_PadPressed&PAD_RIGHT));
    PortMenuConsolePointer(510,428,1);UpdateMenu();
    CHECK(MenuCourseSelect()->modalCursor==0 && (g_PadPressed&PAD_CONFIRM));
    GameMenuBusy=COURSE_SELECT_SAVE_COUNTDOWN;PortMenuConsolePointer(720,428,1);CHECK(!modalConfirm);
    Reset();Frame(MENU_SCREEN_CAR_SELECT);MenuRuntimeSetScreenState(Screen(),-2);
    CHECK(PortMenuConsoleDialogActive());
    PortMenuConsolePointer(720,428,1);CHECK(!modalConfirm);
    PortMenuConsolePointer(510,428,1);CHECK(modalConfirm);modalConfirm=0;
    Reset();Frame(MENU_SCREEN_CAR_SELECT);SwitchSection(2);
    g_BgmSelection=0;
    ActionClick(ACT_MUSIC,0);
    CHECK(musicOpen&&musicShuffle&&g_BgmSelection==0);
    Click(160,325);CHECK(musicTrack==2&&!musicShuffle&&g_BgmSelection==0);
    CHECK(cdTrack==4 && cdStarts==1 && menuVolume==0);
    PortMenuConsoleBack();UpdateMenu();
    CHECK(!musicOpen&&setupTab&&g_BgmSelection==0 && cdStops==1 && menuVolume==100);
    CHECK(rows[focus[Screen()]].action==ACT_MUSIC);
    discAudio=0;ActionClick(ACT_MUSIC,0);Click(160,325);
    CHECK(musicTrack==2 && cdStarts==1 && menuVolume==100 && previewUnavailable);
    PortMenuConsoleBack();UpdateMenu();discAudio=1;
    ActionClick(ACT_MUSIC,0);
    g_PadPressed=PAD_RIGHT;UpdateMenu();
    g_PadPressed=PAD_CONFIRM;UpdateMenu();
    Click(1070,670);CHECK(!musicOpen&&g_BgmSelection==2&&setupTab&&Screen()==MENU_SCREEN_CAR_SELECT);
    CHECK(rows[focus[Screen()]].action==ACT_MUSIC);
    ActionClick(ACT_MUSIC,0);
    s_choiceHit=1;Click(390,468);Click(390,468);
    CHECK(musicShuffle && g_BgmSelection==2);
    musicFocus=MUSIC_APPLY;
    g_PadPressed=PAD_RIGHT;UpdateMenu();CHECK(musicFocus==MUSIC_APPLY);
    g_PadPressed=PAD_LEFT;UpdateMenu();CHECK(musicFocus==MUSIC_BACK);
    g_PadPressed=PAD_LEFT;UpdateMenu();CHECK(musicFocus==MUSIC_BACK);
    PortMenuConsoleBack();UpdateMenu();CHECK(g_BgmSelection==2);
    ActionClick(ACT_MUSIC,0);s_choiceHit=0;Click(290,468);
    g_PadPressed=PAD_RIGHT;UpdateMenu();
    g_PadPressed=PAD_RIGHT;UpdateMenu();CHECK(musicShuffle);
    Click(1070,670);CHECK(!musicOpen&&g_BgmSelection==0);
    g_BgmTrackCount=8;ActionClick(ACT_MUSIC,0);
    g_PadPressed=PAD_LEFT;UpdateMenu();CHECK(musicFocus==5);
    g_PadPressed=PAD_DOWN;UpdateMenu();CHECK(musicFocus==8);
    g_PadPressed=PAD_RIGHT;UpdateMenu();CHECK(musicFocus==6);
    g_PadPressed=PAD_DOWN;UpdateMenu();CHECK(musicFocus==MUSIC_PLAYBACK);
    g_PadPressed=PAD_UP;UpdateMenu();CHECK(musicFocus==6 && musicShuffle && g_BgmSelection==0);
    PortMenuConsoleBack();UpdateMenu();g_BgmTrackCount=3;
    Reset();Click(976,300);CHECK(cars[0].paintColor1==2);ActionClick(ACT_TAB,2);UpdateMenu();
    CHECK(Screen()==MENU_SCREEN_CAR_SELECT && setupTab && cars[0].paintColor1==1 && g_TimeAttackCars[0].paintColor1==1);
    Reset();CHECK(!CustomizeChanged());Click(937,437);CHECK(CustomizeChanged() && TirePosition()==0&&cars[0].tireCompound==4);
    PortMenuConsolePointer(1300,450,0);UpdateMenu();PortMenuConsoleDragEnd();
    CHECK(!CustomizeChanged() && TirePosition()==4&&cars[0].tireCompound==0);
    Click(1064,437);PortMenuConsoleDragEnd();CHECK(TirePosition()==2);
    ActionClick(ACT_CANCEL,0);CHECK(cars[0].tireCompound==0&&g_TimeAttackCars[0].tireCompound==0);
    Reset();Click(1124,300);CHECK(cars[0].paintColor1==1);Click(976,300);CHECK(cars[0].paintColor1==2&&g_TimeAttackCars[0].paintColor1==2);ActionClick(ACT_CANCEL,0);CHECK(cars[0].paintColor1==1&&g_TimeAttackCars[0].paintColor1==1);
    Reset();Click(1165,370);CHECK(cars[0].transmission==1);
    Click(1165,370);Click(1063,370);CHECK(cars[0].transmission==1);
    Click(940,370);CHECK(cars[0].transmission==0);
    Reset();CHECK(rows[focus[Screen()]].action==ACT_PAINT);
    ActionClick(ACT_PAINT,0);Frame(Screen());
    Click(766,564);ActionClick(ACT_SAVE,0);Frame(Screen());
    CHECK(cars[0].paintColor1==4);
    Click(976,300);Click(1124,300);CHECK(cars[0].paintColor1==4);
    ActionClick(ACT_CANCEL,0);CHECK(cars[0].paintColor1==1);
    Reset();Click(976,300);CHECK(rows[focus[Screen()]].action==ACT_PAINT);
    g_PadPressed=PAD_LEFT;UpdateMenu();CHECK(cars[0].paintColor1==3);
    g_PadPressed=PAD_LEFT;UpdateMenu();CHECK(cars[0].paintColor1==1&&!CustomizeChanged());
    g_PadPressed=PAD_RIGHT;UpdateMenu();ActionClick(ACT_SAVE,0);
    CHECK(cars[0].paintColor1==3 && g_TimeAttackCars[0].paintColor1==3);
    Reset();g_PlayerCarIndex=CUSTOM_PAINT_CAR_COUNT;Click(976,300);
    CHECK(FixedSetting(ACT_PAINT) && Screen()==MENU_SCREEN_CUSTOMIZE && !notice[0]);
    Reset();ActionClick(ACT_PAINT,0);Frame(Screen());
    PortMenuConsolePointer(84,668,0);UpdateMenu();CHECK(!actionFocus);
    Click(610,564);g_PadPressed=PAD_L1;UpdateMenu();CHECK(actionFocus);
    g_PadPressed=PAD_START;UpdateMenu();
    CHECK(Screen()==MENU_SCREEN_CUSTOMIZE && g_TimeAttackCars[0].paintColor1==2);
    Reset();CarEntry original=cars[0];ActionClick(ACT_PAINT,0);Frame(Screen());Click(610,564);CHECK(cars[0].paintColor1==2);PortMenuConsoleBack();UpdateMenu();CHECK(Screen()==MENU_SCREEN_CUSTOMIZE&&!memcmp(&cars[0],&original,sizeof(original)));
    Frame(Screen());ActionClick(ACT_PAINT,0);Frame(Screen());Click(610,564);ActionClick(ACT_SAVE,0);CHECK(Screen()==MENU_SCREEN_CUSTOMIZE);Frame(Screen());ActionClick(ACT_SAVE,0);CHECK(Screen()==MENU_SCREEN_CAR_SELECT&&cars[0].paintColor1==2&&g_TimeAttackCars[0].paintColor1==2);
    Reset();ActionClick(ACT_NAME,0);
    CHECK(PortMenuConsoleNameActive() && PortMenuConsoleDialogActive() && Screen()==MENU_SCREEN_CUSTOMIZE);
    PortMenuConsolePointer(505,425,0);PortMenuConsoleText("-,@");
    CHECK(g_TeamNameLength==3 && g_TeamNameChars[1]==38 && g_TeamNameChars[2]==41);
    Click(976,300);
    CHECK(nameDialog && cars[0].paintColor1==1);
    Click(505,425);CHECK(!nameDialog && g_TeamNameLength==1);
    ActionClick(ACT_NAME,0);PortMenuConsoleText("\x01" "racing7");
    CHECK(g_TeamNameLength==MENU_TEAM_NAME_MAX_LENGTH && NameChar(g_TeamNameChars[0])=='R');
    PortMenuConsoleText("\t\n");UpdateMenu();
    CHECK(!nameDialog && g_TeamNameLength==1 && g_TeamNameChars[0]==24);
    ActionClick(ACT_NAME,0);PortMenuConsoleText("Z");Click(750,425);
    CHECK(!PortMenuConsoleNameActive() && g_TeamNameLength==2 && NameChar(g_TeamNameChars[1])=='Z');
    ActionClick(ACT_NAME,0);g_PadPressed=PAD_CROSS;UpdateMenu();
    CHECK(Screen()==MENU_SCREEN_TEAM_NAME && !nameDialog && PortMenuConsoleNameActive());
    Frame(Screen());g_PadPressed=PAD_CROSS;UpdateMenu();
    CHECK(g_TeamNameLength==3);PortMenuConsoleBack();UpdateMenu();
    CHECK(Screen()==MENU_SCREEN_CUSTOMIZE && g_TeamNameLength==2);
    Reset();ActionClick(ACT_NAME,0);Frame(Screen());PortMenuConsoleText("ABC\n");UpdateMenu();CHECK(Screen()==MENU_SCREEN_CUSTOMIZE&&g_TeamNameLength==4);ActionClick(ACT_CANCEL,0);CHECK(Screen()==MENU_SCREEN_CAR_SELECT&&g_TeamNameLength==1);
    Reset();TeamLogoCanvas blank=g_TeamLogoCanvas;
    ActionClick(ACT_LOGO,0);Click(610,360);CHECK(emblemDialog && emblemChoice==1);
    Click(505,425);CHECK(!emblemDialog && !memcmp(&blank,&g_TeamLogoCanvas,sizeof(blank)));
    ActionClick(ACT_LOGO,0);g_PadPressed=PAD_RIGHT;UpdateMenu();
    Click(750,425);CHECK(!emblemDialog && CustomizeChanged() && memcmp(&blank,&g_TeamLogoCanvas,sizeof(blank)));
    ActionClick(ACT_LOGO,0);CHECK(emblemChoice==1);PortMenuConsoleBack();UpdateMenu();
    ActionClick(ACT_CANCEL,0);CHECK(!memcmp(&blank,&g_TeamLogoCanvas,sizeof(blank)));
    Reset();ActionClick(ACT_LOGO,1);Frame(Screen());Click(577,167);CHECK(GetTeamLogoCanvasPixel(&g_TeamLogoCanvas,1,1)==1);
    g_PadPressed=PAD_SQUARE;UpdateMenu();
    CHECK(Screen()==MENU_SCREEN_TEAM_LOGO && GetTeamLogoCanvasPixel(&g_TeamLogoCanvas,1,1)==0);
    for(int back=0;back<2;back++){
        ActionClick(ACT_SAMPLES,0);Frame(Screen());
        CHECK(Screen()==MENU_SCREEN_LOGO_SAMPLE);
        SetTeamLogoCanvasPixel(&g_TeamLogoCanvas,1,1,9);
        u16 ink=g_TeamLogoClut[9],swatch=MenuTeamLogo()->swatches[8];
        int character=MenuLogoSample()->character,background=MenuLogoSample()->background;
        MenuLogoSample()->character=character+1;
        MenuLogoSample()->background=background+1;
        g_TeamLogoClut[9]^=31;
        MenuTeamLogo()->swatches[8]^=31;
        if(back){PortMenuConsoleBack();UpdateMenu();}else ActionClick(ACT_CANCEL,0);
        CHECK(Screen()==MENU_SCREEN_TEAM_LOGO && GetTeamLogoCanvasPixel(&g_TeamLogoCanvas,1,1)==0);
        CHECK(g_TeamLogoClut[9]==ink && MenuTeamLogo()->swatches[8]==swatch);
        CHECK(MenuLogoSample()->character==character && MenuLogoSample()->background==background);
        Frame(Screen());
        CHECK(actionFocus && rows[focus[Screen()]].action==ACT_SAMPLES);
    }
    Click(577,167);PortMenuConsoleBack();UpdateMenu();CHECK(Screen()==MENU_SCREEN_CUSTOMIZE&&GetTeamLogoCanvasPixel(&g_TeamLogoCanvas,1,1)==0);
    Reset();Frame(MENU_SCREEN_CAR_SELECT);ActionClick(ACT_TAB,2);UpdateMenu();CHECK(setupTab&&PortMenuConsoleSection()==2);PortMenuConsoleBack();UpdateMenu();CHECK(!setupTab&&Screen()==MENU_SCREEN_CAR_SELECT);
    Frame(MENU_SCREEN_CAR_SELECT);
    previewReady=1;
    Click(700,300);CHECK(dragging);
    PortMenuConsoleDrag(0,-30);CHECK(orbitYaw==0);
    PortMenuConsoleDrag(12,-3);CHECK(orbitYaw==108);
    PortMenuConsoleDragEnd();
    PortMenuConsoleDrag(12,0);CHECK(!dragging && orbitYaw==108);
    PortMenuConsoleRotate(8);CHECK(orbitYaw==180);
    Click(700,300);SwitchSection(2);Frame(MENU_SCREEN_CAR_SELECT);
    PortMenuConsoleRotate(8);CHECK(orbitYaw==180);
    CHECK(!dragging);
    SwitchSection(1);Frame(MENU_SCREEN_CAR_SELECT);
    CHECK(AdjacentGarageCar(-1)==-1 && AdjacentGarageCar(1)==-1);
    g_CarSwapFromIndex=g_PlayerCarIndex;
    ActionClick(ACT_CAR,g_PlayerCarIndex);
    Frame(MENU_SCREEN_CAR_SELECT);
    CHECK(requestedCar==-1 && g_CarSwapToIndex==-1);
    cars[2].enabled=1;cars[4].enabled=1;
    BuildRows();
    int garageCards=0;
    for(int i=0;i<count;i++)if(rows[i].action==ACT_CAR){
        CHECK(rows[i].argument==garageCards*2 && rows[i].rect.w==190);
        garageCards++;
    }
    CHECK(garageCards==3 && AdjacentGarageCar(-1)==4);
    requestedCar=4;
    CHECK(AdjacentGarageCar(1)==0);
    requestedCar=-1;
    g_PadPressed=PAD_LEFT;UpdateMenu();
    CHECK(g_PlayerCarIndex==4 && !(g_PadPressed&PAD_LEFT));
    MenuCarBrowse()->next=-1;
    Click(garageArrows[1].x+8,garageArrows[1].y+8);
    CHECK(requestedCar==0);
    Click(garageArrows[1].x+8,garageArrows[1].y+8);
    CHECK(requestedCar==2);
    g_CarSwapToIndex=-1;Frame(MENU_SCREEN_CAR_SELECT);
    CHECK(g_PlayerCarIndex==2 && requestedCar==-1);
    Reset();
    Frame(MENU_SCREEN_CAR_SELECT);cars[1].enabled=cars[2].enabled=1;g_PadPressedRepeat=PAD_RIGHT;UpdateMenu();CHECK(g_PlayerCarIndex==1&&g_CarSwapToIndex==1);g_PadPressedRepeat=PAD_RIGHT;UpdateMenu();CHECK(requestedCar==2&&g_PlayerCarIndex==1);CHECK(DisplayedGarageModel()==0 && GarageSelection()==2);ActionClick(ACT_CAR,0);CHECK(requestedCar==0);g_CarSwapToIndex=-1;g_PadPressedRepeat=0;UpdateMenu();CHECK(g_PlayerCarIndex==0&&requestedCar==-1);
    g_CarSwapToIndex=-1;Frame(MENU_SCREEN_CAR_SELECT);ActionClick(ACT_TAB,2);UpdateMenu();int old=cars[0].transmission;s_choiceHit=1-old;ActionClick(ACT_GEAR,0);s_choiceHit=-1;CHECK(cars[0].transmission!=old&&requestedCar==-1);
    Frame(MENU_SCREEN_CAR_SELECT);
    focus[Screen()]=0;
    g_PadHeld=g_PadPressedRepeat=PAD_RIGHT;
    UpdateMenu();
    CHECK(!(g_PadPressedRepeat&PAD_RIGHT)&&!(g_PadHeld&PAD_RIGHT)&&requestedCar==-1);
    setupTab=0;Frame(MENU_SCREEN_COURSE_SELECT);g_GrandPrixClass=0;progress.maxClassReached=2;Click(169,245);CHECK(endPrompt==2&&pendingClass==2);
    Click(110,245);CHECK(endPrompt==2&&pendingClass==2&&GameMenuBusy==0);
    g_PadPressed=PAD_RIGHT;UpdateMenu();CHECK(endChoice==1);
    g_PadPressed=PAD_LEFT;UpdateMenu();CHECK(endChoice==0);
    Click(505,425);CHECK(!endPrompt&&g_GrandPrixClass==0&&GameMenuBusy==0);
    Click(169,245);unsigned confirmKey=PortMenuConsolePresentationKey();Click(750,425);
    CHECK(MenuCourseSelect()->modalCursor==2 && GameMenuBusy==COURSE_SELECT_CLASS_CHANGE);
    CHECK(PortMenuConsolePresentationKey()==confirmKey);
    Reset();Frame(MENU_SCREEN_CAR_SELECT);ActionClick(ACT_TAB,0);UpdateMenu();CHECK(g_PadPressed&PAD_CONFIRM);CHECK(MenuCarSelect()->cursor==4);
    Reset();Frame(MENU_SCREEN_CAR_SELECT);BuildRows();CHECK(rows[0].action==ACT_GAME&&rows[0].argument==0&&rows[0].rect.y>640);Frame(MENU_SCREEN_CUSTOMIZE);BuildRows();for(int i=0;i<count;i++)CHECK(rows[i].action!=ACT_GAME||rows[i].argument!=0);
    Reset();Frame(MENU_SCREEN_CAR_SELECT);BuildRows();
    int customize=StepFocus(0,1);
    CHECK(rows[customize].action==ACT_GAME&&rows[customize].argument==1);
    focus[MENU_SCREEN_CAR_SELECT]=customize;Frame(MENU_SCREEN_CUSTOMIZE);
    ActionClick(ACT_PAINT,0);Frame(Screen());PortMenuConsoleBack();UpdateMenu();
    BuildRows();CHECK(rows[focus[MENU_SCREEN_CUSTOMIZE]].action==ACT_PAINT);
    Frame(Screen());ActionClick(ACT_CANCEL,0);
    CHECK(Screen()==MENU_SCREEN_CAR_SELECT&&focus[Screen()]==customize);
    Reset();g_CarTuneUpPriceTable[0]=1600;CHECK(DisplayPrice(MENU_SCREEN_ENGINEER_SHOP).available);Frame(MENU_SCREEN_ENGINEER_SHOP);BuildRows();
    CHECK(rows[0].action==ACT_GAME && rows[0].argument==1);
    PortMenuConsolePointer(engineerCost.x+20,engineerCost.y+20,1);
    CHECK(queued==-1);
    g_PadPressed=PAD_RIGHT;UpdateMenu();CHECK(rows[focus[Screen()]].argument==1);
    g_PlayerMoney=1600;BuildRows();CHECK(rows[0].primary && rows[0].argument==0);
    g_PadPressed=PAD_LEFT;UpdateMenu();CHECK(rows[focus[Screen()]].argument==1 && !g_PadPressed);
    g_PadPressed=PAD_RIGHT;UpdateMenu();CHECK(rows[focus[Screen()]].argument==0 && !g_PadPressed);
    PortMenuConsolePointer(engineerCost.x+20,engineerCost.y+20,1);
    CHECK(queued==0 && pendingClick);
    UpdateMenu();
    CHECK(MenuEngineerShop()->option==0 && (g_PadPressed&PAD_CONFIRM));
    cars[0].modelVariant=UINT8_MAX;BuildRows();CHECK(rows[0].argument==1);CHECK(!DisplayPrice(MENU_SCREEN_ENGINEER_SHOP).available);
    puts("Native race setup: tabs, draft rollback, direct car rail, latest request wins, asset gates and class confirmation passed");return 0;
}
