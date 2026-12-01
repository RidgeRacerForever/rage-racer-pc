#include "main_menu_ui.h"
#include "console_ui.h"
#include "console_settings.h"
#include <stddef.h>
#include <stdio.h>
static const unsigned char *s_logo;
static int s_logoW,s_logoH;
void MainMenuSetLogo(const unsigned char *rgba,int width,int height){s_logo=rgba;s_logoW=width;s_logoH=height;}
int MainMenuPaint(OverlaySurface *surface,int width,int height,const MainMenuState *state){
    (void)width;(void)height;ConsoleCanvas c;if(!ConsoleBeginShowroom(&c,surface))return 0;
    MainMenuRect studio=MainMenuStudioRect();
    ConsoleStudioWindow(&c,(ConsoleRect){studio.x,studio.y,studio.w,studio.h});
    ConsoleStudioWireframe(&c);
    const MainMenuCar *car=MainMenuDisplayCar();
    char caption[96];snprintf(caption,sizeof(caption),"%s %s",car->maker,car->name);
    float captionWidth=ConsoleTextWidth(caption,24,1);
    ConsoleText(&c,1215-captionWidth,539,24,captionWidth+1,caption,0xe6eaee,1);
    ConsoleText(&c,1215-ConsoleTextWidth("GARAGE",15,0),568,15,100,"GARAGE",0xa6b3c1,0);
    for(int i=0;i<TITLE_MENU_ITEM_COUNT;i++){
        if(i==TITLE_MENU_EXTRA_GRAND_PRIX&&!state->extraUnlocked)continue;
        MainMenuRect r=MainMenuRow(CONSOLE_W,CONSOLE_H,i,state->extraUnlocked);
        ConsoleRect button={r.x,r.y,r.w,r.h};
        if(i<TITLE_MENU_RECORDS)
            ConsoleButton(&c,button,MainMenuLabel(i),i==state->selected,1);
        else
            ConsoleDialogButton(&c,button,MainMenuLabel(i),0,i==state->selected);
    }
    const char *edition="RAGE RACER / MODERN";
    float editionWidth=ConsoleTextWidth(edition,15,0);
    ConsoleText(&c,1222-editionWidth,647,15,editionWidth+1,edition,0x9eacba,0);
    if (s_logoW > 0 && s_logoH > 0) {
        MainMenuRect first=MainMenuRow(CONSOLE_W,CONSOLE_H,TITLE_MENU_GRAND_PRIX,state->extraUnlocked);
        float logoWidth=245, logoHeight=logoWidth*s_logoH/s_logoW;
        ConsoleImage(&c,(ConsoleRect){first.x+(first.w-logoWidth)*.5f,
            first.y-23-logoHeight,logoWidth,logoHeight},s_logo,s_logoW,s_logoH);
    }
    if(state->quitDialog)ConsoleConfirmation(&c,"QUIT RAGE RACER?","Return to desktop.","Cancel","Quit",state->quitDialog-1);
    if(state->opacity<1)for(size_t i=0;i<(size_t)surface->w*(surface->h-1)*4;i++)if(i%4!=3)surface->pixels[i]=(unsigned char)(surface->pixels[i]*state->opacity);
    return 1;
}
