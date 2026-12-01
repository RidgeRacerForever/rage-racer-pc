// Offscreen renderer fed by the game after physics and asset publication.
#include <backend/PixelBufferDescriptor.h>
#include <utils/Panic.h>
#include <filament/Camera.h>
#include <filament/Engine.h>
#include <filament/IndexBuffer.h>
#include <filament/IndirectLight.h>
#include <filament/LightManager.h>
#include <filament/Material.h>
#include <filament/MaterialInstance.h>
#include <filament/RenderableManager.h>
#include <filament/Renderer.h>
#include <filament/RenderTarget.h>
#include <filament/Scene.h>
#include <filament/Skybox.h>
#include <filament/SwapChain.h>
#include <filament/Texture.h>
#include <filament/TextureSampler.h>
#include <filament/TransformManager.h>
#include <filament/VertexBuffer.h>
#include <filament/View.h>
#include <filament/Viewport.h>
#include <utils/EntityManager.h>
extern "C" {
#include "modern/modern_assets.h"
#include "modern/modern_material_uniform.h"
#include "runtime_config.h"
#include "port_config.h"
#include "modern/cloud_noise.h"
#include "render/render_instance_transform.h"
#include "render/render_projection.h"
#include "render/authored_car_surface.h"
}
#include <CommonCrypto/CommonDigest.h>
#include "cloud_field.h"
#include <backend/CallbackHandler.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstring>
#include <fstream>
#include <future>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <tuple>
#include <vector>

void RenderLabTraceHandoff(void* cmd,uint64_t frame,std::shared_ptr<std::atomic<uint64_t>> signalTime);

namespace {
using namespace filament;
using namespace filament::math;
using Entity = utils::Entity;
using Clock = std::chrono::steady_clock;

constexpr uint8_t raceMaterial[] = {
#include "race_material.inc"
};
constexpr uint8_t transparentMaterial[] = {
#include "transparent_material.inc"
};
constexpr uint8_t haloPackage[] = {
#include "lamp_halo.inc"
};

float3 vector(Vec3 p) { return {p.x,p.y,p.z}; }

#include "environment.inc"

void setCamera(Camera* camera, const RenderCamera& cam, double aspect) {
    const Vec3 p=cam.transform.position;
    Vec3 x{p.x+1,p.y,p.z}, y{p.x,p.y+1,p.z}, z{p.x,p.y,p.z+1}, a,b,c;
    RenderWorldToView(&cam,&x,&a);
    RenderWorldToView(&cam,&y,&b);
    RenderWorldToView(&cam,&z,&c);
    double3 eye=double3(vector(p))/32.;
    camera->lookAt(eye,eye-double3{a.z,b.z,c.z},double3{a.y,b.y,c.y});
    camera->setProjection(cam.verticalFovDegrees,aspect,cam.nearPlane/32.,cam.farPlane/32.);
}

mat4f placement(const RenderTransform& t) {
    auto basis=RenderPrepareInstanceTransform(&t);
    auto column=[&](Vec3 v){return float4(vector(RenderRotateInstanceVector(&basis,v))/32.f,0);};
    return {column({t.scale.x,0,0}),column({0,t.scale.y,0}),column({0,0,t.scale.z}),
            float4(vector(t.position)/32.f,1)};
}

struct Vertex { float3 position; quatf tangent; float2 uv; uint8_t color[4]; float road[4]; };
extern "C" intptr_t RenderLabRetainMetalTexture(void* handle);
extern "C" void* RenderLabCreateEvent(void* cmd);
extern "C" void RenderLabReleaseEvent(void* event);
extern "C" bool RenderLabWaitForHud(void* platform,void* cmd,void* event,uint64_t value);
extern "C" bool RenderLabWaitForReaders(void);
extern "C" void* RenderLabCreateCompletionEvent(void* cmd);
extern "C" bool RenderLabAwaitCompletion(void* cmd,void* event,uint64_t value);
extern "C" void RenderLabSignalCompletion(void* event,uint64_t value,std::atomic<uint64_t>* signalTime);
class CompletionHandler final : public backend::CallbackHandler {
    void post(void* data,Callback callback) override { callback(data); }
};
static CompletionHandler completionHandler;
struct SharedTarget {
    Texture* color=nullptr;
    RenderTarget* target=nullptr;
    void attach(Engine& engine,View* view,void* handle,int width,int height) {
        if(!handle) throw std::runtime_error("missing shared race texture");
        color=Texture::Builder().width(width).height(height).levels(1)
            .format(Texture::InternalFormat::RGBA8)
            .usage(Texture::Usage::COLOR_ATTACHMENT|Texture::Usage::SAMPLEABLE|Texture::Usage::BLIT_SRC)
            .import(RenderLabRetainMetalTexture(handle)).build(engine);
        if(!color) throw std::runtime_error("cannot import race color texture");
        target=RenderTarget::Builder().texture(RenderTarget::AttachmentPoint::COLOR,color).build(engine);
        if(!target) throw std::runtime_error("cannot create race render target");
        view->setRenderTarget(target);
    }
    void destroy(Engine& engine) {
        if(target) engine.destroy(target);
        if(color) engine.destroy(color);
        target=nullptr;
        color=nullptr;
    }
};
struct Part {
 unsigned material,first,count; };
struct Mesh {
    VertexBuffer* vb=nullptr;
    IndexBuffer* ib=nullptr;
    Box bounds{};
    std::vector<Part> parts;
};
using MeshKey=std::tuple<const RageRuntimeMesh*,unsigned>;
using MaterialKey=std::tuple<unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned>;
using EntityKey=std::tuple<unsigned,unsigned,unsigned,unsigned,unsigned,MaterialKey>;
struct CarLens { unsigned id; MaterialInstance* material; };
struct Item {
    Entity entity;
    unsigned lastSeen;
    RenderTransform pose;
    CarLights lights;
    std::vector<CarLens> lenses;
    std::vector<MaterialInstance*> vehicleSurfaces;
    Vec3 zoneLight{};
};

bool hasLenses(const ModernMaterialUniform& u) {
    return u.lamps[0].bounds[2]>u.lamps[0].bounds[0];
}

void setLenses(MaterialInstance* material,const ModernMaterialUniform& u) {
    float4 bounds[8],colors[8];
    int count=0;
    for(const auto& lens:u.lamps) {
        if(lens.bounds[2]<=lens.bounds[0] || lens.bounds[3]<=lens.bounds[1]) continue;
        const auto& b=lens.bounds;
        const auto& e=lens.emission;
        bounds[count]={b[0],b[1],b[2],b[3]};
        colors[count++]={e[0],e[1],e[2],e[3]};
    }
    material->setParameter("lampCount",count);
    if(count) {
        material->setParameter("lampBounds",bounds,count);
        material->setParameter("lampColor",colors,count);
    }
}
template<class T> backend::BufferDescriptor upload(std::vector<T>&& values) {
    auto* data=new std::vector<T>(std::move(values));
    return {data->data(),data->size()*sizeof(T),[](void*,size_t,void* user){
        delete static_cast<std::vector<T>*>(user);
    },data};
}

class Live {
    int width,height,mirrorW,mirrorH;
    std::unique_ptr<void,decltype(&RenderLabReleaseEvent)> timeline{nullptr,RenderLabReleaseEvent};
    uint64_t timelineValue=0;
    std::shared_ptr<void> worldComplete;
    uint64_t worldCompleteValue=0;
    unsigned completionAllocations=0;
    static Engine* createEngine() {
        auto* created=Engine::create(Engine::Backend::METAL);
        if(!created) throw std::runtime_error("cannot create Filament Metal engine");
        return created;
    }
    Engine* engine=createEngine();
    utils::EntityManager& em=utils::EntityManager::get();
    Scene* scene=engine->createScene();
    View* view=engine->createView();
    View* mirror=engine->createView();
    Renderer* renderer=engine->createRenderer();
    SwapChain* target=nullptr;
    SwapChain* rearTarget=nullptr;
    Entity cameraEntity=em.create(), rearEntity=em.create(), sun=em.create();
    Camera* camera=engine->createCamera(cameraEntity);
    Camera* rear=engine->createCamera(rearEntity);
    Material* material=nullptr;
    Material* transparent=nullptr;
    Texture* cube=nullptr;
    std::array<Vec3,4> environmentPalette{};
    Vec3 ambientPalette{};
    unsigned stableSkyFrames=0,skyEdge=0;
    Skybox* sky=nullptr;
    IndirectLight* ambient=nullptr;
    SharedTarget sharedMain,sharedMirror;
    std::map<MeshKey,Mesh> meshes;
    std::map<MaterialKey,MaterialInstance*> materials;
    using Digest = std::array<unsigned char, CC_SHA256_DIGEST_LENGTH>;
    std::map<std::tuple<uint32_t,uint32_t,Digest>,Texture*> textures;
    struct TrackTexture { Texture* texture; RageRenderMaterial definition; bool blend; };
    std::map<std::pair<unsigned,std::string>,TrackTexture> trackTextures;
    std::map<unsigned,Texture*> pavementAtlases;
    struct SurfaceTextures {
        Texture* albedo;
        Texture* pavement;
    };
    std::map<MaterialInstance*,SurfaceTextures> surfaceTextures;
    TextureSampler sampler;
    int textureFilter=-1, shadowQuality=-1, occlusion=-1;
    bool atmosphere=true;

