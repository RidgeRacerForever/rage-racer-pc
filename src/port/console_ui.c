#include "console_controls.h"
#include "menu_studio.h"
#include <ctype.h>
#include "menu_art.h"
#include "third_party/stb_truetype.h"
#include "fonts/archivo_black.ttf.inc"
#include "fonts/ibm_plex_sans.ttf.inc"
#include <math.h>
#include <stdio.h>
#include <string.h>
static stbtt_fontinfo fonts[2];
static int ready;
static int highContrast;
static int interfaceScale=100;
int ConsoleInterfaceScale(void){return interfaceScale;}
void ConsoleSetInterfaceScale(int percent){interfaceScale=percent==90 || percent==105?percent:100;}
void ConsoleSetHighContrast(int enabled){highContrast=enabled!=0;}
int ConsoleHighContrast(void){return highContrast;}
static void Pixel(ConsoleCanvas *c,int x,int y,unsigned rgb,int alpha){
    if(x<c->clip[0]||x>=c->clip[2]||y<c->clip[1]||y>=c->clip[3]||x<0||x>=c->surface->w||y<0||y>=c->surface->h-1||alpha<=0)return;
    unsigned char *p=c->surface->pixels+((size_t)y*c->surface->w+x)*4;
    for(int k=0;k<3;k++){int v=(int)((rgb>>(16-k*8))&255);p[k]=(unsigned char)((v*alpha+p[k]*(255-alpha))/255);}
    p[3]=(unsigned char)(alpha+p[3]*(255-alpha)/255);
}
void ConsoleClip(ConsoleCanvas *c,ConsoleRect r){c->clip[0]=(int)(r.x*c->density);c->clip[1]=(int)(r.y*c->density);c->clip[2]=(int)((r.x+r.w)*c->density);c->clip[3]=(int)((r.y+r.h)*c->density);}
int ConsoleRasterDensity(int width,int height){int d=(int)ceilf(fminf(width/1280.0f,height/720.0f));return d<2?2:d>3?3:d;}
void ConsoleClearRect(ConsoleCanvas *c,ConsoleRect r){int d=c->density;for(int y=(int)(r.y*d);y<(int)((r.y+r.h)*d)&&y<c->surface->h-1;y++)if(y>=0){int x=(int)(r.x*d),end=(int)((r.x+r.w)*d);if(x<0)x=0;if(end>c->surface->w)end=c->surface->w;if(end>x)memset(c->surface->pixels+((size_t)y*c->surface->w+x)*4,0,(end-x)*4);}}
void ConsoleStudioWindow(ConsoleCanvas *c,ConsoleRect r) {
    int d=c->density;
    for(int y=0;y<(int)(r.h*d);++y) {
        unsigned char *p=c->surface->pixels+(((int)(r.y*d)+y)*(size_t)c->surface->w+(int)(r.x*d))*4;
        for(int x=0;x<(int)(r.w*d);++x,p+=4) {
            float edge=fminf(fminf(x,r.w*d-1-x),y)/(45*d);
            /* The studio floor continues below the preview, right under the tyres. */
            float bottom=(r.h*d-1-y)/(10*d);
            float opacity=fmaxf(0,1-fminf(edge,bottom));
            for(int k=0;k<4;k++)p[k]=(unsigned char)(p[k]*opacity);
        }
    }
}
static int PrepareCanvas(ConsoleCanvas *c,OverlaySurface *surface){
    if(!ready){if(!stbtt_InitFont(&fonts[0],ibm_plex_sans_ttf,stbtt_GetFontOffsetForIndex(ibm_plex_sans_ttf,0))||!stbtt_InitFont(&fonts[1],archivo_black_ttf,stbtt_GetFontOffsetForIndex(archivo_black_ttf,0)))return 0;ready=1;}
    int d=surface->rasterDensity;
    c->density=d<1?1:d>3?3:d;
    int w=CONSOLE_W*c->density,h=CONSOLE_H*c->density;
    if(!OverlaySurfaceResize(surface,w,h))return 0;
    c->surface=surface;
    ConsoleClip(c,(ConsoleRect){0,0,CONSOLE_W,CONSOLE_H});
    unsigned char *matte=surface->pixels+(size_t)w*h*4;
    for(int x=0;x<w;x++)memcpy(matte+4*x,(unsigned char[]){0,0,0,255},4);
    return 1;
}
static int BeginBackdrop(ConsoleCanvas *c,OverlaySurface *surface,int showroom){
    if(!PrepareCanvas(c,surface))return 0;
    int w=surface->w,h=surface->h-1;
    for(int y=0;y<h;y++){
        float fy=(float)y/h;
        unsigned char *p=surface->pixels+(size_t)y*w*4;
        if(showroom){
            for(int x=0;x<w;x++,p+=4){
                unsigned v=MenuShowroomShade((float)x/w,fy);
                p[0]=v;p[1]=v+4;p[2]=v+10;p[3]=255;
            }
        }else{
            /* Sample the smooth backdrop every 16 pixels at any raster density. */
            MenuStudioColor start=MenuStudioBackdrop(0,fy);
            for(int x=0;x<w;x+=16){
                MenuStudioColor end=MenuStudioBackdrop((x+16.0f)/w,fy);
                for(int i=0;i<16;i++,p+=4){
                    MenuStudioColor pixel=MenuStudioMix(start,end,i/16.0f);
                    p[0]=pixel.r;p[1]=pixel.g;p[2]=pixel.b;p[3]=255;
                }
                start=end;
            }
        }
    }
    return 1;
}
int ConsoleBegin(ConsoleCanvas *c,OverlaySurface *surface){return BeginBackdrop(c,surface,0);}
int ConsoleBeginShowroom(ConsoleCanvas *c,OverlaySurface *surface){return BeginBackdrop(c,surface,1);}
static void ButtonFocus(ConsoleCanvas *c,ConsoleRect r,int focused){
    if(focused){
        ConsoleRectFill(c,(ConsoleRect){r.x-3,r.y-3,r.w+6,2},0xe6c87e,255);
        ConsoleRectFill(c,(ConsoleRect){r.x-3,r.y+r.h+1,r.w+6,2},0xe6c87e,255);
        ConsoleRectFill(c,(ConsoleRect){r.x-3,r.y-1,2,r.h+2},0xe6c87e,255);
        ConsoleRectFill(c,(ConsoleRect){r.x+r.w+1,r.y-1,2,r.h+2},0xe6c87e,255);
    }
}
ConsoleRect ConsolePauseBounds(int rows){
    float h=115+rows*57;
    return (ConsoleRect){54,148,315,h};
}
ConsoleRect ConsolePauseRow(int rows,int index){
    ConsoleRect r=ConsolePauseBounds(rows);
    return (ConsoleRect){r.x+26,r.y+87+index*57,r.w-52,52};
}
void ConsolePauseButton(ConsoleCanvas *c,int rows,int index,const char *label,int focused){
    ConsoleRect r=ConsolePauseRow(rows,index);
    ButtonFocus(c,r,focused);
    ConsoleRectFill(c,r,focused?0xd6dce2:0x111924,focused?255:184);
    ConsoleRectFill(c,(ConsoleRect){r.x,r.y+r.h-1,r.w,1},0xffffff,26);
    ConsoleText(c,r.x+18,r.y+(r.h-21)*.5f,21,r.w-36,label,focused?0x141b24:0xe6e8ec,CONSOLE_TEXT_MEDIUM);
}
void ConsolePausePanel(ConsoleCanvas *c,int rows){
    ConsoleRect r=ConsolePauseBounds(rows);
    ConsoleRectFill(c,r,0x101925,247);
    ConsoleRectFill(c,(ConsoleRect){r.x,r.y,r.w,1},0xffffff,53);
    ConsoleRectFill(c,(ConsoleRect){r.x,r.y+r.h-1,r.w,1},0xffffff,53);
    ConsoleRectFill(c,(ConsoleRect){r.x,r.y+1,1,r.h-2},0xffffff,53);
    ConsoleRectFill(c,(ConsoleRect){r.x+r.w-1,r.y+1,1,r.h-2},0xffffff,53);
    ConsoleText(c,r.x+26,r.y+21,47,r.w-52,"PAUSED",0xeef2f5,CONSOLE_TEXT_BOLD_ITALIC);
}
int ConsoleBeginPause(ConsoleCanvas *c,OverlaySurface *surface){
    if(!PrepareCanvas(c,surface))return 0;
    /* Premultiplied rgba(3,9,17,.28). Replicate the constant scanline. */
    size_t stride=(size_t)surface->w*4;
    for(int x=0;x<surface->w;x++)memcpy(surface->pixels+4*x,(uint8_t[]){0,2,4,72},4);
    for(int y=1;y<surface->h-1;y++)memcpy(surface->pixels+y*stride,surface->pixels,stride);
    return 1;
}
int ConsoleContains(ConsoleRect r,float x,float y){return r.w>0&&r.h>0&&x>=r.x&&x<r.x+r.w&&y>=r.y&&y<r.y+r.h;}
void ConsoleRectFill(ConsoleCanvas *c,ConsoleRect r,unsigned rgb,int alpha){
    r.x*=c->density;r.y*=c->density;r.w*=c->density;r.h*=c->density;
    for(int y=(int)r.y;y<(int)(r.y+r.h);y++)for(int x=(int)r.x;x<(int)(r.x+r.w);x++)Pixel(c,x,y,rgb,alpha);
}
static int NextCodepoint(const unsigned char **cursor){
    const unsigned char *s=*cursor;unsigned c=*s++;if(c<128){*cursor=s;return (int)c;}
    int n=c>=0xc2&&c<=0xdf?1:c>=0xe0&&c<=0xef?2:c>=0xf0&&c<=0xf4?3:0;
    if(!n){*cursor=s;return 0xfffd;}unsigned value=c&((1u<<(6-n))-1u);
    for(int i=0;i<n;i++){if(!s[i]||(s[i]&0xc0)!=0x80){*cursor=s;return 0xfffd;}value=(value<<6)|(s[i]&0x3f);}
    *cursor=s+n;if(value>0x10ffff||(value>=0xd800&&value<=0xdfff)||(n==2&&value<0x800)||(n==3&&value<0x10000))return 0xfffd;return (int)value;
}
/* Return a complete UTF-8 prefix, preferring the last word boundary. */
size_t ConsoleFitLine(const char *text,float size,float width){
    const unsigned char *start=(const unsigned char *)text,*p=start;
    size_t space=0;
    float used=0,scale=stbtt_ScaleForPixelHeight(&fonts[0],size);
    while(*p){
        const unsigned char *before=p;
        int code=NextCodepoint(&p),advance,bearing;
        stbtt_GetCodepointHMetrics(&fonts[0],code,&advance,&bearing);
        used+=advance*scale;
        if(used>width && before!=start){
            if(code==' ')return (size_t)(before-start);
            return space?space:(size_t)(before-start);
        }
        if(code==' ')space=(size_t)(before-start);
    }
    return (size_t)(p-start);
}
static int UsesDisplayFont(int style){
    return style==CONSOLE_TEXT_DISPLAY || style==CONSOLE_TEXT_BOLD || style==CONSOLE_TEXT_EYEBROW;
}
static float HorizontalFontScale(int style){
    if(style==CONSOLE_TEXT_DISPLAY)return .76f;
    return UsesDisplayFont(style)?.86f:1.0f;
}
float ConsoleTextWidth(const char *text,float size,int display){
    if(!text||!ready)return 0;float width=0,scale=stbtt_ScaleForPixelHeight(&fonts[UsesDisplayFont(display)],size);
    const unsigned char *p=(const unsigned char *)text;
    float advanceScale=scale*HorizontalFontScale(display);
    while(*p){
        int advance,bearing;
        stbtt_GetCodepointHMetrics(&fonts[UsesDisplayFont(display)],NextCodepoint(&p),&advance,&bearing);
        width+=advance*advanceScale;
        if(*p && display==CONSOLE_TEXT_EYEBROW)width+=size*.15f;
    }
    return width;
}
void ConsoleText(ConsoleCanvas *c,float x,float y,float size,float maxWidth,const char *text,unsigned rgb,int display){
    x*=c->density;y*=c->density;size*=c->density;maxWidth*=c->density;
    if(!text||!ready||maxWidth<=0)return;stbtt_fontinfo *font=&fonts[UsesDisplayFont(display)];float scale=stbtt_ScaleForPixelHeight(font,size),squeeze=HorizontalFontScale(display);
    if(highContrast){
        unsigned red=(rgb>>16)&255,green=(rgb>>8)&255,blue=rgb&255;
        unsigned target=red*3+green*6+blue>=1280?255:0;
        rgb=((red+target)/2<<16)|((green+target)/2<<8)|((blue+target)/2);
    }
    float width=ConsoleTextWidth(text,size,display);
    float fit=width>maxWidth?maxWidth/width:1;
    float tracking=display==CONSOLE_TEXT_EYEBROW?size*.15f*fit:0;
    scale*=fit;
    const unsigned char *p;
    int asc,desc,gap;stbtt_GetFontVMetrics(font,&asc,&desc,&gap);float pen=x,base=y+asc*scale;p=(const unsigned char *)text;
    int weighted=display==CONSOLE_TEXT_MEDIUM || display==CONSOLE_TEXT_BOLD_ITALIC;
    float weight=size*fit*(display==CONSOLE_TEXT_MEDIUM?.021f:.053f);
    while(*p){
        int w,h,x0,y0,advance,bearing,code=NextCodepoint(&p);
        unsigned char *glyph=stbtt_GetCodepointBitmap(font,scale*squeeze,scale,code,&w,&h,&x0,&y0);
        if(glyph){
            for(int j=0;j<h;j++){
                const unsigned char *row=glyph+j*w;
                int shift=display==CONSOLE_TEXT_DISPLAY?(h-j)/6:
                          display==CONSOLE_TEXT_BOLD_ITALIC?(h-1-j)/5:0;
                int extra=weighted?(int)ceilf(weight):0;
                for(int i=0;i<w+extra;i++){
                    int alpha=i<w?row[i]:0;
                    for(int k=1;k<=extra && k<=i;k++){
                        if(i-k>=w)continue;
                        float coverage=fminf(1,weight-k+1)*row[i-k];
                        if(coverage>alpha)alpha=(int)coverage;
                    }
                    Pixel(c,(int)pen+x0+i+shift,(int)base+y0+j,rgb,alpha);
                }
            }
            stbtt_FreeBitmap(glyph,NULL);
        }
        stbtt_GetCodepointHMetrics(font,code,&advance,&bearing);
        pen+=advance*scale*squeeze+tracking;
    }
}
void ConsoleCarTile(ConsoleCanvas *c,ConsoleRect tile,const char *maker,const char *model,int chosen){
    ConsoleRectFill(c,tile,chosen?0xe3e6e9:0x343e4a,255);
    ConsoleRectFill(c,(ConsoleRect){tile.x+1,tile.y+1,tile.w-2,tile.h-2},chosen?0xe3e6e9:0x141c26,255);
    if(chosen)ConsoleRectFill(c,(ConsoleRect){tile.x,tile.y+tile.h-3,tile.w,3},0xc63034,255);
    float inset=tile.w<100?5:9;
    ConsoleText(c,tile.x+inset,tile.y+12,15,tile.w-2*inset,maker,chosen?0x495766:0xbac3cd,0);
    ConsoleText(c,tile.x+inset,tile.y+30,21,tile.w-2*inset-2,model,chosen?0x15202a:0xe6ebf0,1);
}
static void DrawButton(ConsoleCanvas *c,ConsoleRect r,const char *label,int selected,int title,int opacity){
    int bright=title||selected;
    if (bright) {
        for(int x=0;x<(int)r.w;++x) {
            int v=(selected?222:178)-(int)(x*(selected?32:45)/r.w);
            ConsoleRectFill(c,(ConsoleRect){r.x+x,r.y,1,r.h},
                (unsigned)(v<<16)|((unsigned)(v+5)<<8)|(unsigned)(v+12),255);
        }
    } else ConsoleRectFill(c,r,0x151f2b,opacity);
    ConsoleRectFill(c,(ConsoleRect){r.x,r.y,r.w,1},0xd5dee8,bright?130:60);
    if(selected) ConsoleRectFill(c,(ConsoleRect){r.x,r.y,4,r.h},0xce353a,255);
    char upper[96];
    if(title) {
        snprintf(upper,sizeof(upper),"%s",label);
        for(char *p=upper;*p;p++)*p=(char)toupper((unsigned char)*p);
        label=upper;
    }
    float size=title?30:(r.h<40?18:22);
    float inset=title?23:14;
    ConsoleText(c,r.x+inset,r.y+(r.h-size)*.5f,size,r.w-2*inset,label,
                bright?0x141b24:0xd9e0e7,title||selected);
}
void ConsoleButton(ConsoleCanvas *c,ConsoleRect r,const char *label,int selected,int title){
    DrawButton(c,r,label,selected,title,220);
}
void ConsoleSolidButton(ConsoleCanvas *c,ConsoleRect r,const char *label,int selected){
    DrawButton(c,r,label,selected,0,255);
}
static void PrimaryButton(ConsoleCanvas *c,ConsoleRect r,const char *label,int focused,int leftAligned,float size){
    ButtonFocus(c,r,focused);
    for(int y=0;y<(int)r.h;y++){
        int v=227-(int)(40*y/r.h);
        float bevel=fmaxf(0,y+7-r.h);
        unsigned colour=y==0?0xf1f3f5:y>=r.h-4?0xc53033:(unsigned)(v<<16|(v+4)<<8|(v+8));
        ConsoleRectFill(c,(ConsoleRect){r.x,r.y+y,r.w-bevel,1},colour,255);
    }
    char upper[96];
    snprintf(upper,sizeof(upper),"%s",label);
    for(char *p=upper;*p;p++)*p=(char)toupper((unsigned char)*p);
    float width=fminf(r.w-20,ConsoleTextWidth(upper,size,1));
    ConsoleText(c,r.x+(leftAligned?25:(r.w-width)*.5f),r.y+(r.h-size)*.5f,size,width+1,upper,0x131923,1);
}
void ConsolePrimaryButton(ConsoleCanvas *c,ConsoleRect r,const char *label,int focused){
    PrimaryButton(c,r,label,focused,0,23);
}
void ConsoleDialogButton(ConsoleCanvas *c,ConsoleRect r,const char *label,int primary,int focused){
    if(primary){
        PrimaryButton(c,r,label,focused,0,18);
        return;
    }
    ButtonFocus(c,r,focused);
    ConsoleRectFill(c,r,0x39424e,255);
    ConsoleRectFill(c,(ConsoleRect){r.x+1,r.y+1,r.w-2,r.h-2},0x111a25,255);
    float width=fminf(r.w-12,ConsoleTextWidth(label,18,CONSOLE_TEXT_BOLD));
    ConsoleText(c,r.x+(r.w-width)*.5f,r.y+(r.h-18)*.5f,18,width+1,label,0xe8edf3,CONSOLE_TEXT_BOLD);
}
void ConsoleResultButton(ConsoleCanvas *c,ConsoleRect r,const char *label,int primary,int focused){
    if(primary){
        PrimaryButton(c,r,label,focused,1,23);
        return;
    }
    ButtonFocus(c,r,focused);
    for(int y=0;y<(int)r.h;y++){
        float width=r.w-fmaxf(0,y+7-r.h);
        /* The studio car can be white directly behind the action labels. */
        ConsoleRectFill(c,(ConsoleRect){r.x,r.y+y,width,1},0x0d1520,166);
        if(y==0 || y==(int)r.h-1){
            ConsoleRectFill(c,(ConsoleRect){r.x,r.y+y,width,1},0xffffff,51);
        }else{
            ConsoleRectFill(c,(ConsoleRect){r.x,r.y+y,1,1},0xffffff,51);
            ConsoleRectFill(c,(ConsoleRect){r.x+width-1,r.y+y,1,1},0xffffff,51);
        }
    }
    ConsoleText(c,r.x+26,r.y+(r.h-19)*.5f,19,r.w-52,label,0xe8edf3,CONSOLE_TEXT_BOLD);
}
static float TextWidth(const char *text,float size){
    float width=0,scale=stbtt_ScaleForPixelHeight(&fonts[0],size);const unsigned char *p=(const unsigned char *)text;
    while(*p){int advance,bearing;stbtt_GetCodepointHMetrics(&fonts[0],NextCodepoint(&p),&advance,&bearing);width+=advance*scale;}
    return width;
}
static void CenterText(ConsoleCanvas *c,ConsoleRect r,const char *text,float size,unsigned rgb){
    if(!text)return;float width=TextWidth(text,size);
    if(width>r.w-8)width=r.w-8;
    ConsoleText(c,r.x+(r.w-width)*.5f,r.y+(r.h-size)*.5f,size,r.w-8,text,rgb,0);
}
void ConsoleLine(ConsoleCanvas *c,float x0,float y0,float x1,float y1,float thickness,unsigned rgb){
    x0*=c->density;y0*=c->density;x1*=c->density;y1*=c->density;thickness*=c->density;
    float dx=x1-x0,dy=y1-y0,length=dx*dx+dy*dy;
    int left=(int)floorf(fminf(x0,x1)-thickness),right=(int)ceilf(fmaxf(x0,x1)+thickness);
    int top=(int)floorf(fminf(y0,y1)-thickness),bottom=(int)ceilf(fmaxf(y0,y1)+thickness);
    for(int y=top;y<=bottom;y++)for(int x=left;x<=right;x++){
        float t=length?((x+.5f-x0)*dx+(y+.5f-y0)*dy)/length:0;t=fminf(1,fmaxf(0,t));
        float px=x+.5f-x0-t*dx,py=y+.5f-y0-t*dy;
        int alpha=(int)(255*fminf(1,fmaxf(0,thickness*.5f+.5f-sqrtf(px*px+py*py))));Pixel(c,x,y,rgb,alpha);
    }
}
void ConsoleChevron(ConsoleCanvas *c,ConsoleRect r,int direction,int state){
    unsigned border=state==2?0x8997a5:state?0x414953:0x252a30;
    unsigned ink=state==2?0xf1f4f7:state?0xaab4bf:0x424a54;
    ConsoleRectFill(c,r,state==2?0x293039:0x14181d,240);
    ConsoleRectFill(c,(ConsoleRect){r.x,r.y,r.w,1},border,255);
    ConsoleRectFill(c,(ConsoleRect){r.x,r.y+r.h-1,r.w,1},border,255);
    float cx=r.x+r.w*.5f,cy=r.y+r.h*.5f,arm=fminf(r.w*.22f,r.h*.23f),d=direction<0?-1.0f:1.0f;
    ConsoleLine(c,cx-d*arm*.4f,cy-arm,cx+d*arm*.55f,cy,1.7f,ink);
    ConsoleLine(c,cx+d*arm*.55f,cy,cx-d*arm*.4f,cy+arm,1.7f,ink);
}
void ConsoleValueRow(ConsoleCanvas *c,ConsoleRect r,const char *label,int focused,int adjustable){
    if(focused){ConsoleRectFill(c,r,0x8493a5,30);ConsoleRectFill(c,(ConsoleRect){r.x,r.y,3,r.h},0xdce3e9,255);}
    ConsoleRectFill(c,(ConsoleRect){r.x,r.y+r.h-1,r.w,1},0x687581,80);
    ConsoleText(c,r.x+14,r.y+(r.h-22)*.5f,22,r.w*(adjustable?.40f:.48f),label,0xd5dce3,0);
}
int ConsoleChoiceHit(ConsoleRect r,int count,float x,float y){
    if(count<2 || count>3)return -1;
    return ConsoleSegmentsHit((ConsoleSegments){r,NULL,count,CONSOLE_SEGMENTS_INLINE},x,y);
}
int ConsoleSelectorDirection(ConsoleRect r,float x,float y){
    ConsoleRect box=ConsoleValueBox(r);if(!ConsoleContains(box,x,y))return 0;
    if(x<box.x+28)return -1;if(x>=box.x+box.w-28)return 1;return 0;
}
void ConsoleChoice(ConsoleCanvas *c,ConsoleRect r,const char *label,const char *const *options,int count,int value,int focused){
    if(count<2 || count>3)return;
    ConsoleDrawSegments(c,(ConsoleSegments){r,options,count,CONSOLE_SEGMENTS_INLINE},label,value,focused);
}
/* Coverage of a box edge blurred with the mockup's 90px box-shadow. */
static float DialogShadowCoverage(float point,float begin,float end){
    const float invSigma=.70710678f/45.0f;
    return .5f*(erff((point-begin)*invSigma)-erff((point-end)*invSigma));
}

