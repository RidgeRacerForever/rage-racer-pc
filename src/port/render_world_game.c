#include "game/angle.h"
#include "rage/render_world_game.h"
#include "menu_console.h"
#include "main_menu_ui.h"
#include "host_disc.h"
#include "menu_motion.h"
#include <SDL3/SDL.h>
#include "race_mods.h"
#include "rage/render_world_scene.h"

#include "course_coordinate.h"
#include "sky_panorama_layout.h"
#include "port_config.h"
#include "runtime_config.h"
#include "native_visibility.h"
#include "timing_control.h"
#include "rage/sim_tick.h"
#include "render/ride_spring.h"
#include "render/render_projection.h"
#include "game/track_camera_internal.h"
#include "render/road_surface.h"

#include <math.h>
#include <stdio.h>
#include "render/car_lamps.h"
#include <stdlib.h>
#include <string.h>

#include "game/asset.h"
#include "game/player_car_internal.h"
#include "game/render.h"
#include "game/race.h"
#include "game/state.h"
#include "game/render_internal.h"
#include "game/track_internal.h"
#include "render/render_world_frame.h"
#include "render/render_stage.h"
#include "render/render_instance_transform.h"
#include "game/menu.h"
#include "render/car_paint.h"
#include "modern/scene_capture.h"
#include "modern/modern_assets.h"
#include "rage/track_asset_identity.h"
#include "rage/track_lighting.h"

enum { RAGE_GAME_RENDER_WORLD_MAX_INSTANCES = 4096 };
static const float START_GRID_DEPTH_BIAS = -2048.0f;

static RenderMeshInstance s_instances[3][RAGE_GAME_RENDER_WORLD_MAX_INSTANCES];
static RenderWorld s_worlds[3];
static RenderMeshInstance
    s_presentationInstances[RAGE_GAME_RENDER_WORLD_MAX_INSTANCES];
static RenderWorld s_presentationWorld;
static uint64_t s_presentationSerial;
enum {
    RAGE_CAR_RENDER_PART_COUNT = 6,
    RAGE_PLAYER_CAR_ENTITY = RAGE_RENDER_PLAYER_CAR_ENTITY,
    RAGE_CAR_ENTITY_COUNT = RACE_CAR_SLOT_COUNT + 1
};
static RenderTransform
    s_previousCars[RAGE_CAR_ENTITY_COUNT][RAGE_CAR_RENDER_PART_COUNT];
static uint8_t
    s_havePreviousCars[RAGE_CAR_ENTITY_COUNT][RAGE_CAR_RENDER_PART_COUNT];
static int s_trackCarAsset = -1;
static int s_initialized;
static int s_buildingIndex;
static int s_publishedWorld = 1, s_previousWorld = 2;
static int s_publishedCount, s_buildingWorld;
static int s_verifyPublication = -1;
static uint64_t s_publishedHash, s_previousHash;
static int s_reviewCameraState = -1;
static RenderTransform s_reviewCameraTransform;
static RenderStage s_reviewStage;
static int s_reviewRival = -1, s_reviewOrbitSpeed;
static uint64_t s_reviewTraceFrame = UINT64_MAX;

static struct {
    RideSpring heave, pitch, roll;
    uint64_t frame;
    int valid;
    int32_t x, z, bodyPitch, bodyRoll;
    float y, contactFraction;
    float chaseElevation;
    RenderTransform previousArm;
    int chaseValid, chasePreset;
    const RageRuntimeMesh *contactRoad;
} s_playerRide;

static uint32_t TrackDataAssetKey(void);

/* Main pass, mirror and camera can request the pose in different orders. */
static void SamplePlayerRide(void) {
    const PlayerCarRuntime *car = &g_PlayerCar;
    uint64_t frame = s_worlds[s_buildingIndex].frame;
    if (g_SceneId != GAME_SCENE_RACE || g_RacePhase != RACE_PHASE_ACTIVE) {
        memset(&s_playerRide, 0, sizeof(s_playerRide));
        return;
    }
    if (s_playerRide.valid && frame == s_playerRide.frame) return;
    int32_t y = RenderClampCarToGround(car->y, car->modelY);
    /* Physics stores the nearest whole world unit. Recover the fractional
     * part from that very triangle without overriding jumps or body kicks. */
    const RageRuntimeMesh *road = NULL;
    float fraction = 0;
    if (car->verticalMotionState == CAR_VERTICAL_GROUNDED) {
        RageRoadContact contact;
        road = ModernAssetsRoadMesh(TrackDataAssetKey());
        if (road && RuntimeMeshRoadContact(road, car->x, -(double)car->z, -(double)car->modelY, &contact) &&
            fabs(contact.height + car->modelY) <= 0.501)
            fraction = (float)(-contact.height - car->modelY);
        else road = NULL;
    }
    float axleY = (float)y + fraction;
    float dy = axleY - s_playerRide.y;
    int dp = ((unsigned)car->bodyPitch - (unsigned)s_playerRide.bodyPitch + 2048u) % 4096u;
    int dr = ((unsigned)car->bodyRoll - (unsigned)s_playerRide.bodyRoll + 2048u) % 4096u;
    dp -= 2048;
    dr -= 2048;
    if (!s_playerRide.valid || frame != s_playerRide.frame + 1 ||
        llabs((int64_t)car->x - s_playerRide.x) > 1024 ||
        llabs((int64_t)car->z - s_playerRide.z) > 1024 ||
        fabsf(dy) > 96 || abs(dp) > 256 || abs(dr) > 256) {
        memset(&s_playerRide, 0, sizeof(s_playerRide));
    } else if (!g_RacePaused) {
        float dt = 1.0f / SimRaceFrameHz();
        const float frequency = 22.0f;
        float decay = expf(-frequency * dt);
        RideSpringStep(&s_playerRide.heave, (float)dy, dt, frequency, decay, 3.0f);
        RideSpringStep(&s_playerRide.pitch, dp, dt, frequency, decay, 14.0f);
        RideSpringStep(&s_playerRide.roll, dr, dt, frequency, decay, 14.0f);
    }
    s_playerRide.frame = frame;
    s_playerRide.valid = 1;
    s_playerRide.x = car->x;
    s_playerRide.y = axleY;
    s_playerRide.contactRoad = road;
    s_playerRide.contactFraction = fraction;
    s_playerRide.z = car->z;
    s_playerRide.bodyPitch = car->bodyPitch;
    s_playerRide.bodyRoll = car->bodyRoll;
    static int trace = -1;
    if (trace < 0) trace = RuntimeConfigEnabled("diagnostics.race_trace");
    if (trace) fprintf(stderr, "ride frame=%llu point=%d axle_y=%.4f body_dy=%.4f pitch_delta=%.4f roll_delta=%.4f\n",
                       (unsigned long long)frame, car->trackPointIndex, axleY, s_playerRide.heave.offset,
                       s_playerRide.pitch.offset, s_playerRide.roll.offset);
}

static uint64_t WorldPublicationHash(const RenderWorld *world) {
    uint64_t hash = UINT64_C(0xcbf29ce484222325);
    const unsigned char *bytes = (const unsigned char *)world;
    for (size_t i = 0; i < sizeof(*world); ++i)
        hash = (hash ^ bytes[i]) * UINT64_C(1099511628211);
    bytes = (const unsigned char *)world->instances;
    for (size_t i = 0; i < world->instanceCount * sizeof(*world->instances); ++i)
        hash = (hash ^ bytes[i]) * UINT64_C(1099511628211);
    return hash;
}
static GameSkyGridLayout s_skyGrid[2];
static int s_haveSkyGrid[2];

static int GameSceneUsesRaceWorld(void) {
    return GameRenderWorldSceneHas3d((GameSceneId)g_SceneId);
}

static RenderWorld *GameRenderWorldMutable(void) {
    return &s_worlds[s_buildingIndex];
}

/* Menus and race-result screens are captured 2D scenes.  They must not
 * inherit the last race camera: doing so made the modern path keep drawing a
 * moving sky and track behind the Lost Race prompt after the game had stopped
 * producing race-world packets. */
static void GameRenderWorldClearInactiveScene(void) {
    RenderWorld *world = GameRenderWorldMutable();

    world->hasCamera = 0;
    world->hasMirrorCamera = 0;
    world->mirrorActive = 0;
    world->instanceCount = 0;
    world->overflowCount = 0;
}

static float AngleToDegrees(s32 angle) {
    return (float)(angle & ANGLE_MASK) * (360.0f / 4096.0f);
}

/*
 * The environment palette as the frame being marked sees it. These slots
 * change with the course and with the time of day, so reading them from a
 * separate run and comparing them with a captured picture compares two
 * different moments; every sky colour question this port has had was made
 * harder by that. Write them beside the picture instead.
 */
void GameRenderWorldEnvironmentPalette(unsigned char out[9][3]) {
    int slot;
    for (slot = 0; slot < ENV_SLOT_COUNT; slot++) {
        out[slot][0] = g_EnvironmentColors.fields.slots[slot].cur.bytes.r;
        out[slot][1] = g_EnvironmentColors.fields.slots[slot].cur.bytes.g;
        out[slot][2] = g_EnvironmentColors.fields.slots[slot].cur.bytes.b;
    }
}

static void GameRenderWorldEnvironmentColor(int slot, Vec3 *out) {
    out->x =
        (float)g_EnvironmentColors.fields.slots[slot].cur.bytes.r / 255.0f;
    out->y =
        (float)g_EnvironmentColors.fields.slots[slot].cur.bytes.g / 255.0f;
    out->z =
        (float)g_EnvironmentColors.fields.slots[slot].cur.bytes.b / 255.0f;
}

static uint32_t TrackDataAssetKey(void) {
    s32 asset = TrackCourseAssetIndex(ASSET_TRACK_2ND_BASE,
                                      g_GrandPrixClass, g_CourseIndex);
    uint32_t current = asset >= 0 ? (uint32_t)asset
                                  : (uint32_t)ASSET_TRACK_2ND_BASE;
    return TrackAssetIdentityResolve(current);
}