    void bindTextures(MaterialInstance* material, const SurfaceTextures& textures) {
        material->setParameter("albedo",textures.albedo,sampler);
        material->setParameter("pavement",textures.pavement,sampler);
    }
    size_t duplicateTexelBytes=0;
    std::vector<Entity> spots;
    unsigned visibleSpots=0;
    unsigned peakTunnelLights=0;
    Material* haloMaterial=nullptr;
    VertexBuffer* haloVertices=nullptr;
    IndexBuffer* haloIndices=nullptr;
    struct Halo { Entity entity; MaterialInstance* material; };
    std::vector<Halo> halos;
    unsigned visibleHalos=0;
    std::map<EntityKey,Item> items;
    unsigned tick=0;
    unsigned missedMeshes=0, missedTextures=0, mirrorFrames=0;
    bool rearReady=false;
    uint64_t generation=ModernAssetsGeneration();
    // Fixed-size timing histogram for long race sessions, with 50 µs buckets.
    std::array<unsigned,2001> elapsed{};
    unsigned timedFrames=0;
    Clock::duration loadTime{},hashTime{};
    const bool traceStalls=RuntimeConfigEnabled("diagnostics.performance");
    const bool tunnelLightsEnabled=RuntimeConfigInt("lighting.tunnel_lights",1,0,1)!=0;
    const char* output=getenv("RR_LAB_CAPTURE");
    std::ofstream cameraTrace;
    Clock::time_point traceStart{},lastTrace{};
    int captureTick=getenv("RR_LAB_TICK") ? atoi(getenv("RR_LAB_TICK")) : 120;

    Mesh& prepare(const RageRuntimeMesh* source,unsigned part) {
        auto [it,fresh]=meshes.try_emplace({source,part});
        auto& mesh=it->second;
        if (!fresh) return mesh;
        uint32_t first,count;
        if (!RuntimeMeshRange(source,part,&first,&count) || !count) return mesh;
        std::map<unsigned,std::vector<uint32_t>> groups;
        std::map<uint32_t,uint32_t> remap;
        std::vector<Vertex> vertices;
        float3 lo(INFINITY),hi(-INFINITY);
        for (unsigned k=0;k+2<count;k+=3) {
            unsigned materialId=UINT32_MAX;
            uint32_t triangle[3];
            for (unsigned c=0;c<3;++c) {
                uint32_t id;
                RageRuntimeVertex v;
                if (!RuntimeMeshIndex(source,first+k+c,&id) || !RuntimeMeshVertex(source,id,&v))
                    throw std::runtime_error("invalid mesh range");
                materialId=v.material==UINT32_MAX ? UINT32_MAX : v.material & 65535u;
                auto [pos,added]=remap.emplace(id,vertices.size());
                triangle[c]=pos->second;
                if (!added) continue;
                float3 point{v.position[0],v.position[1],v.position[2]};
                float3 n{v.normal[0],v.normal[1],v.normal[2]};
                n=length(n)>0.00001f ? normalize(n) : float3{0,1,0};
                float3 axis=std::abs(n.y)<0.95f ? float3{0,1,0}:float3{1,0,0};
                float3 t=normalize(cross(axis,n));
                Vertex vertex{point,mat3f::packTangentFrame({t,cross(n,t),n}),{v.uv[0],v.uv[1]},{}};
                RuntimeMeshRoadPaint(source,id,vertex.road);
                memcpy(vertex.color,v.color,4);
                vertices.push_back(vertex);
                lo=min(lo,point); hi=max(hi,point);
            }
            auto& group=groups[materialId];
            group.insert(group.end(),triangle,triangle+3);
        }
        if (vertices.empty()) return mesh;
        std::vector<uint32_t> indices;
        for (const auto& [id,group]:groups) {
            mesh.parts.push_back({id,unsigned(indices.size()),unsigned(group.size())});
            indices.insert(indices.end(),group.begin(),group.end());
        }
        mesh.bounds={(hi+lo)*0.5f,(hi-lo)*0.5f+float3(0.01f)};
        using A=VertexBuffer::AttributeType;
        mesh.vb=VertexBuffer::Builder().vertexCount(vertices.size()).bufferCount(1)
            .attribute(VertexAttribute::POSITION,0,A::FLOAT3,offsetof(Vertex,position),sizeof(Vertex))
            .attribute(VertexAttribute::TANGENTS,0,A::FLOAT4,offsetof(Vertex,tangent),sizeof(Vertex))
            .attribute(VertexAttribute::UV0,0,A::FLOAT2,offsetof(Vertex,uv),sizeof(Vertex))
            .attribute(VertexAttribute::CUSTOM0,0,A::FLOAT4,offsetof(Vertex,road),sizeof(Vertex))
            .attribute(VertexAttribute::COLOR,0,A::UBYTE4,offsetof(Vertex,color),sizeof(Vertex))
            .normalized(VertexAttribute::COLOR).build(*engine);
        mesh.ib=IndexBuffer::Builder().indexCount(indices.size()).bufferType(IndexBuffer::IndexType::UINT).build(*engine);
        mesh.vb->setBufferAt(*engine,0,upload(std::move(vertices)));
        mesh.ib->setBuffer(*engine,upload(std::move(indices)));
        return mesh;
    }

