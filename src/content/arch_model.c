#include "arch_model.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define PI 3.14159265358979323846
static int Append(RageArchModel *m,RageRuntimeVertex v){
    if(m->count==m->capacity){uint32_t c=m->capacity?m->capacity*2:4096;if(c>196608)return 0;
        void *p=realloc(m->vertices,(size_t)c*sizeof(v));if(!p)return 0;m->vertices=p;m->capacity=c;}
    m->vertices[m->count++]=v;return 1;
}
static RageRuntimeVertex Vertex(double x,double y,double z,double u,double v,unsigned material){
    RageRuntimeVertex p={0};p.position[0]=(float)x;p.position[1]=(float)y;p.position[2]=(float)z;
    p.uv[0]=(float)u;p.uv[1]=(float)v;p.material=material;
    p.color[0]=p.color[1]=p.color[2]=128;p.color[3]=255;return p;
}
static int Triangle(RageArchModel *m,RageRuntimeVertex a,RageRuntimeVertex b,RageRuntimeVertex c,const double desired[3],int smooth){
    double ab[3],ac[3],n[3],dot=0;for(int k=0;k<3;k++){ab[k]=b.position[k]-a.position[k];ac[k]=c.position[k]-a.position[k];}
    for(int k=0;k<3;k++){n[k]=ab[(k+1)%3]*ac[(k+2)%3]-ab[(k+2)%3]*ac[(k+1)%3];dot+=n[k]*desired[k];}
    double length=sqrt(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]);if(length<.0001)return 1;
    if(dot<0){RageRuntimeVertex temp=b;b=c;c=temp;for(int k=0;k<3;k++)n[k]=-n[k];}
    RageRuntimeVertex p[3]={a,b,c};for(int i=0;i<3;i++){
        if(!smooth)for(int k=0;k<3;k++)p[i].normal[k]=(float)(n[k]/length);
        if(!Append(m,p[i]))return 0;
    }
    return 1;
}
static int Quad(RageArchModel *m,const double p[4][3],const double n[3],unsigned material,int tile){
    RageRuntimeVertex v[4];int axis=fabs(n[0])>.8?2:0;
    for(int i=0;i<4;i++){
        double u=tile?(.5+p[i][axis]/2048):(i==1||i==2),w=tile?(fabs(n[1])>.8?(.5+p[i][2]/2048):(1-p[i][1]/2048)):(i>=2);
        v[i]=Vertex(p[i][0],p[i][1],p[i][2],u,w,material);
    }
    return Triangle(m,v[0],v[1],v[2],n,0)&&Triangle(m,v[0],v[2],v[3],n,0);
}
static int WallWithHole(RageArchModel *m,const double p[4][3],const double n[3],double left,double right,double bottom,double top){
    double x0=p[0][0],x1=p[0][0],y0=p[0][1],y1=p[0][1],z=p[0][2];
    for(int i=1;i<4;i++){x0=fmin(x0,p[i][0]);x1=fmax(x1,p[i][0]);y0=fmin(y0,p[i][1]);y1=fmax(y1,p[i][1]);}
    const double rectangles[4][4]={{x0,left,y0,y1},{right,x1,y0,y1},{left,right,y0,bottom},{left,right,top,y1}};
    for(int i=0;i<4;i++){const double *r=rectangles[i];if(r[1]<=r[0]||r[3]<=r[2])continue;
        const double q[4][3]={{r[0],r[2],z},{r[1],r[2],z},{r[1],r[3],z},{r[0],r[3],z}};
        if(!Quad(m,q,n,0,1))return 0;
    }return 1;
}
static int Box(RageArchModel *m,double x,double y,double z,double w,double h,double d,unsigned mat){
    double a=x-w/2,b=x+w/2,c=y-h/2,e=y+h/2,f=z-d/2,g=z+d/2;
    const double p[6][4][3]={{{a,c,f},{b,c,f},{b,e,f},{a,e,f}},{{b,c,g},{a,c,g},{a,e,g},{b,e,g}},
        {{a,c,g},{a,c,f},{a,e,f},{a,e,g}},{{b,c,f},{b,c,g},{b,e,g},{b,e,f}},
        {{a,e,f},{b,e,f},{b,e,g},{a,e,g}},{{a,c,g},{b,c,g},{b,c,f},{a,c,f}}};
    const double n[6][3]={{0,0,-1},{0,0,1},{-1,0,0},{1,0,0},{0,1,0},{0,-1,0}};
    for(int i=0;i<6;i++){
        /* Every applied box has its rear face embedded in the main stone
         * body; omit it rather than rendering an invisible contact face. */
        if((z>0&&i==0)||(z<0&&i==1))continue;
        if(!Quad(m,p[i],n[i],mat,mat==0))return 0;
    }return 1;
}
/* A rectangular profile supplies real bevels/cornice ledges, rather than
 * stacking coplanar textured rectangles. Each level is {height,width,depth}. */