static uint32_t CarEntity(const GameCarRuntime *object) {
    uintptr_t address = (uintptr_t)object;
    uintptr_t first = (uintptr_t)&g_Cars[0];
    uintptr_t pastLast = (uintptr_t)&g_Cars[RACE_CAR_SLOT_COUNT];

    if (address >= first && address < pastLast &&
        (address - first) % sizeof(g_Cars[0]) == 0) {
        return (uint32_t)((address - first) / sizeof(g_Cars[0]));
    }
    return RAGE_PLAYER_CAR_ENTITY;
}

static uint8_t TrackCarMaterialVariant(uint8_t paletteOffset) {
    int variant = s_trackCarAsset;
    if ((variant < 0 || variant >= 32) && g_CarTable != NULL &&
        g_PlayerCarIndex >= 0 && g_PlayerCarIndex < 32) {
        variant = GetCarAssetIndex(
            g_PlayerCarIndex, g_CarTable[g_PlayerCarIndex].modelVariant);
    }
    if (variant < 0 || variant >= 32) variant = 0;
    if (paletteOffset > 2) paletteOffset = 0;
    return (uint8_t)(variant * 3 + paletteOffset);
}

void GameRenderWorldSetTrackCarAsset(int asset) {
    s_trackCarAsset = asset >= 0 && asset < 32 ? asset : -1;
}

typedef struct RageSceneMat3 {
    float m[3][3];
} RageSceneMat3;

static RageSceneMat3 SceneMat3Multiply(RageSceneMat3 a, RageSceneMat3 b) {
    RageSceneMat3 out = {{{0}}};
    int row, column, i;
    for (row = 0; row < 3; row++)
        for (column = 0; column < 3; column++)
            for (i = 0; i < 3; i++) out.m[row][column] += a.m[row][i] * b.m[i][column];
    return out;
}

static RageSceneMat3 SceneMat3Transpose(RageSceneMat3 source) {
    RageSceneMat3 out;
    int row, column;
    for (row = 0; row < 3; row++)
        for (column = 0; column < 3; column++) out.m[row][column] = source.m[column][row];
    return out;
}

static RageSceneMat3 SceneRotationXOffset(s32 angle, float offset) {
    float a = ((angle & ANGLE_MASK) + offset) * (6.283185307179586f / 4096.0f);
    float c = cosf(a), s = sinf(a);
    RageSceneMat3 out = {{{1, 0, 0}, {0, c, -s}, {0, s, c}}};
    return out;
}

static RageSceneMat3 SceneRotationX(s32 angle) {
    return SceneRotationXOffset(angle, 0);
}

static RageSceneMat3 SceneRotationY(s32 angle) {
    float a = AngleToDegrees(angle) * 0.017453292519943295f;
    float c = cosf(a), s = sinf(a);
    /* This is the game's BuildRotMatrixY convention, not a generic
     * right-handed Euler helper.  The PS1->scene basis conversion below
     * turns it into the renderer's conventional rotation. */
    RageSceneMat3 out = {{{c, 0, -s}, {0, 1, 0}, {s, 0, c}}};
    return out;
}

static RageSceneMat3 SceneRotationZOffset(s32 angle, float offset) {
    float a = ((angle & ANGLE_MASK) + offset) * (6.283185307179586f / 4096.0f);
    float c = cosf(a), s = sinf(a);
    RageSceneMat3 out = {{{c, -s, 0}, {s, c, 0}, {0, 0, 1}}};
    return out;
}

static RageSceneMat3 SceneRotationZ(s32 angle) {
    return SceneRotationZOffset(angle, 0);
}

static Quaternion SceneQuaternion(RageSceneMat3 source) {
    Quaternion out;
    float (*m)[3] = source.m;
    float trace, root;
    trace = m[0][0] + m[1][1] + m[2][2];
    if (trace > 0.0f) {
        root = sqrtf(trace + 1.0f) * 2.0f;
        out.w = 0.25f * root;
        out.x = (m[2][1] - m[1][2]) / root;
        out.y = (m[0][2] - m[2][0]) / root;
        out.z = (m[1][0] - m[0][1]) / root;
    } else if (m[0][0] > m[1][1] && m[0][0] > m[2][2]) {
        root = sqrtf(1.0f + m[0][0] - m[1][1] - m[2][2]) * 2.0f;
        out.w = (m[2][1] - m[1][2]) / root;
        out.x = 0.25f * root;
        out.y = (m[0][1] + m[1][0]) / root;
        out.z = (m[0][2] + m[2][0]) / root;
    } else if (m[1][1] > m[2][2]) {
        root = sqrtf(1.0f + m[1][1] - m[0][0] - m[2][2]) * 2.0f;
        out.w = (m[0][2] - m[2][0]) / root;
        out.x = (m[0][1] + m[1][0]) / root;
        out.y = 0.25f * root;
        out.z = (m[1][2] + m[2][1]) / root;
    } else {
        root = sqrtf(1.0f + m[2][2] - m[0][0] - m[1][1]) * 2.0f;
        out.w = (m[1][0] - m[0][1]) / root;
        out.x = (m[0][2] + m[2][0]) / root;
        out.y = (m[1][2] + m[2][1]) / root;
        out.z = 0.25f * root;
    }
    return out;
}

static Quaternion SceneQuaternionFromPsx(RageSceneMat3 source) {
    RageSceneMat3 converted;
    RenderConvertPsxMatrix(source.m, converted.m);
    return SceneQuaternion(converted);
}

static Vec3 SceneRotatePoint(RageSceneMat3 matrix,
                                            float x, float y, float z) {
    Vec3 out;
    out.x = matrix.m[0][0] * x + matrix.m[0][1] * y + matrix.m[0][2] * z;
    out.y = matrix.m[1][0] * x + matrix.m[1][1] * y + matrix.m[1][2] * z;
    out.z = matrix.m[2][0] * x + matrix.m[2][1] * y + matrix.m[2][2] * z;
    return out;
}

static void GameRenderWorldSubmitCarPart(RenderWorld *studio,uint32_t entity, uint32_t part,
                                             uint32_t asset,
                                             RenderAssetSet assetSet,
                                             uint32_t mesh,
                                             uint8_t paletteOffset,
                                             Vec3 psPosition,
                                             RageSceneMat3 rotation,
                                             Vec3 environmentLight,
                                             int lampsOnly,
                                             int mirror_pass) {
    RenderMeshInstance instance;
    if (part >= RAGE_CAR_RENDER_PART_COUNT) return;
    memset(&instance, 0, sizeof(instance));
    instance.entity = entity;
    instance.component = (uint8_t)part;
    instance.mesh = mesh;
    instance.assetSet = assetSet;
    instance.assetKey = asset;
    /* The menu cursor and swap state may refer to a different car while
     * the loaded model stays visible. Resolve paint ownership from that
     * model's bank, just as we resolve its mesh and native texture palette. */
    int paintCar = -1;
    if (assetSet == RAGE_RENDER_ASSET_MODEL_BANK && asset >= 10 &&
        asset < 10 + CAR_MODEL_VARIANT_COUNT * 2 && !(asset & 1)) {
        unsigned variant = (asset - 10) / 2;
        for (int car = 0; car < GAME_CAR_COUNT; ++car) {
            unsigned end = car + 1 < GAME_CAR_COUNT
                ? g_CarModelBaseIndex[car + 1] : CAR_MODEL_VARIANT_COUNT;
            if (variant >= g_CarModelBaseIndex[car] && variant < end) {
                paintCar = car;
                break;
            }
        }
    }
    if (assetSet == RAGE_RENDER_ASSET_MODEL_BANK &&
        entity == RAGE_PLAYER_CAR_ENTITY &&
        g_CarTable != NULL && paintCar >= 0 && paintCar < 10) {
        const CarEntry *entry = &g_CarTable[paintCar];
        if (entry->paintColor1 < RAGE_CAR_PAINT_COLOR_COUNT &&
            entry->paintColor2 < RAGE_CAR_PAINT_COLOR_COUNT) {
            instance.hasCarPaint = 1;
            instance.carPaintColor1 = entry->paintColor1;
            instance.carPaintColor2 = entry->paintColor2;
        }
    }
    if(!studio && entity==RAGE_PLAYER_CAR_ENTITY && paintCar>=0){
        if(part==0 && g_SceneId==GAME_SCENE_MENU && PortMenuConsoleSection()==1 && g_CarSwapToIndex<0 &&
           (g_RaceSession.kind!=RACE_SESSION_CUSTOM || g_RaceSession.model==paintCar)){
            MainMenuRememberCar((MainMenuCar){asset,PortGarageMakerName(paintCar),g_CarNames[paintCar],
                instance.hasCarPaint?instance.carPaintColor1:-1,instance.hasCarPaint?instance.carPaintColor2:-1});
        }else if(g_SceneId==GAME_SCENE_FRONTEND){
            const MainMenuCar *display=MainMenuDisplayCar();
            if(display->bodyColour!=TITLE_CAR_USE_GARAGE_PAINT)
                instance.hasCarPaint=display->bodyColour>=0;
            if(display->bodyColour>=0){
                instance.carPaintColor1=display->bodyColour;
                instance.carPaintColor2=display->accentColour;
            }
        }
    }
    if (assetSet == RAGE_RENDER_ASSET_TRACK_MODEL_BANK_1)
        instance.materialVariant =
            TrackCarMaterialVariant(paletteOffset);
    else if (assetSet != RAGE_RENDER_ASSET_MODEL_BANK)
        instance.materialVariant = (uint8_t)(g_TrackTexturePageWanted != 0);
    instance.pass = mirror_pass ? RAGE_RENDER_PASS_MIRROR : RAGE_RENDER_PASS_MAIN;
    /* Cars are depth-cued like every other polygon on the PS1. */
    instance.flags = RAGE_RENDER_INSTANCE_ENABLE_LIGHTING |
                     RAGE_RENDER_INSTANCE_ENABLE_FOG;
    if (lampsOnly)
        instance.flags |= RAGE_RENDER_INSTANCE_LAMPS_ONLY;
    instance.environmentLight = environmentLight;
    instance.transform.position.x = psPosition.x;
    instance.transform.position.y = -psPosition.y;
    instance.transform.position.z = -psPosition.z;
    /* SetGteObjectMatrix translates game-world offsets by four before adding
     * model vertices. Imported vertices therefore need the reciprocal scale
     * when positions remain in semantic game-world units. */
    instance.transform.scale.x = instance.transform.scale.y =
        instance.transform.scale.z = 0.25f;
    instance.transform.orientation = SceneQuaternionFromPsx(rotation);
    instance.transform.hasOrientation = 1;
    if(studio){
        instance.previousTransform=instance.transform;
        instance.flags &= ~RAGE_RENDER_INSTANCE_ENABLE_FOG;
        instance.hasCarPaint=0;
        RenderWorldSubmitMesh(studio,&instance);
        return;
    }
    if (s_havePreviousCars[entity][part])
        instance.previousTransform = s_previousCars[entity][part];
    else {
        instance.previousTransform = instance.transform;
        s_havePreviousCars[entity][part] = 1;
    }
    s_previousCars[entity][part] = instance.transform;
    RenderWorldSubmitMesh(GameRenderWorldMutable(), &instance);
}