    MaterialKey materialKey(const RenderMeshInstance& i,unsigned id) {
        return {i.assetSet,i.assetKey,i.materialVariant,i.hasCarPaint,i.carPaintColor1,i.carPaintColor2,id};
    }

    Texture* uploadAlbedo(ModernAssetImage& image,bool loaded,bool hashPixels) {
        static uint8_t white[]={255,255,255,255};
        void* pixels=loaded ? image.pixels : white;
        const size_t bytes=loaded ? image.size : sizeof(white);
        const unsigned w=loaded ? image.width : 1, h=loaded ? image.height : 1;
        Texture** slot=nullptr;
        if(hashPixels) {
            auto hashStart=traceStalls && tick==1 ? Clock::now() : Clock::time_point{};
            Digest digest{};
            CC_SHA256_CTX hash;
            CC_SHA256_Init(&hash);
            for (size_t offset = 0; offset < bytes;) {
                const auto length = static_cast<CC_LONG>(std::min<size_t>(bytes - offset, UINT32_MAX));
                CC_SHA256_Update(&hash, static_cast<const uint8_t*>(pixels) + offset, length);
                offset += length;
            }
            CC_SHA256_Final(digest.data(), &hash);
            if(traceStalls && tick==1) hashTime+=Clock::now()-hashStart;
            auto [entry,fresh]=textures.try_emplace({w,h,digest},nullptr);
            if (!fresh) {
                duplicateTexelBytes+=bytes;
                ModernAssetsFreeMaterialImage(&image);
                return entry->second;
            }
            slot=&entry->second;
        }
        auto* texture=Texture::Builder().width(w).height(h)
            .usage(Texture::Usage::DEFAULT | Texture::Usage::GEN_MIPMAPPABLE)
            .levels(0xff).format(Texture::InternalFormat::SRGB8_A8).build(*engine);
        auto release=[](void* buffer,size_t size,void*) {
            ModernAssetImage owned{buffer,size,0,0};
            ModernAssetsFreeMaterialImage(&owned);
        };
        texture->setImage(*engine,0,Texture::PixelBufferDescriptor(pixels,bytes,
            Texture::Format::RGBA,Texture::Type::UBYTE,loaded ? +release : nullptr));
        if(loaded) image={};
        else ModernAssetsFreeMaterialImage(&image);
        texture->generateMipmaps(*engine);
        if(slot) *slot=texture;
        return texture;
    }

    Texture* loadAlbedo(const RenderMeshInstance& i,unsigned id,uint8_t variant,RageRenderMaterial& def,bool& loaded,bool& blend) {
        ModernAssetImage image{};
        RageRenderMaterialStorage storage{};
        bool textured=id!=UINT32_MAX && id!=65535;
        const char* path=textured ? ModernAssetsWorldTexturePath(&i,id,variant) : nullptr;
        unsigned bank=i.assetKey & ~RAGE_WORLD_MODEL_KEY;
        if(path) {
            auto cached=trackTextures.find({bank,path});
            if(cached!=trackTextures.end()) {
                def=cached->second.definition;
                loaded=true;
                blend=cached->second.blend;
                return cached->second.texture;
            }
        }
        auto loadStart=traceStalls && tick==1 ? Clock::now() : Clock::time_point{};
        loaded=textured && ModernAssetsLoadMaterial(&i,id,variant,&def,&image,&storage)
                    && ModernAssetImageValidRGBA(&image);
        // Filament has its own texture bindings. Only numeric properties may
        // outlive the path storage used by ModernAssetsLoadMaterial.
        def.baseColorTexture={};
        def.paintMask={};
        if(traceStalls && tick==1) loadTime+=Clock::now()-loadStart;
        if (textured && !loaded) ++missedTextures;
        blend=loaded && RenderMaterialNeedsBlending(def.alphaMode,
            static_cast<const uint8_t*>(image.pixels),image.size);
        auto* texture=uploadAlbedo(image,loaded,!path || !loaded);
        if(path && loaded) trackTextures.emplace(std::make_pair(bank,path),TrackTexture{texture,def,blend});
        return texture;
    }

