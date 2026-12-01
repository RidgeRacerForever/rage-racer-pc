#include "console_controls.h"
#include <math.h>

void ConsoleSegmentTab(ConsoleCanvas *c,ConsoleRect rect,const char *label,int active){
    ConsoleRectFill(c,rect,0x42505e,255);
    ConsoleRectFill(c,(ConsoleRect){rect.x+1,rect.y+1,rect.w-2,rect.h-2},
                    active?0xd8dfe6:0x273342,255);
    float size=18,width=fminf(rect.w-12,ConsoleTextWidth(label,size,0));
    ConsoleText(c,rect.x+(rect.w-width)*.5f,rect.y+(rect.h-size)*.5f,size,width+1,
                label,active?0x14202d:0xc6cfda,0);
}

ConsoleRect ConsoleValueBox(ConsoleRect row){
    return (ConsoleRect){row.x+row.w*.52f-12,row.y+5,row.w*.48f+4,row.h-10};
}

/* Walk from the trailing edge so compact labels keep their natural width. */
static ConsoleRect PreviousCell(ConsoleSegments group,int index,float *right){
    ConsoleRect row=group.row;
    if(group.style==CONSOLE_SEGMENTS_INLINE){
        ConsoleRect box=ConsoleValueBox(row);
        return (ConsoleRect){box.x+index*box.w/group.count,box.y,box.w/group.count,box.h};
    }
    int compact=group.style==CONSOLE_SEGMENTS_COMPACT;
    float width=compact?fmaxf(42,ConsoleTextWidth(group.labels[index],18,0)+24):
                        (row.w-3*(group.count-1))/group.count;
    ConsoleRect cell={*right-width,compact?row.y+(row.h-30)*.5f:row.y+23,
                      width,compact?30:row.h-23};
    *right=cell.x-3;
    return cell;
}

static float TrailingEdge(ConsoleSegments group){
    return group.row.x+group.row.w-(group.style==CONSOLE_SEGMENTS_COMPACT?16:0);
}

int ConsoleSegmentsFit(ConsoleSegments group){
    if(group.style!=CONSOLE_SEGMENTS_COMPACT)return group.count>0;
    float right=TrailingEdge(group);
    for(int i=group.count-1;i>=0;i--)PreviousCell(group,i,&right);
    return group.count>0 && right+3>=group.row.x+group.row.w*.4f;
}

int ConsoleSegmentsHit(ConsoleSegments group,float x,float y){
    float right=TrailingEdge(group);
    for(int i=group.count-1;i>=0;i--)
        if(ConsoleContains(PreviousCell(group,i,&right),x,y))return i;
    return -1;
}

void ConsoleDrawSegments(ConsoleCanvas *c,ConsoleSegments group,const char *label,int value,int focused){
    ConsoleRect row=group.row;
    int compact=group.style==CONSOLE_SEGMENTS_COMPACT;
    if(group.style!=CONSOLE_SEGMENTS_STACKED)ConsoleValueRow(c,row,label,focused,1);
    else ConsoleText(c,row.x,row.y,18,row.w,label,0xc2ccd6,0);
    float right=TrailingEdge(group);
    for(int i=group.count-1;i>=0;i--){
        ConsoleRect cell=PreviousCell(group,i,&right);
        if(compact)ConsoleSegmentTab(c,cell,group.labels[i],i==value);
        else if(group.style==CONSOLE_SEGMENTS_INLINE){
            /* Paint a gutter inside each option while keeping its whole cell clickable. */
            cell.w-=3;
            int current=i==value;
            ConsoleRectFill(c,cell,current?0xbcc4cc:0x171c22,255);
            ConsoleRectFill(c,(ConsoleRect){cell.x,cell.y+cell.h-2,cell.w,2},
                            current?(focused?0xa64035:0x677582):0x303842,255);
            float width=fminf(cell.w-8,ConsoleTextWidth(group.labels[i],20,0));
            ConsoleText(c,cell.x+(cell.w-width)*.5f,cell.y+(cell.h-20)*.5f,20,cell.w-8,
                        group.labels[i],current?0x11161c:0x8f9ba8,0);
        }else{
            ConsoleRectFill(c,cell,i==value?0xdce2e8:0x293541,255);
            float width=ConsoleTextWidth(group.labels[i],20,0);
            ConsoleText(c,cell.x+(cell.w-width)*.5f,cell.y+(cell.h-20)*.5f,20,width+1,
                        group.labels[i],i==value?0x141c26:0xdce2e8,0);
        }
    }
    if(group.style==CONSOLE_SEGMENTS_STACKED && focused)ConsoleRectFill(c,(ConsoleRect){row.x-5,row.y,3,row.h},0xdce3e9,255);
}

int ConsoleSliderIndex(ConsoleRect rail,float x,int steps){
    if(steps<=1 || rail.w<=0)return 0;
    float t=fmaxf(0,fminf(1,(x-rail.x)/rail.w));
    return (int)lroundf(t*(steps-1));
}

ConsoleRect ConsoleTireRail(ConsoleRect row,ConsoleTireStyle style){
    if(style==CONSOLE_TIRE_ONLINE)return (ConsoleRect){row.x+144,row.y+row.h*.5f-6,142,3};
    return (ConsoleRect){row.x+18,row.y+row.h*.5f,row.w-36,5};
}

void ConsoleDrawTires(ConsoleCanvas *c,ConsoleRect row,ConsoleTireStyle style,const char *label,
                      const char *value,int position,int steps,int focused,int enabled){
    ConsoleRect rail=ConsoleTireRail(row,style);
    float knob=rail.x+(steps>1?rail.w*position/(steps-1):0);
    int online=style==CONSOLE_TIRE_ONLINE;
    if(online)ConsoleValueRow(c,row,label,focused,enabled);
    else{
        ConsoleRectFill(c,row,0x151f2b,220);
        int drawer=style==CONSOLE_TIRE_DRAWER;
        float inset=drawer?12:18,width=ConsoleTextWidth(value,20,0);
        ConsoleText(c,row.x+inset,row.y+10,20,row.w-90,label,0xe5ebf0,0);
        ConsoleText(c,row.x+(drawer?(row.w-width)*.5f:row.w-inset-width),
                    drawer?rail.y+13:row.y+10,20,width,value,0xe5ebf0,0);
        if(focused)ConsoleRectFill(c,(ConsoleRect){row.x,row.y,4,row.h},0xc73337,255);
    }
    ConsoleRectFill(c,rail,online?0x83909d:0x4e5a66,255);
    ConsoleRectFill(c,(ConsoleRect){knob-(online?3:4),rail.y-(online?5:4),online?7:8,13},
                    online?0xe5eaf0:0xe8edf3,255);
    float y=rail.y+(online?12:13);
    unsigned ink=online?0xbac4cf:0xaab6c3;
    ConsoleText(c,rail.x,y,15,online?55:60,"GRIP",ink,0);
    ConsoleText(c,rail.x+rail.w-(online?43:40),y,15,online?50:48,"DRIFT",ink,0);
}
