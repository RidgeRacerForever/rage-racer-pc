#include "console_ui.h"
#include "content/track_pack.h"
#include "game/asset.h"
#include "game/course_index.h"
#include "host_disc.h"
#include "mod_assets.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct MapPoint { float x, y; } MapPoint;
enum { SHADOW_MARGIN=24, SHADOW_W=330, SHADOW_H=116 };
typedef struct CourseMap {
    MapPoint *points;
    unsigned count, start;
    ConsoleRect shadowRect;
    unsigned char shadow[SHADOW_W*SHADOW_H*4];
} CourseMap;

/* Cache the outline's soft shadow at half resolution with the track points.
 * Taking the nearest segment keeps its opacity independent of point density. */
static void BuildMapShadow(CourseMap *map,float width,float height){
    int w=(int)ceilf((width+2*SHADOW_MARGIN)*.5f);
    int h=(int)ceilf((height+2*SHADOW_MARGIN)*.5f);
    if(w>SHADOW_W || h>SHADOW_H)return;
    ConsoleRect rect={827.5f-w,307-h+8,2*w,2*h};
    for(unsigned i=0;i<map->count;i++){
        MapPoint a=map->points[i],b=map->points[(i+1)%map->count];
        float dx=b.x-a.x,dy=b.y-a.y,length=dx*dx+dy*dy;
        int left=(int)fmaxf(0,(fminf(a.x,b.x)-rect.x-SHADOW_MARGIN)*.5f);
        int right=(int)fminf(w,(fmaxf(a.x,b.x)-rect.x+SHADOW_MARGIN)*.5f+1);
        int top=(int)fmaxf(0,(fminf(a.y,b.y)+8-rect.y-SHADOW_MARGIN)*.5f);
        int bottom=(int)fminf(h,(fmaxf(a.y,b.y)+8-rect.y+SHADOW_MARGIN)*.5f+1);
        for(int y=top;y<bottom;y++)for(int x=left;x<right;x++){
            float px=rect.x+2*x+1-a.x,py=rect.y+2*y+1-8-a.y;
            float t=length>0?fmaxf(0,fminf(1,(px*dx+py*dy)/length)):0;
            px-=t*dx;py-=t*dy;
            float fade=fmaxf(0,1-(px*px+py*py)/(SHADOW_MARGIN*SHADOW_MARGIN));
            unsigned char alpha=(unsigned char)(95*fade*fade*fade);
            unsigned char *pixel=&map->shadow[(y*w+x)*4+3];
            if(alpha>*pixel)*pixel=alpha;
        }
    }
    map->shadowRect=rect;
}

static void ReadCourseMap(CourseMap *map, int asset) {
    TrackBlock blocks[TRACK_PACK_BLOCK_COUNT];
    Road road;
    if ((unsigned)asset >= GAME_ASSET_COUNT) return;
    unsigned size = g_AssetCdEntries[asset].size;
    if (!size || size > 16 * 1024 * 1024) return;
    void *data = malloc(size);
    if (!data) return;
    int bytes = ModAssetLoad(asset, data, size);
    if (bytes <= 0 && asset < GAME_DISC_ASSET_COUNT)
        bytes = HostReadArchive(g_AssetCdEntries[asset].position.sectorOffset, data, size) ? (int)size : 0;
    if (bytes > 0 && (unsigned)bytes <= size && TrackPackOpen(data, bytes, blocks) &&
        RoadOpen(blocks[4].data, blocks[4].size, &road) && road.count >= 3 &&
        (map->points = calloc(road.count, sizeof(*map->points)))) {
        map->count = road.count;
        if (blocks[9].size >= 4) {
            unsigned start;
            memcpy(&start, blocks[9].data, sizeof(start));
            if (start < road.count) map->start = start;
        }
        float xmin=INFINITY, xmax=-INFINITY, ymin=INFINITY, ymax=-INFINITY;
        for (unsigned i=0; i<road.count; ++i) {
            RoadPoint p;
            RoadRead(&road, i, &p);
            map->points[i]=(MapPoint){p.x, -((float)p.z)};
            xmin=fminf(xmin,p.x); xmax=fmaxf(xmax,p.x);
            ymin=fminf(ymin,map->points[i].y); ymax=fmaxf(ymax,map->points[i].y);
        }
        float scale=fminf(610/fmaxf(1,xmax-xmin),178/fmaxf(1,ymax-ymin));
        for (unsigned i=0; i<road.count; ++i) {
            map->points[i].x=827.5f+(map->points[i].x-(xmin+xmax)*.5f)*scale;
            map->points[i].y=307+(map->points[i].y-(ymin+ymax)*.5f)*scale;
        }
        BuildMapShadow(map,(xmax-xmin)*scale,(ymax-ymin)*scale);
    }
    free(data);
}

