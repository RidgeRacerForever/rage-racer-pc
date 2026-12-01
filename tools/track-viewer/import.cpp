// Import a retail course layout into a self-contained, metre-scale GLB.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <stdexcept>
#include <vector>
#include <tuple>
extern "C" {
#include "content/track_pack.h"
#include "content/sha256.h"
#include "render/rmesh.h"
#include "render/road_surface.h"
#include "yyjson.h"
}
#define CGLTF_IMPLEMENTATION
#include "../../external/cgltf/cgltf.h"
namespace fs = std::filesystem;
using Bytes = std::vector<unsigned char>;
using Point = std::array<float,3>;
constexpr float unitsPerMetre = 32;
static void require(bool condition, const char *message) {
    if (!condition) throw std::runtime_error(message);
}
static Bytes load(const fs::path &path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    auto size = file.tellg();
    if (size <= 0 || size > 128*1024*1024) throw std::runtime_error("Unreadable input: " + path.string());
    Bytes bytes(static_cast<size_t>(size));
    file.seekg(0);
    require(bool(file.read(reinterpret_cast<char*>(bytes.data()),size)), "Short read");
    return bytes;
}
static int integer(yyjson_val *value) {
    require(yyjson_is_int(value) && std::abs(yyjson_get_num(value)) < 1e8, "Invalid export integer");
    return static_cast<int>(yyjson_get_num(value));
}
struct Vertex {
    Point p;
    std::array<float,2> uv;
    std::array<unsigned char,4> color;
};
static_assert(sizeof(Vertex)==24);
struct Face {
    Vertex v[3];
    int image;
    bool terrain;
    bool road = false;
    bool singleSided = false;
    int depthBias = 0;
};
#include "texture_pages.h"
struct Source {
    bool layeredPavement=false;
    TexturePages texturePages;
    std::vector<Face> faces;
    std::map<std::array<int,6>,int> images;
    std::vector<RoadPoint> stations;
    std::vector<bool> alternatePage;
};
static std::map<int,int> registerImages(Source &source, yyjson_val *bank) {
    std::map<int,int> images;
    size_t i,max; yyjson_val *item;
    auto materials=yyjson_obj_get(bank,"materials");
    yyjson_arr_foreach(materials,i,max,item) {
        std::array<int,6> key;
        unsigned j=0;
        for(auto name:{"page","clut","windowWidthU","windowWidthV","windowOffsetU","windowOffsetV"})
            key[j++]=integer(yyjson_obj_get(item,name));
        auto texture=source.images.emplace(key,static_cast<int>(source.images.size())).first;
        images.emplace(integer(yyjson_obj_get(item,"source")),texture->second);
    }
    return images;
}
// Both sides of a billboard share its four corners, but may use opposite diagonals.
static void markTwoSidedPanels(std::vector<Face> &faces, size_t first) {
    using Ring = std::array<Point, 4>;
    std::map<Ring, std::vector<std::pair<size_t, bool>>> panels;
    for (size_t i = first; i + 1 < faces.size(); i += 2) {
        const auto &a = faces[i], &b = faces[i + 1];
        if (a.v[2].p != b.v[0].p || a.v[1].p != b.v[1].p)
            continue;
        Ring ring = {a.v[0].p, a.v[1].p, b.v[2].p, a.v[2].p};
        auto distinct = ring;
        std::sort(distinct.begin(), distinct.end());
        if (std::adjacent_find(distinct.begin(), distinct.end()) != distinct.end())
            continue;
        std::rotate(ring.begin(), std::min_element(ring.begin(), ring.end()), ring.end());
        bool reverse = ring[3] < ring[1];
        if (reverse)
            std::swap(ring[1], ring[3]);
        panels[ring].emplace_back(i, reverse);
    }
    for (const auto &[ring, items] : panels) {
        bool firstSide = items.front().second;
        bool opposite = std::any_of(items.begin(), items.end(),
                                    [firstSide](auto item) { return item.second != firstSide; });
        if (opposite)
            for (auto [i, side] : items)
                faces[i].singleSided = faces[i + 1].singleSided = true;
    }
}
static void readBank(Source &source, yyjson_val *bank, const fs::path &path, bool terrain) {
    const size_t firstFace=source.faces.size();
    auto bytes = load(path);
    RageRuntimeMesh mesh;
    require(RuntimeMeshOpen(&mesh,bytes.data(),bytes.size()), "Invalid mesh");
    auto images=registerImages(source,bank);
    std::vector<std::array<int,6>> keys(source.images.size());
    for(auto &[key,id]:source.images)keys[id]=key;
    size_t i,max; yyjson_val *item;
    auto instances=yyjson_obj_get(bank,"instances");
    require(yyjson_is_arr(instances) && (!terrain || yyjson_arr_size(instances)>0),"Missing scene instances");
    yyjson_arr_foreach(instances,i,max,item) {
        auto pos=yyjson_obj_get(item,"position");
        Point offset;
        for(int a=0;a<3;a++) offset[a]=integer(yyjson_arr_get(pos,a));
        double yaw=integer(yyjson_obj_get(item,"yaw"))*6.283185307179586/4096;
        uint32_t first,count;
        require(RuntimeMeshRange(&mesh,integer(yyjson_obj_get(item,"mesh")),&first,&count) && count%3==0,"Invalid instance range");
        require(source.faces.size()+count/3<2000000,"Scene too large");
        for(uint32_t t=0;t<count;t+=3) {
            Face face{}; face.terrain=terrain;
            for(unsigned k=0;k<3;k++) {
                uint32_t index; RageRuntimeVertex v;
                require(RuntimeMeshIndex(&mesh,first+t+k,&index) && RuntimeMeshVertex(&mesh,index,&v),"Invalid vertex");
                auto &out=face.v[k];
                float x=v.position[0]*.25f, z=v.position[2]*.25f;
                out.p={float(offset[0]+cos(yaw)*x-sin(yaw)*z),offset[1]+v.position[1]*.25f,float(offset[2]+sin(yaw)*x+cos(yaw)*z)};
                for(int axis:{0,2}) if(terrain) {
                    float edge=std::round(out.p[axis]/2048)*2048;
                    if(std::abs(out.p[axis]-edge)<=.5f) out.p[axis]=edge;
                }
                for(float &p:out.p) p/=unitsPerMetre;
                out.uv={v.uv[0],v.uv[1]};
                if (source.layeredPavement && (v.material & RAGE_RUNTIME_MATERIAL_METADATA))
                    face.depthBias =
                        static_cast<int8_t>(v.material >> RAGE_RUNTIME_MATERIAL_DEPTH_BIAS_SHIFT);
                int slot=v.material&65535;
                int image=slot==65535?-1:images.at(slot);
                if(k) require(face.image==image,"Mixed face material");
                face.image=image;
                for(unsigned c=0;c<3;c++) out.color[c]=std::min(255,int(v.color[c])*(image<0?1:2));
                out.color[3]=255;
            }
            if(face.image>=0) {
                const auto &key=keys.at(face.image);
                if((key[0]&15)>=9 && (key[0]&16)) {
                    float u=0,v=0;
                    for(auto &corner:face.v){u+=corner.uv[0]/3;v+=corner.uv[1]/3;}
                    int votes=pageVote(source.texturePages,key,u,v);
                    for(auto &corner:face.v)votes+=pageVote(source.texturePages,key,
                        .8f*corner.uv[0]+.2f*u,.8f*corner.uv[1]+.2f*v);
                    bool alternate=votes>0;
                    if(votes==0) {
                        // Ambiguous atlas tiles at a section boundary follow
                        // the road closest to this face, not the cell origin.
                        Point mid{};
                        for(auto &corner:face.v)for(int d=0;d<3;d++)mid[d]+=corner.p[d]*unitsPerMetre/3;
                        double distance=std::numeric_limits<double>::infinity();
                        for(size_t n=0;n<source.stations.size();n++){
                            const auto &p=source.stations[n];
                            double dx=mid[0]-p.x,dy=mid[1]+p.y,dz=mid[2]+p.z;
                            double squared=dx*dx+dy*dy+dz*dz;
                            if(squared<distance){distance=squared;alternate=source.alternatePage[n];}
                        }
                    }
                    if(alternate)face.image+=65536;
                }
            }
            source.faces.push_back(face);
        }
    }
    if (terrain && source.layeredPavement) markTwoSidedPanels(source.faces, firstFace);
}
// Only the importer consults the original route. Sample the actual mesh to
// discover floor materials; then tag matching terrain faces near that ribbon.
static void classify(Source &s) {
    std::set<int> floor;
    unsigned probes=0,hits=0;
    std::vector<const Face*> witnesses;
    for(auto &p:s.stations) {
        double heading=p.angle*6.283185307179586/4096;
        for(double lane:{-.56,.0,.56}) {
            double lateral=lane*(lane<0?p.leftWidth:p.rightWidth);
            double x=(p.x-sin(heading)*lateral)/unitsPerMetre,z=-(p.z+cos(heading)*lateral)/unitsPerMetre;
            double height=-(p.y+p.crossSlope*lateral/128.)/unitsPerMetre, best=2.0;
            const Face *found=nullptr;
            for(const auto &face:s.faces) {
                if(!face.terrain || face.image<0) continue;
                auto &a=face.v[0].p,&b=face.v[1].p,&c=face.v[2].p;
                if(x<std::min({a[0],b[0],c[0]}) || x>std::max({a[0],b[0],c[0]}) ||
                   z<std::min({a[2],b[2],c[2]}) || z>std::max({a[2],b[2],c[2]})) continue;
                double det=(b[0]-a[0])*(c[2]-a[2])-(c[0]-a[0])*(b[2]-a[2]);
                if(std::abs(det)<.01) continue;
                double u=((x-a[0])*(c[2]-a[2])-(z-a[2])*(c[0]-a[0]))/det;
                double v=((z-a[2])*(b[0]-a[0])-(x-a[0])*(b[2]-a[2]))/det;
                if(u<-.0001||v<-.0001||u+v>1.0001) continue;
                double error=std::abs(height-(a[1]+u*(b[1]-a[1])+v*(c[1]-a[1])));
                if(error<best) {best=error;found=&face;}
            }
            probes++;
            if(found) {floor.insert(found->image);witnesses.push_back(found);hits++;}
        }
    }
    for(auto &face:s.faces) {
        if (!face.terrain || (!floor.count(face.image) && !s.layeredPavement))
            continue;
        if (s.layeredPavement) {
            const auto &a = face.v[0].p, &b = face.v[1].p, &c = face.v[2].p;
            float x = (b[1] - a[1]) * (c[2] - a[2]) - (b[2] - a[2]) * (c[1] - a[1]);
            float y = (b[2] - a[2]) * (c[0] - a[0]) - (b[0] - a[0]) * (c[2] - a[2]);
            float z = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
            if (std::abs(y) < std::hypot(x, z))
                continue;
        }
        Point mid{};
        for(auto &v:face.v) for(int k=0;k<3;k++) mid[k]+=v.p[k]*unitsPerMetre/3;
        for(size_t i=0;i<s.stations.size();i++) {
            auto &a=s.stations[i], &b=s.stations[(i+1)%s.stations.size()];
            double dx=b.x-a.x,dz=b.z-a.z,len=dx*dx+dz*dz;
            if(len==0) continue;
            double t=std::clamp(((mid[0]-a.x)*dx+(-mid[2]-a.z)*dz)/len,0.,1.);
            double width=std::max({a.leftWidth,a.rightWidth,b.leftWidth,b.rightWidth});
            double lateral=(-dz*(mid[0]-a.x)+dx*(-mid[2]-a.z))/std::sqrt(len);
            double bank=(a.crossSlope+t*(b.crossSlope-a.crossSlope))*lateral/128.;
            if(std::hypot(mid[0]-a.x-t*dx,-mid[2]-a.z-t*dz)<width+32 &&
               std::abs(mid[1]+a.y+t*(b.y-a.y)+bank)<64) {face.road=true;break;}
        }
    }
    std::cout<<"Road import probes: "<<hits<<"/"<<probes<<" hit the source mesh\n";
    const auto tagged=std::count_if(witnesses.begin(),witnesses.end(),[](auto f){return f->road;});
    std::cout<<"Tagged contact faces at probes: "<<tagged<<"/"<<probes<<"\n";
    require(tagged>probes*.95,"Incomplete road classification");
    require(hits>probes*.95,"Route and geometry do not match");
}