    MaterialInstance* resolve(const RenderMeshInstance& i,unsigned id) {
        auto [it,fresh]=materials.try_emplace(materialKey(i,id),nullptr);
        if (!fresh) return it->second;
        RageRenderMaterial def{};
        bool loaded,blend;
        auto* texture=loadAlbedo(i,id,i.materialVariant,def,loaded,blend);
        auto* shader=blend ? transparent : material;
        auto* result=shader->createInstance();
        result->setParameter("emission",float3{def.emissiveFactor[0],def.emissiveFactor[1],def.emissiveFactor[2]});
        RageNativeDrawSpan span{};
        span.assetKey=i.assetKey;
        span.assetSet=i.assetSet;
        span.material=id;
        ModernMaterialUniform tunnelLenses{};
        if(tunnelLightsEnabled) ModernMaterialUniformTunnel(&span,&tunnelLenses);
        setLenses(result,tunnelLenses);
        const bool vehicle=i.assetSet==RAGE_RENDER_ASSET_MODEL_BANK || i.assetSet==RAGE_RENDER_ASSET_TRACK_MODEL_BANK_1;
        const unsigned surface=id/RAGE_CAR_SURFACE_RUNTIME_STRIDE;
        const bool clearGlass=vehicle && surface==RAGE_CAR_SURFACE_CLEAR_GLASS;
        result->setParameter("windowGlass",clearGlass);
        result->setParameter("contactReceiver",i.assetSet==RAGE_RENDER_ASSET_COURSE);
        if(clearGlass && blend) {
            // Resolve the nearest pane before blending its tint over the cabin.
            const bool esperanza=i.assetSet==RAGE_RENDER_ASSET_MODEL_BANK && i.assetKey==28;
            result->setTransparencyMode(esperanza ? TransparencyMode::DEFAULT : TransparencyMode::TWO_PASSES_ONE_SIDE);
            if(esperanza) result->setCullingMode(MaterialInstance::CullingMode::BACK,
                                                 MaterialInstance::CullingMode::FRONT_AND_BACK);
            result->setDepthWrite(!esperanza);
        }
        const bool coated=vehicle && !(i.assetSet==RAGE_RENDER_ASSET_MODEL_BANK && i.assetKey==68) &&
            (surface==RAGE_CAR_SURFACE_COATED_PAINT || surface==RAGE_CAR_SURFACE_TEAM_HOOD);
        result->setParameter("coating",coated ? 1.f : 0.f);
        result->setParameter("zoneLight",float3(1));
        const float* tint=def.baseColorFactor;
        result->setParameter("tint",loaded?float4{tint[0],tint[1],tint[2],tint[3]}:float4(1));
        unsigned bank=i.assetKey & ~RAGE_WORLD_MODEL_KEY;
        bool coast=i.assetSet==RAGE_RENDER_ASSET_COURSE && (i.assetKey&RAGE_WORLD_MODEL_KEY) &&
                   bank>=88 && bank<=128 && (bank-88)%8==0;
        bool tunnel=id==26 || id==27 || id==30 || id==(bank<104?38u:39u) || id==(bank<104?40u:41u);
        float kind=0.f;
        Texture* pavement=texture;
        if(coast) {
            auto [atlas,first]=pavementAtlases.try_emplace(i.assetKey,nullptr);
            if(first) {
                RageRenderMaterial definition{};
                bool atlasLoaded,atlasBlend;
                auto* base=loadAlbedo(i,31,0,definition,atlasLoaded,atlasBlend);
                if(atlasLoaded) atlas->second=base;
            }
            if(atlas->second) {
                pavement=atlas->second;
                if(id==31) kind=1;
                else if(id==(bank<104?62u:63u)) kind=2;
                else if(id==(bank<104?87u:88u)) kind=3;
                else if(id==(bank<128?331u:329u)) kind=5;
                else kind=tunnel ? 6 : 4;
            }
        }
        bindTextures(result,surfaceTextures.emplace(result,SurfaceTextures{texture,pavement}).first->second);
        result->setParameter("roadKind",kind);
        result->setParameter("roughness",loaded?std::clamp(def.roughness,0.05f,1.f):0.8f);
        result->setParameter("metallic",loaded?std::clamp(def.metallic,0.f,1.f):0.f);
        return it->second=result;
    }

    void updateHalos(const SpotLight* const* lamps,unsigned count) {
        if(count && !haloVertices) {
            struct Corner { float3 center; float2 uv; };
            std::vector<Corner> corners={{{},{0,0}},{{},{1,0}},{{},{0,1}},{{},{1,1}}};
            using A=VertexBuffer::AttributeType;
            haloVertices=VertexBuffer::Builder().vertexCount(4).bufferCount(1)
                .attribute(VertexAttribute::POSITION,0,A::FLOAT3,0,sizeof(Corner))
                .attribute(VertexAttribute::UV0,0,A::FLOAT2,offsetof(Corner,uv),sizeof(Corner)).build(*engine);
            haloVertices->setBufferAt(*engine,0,upload(std::move(corners)));
            haloIndices=IndexBuffer::Builder().indexCount(6).bufferType(IndexBuffer::IndexType::USHORT).build(*engine);
            haloIndices->setBuffer(*engine,upload(std::vector<uint16_t>{0,1,2,2,1,3}));
            haloMaterial=Material::Builder().package(haloPackage,sizeof(haloPackage)).build(*engine);
        }
        auto& transforms=engine->getTransformManager();
        for(unsigned n=0;n<count;++n) {
            if(n==halos.size()) {
                Halo halo{em.create(),haloMaterial->createInstance()};
                RenderableManager::Builder(1).boundingBox({float3(0),float3(.4f)})
                    .geometry(0,RenderableManager::PrimitiveType::TRIANGLES,haloVertices,haloIndices)
                    .material(0,halo.material).castShadows(false).receiveShadows(false).build(*engine,halo.entity);
                halos.push_back(halo);
            }
            const auto& halo=halos[n];
            const auto& lamp=*lamps[n];
            const float3 direction=vector(lamp.direction), color=vector(lamp.color);
            halo.material->setParameter("direction",direction);
            halo.material->setParameter("color",color/std::max({1.f,color.r,color.g,color.b}));
            transforms.setTransform(transforms.getInstance(halo.entity),
                mat4f::translation((vector(lamp.position)+3.f*direction)/32.f));
            if(n>=visibleHalos) scene->addEntity(halo.entity);
        }
        for(unsigned n=count;n<visibleHalos;++n) scene->remove(halos[n].entity);
        visibleHalos=count;
    }

