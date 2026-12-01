#include "game/angle.h"
#include "game/course_index.h"
#include "game/race.h"
#include "camera_internal.h"
#include "game/player_car_internal.h"

/*
 * Mode 0: the camera sits where the car's own block says, lifted a fixed
 * amount along the car's up axis.
 */
void CameraViewFromCarBlock(Camera *camera, GameCarRuntime *car, GameViewWork *view) {
    SVec cameraLift = {0, -0x1C0, 0, 0};
    LVec cameraLiftWorld;
    Matrix matrixWork;
    Matrix objectRotation;

    CameraLoadViewPoseFromCar(view, car);
    CameraBuildCarRotation(&objectRotation, car);
    TransposeMatrix(&objectRotation, &matrixWork);
    ApplyMatrix(&matrixWork, &cameraLift, &cameraLiftWorld);
    view->x = CameraAddWord(view->x, cameraLiftWorld.x >> 4);
    view->y = CameraAddWord(view->y, cameraLiftWorld.y >> 4);
    view->z = CameraAddWord(view->z, cameraLiftWorld.z >> 4);
    view->angleX = CameraAddWord(view->angleX, car->tiltCounter);
    camera->previousMode = TRACK_CAMERA_CAR;
}

static void CameraViewFromOrbitPosition(Camera *camera, GameCarRuntime *car,
                                        GameViewWork *view, s32 yaw,
                                        s32 distance, s32 height) {
    Matrix cameraRotation;
    Vec4 eyeOffset = {0};
    Vec4 eyeWorld = {0};
    Vec4 focusOffset = {0};
    Vec4 focusWorld = {0};
    Matrix inverseObjectRotation;
    Matrix cameraToWorld;
    Matrix objectRotation;
    CameraLoadViewPositionFromCar(view, car);
    BuildRotMatrixY(&cameraRotation,
                    CameraSubtractWord(0, yaw));
    CameraBuildCarRotation(&objectRotation, car);
    TransposeMatrix(&objectRotation, &inverseObjectRotation);
    MulMatrix2(&cameraRotation, &objectRotation);
    TransposeMatrix(&objectRotation, &cameraToWorld);
    focusOffset.z = 0x32;
    GameApplyMatrixLV(&inverseObjectRotation, AsWords(&focusOffset),
                  AsWords(&focusWorld));
    view->x = CameraAddWord(view->x, focusWorld.x);
    view->y = CameraAddWord(view->y, focusWorld.y);
    view->z = CameraAddWord(view->z, focusWorld.z);
    eyeOffset.y = height;
    eyeOffset.z = distance;
    GameApplyMatrixLV(&cameraToWorld, AsWords(&eyeOffset), AsWords(&eyeWorld));
    /* Pitch uses the orbit distance rather than the flattened eye vector,
     * so a pitched camera tilts a shade less than a true look-at would.
     * Retail's, and the view players know. */
    view->angleX = 0x400 - (Atan2(eyeWorld.y, distance) & ANGLE_MASK);
    view->angleY = 0x400 - (Atan2(eyeWorld.x, eyeWorld.z) & ANGLE_MASK);
    view->angleZ = car->bodyRoll;
    camera->previousMode = TRACK_CAMERA_ORBIT;
    view->x = CameraSubtractWord(view->x, eyeWorld.x);
    view->y = CameraSubtractWord(
        CameraSubtractWord(view->y, 0x28), eyeWorld.y);
    view->z = CameraSubtractWord(view->z, eyeWorld.z);
}

void CameraViewFromOrbit(Camera *camera, GameCarRuntime *car, GameViewWork *view) {
    CameraViewFromOrbitPosition(camera, car, view, camera->orbitYaw,
                                camera->orbitDistance, 0);
}

void CameraViewFromLookBehind(Camera *camera, GameCarRuntime *car, GameViewWork *view) {
    enum {
        LOOK_BEHIND_YAW = 0x800,
        LOOK_BEHIND_DISTANCE = 0xE0,
        LOOK_BEHIND_HEIGHT = 0x50,
    };
    CameraViewFromOrbitPosition(camera, car, view, LOOK_BEHIND_YAW,
                                LOOK_BEHIND_DISTANCE, LOOK_BEHIND_HEIGHT);
}

/* Apply suspension damping in simulation ticks, independently of the display
 * refresh rate. Follow small steps all the way to their target. */
static s32 SettleViewAngle(s32 previous, s32 target) {
    s32 delta = (s32)(((u32)target - (u32)previous + 0x800u) & ANGLE_MASK) - 0x800;
    if (delta > 0x100 || delta < -0x100) return target;
    s32 step = delta >= 0 ? (delta + 3) / 4 : (delta - 3) / 4;
    return CameraAddWord(target, step - delta);
}