static int Profile(RageArchModel *m,double x,const double (*levels)[3],unsigned count){
    for(unsigned i=0;i+1<count;i++){
        double y=levels[i][0],h=levels[i+1][0],a=levels[i][1]*.5,b=levels[i+1][1]*.5,c=levels[i][2]*.5,d=levels[i+1][2]*.5;
        const double p[4][4][3]={{{x-a,y,-c},{x+a,y,-c},{x+b,h,-d},{x-b,h,-d}},{{x+a,y,c},{x-a,y,c},{x-b,h,d},{x+b,h,d}},
            {{x-a,y,c},{x-a,y,-c},{x-b,h,-d},{x-b,h,d}},{{x+a,y,-c},{x+a,y,c},{x+b,h,d},{x+b,h,-d}}};
        const double n[4][3]={{0,0,-1},{0,0,1},{-1,0,0},{1,0,0}};
        for(int side=0;side<4;side++){
            if(x!=0&&y>=674&&side==(x>0?2:3))continue;
            /* The opaque applied panels replace this area: do not shade a
             * second full wall immediately behind the same carving. */
            if(side<2&&x!=0&&y==194&&h==647){
                if(!WallWithHole(m,p[side],n[side],x-134,x+134,212,588))return 0;
            }else if(side<2&&x!=0&&y==674&&h==1000.5){
                if(!WallWithHole(m,p[side],n[side],x-155,x+155,676,986))return 0;
            }else if(side<2&&x==0&&y==1035&&h==1194){
                if(!WallWithHole(m,p[side],n[side],-923,923,1041,1188))return 0;
            }else if(!Quad(m,p[side],n[side],0,1))return 0;
        }
    }
    for(unsigned i=0;i<2;i++){
        if((x!=0&&i==1)||(x==0&&levels[0][0]==1000.5&&i==0))continue;
        unsigned j=i?count-1:0;double y=levels[j][0],w=levels[j][1]*.5,d=levels[j][2]*.5;
        const double p[4][3]={{x-w,y,-d},{x+w,y,-d},{x+w,y,d},{x-w,y,d}},n[3]={0,i?1:-1,0};
        if(!Quad(m,p,n,0,1))return 0;
    }
    return 1;
}
static double Relief(double u,double v){
    double x=(u-.5)*2,y=(v-.5)*2,r=sqrt(x*x+y*y),theta=atan2(y,x);
    {double ring=4*exp(-pow((r-.78)/.045,2))+3*exp(-pow((r-.66)/.035,2));
        double petal=3*exp(-pow((r-.43)/.2,2))*(.6+.4*cos(theta*8));
        return ring+petal+5*exp(-r*r/.025);}

}
static int Panel(RageArchModel *m,double x,double y,double width,double height,int side,int rosette){
    double z=side*183;unsigned mat=rosette?2:1,nx=8,ny=8;
    if(!Box(m,x,y,side*176,width+16,height+16,14,3))return 0;
    if(!rosette){
        /* The high-resolution carving reads at racing distance; a framed
         * panel and its real frame carry depth without a dense hidden grid. */
        const double n[3]={0,0,side};
        RageRuntimeVertex p[4]={Vertex(x-width/2,y-height/2,side*184,0,1,mat),Vertex(x+width/2,y-height/2,side*184,1,1,mat),Vertex(x+width/2,y+height/2,side*184,1,0,mat),Vertex(x-width/2,y+height/2,side*184,0,0,mat)};
        return Triangle(m,p[0],p[1],p[2],n,0)&&Triangle(m,p[0],p[2],p[3],n,0);
    }
    for(unsigned j=0;j<ny;j++)for(unsigned i=0;i<nx;i++){
        RageRuntimeVertex p[4];const unsigned coords[4][2]={{i,j},{i+1,j},{i+1,j+1},{i,j+1}};
        for(int k=0;k<4;k++){double u=(double)coords[k][0]/nx,v=(double)coords[k][1]/ny;
            p[k]=Vertex(x+(u-.5)*width,y+(.5-v)*height,z+side*Relief(u,v),u,v,mat);
            double dhx=(Relief(u+.001,v)-Relief(u-.001,v))/(.002*width),dhy=-(Relief(u,v+.001)-Relief(u,v-.001))/(.002*height);
            double len=sqrt(1+dhx*dhx+dhy*dhy);p[k].normal[0]=(float)(-dhx/len);p[k].normal[1]=(float)(-dhy/len);p[k].normal[2]=(float)(side/len);
        }const double n[3]={0,0,side};
        if(!Triangle(m,p[0],p[1],p[2],n,1)||!Triangle(m,p[0],p[2],p[3],n,1))return 0;
    }
    return 1;
}
static int Voussoir(RageArchModel *m,double a,double b,int side){
    /* Closed, beveled individual wedge. The backing arch stays continuous. */
    double r0=529,r1=591,v0=282.5,v1=341.25,spring=659.25,z=side*183;
    double p[4][3]={{r0*cos(a),spring+v0*sin(a),z},{r0*cos(b),spring+v0*sin(b),z},
                   {r1*cos(b),spring+v1*sin(b),z},{r1*cos(a),spring+v1*sin(a),z}};
    double front[4][3],center[3]={0};for(int i=0;i<4;i++)for(int k=0;k<3;k++)center[k]+=p[i][k]/4;
    for(int i=0;i<4;i++){front[i][0]=p[i][0]*.94+center[0]*.06;front[i][1]=p[i][1]*.94+center[1]*.06;front[i][2]=side*193;}
    const double n[3]={0,0,side};if(!Quad(m,front,n,3,0))return 0;
    for(int i=0;i<4;i++){int j=(i+1)%4;double q[4][3];memcpy(q[0],p[i],sizeof(q[0]));memcpy(q[1],p[j],sizeof(q[1]));memcpy(q[2],front[j],sizeof(q[2]));memcpy(q[3],front[i],sizeof(q[3]));
        if(!Quad(m,q,n,3,0))return 0;}
    return 1;
}
int RageArchModelBuild(RageArchModel *m){
    if(!m)return 0;memset(m,0,sizeof(*m));
    const double pier[][3]={{0,465,344},{160,465,344},{177,465,344},{194,394,344},
        {647,394,344},{659.25,410,360},{674,394,344},{1000.5,394,344}};
    for(int sign=-1;sign<=1;sign+=2){
        if(!Profile(m,sign*726,pier,sizeof(pier)/sizeof(pier[0])))goto fail;
        for(int side=-1;side<=1;side+=2){
            if(!Panel(m,sign*726,400,252,360,side,0)||!Panel(m,sign*726,831,294,294,side,1))goto fail;
            /* Slender engaged pilasters frame the lower stone panels. */
            for(int edge=-1;edge<=1;edge+=2)if(!Box(m,sign*726+edge*158,400,side*182,24,400,26,3))goto fail;
        }
    }
    const double attic[][3]={{1000.5,1846,344},{1012,1892,376},{1026,1892,376},{1035,1846,344},
        {1194,1846,344},{1202,1870,366},{1210,1870,366},{1220,1918,402},{1237,1918,402},{1246.5,1884,382}};
    if(!Profile(m,0,attic,sizeof(attic)/sizeof(attic[0])))goto fail;
    const double crown[][3]={{1246.5,1262,208},{1316,456,198}};
    if(!Profile(m,0,crown,2))goto fail;
    for(int side=-1;side<=1;side+=2){
        /* Frieze band uses complete tiles, never UVs outside its own image. */
        for(int i=0;i<8;i++){
            double x=-923+i*(1846.0/8),right=x+1846.0/8;
            const double n[3]={0,0,side};
            RageRuntimeVertex v[4]={Vertex(x,1041,side*174,0,1,4),Vertex(right,1041,side*174,1,1,4),Vertex(right,1188,side*174,1,0,4),Vertex(x,1188,side*174,0,0,4)};
            if(!Triangle(m,v[0],v[1],v[2],n,0)||!Triangle(m,v[0],v[2],v[3],n,0))goto fail;
        }
        const double rim[4][4][3]={{{-923,1041,side*172},{923,1041,side*172},{923,1041,side*174},{-923,1041,side*174}},
            {{923,1188,side*172},{-923,1188,side*172},{-923,1188,side*174},{923,1188,side*174}},
            {{-923,1041,side*172},{-923,1041,side*174},{-923,1188,side*174},{-923,1188,side*172}},
            {{923,1041,side*174},{923,1041,side*172},{923,1188,side*172},{923,1188,side*174}}};
        const double rimNormals[4][3]={{0,-1,0},{0,1,0},{-1,0,0},{1,0,0}};
        for(int i=0;i<4;i++)if(!Quad(m,rim[i],rimNormals[i],3,0))goto fail;
        for(int i=0;i<48;i++)if(!Box(m,-900+i*(1800.0/47),1019,side*196,22,14,16,3))goto fail;
    }
    for(int i=0;i<48;i++){
        double a=PI*i/48,b=PI*(i+1)/48,x=529*cos(a),u=529*cos(b),y=659.25+282.5*sin(a),v=659.25+282.5*sin(b);
        for(int side=-1;side<=1;side+=2){const double p[4][3]={{x,y,side*172},{u,v,side*172},{u,1000.5,side*172},{x,1000.5,side*172}},n[3]={0,0,side};if(!Quad(m,p,n,0,1))goto fail;
            }
        RageRuntimeVertex p[4]={Vertex(x,y,-172,(double)i/48,0,3),Vertex(u,v,-172,(double)(i+1)/48,0,3),Vertex(u,v,172,(double)(i+1)/48,1,3),Vertex(x,y,172,(double)i/48,1,3)};
        for(int k=0;k<4;k++){double theta=(k==0||k==3)?a:b,nx=-cos(theta)/529,ny=-sin(theta)/282.5,len=hypot(nx,ny);p[k].normal[0]=(float)(nx/len);p[k].normal[1]=(float)(ny/len);}
        const double n[3]={-(cos(a)+cos(b)),-(sin(a)+sin(b)),0};
        if(!Triangle(m,p[0],p[1],p[2],n,1)||!Triangle(m,p[0],p[2],p[3],n,1))goto fail;
    }
    for(int i=0;i<32;i++)for(int side=-1;side<=1;side+=2)
        if(!Voussoir(m,PI*i/32+.002,PI*(i+1)/32-.002,side))goto fail;
    if(m->count>RAGE_ARCH_TRIANGLE_BUDGET*3u)goto fail;
    return 1;
fail:RageArchModelFree(m);return 0;
}
void RageArchModelFree(RageArchModel *m){if(m){free(m->vertices);memset(m,0,sizeof(*m));}}