    void illuminate(const RenderWorld& world) {
        auto& lights=engine->getLightManager();
        lights.setColor(lights.getInstance(sun),vector(world.light.diffuseColor));
        lights.setDirection(lights.getInstance(sun),-vector(world.light.direction));
        SpotLight tunnel[RAGE_TUNNEL_VISIBLE_LIGHTS];
        unsigned tunnelCount=tunnelLightsEnabled ? ModernAssetsTunnelLights(&world,tunnel) : 0;
        auto mainView=RenderPrepareView(&world.camera);
        bool useRear=world.hasMirrorCamera && (world.mirrorActive || !rearReady);
        RenderViewTransform rearView{};
        if(useRear) rearView=RenderPrepareView(&world.mirrorCamera);
        auto visible=[&](const SpotLight& light,float radius) {
            return RenderSphereInView(&mainView,float(width)/height,light.position,radius) ||
                (useRear && RenderSphereInView(&rearView,float(mirrorW)/mirrorH,light.position,radius));
        };
        const SpotLight* sources[RENDER_SPOT_LIGHT_CAPACITY+RAGE_TUNNEL_VISIBLE_LIGHTS];
        const SpotLight* lenses[RENDER_SPOT_LIGHT_CAPACITY];
        unsigned count=0,lensCount=0;
        for(unsigned i=0;i<std::min(world.spotLightCount,unsigned(RENDER_SPOT_LIGHT_CAPACITY));++i) {
            const auto& lamp=world.spotLights[i];
            if(visible(lamp,lamp.range)) sources[count++]=&lamp;
            // Includes the 3-unit lens offset and the diagonal of its largest quad.
            if(visible(lamp,20.f)) lenses[lensCount++]=&lamp;
        }
        updateHalos(lenses,lensCount);
        unsigned carCount=count;
        for(unsigned i=0;i<tunnelCount;++i)
            if(visible(tunnel[i],tunnel[i].range)) sources[count++]=&tunnel[i];
        peakTunnelLights=std::max(peakTunnelLights,count-carCount);
        while(spots.size()<count) {
            Entity e=em.create();
            LightManager::Builder(LightManager::Type::SPOT).castShadows(false).build(*engine,e);
            spots.push_back(e);
        }
        for(unsigned n=count;n<visibleSpots;++n) scene->remove(spots[n]);
        for(unsigned n=0;n<count;++n) {
            if(n>=visibleSpots) scene->addEntity(spots[n]);
            auto light=lights.getInstance(spots[n]);
            const SpotLight& spot=*sources[n];
            lights.setPosition(light,vector(spot.position)/32.f);
            lights.setDirection(light,vector(spot.direction));
            lights.setColor(light,vector(spot.color));
            lights.setFalloff(light,std::max(0.01f,spot.range/32.f));
            lights.setSpotLightCone(light,std::acos(std::clamp(spot.innerCos,-1.f,1.f)),
                                          std::acos(std::clamp(spot.outerCos,-1.f,1.f)));
            // The sodium fixtures must illuminate the road with the same
            // daylight camera exposure used on both sides of the portal.
            lights.setIntensity(light,n<carCount ? 2200.f : 600000.f);
        }
        visibleSpots=count;
    }

    void fog(View* view,const RenderCamera& c) const {
        FogOptions f{};
        f.enabled=atmosphere && c.fogFar>c.fogNear && c.fogNear>0;
        f.distance=c.fogNear/32.f;
        f.cutOffDistance=c.farPlane/32.f*2.f;
        f.density=32.f/std::max(1.f,c.fogFar-c.fogNear);
        f.heightFalloff=0;
        f.color=vector(c.fogColor);
        view->setFogOptions(f);
    }

public:
    void applySettings(const RagePortConfig& config) {
        atmosphere=config.modernAtmosphere!=0 && !RuntimeConfigEnabled("diagnostics.atmosphere_off");
        if(textureFilter!=config.modernTextureFilterLinear) {
            textureFilter=config.modernTextureFilterLinear;
            sampler=TextureSampler(textureFilter ? TextureSampler::MinFilter::LINEAR_MIPMAP_LINEAR :
                TextureSampler::MinFilter::NEAREST_MIPMAP_NEAREST,textureFilter ?
                TextureSampler::MagFilter::LINEAR : TextureSampler::MagFilter::NEAREST,
                TextureSampler::WrapMode::CLAMP_TO_EDGE);
            sampler.setAnisotropy(textureFilter ? 8.f : 1.f);
            for(auto& [instance,textures]:surfaceTextures) bindTextures(instance,textures);
        }
        if(shadowQuality!=config.modernShadows) {
            shadowQuality=config.modernShadows;
            view->setShadowingEnabled(shadowQuality!=0);
            mirror->setShadowingEnabled(shadowQuality!=0);
            if(shadowQuality) {
                auto& lights=engine->getLightManager();
                auto instance=lights.getInstance(sun);
                auto options=lights.getShadowOptions(instance);
                options.mapSize=shadowQuality==1 ? 1024 : 2048;
                lights.setShadowOptions(instance,options);
            }
        }
        if(occlusion!=config.modernSsao) {
            occlusion=config.modernSsao;
            auto options=view->getAmbientOcclusionOptions();
            options.enabled=occlusion!=0;
            // Include the road under the chassis in the ambient visibility sample.
            options.radius=0.70f;
            options.power=1.25f;
            view->setAmbientOcclusionOptions(options);
        }
    }

    void detachTargets() {
        engine->flushAndWait();
        view->setRenderTarget(nullptr);
        mirror->setRenderTarget(nullptr);
        sharedMain.destroy(*engine);
        sharedMirror.destroy(*engine);
        if(rearTarget) engine->destroy(rearTarget);
        if(target) engine->destroy(target);
        rearTarget=target=nullptr;
        rearReady=false;
    }

