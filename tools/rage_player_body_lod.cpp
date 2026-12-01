// Offline single-submesh RMESH authoring utility. Link with meshoptimizer.
// Simplify each consecutive material run independently to preserve draw order.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <vector>
extern "C" size_t meshopt_simplifyWithAttributes(unsigned*,const unsigned*,size_t,const float*,size_t,size_t,const float*,size_t,const float*,size_t,const unsigned char*,size_t,float,unsigned,float*);
using Vertex = std::array<uint32_t,10>;
static uint32_t word(const char* p){uint32_t value;std::memcpy(&value,p,4);return value;}
int main(int argc,char**argv){
    if(argc!=3)return 2;
    std::ifstream input(argv[1],std::ios::binary);
    std::vector<char> src((std::istreambuf_iterator<char>(input)),{});
    if(src.size()<32||word(src.data()+8)!=1||word(src.data()+12)!=1)return 1;
    unsigned nv=word(src.data()+16),ni=word(src.data()+20);
    if(!ni||ni%3||src.size()!=32ull+40ull*nv+4ull*ni||word(src.data()+24)||word(src.data()+28)!=ni)return 1;
    const char* vertices=src.data()+32;
    std::vector<Vertex> output;
    std::vector<unsigned> indices;
    std::map<Vertex,unsigned> destination;
    for(unsigned start=0;start<ni;){
        std::vector<unsigned> run;
        std::vector<Vertex> local;
        std::vector<float> positions,attributes;
        std::map<Vertex,unsigned> lookup;
        unsigned material=0;
        for(;start<ni;start++){
            unsigned index=word(vertices+40ull*nv+4ull*start);
            if(index>=nv)return 1;
            Vertex v;std::memcpy(v.data(),vertices+40ull*index,40);
            if(run.empty())material=v[9];
            if(material!=v[9])break;
            auto inserted=lookup.emplace(v,local.size());
            if(inserted.second){
                local.push_back(v);
                float xyz[3],normal[3],uv[2];std::memcpy(xyz,v.data(),12);std::memcpy(normal,v.data()+3,12);std::memcpy(uv,v.data()+7,8);
                positions.insert(positions.end(),xyz,xyz+3);
                attributes.insert(attributes.end(),normal,normal+3);attributes.insert(attributes.end(),uv,uv+2);
                for(int c=0;c<4;c++)attributes.push_back(((v[6]>>(8*c))&255)/255.f);
            }
            run.push_back(inserted.first->second);
        }
        if(run.size()%3)return 1;
        std::vector<unsigned> reduced(run.size());size_t count=run.size();
        if(count>=96){
            const float weights[]={.25f,.25f,.25f,1,1,.5f,.5f,.5f,1};
            count=meshopt_simplifyWithAttributes(reduced.data(),run.data(),run.size(),positions.data(),local.size(),12,attributes.data(),36,weights,9,nullptr,3*(run.size()/9),.006f,1,nullptr);
        }else reduced=run;
        if(!count||count%3)return 1;
        for(size_t i=0;i<count;i++){
            const Vertex& v=local.at(reduced[i]);auto entry=destination.emplace(v,output.size());
            if(entry.second)output.push_back(v);
            indices.push_back(entry.first->second);
        }
    }
    std::ofstream out(argv[2],std::ios::binary);uint32_t header[]={uint32_t(output.size()),uint32_t(indices.size()),0,uint32_t(indices.size())};
    out.write(src.data(),16);out.write(reinterpret_cast<char*>(header),16);
    out.write(reinterpret_cast<char*>(output.data()),output.size()*40);
    out.write(reinterpret_cast<char*>(indices.data()),indices.size()*4);out.close();return !out;
}
