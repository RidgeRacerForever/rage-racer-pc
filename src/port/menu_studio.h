#ifndef RAGE_MENU_STUDIO_H
#define RAGE_MENU_STUDIO_H
#include <math.h>
enum { ONLINE_PAINT_X=42, ONLINE_GARAGE_X=390, ONLINE_GARAGE_Y=169, ONLINE_GARAGE_W=832, ONLINE_GARAGE_H=398 };

/* Normalized design coordinates, shared by menu chrome and its 3D stage. */
typedef struct MenuStudioColor { float r,g,b; } MenuStudioColor;

static inline MenuStudioColor MenuStudioMix(MenuStudioColor a,MenuStudioColor b,float t){
    return (MenuStudioColor){a.r+(b.r-a.r)*t,a.g+(b.g-a.g)*t,a.b+(b.b-a.b)*t};
}

static inline MenuStudioColor MenuStudioBackdrop(float x,float y){
    /* CSS farthest-corner ellipse at 68% 23%, followed by the two scrims. */
    float dx=(x-.68f)/.68f,dy=(y-.23f)/.77f;
    float radius=fminf(1,sqrtf(.5f*(dx*dx+dy*dy)));
    MenuStudioColor center={116,119,122},mid={52,55,59},edge={21,25,30};
    MenuStudioColor color=radius<.57f?MenuStudioMix(center,mid,radius/.57f):
                                      MenuStudioMix(mid,edge,(radius-.57f)/.43f);
    color=MenuStudioMix(color,(MenuStudioColor){8,14,24},fmaxf(0,(y-.70f)/.30f)*207/255);
    /* Interpolate premultiplied gradient stops, including transparent black. */
    float left=fmaxf(0,1-x/.42f)*206/255;
    float middle=fmaxf(0,fminf(x/.42f,(.68f-x)/.26f))*69/255;
    float under=1-left-middle;
    return (MenuStudioColor){color.r*under+11*left+17*middle,
                             color.g*under+16*left+23*middle,
                             color.b*under+25*left+32*middle};
}

/* The lit showroom floor reaches the right edge behind the car. The dark
 * footer fades in below the contact patch, leaving the tyre edges legible. */
static inline unsigned MenuShowroomShade(float x,float y) {
    float vertical=y-.40f;
    float light=(15+90*x)*(1-.9f*vertical*vertical);
    float fade=fminf(1,fmaxf(0,(y-.61f)/.39f));
    float floorShade=14+light*(1-.90f*fade*fade*(3-2*fade));
    /* The far edge of the studio floor meets the backdrop just above the car. */
    float offset=x-.64f;
    float horizon=.169f+.047f*offset*offset;
    if(y>=horizon+.002f)return (unsigned)floorShade;
    float wall=MenuStudioBackdrop(x,y).r;
    float mix=fmaxf(0,(y-horizon+.002f)/.004f);
    return (unsigned)(wall+(floorShade-wall)*mix);
}
#endif