    void resizeTargets(int w,int h,int mw,int mh,void* mainHandle,void* mirrorHandle) {
        if(target) detachTargets();
        width=w; height=h; mirrorW=mw; mirrorH=mh;
        target=engine->createSwapChain(w,h,SwapChain::CONFIG_READABLE);
        if(!target) throw std::runtime_error("cannot create main swap chain");
        if(mainHandle) {
            sharedMain.attach(*engine,view,mainHandle,w,h);
            static bool injected;
            if(material && !injected && RuntimeConfigEnabled("diagnostics.fail_filament_resize_once")) {
                injected=true;
                throw std::runtime_error("injected rear target allocation failure");
            }
            sharedMirror.attach(*engine,mirror,mirrorHandle,mw,mh);
        }
        if(!mainHandle || !std::getenv("RR_LAB_BATCH_VIEWS")) {
            rearTarget=engine->createSwapChain(mw,mh,SwapChain::CONFIG_READABLE);
            if(!rearTarget) throw std::runtime_error("cannot create rear swap chain");
        }
        view->setViewport({0,0,uint32_t(w),uint32_t(h)});
        mirror->setViewport({0,0,uint32_t(mw),uint32_t(mh)});
    }
    void initialize(int w,int h,int mw,int mh,void* mainHandle,void* mirrorHandle) {
        resizeTargets(w,h,mw,mh,mainHandle,mirrorHandle);
        material=Material::Builder().package(raceMaterial,sizeof(raceMaterial)).build(*engine);
        transparent=Material::Builder().package(transparentMaterial,sizeof(transparentMaterial)).build(*engine);
        if(const char* path=getenv("RR_LAB_CAMERA_TRACE")) {
            cameraTrace.open(path);
            if(!cameraTrace) std::fprintf(stderr,"filament: cannot write camera trace to %s\n",path);
            else cameraTrace.precision(10);
        }
        LightManager::ShadowOptions shadows{};
        shadows.shadowCascades=2;
        shadows.shadowFar=220.f;
        shadows.shadowBulbRadius=0.045f;
        // The desktop compositor applies the selected FXAA pass after
        // combining the race and mirror. Filament enables its own by default.
        view->setAntiAliasing(View::AntiAliasing::NONE);
        mirror->setAntiAliasing(View::AntiAliasing::NONE);
        view->setShadowType(ShadowType::PCSS);
        mirror->setShadowType(ShadowType::PCSS);
        LightManager::Builder(LightManager::Type::DIRECTIONAL).direction({0,-1,0}).intensity(100000)
            .castShadows(true).shadowOptions(shadows).build(*engine,sun);
        scene->addEntity(sun);
        view->setCamera(camera); view->setScene(scene);
        mirror->setCamera(rear); mirror->setScene(scene);
    }
    ~Live() {
        if(traceStalls) {
            std::fprintf(stderr,"filament-sync completion_events=%u gpu_handoffs=%llu frames=%u\n",
                         completionAllocations,(unsigned long long)worldCompleteValue,tick);
            std::fprintf(stderr,"filament-lighting peak_tunnel_lights=%u\n",peakTunnelLights);
        }
        if (timedFrames) {
            auto percentile=[&](unsigned percent) {
                uint64_t total=0;
                for(size_t i=0;i<elapsed.size();++i) {
                    total+=elapsed[i];
                    if(total*100>=uint64_t(timedFrames)*percent) return i/20.0;
                }
                return (elapsed.size()-1)/20.0;
            };
            fprintf(stderr,"filament-live ticks=%u timed=%u median_ms=%.3f p95_ms=%.3f mirror_frames=%u meshes=%zu materials=%zu missing_meshes=%u missing_textures=%u\n",
                tick,timedFrames,percentile(50),percentile(95),mirrorFrames,meshes.size(),materials.size(),missedMeshes,missedTextures);
        }
        engine->flushAndWait();
        for(Entity e:spots) {engine->destroy(e);em.destroy(e);}
        for(const auto& halo:halos) {
            engine->destroy(halo.entity); em.destroy(halo.entity); engine->destroy(halo.material);
        }
        if(haloMaterial) {
            engine->destroy(haloMaterial); engine->destroy(haloIndices); engine->destroy(haloVertices);
        }
        for (auto& [key,i]:items) {
            engine->destroy(i.entity);
            em.destroy(i.entity);
            for(auto* surface:i.vehicleSurfaces) engine->destroy(surface);
        }
        for (auto& [key,m]:meshes) if(m.vb) {engine->destroy(m.vb);engine->destroy(m.ib);}
        for(auto& [key,m]:materials) engine->destroy(m);
        std::fprintf(stderr,"filament-live textures=%zu duplicate_rgba_bytes=%zu\n",textures.size()+trackTextures.size(),duplicateTexelBytes);
        for(auto& [key,t]:trackTextures) engine->destroy(t.texture);
        for(auto& [key,t]:textures) engine->destroy(t);
        engine->destroy(transparent); engine->destroy(material); engine->destroy(view); engine->destroy(mirror);
        sharedMain.destroy(*engine);sharedMirror.destroy(*engine);
        engine->destroy(renderer);
        if(rearTarget) engine->destroy(rearTarget);
        if(target) engine->destroy(target);
        engine->destroy(scene);
        if(sky) engine->destroy(sky); if(ambient) engine->destroy(ambient); if(cube) engine->destroy(cube);
        for(Entity e:{sun,cameraEntity,rearEntity}) {engine->destroy(e);em.destroy(e);}
        Engine::destroy(&engine);
    }
    void render(const RenderWorld& world,uint8_t* pixels,uint8_t* rearPixels,void* cmd) {
        if (!world.hasCamera) return;
        if (generation!=ModernAssetsGeneration()) throw std::runtime_error("asset generation changed");
        auto start=Clock::now();
        ++tick;
        bool save=pixels && output && tick==unsigned(captureTick);
        const bool profileStart=traceStalls && tick==1;
        Clock::duration meshTime{}, materialTime{};
        float4 contactCenter(0), contactWidth(0), contactLength(0);
        std::set<unsigned> cars;
        for (unsigned k=0;k<world.instanceCount;++k) {
            const auto& i=world.instances[k];
            if(i.pass!=RAGE_RENDER_PASS_MAIN || i.flags&(RAGE_RENDER_INSTANCE_LAMPS_ONLY|RAGE_RENDER_INSTANCE_SHADOW_ONLY))continue;
            auto* source=ModernAssetsResidentMeshLookup(nullptr,&i);
            if(!source){ ++missedMeshes;continue; }
            auto meshStart=profileStart ? Clock::now() : Clock::time_point{};
            auto& mesh=prepare(source,i.mesh);
            if(profileStart) meshTime+=Clock::now()-meshStart;
            if(!mesh.vb)continue;
            if(shadowQuality>0 && i.entity==RAGE_RENDER_PLAYER_CAR_ENTITY && i.component==0 &&
               i.assetSet==RAGE_RENDER_ASSET_MODEL_BANK) {
                const auto pose=placement(i.transform);
                const float3 half=mesh.bounds.halfExtent;
                const float3 lateral=pose[0].xyz, forward=pose[2].xyz;
                const float width=length(lateral)*half.x, depth=length(forward)*half.z;
                if(width>0.01f && depth>0.01f) {
                    float3 bottom=mesh.bounds.center;
                    bottom.y-=std::copysign(half.y,pose[1].y);
                    contactCenter=float4((pose*float4(bottom,1)).xyz,1);
                    contactWidth=float4(normalize(lateral),1.f/width);
                    contactLength=float4(normalize(forward),1.f/depth);
                }
            }
            auto key=EntityKey{i.entity,i.component,i.mesh,i.assetSet,i.assetKey,materialKey(i,0)};
            auto [it,fresh]=items.try_emplace(key);
            auto& item=it->second;
            if(fresh) {
                item.entity=em.create();
                RenderableManager::Builder builder(mesh.parts.size());
                builder.boundingBox(mesh.bounds).castShadows(!(i.flags&RAGE_RENDER_INSTANCE_DEPTH_DECAL)).receiveShadows(true);
                for(size_t j=0;j<mesh.parts.size();++j) {
                    const auto& p=mesh.parts[j];
                    auto materialStart=profileStart ? Clock::now() : Clock::time_point{};
                    auto* surface=resolve(i,p.material);
                    if(profileStart) materialTime+=Clock::now()-materialStart;
                    const bool vehicle=i.assetSet==RAGE_RENDER_ASSET_MODEL_BANK ||
                        i.assetSet==RAGE_RENDER_ASSET_TRACK_MODEL_BANK_1;
                    if(vehicle) {
                        auto* original=surface;
                        surface=MaterialInstance::duplicate(original);
                        surfaceTextures.emplace(surface,surfaceTextures.at(original));
                        item.vehicleSurfaces.push_back(surface);
                    }
                    if(vehicle && i.component==0) {
                        ModernMaterialUniform lamps{};
                        ModernMaterialUniformLamps(&i,p.material,&lamps);
                        if(hasLenses(lamps)) {
                            setLenses(surface,lamps);
                            item.lenses.push_back({p.material,surface});
                        }
                    }
                    builder.geometry(j,RenderableManager::PrimitiveType::TRIANGLES,mesh.vb,mesh.ib,p.first,p.count)
                           .material(j,surface);
                }
                item.lights=i.lamps;
                builder.build(*engine,item.entity);
            }
            if(!item.lenses.empty() && (item.lights.headlights!=i.lamps.headlights ||
               item.lights.tail!=i.lamps.tail || item.lights.stop!=i.lamps.stop)) {
                for(auto& lens:item.lenses) {
                    ModernMaterialUniform lamps{};
                    ModernMaterialUniformLamps(&i,lens.id,&lamps);
                    setLenses(lens.material,lamps);
                }
                item.lights=i.lamps;
            }
            if(fresh || item.lastSeen+1!=tick) scene->addEntity(item.entity);
            if(!item.vehicleSurfaces.empty() && (fresh || std::memcmp(&item.zoneLight,&i.environmentLight,sizeof(Vec3)))) {
                item.zoneLight=i.environmentLight;
                auto zone=vector(item.zoneLight);
                if(zone==float3(0)) zone=float3(1);
                for(auto* surface:item.vehicleSurfaces) surface->setParameter("zoneLight",zone);
            }
            item.lastSeen=tick;
            if(fresh || std::memcmp(&item.pose,&i.transform,sizeof(item.pose))) {
                auto& tm=engine->getTransformManager();
                tm.setTransform(tm.getInstance(item.entity),placement(i.transform));
                item.pose=i.transform;
            }
            if(save && (i.assetSet==RAGE_RENDER_ASSET_MODEL_BANK || i.assetSet==RAGE_RENDER_ASSET_TRACK_MODEL_BANK_1))
                cars.insert(i.entity);
        }
        for(auto& [key,item]:items) if(item.lastSeen+1==tick) scene->remove(item.entity);
        for(auto* targetView:{view,mirror}) {
            targetView->setMaterialGlobal(0,contactCenter);
            targetView->setMaterialGlobal(1,contactWidth);
            targetView->setMaterialGlobal(2,contactLength);
        }
        setCamera(camera,world.camera,double(width)/height);
        if(cameraTrace.is_open() && start-lastTrace>=std::chrono::milliseconds(32)) {
            if(traceStart==Clock::time_point{}) traceStart=start;
            cameraTrace<<std::chrono::duration<double>(start-traceStart).count();
            auto m=camera->getModelMatrix();
            for(int row=0;row<3;++row) for(int col=0;col<3;++col) cameraTrace<<' '<<m[col][row];
            for(int row=0;row<3;++row) cameraTrace<<' '<<m[3][row];
            cameraTrace<<'\n';
            lastTrace=start;
        }
        auto skyStart=profileStart ? Clock::now() : Clock::time_point{};
        std::array<Vec3,4> palette={world.camera.skyTopColor,world.camera.skyColor,
            world.camera.skyHorizonColor,world.camera.skyBottomColor};
        bool changed=std::memcmp(palette.data(),environmentPalette.data(),sizeof(palette))!=0;
        // The starting fade changes the palette every frame. Update its colors
        // immediately and upload the detailed environment once the fade settles.
        stableSkyFrames=changed ? 0 : std::min(stableSkyFrames+1,4u);
        unsigned edge=stableSkyFrames==4 ? labsky::faceSize : 64;
        bool newSky=!cube || changed || edge!=skyEdge;
        bool newAmbient=newSky || std::memcmp(&ambientPalette,&world.light.ambientColor,sizeof(Vec3));
        if(newAmbient && ambient) {
            scene->setIndirectLight(nullptr);
            engine->destroy(ambient);
        }
        if(newSky) {
            if(cube) {
                scene->setSkybox(nullptr);
                engine->destroy(sky);
                engine->destroy(cube);
            }
            skyEdge=edge;
            environmentPalette=palette;
            auto cubeStart=traceStalls ? Clock::now() : Clock::time_point{};
            cube=environmentCube(*engine,world.camera,edge);
            if(traceStalls && edge==labsky::faceSize)
                std::fprintf(stderr,"filament-sky frame=%llu cube_ms=%.2f\n",
                    (unsigned long long)world.frame,
                    std::chrono::duration<double,std::milli>(Clock::now()-cubeStart).count());
            Skybox::Builder background;
            // Keep the environment used by lighting and reflections intact.
            // The marker only appears where the depth buffer exposes the sky.
            if(std::getenv("RR_LAB_MARK_SKY")) background.color({1,0,1,1});
            else background.environment(cube);
            sky=background.build(*engine);
            scene->setSkybox(sky);
        }
        if(newAmbient) {
            ambientPalette=world.light.ambientColor;
            float3 ambientColor=vector(ambientPalette);
            ambient=IndirectLight::Builder().reflections(cube).irradiance(1,&ambientColor)
                .intensity(30000).build(*engine);
            scene->setIndirectLight(ambient);
        }
        if(profileStart) {
            auto ms=[](Clock::duration d){return std::chrono::duration<double,std::milli>(d).count();};
            fprintf(stderr,"filament-start mesh_ms=%.2f material_ms=%.2f sky_ms=%.2f decode_ms=%.2f hash_ms=%.2f\n",
                    ms(meshTime),ms(materialTime),ms(Clock::now()-skyStart),ms(loadTime),ms(hashTime));
        }
        illuminate(world);
        fog(view,world.camera);
        const auto prepared=traceStalls ? Clock::now() : Clock::time_point{};
        if(cmd) {
            if(!timeline) timeline.reset(RenderLabCreateEvent(cmd));
            if(!timeline || !RenderLabWaitForHud(engine->getPlatform(),cmd,timeline.get(),++timelineValue)) {
                if(!RenderLabWaitForReaders()) throw std::runtime_error("cannot wait for HUD readers");
                cmd=nullptr;
            }
        }
        SwapChain* lastTarget=target;
        renderer->beginFrame(target);
        renderer->render(view);
        size_t size=size_t(width)*height*4;
        if(pixels) renderer->readPixels(0,0,width,height,backend::PixelBufferDescriptor(pixels,size,
            backend::PixelDataFormat::RGBA,backend::PixelDataType::UBYTE));
        // Prime the rear target and its GPU pipelines during the starting sequence.
        // The HUD publishes the mirror only after the game unlocks it.
        if(world.hasMirrorCamera && (world.mirrorActive || !rearReady)) {
            if(!rearReady || (world.mirrorActive && !mirrorFrames))
                std::fprintf(stderr,"filament-live rear frame=%llu stage=%s\n",
                    (unsigned long long)world.frame,world.mirrorActive ? "visible" : "warmup");
            setCamera(rear,world.mirrorCamera,double(mirrorW)/mirrorH);
            fog(mirror,world.mirrorCamera);
            // The optional batched path renders both imported textures in
            // the same frame. CPU readback always selects a rear swap chain.
            if(rearTarget) {
                renderer->endFrame();
                renderer->beginFrame(rearTarget);
                lastTarget=rearTarget;
            }
            renderer->render(mirror);
            if(rearPixels && world.mirrorActive) renderer->readPixels(0,0,mirrorW,mirrorH,backend::PixelBufferDescriptor(rearPixels,size_t(mirrorW)*mirrorH*4,
                backend::PixelDataFormat::RGBA,backend::PixelDataType::UBYTE));
            if(world.mirrorActive) ++mirrorFrames;
            rearReady=true;
        }
        bool delegated=false;
        if(cmd) {
            if(!worldComplete) {
                if(void* event=RenderLabCreateCompletionEvent(cmd)) {
                    worldComplete.reset(event,RenderLabReleaseEvent);
                    ++completionAllocations;
                }
            }
            const uint64_t next=worldCompleteValue+1;
            if(worldComplete && RenderLabAwaitCompletion(cmd,worldComplete.get(),next)) {
                worldCompleteValue=next;
                std::shared_ptr<std::atomic<uint64_t>> signalTime;
                if(traceStalls && RuntimeConfigEnabled("diagnostics.frame_timing")) {
                    signalTime=std::make_shared<std::atomic<uint64_t>>(0);
                    RenderLabTraceHandoff(cmd,world.frame,signalTime);
                }
                lastTarget->setFrameCompletedCallback(&completionHandler,[event=worldComplete,next,signalTime](SwapChain*) {
                    RenderLabSignalCompletion(event.get(),next,signalTime.get());
                });
                delegated=true;
            }
        }
        renderer->endFrame();
        const auto submitted=traceStalls ? Clock::now() : Clock::time_point{};
        if(delegated) engine->flush();
        else engine->flushAndWait();
        const auto finished=Clock::now();
        const double ms=std::chrono::duration<double,std::milli>(finished-start).count();
        if(traceStalls && ms>20.0) {
            std::fprintf(stderr,"filament-stall frame=%llu prepare_ms=%.2f draw_ms=%.2f drain_ms=%.2f\n",
                (unsigned long long)world.frame,
                std::chrono::duration<double,std::milli>(prepared-start).count(),
                std::chrono::duration<double,std::milli>(submitted-prepared).count(),
                std::chrono::duration<double,std::milli>(finished-submitted).count());
        }
        if(tick>30 && !save) {
            ++elapsed[std::min(size_t(ms*20),elapsed.size()-1)];
            ++timedFrames;
        }
        if(save) {
            std::ofstream out(output,std::ios::binary);
            out<<"P6\n"<<width<<" "<<height<<"\n255\n";
            for(size_t i=0;i<size;i+=4) out.write(reinterpret_cast<char*>(&pixels[i]),3);
            fprintf(stderr,"filament-live capture game_frame=%llu cars=%zu active_instances=%zu\n",
                (unsigned long long)world.frame,cars.size(),size_t(scene->getEntityCount()));
        }
    }
};
}

