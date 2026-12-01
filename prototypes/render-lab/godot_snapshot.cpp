// Export the game's camera and environment to a local Godot track scene.
extern "C" {
#include "render/render_world_snapshot.h"
#include "render/render_projection.h"
}
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <vector>

struct Key { double time; std::array<double,12> transform; };

static bool readCamera(const char* path,std::vector<Key>& keys) {
    std::ifstream input(path);
    if(!input) return false;
    Key key;
    while(input>>key.time) {
        if(!std::isfinite(key.time) || (!keys.empty() && key.time<=keys.back().time)) return false;
        for(double& value:key.transform) if(!(input>>value) || !std::isfinite(value)) return false;
        keys.push_back(key);
    }
    return input.eof() && keys.size()>=2;
}

static void animation(std::ostream& out,const std::vector<Key>& keys) {
    out<<"[sub_resource type=\"Animation\" id=\"Drive\"]\nresource_name = \"Drive\"\nlength = "
       <<keys.back().time<<"\ntracks/0/type = \"value\"\ntracks/0/path = NodePath(\"Camera:transform\")\n"
       <<"tracks/0/interp = 1\ntracks/0/keys = {\"times\": PackedFloat32Array(";
    for(size_t i=0;i<keys.size();++i) out<<(i?",":"")<<keys[i].time;
    out<<"), \"transitions\": PackedFloat32Array(";
    for(size_t i=0;i<keys.size();++i) out<<(i?",1":"1");
    out<<"), \"update\": 0, \"values\": [";
    for(size_t i=0;i<keys.size();++i) {
        out<<(i?",Transform3D(":"Transform3D(");
        for(size_t j=0;j<12;++j) out<<(j?",":"")<<keys[i].transform[j];
        out<<")";
    }
    out<<"]}\n[sub_resource type=\"AnimationLibrary\" id=\"Library\"]\n_data = { &\"Drive\": SubResource(\"Drive\") }\n";
}

int main(int argc,char** argv) {
    std::vector<Key> keys;
    if(argc!=3 && argc!=4) return 1;
    if(argc==4 && !readCamera(argv[3],keys)) return 1;
    RenderWorldSnapshot s{};
    if(!RenderWorldSnapshotRead(argv[1],&s) || !s.world.hasCamera) return 1;
    const auto& c=s.world.camera;
    Vec3 p=c.transform.position;
    Vec3 x{p.x+1,p.y,p.z},y{p.x,p.y+1,p.z},z{p.x,p.y,p.z+1},a,b,d;
    RenderWorldToView(&c,&x,&a); RenderWorldToView(&c,&y,&b); RenderWorldToView(&c,&z,&d);
    std::ofstream out(argv[2]);
    auto color=[&](const char* name,Vec3 v) {
        out<<name<<" = Color("<<v.x<<","<<v.y<<","<<v.z<<",1)\n";
    };
    out << std::setprecision(10)
        << "[gd_scene format=3]\n\n"
        << "[ext_resource type=\"PackedScene\" path=\"res://coast.glb\" id=\"1\"]\n"
        << "[sub_resource type=\"ProceduralSkyMaterial\" id=\"SkyMaterial\"]\n";
    color("sky_top_color",c.skyTopColor);
    color("sky_horizon_color",c.skyHorizonColor);
    color("ground_horizon_color",c.skyHorizonColor);
    color("ground_bottom_color",c.skyBottomColor);
    out<<"[sub_resource type=\"Sky\" id=\"Sky\"]\nsky_material = SubResource(\"SkyMaterial\")\n"
       <<"[sub_resource type=\"Environment\" id=\"Env\"]\nbackground_mode = 2\nsky = SubResource(\"Sky\")\n"
       <<"ambient_light_source = 3\n";
    if(c.fogFar>c.fogNear && c.fogNear>0) {
        out<<"fog_enabled = true\nfog_sky_affect = 0.0\nfog_mode = 1\nfog_depth_begin = "<<c.fogNear/32
           <<"\nfog_depth_end = "<<c.fogFar/32<<"\n";
        color("fog_light_color",c.fogColor);
    }
    if(!keys.empty()) animation(out,keys);
    auto dir=s.world.light.direction;
    double len=std::hypot(dir.x,dir.y,dir.z);
    out << "[node name=\"Race\" type=\"Node3D\"]\n"
        << "[node name=\"Coast\" parent=\".\" instance=ExtResource(\"1\")]\n"
        << "[node name=\"Environment\" type=\"WorldEnvironment\" parent=\".\"]\nenvironment = SubResource(\"Env\")\n"
        << "[node name=\"Sun\" type=\"DirectionalLight3D\" parent=\".\"]\n";
    if(len>0) out<<"rotation = Vector3("<<-std::asin(std::clamp(dir.y/len,-1.,1.))<<","<<std::atan2(dir.x,dir.z)<<",0)\n";
    color("light_color",s.world.light.diffuseColor);
    out << "shadow_enabled = true\n"
        << "[node name=\"Camera\" type=\"Camera3D\" parent=\".\"]\ncurrent = true\n"
        << "transform = Transform3D("<<a.x<<","<<b.x<<","<<d.x<<","<<a.y<<","<<b.y<<","<<d.y<<","
        <<a.z<<","<<b.z<<","<<d.z<<","<<p.x/32<<","<<p.y/32<<","<<p.z/32<<")\n"
        << "fov = "<<c.verticalFovDegrees<<"\nnear = "<<c.nearPlane/32<<"\nfar = "<<c.farPlane/32<<"\n";
    if(!keys.empty()) out<<"[node name=\"Replay\" type=\"AnimationPlayer\" parent=\".\"]\n"
        <<"libraries = { &\"\": SubResource(\"Library\") }\nautoplay = \"Drive\"\n";
    RenderWorldSnapshotRelease(&s);
    return out?0:1;
}
