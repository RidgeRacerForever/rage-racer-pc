#include "console_settings.h"
#include "console_controls.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
void ConsoleSettingsLayout(int w,int h,OverlayLayout *out){float scale=fminf(w/1280.0f,h/720.0f)*(ConsoleInterfaceScale()/100.0f);out->scale=scale;out->w=(int)(1280*scale);out->h=(int)(720*scale);out->x=(w-out->w)/2;out->y=(h-out->h)/2;}
static ConsoleRect Category(int i){return (ConsoleRect){54,185+i*51.0f,245,46};}
static ConsoleRect Setting(int page,int i){
    float height=page==OVERLAY_PAGE_AUDIO?68:page==OVERLAY_PAGE_GRAPHICS?62:48;
    return (ConsoleRect){334,230+i*height,892,height};
}
static const ConsoleRect trophyBack={54,648,112,42};
static int ReturnsToPause(const OverlayModel *m){return m->raceContext && m->page!=OVERLAY_PAGE_BINDINGS;}
static ConsoleRect SettingsBack(const OverlayModel *m){return (ConsoleRect){54,648,ReturnsToPause(m)?126:84,42};}
static const ConsoleRect settingsReset={1034,178,192,34};
static ConsoleRect RecordCourseTab(int i) { return (ConsoleRect){54 + i * 293, 151, 290, 36}; }
static const ConsoleRect recordsDone = {1040,648,184,42};
static ConsoleRect RecordFilter(int i){
    return (ConsoleRect){54+i*114+(i>=2?18:0),197,111,38};
}
static ConsoleSegments SettingSegments(ConsoleRect row,const OverlaySetting *setting){
    return (ConsoleSegments){row,setting->names,setting->count,CONSOLE_SEGMENTS_COMPACT};
}
static const ConsoleRect packButton={486,441,308,43};
static void PaintPackDialog(ConsoleCanvas *c,const OverlayModel *m){
    int working=m->packDownloader==1;
    ConsoleDialogBackdrop(c,(ConsoleRect){328,205,624,308});
    ConsoleText(c,362,234,34,556,"RAGE RACER HD",0xeaf0f6,1);
    ConsoleText(c,362,300,24,540,m->packPhase,0xdce3eb,0);
    if(working && m->packProgressKnown){
        int percent=m->packPercent<0?0:m->packPercent>100?100:m->packPercent;
        ConsoleRect bar={362,350,556,8};
        ConsoleRectFill(c,bar,0x354355,255);
        bar.w*=percent/100.f;
        ConsoleRectFill(c,bar,0xd6dde6,255);
        char text[80];
        snprintf(text,sizeof(text),"%d%%",percent);
        ConsoleText(c,918-ConsoleTextWidth(text,19,0),370,19,70,text,0xdce3eb,0);
        if(m->packCanCancel && m->packTotalBytes){
            snprintf(text,sizeof(text),"%.1f / %.1f MB",m->packDownloadedBytes/1e6,m->packTotalBytes/1e6);
            ConsoleText(c,362,370,19,440,text,0xc3cedb,0);
        }
    }else if(!working){
        const char *text=m->packStatus;
        for(float y=341;*text && y<429;y+=22){
            size_t bytes=ConsoleFitLine(text,19,556);
            char line[sizeof(m->packStatus)];
            memcpy(line,text,bytes);line[bytes]=0;
            ConsoleText(c,362,y,19,557,line,0xc3cedb,0);
            text+=bytes;while(*text==' ')text++;
        }
    }
    if(!working || m->packCanCancel)
        ConsoleDialogButton(c,packButton,working?"Cancel Download":"Back to Packs & Data",!working,1);
}
static const ConsoleRect recordsBack = {54,648,84,42};

void ConsoleConfirmation(ConsoleCanvas *c,const char *title,const char *message,const char *left,const char *right,int choice){
    ConsoleDialogBackdrop(c,PauseConfirmationBounds());
    ConsoleText(c,433,284,34,414,title,0xeaf0f6,1);
    ConsoleText(c,433,338,20,414,message,0xc3cdd7,0);
    ConsoleDialogButton(c,PauseConfirmButton(0),left,right==NULL,choice==0);
    if(right)ConsoleDialogButton(c,PauseConfirmButton(1),right,1,choice==1);
}