#include "road_seams.inc"

struct JsonList {
    std::vector<std::string> entries;
    size_t add(std::string value) {entries.push_back(std::move(value));return entries.size()-1;}
    std::string str() const {
        std::string out="[";
        for(const auto &v:entries) {if(out.size()>1)out+=",";out+=v;}
        return out+"]";
    }
};
static std::string xyz(Point p) {
    std::ostringstream out; out<<std::setprecision(9)<<"["<<p[0]<<","<<p[1]<<","<<p[2]<<"]";return out.str();
}
static void word(Bytes &out,size_t n) {
    for(int i=0;i<4;i++) out.push_back(static_cast<unsigned char>(n>>(8*i)));
}
static void pad(Bytes &bytes,unsigned char filler=0) {while(bytes.size()%4) bytes.push_back(filler);}
static Bytes pack(const Source &s,const fs::path &textures,int bank) {
    using std::to_string;
    Bytes bin;
    JsonList views,accessors,mats,images,tex,prims;
    auto view=[&](const void *data,size_t size,int stride=0) {
        pad(bin);
        auto id=views.add("{\"buffer\":0,\"byteOffset\":"+to_string(bin.size())+",\"byteLength\":"+to_string(size)+
            (stride?",\"byteStride\":"+to_string(stride):"")+"}");
        auto p=static_cast<const unsigned char*>(data);bin.insert(bin.end(),p,p+size);return id;
    };
    using Corners = std::array<Point, 3>;
    auto corners = [](const Face &f) { return Corners{f.v[0].p, f.v[1].p, f.v[2].p}; };
    std::map<Corners, unsigned> sides;
    if (s.layeredPavement)
        for (const Face &f : s.faces) {
            if (!f.terrain || f.road)
                continue;
            Corners c = corners(f);
            std::rotate(c.begin(), std::min_element(c.begin(), c.end()), c.end());
            bool reversed = c[2] < c[1];
            if (reversed)
                std::swap(c[1], c[2]);
            if (c[0] != c[1] && c[1] != c[2])
                sides[c] |= reversed ? 2 : 1;
        }
    std::map<std::tuple<bool, int, int, bool>, std::vector<Vertex>> groups;
    size_t road = 0;
    for (auto &face : s.faces) {
        Corners c = corners(face);
        std::sort(c.begin(), c.end());
        bool paired = face.singleSided || (s.layeredPavement && sides.count(c) && sides.at(c) == 3);
        int bias = face.terrain ? std::clamp((face.depthBias - 15) * 3, -128, 127) : 0;
        auto &group = groups[{face.road, face.image, s.layeredPavement ? bias : 0, paired}];
        group.insert(group.end(), face.v, face.v + 3);
        road += face.road;
    }
    std::map<int, size_t> textureIndex;
    for (auto &[key, vertices] : groups) {
        auto [drive, img, priority, paired] = key;
        std::string layer = s.layeredPavement ? ",\"rrDepthBias\":" + to_string(priority) : "";
        std::string pbr = "\"metallicFactor\":0,\"roughnessFactor\":1";
        if (img >= 0) {
            if (!textureIndex.count(img)) {
                auto folder=img>=65536?textures/"page1":textures;
                auto png=load(folder/("texture-"+to_string(img%65536)+".png"));
                require(png.size()>24 && memcmp(png.data(),"\x89PNG\r\n\x1a\n",8)==0,"Invalid texture");
                auto image=images.add("{\"bufferView\":"+to_string(view(png.data(),png.size()))+",\"mimeType\":\"image/png\"}");
                textureIndex[img]=tex.add("{\"source\":"+to_string(image)+"}");
            }
            pbr+=",\"baseColorTexture\":{\"index\":"+to_string(textureIndex[img])+"}";
        }
        auto mat=mats.add("{\"name\":\""+std::string(drive?"Pavement ":"Scenery ")+to_string(img)+
            "\",\"extras\":{\"rrSurface\":\""+(drive?"road":"scenery")+"\""+layer+"},\"pbrMetallicRoughness\":{"+pbr+"},\"alphaMode\":\"MASK\",\"doubleSided\":"+std::string(paired?"false":"true")+"}");
        Point low=vertices[0].p,high=low;
        for(auto &v:vertices)for(int k=0;k<3;k++){low[k]=std::min(low[k],v.p[k]);high[k]=std::max(high[k],v.p[k]);}
        std::map<std::array<unsigned char,sizeof(Vertex)>,uint32_t> byVertex;
        std::vector<Vertex> unique;
        std::vector<uint32_t> indices;
        for(const auto &vertex:vertices) {
            std::array<unsigned char,sizeof(Vertex)> bytes;
            std::memcpy(bytes.data(),&vertex,sizeof(vertex));
            auto [it,inserted]=byVertex.emplace(bytes,static_cast<uint32_t>(unique.size()));
            if(inserted)unique.push_back(vertex);
            indices.push_back(it->second);
        }
        size_t buffer=view(unique.data(),unique.size()*sizeof(Vertex),sizeof(Vertex));
        auto attr=[&](int offset,int component,const char *type,std::string extra) {
            return accessors.add("{\"bufferView\":"+to_string(buffer)+",\"byteOffset\":"+to_string(offset)+
                ",\"componentType\":"+to_string(component)+",\"type\":\""+type+"\",\"count\":"+to_string(unique.size())+extra+"}");
        };
        auto pos=attr(0,5126,"VEC3",",\"min\":"+xyz(low)+",\"max\":"+xyz(high));
        auto uv=attr(12,5126,"VEC2",""),color=attr(20,5121,"VEC4",",\"normalized\":true");
        auto index=accessors.add("{\"bufferView\":"+to_string(view(indices.data(),indices.size()*4))+
            ",\"componentType\":5125,\"type\":\"SCALAR\",\"count\":"+to_string(indices.size())+"}");
        prims.add("{\"indices\":"+to_string(index)+",\"attributes\":{\"POSITION\":"+to_string(pos)+",\"TEXCOORD_0\":"+to_string(uv)+",\"COLOR_0\":"+to_string(color)+"},\"material\":"+to_string(mat)+"}");
    }
    JsonList stops;
    for(auto &p:s.stations) stops.add(xyz({p.x/unitsPerMetre,-p.y/unitsPerMetre,-p.z/unitsPerMetre}));
    const unsigned route=((bank-88)/2)%4;
    const char *names[]={"Mythical Coast","Over Pass City","Lakeside Gate","The Extreme Oval"};
    const char *ids[]={"mythical-coast","over-pass-city","lakeside-gate","extreme-oval"};
    std::string id=std::string(ids[route])+".class"+to_string(1+(bank-88)/8);
    if(bank==136){names[route]="Helter Skelter";id="r4.helter-skelter";}
    std::string json="{\"asset\":{\"version\":\"2.0\"},\"scene\":0,\"scenes\":[{\"name\":\"" +std::string(names[route])+"\",\"nodes\":[0],\"extras\":{\"rrTrack\":{\"version\":1,\"id\":\"" +id+"\",\"inspectionPath\":"+stops.str()+"}}}],\"nodes\":[{\"mesh\":0}],\"meshes\":[{\"primitives\":"+prims.str()+"}],\"materials\":"+mats.str()+",\"images\":"+images.str()+",\"textures\":"+tex.str()+",\"accessors\":"+accessors.str()+",\"bufferViews\":"+views.str()+",\"buffers\":[{\"byteLength\":"+to_string(bin.size())+"}]}";
    Bytes js(json.begin(),json.end());pad(js,' ');pad(bin);
    Bytes file;word(file,0x46546c67);word(file,2);word(file,28+js.size()+bin.size());
    word(file,js.size());word(file,0x4e4f534a);file.insert(file.end(),js.begin(),js.end());
    word(file,bin.size());word(file,0x004e4942);file.insert(file.end(),bin.begin(),bin.end());
    std::cout<<s.faces.size()<<" triangles, "<<road<<" tagged road, "<<tex.entries.size()<<" textures\n";
    return file;
}
#include "compile_world.inc"
#include "audit_road.inc"