void GameRenderWorldBeginFrame(uint64_t frame) {
    s_haveSkyGrid[0] = 0;
    s_haveSkyGrid[1] = 0;
    if (!s_initialized) {
        for (int i = 0; i < 3; ++i)
            RenderWorldInit(&s_worlds[i], s_instances[i],
                RAGE_GAME_RENDER_WORLD_MAX_INSTANCES);
        s_initialized = 1;
    }
    if (s_verifyPublication < 0)
        s_verifyPublication = getenv("RAGE_VERIFY_WORLD_PUBLICATION") != NULL;
    if (s_verifyPublication) {
        s_publishedHash = WorldPublicationHash(&s_worlds[s_publishedWorld]);
        s_previousHash = WorldPublicationHash(&s_worlds[s_previousWorld]);
    }
    if (s_publishedCount) {
        /* Copy completed metadata, not the contents from a reused older slot.
         * Instance storage remains private to the building world. */
        *GameRenderWorldMutable() = s_worlds[s_publishedWorld];
        GameRenderWorldMutable()->instances = s_instances[s_buildingIndex];
    }
    RenderWorldBeginFrame(GameRenderWorldMutable(), frame);
    if (!GameSceneUsesRaceWorld()) {
        s_playerRide.valid = 0;
        GameRenderWorldClearInactiveScene();
    }
    s_buildingWorld = 1;
}

static void PublishCarLights(void) {
    RenderWorld *world = GameRenderWorldMutable();
    const RenderWorld *previous = GameRenderWorldCurrent();
    CarLightsSetEnabled(PortActiveConfig()->carLights);
    if (!GameSceneUsesRaceWorld()) return;
    float daylight = CarLightDaylight(world->camera.skyTopColor,
                                      world->camera.skyHorizonColor);
    float seconds = g_RacePaused ? 0.0f : 1.0f / (float)TimingBaseHz();
    for (uint32_t i = 0; i < world->instanceCount; ++i) {
        RenderMeshInstance *body = &world->instances[i];
        if (body->component != 0 || body->entity >= RAGE_CAR_ENTITY_COUNT ||
            (body->assetSet != RAGE_RENDER_ASSET_MODEL_BANK &&
             body->assetSet != RAGE_RENDER_ASSET_TRACK_MODEL_BANK_1)) continue;
        if (previous) {
            for (uint32_t j = 0; j < previous->instanceCount; ++j) {
                const RenderMeshInstance *old = &previous->instances[j];
                if (old->entity == body->entity && old->component == 0 &&
                    old->assetKey == body->assetKey &&
                    old->assetSet == body->assetSet && old->pass == body->pass) {
                    body->lamps = old->lamps;
                    break;
                }
            }
        }
        const GameCarRuntime *car = body->entity == RAGE_PLAYER_CAR_ENTITY
            ? AsRivalCar(&g_PlayerCar) : &g_Cars[body->entity];
        TrackZoneEffect zone = GetTrackZoneEffect(car->trackProgress);
        UpdateCarLights(&body->lamps, daylight,
                       TrackZoneDaylight(zone.blend),
                       car->brakeInput > 0, seconds);
    }
}

void GameRenderWorldEndFrame(void) {
    if (!s_initialized || !s_buildingWorld) return;
    PublishCarLights();
if(s_verifyPublication&&(g_SceneId==12||g_SceneId==17)&&!RaceHasRivals()){
    const RenderWorld *world=GameRenderWorldMutable();
    for(uint32_t i=0;i<world->instanceCount;i++)if(world->instances[i].pass==RAGE_RENDER_PASS_MAIN&&world->instances[i].assetSet==RAGE_RENDER_ASSET_TRACK_MODEL_BANK_1){
        fprintf(stderr,"race-traffic verify=FAILED no-rivals scene=%d\n",g_SceneId);abort();
    }
    if(world->frame%128==0)fprintf(stderr,"race-traffic verify=match rivals=0 scene=%d frame=%llu\n",g_SceneId,(unsigned long long)world->frame);
}
    if (s_verifyPublication) {
        if (s_publishedHash != WorldPublicationHash(&s_worlds[s_publishedWorld]) ||
            s_previousHash != WorldPublicationHash(&s_worlds[s_previousWorld])) {
            fprintf(stderr, "world-publication verify=MISMATCH\n");
            abort();
        }
        if (g_SceneId == 12 && GameRenderWorldMutable()->frame % 128 == 0)
            fprintf(stderr, "world-publication verify=match frame=%llu\n",
                (unsigned long long)GameRenderWorldMutable()->frame);
    }
    int retired = s_previousWorld;
    s_previousWorld = s_publishedWorld;
    s_publishedWorld = s_buildingIndex;
    s_buildingIndex = retired;
    if (s_publishedCount < 2) ++s_publishedCount;
    s_buildingWorld = 0;
}

static RenderCamera GameRenderWorldBuildCamera(
    int32_t x, int32_t y, int32_t z, int32_t pitch, int32_t yaw, int32_t roll,
    float verticalFovDegrees, int rearFacing) {
    RenderCamera camera;
    RageSceneMat3 view;
    GameSkyGridLayout skyGrid;

    memset(&camera, 0, sizeof(camera));
    camera.transform.position.x = (float)x;
    camera.transform.position.y = -(float)y;
    camera.transform.position.z = -(float)z;
    /* SetCameraRotMatrix publishes a view matrix: Rz(roll)*Rx(pitch)*Ry(yaw).
     * Scene data needs the inverse as a camera pose. Converting the actual
     * matrix is unambiguous and avoids angle-sign heuristics around 180°. */
    view = SceneMat3Multiply(
        SceneMat3Multiply(SceneRotationZ(roll), SceneRotationX(pitch)),
        SceneRotationY(yaw));
    if (rearFacing) {
        /* A mirror camera turns in its own local space. Adding 180 degrees
         * to world yaw gives the wrong direction once the car is pitched or
         * rolled; pre-rotate the view basis like an attached camera rig. */
        view = SceneMat3Multiply(SceneRotationY(0x800), view);
    }
    {
        RageSceneMat3 converted;
        RenderConvertPsxMatrix(view.m, converted.m);
        camera.transform.orientation = SceneQuaternion(
            SceneMat3Transpose(converted));
    }
    camera.transform.hasOrientation = 1;
    camera.transform.rotation.x = -AngleToDegrees(pitch);
    camera.transform.rotation.y = -AngleToDegrees(yaw);
    camera.transform.rotation.z = -AngleToDegrees(roll);
    camera.transform.scale.x = 1.0f;
    camera.transform.scale.y = 1.0f;
    camera.transform.scale.z = 1.0f;
    camera.verticalFovDegrees = verticalFovDegrees;
    /* The R4 scenery stacks signs and paint at sub-unit distances. A 25 cm
     * near plane retains depth precision at the far end of its straights. */
    camera.nearPlane = GameSceneUsesRaceWorld() && TrackDataAssetKey() == 136 ? 8.0f : 1.0f;
    /* Race geometry uses the verified scene-depth limit together with the
     * authored region masks. Non-race presentation retains its stage range. */
    camera.farPlane = (float)RuntimeConfigInt(
        "diagnostics.native_far_plane",
        GameSceneUsesRaceWorld() ? 16384 : 262144, 1024, 262144);
    GameRenderWorldEnvironmentColor(ENV_FOG, &camera.fogColor);
    /* Convert the authored environment palette into semantic sky bands. The
     * native backend owns their projection; it never replays DrawSkyBackground
     * packets or depends on an ordering-table bucket. */
    /*
     * The gradient runs slot 1 overhead, through 2, to slot 3 at the skyline,
     * and slot 4 is the dark band below it. Read off a marker whose palette
     * was saved with it: slot 2 is 0,72,136 and slot 3 is 96,136,184, and
     * the classic renderer's own pixels walk between exactly those two
     * across the visible sky.
     */
    GameRenderWorldEnvironmentColor(ENV_SKY_TOP, &camera.skyTopColor);
    GameRenderWorldEnvironmentColor(ENV_SKY_MIDDLE, &camera.skyColor);
    GameRenderWorldEnvironmentColor(ENV_SKY_HORIZON, &camera.skyHorizonColor);
    GameRenderWorldEnvironmentColor(ENV_SKY_BOTTOM, &camera.skyBottomColor);
    camera.skyAssetKey = PortRaceEnvironmentSkyAssetKey(TrackDataAssetKey());
    camera.skyCloudRow = (uint32_t)g_SkyRowBase;
    RageSkyCapturePanoramaLayout(&camera.skyLayout, g_SkyTileMap, g_SkyRowBase);
    camera.hasSkyLayout = 1;
    if (s_haveSkyGrid[rearFacing != 0]) {
        skyGrid = s_skyGrid[rearFacing != 0];
    } else {
        MeasureSkyGridLayout(y, pitch, yaw, roll, g_RenderState.pass.orderingFlag,
                             g_MirrorMode, &skyGrid);
    }
    camera.skyGridOrigin.x = skyGrid.panelXFixed * (1.0f / 256.0f);
    camera.skyGridOrigin.y = skyGrid.panelYFixed * (1.0f / 256.0f);
    camera.skyGridOrigin.z = skyGrid.lowerPanelXFixed * (1.0f / 256.0f);
    camera.skyGridColumn.x = skyGrid.columnStepX * (1.0f / 256.0f);
    camera.skyGridColumn.y = skyGrid.columnStepY * (1.0f / 256.0f);
    camera.skyGridColumn.z = (float)skyGrid.textureColumn;
    camera.skyGridRow.x = skyGrid.rowStepX * (1.0f / 256.0f);
    camera.skyGridRow.y = skyGrid.rowStepY * (1.0f / 256.0f);
    camera.skyGridRow.z = skyGrid.lowerPanelYFixed * (1.0f / 256.0f);
    /* Course geometry is stored in GTE units while Render World uses the
     * game's world units (four GTE units each). SetFogNear reaches full fog
     * at five times its authored near distance. */
    camera.fogNear = (float)g_FogNear * 0.25f;
    camera.fogFar = camera.fogNear * 5.0f;
    return camera;
}

