#include "rage/driving_model.h"
#include "game/state.h"
#include "game/race.h"
#include "game/car.h"
#include "game/car_internal.h"
#include "game/integer.h"
#include "game/random.h"
#include "rage/sim_tick.h"


enum {
    PLAYER_BODY_GROUND_OFFSET = 8,
    PEDAL_POSITION_SCALE = 6,
    PEDAL_POSITION_DIVISOR = 1280,
    RANDOM15_MAX = 0x7FFF,
    SHIFT_PITCH_SCALE = 100,
};

static void IntegratePlayerHorizontalPosition(PlayerCarRuntime *car) {
    GameCarDrive *drive = &car->drive;

    car->x = WrapSigned32((int64_t)car->x - car->motionX);
    car->z = WrapSigned32((int64_t)car->z - car->motionZ);
    CalculatePlayerBodyOffset(car);
    s32 dx = WrapSigned32((int64_t)drive->accelPos * PEDAL_POSITION_SCALE) /
             PEDAL_POSITION_DIVISOR;
    s32 dz = WrapSigned32((int64_t)drive->brakePos * PEDAL_POSITION_SCALE) /
             PEDAL_POSITION_DIVISOR;
    /* Keep the body offset at its actual pose. Only travel depends on dt. */
    car->x = WrapSigned32((int64_t)car->x + car->motionX + SimRaceTravelDelta(dx));
    car->z = WrapSigned32((int64_t)car->z + car->motionZ + SimRaceTravelDelta(dz));
}

static void ApplyGearShiftBodyPitch(PlayerCarRuntime *car) {
    s32 rpmSurplus;

    if (car->drive.shiftRpmDelta == 0) {
        return;
    }

    rpmSurplus = WrapSigned32(
        (int64_t)(g_CarSpec->revLimit + g_CarSpec->redline) / 2 -
        g_ShiftTargetRpm);
    if (rpmSurplus > 0) {
        s32 pitchKick = WrapSigned32((int64_t)rpmSurplus * Random15()) /
                        (SHIFT_PITCH_SCALE * RANDOM15_MAX);

        car->bodyPitch = WrapSigned32((int64_t)car->bodyPitch + pitchKick);
    }
}

/* Per-frame player physics orchestration and track contact. */
PlayerContactImpulse UpdatePlayerCar(PlayerCarRuntime *car) {
    GameCarDrive *drive = &car->drive;
    s32 useAlternateGearMapping;
    s32 groundHeight;
    s32 skid;
    s32 crash;


    useAlternateGearMapping = g_PadType == PAD_TYPE_NEGCON;
    car->facingBackwards = IsCarFacingBackwards(car);

    int r4 = PortUsesR4Handling();
    if (!r4) ShiftPlayerGears(car, useAlternateGearMapping);

    UpdateCarBodyRoll(car);

    if (!r4 && car->verticalMotionState == CAR_VERTICAL_GROUNDED) {
        UpdatePlayerSteeringTarget(car);
    }

    ReadPlayerCarInput(drive);
    if (r4) PortStepR4Handling(car);
    else UpdateCarDrivetrain(car);

    UpdatePlayerControlFeedback(car);

    IntegratePlayerHorizontalPosition(car);
    AccumulateLapProgress(AsRivalCar(car));

    skid = ResolvePlayerTrackContact(car);

    ApplyGearShiftBodyPitch(car);

    crash = CollidePlayerWithCars(car);
    if (skid != 0 || crash != 0) {
        StartCarBodyKick(AsRivalCar(car), CAR_BODY_KICK_CORNERING);
    }

    CopyPlayerBodyRotationToModel(car);
    car->bodyRoll = WrapSigned32(
        (int64_t)car->bodyRoll + car->bodyRollVelocity);
    car->modelY = car->y;
    groundHeight = WrapSigned32(
        (int64_t)car->y - PLAYER_BODY_GROUND_OFFSET);

    UpdatePlayerJump(car, groundHeight);

    UpdatePlayerTilt(car);
    UpdateCarCrestHop(AsRivalCar(car));

    s32 speedBeforeContact = car->speed;
    s32 torqueBeforeContact = drive->drivetrainTorque;
    ApplyPlayerContactResponse(car, skid, crash);

    UpdatePlayerEnginePresentation(car);
    return (PlayerContactImpulse){
        .r4 = r4,
        .speed = WrapSigned32((int64_t)car->speed - speedBeforeContact),
        .drivetrainTorque = WrapSigned32((int64_t)drive->drivetrainTorque - torqueBeforeContact),
    };
}
