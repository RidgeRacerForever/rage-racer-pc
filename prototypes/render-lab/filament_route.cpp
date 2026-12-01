// Offscreen Metal reference. The GLB and its inspection route come from the private track pack.
#include <filament/IndirectLight.h>
#include <backend/PixelBufferDescriptor.h>
#include <filament/Engine.h>
#include <filament/Camera.h>
#include <filament/Scene.h>
#include <filament/View.h>
#include <filament/Viewport.h>
#include <filament/Renderer.h>
#include <filament/SwapChain.h>
#include <filament/LightManager.h>
#include <filament/Skybox.h>
#include <gltfio/AssetLoader.h>
#include <gltfio/FilamentAsset.h>
#include <gltfio/MaterialProvider.h>
#include <gltfio/TextureProvider.h>
#include <gltfio/ResourceLoader.h>
#include <gltfio/materials/uberarchive.h>
#include <utils/EntityManager.h>
#include "yyjson.h"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <vector>
#include <cstring>
extern "C" {
#include "render/render_world_snapshot.h"
#include "render/render_projection.h"
}
using namespace filament;
using namespace filament::gltfio;
using namespace filament::math;
using Clock = std::chrono::steady_clock;

static std::vector<double3> readRoute(const std::vector<uint8_t>& bytes) {
    if (bytes.size() < 20 || memcmp(bytes.data(), "glTF", 4)) return {};
    uint32_t size;
    memcpy(&size, bytes.data() + 12, 4);
    if (size > bytes.size() - 20) return {};
    auto* doc = yyjson_read(reinterpret_cast<const char*>(bytes.data()+20), size, 0);
    if (!doc) return {};
    auto* scene = yyjson_arr_get_first(yyjson_obj_get(yyjson_doc_get_root(doc), "scenes"));
    auto* track = yyjson_obj_get(yyjson_obj_get(scene, "extras"), "rrTrack");
    auto* path = yyjson_obj_get(track, "inspectionPath");
    std::vector<double3> points;
    size_t i, count;
    yyjson_val* p;
    yyjson_arr_foreach(path, i, count, p) {
        if (yyjson_arr_size(p) != 3) { points.clear(); break; }
        points.emplace_back(yyjson_get_num(yyjson_arr_get(p,0)),
                            yyjson_get_num(yyjson_arr_get(p,1)),
                            yyjson_get_num(yyjson_arr_get(p,2)));
    }
    yyjson_doc_free(doc);
    return points;
}