void GameRenderWorldSetSkyGrid(const GameSkyGridLayout *layout,
                               int mirrorPass) {
    int index = mirrorPass != 0;
    if (layout == NULL) return;
    s_skyGrid[index] = *layout;
    s_haveSkyGrid[index] = 1;
}

void GameRenderWorldBeginSkyPackets(void) { CaptureSkyBegin(); }

void GameRenderWorldEndSkyPackets(void) { CaptureSkyEnd(); }

/* Authoring-only view: orbit a measured renderer-space material location.
 * This never moves the car or changes its road/physics height. */
static void ApplyReviewCamera(RenderCamera *camera) {
    if (!GameSceneUsesRaceWorld()) return;
    if (s_reviewCameraState < 0) {
        static const char *const keys[] = {
            "diagnostics.review_target_x", "diagnostics.review_target_y",
            "diagnostics.review_target_z", "diagnostics.review_distance",
            "diagnostics.review_azimuth", "diagnostics.review_elevation"
        };
        const int minimum[] = {-262144, -262144, -262144, 1, -360, -89};
        const int maximum[] = {262144, 262144, 262144, 65536, 360, 89};
        int values[6];
        s_reviewCameraState = 0;
        if (!RuntimeConfigEnabled("diagnostics.review_camera")) return;
        for (unsigned i = 0; i < 6; ++i) {
            const char *value = RuntimeConfigGet(keys[i]);
            if (!value || !RuntimeParseInt(value, 0, minimum[i], maximum[i], &values[i])) {
                fprintf(stderr, "rage-port: review camera ignored: invalid or missing %s\n", keys[i]);
                return;
            }
        }
        RenderStage stage;
        RenderCamera review;
        RenderStageDefaults(&stage);
        stage.target = (Vec3){(float)values[0], (float)values[1], (float)values[2]};
        stage.distance = (float)values[3];
        stage.azimuthDegrees = (float)values[4];
        stage.elevationDegrees = (float)values[5];
        s_reviewStage = stage;
        s_reviewRival = RuntimeConfigInt("diagnostics.review_rival", -1,
                                        -1, RACE_CAR_SLOT_COUNT - 1);
        s_reviewOrbitSpeed = RuntimeConfigInt("diagnostics.review_orbit_speed",
                                             0, -180, 180);
        RenderStageCamera(&stage, &review);
        s_reviewCameraTransform = review.transform;
        s_reviewCameraState = 1;
        fprintf(stderr, "review-camera: {\"target\":[%d,%d,%d],\"distance\":%d,"
            "\"azimuth\":%d,\"elevation\":%d,\"position\":[%.2f,%.2f,%.2f]}\n",
            values[0], values[1], values[2], values[3], values[4], values[5],
            review.transform.position.x, review.transform.position.y, review.transform.position.z);
    }
    if (s_reviewCameraState == 1 && s_reviewRival >= 0) {
        const GameCarRuntime *car = &g_Cars[s_reviewRival];
        if (!RaceHasRivals() || car->activeFlag == -1 || !car->aiEnabled ||
            !g_TrackRenderTable) return;
        int model = g_CarModelByCourse[SeriesCourseIndex()][car->modelIndex];
        RageSceneMat3 rotation = SceneMat3Multiply(
            SceneMat3Multiply(SceneRotationY(0x800 - car->bodyYaw),
                              SceneRotationX(car->bodyPitch)),
            SceneRotationZ(car->bodyRoll));
        /* Imported vertices are quarter-scale. Aim between the axles, then
         * orbit relative to the actual AI car's heading, not the player. */
        /* Convert local native Y/Z to PS1 axes before rotation, then convert
         * the resulting world vector back below (C * rotation * C). */
        Vec3 center = SceneRotatePoint(rotation, 0, -10, -45);
        Vec3 forward = SceneRotatePoint(rotation, 0, 0, -1);
        RenderStage stage = s_reviewStage;
        RenderCamera review;
        stage.target = (Vec3){car->x + center.x,
            -(RenderClampCarToGround(car->y, car->modelY) -
              g_TrackRenderTable->models[model].horizon + center.y),
            -(car->z + center.z)};
        stage.azimuthDegrees += atan2f(forward.x, -forward.z) *
                                 (180.0f / 3.14159265358979323846f);
        if (g_SceneTimer > 300)
            stage.azimuthDegrees += (float)(g_SceneTimer - 300) *
                (float)s_reviewOrbitSpeed / (float)TimingBaseHz();
        RenderStageCamera(&stage, &review);
        camera->transform = review.transform;
        uint64_t frame = GameRenderWorldMutable()->frame;
        if (g_SceneTimer >= 300 && g_SceneTimer % 60 == 20 &&
            s_reviewTraceFrame != frame) {
            s_reviewTraceFrame = frame;
            fprintf(stderr, "review-rival frame=%llu timer=%d slot=%d bank=%u "
                "model=%d position=%d,%d,%d speed=%d steering=%d wheel=%d "
                "targetSpeed=%d accelerationStep=%d accelerationLimit=%d\n",
                (unsigned long long)frame, g_SceneTimer, s_reviewRival,
                TrackDataAssetKey(), model, car->x, car->y, car->z,
                car->speed, car->steeringAngle, car->wheelRotation,
                car->targetSpeed, car->accelerationStep, car->accelerationLimit);
        }
    } else if (s_reviewCameraState == 1) {
        camera->transform = s_reviewCameraTransform;
    }
}

void GameRenderWorldSetCamera(int32_t x, int32_t y, int32_t z,
                                  int32_t pitch, int32_t yaw, int32_t roll) {
    RenderCamera camera;
    RenderDirectionalLight light;

    if (!s_initialized) return;
    /* PAL's 320x240 active viewport with geom screen 320: 41.112°. */
    camera = GameRenderWorldBuildCamera(x, y, z, pitch, yaw, roll,
                                            41.112f, 0);
    if (s_playerRide.valid && (g_Camera.mode == CAMERA_VIEW_CAR || g_Camera.mode == CAMERA_VIEW_CHASE))
        camera.transform.position.y -= s_playerRide.contactFraction +
            (g_Camera.mode == CAMERA_VIEW_CHASE ? 1.0f : 0.5f) * s_playerRide.heave.offset;
    ApplyReviewCamera(&camera);
    RenderDirectionalLightFromSky(&camera, &light);
    RenderWorldSetDirectionalLight(GameRenderWorldMutable(), &light);
    RenderWorldSetCamera(GameRenderWorldMutable(), &camera);
}

static void SubmitTitleCar(void);

static void FrameGarageCar(const RenderWorld *world, RenderStage *stage) {
    stage->distance = 175.0f;
    stage->target.y = 12.0f;
    for (uint32_t i = 0; i < world->instanceCount; ++i) {
        const RenderMeshInstance *body = &world->instances[i];
        if (body->entity != RAGE_PLAYER_CAR_ENTITY || body->component != 0 ||
            body->pass != RAGE_RENDER_PASS_MAIN) continue;
        const RageRuntimeMesh *mesh = ModernAssetsResidentMeshLookup(NULL, body);
        if (!mesh || !mesh->bounds || body->mesh >= mesh->meshCount) return;
        const RageRuntimeMeshBounds *bounds = &mesh->bounds[body->mesh];
        if (!bounds->valid || bounds->radius <= 0.0f) return;
        /* Aim at the visible body even when its origin is at an axle. */
        RenderInstanceTransform basis = RenderPrepareInstanceTransform(&body->transform);
        Vec3 localCenter = {bounds->center[0], bounds->center[1], bounds->center[2]};
        float radius = bounds->radius * body->transform.scale.y;
        stage->distance = 2.45f * radius;
        stage->target = RenderTransformInstancePoint(&basis, localCenter);
        stage->target.y -= 0.10f * radius;
        return;
    }
}

/* Keep the authored framing, but settle the fractional vertical displacement
 * left by the integer orbit arm and its independently rounded pitch. */
static void SettleChaseFraming(RenderCamera *camera) {
    if (!s_playerRide.valid || g_Camera.mode != CAMERA_VIEW_CHASE ||
        g_Camera.previousMode != TRACK_CAMERA_CHASE || s_reviewCameraState == 1) {
        s_playerRide.chaseValid = 0;
        return;
    }
    Vec3 axle = {s_playerRide.x, -s_playerRide.y, -s_playerRide.z};
    /* Filter the integer orbit arm relative to the moving axle. A two-sample
     * filter costs half a physics tick of orbit lag and no longitudinal lag. */
    RenderTransform arm = camera->transform;
    arm.position.x -= axle.x;
    arm.position.y -= axle.y;
    arm.position.z -= axle.z;
    if (s_playerRide.chaseValid && s_playerRide.chasePreset == g_Camera.chasePreset) {
        RenderInterpolateTransform(&s_playerRide.previousArm, &arm, 0.5f, &camera->transform);
        camera->transform.position.x += axle.x;
        camera->transform.position.y += axle.y;
        camera->transform.position.z += axle.z;
    }
    s_playerRide.previousArm = arm;
    RenderViewTransform basis = RenderPrepareView(camera);
    Vec3 view;
    RenderWorldToViewPrepared(&basis, &axle, &view);
    if (view.z >= -1 || basis.mode != 1) {
        s_playerRide.chaseValid = 0;
        return;
    }
    float depth = -view.z;
    float elevation = view.y / depth;
    float shift = 0;
    if (s_playerRide.chaseValid && s_playerRide.chasePreset == g_Camera.chasePreset) {
        float delta = (elevation - s_playerRide.chaseElevation) * depth;
        if (fabsf(delta) < 12.0f) {
            float dt = 1.0f / SimRaceFrameHz();
            shift = fminf(3.0f, fmaxf(-3.0f, delta * (g_RacePaused ? 1.0f : expf(-dt / 0.12f))));
        }
    }
    camera->transform.position.x += basis.matrix[1][0] * shift;
    camera->transform.position.y += basis.matrix[1][1] * shift;
    camera->transform.position.z += basis.matrix[1][2] * shift;
    s_playerRide.chaseElevation = elevation - shift / depth;
    s_playerRide.chasePreset = g_Camera.chasePreset;
    s_playerRide.chaseValid = 1;
}