void UpdateCamera(Camera *camera, CameraViewMode cameraModeSel, GameCarRuntime *car) {
    GameViewWork viewWork;
    GameViewWork *view;
    s32 cameraMode;
    s32 cameraNodeIndex;
    s32 previousNodeIndex;
    u8 nodeChanged;

    const s32 previousMode = camera->previousMode;
    cameraNodeIndex = FindNearestTrackCamera(car);
    LoadViewWork(&viewWork, &camera->view);
    view = &viewWork;
    previousNodeIndex = camera->node;
    camera->node = cameraNodeIndex;
    nodeChanged = cameraNodeIndex != previousNodeIndex;
    if (cameraModeSel < CAMERA_VIEW_TRACK) {
        cameraMode = cameraModeSel;
    } else if (cameraNodeIndex >= 0) {
        cameraMode = g_TrackCameras[cameraNodeIndex].mode;
    } else {
        cameraMode = 0;
    }
    /* Follow the grade while keeping the driving horizon steadier than the
     * chassis. Use the same pitch for both ends of the chase arm. */
    s32 drivingPitch = car->bodyPitch;
    if (car == AsRivalCar(&g_PlayerCar) && cameraModeSel < CAMERA_VIEW_TRACK &&
        g_RacePhase == RACE_PHASE_ACTIVE) {
        s32 signedPitch = (s32)(((u32)drivingPitch + 0x800u) & ANGLE_MASK) - 0x800;
        drivingPitch = signedPitch * 3 / 5;
    }
    switch (cameraMode) {
    default:
    case TRACK_CAMERA_CAR:
        CameraViewFromCarBlock(camera, car, view);
        if (drivingPitch != car->bodyPitch)
            view->angleX = CameraAddWord(drivingPitch, car->tiltCounter);
        break;
    case TRACK_CAMERA_CHASE:
        CameraViewFromChaseCamera(camera, car, view, drivingPitch);
        break;
    case TRACK_CAMERA_BLENDED_NODE:
        CameraViewFromBlendedNode(camera, car, view, cameraNodeIndex);
        break;
    case TRACK_CAMERA_PATH:
        CameraViewFromCamPath(camera, car, view, cameraNodeIndex, nodeChanged);
        break;
    case TRACK_CAMERA_SLIDING_NODE:
        CameraViewFromSlidingNode(camera, car, view, cameraNodeIndex, nodeChanged);
        break;
    case TRACK_CAMERA_ORBIT:
        CameraViewFromOrbit(camera, car, view);
        break;
    }
    const s32 course = CourseSlot(g_CourseIndex);
    if ((course == 0 || course == EXTRA_COURSE_SLOT_BASE) &&
        car == AsRivalCar(&g_PlayerCar) &&
        (cameraModeSel == CAMERA_VIEW_CAR || cameraModeSel == CAMERA_VIEW_CHASE) &&
        previousMode == cameraMode && g_RacePhase == RACE_PHASE_ACTIVE &&
        (int64_t)view->x - camera->view.x < 1024 && (int64_t)view->x - camera->view.x > -1024 &&
        (int64_t)view->z - camera->view.z < 1024 && (int64_t)view->z - camera->view.z > -1024) {
        view->angleX = SettleViewAngle(camera->view.angleX, view->angleX);
        view->angleZ = SettleViewAngle(camera->view.angleZ, view->angleZ);
        if (course == 0 && cameraModeSel == CAMERA_VIEW_CAR) {
            /* Absorb brief changes in eye height while keeping the camera
             * within seven world units of the authored clearance. */
            int64_t rise = (int64_t)view->y - camera->view.y;
            if (rise > -32 && rise < 32) {
                s32 lag = (s32)(rise * 2 / 3);
                if (lag < -7) lag = -7;
                if (lag > 7) lag = 7;
                view->y -= lag;
            }
        }
    }
    StoreViewWork(&camera->view, &viewWork);
    SetCameraRotMatrix(&g_RenderState, &camera->view);
    if (cameraModeSel > 0 &&
        car == AsRivalCar(&g_PlayerCar)) {
        SelectModelBank(0);
        DrawRacePlayerCarModel(car);
    }
}

void UpdateLookBehindCamera(Camera *camera, GameCarRuntime *car) {
    GameViewWork viewWork;

    LoadViewWork(&viewWork, &camera->view);
    CameraViewFromLookBehind(camera, car, &viewWork);
    StoreViewWork(&camera->view, &viewWork);
    SetCameraRotMatrix(&g_RenderState, &camera->view);
    SelectModelBank(0);
    DrawRacePlayerCarModel(car);
}