static void DialogShadow(ConsoleCanvas *c,ConsoleRect box){
    enum { step=3, margin=135 };
    int left=(int)fmaxf(0,box.x-margin);
    int right=(int)fminf(CONSOLE_W,box.x+box.w+margin);
    float topEdge=box.y+30,bottomEdge=topEdge+box.h;
    int top=(int)fmaxf(0,topEdge-margin);
    int bottom=(int)fminf(CONSOLE_H,bottomEdge+margin);
    float columns[(CONSOLE_W+step-1)/step];
    for(int x=left;x<right;x+=step)
        columns[(x-left)/step]=DialogShadowCoverage(x+step*.5f,box.x,box.x+box.w);
    for(int y=top;y<bottom;y+=step){
        float opacity=187*DialogShadowCoverage(y+step*.5f,topEdge,bottomEdge);
        for(int x=left;x<right;x+=step){
            if(x>=box.x && x+step<=box.x+box.w && y>=box.y && y+step<=box.y+box.h)continue;
            int alpha=(int)(opacity*columns[(x-left)/step]+.5f);
            if(alpha)ConsoleRectFill(c,(ConsoleRect){x,y,step,step},0,alpha);
        }
    }
}

void ConsoleDialogBackdrop(ConsoleCanvas *c,ConsoleRect box){
    ConsoleRectFill(c,(ConsoleRect){0,0,1280,720},0x000000,119);
    DialogShadow(c,box);
    ConsoleRectFill(c,box,0x8e9fac,255);
    ConsoleRectFill(c,(ConsoleRect){box.x+1,box.y+1,box.w-2,box.h-2},0x131d2a,255);
}
void ConsoleFocusRing(ConsoleCanvas *c,ConsoleRect r){
    ConsoleRectFill(c,(ConsoleRect){r.x-6,r.y-6,r.w+12,r.h+12},0xebc669,255);
    ConsoleRectFill(c,(ConsoleRect){r.x-3,r.y-3,r.w+6,r.h+6},0x131d2a,255);
}
void ConsoleInput(ConsoleCanvas *c,ConsoleRect r,const char *label,const char *value,const char *placeholder,int focused,int editing){
    ConsoleRect box=r;
    if(label){ConsoleValueRow(c,r,label,focused,1);box=ConsoleValueBox(r);}
    ConsoleRectFill(c,box,editing?0x222a34:0x12171e,255);
    unsigned border=editing?0x9baabd:focused?0x6b7b8d:0x303c48;
    ConsoleRectFill(c,(ConsoleRect){box.x,box.y,box.w,1},border,255);
    ConsoleRectFill(c,(ConsoleRect){box.x,box.y+box.h-2,box.w,2},editing?0xa64035:border,255);
    const unsigned char *visible=(const unsigned char *)(value&&*value?value:placeholder?placeholder:"");
    int filled=value&&*value,trimmed=0;float available=box.w-28;
    while(*visible&&TextWidth((const char *)visible,20)>available){NextCodepoint(&visible);trimmed=1;}
    float x=box.x+10;if(trimmed){ConsoleText(c,x,box.y+(box.h-20)*.5f,20,18,"…",0x8f9baa,0);x+=18;available-=18;while(*visible&&TextWidth((const char *)visible,20)>available)NextCodepoint(&visible);}
    if(editing==2&&filled)ConsoleRectFill(c,(ConsoleRect){x-2,box.y+6,fminf(available,TextWidth((const char *)visible,20))+4,box.h-12},0x657b94,150);
    ConsoleText(c,x,box.y+(box.h-20)*.5f,20,available,(const char *)visible,filled?0xe2e9f0:0x7f8b9a,0);
    if(editing){float caret=x+(filled?TextWidth((const char *)visible,20):0)+2;if(caret>box.x+box.w-10)caret=box.x+box.w-10;float caretH=fminf(24,box.h-12);ConsoleRectFill(c,(ConsoleRect){caret,box.y+(box.h-caretH)*.5f,2,caretH},0xe6edf5,255);}
}
void ConsoleRoundSwatch(ConsoleCanvas *c,ConsoleRect r,unsigned rgb,int selected){
    float radius=r.w*c->density*.5f;
    float cx=(r.x+r.w*.5f)*c->density,cy=(r.y+r.h*.5f)*c->density;
    float outer=radius+(selected?4*c->density:0);
    for(int y=(int)(cy-outer);y<ceilf(cy+outer);y++){
        for(int x=(int)(cx-outer);x<ceilf(cx+outer);x++){
            float distance=hypotf(x+.5f-cx,y+.5f-cy);
            if(distance>outer)continue;
            if(selected&&distance>radius+2*c->density){
                Pixel(c,x,y,0xf2f4f7,255*fminf(1,outer-distance));
            }else if(distance<radius){
                Pixel(c,x,y,distance>radius-1.5f*c->density?0x96a0ab:rgb,255*fminf(1,radius-distance));
            }
        }
    }
}
void ConsoleSwatch(ConsoleCanvas *c,ConsoleRect r,unsigned rgb,int current,int focused){
    ConsoleRectFill(c,r,0x303944,255);
    ConsoleRectFill(c,(ConsoleRect){r.x+2,r.y+2,r.w-4,r.h-4},rgb,255);
    if(current){unsigned ink=focused?0xf1f4f7:0x98a6b6;ConsoleRectFill(c,(ConsoleRect){r.x-2,r.y-2,r.w+4,2},ink,255);ConsoleRectFill(c,(ConsoleRect){r.x-2,r.y+r.h,r.w+4,2},ink,255);ConsoleRectFill(c,(ConsoleRect){r.x-2,r.y,2,r.h},ink,255);ConsoleRectFill(c,(ConsoleRect){r.x+r.w,r.y,2,r.h},ink,255);ConsoleRectFill(c,(ConsoleRect){r.x,r.y+r.h-3,r.w,3},0xa64035,255);}
}
ConsoleRect ConsoleSliderRail(ConsoleRect row){
    float width=fminf(280,row.w*.32f);
    return (ConsoleRect){row.x+row.w-88-width,row.y+row.h*.5f-2,width,4};
}
void ConsoleValue(ConsoleCanvas *c,ConsoleRect r,const char *label,const char *value,int selected,int adjustable,float fraction){
    ConsoleValueRow(c,r,label,selected,adjustable);float vx=r.x+r.w*.52f,vw=r.w*.48f-30;
    if(fraction>=0){
        ConsoleRect rail=ConsoleSliderRail(r);
        ConsoleRectFill(c,rail,0x495665,255);
        float fill=rail.w*fmaxf(0,fminf(1,fraction));
        ConsoleRectFill(c,(ConsoleRect){rail.x,rail.y,fill,rail.h},0xbac6d1,255);
        ConsoleRectFill(c,(ConsoleRect){rail.x+fill-3,rail.y-5,6,rail.h+10},0xe8edf3,255);
        float width=fminf(68,ConsoleTextWidth(value,21,0));
        ConsoleText(c,r.x+r.w-16-width,r.y+(r.h-21)*.5f,21,width+1,value,0xe5ebf0,0);
    }else if(adjustable){
        ConsoleRect box=ConsoleValueBox(r);ConsoleRectFill(c,box,0x10151a,255);
        ConsoleChevron(c,(ConsoleRect){box.x,box.y,24,box.h},-1,selected?2:1);
        ConsoleChevron(c,(ConsoleRect){box.x+box.w-24,box.y,24,box.h},1,selected?2:1);
        CenterText(c,(ConsoleRect){box.x+28,box.y,box.w-56,box.h},value,21,0xe5ebf0);
    }else ConsoleText(c,vx+5,r.y+13,21,vw-10,value,0xe5ebf0,0);
}
void ConsoleCarRatings(ConsoleCanvas *c,const int ratings[4]){
    static const char *const labels[]={"ACCELERATION","MAXIMUM SPEED","HANDLING","GRIP"};
    for(int i=0;i<4;i++){
        float y=346+41*i;
        ConsoleText(c,54,y,17,240,labels[i],0xb8c2cd,0);
        ConsoleRect rail={54,y+21,240,3};
        ConsoleRectFill(c,rail,0xffffff,32);
        rail.w*=fminf(96,fmaxf(0,ratings[i]))/96.f;
        if(rail.w>0)ConsoleRectFill(c,rail,0xbbc4ce,255);
    }
}