void GameRenderWorldPublishCurrentCamera(void) {
    RenderCamera mirrorCamera;
    int mirrorActive;

    /* A scene transition can happen during dispatch, after BeginFrame saw the
     * race scene. Clear the publication again here so the transition frame
     * cannot present its stale 3D world. */
    if (!GameSceneUsesRaceWorld()) {
        RenderWorld *world = GameRenderWorldMutable();
        int title = g_SceneId == GAME_SCENE_FRONTEND && PortMainMenuState().active;
        int result = ResultStudioScene(g_SceneId);
        if (result) {
            GameCarRuntime displayCar = {0};
            GameRenderWorldClearInactiveScene();
            GameRenderWorldSubmitPlayerCar(&displayCar, 0, 0);
        } else if (title) SubmitTitleCar();
        if (world->instanceCount && (title || result || (g_SceneId == GAME_SCENE_MENU && g_CarModelAsset))) {
            /* The showroom publishes the same multipart car and asset key as
             * the race. Centre its rotating body, never the stale race camera. */
            RenderStage stage;
            RenderStageDefaults(&stage);
            /* A fixed stage must not orbit with the car's rear-axle origin. */
            stage.target = (Vec3){0, 19, 0};
            stage.distance = result ? 200 : 177;
            if (title) {
                FrameGarageCar(world, &stage);
                stage.distance *= 0.95f;
            }
            if(g_SceneId==GAME_SCENE_MENU){
                int section=PortMenuConsoleSection();
                int screen=MenuRuntimeCurrent()->activeScreen;
                if(section==1 || section==2 || screen==MENU_SCREEN_CUSTOMIZE ||
                        screen==MENU_SCREEN_CAR_SHOP || screen==MENU_SCREEN_ENGINEER_SHOP){
                    FrameGarageCar(world, &stage);
                    if(section==1){
                        /* Frame the selected car just above the model cards. */
                        stage.target.y-=stage.distance*.023f;
                        stage.distance*=0.85f;
                    }
                }
            }
            float preview[4];
            if(PortMenuConsolePreview(preview)&&preview[3]>0){
                /* Keep projected bumpers inside the feathered edges of narrow drawers. */
                float framing=1.9f/(preview[2]/preview[3]);
                if(framing>1)stage.distance*=framing;
            }
            /* Retain the stage while a drawer reframes it. New navigation
             * retargets this camera without delaying input or asset swaps. */
            static float menuDistance;static Uint64 menuCameraAt;
            Uint64 now=SDL_GetTicks();
            if(!menuCameraAt||stage.distance>menuDistance||now-menuCameraAt>500||MenuMotionReduced(RuntimeConfigEnabled("ui.reduced_motion")))menuDistance=stage.distance;
            else {float tau=PortFastMenusEnabled()?35.0f:70.0f;menuDistance+=(stage.distance-menuDistance)*(1-expf(-(float)(now-menuCameraAt)/tau));}
            menuCameraAt=now;stage.distance=menuDistance;
            stage.azimuthDegrees = 225;
            stage.elevationDegrees = 16;
            RenderCamera camera;
            RenderStageCamera(&stage, &camera);
            camera.skyTopColor=(Vec3){.84f,.89f,.96f};
            camera.skyHorizonColor=(Vec3){.62f,.69f,.76f};
            camera.skyBottomColor=(Vec3){.20f,.22f,.25f};
            RenderWorldSetCamera(world,&camera);
            world->light = (RenderDirectionalLight){
                .direction = {-.32f,.81f,-.49f},
                .ambientColor = {.65f,.66f,.69f},
                .diffuseColor = {.56f,.51f,.44f}};
            if(title){
                /* Warm key on the paint, neutral fill on the shaded side. */
                world->light.diffuseColor=(Vec3){.87f,.60f,.45f};
            }
            for (uint32_t i=0;i<world->instanceCount;i++)
                world->instances[i].flags &= ~RAGE_RENDER_INSTANCE_ENABLE_FOG;
            return;
        }
        GameRenderWorldClearInactiveScene();
        return;
    }
    SamplePlayerRide();
    GameRenderWorldSetCamera(g_Camera.view.x, g_Camera.view.y,
                                 g_Camera.view.z, g_Camera.view.angleX,
                                 g_Camera.view.angleY,
                                 g_Camera.view.angleZ);
    SettleChaseFraming(&GameRenderWorldMutable()->camera);
    GameRenderWorldMutable()->camera.inCarView =
        g_RacePhase == RACE_PHASE_ACTIVE && g_Camera.mode == CAMERA_VIEW_CAR &&
        s_reviewCameraState != 1;
    /* A car mirror is a second scene camera, not a recreation of the PS1
     * mirror pass. A 20 degree vertical FOV on the wide mirror target gives
     * a useful rearward field of view without the old projection distortion. */
    mirrorCamera = GameRenderWorldBuildCamera(
        g_Camera.view.x, g_Camera.view.y, g_Camera.view.z,
        g_Camera.view.angleX, g_Camera.view.angleY,
        g_Camera.view.angleZ, 20.0f, 1);
    /* The tiny, wide mirror loses useful silhouettes when it reaches the
     * main view's full fog distance. It already consumes the complete native
     * scene, so extend only its semantic fog range rather than reviving the
     * PS1 mirror visibility list. */
    if (s_playerRide.valid && g_Camera.mode == CAMERA_VIEW_CAR)
        mirrorCamera.transform.position.y -= s_playerRide.contactFraction + 0.5f * s_playerRide.heave.offset;
    mirrorCamera.fogNear *= 2.0f;
    mirrorCamera.fogFar *= 2.0f;
    mirrorActive = s_reviewCameraState != 1 &&
                   g_MirrorUnlocked != 0 && g_RenderState.mirror.enabled != 0 &&
                   g_Camera.mode == CAMERA_VIEW_CAR &&
                   g_GrandPrixMode != 0 &&
                   g_RacePhase == RACE_PHASE_ACTIVE;
    RenderWorldSetMirrorCamera(GameRenderWorldMutable(), &mirrorCamera,
                                   mirrorActive, (float)g_MirrorPanelY);
}

static void GameRenderWorldSubmitCourseTransform(
    uint32_t entity, int32_t mesh, int32_t x, int32_t y, int32_t z,
    RageSceneMat3 rotation, int fogged, int mirror_pass,
    int cullBackfaces, int depthOverlay, float depthBias,
    uint8_t paletteOffset, uint32_t extraFlags) {
    RenderMeshInstance instance;

    if (!s_initialized || mesh < 0) return;
    memset(&instance, 0, sizeof(instance));
    instance.entity = entity;
    instance.mesh = (uint32_t)mesh;
    instance.assetSet = RAGE_RENDER_ASSET_COURSE;
    instance.assetKey = TrackDataAssetKey();
    instance.material = 0;
    instance.materialVariant =
        (uint8_t)(((g_TrackTexturePageWanted != 0) ? 4u : 0u) +
                  (paletteOffset & 3u));
    instance.textureScrollU = (uint8_t)(g_AnimTimer & 0x7F);
    instance.depthBias = depthBias;
    instance.pass = mirror_pass ? RAGE_RENDER_PASS_MIRROR : RAGE_RENDER_PASS_MAIN;
    instance.transform.position.x =
        (float)CourseCoordinateNearReference(x, g_Camera.view.x);
    instance.transform.position.y =
        -(float)CourseCoordinateNearReference(y, g_Camera.view.y);
    instance.transform.position.z =
        -(float)CourseCoordinateNearReference(z, g_Camera.view.z);
    instance.transform.orientation = SceneQuaternionFromPsx(rotation);
    instance.transform.hasOrientation = 1;
    instance.transform.scale.x = 0.25f;
    instance.transform.scale.y = 0.25f;
    instance.transform.scale.z = 0.25f;
    instance.flags = RAGE_RENDER_INSTANCE_ENABLE_FRUSTUM_CULL |
                     RAGE_RENDER_INSTANCE_FLAT_SHADED;
    /* Animated screen art is emissive/unlit. Its structural backing and
     * ordinary course scenery participate in native scene lighting. */
    if (!depthOverlay)
        instance.flags |= RAGE_RENDER_INSTANCE_ENABLE_LIGHTING;
    instance.lightInfluence = depthOverlay ? 0.0f : 0.65f;
    if (fogged) instance.flags |= RAGE_RENDER_INSTANCE_ENABLE_FOG;
    if (cullBackfaces)
        instance.flags |= RAGE_RENDER_INSTANCE_CULL_BACKFACES;
    if (depthOverlay)
        instance.flags |= RAGE_RENDER_INSTANCE_DEPTH_DECAL;
    instance.flags |= extraFlags;
    instance.previousTransform = instance.transform;
    RenderWorldSubmitMesh(GameRenderWorldMutable(), &instance);
}

void GameRenderWorldSubmitCourseObject(uint32_t entity, int32_t mesh,
                                           int32_t x, int32_t y, int32_t z,
                                           int32_t yaw, int fogged,
                                           int mirror_pass) {
    GameRenderWorldSubmitCourseTransform(
        0x10000u + entity, mesh, x, y, z, SceneRotationY(yaw), fogged,
        mirror_pass, 1, 0, 0.0f, 0, 0);
}