int main(int argc, char** argv) {
    if (argc != 3 && argc != 4) { std::cerr << "usage: filament-route track.glb capture.ppm [race.world.bin]\n"; return 2; }
    std::ifstream input(argv[1], std::ios::binary);
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(input)), {});
    auto path = readRoute(bytes);
    if (path.size() < 3) return 2;
    auto* engine = Engine::create(Engine::Backend::METAL);
    if (!engine) return 1;
    auto* materials = createUbershaderProvider(engine, UBERARCHIVE_DEFAULT_DATA, UBERARCHIVE_DEFAULT_SIZE);
    auto* loader = AssetLoader::create({engine, materials});
    auto* asset = loader->createAsset(bytes.data(), bytes.size());
    if (!asset) return 1;
    auto* textures = createStbProvider(engine);
    {
        ResourceLoader resources({.engine=engine});
        resources.addTextureProvider("image/png", textures);
        if (!resources.loadResources(asset)) return 1;
    }
    RenderWorldSnapshot capture{};
    if (argc == 4 && (!RenderWorldSnapshotRead(argv[3], &capture) || !capture.world.hasCamera)) return 1;
    auto* scene = engine->createScene();
    scene->addEntities(asset->getEntities(), asset->getEntityCount());
    auto& entities = utils::EntityManager::get();
    auto sun = entities.create();
    LightManager::Builder(LightManager::Type::DIRECTIONAL).direction({0.4f,-1,-0.4f})
        .intensity(100000).castShadows(true).build(*engine, sun);
    scene->addEntity(sun);
    auto* sky = Skybox::Builder().color({0.39f,0.54f,0.78f,1}).build(*engine);
    if (capture.world.hasCamera) {
        const auto& color = capture.world.camera.skyHorizonColor;
        sky->setColor({color.x,color.y,color.z,1});
        const auto& light = capture.world.light;
        auto& lights = engine->getLightManager();
        auto instance = lights.getInstance(sun);
        lights.setDirection(instance,{light.direction.x,light.direction.y,light.direction.z});
        lights.setColor(instance,{light.diffuseColor.x,light.diffuseColor.y,light.diffuseColor.z});
    }
    scene->setSkybox(sky);
    const float3 ambient{0.8f, 0.85f, 1.0f};
    auto* indirect = IndirectLight::Builder().irradiance(1, &ambient).intensity(28000).build(*engine);
    scene->setIndirectLight(indirect);
    auto cameraEntity = entities.create();
    auto* camera = engine->createCamera(cameraEntity);
    const uint32_t w=argc == 4 ? 1706 : 1280, h=argc == 4 ? 960 : 720;
    camera->setProjection(60, double(w)/h, 0.2, 4500);
    auto* renderer = engine->createRenderer();
    auto* view = engine->createView();
    if (capture.world.hasCamera) {
        const auto& c = capture.world.camera;
        FogOptions fog{};
        fog.enabled = c.fogFar > c.fogNear && c.fogNear > 0;
        fog.distance = c.fogNear / 32.f;
        fog.heightFalloff = 0;
        fog.density = 32.f / std::max(1.f,c.fogFar-c.fogNear);
        fog.color = {c.fogColor.x,c.fogColor.y,c.fogColor.z};
        view->setFogOptions(fog);
    }
    view->setScene(scene);
    view->setCamera(camera);
    view->setViewport({0,0,w,h});
    auto* target = engine->createSwapChain(w,h,SwapChain::CONFIG_READABLE);
    std::vector<uint8_t> pixels(w*h*4);
    std::vector<double> times;
    for (int frame=-30; frame<360; ++frame) {
        size_t index = size_t(std::max(frame,0))*path.size()/360;
        auto eye = path[index] + double3{0,2,0};
        camera->lookAt(eye,path[(index+2)%path.size()] + double3{0,1.5,0});
        if (argc == 4) {
            const auto& cam = capture.world.camera;
            auto p = cam.transform.position;
            Vec3 x{p.x+1,p.y,p.z}, y{p.x,p.y+1,p.z}, z{p.x,p.y,p.z+1};
            Vec3 ax, ay, az;
            RenderWorldToView(&cam,&x,&ax);
            RenderWorldToView(&cam,&y,&ay);
            RenderWorldToView(&cam,&z,&az);
            double3 position{p.x/32.,p.y/32.,p.z/32.};
            camera->lookAt(position,position-double3{ax.z,ay.z,az.z},double3{ax.y,ay.y,az.y});
            camera->setProjection(cam.verticalFovDegrees,double(w)/h,cam.nearPlane/32.,cam.farPlane/32.);
        }
        auto start = Clock::now();
        renderer->beginFrame(target);
        renderer->render(view);
        if (!frame) renderer->readPixels(0,0,w,h,backend::PixelBufferDescriptor(
            pixels.data(),pixels.size(),backend::PixelDataFormat::RGBA,backend::PixelDataType::UBYTE));
        renderer->endFrame();
        engine->flushAndWait();
        if (frame>0) times.push_back(std::chrono::duration<double,std::milli>(Clock::now()-start).count());
    }
    std::ofstream out(argv[2],std::ios::binary);
    out << "P6\n" << w << " " << h << "\n255\n";
    for (uint32_t y=0;y<h;++y) for (uint32_t x=0;x<w;++x)
        out.write(reinterpret_cast<char*>(pixels.data()+4*(y*w+x)),3);
    std::sort(times.begin(),times.end());
    std::cout << "route frames=" << times.size() << " median_ms=" << times[times.size()/2]
              << " p95_ms=" << times[times.size()*95/100] << "\n";
    loader->destroyAsset(asset);
    AssetLoader::destroy(&loader);
    materials->destroyMaterials();
    delete materials;
    delete textures;
    engine->destroy(view);
    engine->destroy(renderer);
    engine->destroy(target);
    engine->destroy(scene);
    engine->destroy(sky);
    engine->destroy(indirect);
    engine->destroy(sun);
    engine->destroyCameraComponent(cameraEntity);
    entities.destroy(cameraEntity);
    entities.destroy(sun);
    RenderWorldSnapshotRelease(&capture);
    Engine::destroy(&engine);
    return out ? 0 : 1;
}
