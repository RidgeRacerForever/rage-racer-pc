#include "menu_motion.h"
#include <stdio.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(void){CHECK(MenuMotionReduced(1));MenuMotionSetReduced(0);CHECK(!MenuMotionReduced(1));MenuMotionSetReduced(1);CHECK(MenuMotionReduced(0));MenuMotion m={0};CHECK(!MenuMotionObserve(&m,1,100,0,0,0));CHECK(MenuMotionObserve(&m,2,200,0,0,0));MenuMotionFrame f=MenuMotionRead(&m,200,0);CHECK(f.active&&f.incomingX==44&&f.incomingAlpha==0&&f.outgoingAlpha==1);f=MenuMotionRead(&m,320,0);CHECK(f.incomingX>0&&f.incomingX<44&&f.outgoingX<0);CHECK(!MenuMotionObserve(&m,2,330,0,0,0)&&m.start==200);CHECK(MenuMotionObserve(&m,3,340,1,1,0)&&m.duration==95);f=MenuMotionRead(&m,340,0);CHECK(f.incomingX==-44);CHECK(!MenuMotionRead(&m,435,0).active);CHECK(MenuMotionObserve(&m,4,500,0,0,1)&&m.duration==70);f=MenuMotionRead(&m,510,1);CHECK(f.active&&f.incomingX==0&&f.outgoingX==0);CHECK(!MenuMotionRead(&m,570,1).active);MenuMotionSetDrawer(&m,0,0);
CHECK(m.duration==260 && MenuMotionRead(&m,500,0).incomingX==32);
f=MenuMotionRead(&m,682,0);
CHECK(f.active && f.outgoingAlpha==0 && f.incomingAlpha<1);
MenuMotionSetDrawer(&m,1,0);CHECK(m.duration==130);
MenuMotionSetDrawer(&m,1,1);CHECK(m.duration==35);
CHECK(MenuMotionRead(&m,515,1).incomingX==0 && !MenuMotionRead(&m,535,1).active);
CHECK(MenuMedalReveal(0,0,0)==0 && MenuMedalReveal(80,0,0)==0);
CHECK(MenuMedalReveal(230,0,0)==MenuMedalReveal(115,1,0));
CHECK(MenuMedalReveal(230,0,0)>0 && MenuMedalReveal(230,0,0)<1);
CHECK(MenuMedalReveal(380,0,0)==1 && MenuMedalReveal(190,1,0)==1 && MenuMedalReveal(0,0,1)==1);
puts("Menu motion: restart, cancellation, Back, Fast Menus and reduced motion passed");return 0;}