void ConsoleRecordRow(ConsoleCanvas *c,int index,const char *driver,const char *time){
    float y=314+index*60;
    char label[32];
    snprintf(label,sizeof(label),"%02d  %.8s",index+1,driver);
    ConsoleRectFill(c,(ConsoleRect){54,y,1172,60},0x111924,184);
    ConsoleRectFill(c,(ConsoleRect){54,y+59,1172,1},0xffffff,26);
    ConsoleText(c,72,y+19,21,650,label,0xe4eaf0,0);
    ConsoleText(c,1206-ConsoleTextWidth(time,21,0),y+19,21,220,time,0xe4eaf0,0);
}
void ConsoleFormatCredits(char out[32],unsigned credits){
    char digits[16];
    int count=snprintf(digits,sizeof(digits),"%u",credits);
    memcpy(out,"Cr. ",4);
    int pos=4;
    for(int i=0;i<count;i++){
        if(i && (count-i)%3==0)out[pos++]=',';
        out[pos++]=digits[i];
    }
    out[pos]=0;
}
void ConsoleFrame(ConsoleCanvas *c,const char *title,const char *mode,const char *help){
    float x=54;
    if(mode&&*mode){
        float width=ConsoleTextWidth(mode,19,0);
        ConsoleRectFill(c,(ConsoleRect){x,51,width+24,26},0xb52a2d,255);
        ConsoleText(c,x+12,53,19,width+1,mode,0xffffff,0);
        x+=width+44;
    }
    if(title&&*title)ConsoleText(c,x,41,34,1226-x,title,0xe9edf1,1);
    ConsoleRectFill(c,(ConsoleRect){54,98,1172,1},0x77818c,85);
    ConsoleText(c,54,610,18,1152,help,0xaeb8c5,0);
    ConsoleRectFill(c,(ConsoleRect){54,632,1172,1},0x77818c,85);
}
void ConsoleArtwork(ConsoleCanvas *c,ConsoleRect r,int id,float opacity){
    int sx,sy,w,h,stride;const unsigned char *rgba=MenuArtPixels(id,&sx,&sy,&w,&h,&stride);if(!rgba||r.w<=0||r.h<=0||opacity<=0)return;
    int dw=(int)(r.w*c->density),dh=(int)(r.h*c->density);if(dw<=0||dh<=0)return;
    for(int y=0;y<dh;y++)for(int x=0;x<dw;x++){const unsigned char *p=rgba+(sy+y*h/dh)*stride+(sx+x*w/dw)*4;Pixel(c,(int)(r.x*c->density)+x,(int)(r.y*c->density)+y,(unsigned)(p[0]<<16)|(unsigned)(p[1]<<8)|p[2],(int)(p[3]*opacity));}
}
void ConsoleStudioWireframe(ConsoleCanvas *c){
    /* A 2:3 illustration contained in the mockup's 270 by 426 frame. */
    ConsoleArtwork(c,(ConsoleRect){302,184.5f,270,405},0,.085f);
}
void ConsoleImage(ConsoleCanvas *c,ConsoleRect r,const unsigned char *rgba,int width,int height){
    if(!rgba||width<=0||height<=0||r.w<=0||r.h<=0)return;
    r.x*=c->density;r.y*=c->density;r.w*=c->density;r.h*=c->density;
    for(int y=0;y<(int)r.h;y++)for(int x=0;x<(int)r.w;x++){int sx=x*width/(int)r.w,sy=y*height/(int)r.h;const unsigned char *p=rgba+((size_t)sy*width+sx)*4;Pixel(c,(int)r.x+x,(int)r.y+y,(unsigned)(p[0]<<16)|(unsigned)(p[1]<<8)|p[2],p[3]);}
}

