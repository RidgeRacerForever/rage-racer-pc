#include "online/model.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

void OnlineOpen(void);
void OnlineShutdown(void);

#define CHECK(condition) do { if (!(condition)) { fprintf(stderr,"menu check failed: %s\n",#condition); return 1; } } while (0)

int main(void) {
    OnlineView nav={.screen=OS_ROOM,.selected=-1,.count=4};
    CHECK(OnlineNextRow(&nav,1)==-1);
    nav.rows[0].enabled=nav.rows[2].enabled=1;
    CHECK(OnlineNextRow(&nav,-1)==2 && OnlineNextRow(&nav,1)==0);
    nav.selected=0;
    CHECK(OnlineNextRow(&nav,1)==2);
    nav.screen=OS_CONFIRM_LEAVE;
    nav.selected=2;
    CHECK(OnlineNextRow(&nav,-1)==2 && OnlineNextRow(&nav,1)==2);
    nav.count=0;
    CHECK(OnlineNextRow(&nav,-1)==-1);
    OnlineView browser={.screen=OS_ROOMS,.selected=2,.count=8};
    OnlineAction actions[]={OA_ARCADE,OA_JOIN,OA_JOIN,OA_QUICK_ROOM,OA_JOIN_BY_CODE,OA_PROFILE_OPTIONS,OA_DRIVER_SETUP,OA_BACK};
    for(int i=0;i<8;i++)browser.rows[i]=(OnlineRow){.action=actions[i],.enabled=1,.argument=i};
    CHECK(OnlineBrowserMove(&browser,1,1)==6);
    browser.selected=6;
    CHECK(OnlineBrowserMove(&browser,1,-1)==2);
    browser.rows[2].argument=100;
    CHECK(OnlineBrowserMove(&browser,1,-1)==1);
    browser.selected=2;
    CHECK(OnlineNextRow(&browser,1)==3);
    browser.selected=3;
    CHECK(OnlineBrowserMove(&browser,1,1)==4 && OnlineNextRow(&browser,-1)==2);
    OnlineView joining={.racing=1,.arcade=1,.localSeat=-1};
    CHECK(OnlineViewJoining(&joining));
    joining.raceReady=1;joining.takeoverSeconds=3;
    CHECK(OnlineViewJoining(&joining));
    joining.localSeat=0;joining.takeoverSeconds=0;
    CHECK(!OnlineViewJoining(&joining));
    joining.racing=0;joining.raceReady=0;
    CHECK(!OnlineViewJoining(&joining));
    joining=(OnlineView){.racing=1,.raceReady=1,.localSeat=0};joining.hud[0]=1;
    CHECK(OnlineViewStarting(&joining));
    joining.hud[0]=2;CHECK(!OnlineViewStarting(&joining));
    joining.hud[0]=1;joining.finishing=1;CHECK(!OnlineViewStarting(&joining));
    CHECK(SDL_Init(SDL_INIT_EVENTS));
    OnlineOpen();
    const OnlineView *v=OnlineViewState();
    CHECK(v->screen==OS_PROFILE && v->count==4);
    CHECK(v->rows[0].action==OA_ARCADE && v->rows[0].enabled);
    CHECK(v->rows[1].action==OA_GUEST);
    for(int i=0;i<v->count;i++)CHECK(!v->rows[i].editable);
    OnlineActionDo(OA_PROFILE_OPTIONS,0,0);
    CHECK(OnlineViewState()->screen==OS_PROFILE_OPTIONS);
    OnlineActionDo(OA_NAME,0,0);
    OnlineText(" Test");
    OnlineFinishEditing();
    CHECK(!strcmp(OnlineViewState()->rows[0].value,"Racer Test"));
    OnlineActionDo(OA_NAME,0,0);
    OnlineSelectText();
    CHECK(v->textSelected);
    OnlineText("This string is deliberately too long for the driver name field and should be rejected.");
    CHECK(v->textSelected && !strcmp(OnlineViewState()->rows[0].value,"Racer Test"));
    OnlineText("Alex");
    CHECK(!v->textSelected && !strcmp(OnlineViewState()->rows[0].value,"Alex"));
    OnlineSelectText();
    OnlineBackspace();
    CHECK(!v->textSelected && !OnlineViewState()->rows[0].value[0]);
    OnlineCancelEditing();
    CHECK(!strcmp(OnlineViewState()->rows[0].value,"Racer Test"));
    OnlineActionDo(OA_ACCOUNT,0,0);
    CHECK(OnlineViewState()->screen==OS_ACCOUNT);
    CHECK(v->rows[1].action==OA_PASSWORD && v->rows[2].action==OA_LOGIN);
    OnlineActionDo(OA_BACK,0,0);
    CHECK(OnlineViewState()->screen==OS_PROFILE_OPTIONS && v->active);
    OnlineActionDo(OA_CONNECTION,0,0);
    CHECK(OnlineViewState()->screen==OS_CONNECTION && v->rows[0].action==OA_SERVER);
    OnlineActionDo(OA_BACK,0,0);
    OnlineActionDo(OA_BACK,0,0);
    CHECK(OnlineViewState()->screen==OS_PROFILE && v->selected==0 && v->active);
    OnlineActionDo(OA_BACK,0,0);
    CHECK(!OnlineViewState()->active);
    OnlineShutdown();
    SDL_Quit();
    return 0;
}