static void GameRenderWorldSubmitDynamicCourseObjectInternal(
    uint32_t entity, int32_t mesh, int32_t x, int32_t y, int32_t z,
    const int16_t rotation[3][3], int fogged, int mirror_pass,
    int cullBackfaces, int depthOverlay, float depthBias) {
    RageSceneMat3 matrix;
    RenderWorld *world;
    uint32_t semanticEntity = 0x30000u + entity;
    int row, column;
    if (rotation == NULL) return;
    world = GameRenderWorldMutable();
    /* Legacy draws visit dynamic scenery once per camera. Render World owns
     * scene objects rather than camera submissions, so retain the first
     * world-space record and do not draw two nearly identical copies in the
     * native main and rear-camera passes. Main is submitted before mirror;
     * a mirror-only object is still retained when it is behind the car. */
    for (uint32_t index = 0; index < world->instanceCount; index++) {
        const RenderMeshInstance *existing = &world->instances[index];
        if (existing->entity == semanticEntity &&
            existing->assetSet == RAGE_RENDER_ASSET_COURSE) return;
    }
    for (row = 0; row < 3; row++)
        for (column = 0; column < 3; column++)
            matrix.m[row][column] =
                (float)rotation[row][column] * (1.0f / 4096.0f);
    /* Animated screen layers are authored as flat quads and are visible from
     * both replay directions. The native GPU already handles their support
     * surface with a depth buffer; applying the course-object winding test
     * removes the entire image while leaving the black screen frame. */
    GameRenderWorldSubmitCourseTransform(
        semanticEntity, mesh, x, y, z, matrix, fogged, mirror_pass,
        cullBackfaces,
        depthOverlay, depthBias,
        (uint8_t)((g_RenderState.geometry.envMode4 >> 16) & 3), 0);
}

void GameRenderWorldSubmitDynamicCourseObject(
    uint32_t entity, int32_t mesh, int32_t x, int32_t y, int32_t z,
    const int16_t rotation[3][3], int fogged, int mirror_pass) {
    GameRenderWorldSubmitDynamicCourseObjectInternal(
        entity, mesh, x, y, z, rotation, fogged, mirror_pass, 1, 0, 0.0f);
}

void GameRenderWorldSubmitStartGridScenery(
    uint32_t entity, int32_t mesh, int32_t x, int32_t y, int32_t z,
    const int16_t rotation[3][3], int fogged, int mirror_pass) {
    GameRenderWorldSubmitDynamicCourseObjectInternal(
        entity, mesh, x, y, z, rotation, fogged, mirror_pass, 1, 0,
        START_GRID_DEPTH_BIAS);
}

void GameRenderWorldSubmitDynamicCourseOverlay(
    uint32_t entity, int32_t mesh, int32_t x, int32_t y, int32_t z,
    const int16_t rotation[3][3], int fogged, int mirror_pass) {
    GameRenderWorldSubmitDynamicCourseObjectInternal(
        entity, mesh, x, y, z, rotation, fogged, mirror_pass, 0, 1, 0.0f);
}

static void SubmitTerrainCell(uint32_t grid_x, uint32_t grid_z,
                              int32_t mesh, int mirror_pass, int shadowOnly) {
    RenderMeshInstance instance;

    if (!s_initialized || mesh < 0) return;
    memset(&instance, 0, sizeof(instance));
    instance.entity = 0x20000u + grid_z * 32u + grid_x;
    instance.mesh = (uint32_t)mesh;
    instance.assetSet = RAGE_RENDER_ASSET_TERRAIN;
    instance.assetKey = TrackDataAssetKey();
    instance.material = 0;
    instance.materialVariant =
        (uint8_t)(((g_TrackTexturePageWanted != 0) ? 2u : 0u) +
                  (g_IsEnvironmentMode4 ? 1u : 0u));
    instance.pass = mirror_pass ? RAGE_RENDER_PASS_MIRROR : RAGE_RENDER_PASS_MAIN;
    /* Terrain vertices and their 8192-unit cell pitch are GTE units (four
     * per game-world unit). `grid_z` is the game's sy, even though the source
     * grid stores it in row 31-sy. Convert it once into the common scene
     * coordinate system, then let the normal mesh-bound frustum culler select
     * visible cells instead of submitting all 1024 authored cells. */
    instance.transform.position.x = (float)(grid_x * 2048u + 1024u);
    instance.transform.position.z = -(float)(grid_z * 2048u + 1024u);
    instance.transform.scale.x = 0.25f;
    instance.transform.scale.y = 0.25f;
    instance.transform.scale.z = 0.25f;
    /* The PS1 depth-cues every course polygon toward the environment's far
     * colour, road and surroundings included. Without the flag the native
     * terrain never fogged and only a few scenery models did. */
    instance.flags = RAGE_RENDER_INSTANCE_ENABLE_FRUSTUM_CULL |
                     RAGE_RENDER_INSTANCE_ENABLE_LIGHTING |
                     RAGE_RENDER_INSTANCE_FLAT_SHADED |
                     RAGE_RENDER_INSTANCE_ENABLE_FOG;
    instance.lightInfluence = 0.65f;
    if (g_IsEnvironmentMode4)
        instance.flags |= RAGE_RENDER_INSTANCE_ENVIRONMENT_MODE_4;
    if (shadowOnly)
        instance.flags |= RAGE_RENDER_INSTANCE_SHADOW_ONLY;
    instance.previousTransform = instance.transform;
    RenderWorldSubmitMesh(GameRenderWorldMutable(), &instance);
}

void GameRenderWorldSubmitTerrainCell(uint32_t grid_x, uint32_t grid_z,
                                      int32_t mesh, int mirror_pass) {
    SubmitTerrainCell(grid_x, grid_z, mesh, mirror_pass, 0);
}

/* The original per-region masks change with camera position and retain the
 * long straight without exposing unrelated sections above nearby scenery.
 * Main and mirror share a camera region; heading does not affect these masks. */
static int NativeRegionAllowsCell(int32_t cellX, int32_t cellZ) {
    _Static_assert(TERRAIN_CELL_GRID_SIZE == 32 &&
                   TERRAIN_CELL_REGION_SHIFT == 10,
                   "native visibility must match the original table layout");
    static int enabled = -1;
    const RenderWorld *world = GameRenderWorldMutable();
    if (enabled < 0)
        enabled = RuntimeConfigGet("diagnostics.native_region_visibility") == NULL ||
                  RuntimeConfigEnabled("diagnostics.native_region_visibility");
    if (!enabled || !GameSceneUsesRaceWorld() || !world->hasCamera) return 1;
    return NativeVisibilityAllowsCell(g_TerrainCellGrid, g_CellVisibilityTable,
        world->camera.transform.position.x, -world->camera.transform.position.z,
        cellX, cellZ);
}

static uint32_t (*s_worldChunks)(uint32_t bank);
void GameRenderWorldSetTrackProvider(uint32_t (*chunks)(uint32_t bank)) {
    s_worldChunks = chunks;
}
int GameRenderWorldHasTrackModel(uint32_t bank) {
    return s_worldChunks && (TrackIsRetailWorld(bank) || (bank==136 && s_worldChunks(bank)));
}
int GameRenderWorldAddTrackModel(RenderWorld *world,uint32_t bank,int mode4) {
    if (!GameRenderWorldHasTrackModel(bank)) return 0;
    const uint32_t count = s_worldChunks(bank);
    RenderMeshInstance instance = {0};
    instance.assetKey = RAGE_WORLD_MODEL_KEY | bank;
    instance.assetSet = RAGE_RENDER_ASSET_COURSE;
    instance.transform.scale.x = instance.transform.scale.y = instance.transform.scale.z = 1;
    instance.previousTransform = instance.transform;
    instance.lightInfluence = 0.65f;
    instance.flags = RAGE_RENDER_INSTANCE_ENABLE_FRUSTUM_CULL | RAGE_RENDER_INSTANCE_ENABLE_LIGHTING |
                     RAGE_RENDER_INSTANCE_FLAT_SHADED | RAGE_RENDER_INSTANCE_ENABLE_FOG;
    if (mode4) instance.flags |= RAGE_RENDER_INSTANCE_ENVIRONMENT_MODE_4;
    for (uint32_t i=0; i<count; ++i) {
        instance.entity = 0x20000u + i;
        instance.mesh = i;
        if (!RenderWorldSubmitMesh(world,&instance)) return 0;
    }
    return count != 0;
}
void GameRenderWorldPublishTerrainGrid(void) {
    const uint32_t bank = TrackDataAssetKey();
    if (s_initialized && GameRenderWorldHasTrackModel(bank)) {
        GameRenderWorldAddTrackModel(GameRenderWorldMutable(),bank,g_IsEnvironmentMode4);
        return;
    }
    uint32_t grid_z;
    static int trace = -1;
    static uint32_t previousCells[32];
    uint32_t cells[32] = {0};

    if (!s_initialized || g_TerrainCellGrid == NULL) return;
    if (trace < 0)
        trace = RuntimeConfigEnabled("diagnostics.native_visibility_trace");
    for (grid_z = 0; grid_z < 32; grid_z++) {
        uint32_t grid_x;
        for (grid_x = 0; grid_x < 32; grid_x++) {
            int32_t mesh = g_TerrainCellGrid[((31u - grid_z) << 5) + grid_x]
                         & 0x3FF;
            int allowed = (trace || mesh != 0x3FF) &&
                          NativeRegionAllowsCell(grid_x, grid_z);
            if (trace && allowed) cells[grid_z] |= UINT32_C(1) << grid_x;
            /* Masked-out cells are not drawn, only cast shadows. */
            if (mesh != 0x3FF)
                SubmitTerrainCell(grid_x, grid_z, mesh, 0, !allowed);
        }
    }
    if (trace && memcmp(cells, previousCells, sizeof(cells))) {
        const RenderWorld *world = GameRenderWorldMutable();
        fprintf(stderr, "rage-port: visibility-change frame=%llu course=%d "
                "camera=%.0f,%.0f far=%.0f\n",
                (unsigned long long)world->frame, g_CourseIndex,
                world->camera.transform.position.x,
                -world->camera.transform.position.z, world->camera.farPlane);
        for (grid_z = 0; grid_z < 32; ++grid_z) {
            uint32_t added = cells[grid_z] & ~previousCells[grid_z];
            uint32_t removed = previousCells[grid_z] & ~cells[grid_z];
            if (added || removed)
                fprintf(stderr, "rage-port: visibility-row z=%u added=%08x removed=%08x\n",
                        grid_z, added, removed);
        }
        memcpy(previousCells, cells, sizeof(cells));
    }
}

