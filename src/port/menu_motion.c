#include "menu_motion.h"
int MenuMotionObserve(MenuMotion *m,unsigned key,uint64_t now,int back,int fast,int reduced){
    if(!m->initialized){m->key=key;m->initialized=1;return 0;}if(m->key==key)return 0;
    m->previous=m->key;m->key=key;m->start=now;m->direction=back?-1:1;m->duration=reduced?70u:back?190u:240u;if(fast)m->duration/=2;m->travel=44;return 1;
}
void MenuMotionSetDrawer(MenuMotion *motion,int fast,int reduced){
    motion->duration=reduced?70:260;
    if(fast)motion->duration/=2;
    motion->travel=32;
}
/* Invert the time component of the mockup's cubic-bezier(.18,.75,.2,1). */
static float MenuEase(float time){
    if(time<=0)return 0;
    if(time>=1)return 1;
    float low=0,high=1;
    for(int i=0;i<14;i++){
        float t=(low+high)*.5f,u=1-t;
        float x=3*u*u*t*.18f+3*u*t*t*.2f+t*t*t;
        if(x<time)low=t;else high=t;
    }
    float t=(low+high)*.5f,u=1-t;
    return 3*u*u*t*.75f+3*u*t*t+t*t*t;
}
float MenuMedalReveal(uint64_t elapsed,int fast,int reduced){
    if(reduced)return 1;
    unsigned delay=fast?40u:80u,duration=fast?150u:300u;
    if(elapsed<=delay)return 0;
    if(elapsed>=delay+duration)return 1;
    return MenuEase((float)(elapsed-delay)/duration);
}
MenuMotionFrame MenuMotionRead(const MenuMotion *m,uint64_t now,int reduced){
    MenuMotionFrame f={0,0,1,0,0};if(!m->duration||now<m->start||now-m->start>=m->duration)return f;
    float t=(float)(now-m->start)/m->duration,e=MenuEase(t),out=MenuEase(t/.7f);
    float travel=reduced?0:m->travel;f.incomingX=m->direction*travel*(1-e);f.outgoingX=-m->direction*travel*out;
    f.incomingAlpha=e;f.outgoingAlpha=1-out;f.active=1;return f;
}

static int s_reduced=-1;
int MenuMotionReduced(int configuredDefault){return s_reduced<0?configuredDefault!=0:s_reduced;}
void MenuMotionSetReduced(int enabled){s_reduced=enabled!=0;}
