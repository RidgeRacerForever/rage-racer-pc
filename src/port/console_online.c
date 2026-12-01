#include "console_controls.h"
#include "console_online.h"
#include "menu_studio.h"
#include "console_settings.h"
#include <stdio.h>
#include <string.h>
int ConsoleOnlineAdjustable(OnlineAction action){
    switch(action){case OA_TIRE_BALANCE:case OA_PAINT_BODY:case OA_PAINT_ACCENT:case OA_BROWSE_MODEL:case OA_COURSE:case OA_CLASS:case OA_LAPS:case OA_REVERSE:case OA_RIVALS:case OA_CAR:case OA_GEARBOX:case OA_SPECTATOR:case OA_MAX_PLAYERS:case OA_ARCADE_CAR:case OA_ARCADE_CLASS_VOTE:case OA_ARCADE_VOTE:case OA_NEXT_ROOMS:case OA_CHAT_SCROLL:return 1;default:return 0;}
}
int ConsoleOnlineChoices(const OnlineRow *row,const char *const **names,int *value){
    static const char *const gearbox[]={"Automatic","Manual"},*const role[]={"Driver","Spectator"},*const direction[]={"Forward","Reverse"},*const toggle[]={"Off","On"};
    switch(row->action){case OA_GEARBOX:*names=gearbox;break;case OA_SPECTATOR:*names=role;break;case OA_REVERSE:*names=direction;break;case OA_RIVALS:*names=toggle;break;default:return 0;}
    for(int i=0;i<2;i++)if(!strcmp(row->value,(*names)[i])){*value=i;return 2;}
    return 0;
}
static int ChatView(const OnlineView *v){return v->screen==OS_ROOMS||v->screen==OS_ROOM||v->screen==OS_ARCADE||v->screen==OS_CHAT;}
static ConsoleRect RulesDialog(const OnlineView *v){
    int editable=v->rows[v->rulesFirst].enabled;
    int settings=v->count-v->rulesFirst-(editable?2:1);
    int height=181+52*settings+(!editable || v->status[0]?30:0);
    return (ConsoleRect){400,(720-height)/2.f,480,height};
}
static int LobbyRosterRows(const OnlineView *v){
    return (v->participantCount>6?(v->participantCount+1)/2:v->participantCount)+(v->cpuCount>0 || v->hiddenSpectators>0);
}
static float LobbyRowStep(const OnlineView *v){
    return LobbyRosterRows(v)>6?42:48;
}
ConsoleRect ConsoleOnlineRow(const OnlineView *v,int row){
    if(row<0||row>=v->count)return (ConsoleRect){0};const OnlineRow *r=&v->rows[row];
    if(v->screen==OS_ROOM_SETTINGS){
        if(row<v->rulesFirst)return (ConsoleRect){0};
        ConsoleRect box=RulesDialog(v);
        float y=box.y+box.h-76;
        if(r->action==OA_BACK)return (ConsoleRect){433,y,202,43};
        if(r->action==OA_RULES_DONE)return v->rows[v->rulesFirst].enabled?
            (ConsoleRect){645,y,202,43}:(ConsoleRect){433,y,414,43};
        return (ConsoleRect){433,box.y+82+(row-v->rulesFirst)*52.f,414,52};
    }
    if(v->screen==OS_JOIN_CODE){
        if(r->action==OA_CODE_INPUT)return (ConsoleRect){433,340,414,43};
        if(row==v->count-2)return (ConsoleRect){433,438,202,43};
        if(r->action==OA_CODE_SUBMIT)return (ConsoleRect){645,438,202,43};
        return (ConsoleRect){0};
    }
    if(v->screen==OS_CONFIRM_LEAVE)return row<v->count-2?(ConsoleRect){0}:PauseConfirmButton(row-(v->count-2));
    if(v->screen==OS_RACE)return ConsolePauseRow(v->count,row);
    if(v->screen==OS_RESULTS){
        if(row>=v->resultDrivers)return(ConsoleRect){916,225+63*(row-v->resultDrivers),310,54};
        if(v->resultDrivers<=3)return(ConsoleRect){54,412+row*59,580,58};
        int split=v->resultDrivers>6;
        return(ConsoleRect){54+(row/6)*420,346+(row%6)*44,split?410:580,42};
    }
    if(v->screen==OS_ACCOUNT)
        return (ConsoleRect){62,164+row*50.0f,r->editable?710:290,43};
    if(v->screen==OS_CHAT&&r->action==OA_BACK)return(ConsoleRect){1016,111,190,38};
    if(ChatView(v) && r->action==OA_CHAT){
        ConsoleRect p=OnlineChatPanel(v);
        return (ConsoleRect){p.x+21,p.y+p.h-64,p.w-42,43};
    }
    if(v->screen==OS_ROOMS){
        int rooms=0,index=0;
        for(int j=0;j<v->count;j++)if(v->rows[j].action==OA_JOIN){
            if(j<row)index++;
            rooms++;
        }
        float step=rooms<=3?100:56;
        float after=230+(rooms?rooms:1)*step+12;
        if(r->action==OA_ARCADE)return (ConsoleRect){1006,647,220,43};
        if(r->action==OA_QUICK_ROOM)return (ConsoleRect){54,after,160,43};
        if(r->action==OA_JOIN_BY_CODE)return (ConsoleRect){226,after,172,43};
        if(r->action==OA_PROFILE_OPTIONS)return (ConsoleRect){v->lobbyCodes?410:226,after,210,43};
        if(r->action==OA_NEXT_ROOMS)return (ConsoleRect){468,168,278,43};
        if(r->action==OA_BACK)return (ConsoleRect){978,38,90,42};
        if(r->action==OA_DRIVER_SETUP)return (ConsoleRect){792,320,410,44};
        return (ConsoleRect){54,230+index*step,692,rooms<=3?90:50};
    }
    if(v->screen==OS_ARCADE){
        switch(r->action){
        case OA_LEAVE_ARCADE:return(ConsoleRect){54,647,220,43};
        case OA_RESUME:return(ConsoleRect){1042,647,184,43};
        case OA_NONE:return(ConsoleRect){822,647,404,43};
        case OA_PLAYERS:return(ConsoleRect){54,446,150,43};
        case OA_ARCADE_CAR:return(ConsoleRect){218,446,528,43};
        case OA_ARCADE_VOTE:return(ConsoleRect){54,499,692,50};
        case OA_ARCADE_CLASS_VOTE:return(ConsoleRect){54,552,692,50};
        default:break;
        }
    }
    if(v->screen==OS_ROOM){
        float y=230+LobbyRosterRows(v)*LobbyRowStep(v)+18;
        switch(r->action){
        case OA_DRIVER_SETUP:return(ConsoleRect){54,y,126,43};
        case OA_ROOM_SETTINGS:return(ConsoleRect){188,y,146,43};
        case OA_PLAYERS:return(ConsoleRect){342,y,152,43};
        case OA_READY:
            for(int j=0;j<v->count;j++)if(v->rows[j].action==OA_START||v->rows[j].action==OA_WATCH)
                return(ConsoleRect){824,647,204,43};
            return(ConsoleRect){1042,647,184,43};
        case OA_START:case OA_WATCH:return(ConsoleRect){1042,647,184,43};
        case OA_LEAVE_ROOM:return(ConsoleRect){54,647,136,43};
        default:break;
        }
    }
    if(v->screen==OS_DRIVER_SETUP && v->customizing){
        int hasPaint=v->count && v->rows[0].action==OA_PAINT_BODY;
        float setupY=hasPaint?340+(v->openPalette>=0?68:0):200;
        switch(r->action){
        case OA_PAINT_BODY:return (ConsoleRect){902,194,300,v->openPalette==0?112:44};
        case OA_PAINT_ACCENT:return (ConsoleRect){902,242+(v->openPalette==0?68:0),300,v->openPalette==1?112:44};
        case OA_FACTORY:return (ConsoleRect){902,setupY-48,300,38};
        case OA_GEARBOX:return (ConsoleRect){902,setupY,300,44};
        case OA_TIRE_BALANCE:return (ConsoleRect){902,setupY+50,300,84};
        case OA_BACK:return (ConsoleRect){902,564,138,44};
        case OA_APPLY_PAINT:return (ConsoleRect){1054,564,148,44};
        default:return (ConsoleRect){0};
        }
    }
    if(v->screen==OS_DRIVER_SETUP){
        if(r->action==OA_CUSTOMIZE)return(ConsoleRect){v->rows[0].action==OA_CAR?64:900,110,146,48};
        if(r->action==OA_BACK)return v->rows[0].action==OA_CAR?(ConsoleRect){990,658,216,43}:(ConsoleRect){54,658,130,43};
        if(r->action==OA_PREFERRED_CAR)return(ConsoleRect){1042,647,184,43};
        if(r->action==OA_BROWSE_MODEL || r->action==OA_CAR)return(ConsoleRect){54,548,1170,66};
        if(r->action==OA_SPECTATOR)return(ConsoleRect){420,110,370,48};
    }
    if(v->screen==OS_PLAYERS){
        if(r->action==OA_BACK)return (ConsoleRect){54,648,90,43};
        if(!row)return (ConsoleRect){54,146,1172,48};
        int members=v->count-2;
        int perColumn=members>8?(members+1)/2:members;
        int i=row-1;
        float step=perColumn>8?34:48;
        return (ConsoleRect){54+(i/perColumn)*592,210+(i%perColumn)*step,
                             members>8?580:1172,step-2};
    }
    int i=0;for(int j=0;j<row;j++)if(v->rows[j].action!=OA_CHAT)i++;
    return (ConsoleRect){62,164+i*50.0f,ChatView(v)?710:1144,43};
}
static int ChatLines(ConsoleCanvas *c,const OnlineChatMessage *message,float x,float y,float width,int size){
    const char *text=message->text;
    float indent=0;
    if(message->from[0]){
        indent=fminf(width*.6f,ConsoleTextWidth(message->from,size,0))+8;
        if(c)ConsoleText(c,x,y,size,indent-7,message->from,0xabbccd,0);
    }
    int lines=0;
    while(*text){
        size_t bytes=ConsoleFitLine(text,size,width-indent);
        if(c){
            char line[sizeof(message->text)];
            memcpy(line,text,bytes);line[bytes]=0;
            ConsoleText(c,x+indent,y,size,width-indent,line,message->from[0]?0xe5ebf2:0x8597a9,0);
        }
        lines++;y+=size+4;indent=0;text+=bytes;
        while(*text==' ')text++;
    }
    return lines;
}
static void PaintHistory(ConsoleCanvas *c,const OnlineView *v,float x,float width,int top,int bottom){
    if(!v->chatCount){
        ConsoleText(c,x,bottom-20,18,width,"No messages yet.",0x8e9aaa,0);
        return;
    }
    for(int i=v->chatCount-1-v->chatOffset;i>=0;i--){
        const OnlineChatMessage *m=&v->messages[i];
        int size=m->from[0]?17:15,height;
        do{
            height=ChatLines(NULL,m,0,0,width,size)*(size+4);
            if(height<=bottom-top || i!=v->chatCount-1-v->chatOffset || size<=12)break;
            size--;
        }while(1);
        if(bottom-height<top)break;
        bottom-=height;
        ChatLines(c,m,x,bottom,width,size);
        bottom-=14;
    }
}
static void PaintRule(ConsoleCanvas *c,ConsoleRect box,const OnlineRow *r,int focused){
    if(focused)ConsoleFocusRing(c,box);
    ConsoleRectFill(c,box,focused?0xd8dfe6:0x121a26,255);
    ConsoleRectFill(c,(ConsoleRect){box.x,box.y+box.h-1,box.w,1},0x35404c,255);
    unsigned ink=focused?0x14202d:0xe6edf4;
    ConsoleText(c,box.x+18,box.y+15,20,138,r->label,ink,0);
    float width=fminf(240,ConsoleTextWidth(r->value,20,0));
    ConsoleText(c,box.x+box.w-18-width,box.y+15,20,width+1,r->value,ink,0);
}
void ConsolePaintOnline(OverlaySurface *s,const OnlineView *v){
    ConsoleCanvas c;
    if(v->screen==OS_ROOM_SETTINGS || (v->screen==OS_JOIN_CODE && v->count>=3)){
        int rules=v->screen==OS_ROOM_SETTINGS;
        OnlineView browser=*v;
        browser.screen=rules?OS_ROOM:OS_ROOMS;browser.count=rules?v->rulesFirst:v->count-3;browser.selected=-1;browser.status[0]=0;
        ConsolePaintOnline(s,&browser);
        if(!s->pixels)return;
        c=(ConsoleCanvas){.surface=s,.density=s->w/1280,.clip={0,0,s->w,s->h-1}};
        if(rules){
            ConsoleRect dialog=RulesDialog(v);
            ConsoleDialogBackdrop(&c,dialog);
            ConsoleText(&c,433,dialog.y+27,34,414,"LOBBY RULES",0xeaf0f6,1);
            for(int i=v->rulesFirst;i<v->count;i++){
                const OnlineRow *r=&v->rows[i];
                ConsoleRect box=ConsoleOnlineRow(v,i);
                if(r->action==OA_RULES_DONE || r->action==OA_BACK){
                    ConsoleDialogButton(&c,box,r->label,r->action==OA_RULES_DONE,i==v->selected);
                    continue;
                }
                if(i!=v->selected)PaintRule(&c,box,r,0);
            }
            if(v->selected>=v->rulesFirst && v->selected<v->count){
                const OnlineRow *r=&v->rows[v->selected];
                if(r->action!=OA_BACK && r->action!=OA_RULES_DONE)
                    PaintRule(&c,ConsoleOnlineRow(v,v->selected),r,1);
            }
            const char *hint=v->status;
            if(!*hint && !v->rows[v->rulesFirst].enabled)
                hint="Only the host can change rules before a race.";
            if(*hint)ConsoleText(&c,433,dialog.y+dialog.h-105,17,414,hint,0xc3cdd7,0);
            return;
        }
        ConsoleDialogBackdrop(&c,(ConsoleRect){400,206,480,309});
        ConsoleText(&c,433,233,34,414,"JOIN BY CODE",0xeaf0f6,1);
        ConsoleText(&c,433,285,19,414,"Enter the six-character lobby code.",0xc3cdd7,0);
        int field=v->count-3;
        if(v->selected==field)ConsoleFocusRing(&c,ConsoleOnlineRow(v,field));
        ConsoleInput(&c,ConsoleOnlineRow(v,field),NULL,v->rows[field].value,"7H2K9R",v->selected==field,v->editing==OA_CODE_INPUT?1+v->textSelected:0);
        ConsoleText(&c,433,395,18,414,v->status,v->editing==OA_CODE_INPUT?0xf0b1a5:0xc3cdd7,0);
        ConsoleDialogButton(&c,ConsoleOnlineRow(v,field+1),"Cancel",0,v->selected==field+1);
        ConsoleDialogButton(&c,ConsoleOnlineRow(v,field+2),"Join Lobby",1,v->selected==field+2);
        return;
    }
    if(v->screen==OS_RACE || v->screen==OS_CONFIRM_LEAVE){
        if(!ConsoleBeginPause(&c,s))return;
        int confirm=v->screen==OS_CONFIRM_LEAVE;
        int pauseRows=v->count-(confirm?2:0);
        ConsolePausePanel(&c,pauseRows);
        for(int i=0;i<pauseRows;i++)
            ConsolePauseButton(&c,pauseRows,i,v->rows[i].label,!confirm && i==v->selected);
        if(confirm)ConsolePauseConfirmation(&c,0,v->selected-pauseRows);
        return;
    }
    if(!((v->screen==OS_DRIVER_SETUP || v->screen==OS_RESULTS)?ConsoleBeginShowroom(&c,s):ConsoleBegin(&c,s)))return;
    if(v->screen==OS_RESULTS){
        if(v->hasGarageCar)ConsoleStudioWindow(&c,(ConsoleRect){ONLINE_GARAGE_X,ONLINE_GARAGE_Y,ONLINE_GARAGE_W,ONLINE_GARAGE_H});
        ConsoleFrame(&c,"RACE RESULTS",v->arcade?"Online Arcade":"Online",v->subtitle);
        ConsoleStudioWireframe(&c);
        float eventWidth=ConsoleTextWidth(v->resultEvent,18,0);
        ConsoleText(&c,1226-eventWidth,48,18,eventWidth+1,v->resultEvent,0xc3cedb,0);
        int compact=v->resultDrivers>3;
        int local=v->localResultNumber-1;
        if(local>=0 && local<v->resultDrivers){
            const OnlineRow *result=&v->rows[local];
            if(result->argument>=1 && result->argument<=3)
                ConsoleArtwork(&c,(ConsoleRect){54,compact?125:184,260,130},result->argument,1);
            else if(result->argument>0){
                char place[40];
                snprintf(place,sizeof(place),"Place %d",result->argument);
                ConsoleText(&c,54,166,49,740,place,0xeaf0f6,1);
            }
            ConsoleText(&c,54,compact?258:326,62,800,result->value,0xeaf0f6,CONSOLE_TEXT_BOLD);
        }else ConsoleText(&c,54,228,48,800,"Final standings",0xeaf0f6,1);
        for(int i=0;i<v->count;i++){
            const OnlineRow *r=&v->rows[i];ConsoleRect box=ConsoleOnlineRow(v,i);
            if(i>=v->resultDrivers){ConsoleResultButton(&c,box,r->label,r->action==OA_BACK,v->selected==i);continue;}
            ConsoleRectFill(&c,box,i==local?0x203044:0x16212d,225);
            if(i==local)ConsoleRectFill(&c,(ConsoleRect){box.x,box.y,3,box.h},0xd14241,255);
            if(r->argument>=1 && r->argument<=3)
                ConsoleArtwork(&c,(ConsoleRect){box.x+14,box.y+(box.h-28)/2,53,28},r->argument,1);
            else if(r->argument>0){
                char place[12];snprintf(place,sizeof(place),"%d",r->argument);
                ConsoleText(&c,box.x+16,box.y+(box.h-20)/2,20,46,place,0xdbe2eb,1);
            }
            float width=ConsoleTextWidth(r->value,19,0);
            float right=box.x+box.w-14;
            char name[112];snprintf(name,sizeof(name),"%s%s",r->label,i==local?" · YOU":"");
            ConsoleText(&c,box.x+81,box.y+(box.h-20)/2,20,box.w-109-width,name,0xe6edf3,0);
            ConsoleText(&c,right-width,box.y+(box.h-19)/2,19,width+1,r->value,0xdbe2eb,0);
        }
        return;
    }
    const char *status=v->status;
    if(v->screen==OS_ROOM && !*status){
        for(int i=0;i<v->count;i++)if(v->rows[i].action==OA_START)status=v->rows[i].detail;
    }
    if(v->screen==OS_DRIVER_SETUP && v->customizing){
        ConsoleFrame(&c,"Car Select","Online",status);
        ConsoleText(&c,54,122,27,750,v->subtitle,0xe0e6ed,1);
        ConsoleStudioWindow(&c,(ConsoleRect){ONLINE_PAINT_X,ONLINE_GARAGE_Y,ONLINE_GARAGE_W,ONLINE_GARAGE_H});
        ConsoleRectFill(&c,(ConsoleRect){880,122,344,510},0x16212d,255);
        ConsoleText(&c,902,149,32,300,"Customize",0xe9edf1,1);
        if(v->setupChanged)ConsoleText(&c,902,539,17,300,"Unsaved car setup",0xc4cdd7,0);
        for(int i=0;i<v->count;i++){
            const OnlineRow *r=&v->rows[i];ConsoleRect box=ConsoleOnlineRow(v,i);
            if(r->action==OA_PAINT_BODY || r->action==OA_PAINT_ACCENT){
                ConsoleRect header={box.x,box.y,box.w,44};
                int colour=v->paint[r->argument],open=v->openPalette==r->argument;
                ConsoleValueRow(&c,header,r->label,i==v->selected,1);
                if(colour>=0)ConsoleRoundSwatch(&c,(ConsoleRect){box.x+220,box.y+7,28,28},v->swatches[colour],0);
                else ConsoleText(&c,box.x+182,box.y+11,19,75,"Factory",0xdce2e9,0);
                ConsoleText(&c,box.x+270,box.y+9,22,25,open?"−":"+",0xdce2e9,0);
                for(int k=0;open && k<18;k++){
                    ConsoleRect swatch=ConsoleOnlineSwatch(box,k);
                    ConsoleRoundSwatch(&c,swatch,v->swatches[k],v->paint[r->argument]==k);
                }

            }else if(r->action==OA_GEARBOX){
                static const char *const gears[]={"AT","MT"};
                ConsoleChoice(&c,box,r->label,gears,2,!strcmp(r->value,"Manual"),v->selected==i);
            }else if(r->action==OA_TIRE_BALANCE){
                ConsoleDrawTires(&c,box,CONSOLE_TIRE_ONLINE,r->label,NULL,r->argument,5,
                                 v->selected==i,r->enabled);
            }else if(r->action==OA_APPLY_PAINT)ConsolePrimaryButton(&c,box,r->label,v->selected==i);
            else ConsoleButton(&c,box,r->label,v->selected==i,0);
        }
        return;
    }
    ConsoleFrame(&c,v->screen==OS_ROOMS?"ONLINE":v->screen==OS_ROOM?"":v->screen==OS_ARCADE?"":v->title,(v->screen==OS_ROOMS||v->screen==OS_ROOM||v->screen==OS_DRIVER_SETUP)?"Online":v->screen==OS_ARCADE?"Arcade":"",status);
    if(v->screen==OS_ROOMS){
        ConsoleStudioWireframe(&c);
        ConsoleRectFill(&c,(ConsoleRect){768,184,458,408},0x47515d,255);
        ConsoleRectFill(&c,(ConsoleRect){769,185,456,406},0x121c28,255);
        ConsoleText(&c,792,206,23,390,"YOUR CAR",0xe0e6ed,1);
        ConsoleText(&c,792,544,19,390,"Join a lobby to see its drivers and chat.",0xaebcca,0);
        ConsoleText(&c,54,178,33,692,"OPEN LOBBIES",0xe6ebef,CONSOLE_TEXT_BOLD_ITALIC);
        int hasRooms=0;
        for(int i=0;i<v->count;i++)if(v->rows[i].action==OA_JOIN)hasRooms=1;
        if(!hasRooms){
            ConsoleText(&c,54,240,24,690,"No open lobbies",0xe7edf1,0);
            ConsoleText(&c,54,278,19,690,"Create a lobby to race with friends.",0xb9c6d3,0);
        }
        ConsoleText(&c,1084,49,18,122,v->subtitle,0xcbd4db,0);
        ConsoleText(&c,54,651,22,820,"Race whenever you want",0xe6ebef,1);
        ConsoleText(&c,54,682,17,820,"Join an open Arcade race, or start with CPU drivers. Others can join as you race.",0xb6c1cd,0);
    }else if(v->screen!=OS_ROOM && v->screen!=OS_ARCADE)ConsoleText(&c,v->screen==OS_DRIVER_SETUP && v->rows[0].action==OA_CAR?924:54,v->screen==OS_DRIVER_SETUP && v->rows[0].action==OA_CAR?48:120,20,v->screen==OS_DRIVER_SETUP?194:ChatView(v)?(v->screen==OS_CHAT?920:710):1144,v->subtitle,0xbcc8d5,0);
    if(v->screen==OS_DRIVER_SETUP){
        ConsoleStudioWireframe(&c);
        if(v->hasGarageCar)
            ConsoleStudioWindow(&c,(ConsoleRect){ONLINE_GARAGE_X,ONLINE_GARAGE_Y,ONLINE_GARAGE_W,ONLINE_GARAGE_H});
        for(int i=0;i<v->count;i++)if(v->rows[i].action==OA_BROWSE_MODEL||v->rows[i].action==OA_CAR){
            ConsoleText(&c,54,186,18,330,v->garageMaker,0xd0d7df,0);
            ConsoleText(&c,54,210,56,330,v->rows[i].value,0xe7edf1,1);
            if(v->hasGarageCar){
                char grade[32];snprintf(grade,sizeof(grade),"GRADE %d  /  %s",v->garageGrade,v->garageManual?"MT":"AT");
                ConsoleText(&c,54,276,19,330,grade,0xc9d4df,0);
                if(v->garageMaker[0])ConsoleCarRatings(&c,v->garageRatings);
            }
            if(v->rows[i].action==OA_BROWSE_MODEL && !v->hasGarageCar)
                ConsoleText(&c,54,286,19,340,"The lobby chooses an available car.",0xb9c6d3,0);
        }
    }
    if(v->screen==OS_ROOM || v->screen==OS_ARCADE){
        int arcade=v->screen==OS_ARCADE;
        ConsoleText(&c,54,180,29,535,v->subtitle,0xe6ebef,1);
        if(v->roomClass>0){
            char label[32];snprintf(label,sizeof(label),"CLASS %d",v->roomClass);
            float width=ConsoleTextWidth(label,19,0);
            ConsoleText(&c,746-width,188,19,width+1,label,0xbcc8d5,0);
        }
        float right=1226;
        if(arcade || v->roomCapacity>0){
            char grid[32];snprintf(grid,sizeof(grid),"%d / %d",arcade?ONLINE_PLAYERS-v->cpuCount:v->roomDrivers,arcade?ONLINE_PLAYERS:v->roomCapacity);
            float width=ConsoleTextWidth(grid,21,0);
            ConsoleText(&c,right-width,48,21,width+2,grid,0xc3cdd7,0);
            right-=width+30;
        }
        if(arcade || v->lobbyCode[0]){
            char code[24];
            if(arcade)snprintf(code,sizeof(code),"%s",v->racing?"OPEN RACE":"NEXT RACE");
            else snprintf(code,sizeof(code),"CODE  %s",v->lobbyCode);
            float width=ConsoleTextWidth(code,16,CONSOLE_TEXT_MEDIUM)+20;
            right-=width;
            ConsoleRectFill(&c,(ConsoleRect){right,47,width,25},0xffffff,64);
            ConsoleRectFill(&c,(ConsoleRect){right+1,48,width-2,23},0x39424d,255);
            ConsoleText(&c,right+10,51,16,width-19,code,0xe7edf1,CONSOLE_TEXT_MEDIUM);
        }
        char title[sizeof(v->title)];
        snprintf(title,sizeof(title),"%s",arcade?"Arcade":v->title);
        for(char *ch=title;*ch;ch++)if(*ch>='a' && *ch<='z')*ch-='a'-'A';
        float titleX=98+ConsoleTextWidth(arcade?"Arcade":"Online",19,0);
        ConsoleText(&c,titleX,41,34,right-24-titleX,title,0xe9edf1,CONSOLE_TEXT_DISPLAY);
    }
    if(v->screen==OS_ROOM||v->screen==OS_ARCADE){
        int room=v->screen==OS_ROOM;
        float firstY=230,step=room?LobbyRowStep(v):41;
        int perColumn=room && v->participantCount>6?(v->participantCount+1)/2:room?6:4;
        int shown=v->participantCount;
        int cols=shown?(shown+perColumn-1)/perColumn:1;
        float width=704.0f/cols-12;
        for(int i=0;i<shown;i++){
            const OnlineParticipant *p=&v->participants[i];
            ConsoleRect row={54+(i/perColumn)*(width+12),firstY+(i%perColumn)*step,width,step-4};
            char driver[80],state[96];
            snprintf(driver,sizeof(driver),"%s%s%s",p->name,p->local?" · YOU":"",room && p->host?" · HOST":"");
            snprintf(state,sizeof(state),"%s   /   %s",p->car,!p->online?"OFFLINE":p->spectator?"SPECTATOR":p->ready?"READY":"NOT READY");
            if(v->screen==OS_ARCADE)snprintf(state,sizeof(state),"%s",!p->online?"OFFLINE":p->spectator?"WAITING FOR CAR":"ON GRID");
            ConsoleRectFill(&c,row,0x172430,245);
            float nameX=row.x+(cols==1?12:10),nameY=row.y+(cols==1?10:1);
            float nameSize=cols==1?21:19,nameSpace=cols==1?width*.5f-20:width-20;
            if(room && p->online && p->ping>=0){
                char ping[24];
                snprintf(ping,sizeof(ping),"%d ms",p->ping);
                float pingWidth=ConsoleTextWidth(ping,16,0);
                nameSpace-=pingWidth+12;
                float pingX=nameX+fminf(nameSpace,ConsoleTextWidth(driver,nameSize,0))+12;
                ConsoleText(&c,pingX,nameY+2,16,pingWidth+1,ping,0xacbbc8,0);
            }
            ConsoleText(&c,nameX,nameY,nameSize,nameSpace,driver,0xe4eaf0,0);
            if(cols==1){
                float stateWidth=fminf(width*.5f,ConsoleTextWidth(state,18,0));
                ConsoleText(&c,row.x+width-16-stateWidth,row.y+12,18,stateWidth+1,state,0xc0ccd7,0);
            }else{
                ConsoleText(&c,row.x+10,row.y+22,16,width-20,state,0xc0ccd7,0);
            }
        }
        if(v->cpuCount>0 || v->hiddenSpectators>0){
            char bots[96]="";
            if(v->cpuCount)snprintf(bots,sizeof(bots),"%d CPU driver%s fill%s the grid",v->cpuCount,v->cpuCount==1?"":"s",v->cpuCount==1?"s":"");
            if(v->hiddenSpectators){
                size_t used=strlen(bots);
                snprintf(bots+used,sizeof(bots)-used,"%s%d spectators",used?"  ·  ":"",v->hiddenSpectators);
            }
            float y=firstY+(shown<perColumn?shown:perColumn)*step;
            ConsoleRectFill(&c,(ConsoleRect){54,y,692,step-4},0x172430,245);
            ConsoleText(&c,70,y+10,18,665,bots,0xb3bfca,0);
        }
    }
    for(int i=0;i<v->count;i++){const OnlineRow *r=&v->rows[i];ConsoleRect box=ConsoleOnlineRow(v,i);int selected=i==v->selected;
        if(ChatView(v)&&(r->action==OA_CHAT||r->action==OA_CHAT_SCROLL))continue;
        if(v->screen==OS_PLAYERS && r->action!=OA_BACK){
            ConsoleRectFill(&c,box,i?0x172430:0x121c28,245);
            float width=fminf(box.w*.55f,ConsoleTextWidth(r->value,18,0));
            ConsoleText(&c,box.x+14,box.y+(box.h-20)*.5f,20,box.w-width-42,r->label,0xe4eaf0,0);
            ConsoleText(&c,box.x+box.w-14-width,box.y+(box.h-18)*.5f,18,width+1,r->value,0xc0ccd7,0);
            continue;
        }
        if((v->screen==OS_ARCADE && r->action==OA_PLAYERS) || (v->screen==OS_ROOM && (r->action==OA_DRIVER_SETUP || r->action==OA_ROOM_SETTINGS || r->action==OA_PLAYERS))){
            ConsoleDialogButton(&c,box,r->label,0,selected);
            if(!r->enabled)ConsoleRectFill(&c,box,0x090d12,120);
            continue;
        }
        if(v->screen==OS_ROOMS && (r->action==OA_QUICK_ROOM || r->action==OA_JOIN_BY_CODE ||
           r->action==OA_PROFILE_OPTIONS || r->action==OA_BACK)){
            ConsoleDialogButton(&c,box,r->label,0,selected);
            continue;
        }
        if(v->screen==OS_ROOMS&&r->action==OA_JOIN){
            ConsoleRectFill(&c,box,selected?0xe1e6ec:0x45505c,255);
            ConsoleRectFill(&c,(ConsoleRect){box.x+1,box.y+1,box.w-2,box.h-2},selected?0x384757:0x17222f,255);
            if(selected)ConsoleRectFill(&c,(ConsoleRect){box.x,box.y,4,box.h},0xc73337,255);
            float top=box.y+(box.h>60?15:3);
            ConsoleText(&c,box.x+18,top,24,box.w-130,r->label,0xe7edf1,1);
            float occupancy=ConsoleTextWidth(r->value,21,0);
            ConsoleText(&c,box.x+box.w-18-occupancy,top,21,occupancy+1,r->value,0xcbd6df,0);
            ConsoleText(&c,box.x+18,top+27,17,box.w-36,r->detail,0xb9c6d3,0);
            continue;
        }
        if(v->screen==OS_ROOMS&&r->action==OA_DRIVER_SETUP){
            ConsoleText(&c,792,246,33,390,r->value,0xe7edf1,1);
            ConsoleText(&c,792,287,18,390,r->detail,0xaebcca,0);
            ConsoleRectFill(&c,box,selected?0xe3e9ed:0x46505c,255);
            ConsoleRectFill(&c,(ConsoleRect){box.x+1,box.y+1,box.w-2,box.h-2},selected?0x364655:0x141e29,255);
            float labelWidth=ConsoleTextWidth("Change Car",21,1);
            ConsoleText(&c,box.x+(box.w-labelWidth)*.5f,box.y+11,21,labelWidth+1,"Change Car",0xe7edf1,1);
            continue;
        }
        if(v->screen==OS_DRIVER_SETUP && (r->action==OA_BROWSE_MODEL || r->action==OA_CAR)){
            const char *names[]={r->label,r->value,r->detail};
            for(int j=0;j<3;j++){
                if(!names[j][0])continue;
                ConsoleRect tile={box.x+j*box.w/3,box.y,box.w/3-4,box.h};
                ConsoleCarTile(&c,tile,j==1?v->garageMaker:j==0?"PREVIOUS":"NEXT",names[j],j==1);
            }
            if(r->enabled){
                ConsoleChevron(&c,OnlineGarageArrow(-1),-1,selected?2:1);
                ConsoleChevron(&c,OnlineGarageArrow(1),1,selected?2:1);
            }
            if(selected && r->enabled)ConsoleRectFill(&c,(ConsoleRect){box.x+box.w/3,box.y-3,box.w/3-4,2},0xf2f5f8,255);
            continue;
        }
        if(v->screen==OS_DRIVER_SETUP && (r->action==OA_PREFERRED_CAR || (r->action==OA_BACK && v->rows[0].action==OA_CAR))){
            ConsolePrimaryButton(&c,box,r->label,selected);continue;
        }
        if((v->screen==OS_ROOM && (r->action==OA_LEAVE_ROOM || (r->action==OA_READY && box.x<1042))) ||
           (v->screen==OS_ARCADE && r->action==OA_LEAVE_ARCADE)){
            ConsoleDialogButton(&c,box,r->action==OA_LEAVE_ROOM?"Leave Lobby":r->label,0,selected);
            continue;
        }
        if((v->screen==OS_ROOMS && r->action==OA_ARCADE) ||
           (v->screen==OS_ROOM && (r->action==OA_READY || r->action==OA_START || r->action==OA_WATCH)) ||
           (v->screen==OS_ARCADE && r->action==OA_RESUME)){
            const char *label=r->action==OA_ARCADE?"Find a Race":r->label;
            ConsolePrimaryButton(&c,box,label,selected);
            if(!r->enabled)ConsoleRectFill(&c,box,0x090d12,150);
            continue;
        }
        if(r->editable)ConsoleInput(&c,box,r->label,r->value,"Type here...",selected,v->editing==(int)r->action?1+v->textSelected:0);
        else if(r->value[0]&&r->action!=OA_ARCADE){const char *const *names;int current;int choices=ConsoleOnlineChoices(r,&names,&current);if(choices)ConsoleChoice(&c,box,r->label,names,choices,current,selected);else ConsoleValue(&c,box,r->label,r->value,selected,r->enabled&&ConsoleOnlineAdjustable(r->action),-1); }
        else ConsoleButton(&c,box,r->action==OA_ARCADE?"Find a Race":r->label,selected,0);
        if(!r->enabled&&r->action!=OA_NONE)ConsoleRectFill(&c,box,0x090d12,120);
    }
    if(ChatView(v)&&v->screen!=OS_ROOMS){
        ConsoleRect p=OnlineChatPanel(v);
        float x=p.x+21,width=p.w-42;
        ConsoleRectFill(&c,p,0x47515d,255);
        ConsoleRectFill(&c,(ConsoleRect){p.x+1,p.y+1,p.w-2,p.h-2},0x121c28,255);
        ConsoleText(&c,x,p.y+18,23,width,v->arcade?"COMMUNITY CHAT":"LOBBY CHAT",0xe0e6ed,1);
        if(v->chatOffset)ConsoleText(&c,x+width-108,p.y+20,16,108,"Older messages",0xb8c4cf,0);
        PaintHistory(&c,v,x,width,p.y+60,p.y+p.h-81);
        for(int i=0;i<v->count;i++)if(v->rows[i].action==OA_CHAT){
            ConsoleRect box=ConsoleOnlineRow(v,i);
            if(i==v->selected)ConsoleFocusRing(&c,box);
            ConsoleInput(&c,box,NULL,v->rows[i].value,"Write a message…",i==v->selected,v->editing==OA_CHAT?1+v->textSelected:0);
        }
    }
}