void GameRenderWorldPublishCourseObjects(void) {
    int32_t i;
    if (!s_initialized || g_CourseObjects == NULL || GameRenderWorldHasTrackModel(TrackDataAssetKey())) return;
    for (i = 0; i < g_CourseObjectCount; i++) {
        const CourseObject *object = &g_CourseObjects[i];
        if (object->modelId < 0) continue;
        int allowed = NativeRegionAllowsCell(
            object->x / 2048, object->z / 2048);
        /* Outside the original visibility mask the object is not drawn, but it
         * still shades the road, so it stays in the scene as a caster. */
        /* This is intentionally not gated by the 32x32 classic scan list:
         * it exists for the classic OT/GTE emitter.  The native path
         * keeps semantic scene data complete and applies normal frustum/depth
         * visibility when it builds GPU draws. */
        GameRenderWorldSubmitCourseTransform(
            0x10000u + (uint32_t)i, object->modelId,
            object->x, object->y, object->z,
            SceneRotationY(object->rotationY),
            g_IsEnvironmentMode4
                ? (object->flags &
                   COURSE_OBJECT_ALTERNATE_ENVIRONMENT_4) != 0
                : (object->flags & COURSE_OBJECT_ALTERNATE_NORMAL) != 0,
            0, 1, 0, 0.0f, 0,
            allowed ? 0 : RAGE_RENDER_INSTANCE_SHADOW_ONLY);
    }
}

/* Wheel centres keep their authored clearance. Measure only the change in
 * deck height from the rear axle, so different tyre radii and grades work. */
static float FrontWheelTravel(const RageRuntimeMesh *road, Vec3 front, float rearGround,
                              float originY, float axleY) {
    RageRoadContact hit;
    if (!road || !RuntimeMeshRoadContact(road, front.x, -front.z, -rearGround, &hit))
        return 0;
    float correction = (float)-hit.height - rearGround - (front.y - originY - axleY);
    return fminf(3.0f, fmaxf(-3.0f, correction));
}

static void GameRenderWorldSubmitCarAssembly(RenderWorld *studio,const GameCarRuntime *object,
                                                 uint32_t entity, uint32_t asset,
                                                 RenderAssetSet assetSet,
                                                 uint32_t bodyMesh,
                                                 uint32_t frontWheelMesh,
                                                 uint32_t rearWheelMesh,
                                                 uint8_t bodyPaletteOffset,
                                                 s16 horizon, s16 offsetX,
                                                 s16 offsetY, s16 offsetZ,
                                                 s32 steeringAngle,
                                                 Vec3 environmentLight,
                                                 int lampsOnly,
                                                 int mirror_pass) {
    RageSceneMat3 base, body, wheelBase, frontLeft, frontRight;
    Vec3 origin, front;

    origin.x = (float)object->x;
    origin.y = (float)(RenderClampCarToGround(object->y, object->modelY) -
                       horizon);
    origin.z = (float)object->z;
    /* Scene-space counterpart of DrawCar/DrawPlayerCarModel. The view matrix
     * is intentionally absent: the camera owns it at presentation time. */
    base = SceneMat3Multiply(SceneRotationY(0x800 - object->bodyYaw),
                                 SceneRotationX(object->bodyPitch));
    body = SceneMat3Multiply(base, SceneRotationZ(object->bodyRoll));
    wheelBase = SceneMat3Multiply(
        base, SceneRotationZ(object->bodyRoll - object->bodyRollVelocity));
    frontLeft = SceneMat3Multiply(
        SceneMat3Multiply(wheelBase, SceneRotationY(steeringAngle)),
        SceneRotationX(object->wheelRotation));
    frontRight = SceneMat3Multiply(frontLeft, SceneRotationY(0x800));

    if (MenuStudioScene(g_SceneId)) {
        /* Rotate the assembly around its axle midpoint, not its rear axle.
         * This also decouples native geometry from the legacy GTE carousel. */
        Vec3 midpoint = SceneRotatePoint(base, 0, 0, offsetZ * .5f);
        origin = (Vec3){-midpoint.x, -12, -midpoint.z};
    }

    const RageRuntimeMesh *wheelRoad = NULL;
    float rearGround = 0;
    Vec3 bodyOrigin = origin;
    if (!studio && entity == RAGE_PLAYER_CAR_ENTITY && object == AsRivalCar(&g_PlayerCar)) {
        SamplePlayerRide();
        if (s_playerRide.valid) {
            wheelRoad = s_playerRide.contactRoad;
            rearGround = (float)object->modelY + s_playerRide.contactFraction;
            origin.y += s_playerRide.contactFraction;
            bodyOrigin.y = origin.y;
            bodyOrigin.y += s_playerRide.heave.offset;
            RageSceneMat3 sprungBase = SceneMat3Multiply(SceneRotationY(0x800 - object->bodyYaw),
                SceneRotationXOffset(object->bodyPitch, s_playerRide.pitch.offset));
            body = SceneMat3Multiply(sprungBase,
                SceneRotationZOffset(object->bodyRoll, s_playerRide.roll.offset));
        }
    }
    GameRenderWorldSubmitCarPart(studio,entity, 0, asset, assetSet, bodyMesh,
                                     bodyPaletteOffset,
                                     bodyOrigin, body, environmentLight,
                                     lampsOnly,
                                     mirror_pass);
    /* bodyMesh + 1 is the old flat PS1 shadow plate. Dynamic shadows are
     * generated from the actual body and wheel geometry, so the compatibility
     * submesh never enters Render World. */
    GameRenderWorldSubmitCarPart(studio,entity, 2, asset, assetSet, rearWheelMesh,
        0,
        origin,
        SceneMat3Multiply(wheelBase, SceneRotationX(object->wheelRotation)),
        environmentLight, lampsOnly, mirror_pass);
    /* Place each front wheel in the road-aligned suspension plane as well as
     * rotating it there. Using `base` left both wheel centres at the same
     * height on banked road while the body rolled between them, making one
     * wheel intersect the body and the opposite wheel detach. */
    front = SceneRotatePoint(wheelBase, (float)offsetX, (float)offsetY,
                                 (float)offsetZ);
    front.x += origin.x;
    front.y += origin.y;
    front.z += origin.z;
    front.y += FrontWheelTravel(wheelRoad, front, rearGround, origin.y, offsetY);
    GameRenderWorldSubmitCarPart(studio,entity, 3, asset, assetSet, frontWheelMesh,
                                     0,
                                     front, frontLeft, environmentLight,
                                     lampsOnly,
                                     mirror_pass);
    front = SceneRotatePoint(wheelBase, -(float)offsetX, (float)offsetY,
                                 (float)offsetZ);
    front.x += origin.x;
    front.y += origin.y;
    front.z += origin.z;
    front.y += FrontWheelTravel(wheelRoad, front, rearGround, origin.y, offsetY);
    GameRenderWorldSubmitCarPart(studio,entity, 4, asset, assetSet, frontWheelMesh,
                                     0,
                                     front, frontRight, environmentLight,
                                     lampsOnly,
                                     mirror_pass);
}

static void SubmitTitleCar(void) {
    unsigned bank=MainMenuDisplayCar()->bank;
    const CarModelAsset *header=GameGarageCarHeader((bank-10)/2);
    if(!header)return;
    GameCarRuntime car = {0};
    GameRenderWorldSubmitCarAssembly(NULL,&car,RAGE_PLAYER_CAR_ENTITY,bank,
        RAGE_RENDER_ASSET_MODEL_BANK,0,2,3,0,header->horizon,header->modelOffsetX,header->modelOffsetY,header->modelOffsetZ,
        0,(Vec3){1,1,1},0,0);
}

const CarModelAsset *GameGarageCarHeader(int variant) {
    static CarModelAsset headers[CAR_MODEL_VARIANT_COUNT];
    static unsigned char loaded[CAR_MODEL_VARIANT_COUNT];
    if ((unsigned)variant>=CAR_MODEL_VARIANT_COUNT) return NULL;
    if (!loaded[variant]) {
        const GameCdLoadEntry *entry=&g_AssetCdEntries[10+2*variant];
        size_t size=offsetof(CarModelAsset,modelData);
        if (entry->size<size || !HostReadArchive(entry->position.sectorOffset,&headers[variant],size)) return NULL;
        loaded[variant]=1;
    }
    return &headers[variant];
}

const RenderWorld *GameRenderWorldGaragePreview(int variant,float yaw,float pitch,int first,int second) {
    static RenderWorld world;
    static RenderMeshInstance parts[4];
    const CarModelAsset *header=GameGarageCarHeader(variant);
    if(!header)return NULL;
    unsigned bank=10+2*variant;
    RenderWorldInit(&world,parts,4);
    GameCarRuntime car={0};
    GameRenderWorldSubmitCarAssembly(&world,&car,RAGE_PLAYER_CAR_ENTITY,bank,
        RAGE_RENDER_ASSET_MODEL_BANK,0,2,3,0,header->horizon,header->modelOffsetX,header->modelOffsetY,
        header->modelOffsetZ,0,(Vec3){1,1,1},0,0);
    if((unsigned)first<RAGE_CAR_PAINT_COLOR_COUNT && (unsigned)second<RAGE_CAR_PAINT_COLOR_COUNT){
        parts[0].hasCarPaint=1;parts[0].carPaintColor1=first;parts[0].carPaintColor2=second;
    }
    RenderStage stage;
    RenderStageDefaults(&stage);
    if(!ModernAssetsMeshLookup(NULL,&parts[0]))return NULL;
    FrameGarageCar(&world,&stage);
    stage.distance*=0.90f;
    stage.azimuthDegrees=225+yaw;
    stage.elevationDegrees=16+pitch;
    RenderStageCamera(&stage,&world.camera);
    world.camera.skyHorizonColor=(Vec3){.62f,.69f,.76f};
    world.camera.skyTopColor=(Vec3){.84f,.89f,.96f};
    world.camera.skyBottomColor=(Vec3){.20f,.22f,.25f};
    world.hasCamera=1;
    world.light=(RenderDirectionalLight){.direction={-.32f,.81f,-.49f},
        .ambientColor={.65f,.66f,.69f},.diffuseColor={.56f,.51f,.44f}};
    /* The GPU reuses prepared geometry and camera by frame number. */
    uint64_t azimuth=(uint32_t)lroundf(yaw*100.f);
    uint64_t elevation=(uint32_t)lroundf((pitch+11.f)*100.f);
    world.frame=(UINT64_C(1)<<63) | ((uint64_t)(first+1)<<40) | ((uint64_t)(second+1)<<35) | (azimuth<<18) | (elevation<<5) | (unsigned)variant;
    return &world;
}