void ConsolePauseConfirmation(ConsoleCanvas *c,int restart,int choice){
    ConsoleConfirmation(c,restart?"RESTART RACE?":"LEAVE THIS RACE?",
                 restart?"The current race will start again.":"Progress in the current race will be lost.",
                 restart?"Cancel":"Keep Racing",restart?"Restart":"Leave Race",choice);
}

static void PaintTrophies(ConsoleCanvas *c,const OverlayModel *m){
    ConsoleFrame(c,"TROPHIES","Gameplay","");
    ConsoleStudioWireframe(c);
    for(int i=0;i<m->trophyCount;i++){
        int extra=i>=5,column=extra?i-5:i;
        float sectionY=extra?364:145;
        if(!column)ConsoleText(c,54,sectionY,29,800,extra?"Extra Grand Prix":"Grand Prix",0xe7edf1,1);
        ConsoleRect card={54+column*197,sectionY+44,186,140};
        int place=m->trophyPlace[i];
        ConsoleRectFill(c,card,0x16212d,224);
        char label[48];
        snprintf(label,sizeof(label),"Class %d",column+1);
        ConsoleText(c,card.x+14,card.y+12,22,157,label,place<0?0x9ca9b6:0xe7edf1,1);
        if(place>0 && place<=3){
            ConsoleArtwork(c,(ConsoleRect){card.x+13,card.y+40,112,56},place,1);
            snprintf(label,sizeof(label),"%d %s",m->trophyClears[i],m->trophyClears[i]==1?"win":"wins");
        }else snprintf(label,sizeof(label),"%s",place<0?"Locked":"No medal yet");
        ConsoleText(c,card.x+14,card.y+105,19,157,label,0xbac5d0,0);
    }
    ConsolePrimaryButton(c,trophyBack,"Back",1);
}
void ConsolePaintSettings(OverlaySurface *surface,const OverlayModel *m){
    ConsoleCanvas c;
    int pause=m->pauseRoot && !m->courseRecordsOpen && !m->displayConfirm;
    if(!(pause?ConsoleBeginPause(&c,surface):ConsoleBegin(&c,surface)))return;
    if (m->courseRecordsOpen) {
        ConsoleStudioWireframe(&c);
        ConsoleFrame(&c,"RECORDS",m->recordMode,"");
        char context[96];
        snprintf(context,sizeof(context),"%s  /  %s  /  ALL CLASSES",m->records.courses[m->recordCourse],
                 m->recordReverse?"Reverse":"Forward");
        ConsoleText(&c,1226-ConsoleTextWidth(context,18,0),48,18,520,context,0xc3cdd8,0);
        ConsoleText(&c,54,119,17,290,"COURSE   ← →",0xbac5d0,0);
        for (int i = 0; i < OVERLAY_RECORD_COURSES; i++)
            ConsoleSegmentTab(&c,RecordCourseTab(i),m->records.courses[i],i==m->recordCourse);
        ConsoleText(&c,54,259,36,680,m->recordLap?"LAP RECORDS":"COURSE RECORDS",0xe7edf1,1);
        const char *filters[]={"Forward","Reverse","Race","Lap"};
        for(int i=0;i<4;i++){
            ConsoleRect tab=RecordFilter(i);
            ConsoleSegmentTab(&c,tab,filters[i],i==(i<2?m->recordReverse:2+m->recordLap));
        }
        const OverlayRecordRow *rows=m->records.rows[m->recordReverse][m->recordLap][m->recordCourse];
        for (int i = 0; i < OVERLAY_RECORD_ROWS; i++) {
            ConsoleRecordRow(&c,i,rows[i].driver,rows[i].time);
        }
        ConsoleDialogButton(&c,recordsBack,"Back",0,0);
        ConsolePrimaryButton(&c,recordsDone,"Done",1);
        return;
    }
    if(m->pauseRoot){
        ConsolePausePanel(&c,PAUSE_COUNT);
        const char *labels[]={"Resume","Restart race","Options","Race setup","Main menu"};
        for(int i=0;i<PAUSE_COUNT;i++)
            ConsolePauseButton(&c,PAUSE_COUNT,i,labels[i],!m->pauseConfirm && m->pauseChoice==i);
        if(m->pauseConfirm){
            int restart=m->pauseConfirm==PAUSE_ACTION_RESTART;
            ConsolePauseConfirmation(&c,restart,m->pauseChoice);
        }


        return;
    }
    int count;const OverlaySetting *settings=OverlayModelSettings(m,&count);
    const char *help=!m->categoryFocus && m->selected<count?settings[m->selected].help:"";
    if(!m->showRecords){
        ConsoleStudioWireframe(&c);
        ConsoleFrame(&c,"OPTIONS","SYSTEM",m->packDownloader?"":m->settingsStatus[0]?m->settingsStatus:help);
        if(!m->displayConfirm && !m->settingsStatus[0] && m->page!=OVERLAY_PAGE_MODS && m->page!=OVERLAY_PAGE_GAMEPLAY){
            const char *save=m->page==OVERLAY_PAGE_BINDINGS || (m->page==OVERLAY_PAGE_AUDIO && !m->categoryFocus && m->selected>0)?"Saved with game progress":"Changes saved automatically";
            if(m->page==OVERLAY_PAGE_AUDIO && m->categoryFocus)save="";
            ConsoleText(&c,1226-ConsoleTextWidth(save,17,0),671,17,270,save,0xc4ced9,0);
        }
        ConsoleText(&c,1150,48,17,76,"SETTINGS",0xc4ced9,0);
    }
    if(m->showRecords){PaintTrophies(&c,m);return;}
    ConsoleRectFill(&c,(ConsoleRect){334,230,892,Setting(m->page,0).h*count},0x141d29,190);
    for(int i=0;i<OVERLAY_CATEGORY_COUNT;i++){
        int active=m->page==g_OverlayCategories[i] || (m->page==OVERLAY_PAGE_BINDINGS && g_OverlayCategories[i]==OVERLAY_PAGE_CONTROLS);
        ConsoleRect tab=Category(i);
        int focused=active && m->categoryFocus;
        unsigned background=active?(focused?0xe1e6eb:0xc4ced8):0x111b28;
        if(focused)ConsoleFocusRing(&c,tab);
        ConsoleRectFill(&c,tab,background,active?255:202);
        if(active)ConsoleRectFill(&c,(ConsoleRect){tab.x,tab.y,4,tab.h},0xce383d,255);
        ConsoleText(&c,tab.x+18,tab.y+12,22,tab.w-30,OverlayPageName(g_OverlayCategories[i]),active?0x13202c:0xbbc5d2,0);
    }
    ConsoleText(&c,334,181,32,892,OverlayPageName(m->page),0xe7edf1,1);
    for(int i=0;i<count;i++){
        const OverlaySetting *setting=&settings[i];
        int index=setting->get(&m->values),focused=!m->categoryFocus && m->selected==i;
        if(index<0)index=0;
        if(index>=setting->count)index=setting->count-1;
        ConsoleRect row=Setting(m->page,i);
        ConsoleSegments segments=SettingSegments(row,setting);
        if(!setting->slider && ConsoleSegmentsFit(segments)){
            ConsoleDrawSegments(&c,segments,setting->label,index,focused);
        }else{
            float slider=setting->slider && setting->count>1?(float)index/(setting->count-1):-1;
            ConsoleValue(&c,row,setting->label,setting->names[index],focused,setting->count>1,slider);
        }
    }
    if(m->page!=OVERLAY_PAGE_MODS)
        ConsoleDialogButton(&c,settingsReset,m->resetUndo?"Undo Reset":"Restore Category",0,!m->categoryFocus && m->selected==count);
    ConsoleDialogButton(&c,SettingsBack(m),ReturnsToPause(m)?"Pause Menu":"Back",0,
                        !m->categoryFocus && m->selected==OverlayModelRowCount(m)-1);
    if(m->page==OVERLAY_PAGE_MODS && !m->packDownloader && m->packStatus[0])ConsoleText(&c,334,516,17,810,m->packStatus,0xaabf95,0);
    if(m->displayConfirm){
        char message[80];
        snprintf(message,sizeof(message),"Reverting in %d %s.",m->displaySeconds,m->displaySeconds==1?"second":"seconds");
        ConsoleConfirmation(&c,"KEEP DISPLAY MODE?",message,"Revert","Keep",m->displayChoice);
        return;
    }
    if(m->packDownloader)PaintPackDialog(&c,m);
}
void ConsoleSettingsPointer(OverlayModel *m,float x,float y,int click,unsigned now){
    if(click<0){m->sliderDragging=0;return;}
    if(click==1)m->sliderDragging=0;
    if(click==2&&!m->sliderDragging)return;
    if(m->displayConfirm || (m->pauseRoot && !m->courseRecordsOpen)){
        int dialog=m->displayConfirm || m->pauseConfirm;
        int *choice=m->displayConfirm?&m->displayChoice:&m->pauseChoice;
        for(int i=0;i<(dialog?2:PAUSE_COUNT);i++){
            ConsoleRect button=dialog?PauseConfirmButton(i):ConsolePauseRow(PAUSE_COUNT,i);
            if(!ConsoleContains(button,x,y))continue;
            if(*choice!=i){*choice=i;m->dirty=1;}
            if(click==1)OverlayModelDo(m,OVERLAY_ACTIVATE,now);
            break;
        }
        return;
    }
    if (m->courseRecordsOpen) {
        if (click == 1) {
            for (int i = 0; i < OVERLAY_RECORD_COURSES; i++)
                if (ConsoleContains(RecordCourseTab(i),x,y)) { m->recordCourse=i; m->dirty=1; }
            for(int i=0;i<4;i++)if(ConsoleContains(RecordFilter(i),x,y)){
                if(i<2)m->recordReverse=i;
                else m->recordLap=i-2;
                m->dirty=1;
            }
            if ((ConsoleContains(recordsDone,x,y) || ConsoleContains(recordsBack,x,y))) OverlayModelDo(m,OVERLAY_CLOSE,now);
        }
        return;
    }
    if(m->showRecords){if(click==1&&ConsoleContains(trophyBack,x,y))OverlayModelDo(m,OVERLAY_CLOSE,now);return;}
    if(!click && m->categoryFocus)return;
    if(m->packDownloader){if(click==1 && (m->packCanCancel || m->packDownloader!=1) && ConsoleContains(packButton,x,y))OverlayModelDo(m,OVERLAY_ACTIVATE,now);return;}
    for(int i=0;click!=2 && i<OVERLAY_CATEGORY_COUNT;i++)if(ConsoleContains(Category(i),x,y)){if(click==1){OverlayModelSwitchPage(m,g_OverlayCategories[i]);m->categoryFocus=1;m->dirty=1;}return;}
    int count;const OverlaySetting *settings=OverlayModelSettings(m,&count);
    for(int i=0;i<count;i++)if(click==2?m->sliderDragging==i+1:ConsoleContains(Setting(m->page,i),x,y)){
        OverlayModelSelect(m,i);if(!click)return;
        if(settings[i].count==1){if(click==1)OverlayModelDo(m,OVERLAY_ACTIVATE,now);return;}
        ConsoleSegments segments=SettingSegments(Setting(m->page,i),&settings[i]);
        if(!settings[i].slider && ConsoleSegmentsFit(segments)){
            int target=ConsoleSegmentsHit(segments,x,y);
            if(click==1 && target>=0)OverlayModelSetValue(m,i,target,now);
            return;
        }
        if(settings[i].slider){
            ConsoleRect rail=ConsoleSliderRail(Setting(m->page,i));
            if(click==2 || (x>=rail.x-3 && x<=rail.x+rail.w+3)){
                m->sliderDragging=i+1;
                OverlayModelSetValue(m,i,ConsoleSliderIndex(rail,x,settings[i].count),now);
            }
            return;
        }
        if(click==1){
            int direction=ConsoleSelectorDirection(Setting(m->page,i),x,y);
            if(direction)OverlayModelDo(m,direction<0?OVERLAY_LEFT:OVERLAY_RIGHT,now);
        }
        return;
    }
    int action=-1;
    if(ConsoleContains(SettingsBack(m),x,y))action=OverlayModelRowCount(m)-1;
    else if(m->page!=OVERLAY_PAGE_MODS && ConsoleContains(settingsReset,x,y))action=count;
    if(action>=0){
        OverlayModelSelect(m,action);
        if(click==1)OverlayModelDo(m,OVERLAY_ACTIVATE,now);
    }
}
