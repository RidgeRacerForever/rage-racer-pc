#include <assert.h>

#include "modern/modern_material_uniform.h"
#include "render/authored_car_surface.h"
#include "render/car_lamps.h"

int main(void) {
    assert(ModernMaterialSurfaceMode(RAGE_RENDER_ASSET_MODEL_BANK,68,0,
        RAGE_CAR_SURFACE_CLEAR_GLASS*RAGE_CAR_SURFACE_RUNTIME_STRIDE)==3);
    assert(ModernMaterialSurfaceMode(RAGE_RENDER_ASSET_MODEL_BANK,68,0,
        RAGE_CAR_SURFACE_LAMP_LENS*RAGE_CAR_SURFACE_RUNTIME_STRIDE)==2);
    assert(ModernMaterialSurfaceMode(RAGE_RENDER_ASSET_MODEL_BANK,68,0,
        RAGE_CAR_SURFACE_COATED_PAINT*RAGE_CAR_SURFACE_RUNTIME_STRIDE)==0);
    assert(ModernMaterialSurfaceMode(RAGE_RENDER_ASSET_MODEL_BANK,28,0,
        RAGE_CAR_SURFACE_COATED_PAINT*RAGE_CAR_SURFACE_RUNTIME_STRIDE)==2);
    RageRenderMaterial material = {0};
    ModernMaterialUniform uniform;
    material.baseColorFactor[0] = 0.25f;
    material.emissiveFactor[2] = 0.75f;
    material.roughness = 0.4f;
    material.metallic = 0.8f;
    material.alphaMode = RAGE_RENDER_MATERIAL_ALPHA_BLEND;
    material.shading = RAGE_RENDER_MATERIAL_SHADING_LIT;
    ModernMaterialUniformBuild(&material, 1, &uniform);
    assert(uniform.baseColor[0] == 0.25f && uniform.emissiveAndShading[2] == 0.75f);
    assert(uniform.emissiveAndShading[3] == 1.0f && uniform.surface[0] == 0.4f);
    assert(uniform.surface[1] == 0.8f && uniform.surface[2] == RAGE_RENDER_MATERIAL_ALPHA_BLEND);
    assert(uniform.surface[3] == 1.0f);
    ModernMaterialUniformBuild(&material, 2, &uniform);
    assert(uniform.surface[3] == 2.0f);
    material.shading = RAGE_RENDER_MATERIAL_SHADING_UNLIT;
    ModernMaterialUniformBuild(&material, 0, &uniform);
    assert(uniform.emissiveAndShading[3] == 0.0f && uniform.surface[3] == 0.0f);
    material.shading = (RageRenderMaterialShading)99;
    ModernMaterialUniformBuild(&material, 0, &uniform);
    assert(uniform.emissiveAndShading[3] == -1.0f);
    RenderMeshInstance car = {0};
    for (unsigned bank = 10; bank <= 36; bank += 2) {
        RenderMeshInstance authored = {.assetSet = RAGE_RENDER_ASSET_MODEL_BANK,
                                      .assetKey = bank};
        authored.lamps.headlights = 1;
        const Lamp *lamps;
        unsigned count = CarLamps(&authored, &lamps);
        assert(count >= 4);
        for (unsigned i = 0; i < count; i++) {
            if (lamps[i].kind != LAMP_HEAD) continue;
            ModernMaterialUniformBuild(&material, 0, &uniform);
            ModernMaterialUniformLamps(&authored,
                RAGE_CAR_SURFACE_LAMP_LENS * RAGE_CAR_SURFACE_RUNTIME_STRIDE + lamps[i].material,
                &uniform);
            assert(uniform.lamps[0].emission[0] > .79f && uniform.lamps[0].emission[0] < .81f);
            assert(uniform.lamps[0].emission[3] == (lamps[i].round ? 5 : 2));
            /* Retail geometry still uses its original emission. */
            ModernMaterialUniformBuild(&material, 0, &uniform);
            ModernMaterialUniformLamps(&authored, lamps[i].material, &uniform);
            assert(uniform.lamps[0].emission[0] == 2.5f);
        }
    }
    car.assetSet = RAGE_RENDER_ASSET_MODEL_BANK;
    car.assetKey = 68;
    car.lamps.headlights = 1;
    ModernMaterialUniformLamps(&car, 3, &uniform);
    assert(uniform.lamps[0].emission[0] == 2.5f);
    assert(uniform.lamps[1].bounds[0] == 85.0f / 256);
    for (unsigned surface = RAGE_CAR_SURFACE_PAINT; surface <= RAGE_CAR_SURFACE_COATED_PAINT; surface += RAGE_CAR_SURFACE_COATED_PAINT - RAGE_CAR_SURFACE_PAINT) {
        ModernMaterialUniformBuild(&material, 0, &uniform);
        ModernMaterialUniformLamps(&car, surface * RAGE_CAR_SURFACE_RUNTIME_STRIDE + 3, &uniform);
        assert(uniform.lamps[0].emission[0] == 2.5f);
    }
    ModernMaterialUniformBuild(&material, 0, &uniform);
    ModernMaterialUniformLamps(&car, RAGE_CAR_SURFACE_LAMP_LENS * RAGE_CAR_SURFACE_RUNTIME_STRIDE + 3, &uniform);
    assert(uniform.lamps[0].emission[0] > .79f && uniform.lamps[0].emission[0] < .81f);
    assert(uniform.lamps[0].emission[3] == 3);
    assert(uniform.lamps[1].emission[3] == 4);
    assert(uniform.lamps[0].bounds[0] == 49.0f / 1254);
    assert(uniform.lamps[1].bounds[0] == 400.0f / 1254);
    ModernMaterialUniformBuild(&material, 3, &uniform);
    assert(uniform.surface[3] == 3.0f); /* Fresnel glazing marker survives upload. */
    ModernMaterialUniformLamps(&car, RAGE_CAR_SURFACE_CLEAR_GLASS * RAGE_CAR_SURFACE_RUNTIME_STRIDE + 3, &uniform);
    assert(uniform.lamps[0].emission[0] == 0);
    ModernMaterialUniformBuild(&material, 0, &uniform);
    car.component = 2;
    ModernMaterialUniformLamps(&car, 3, &uniform);
    assert(uniform.lamps[0].emission[0] == 0);
    ModernMaterialUniformBuild(&material, 0, &uniform);
    car.component = 0;
    car.lamps = (CarLights){1, 0.2f, 0, 1, 0};
    ModernMaterialUniformLamps(&car, 1, &uniform);
    assert(uniform.lamps[0].emission[0] == 0.5f);
    ModernMaterialUniformBuild(&material, 0, &uniform);
    ModernMaterialUniformLamps(&car, RAGE_CAR_SURFACE_LAMP_LENS * RAGE_CAR_SURFACE_RUNTIME_STRIDE + 1, &uniform);
    assert(uniform.lamps[0].bounds[0] == 367.0f / 1254);
    assert(uniform.lamps[0].bounds[2] == 395.0f / 1254);
    assert(uniform.lamps[0].emission[0] == 0.5f);
    assert(uniform.lamps[0].emission[3] == 1);
    assert(uniform.lamps[1].emission[0] == 0); /* Mirrored UV isn't double lit. */
    ModernMaterialUniformBuild(&material, 0, &uniform);
    car.lamps.stop = 1;
    ModernMaterialUniformLamps(&car, 1, &uniform);
    assert(uniform.lamps[0].emission[0] == 2.5f);
    ModernMaterialUniformBuild(&material, 0, &uniform);
    car.component = 0;
    car.lamps.headlights = 0;
    car.lamps.stop = 1;
    ModernMaterialUniformLamps(&car, 3, &uniform);
    assert(uniform.lamps[0].emission[0] == 0);
    ModernMaterialUniformBuild(&material, 0, &uniform);
    car.assetSet = RAGE_RENDER_ASSET_TRACK_MODEL_BANK_1;
    car.assetKey = 128;
    car.lamps.headlights = 1;
    car.entity = 2;
    ModernMaterialUniformLamps(&car, 7, &uniform);
    assert(uniform.lamps[0].emission[0] == 2.5f);
    assert(uniform.lamps[1].emission[0] == 0);
    ModernMaterialUniformBuild(&material, 0, &uniform);
    car.entity = 11; /* Same rival model driven by player in Custom Race. */
    ModernMaterialUniformLamps(&car, 7, &uniform);
    assert(uniform.lamps[0].emission[0] == 2.5f);
    for (int driver = 0; driver < 2; ++driver) {
        car.entity = driver ? 11 : 2;
        car.lamps = (CarLights){0, 0.2f, 0, 1, 0};
        ModernMaterialUniformBuild(&material, 0, &uniform);
        ModernMaterialUniformLamps(&car, 5, &uniform);
        assert(uniform.lamps[0].emission[0] == 0.5f);
        assert(uniform.lamps[0].emission[3] == 1);
        assert(uniform.lamps[1].emission[0] == 0);
        car.lamps.stop = 1;
        ModernMaterialUniformBuild(&material, 0, &uniform);
        ModernMaterialUniformLamps(&car, 5, &uniform);
        assert(uniform.lamps[0].emission[0] == 2.5f);
        assert(uniform.lamps[1].emission[0] == 0);
    }
    ModernMaterialUniformBuild(&material, 0, &uniform);
    car.mesh = 5;
    car.lamps.headlights = 1;
    ModernMaterialUniformLamps(&car, 7, &uniform);
    assert(uniform.lamps[0].emission[0] == 0);
    for (int driver = 0; driver < 2; ++driver) {
        car.entity = driver ? 11 : 2;
        car.lamps = (CarLights){1, 0.2f, 0, 1, 0};
        ModernMaterialUniformBuild(&material, 0, &uniform);
        ModernMaterialUniformLamps(&car, 18, &uniform);
        assert(uniform.lamps[0].emission[0] == 2.5f);
        assert(uniform.lamps[1].emission[0] == 0);
        ModernMaterialUniformBuild(&material, 0, &uniform);
        ModernMaterialUniformLamps(&car, 15, &uniform);
        assert(uniform.lamps[0].emission[0] == 0.5f);
        assert(uniform.lamps[1].emission[0] == 0);
        car.lamps.stop = 1;
        ModernMaterialUniformBuild(&material, 0, &uniform);
        ModernMaterialUniformLamps(&car, 15, &uniform);
        assert(uniform.lamps[0].emission[0] == 2.5f);
    }
    for (int driver = 0; driver < 2; ++driver) {
        car.entity = driver ? 11 : 2;
        for (unsigned mesh = 10; mesh <= 15; mesh += 5) {
            car.mesh = mesh;
            car.lamps = (CarLights){1, 0.2f, 0, 1, 0};
            unsigned rearMaterial = mesh == 10 ? 23 : 28;
            unsigned rearPatches = mesh == 10 ? 1 : 4;
            ModernMaterialUniformBuild(&material, 0, &uniform);
            ModernMaterialUniformLamps(&car, mesh == 10 ? 24 : 31, &uniform);
            assert(uniform.lamps[0].emission[0] == 2.5f);
            assert(uniform.lamps[1].emission[0] == 2.5f);
            ModernMaterialUniformBuild(&material, 0, &uniform);
            ModernMaterialUniformLamps(&car, rearMaterial, &uniform);
            for (unsigned i = 0; i < rearPatches; ++i)
                assert(uniform.lamps[i].emission[0] == 0.5f);
            assert(uniform.lamps[rearPatches].emission[0] == 0);
            car.lamps.stop = 1;
            ModernMaterialUniformBuild(&material, 0, &uniform);
            ModernMaterialUniformLamps(&car, rearMaterial, &uniform);
            for (unsigned i = 0; i < rearPatches; ++i)
                assert(uniform.lamps[i].emission[0] == 2.5f);
        }
    }
    car.mesh = 4;
    for (unsigned bank = 88; bank <= 92; bank += 2) {
        const unsigned front[] = {0, 5, 8, 11, 14, 19, 23};
        const unsigned rear[] = {1, 6, 9, 12, 15, 20, 24};
        car.assetKey = bank;
        for (unsigned model = 0; model < 7; ++model) {
            car.mesh = model * 5;
            car.lamps = (CarLights){1, 0.2f, 0, 1, 0};
            ModernMaterialUniformBuild(&material, 0, &uniform);
            ModernMaterialUniformLamps(&car, front[model], &uniform);
            assert(uniform.lamps[0].emission[0] == 2.5f);
            assert(uniform.lamps[1].emission[0] == 2.5f);
            ModernMaterialUniformBuild(&material, 0, &uniform);
            ModernMaterialUniformLamps(&car, rear[model], &uniform);
            assert(uniform.lamps[0].emission[0] == 0.5f);
            assert(uniform.lamps[1].emission[0] == 0.5f);
            car.lamps.stop = 1;
            ModernMaterialUniformBuild(&material, 0, &uniform);
            ModernMaterialUniformLamps(&car, rear[model], &uniform);
            assert(uniform.lamps[0].emission[0] == 2.5f);
            assert(uniform.lamps[1].emission[0] == 2.5f);
        }
    }
    for (unsigned bank = 96; bank <= 100; bank += 2)
    for (unsigned model = 0; model < 7; ++model) {
        const unsigned meshes[] = {0, 5, 10, 15, 20, 25, 30};
        const unsigned front[] = {0, 5, 10, 14, 17, 22, 26};
        const unsigned rear[] = {1, 6, 11, 15, 18, 23, 27};
        car.assetKey = bank;
        car.mesh = meshes[model];
        car.lamps = (CarLights){1, 0.2f, 0, 1, 0};
        ModernMaterialUniformBuild(&material, 0, &uniform);
        ModernMaterialUniformLamps(&car, front[model], &uniform);
        assert(uniform.lamps[0].emission[0] == 2.5f);
        assert(uniform.lamps[1].emission[0] == 2.5f);
        ModernMaterialUniformBuild(&material, 0, &uniform);
        ModernMaterialUniformLamps(&car, rear[model], &uniform);
        assert(uniform.lamps[0].emission[0] == 0.5f);
        assert(uniform.lamps[1].emission[0] == 0.5f);
        car.lamps.stop = 1;
        ModernMaterialUniformBuild(&material, 0, &uniform);
        ModernMaterialUniformLamps(&car, rear[model], &uniform);
        assert(uniform.lamps[0].emission[0] == 2.5f);
        ModernMaterialUniformBuild(&material, 0, &uniform);
        ModernMaterialUniformLamps(&car, model ? front[model] - 3 : 99, &uniform);
        assert(uniform.lamps[0].emission[0] == 0);
        ModernMaterialUniformLamps(&car, model ? 0 : 99, &uniform);
        assert(uniform.lamps[0].emission[0] == 0);
    }
    {
        const unsigned banks[] = {94, 104, 106, 108, 112, 114, 116, 120, 122, 124};
        for (unsigned i = 0; i < sizeof(banks) / sizeof(*banks); ++i) {
            car.assetKey = banks[i];
            car.mesh = 0;
            car.lamps = (CarLights){1, 0.2f, 0, 1, 0};
            ModernMaterialUniformBuild(&material, 0, &uniform);
            ModernMaterialUniformLamps(&car, 0, &uniform);
            assert(uniform.lamps[0].emission[0] == 2.5f);
            assert(uniform.lamps[1].emission[0] == 2.5f);
            /* Expert car uses bumper lamps, not the painted popup covers. */
            assert(uniform.lamps[0].bounds[1] == (banks[i] >= 104 && banks[i] <= 108 ? 26.f : 8.f) / 256);
            ModernMaterialUniformBuild(&material, 0, &uniform);
            ModernMaterialUniformLamps(&car, 1, &uniform);
            assert(uniform.lamps[0].emission[0] == 0.5f);
            assert(uniform.lamps[1].emission[0] == 0.5f);
            car.lamps.stop = 1;
            ModernMaterialUniformBuild(&material, 0, &uniform);
            ModernMaterialUniformLamps(&car, 1, &uniform);
            assert(uniform.lamps[0].emission[0] == 2.5f);
            assert(uniform.lamps[1].emission[0] == 2.5f);
        }
    }
    car.assetKey = 128;
    car.mesh = 4;
    for (unsigned bank = 104; bank <= 124; bank += 2)
    for (unsigned model = 0; model < 7; ++model) {
        if (bank == 110 || bank == 118) continue;
        const unsigned fronts[][7] = {{0, 5, 9, 12, 16, 20, 24},
                                      {0, 5, 10, 15, 19, 23, 27},
                                      {0, 5, 10, 16, 20, 24, 28}};
        const unsigned rears[][7] = {{1, 6, 10, 13, 17, 21, 25},
                                     {1, 6, 11, 16, 20, 24, 28},
                                     {1, 6, 11, 17, 21, 25, 29}};
        const unsigned *front = fronts[(bank - 104) / 8];
        const unsigned *rear = rears[(bank - 104) / 8];
        const int shared = bank >= 120 && model == 3;
        car.assetKey = bank;
        car.mesh = model * 5;
        car.lamps = (CarLights){1, 0.2f, 0, 1, 0};
        ModernMaterialUniformBuild(&material, 0, &uniform);
        ModernMaterialUniformLamps(&car, front[model], &uniform);
        assert(uniform.lamps[0].emission[0] == 2.5f);
        assert(uniform.lamps[1].emission[0] == (shared ? 0 : 2.5f));
        ModernMaterialUniformBuild(&material, 0, &uniform);
        ModernMaterialUniformLamps(&car, rear[model], &uniform);
        assert(uniform.lamps[0].emission[0] == 0.5f);
        assert(uniform.lamps[1].emission[0] == (shared ? 0 : 0.5f));
        car.lamps.stop = 1;
        ModernMaterialUniformBuild(&material, 0, &uniform);
        ModernMaterialUniformLamps(&car, rear[model], &uniform);
        assert(uniform.lamps[0].emission[0] == 2.5f);
        assert(uniform.lamps[1].emission[0] == (shared ? 0 : 2.5f));
    }
    car.assetKey = 128;
    car.mesh = 4;
    car.lamps = (CarLights){1, 0.2f, 0, 1, 0};
    ModernMaterialUniformBuild(&material, 0, &uniform);
    ModernMaterialUniformLamps(&car, 0, &uniform);
    assert(uniform.lamps[0].emission[0] == 0.5f);
    assert(uniform.lamps[1].emission[0] == 0.5f);
    assert(uniform.lamps[2].emission[0] == 0);
    assert(uniform.lamps[0].bounds[0] == 178.0f / 256);
    ModernMaterialUniformBuild(&material, 0, &uniform);
    ModernMaterialUniformLamps(&car, 5, &uniform);
    assert(uniform.lamps[0].emission[0] == 0);
    car.lamps.stop = 1;
    ModernMaterialUniformBuild(&material, 0, &uniform);
    ModernMaterialUniformLamps(&car, 0, &uniform);
    assert(uniform.lamps[0].emission[0] == 2.5f);
    assert(uniform.lamps[1].emission[0] == 2.5f);
    /* The compact's stop lights use the rear atlas, not its headlights.
     * Their upper red sections brighten together and turn off in daylight. */
    car.assetSet = RAGE_RENDER_ASSET_MODEL_BANK;
    car.assetKey = 10;
    car.mesh = 0;
    car.component = 0;
    car.lamps = (CarLights){0, 0.2f, 0, 1, 0};
    ModernMaterialUniformBuild(&material, 0, &uniform);
    ModernMaterialUniformLamps(&car, 0, &uniform);
    assert(uniform.lamps[0].emission[0] == 0.5f);
    assert(uniform.lamps[1].emission[0] == 0.5f);
    assert(uniform.lamps[0].bounds[3] == 17.0f / 256);
    car.lamps.stop = 1;
    ModernMaterialUniformBuild(&material, 0, &uniform);
    ModernMaterialUniformLamps(&car, 0, &uniform);
    assert(uniform.lamps[0].emission[0] == 2.5f);
    assert(uniform.lamps[1].emission[0] == 2.5f);
    ModernMaterialUniformBuild(&material, 0, &uniform);
    ModernMaterialUniformLamps(&car, 3, &uniform);
    assert(uniform.lamps[0].emission[0] == 0);
    car.lamps = (CarLights){0};
    ModernMaterialUniformBuild(&material, 0, &uniform);
    ModernMaterialUniformLamps(&car, 0, &uniform);
    assert(uniform.lamps[0].emission[0] == 0);
    assert(uniform.lamps[1].emission[0] == 0);
    car.assetKey = 18;
    car.lamps.headlights = 1;
    ModernMaterialUniformBuild(&material, 0, &uniform);
    ModernMaterialUniformLamps(&car, 3, &uniform);
    assert(uniform.lamps[0].emission[0] == 2.5f);
    assert(uniform.lamps[1].emission[0] == 2.5f);
    assert(uniform.lamps[0].emission[3] == 1);
    assert(uniform.lamps[0].bounds[0] > 14.0f / 256);
    assert(uniform.lamps[1].bounds[2] < 82.0f / 256);
    car.lamps = (CarLights){0, 0.2f, 0, 1, 0};
    ModernMaterialUniformBuild(&material, 0, &uniform);
    ModernMaterialUniformLamps(&car, 0, &uniform);
    assert(uniform.lamps[0].emission[0] == 0.5f);
    assert(uniform.lamps[1].emission[0] == 0.5f);
    car.lamps.stop = 1;
    ModernMaterialUniformBuild(&material, 0, &uniform);
    ModernMaterialUniformLamps(&car, 0, &uniform);
    assert(uniform.lamps[0].emission[0] == 2.5f);
    assert(uniform.lamps[1].emission[0] == 2.5f);
    ModernMaterialUniformBuild(&material, 0, &uniform);
    ModernMaterialUniformLamps(&car, 3, &uniform);
    assert(uniform.lamps[0].emission[0] == 0);
    car.assetKey = 12;
    car.lamps = (CarLights){1, 0.2f, 0, 1, 0};
    ModernMaterialUniformBuild(&material, 0, &uniform);
    ModernMaterialUniformLamps(&car, 3, &uniform);
    assert(uniform.lamps[0].emission[0] == 0); /* Base model's material isn't a lamp. */
    ModernMaterialUniformLamps(&car, 4, &uniform);
    assert(uniform.lamps[0].emission[0] == 2.5f);
    assert(uniform.lamps[1].emission[0] == 2.5f);
    ModernMaterialUniformBuild(&material, 0, &uniform);
    ModernMaterialUniformLamps(&car, 0, &uniform);
    assert(uniform.lamps[0].bounds[1] == 205.0f / 256);
    assert(uniform.lamps[0].emission[0] == 0.5f);
    car.assetKey = 14;
    ModernMaterialUniformBuild(&material, 0, &uniform);
    ModernMaterialUniformLamps(&car, 4, &uniform);
    assert(uniform.lamps[0].bounds[0] == 5.0f / 256);
    assert(uniform.lamps[0].emission[0] == 2.5f);
    car.assetKey = 16;
    ModernMaterialUniformBuild(&material, 0, &uniform);
    ModernMaterialUniformLamps(&car, 0, &uniform);
    assert(uniform.lamps[0].bounds[0] == 244.0f / 256);
    assert(uniform.lamps[0].emission[3] == 1);
    assert(uniform.lamps[1].emission[0] == 0.5f);
    ModernMaterialUniformBuild(&material, 0, &uniform);
    ModernMaterialUniformLamps(&car, 4, &uniform);
    assert(uniform.lamps[0].emission[0] == 0);
    ModernMaterialUniformLamps(&car, 3, &uniform);
    assert(uniform.lamps[0].emission[0] == 2.5f);
    car.assetKey = 46;
    ModernMaterialUniformBuild(&material, 0, &uniform);
    ModernMaterialUniformLamps(&car, 3, &uniform);
    assert(uniform.lamps[0].emission[0] == 0); /* Closed pop-up covers. */
    ModernMaterialUniformLamps(&car, 1, &uniform);
    assert(uniform.lamps[0].emission[0] == 2.5f);
    assert(uniform.lamps[1].emission[0] == 2.5f);
    car.assetKey = 72;
    car.lamps.stop = 1;
    ModernMaterialUniformBuild(&material, 0, &uniform);
    ModernMaterialUniformLamps(&car, 0, &uniform);
    assert(uniform.lamps[0].emission[0] == 2.5f);
    assert(uniform.lamps[1].emission[0] == 0); /* Continuous strip emitted once. */
    car.assetSet = RAGE_RENDER_ASSET_MODEL_BANK;
    car.assetKey = 42;
    car.mesh = 0;
    car.component = 0;
    car.lamps = (CarLights){1, 0.2f, 0, 1, 0};
    ModernMaterialUniformBuild(&material, 0, &uniform);
    ModernMaterialUniformLamps(&car, 1, &uniform);
    assert(uniform.lamps[0].bounds[1] == 225.0f / 256);
    assert(uniform.lamps[0].emission[0] == 2.5f);
    assert(uniform.lamps[1].emission[0] == 2.5f);
    ModernMaterialUniformBuild(&material, 0, &uniform);
    ModernMaterialUniformLamps(&car, 0, &uniform);
    for (int i = 0; i < 4; ++i) assert(uniform.lamps[i].emission[0] == 0.5f);
    car.lamps.stop = 1;
    ModernMaterialUniformBuild(&material, 0, &uniform);
    ModernMaterialUniformLamps(&car, 0, &uniform);
    for (int i = 0; i < 4; ++i) assert(uniform.lamps[i].emission[0] == 2.5f);
    /* Rivals share material-cache entity zero but have independent lamps. */
    RenderMeshInstance rivals[2] = {0};
    RenderWorld world;
    RenderWorldInit(&world, rivals, 2);
    world.instanceCount = 2;
    for (unsigned i = 0; i < 2; ++i) {
        rivals[i].entity = i;
        rivals[i].assetSet = RAGE_RENDER_ASSET_TRACK_MODEL_BANK_1;
        rivals[i].assetKey = 120;
        rivals[i].mesh = 15;
    }
    rivals[1].lamps = (CarLights){1, 0.2f, 1, 1, 0};
    RageNativeDrawSpan span = {0};
    span.assetSet = RAGE_RENDER_ASSET_TRACK_MODEL_BANK_1;
    span.assetKey = 120;
    span.mesh = 15;
    span.material = 16;
    span.entity = 0;
    span.sourceEntity = 1;
    ModernMaterialUniformBuild(&material, 0, &uniform);
    ModernMaterialUniformCar(&world, &span, &uniform);
    assert(uniform.lamps[0].emission[0] == 2.5f);
    assert(uniform.lamps[1].emission[0] == 0); /* Mirrored shared lens, once. */
    span.material = 17;
    ModernMaterialUniformBuild(&material, 0, &uniform);
    ModernMaterialUniformCar(&world, &span, &uniform);
    assert(uniform.lamps[0].emission[0] == 2.5f);
    span.sourceEntity = 0;
    ModernMaterialUniformBuild(&material, 0, &uniform);
    ModernMaterialUniformCar(&world, &span, &uniform);
    assert(uniform.lamps[0].emission[0] == 0);
    span.sourceEntity = 1;
    span.component = 1;
    ModernMaterialUniformBuild(&material, 0, &uniform);
    ModernMaterialUniformCar(&world, &span, &uniform);
    assert(uniform.lamps[0].emission[0] == 0);
    unsigned reworkedBanks[]={10,12,14,16,18,20,22,24,26,28,30,32,34,36,38,40,42,44,46,48,50,52,54,56,58,60,62,64,66,70,72};
    for(unsigned i=0;i<sizeof(reworkedBanks)/sizeof(reworkedBanks[0]);i++) {
        RenderMeshInstance lampCar={.assetSet=RAGE_RENDER_ASSET_MODEL_BANK,.assetKey=reworkedBanks[i]};
        lampCar.lamps.headlights=1;lampCar.lamps.tail=.2f;
        const Lamp *lenses;assert(CarLamps(&lampCar,&lenses)==((reworkedBanks[i]>=38 && reworkedBanks[i]<=44)?6u:4u));
        ModernMaterialUniformBuild(&material,2,&uniform);
        ModernMaterialUniformLamps(&lampCar,RAGE_CAR_SURFACE_COATED_PAINT*RAGE_CAR_SURFACE_RUNTIME_STRIDE+lenses[0].material,&uniform);
        assert(uniform.lamps[0].emission[0]==2.5f);
        ModernMaterialUniformBuild(&material,3,&uniform);
        ModernMaterialUniformLamps(&lampCar,RAGE_CAR_SURFACE_LAMP_LENS*RAGE_CAR_SURFACE_RUNTIME_STRIDE+lenses[2].material,&uniform);
        assert(uniform.lamps[0].emission[0]==.5f);
        lampCar.lamps.stop=1;
        ModernMaterialUniformBuild(&material,3,&uniform);
        ModernMaterialUniformLamps(&lampCar,RAGE_CAR_SURFACE_LAMP_LENS*RAGE_CAR_SURFACE_RUNTIME_STRIDE+lenses[2].material,&uniform);
        assert(uniform.lamps[0].emission[0]==2.5f);
    }
    span=(RageNativeDrawSpan){.assetSet=RAGE_RENDER_ASSET_TERRAIN,.assetKey=88,.material=120};
    ModernMaterialUniformBuild(&material,0,&uniform);
    ModernMaterialUniformTunnel(&span,&uniform);
    assert(uniform.lamps[0].emission[3]==6 && uniform.lamps[7].emission[3]==6);
    assert(uniform.lamps[0].emission[0]>uniform.lamps[0].emission[1] &&
           uniform.lamps[0].emission[2]<uniform.lamps[0].emission[1]*.2f);
    assert(uniform.lamps[0].bounds[0]==14.0f/256 && uniform.lamps[0].bounds[2]==26.0f/256);
    span.assetKey=128;span.material=118;
    ModernMaterialUniformBuild(&material,0,&uniform);
    ModernMaterialUniformTunnel(&span,&uniform);
    assert(uniform.lamps[0].emission[3]==6);
    span.assetKey=88;span.material=88;
    ModernMaterialUniformBuild(&material,0,&uniform);
    ModernMaterialUniformTunnel(&span,&uniform);
    assert(uniform.lamps[1].emission[3]==6 && uniform.lamps[2].emission[0]==0);
    span.assetSet=RAGE_RENDER_ASSET_MODEL_BANK;
    ModernMaterialUniformBuild(&material,0,&uniform);
    ModernMaterialUniformTunnel(&span,&uniform);
    assert(uniform.lamps[0].emission[0]==0);
    return 0;
}