/* New metalwork, built from analytic bevels rather than game sprite atlases.
 * The same geometry scales down for trophy shelves and up for race results. */
void ConsoleAward(ConsoleCanvas *c,ConsoleRect r,int place,float reveal){
    if(place<1||place>3||r.w<=0||r.h<=0||reveal<=0)return;
    reveal=fminf(1,reveal);float width=r.w*(.16f+.84f*sinf(reveal*1.5707963268f));
    float x=r.x+(r.w-width)*.5f;
    unsigned metal=place==1?0xd3bc83:place==2?0xb8c1cc:0xb98d76;
    for(int y=0;y<(int)r.h;y++){
        float v=y/r.h,bevel=fmaxf(0,.18f-fminf(v,1-v))*width;
        float light=v<.32f?1.1f-v*.75f:.70f+(v-.32f)*.30f;
        unsigned rgb=0;for(int k=0;k<3;k++){int value=(int)(((metal>>(k*8))&255)*light);if(value>255)value=255;rgb|=(unsigned)value<<(k*8);}
        ConsoleRectFill(c,(ConsoleRect){x+bevel,r.y+y,width-2*bevel,1},rgb,255);
        if(y>3&&y<r.h-4)ConsoleRectFill(c,(ConsoleRect){x+bevel+3,r.y+y,fmaxf(0,width-2*bevel-6),1},0x202328,255);
    }
    if(reveal>.35f){char ordinal[8];snprintf(ordinal,sizeof(ordinal),"%d%s",place,place==1?"st":place==2?"nd":"rd");
        ConsoleText(c,x+width*.18f,r.y+r.h*.17f,r.h*.58f,width*.72f,ordinal,metal,1);
        ConsoleRectFill(c,(ConsoleRect){x+width*.2f,r.y+r.h*.78f,width*.60f,2},metal,255);
    }
}
static void ArtPanel(ConsoleCanvas *c,ConsoleRect r){
    ConsoleRectFill(c,r,0x171b20,248);
    ConsoleRectFill(c,(ConsoleRect){r.x,r.y,r.w,1},0x818a94,220);
    ConsoleRectFill(c,(ConsoleRect){r.x,r.y+r.h-1,r.w,1},0x414950,255);
    ConsoleRectFill(c,(ConsoleRect){r.x,r.y,3,r.h},0x9e3930,255);
}
void ConsoleEconomy(ConsoleCanvas *c,ConsoleRect r,int credits,int price,int available,float reveal){
    if(reveal<=0)return;reveal=fminf(1,reveal);r.x-=22*(1-reveal);ArtPanel(c,r);
    char text[48];float x=r.x+17,w=r.w-34;
    ConsoleText(c,x,r.y+15,18,w,"CREDITS",0x9aa4ae,0);
    snprintf(text,sizeof(text),"%d CR",credits);ConsoleText(c,x,r.y+38,31,w,text,0xe5e8eb,1);
    ConsoleRectFill(c,(ConsoleRect){x,r.y+81,w,1},0x4c555f,170);
    ConsoleText(c,x,r.y+96,18,w,"PRICE",0x9aa4ae,0);
    if(available)snprintf(text,sizeof(text),"%d CR",price);else snprintf(text,sizeof(text),"Unavailable");
    ConsoleText(c,x,r.y+120,29,w,text,0xe5e8eb,1);
    int enough=available&&credits>=price;
    ConsoleText(c,x,r.y+166,18,w,!available?"NO PURCHASE AVAILABLE":enough?"AFTER PURCHASE":"MORE CREDITS NEEDED",enough?0x9aa4ae:0xe0a496,0);
    if(available){snprintf(text,sizeof(text),"%d CR",enough?credits-price:price-credits);ConsoleText(c,x,r.y+190,29,w,text,enough?0xe5e8eb:0xe0a496,1);}
}
void ConsoleCollection(ConsoleCanvas *c,ConsoleRect r,int owned,int total){
    if(total<=0)return;owned=owned<0?0:owned>total?total:owned;ArtPanel(c,r);
    char text[48];snprintf(text,sizeof(text),"%d / %d OWNED",owned,total);
    ConsoleText(c,r.x+15,r.y+12,20,r.w-30,text,0xc9d0d6,1);
    float gap=3,bar=(r.w-30-(total-1)*gap)/total;
    for(int i=0;i<total;i++)ConsoleRectFill(c,(ConsoleRect){r.x+15+i*(bar+gap),r.y+r.h-12,bar,3},i<owned?0xabb5bf:0x343c44,255);
}
void ConsoleEngine(ConsoleCanvas *c,ConsoleRect r,int power,int powerRpm,int torqueWhole,int torqueFraction,int torqueRpm){
    ArtPanel(c,r);char text[96];
    ConsoleText(c,r.x+16,r.y+9,17,100,"ENGINE",0x9aa4ae,0);
    snprintf(text,sizeof(text),"%d PS / %d rpm",power,powerRpm);
    ConsoleText(c,r.x+116,r.y+8,22,(r.w-140)*.49f,text,0xdce1e6,1);
    snprintf(text,sizeof(text),"%d.%d kg-m / %d rpm",torqueWhole,torqueFraction,torqueRpm);
    ConsoleText(c,r.x+r.w*.54f,r.y+8,22,r.w*.46f-16,text,0xdce1e6,1);
}
