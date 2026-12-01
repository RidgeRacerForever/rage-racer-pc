// Integrate a finite cloud layer into the environment map. Optical depth and
// lighting are independent of the course palette, so compute them only once.
#include "cloud_field.h"
#include <fstream>
#include "modern/cloud_noise.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace labsky {
inline float ramp(float a,float b,float x) {
    float f=std::clamp((x-a)/(b-a),0.f,1.f);
    return f*f*(3.f-2.f*f);
}

class Layer {
    static constexpr int side=256;
    std::array<float,side*side> density;
    float sample(float x,float y) const {
        int ix=int(std::floor(x)), iy=int(std::floor(y));
        float fx=x-float(ix),fy=y-float(iy);
        auto at=[&](int a,int b){return density[(b&(side-1))*side+(a&(side-1))];};
        return std::lerp(std::lerp(at(ix,iy),at(ix+1,iy),fx),
                         std::lerp(at(ix,iy+1),at(ix+1,iy+1),fx),fy);
    }
public:
    Layer() {
        for(int y=0;y<side;++y) for(int x=0;x<side;++x) {
            float a=x/64.f,b=y/64.f;
            float warp=CloudValue(a,3.4f,b,4)-.5f;
            float sum=0,weight=.54f;
            for(int octave=0;octave<6;++octave) {
                int period=4<<octave;
                float scale=float(1<<octave);
                sum+=weight*CloudValue((a+warp*.8f)*scale+11.2f,float(octave)*2.7f,
                                       (b-warp*.65f)*scale,period);
                weight*=.5f;
            }
            density[y*side+x]=sum;
        }
    }
    Cloud ray(float x,float h,float z) const {
        if(h<.018f) return {};
        float transmission=1.f,scatter=0.f;
        constexpr int steps=10;
        for(int step=0;step<steps;++step) {
            float t=(step+.5f)/steps;
            float distance=(1.0f+t*.34f)/h;
            float px=x*distance*28.f+78.f, pz=z*distance*28.f+57.f;
            float field=sample(px+4.f*t,pz-3.f*t);
            float thickness=ramp(.36f,.73f,field);
            float vertical=ramp(0.f,.22f,t)*(1.f-ramp(.22f+thickness*.49f,.31f+thickness*.63f,t));
            float mass=vertical*ramp(.44f,.63f,field);
            if(mass<.001f) continue;
            float absorb=1.f-std::exp(-mass*.49f/std::max(.20f,h));
            // Nearby higher columns attenuate oblique sunlight at the cloud base.
            float shade=ramp(.40f,.68f,sample(px-4.f,pz+3.f));
            float light=std::clamp(.44f+.39f*t+.32f*(1.f-shade),0.f,1.f);
            scatter+=transmission*absorb*light;
            transmission*=1.f-absorb;
        }
        float opacity=1.f-transmission;
        float light=opacity>0.f ? scatter/opacity : 0.f;
        return {uint8_t(255.f*opacity*ramp(.018f,.095f,h)+.5f),uint8_t(255.f*light+.5f)};
    }
};
inline const std::vector<Cloud>& clouds() {
    static const auto data=[] {
        Layer layer;
        std::vector<Cloud> result(6*faceSize*faceSize);
        for(int face=0;face<6;++face) for(int y=0;y<faceSize;++y) for(int x=0;x<faceSize;++x) {
            float u=2.f*(x+.5f)/faceSize-1.f,v=2.f*(y+.5f)/faceSize-1.f;
            float n=1.f/std::sqrt(1.f+u*u+v*v);
            const float directions[6][3]={{1,-v,-u},{-1,-v,u},{u,1,v},{u,-1,-v},{u,-v,1},{-u,-v,-1}};
            auto& d=directions[face];
            result[(face*faceSize+y)*faceSize+x]=layer.ray(d[0]*n,d[1]*n,d[2]*n);
        }
        return result;
    }();
    return data;
}
}

int main(int argc,char** argv) {
    if(argc!=2) return 1;
    std::ofstream out(argv[1],std::ios::binary);
    const auto& pixels=labsky::clouds();
    out.write(reinterpret_cast<const char*>(pixels.data()),pixels.size()*sizeof(labsky::Cloud));
    out.close();
    return out ? 0 : 1;
}