static std::unique_ptr<Live> active;
static bool targetsDetached=false;
extern "C" void RenderLabDetachTargets(void) {
    if(active && !targetsDetached) active->detachTargets();
    targetsDetached=true;
}
extern "C" void RenderLabReset(void) { active.reset(); }

extern "C" bool RenderLabFrame(const RenderWorld* world,const RagePortConfig* config,int w,int h,int mw,int mh,uint8_t* pixels,void* mainHandle,void* mirrorHandle,void* cmd) {
    static int lastWidth,lastHeight,lastMirrorWidth,lastMirrorHeight;
    static void *lastMain,*lastMirror;
    static uint64_t lastGeneration;
    if(!world || !world->hasCamera || (!pixels && !mainHandle)) return false;
    try {
        uint64_t generation=ModernAssetsGeneration();
        if(!active || lastGeneration!=generation) {
            active.reset();
            auto candidate=std::make_unique<Live>();
            candidate->initialize(w,h,mw,mh,mainHandle,mirrorHandle);
            active=std::move(candidate);
        } else if(targetsDetached || lastWidth!=w || lastHeight!=h || lastMirrorWidth!=mw ||
                  lastMirrorHeight!=mh || lastMain!=mainHandle || lastMirror!=mirrorHandle) {
            try {
                active->resizeTargets(w,h,mw,mh,mainHandle,mirrorHandle);
            } catch(...) {
                active->detachTargets();
                targetsDetached=true;
                throw;
            }
        }
        lastWidth=w;lastHeight=h;lastMirrorWidth=mw;lastMirrorHeight=mh;
        lastMain=mainHandle;lastMirror=mirrorHandle;lastGeneration=generation;
        targetsDetached=false;
        active->applySettings(*config);
        active->render(*world,pixels,pixels?pixels+size_t(w)*h*4:nullptr,cmd);
        return true;
    } catch (const utils::Panic& e) {
        fprintf(stderr,"Filament failed in %s: %s\n",e.getFunction(),e.getReason());
        return false;
    } catch (const std::runtime_error& e) {
        fprintf(stderr,"Filament frame failed: %s\n",e.what());
        return false;
    }
}
