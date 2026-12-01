#include "console_online.h"
/* Opt-in capture fixtures for reviewing every native panel without a live
 * account, public server or persistent preference changes. */
static int GalleryWrite(OverlaySurface *surface,const char *directory,const char *name){
    char path[4096];int n=snprintf(path,sizeof(path),"%s/%s.ppm",directory,name);
    return n>0&&(size_t)n<sizeof(path)&&OverlaySurfaceDump(surface,path);
}
static void GalleryRow(OnlineView *v,const char *label,const char *value,OnlineAction action,int editable){
    if(v->count>=ONLINE_ROWS)return;OnlineRow *row=&v->rows[v->count++];
    snprintf(row->label,sizeof(row->label),"%s",label);snprintf(row->value,sizeof(row->value),"%s",value);
    row->action=action;row->enabled=action!=OA_NONE;row->editable=editable;
}
static int CapturePanelGallery(void){
    const char *directory=getenv("RAGE_UI_GALLERY");if(!directory||!*directory)return 0;
    OverlaySurface surface={0};OverlayModel m;PortSessionOptions session;
    /* New artwork proof sheet: deliberately synthetic values, no save edits. */
    ConsoleCanvas art;CHECK(ConsoleBegin(&art,&surface));
    ConsoleFrame(&art,"New UI artwork","","Preview data");
    for(int place=1;place<=3;place++)ConsoleAward(&art,(ConsoleRect){440+(place-1)*240,140,164,108},place,1);
    ConsoleEconomy(&art,(ConsoleRect){62,126,290,246},25000,8000,1,1);
    ConsoleEconomy(&art,(ConsoleRect){62,390,290,246},2500,8000,1,1);
    ConsoleCollection(&art,(ConsoleRect){440,295,750,51},3,13);
    ConsoleEngine(&art,(ConsoleRect){440,380,750,42},180,6800,19,5,5600);
    ConsoleText(&art,440,460,24,750,"No result: no award is shown",0xc9d0d6,0);
    ConsoleAward(&art,(ConsoleRect){440,500,164,108},0,1);
    CHECK(GalleryWrite(&surface,directory,"new-artwork"));
    CHECK(ConsoleBegin(&art,&surface));
    ConsoleFrame(&art,"Performance gauges","","Preview data / comparison only");
    ConsoleText(&art,62,135,30,520,"Current / flat",0xdce1e6,1);
    ConsoleText(&art,684,135,30,520,"Alternative / perspective",0xdce1e6,1);
    const char *labels[]={"Acceleration","Maximum Speed","Handling","Grip"};
    const char *shortLabels[]={"Accel.","Speed","Handling","Grip"};
    int ratings[]={36,72,56,64};
    for(int i=0;i<4;i++){
        float y=235+i*75.0f;ConsoleText(&art,62,y,24,180,labels[i],0xbfc6ce,0);
        for(int k=0;k<12;k++)ConsoleRectFill(&art,(ConsoleRect){262+k*17.0f,y+7,13,17},k*8<ratings[i]?0xaba3c4:0x282a30,255);
        float x=694+i*125.0f,h=ratings[i]*3.0f;
        /* A new, deliberately shallow extrusion, not the old graph geometry. */
        ConsoleRectFill(&art,(ConsoleRect){x,536-h,70,h},0xaba3c4,255);
        for(int k=0;k<14;k++){
            ConsoleRectFill(&art,(ConsoleRect){x+k,536-h-k,70,1},0xc9c3d8,255);
            ConsoleRectFill(&art,(ConsoleRect){x+70+k,536-h-k,1,h},0x635e75,255);
        }
        ConsoleText(&art,x,570,21,112,shortLabels[i],0xbfc6ce,0);
    }
    CHECK(GalleryWrite(&surface,directory,"performance-comparison"));
    PortSessionOptionsRead(&session);OverlayModelOpen(&m,&s_active,&session);m.values.config=PortConfigDefaultValues();
    static const char *names[]={"options-display","options-controls","options-audio","options-hud-camera","options-packs","options-graphics-detail","options-gameplay","options-control-setup","options-accessibility"};
    m.categoryFocus=1;ConsolePaintSettings(&surface,&m);CHECK(GalleryWrite(&surface,directory,"options-categories"));m.categoryFocus=0;
    for(int page=0;page<OVERLAY_PAGE_COUNT;page++){m.page=page;m.selected=0;ConsolePaintSettings(&surface,&m);CHECK(GalleryWrite(&surface,directory,names[page]));}
    m.page=OVERLAY_PAGE_ACCESSIBILITY;m.selected=1;m.values.session.highContrast=1;ConsoleSetHighContrast(1);
    ConsolePaintSettings(&surface,&m);CHECK(GalleryWrite(&surface,directory,"options-high-contrast"));
    ConsoleSetHighContrast(0);m.values.session.highContrast=0;
    m.page=OVERLAY_PAGE_GAMEPLAY;m.selected=3;m.canStartRace=1;
    ConsolePaintSettings(&surface,&m);CHECK(GalleryWrite(&surface,directory,"gameplay-title"));
    m.canStartRace=0;m.raceContext=1;
    ConsolePaintSettings(&surface,&m);CHECK(GalleryWrite(&surface,directory,"gameplay-paused"));
    m.raceContext=0;
    m.courseRecordsOpen=1;m.recordCourse=1;m.recordReverse=1;m.recordLap=1;
    snprintf(m.recordMode,sizeof(m.recordMode),"Time Attack");
    const char *courses[]={"The Mythical Coast","Over Pass City","Lakeside Gate","The Extreme Oval"};
    for(int i=0;i<OVERLAY_RECORD_COURSES;i++)
        snprintf(m.records.courses[i],sizeof(m.records.courses[i]),"%s",courses[i]);
    for(int i=0;i<OVERLAY_RECORD_ROWS;i++){
        OverlayRecordRow *row=&m.records.rows[1][1][1][i];
        snprintf(row->driver,sizeof(row->driver),"RACER %d",i+1);
        snprintf(row->time,sizeof(row->time),"1′%02d″765",40+i);
    }
    ConsolePaintSettings(&surface,&m);CHECK(GalleryWrite(&surface,directory,"course-records"));
    m.courseRecordsOpen=0;
    m.showRecords=1;m.trophyCount=5;
    for(int i=1;i<11;i++)m.trophyPlace[i]=-1;
    ConsolePaintSettings(&surface,&m);CHECK(GalleryWrite(&surface,directory,"trophies-fresh"));
    m.trophyCount=11;
    for(int i=0;i<11;i++){m.trophyPlace[i]=1+i%3;m.trophyClears[i]=m.trophyPlace[i]==1;}
    ConsolePaintSettings(&surface,&m);CHECK(GalleryWrite(&surface,directory,"trophies"));m.showRecords=0;
    m.page=OVERLAY_PAGE_GRAPHICS;m.selected=0;m.displayConfirm=1;m.displaySeconds=7;ConsolePaintSettings(&surface,&m);CHECK(GalleryWrite(&surface,directory,"display-confirm"));m.displayConfirm=0;
    m.page=OVERLAY_PAGE_MODS;m.selected=1;m.packDownloader=1;m.packCanCancel=m.packProgressKnown=1;
    m.packPercent=42;m.packTotalBytes=100000000;m.packDownloadedBytes=42000000;
    snprintf(m.packPhase,sizeof(m.packPhase),"Downloading pack");
    ConsolePaintSettings(&surface,&m);CHECK(GalleryWrite(&surface,directory,"pack-download"));
    m.packCanCancel=0;snprintf(m.packPhase,sizeof(m.packPhase),"Installing and verifying");
    ConsolePaintSettings(&surface,&m);CHECK(GalleryWrite(&surface,directory,"pack-install"));
    m.packDownloader=2;snprintf(m.packPhase,sizeof(m.packPhase),"Complete");
    snprintf(m.packStatus,sizeof(m.packStatus),"HD pack installed and applied.");
    ConsolePaintSettings(&surface,&m);CHECK(GalleryWrite(&surface,directory,"pack-installed"));
    m.packDownloader=0;
    m.raceContext=m.pauseRoot=1;
    for(int confirm=0;confirm<3;confirm++){m.pauseConfirm=confirm;m.pauseChoice=0;ConsolePaintSettings(&surface,&m);CHECK(GalleryWrite(&surface,directory,confirm==0?"pause":confirm==1?"pause-restart":"pause-exit"));}
    static const char *onlineNames[]={"online-profile","online-connecting","online-browser","online-lobby","online-race-menu","online-results","online-players","online-arcade","online-chat","online-profile-settings","online-account","online-connection","online-race-settings"};
    for(int screen=0;screen<=OS_ROOM_SETTINGS;screen++){
        OnlineView v={0};v.screen=(OnlineScreen)screen;v.active=v.panel=1;snprintf(v.subtitle,sizeof(v.subtitle),"Racer");
        snprintf(v.title,sizeof(v.title),"%s",screen==OS_PROFILE_OPTIONS?"Profile & settings":screen==OS_ACCOUNT?"Account":screen==OS_CONNECTION?"Connection settings":screen==OS_PLAYERS?"Players":screen==OS_RESULTS?"Race Results":screen==OS_RACE?"Race paused":screen==OS_ROOM_SETTINGS?"Race Settings":"Online");
        if(screen==OS_PROFILE){GalleryRow(&v,"Play online","Join the next race",OA_ARCADE,0);GalleryRow(&v,"Play with friends","Rooms",OA_GUEST,0);GalleryRow(&v,"Profile & settings","",OA_PROFILE_OPTIONS,0);GalleryRow(&v,"Back to game","",OA_BACK,0);}
        if(screen==OS_CONNECTING){GalleryRow(&v,"Connecting...","",OA_NONE,0);GalleryRow(&v,"Cancel","",OA_BACK,0);}
        if(screen==OS_ROOMS){
            v.lobbyCodes=1;
            GalleryRow(&v,"Find a Race","Auto-join / continuous racing",OA_ARCADE,0);
            GalleryRow(&v,"Coast Racers","3 / 4",OA_JOIN,0);
            snprintf(v.rows[v.count-1].detail,96,"MYTHICAL COAST  /  Class 1  /  Waiting");
            GalleryRow(&v,"Evening GP","2 / 4",OA_JOIN,0);
            snprintf(v.rows[v.count-1].detail,96,"LAKESIDE GATE  /  Class 2  /  Racing  /  Spectate");
            v.rows[v.count-1].spectatorOnly=1;
            GalleryRow(&v,"Create Lobby","",OA_QUICK_ROOM,0);
            GalleryRow(&v,"Join by Code","",OA_JOIN_BY_CODE,0);
            GalleryRow(&v,"Profile & settings","",OA_PROFILE_OPTIONS,0);
            GalleryRow(&v,"Change Car","Fatalita",OA_DRIVER_SETUP,0);
            snprintf(v.rows[v.count-1].detail,sizeof(v.rows[v.count-1].detail),"Class 3+  /  MT");
            GalleryRow(&v,"Back","",OA_BACK,0);
            v.selected=1;
        }
        if(screen==OS_ROOM){snprintf(v.title,sizeof(v.title),"Coast Racers");snprintf(v.subtitle,sizeof(v.subtitle),"OVER PASS CITY");snprintf(v.lobbyCode,sizeof(v.lobbyCode),"7H2K9R");v.roomDrivers=4;v.roomCapacity=8;v.roomClass=1;v.participantCount=4;v.cpuCount=8;const char *people[]={"Racer","Alex","Sam","Morgan"};for(int i=0;i<4;i++){snprintf(v.participants[i].name,sizeof(v.participants[i].name),"%s",people[i]);snprintf(v.participants[i].car,sizeof(v.participants[i].car),"Esperanza");v.participants[i].online=1;v.participants[i].ready=i!=3;v.participants[i].local=i==0;v.participants[i].host=i==1;v.participants[i].ping=i==3?-1:18+i*7;}GalleryRow(&v,"Race Settings","",OA_ROOM_SETTINGS,0);GalleryRow(&v,"Change Car","",OA_DRIVER_SETUP,0);GalleryRow(&v,"Cancel Ready","",OA_READY,0);GalleryRow(&v,"Leave room","",OA_LEAVE_ROOM,0);}
        if(screen==OS_RACE){GalleryRow(&v,"Resume race","",OA_RESUME,0);GalleryRow(&v,"Arcade lobby","Next car / votes / chat",OA_ARCADE_LOBBY,0);GalleryRow(&v,"Settings","",OA_SETTINGS,0);GalleryRow(&v,"Players / ping","",OA_PLAYERS,0);GalleryRow(&v,"Chat","",OA_OPEN_CHAT,0);GalleryRow(&v,"Leave Online Arcade","",OA_LEAVE_ARCADE,0);}
        if(screen==OS_RESULTS){
            GalleryRow(&v,"Racer","1′44″218",OA_NONE,0);
            GalleryRow(&v,"Alex","1′45″602",OA_NONE,0);
            GalleryRow(&v,"Sam","1′47″180",OA_NONE,0);
            v.resultDrivers=v.count;
            GalleryRow(&v,"Return to Lobby","",OA_BACK,0);
            GalleryRow(&v,"Replay","",OA_REPLAY,0);
            GalleryRow(&v,"Change Course / Car","",OA_RESULT_SETUP,0);
            GalleryRow(&v,"Main Menu","",OA_MAIN_MENU,0);
            v.localResultNumber=2;v.selected=v.resultDrivers;

        }
        if(screen==OS_PLAYERS){GalleryRow(&v,"Connection","WebRTC DataChannel / UDP",OA_NONE,0);GalleryRow(&v,"Racer","Host  Ready  18 ms",OA_NONE,0);GalleryRow(&v,"Alex","Ready  29 ms",OA_NONE,0);GalleryRow(&v,"Sam","Connected  34 ms",OA_NONE,0);GalleryRow(&v,"Morgan","Connected  42 ms",OA_NONE,0);GalleryRow(&v,"Back","",OA_BACK,0);}
        if(screen==OS_ARCADE){v.arcade=v.racing=1;v.roomClass=2;v.participantCount=3;v.cpuCount=9;const char *names[]={"Racer","Alex","Morgan"};for(int i=0;i<3;i++){snprintf(v.participants[i].name,48,"%s",names[i]);v.participants[i].local=i==0;v.participants[i].online=1;}snprintf(v.subtitle,sizeof(v.subtitle),"Over Pass City");GalleryRow(&v,"Players / ping","3 connected",OA_PLAYERS,0);GalleryRow(&v,"Return to Race","",OA_RESUME,0);GalleryRow(&v,"Car for next race","Esperanza",OA_ARCADE_CAR,0);GalleryRow(&v,"Vote next class","Class 2",OA_ARCADE_CLASS_VOTE,0);GalleryRow(&v,"Vote next course","Over Pass City",OA_ARCADE_VOTE,0);GalleryRow(&v,"Leave Online Arcade","",OA_LEAVE_ARCADE,0);}
        if(screen==OS_CHAT){snprintf(v.title,sizeof(v.title),"Lobby chat");snprintf(v.subtitle,sizeof(v.subtitle),"Lobby members");}
        if(screen==OS_ROOM||screen==OS_ARCADE||screen==OS_CHAT){v.chatCount=3;v.messages[0]=(OnlineChatMessage){"Alex","One more race?"};v.messages[1]=(OnlineChatMessage){"Racer","Ready when you are."};v.messages[2]=(OnlineChatMessage){"Sam","Let's try Over Pass City next."};GalleryRow(&v,"Write message","",OA_CHAT,1);if(screen==OS_CHAT)GalleryRow(&v,"Back","",OA_BACK,0);}
        if(screen==OS_PROFILE_OPTIONS){GalleryRow(&v,"Name","Racer",OA_NAME,1);GalleryRow(&v,"Account","Optional",OA_ACCOUNT,0);GalleryRow(&v,"Connection settings","",OA_CONNECTION,0);GalleryRow(&v,"Back","",OA_BACK,0);}
        if(screen==OS_ACCOUNT){GalleryRow(&v,"Name","Racer",OA_NAME,1);GalleryRow(&v,"Password","",OA_PASSWORD,1);GalleryRow(&v,"Log in","",OA_LOGIN,0);GalleryRow(&v,"Create account","",OA_REGISTER,0);GalleryRow(&v,"Back","",OA_BACK,0);}
        if(screen==OS_CONNECTION){GalleryRow(&v,"Server","http://127.0.0.1:8787",OA_SERVER,1);GalleryRow(&v,"Back","",OA_BACK,0);}
        if(screen==OS_ROOM_SETTINGS){GalleryRow(&v,"Grid size","4",OA_MAX_PLAYERS,0);GalleryRow(&v,"Course","The Mythical Coast",OA_COURSE,0);GalleryRow(&v,"Class","1",OA_CLASS,0);GalleryRow(&v,"Laps","3",OA_LAPS,0);GalleryRow(&v,"Direction","Forward",OA_REVERSE,0);GalleryRow(&v,"CPU rivals","On",OA_RIVALS,0);GalleryRow(&v,"Back to Lobby","",OA_BACK,0);}
        if(screen==OS_RESULTS)for(int i=0;i<v.count;i++)if(v.rows[i].action==OA_NONE)v.rows[i].argument=i+1;
        ConsolePaintOnline(&surface,&v);CHECK(GalleryWrite(&surface,directory,onlineNames[screen]));
        if(screen==OS_ROOMS){
            OnlineView dialog=v;
            dialog.screen=OS_JOIN_CODE;
            dialog.selected=dialog.count;
            dialog.editing=OA_CODE_INPUT;
            GalleryRow(&dialog,"Lobby code","",OA_CODE_INPUT,1);
            GalleryRow(&dialog,"Cancel","",OA_BACK,0);
            GalleryRow(&dialog,"Join Lobby","",OA_CODE_SUBMIT,0);
            ConsolePaintOnline(&surface,&dialog);CHECK(GalleryWrite(&surface,directory,"join-code-empty"));
            dialog.textSelected=1;
            snprintf(dialog.rows[dialog.selected].value,256,"ABC234");
            snprintf(dialog.status,sizeof(dialog.status),"Lobby not found.");
            ConsolePaintOnline(&surface,&dialog);CHECK(GalleryWrite(&surface,directory,"join-code-retry"));
        }
        if(screen==OS_ARCADE){
            v.racing=0;
            for(int i=0;i<v.count;i++)if(v.rows[i].action==OA_RESUME){
                v.rows[i].action=OA_NONE;
                v.rows[i].enabled=0;
                snprintf(v.rows[i].label,sizeof(v.rows[i].label),"Next automatic start");
                snprintf(v.rows[i].value,sizeof(v.rows[i].value),"12 s");
            }
            ConsolePaintOnline(&surface,&v);CHECK(GalleryWrite(&surface,directory,"online-arcade-wait"));
        }
        if(screen==OS_RESULTS){
            for(int place=1;place<=3;place++){
                char name[32];
                snprintf(name,sizeof(name),"online-podium-%d",place);
                v.localResultNumber=place;
                ConsolePaintOnline(&surface,&v);
                CHECK(GalleryWrite(&surface,directory,name));
            }
            v.count=v.resultDrivers;
            for(int place=4;place<=12;place++){
                char name[48];snprintf(name,sizeof(name),"Driver %d",place);
                GalleryRow(&v,name,place==12?"Retired":place==11?"Did not finish":"1′50″432",OA_NONE,0);
                v.rows[v.count-1].argument=place<=10?place:0;
            }
            v.resultDrivers=v.count;
            GalleryRow(&v,"Return to Lobby","",OA_BACK,0);
            GalleryRow(&v,"Replay","",OA_REPLAY,0);
            GalleryRow(&v,"Change Course / Car","",OA_RESULT_SETUP,0);
            GalleryRow(&v,"Main Menu","",OA_MAIN_MENU,0);
            v.localResultNumber=11;v.selected=v.resultDrivers;v.arcade=1;
            snprintf(v.subtitle,sizeof(v.subtitle),"Next race in 15 seconds");
            ConsolePaintOnline(&surface,&v);CHECK(GalleryWrite(&surface,directory,"online-full-results"));
        }
        if(screen==OS_ROOM){
            v.participantCount=v.roomCapacity=v.roomDrivers=8;v.cpuCount=4;v.hiddenSpectators=16;
            for(int i=4;i<v.participantCount;i++){
                snprintf(v.participants[i].name,sizeof(v.participants[i].name),"Driver %d",i+1);
                snprintf(v.participants[i].car,sizeof(v.participants[i].car),"Esperanza");
                v.participants[i].online=v.participants[i].ready=1;v.participants[i].ping=28+i*9;
            }
            GalleryRow(&v,"All players","",OA_PLAYERS,0);
            ConsolePaintOnline(&surface,&v);CHECK(GalleryWrite(&surface,directory,"online-full-lobby"));
        }
        if(screen==OS_PLAYERS){
            v.count=1;
            for(int i=0;i<ONLINE_MEMBERS;i++){
                char name[24];snprintf(name,sizeof(name),"Member %d",i+1);
                GalleryRow(&v,name,i<8?"Ready  ·  18 ms":"Spectator  ·  32 ms",OA_NONE,0);
            }
            GalleryRow(&v,"Back","",OA_BACK,0);v.selected=v.count-1;
            for(int i=0;i<v.count;i++){
                ConsoleRect r=ConsoleOnlineRow(&v,i);
                CHECK(r.x>=0 && r.y>=0 && r.x+r.w<=1280 && r.y+r.h<=720);
            }
            ConsolePaintOnline(&surface,&v);CHECK(GalleryWrite(&surface,directory,"online-full-players"));
        }
        if(screen==OS_ACCOUNT){v.editing=OA_NAME;ConsolePaintOnline(&surface,&v);CHECK(GalleryWrite(&surface,directory,"online-account-editing"));}
        if(screen==OS_CHAT){for(int i=0;i<v.count;i++)if(v.rows[i].action==OA_CHAT){v.selected=i;v.editing=OA_CHAT;snprintf(v.rows[i].value,sizeof(v.rows[i].value),"Ready for the next race!");}ConsolePaintOnline(&surface,&v);CHECK(GalleryWrite(&surface,directory,"online-chat-editing"));}
    }
    OverlaySurfaceRelease(&surface);return 0;
}