int main(int argc,char **argv) try {
    const uint32_t endian=1;
    require(*reinterpret_cast<const unsigned char*>(&endian)==1,"A little-endian host is required");
    if(argc==4 && std::string(argv[1])=="--audit-road")return auditRoad(argv[2],argv[3]);
    if(argc==6 && std::string(argv[1])=="--pack-r4"){compilePack(argv[2],argv[3],argv[4],argv[5],true);return 0;}
    if(argc==6 && std::string(argv[1])=="--pack"){compilePack(argv[2],argv[3],argv[4],argv[5]);return 0;}
    if(argc==5 && std::string(argv[1])=="--objects"){
        auto bytes=load(fs::path(argv[2])/"materials.json");
        std::unique_ptr<yyjson_doc,decltype(&yyjson_doc_free)> doc(yyjson_read(reinterpret_cast<char*>(bytes.data()),bytes.size(),0),yyjson_doc_free);
        require(bool(doc),"Invalid course manifest");
        Source source;auto images=registerImages(source,yyjson_obj_get(yyjson_doc_get_root(doc.get()),"course"));
        fs::path dst=argv[3];fs::create_directories(dst/"png");
        std::ofstream out(dst/("objects-"+std::string(argv[4])+".txt"));
        for(auto [slot,image]:images)for(int page:{0,1}) {
            auto png=load(fs::path(argv[2])/(page?"page1":"")/("texture-"+std::to_string(image)+".png"));
            auto file=storePayload(dst,"png",".png",png.data(),png.size());
            out<<slot<<" "<<page<<" "<<file<<"\n";
        }
        out.close();require(bool(out),"Cannot write object bindings");return 0;
    }
    if(argc==5 && std::string(argv[1])=="--texture-request") {
        auto file=load(argv[2]);
        std::unique_ptr<yyjson_doc,decltype(&yyjson_doc_free)> doc(yyjson_read(reinterpret_cast<char*>(file.data()),file.size(),0),yyjson_doc_free);
        require(bool(doc),"Invalid scene manifest");
        Source source;
        for(auto name:{"course","terrain"}) registerImages(source,yyjson_obj_get(yyjson_doc_get_root(doc.get()),name));
        std::vector<std::array<int,6>> ordered(source.images.size());
        for(auto &[key,id]:source.images)ordered[id]=key;
        require(std::string(argv[3])=="0" || std::string(argv[3])=="1","Invalid texture page");
        int upload=std::string(argv[3])=="1"?-6:-3;
        const int bank=std::stoi(argv[4]); require(bank>=88&&bank<=136&&bank%2==0,"Invalid bank");
        std::cout<<"{\"uploads\":[[\"asset_005.bin\",-4,0,0,1,1],[\"asset_"<<std::setw(3)<<std::setfill('0')<<bank-1<<".bin\","<<upload<<",0,0,1,1]";
        std::cout<<"],\"textures\":[";
        for(size_t i=0;i<ordered.size();i++){if(i)std::cout<<",";std::cout<<"[";for(int j=0;j<6;j++){if(j)std::cout<<",";std::cout<<ordered[i][j];}std::cout<<"]";}
        std::cout<<"]}\n";
        return 0;
    }
    if(argc!=7){std::cerr<<"usage: rage-coast-import bank.bin export-directory terrain.rmesh output.glb textures.bin bank-id\n";return 2;}
    fs::path dir=argv[2];
    auto raw=load(argv[1]); TrackBlock blocks[TRACK_PACK_BLOCK_COUNT];Road road;
    require(TrackPackOpen(raw.data(),raw.size(),blocks)&&RoadOpen(blocks[4].data,blocks[4].size,&road),"Invalid track pack");
    Source source;
    source.layeredPavement=std::stoi(argv[6])==136;
    source.texturePages=readTexturePages(load(argv[5]));
    for(unsigned i=0;i<road.count;i++){RoadPoint p;require(RoadRead(&road,i,&p),"Invalid station");source.stations.push_back(p);}
    require(blocks[0].size>=8,"Missing section limits");
    auto u32=[](const unsigned char *p){return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);};
    uint32_t progress=0;
    for(auto &p:source.stations) {
        const auto section=progress>>8;
        source.alternatePage.push_back(section>=u32(blocks[0].data) && section<u32(blocks[0].data+4));
        progress+=p.length;
    }
    auto manifest=load(dir/"materials.json");
    std::unique_ptr<yyjson_doc,decltype(&yyjson_doc_free)> doc(yyjson_read(reinterpret_cast<char*>(manifest.data()),manifest.size(),0),yyjson_doc_free);
    require(bool(doc),"Invalid scene manifest");
    auto root=yyjson_doc_get_root(doc.get());
    readBank(source,yyjson_obj_get(root,"course"),dir/"course.rmesh",false);
    readBank(source,yyjson_obj_get(root,"terrain"),argv[3],true);
    classify(source);
    closeRoadSeams(source);
    const int bank=std::stoi(argv[6]);
    require(bank>=88&&bank<=136&&bank%2==0,"Invalid bank");
    auto file=pack(source,dir,bank);
    cgltf_options options{};cgltf_data *parsed=nullptr;
    require(cgltf_parse(&options,file.data(),file.size(),&parsed)==cgltf_result_success,"Bad GLB");
    std::unique_ptr<cgltf_data,decltype(&cgltf_free)> guard(parsed,cgltf_free);
    require(cgltf_load_buffers(&options,parsed,nullptr)==cgltf_result_success && cgltf_validate(parsed)==cgltf_result_success,"Invalid GLB layout");
    auto out=std::fopen(argv[4],"wbx");require(out,"Output exists or cannot be created");
    bool ok=std::fwrite(file.data(),1,file.size(),out)==file.size();
    if(std::fclose(out)||!ok){std::remove(argv[4]);throw std::runtime_error("Write failed");}
    return 0;
} catch(const std::exception &e){std::cerr<<e.what()<<"\n";return 1;}