static Vec3 GameTrackLightForCar(const GameCarRuntime *object) {

    Vec3 result = {1.0f, 1.0f, 1.0f};
    float light[3];
    TrackZoneEffect zone;
    /* Live race and attract playback share one native scene treatment.
     * Scripted presentation scenes keep their authored neutral appearance. */
    if (!GameSceneUsesRaceWorld()) return result;
    zone = GetTrackZoneEffect(object->trackProgress);
    TrackZoneLightColor(zone.blend, zone.code, light);
    result.x = light[0];
    result.y = light[1];
    result.z = light[2];
    return result;
}

void GameRenderWorldSubmitCar(const GameCarRuntime *object,
                                  int mirror_pass,
                                  RageGameCarRenderDetail detail) {
    uint32_t entity;
    int car;
    const s16 *lod;
    Vec3 environmentLight;

    if (!s_initialized || object == NULL || g_TrackRenderTable == NULL) return;
    int preview = g_SceneId == GAME_SCENE_MENU &&
        CustomRivalPreviewRenderTable() == g_TrackRenderTable &&
        CustomRivalPreviewAssetKey() >= 0;
    if (!GameSceneUsesRaceWorld() && !preview) return;
    uint32_t asset = preview ? (uint32_t)CustomRivalPreviewAssetKey() : TrackDataAssetKey();
    entity = CarEntity(object);
    environmentLight = GameTrackLightForCar(object);
    car = g_CarModelByCourse[SeriesCourseIndex()][object->modelIndex];
    lod = g_CarModelBankTable[car];
    if (detail == RAGE_GAME_CAR_RENDER_FAR) {
        RageSceneMat3 body = SceneMat3Multiply(
            SceneMat3Multiply(
                SceneRotationY(0x800 - object->bodyYaw),
                SceneRotationX(object->bodyPitch)),
            SceneRotationZ(object->bodyRoll));
        Vec3 origin = {
            (float)object->x,
            (float)(object->y - g_TrackRenderTable->models[car].horizon),
            (float)object->z,
        };
        GameRenderWorldSubmitCarPart(NULL,
            entity, 0, asset,
            RAGE_RENDER_ASSET_TRACK_MODEL_BANK_1,
            (uint32_t)lod[0] + 4u, (uint8_t)lod[1], origin, body,
            environmentLight, 0, mirror_pass);
        return;
    }
    GameRenderWorldSubmitCarAssembly(NULL,object, entity, asset,
        RAGE_RENDER_ASSET_TRACK_MODEL_BANK_1,
        (uint32_t)lod[0], (uint32_t)lod[0] + 2u, (uint32_t)lod[0] + 3u,
        (uint8_t)lod[1],
        g_TrackRenderTable->models[car].horizon,
        g_TrackRenderTable->models[car].axis0,
        (s16)g_TrackRenderTable->models[car].axis1,
        (s16)g_TrackRenderTable->models[car].axis2,
        object->steeringAngle * 2, environmentLight, 0, mirror_pass);
}

void GameRenderWorldSubmitPlayerCar(const GameCarRuntime *object,
                                    int mirror_pass, int lampsOnly) {
    uint32_t asset;
    uint32_t wheelBase;
    Vec3 environmentLight;
    int rivalBody;

    s32 assetIndex;

    if (!s_initialized || object == NULL || g_CarModelAsset == NULL) return;
    environmentLight = GameTrackLightForCar(object);
    rivalBody = RuntimeConfigInt("race.rival_body", -1, -1, 30);
    if (rivalBody >= 0 && rivalBody % 5 == 0 && g_TrackRenderTable != NULL) {
        static const int kRivalModelIndex[] = {0, 1, 2, 3, 4, 6, 8};
        int car = kRivalModelIndex[rivalBody / 5];
        const s16 *lod = g_CarModelBankTable[car];
        GameRenderWorldSubmitCarAssembly(NULL,object, RAGE_PLAYER_CAR_ENTITY,
            TrackDataAssetKey(),
            RAGE_RENDER_ASSET_TRACK_MODEL_BANK_1,
            (uint32_t)lod[0], (uint32_t)lod[0] + 2u, (uint32_t)lod[0] + 3u,
            (uint8_t)lod[1],
            g_TrackRenderTable->models[car].horizon,
            g_TrackRenderTable->models[car].axis0,
            (s16)g_TrackRenderTable->models[car].axis1,
            (s16)g_TrackRenderTable->models[car].axis2,
            object->steeringAngle / 12, environmentLight, lampsOnly, mirror_pass);
        return;
    }
    /* Key the mesh by the car actually installed in the slot being drawn.
     * The player's selection and grade move before the new model finishes
     * loading, and a mesh imported under the new key from the old bank would
     * be cached for every later race with that car. */
    assetIndex = g_CarModelSlot < CAR_ASSET_SLOT_COUNT
                     ? g_CarModelSlotAssetIndex[g_CarModelSlot]
                     : -1;
    if (assetIndex < 0) {
        assetIndex = GetCarAssetIndex(
            g_PlayerCarIndex, g_CarTable[g_PlayerCarIndex].modelVariant);
    }
    asset = (uint32_t)(10 + assetIndex * 2);
    wheelBase = (uint32_t)object->renderDepth * 2u;
    if ((object->wheelRotation & 0x1000) != 0) wheelBase += 10u;
    if (wheelBase + 3u >= 22u) wheelBase = 0;
    /* Unlike rivals, the player car does not select a CLUT from the shared
     * track model bank. Each car/grade has already selected its own MODEL_BANK
     * asset above, whose native materials carry that model's CLUTs; body paint
     * is then supplied through hasCarPaint in GameRenderWorldSubmitCarPart.
     * Keep the palette offset at zero: lod[1] belongs only to the rival path. */
    GameRenderWorldSubmitCarAssembly(NULL,object, RAGE_PLAYER_CAR_ENTITY, asset,
        RAGE_RENDER_ASSET_MODEL_BANK, 0, wheelBase + 2u, wheelBase + 3u,
        0,
        g_CarModelAsset->horizon, g_CarModelAsset->modelOffsetX,
        g_CarModelAsset->modelOffsetY, g_CarModelAsset->modelOffsetZ,
        object->steeringAngle / 12, environmentLight, lampsOnly, mirror_pass);
}

void GameRenderWorldPublishRaceCars(void) {
    RenderWorld *world;
    uint32_t source, destination = 0;
    int car;

    if (!s_initialized || !GameSceneUsesRaceWorld()) return;
    world = GameRenderWorldMutable();
    /* DrawCar historically publishes only rivals accepted by the active GTE
     * view. Replace those partial main-camera submissions with one complete
     * semantic traffic list. Keep the separately loaded player model and
     * deprecated mirror-pass records untouched. */
    for (source = 0; source < world->instanceCount; source++) {
        const RenderMeshInstance *instance = &world->instances[source];
        if (instance->pass == RAGE_RENDER_PASS_MAIN &&
            instance->entity != RAGE_PLAYER_CAR_ENTITY &&
            instance->assetSet == RAGE_RENDER_ASSET_TRACK_MODEL_BANK_1) {
            continue;
        }
        if (destination != source)
            world->instances[destination] = world->instances[source];
        destination++;
    }
    world->instanceCount = destination;
    if (!RaceHasRivals()) return;
    for (car = 0; car < RACE_CAR_SLOT_COUNT; car++) {
        if (g_Cars[car].activeFlag != -1 && g_Cars[car].aiEnabled == 1) {
            GameRenderWorldSubmitCar(
                &g_Cars[car], 0,
                RAGE_GAME_CAR_RENDER_CLOSE);
        }
    }
}

void GameRenderWorldDiscardLegacyMirror(void) {
    if (!s_initialized) return;
    /* The native rear-view camera renders the ordinary semantic main scene.
     * PS1 mirror submissions are camera-space implementation records and
     * must never survive into that scene. The legacy renderer has already
     * consumed them through its own capture path. */
    RenderWorldDiscardPass(GameRenderWorldMutable(),
                               RAGE_RENDER_PASS_MIRROR);
}

const RenderWorld *GameRenderWorldCurrent(void) {
    return s_publishedCount ? &s_worlds[s_publishedWorld] : NULL;
}

const RenderWorld *GameRenderWorldPrevious(void) {
    return s_publishedCount >= 2 ? &s_worlds[s_previousWorld] : NULL;
}

const RenderWorld *GameRenderWorldPresentation(float t) {
    RenderWorld *current;
    const RenderWorld *previous;
    if (!s_publishedCount) return NULL;
    current = &s_worlds[s_publishedWorld];
    if (s_publishedCount < 2) return current;
    previous = &s_worlds[s_previousWorld];
    s_presentationWorld = *current;
    s_presentationWorld.instances = s_presentationInstances;
    s_presentationWorld.instanceCapacity =
        RAGE_GAME_RENDER_WORLD_MAX_INSTANCES;
    s_presentationWorld.instanceCount = 0;
    if (!RenderWorldTryBuildSynchronizedPresentation(
        previous, current, t, s_presentationInstances,
        RAGE_GAME_RENDER_WORLD_MAX_INSTANCES, &s_presentationWorld.instanceCount)) {
        /* A rejected presentation is not a valid empty scene. Keep the
         * incomplete-world signal explicit for backend completeness checks. */
        s_presentationWorld.overflowCount = 1;
    }
    RenderInterpolateCamera(&current->previousCamera, &current->camera, t,
                                &s_presentationWorld.camera);
    if (current->hasMirrorCamera) {
        RenderInterpolateCamera(&current->previousMirrorCamera,
                                    &current->mirrorCamera, t,
                                    &s_presentationWorld.mirrorCamera);
        s_presentationWorld.mirrorPanelY =
            current->previousMirrorPanelY +
            (current->mirrorPanelY - current->previousMirrorPanelY) * t;
    }
    /* Native preparation caches by frame id. Presentation may change several
     * times inside one logic tick, so it needs a separate revision. */
    s_presentationWorld.frame = ++s_presentationSerial;
    return &s_presentationWorld;
}