void ConsoleCourseMap(ConsoleCanvas *c, int course, int raceClass) {
    static int cached=-1;
    static unsigned cachedGeneration;
    static CourseMap map;
    int asset=TrackCourseAssetIndex(ASSET_TRACK_2ND_BASE,raceClass,CourseSlot(course));
    unsigned generation=ModAssetsGeneration();
    if (cached!=asset || cachedGeneration!=generation) {
        cachedGeneration=generation;
        free(map.points);
        memset(&map,0,sizeof(map));
        ReadCourseMap(&map,asset);
        cached=asset;
    }
    /* The map glass darkens toward the bottom right (160deg in the mockup).
     * Interpolate the two translucent stops in premultiplied colour. */
    for (int y=0;y<250;y+=4) {
        int height=y+4>250?250-y:4;
        for(int x=0;x<795;x+=8){
            int width=x+8>795?795-x:8;
            float t=((x+width*.5f)*.342f+(y+height*.5f)*.940f)/(795*.342f+250*.940f);
            float light=36*(1-t),dark=128*t,alpha=light+dark;
            unsigned r=(136*light+17*dark)/alpha;
            unsigned g=(146*light+23*dark)/alpha;
            unsigned b=(156*light+34*dark)/alpha;
            ConsoleRectFill(c,(ConsoleRect){430+x,189+y,width,height},r<<16|g<<8|b,(int)alpha);
        }
    }
    for (int x=462;x<1225;x+=32) ConsoleRectFill(c,(ConsoleRect){x,189,1,250},0xffffff,8);
    for (int y=221;y<439;y+=32) ConsoleRectFill(c,(ConsoleRect){430,y,795,1},0xffffff,8);
    ConsoleRectFill(c,(ConsoleRect){430,189,795,1},0xffffff,38);
    ConsoleRectFill(c,(ConsoleRect){430,189,1,250},0xffffff,38);
    ConsoleRectFill(c,(ConsoleRect){430,438,795,1},0xffffff,38);
    ConsoleRectFill(c,(ConsoleRect){1224,189,1,250},0xffffff,38);
    if (!map.count) {
        ConsoleText(c,460,291,24,706,"Course preview unavailable",0xc4ced7,0);
        return;
    }
    ConsoleImage(c,map.shadowRect,map.shadow,(int)map.shadowRect.w/2,(int)map.shadowRect.h/2);
    const float widths[]={14,7.5f,1};
    const unsigned colors[]={0x0b111b,0xcdd3da,0x919ca8};
    for (int pass=0;pass<3;++pass) {
        for (unsigned i=0;i<map.count;++i) {
            MapPoint a=map.points[i], b=map.points[(i+1)%map.count];
            ConsoleLine(c,a.x,a.y,b.x,b.y,widths[pass],colors[pass]);
        }
    }
    MapPoint a=map.points[map.start];
    /* Forward races progress toward lower point indices in the disc table. */
    unsigned step=CourseSeries(course)?1:map.count-1, next=map.start;
    MapPoint b=a;
    for (unsigned i=0;i<map.count && hypotf(b.x-a.x,b.y-a.y)<8;++i) {
        next=(next+step)%map.count;
        b=map.points[next];
    }
    float dx=b.x-a.x,dy=b.y-a.y,len=fmaxf(1,hypotf(dx,dy));
    dx/=len;dy/=len;
    ConsoleLine(c,a.x-6*dx-5*dy,a.y-6*dy+5*dx,a.x+5*dx,a.y+5*dy,4,0xff5256);
    ConsoleLine(c,a.x-6*dx+5*dy,a.y-6*dy-5*dx,a.x+5*dx,a.y+5*dy,4,0xff5256);
    char caption[40];
    snprintf(caption,sizeof(caption),"%s  /  COURSE %d",
             CourseSeries(course)?"REVERSE":"FORWARD",CourseSlot(course)+1);
    ConsoleText(c,452,405,15,250,caption,0xc6cdd4,0);
}
