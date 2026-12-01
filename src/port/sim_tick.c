#include "rage/sim_tick.h"

#include <stdio.h>
#include <string.h>

#include "game/angle.h"
#include "game/car_track_internal.h"
#include "game/race.h"
#include "game/render.h"
#include "game/state.h"
#include "game/track.h"
#include "runtime_config.h"
#include "timing_control.h"

enum {
    /* One video field in the units VSync(1) counts. */
    FIELD_SYNC_UNITS = 0x80,
};

static unsigned s_step = 1;
static unsigned s_period = 2;
static int s_scaled;
static unsigned s_stepPhase;
static unsigned s_clutchPhase;
static s32 s_brakeRpm;
static int s_wasBraking;
static int s_contactCooldown;
static unsigned short s_carriedPressed;
static unsigned s_traceTick;

int32_t SimStepDelta(int32_t delta, unsigned phase) {
    int64_t value = (int64_t)delta * s_step + phase;
    int64_t period = s_period;
    return (int32_t)(value >= 0 ? value / period : -((-value + period - 1) / period));
}

static int32_t ReadField(const unsigned char *base, const SimField *field) {
    if (field->kind == SIM_FIELD_S16 ||
        field->kind == SIM_FIELD_COUNTDOWN_S16) {
        int16_t value;
        memcpy(&value, base + field->offset, sizeof(value));
        return value;
    } else {
        int32_t value;
        memcpy(&value, base + field->offset, sizeof(value));
        return value;
    }
}

static void WriteField(unsigned char *base, const SimField *field,
                       int32_t value) {
    if (field->kind == SIM_FIELD_S16 ||
        field->kind == SIM_FIELD_COUNTDOWN_S16) {
        int16_t narrow = (int16_t)value;
        memcpy(base + field->offset, &narrow, sizeof(narrow));
    } else {
        memcpy(base + field->offset, &value, sizeof(value));
    }
}

void SimBlendFields(void *current, const void *before, const SimField *fields,
                    size_t count, unsigned parity) {
    unsigned char *now = current;
    const unsigned char *then = before;
    size_t index;

    for (index = 0; index < count; index++) {
        const SimField *field = &fields[index];
        int32_t previous = ReadField(then, field);
        int32_t next = ReadField(now, field);
        int64_t delta;

        if (field->kind == SIM_FIELD_COUNTDOWN_S16 && next > previous) {
            continue;
        }
        if (field->kind == SIM_FIELD_ANGLE32) {
            int32_t wrapped = (int32_t)(((uint32_t)next - (uint32_t)previous) &
                                        (uint32_t)ANGLE_MASK);

            if (wrapped >= ANGLE_HALF_TURN) wrapped -= ANGLE_FULL_TURN;
            delta = wrapped;
        } else {
            delta = (int64_t)next - previous;
        }
        if (delta > INT32_MAX) delta = INT32_MAX;
        if (delta < INT32_MIN) delta = INT32_MIN;
        WriteField(now, field,
                   (int32_t)((int64_t)previous +
                             SimStepDelta((int32_t)delta, parity)));
    }
}

void SimRaceFrameBegin(int live) {
    if (!live) {
        s_scaled = 0;
        s_carriedPressed = 0;
        s_stepPhase = 0;
        s_clutchPhase = 0;
        s_wasBraking = 0;
        s_contactCooldown = 0;
        return;
    }
    // One second contains 25 PAL or 30 NTSC retail updates and 60 physics ticks.
    // The remainder also distributes integer rounding over a complete cycle.
    if (!s_scaled) {
        int pal = TimingBaseHz() == 50;
        s_period = pal ? 12u : 2u;
        s_step = pal ? 5u : 1u;
        s_stepPhase = 0;
    } else {
        s_stepPhase = (s_stepPhase + s_step) % s_period;
    }
    s_scaled = 1;
}

/* Retail holds the brake load for its entire step. Recalculating it from
 * falling RPM on every substep steadily weakens a sustained brake input. */
s32 SimRaceBrakeRpm(const GameCarDrive *drive) {
    if (!s_scaled || drive->brakeInput <= 0 || drive->clutch || drive->jumpTimer) {
        s_wasBraking = 0;
        return drive->engineRpm;
    }
    if (!s_wasBraking || !SimRaceSubstep()) s_brakeRpm = drive->engineRpm;
    s_wasBraking = 1;
    return s_brakeRpm;
}

int SimRaceFrameHz(void) { return s_scaled ? RACE_PHYSICS_HZ : TimingBaseHz() / 2; }
s32 SimRaceTravelDelta(s32 delta) { return s_scaled ? SimStepDelta(delta, s_stepPhase) : delta; }
int SimRaceCompletesRetailStep(void) { return !s_scaled || s_stepPhase + s_step >= s_period; }
int SimRaceSubstep(void) { return s_stepPhase >= s_step; }
unsigned SimRaceStepPhase(void) { return s_stepPhase; }

int SimRaceFrameSyncThreshold(int retailThreshold) {
    return s_scaled ? FIELD_SYNC_UNITS : retailThreshold;
}

void SimRaceClearPadEdges(void) { s_carriedPressed = 0; }

void SimRaceCarryPadEdges(unsigned short *pressed) {
    if (SimRaceSubstep()) {
        s_carriedPressed = (unsigned short)(s_carriedPressed | *pressed);
        *pressed = 0;
    } else {
        *pressed = (unsigned short)(*pressed | s_carriedPressed);
        s_carriedPressed = 0;
    }
}

/* Fields that move continuously, where half a step is half the change. The
 * rest keep the value the retail step produced: enumerations, latches, indices
 * derived from the position, values rebuilt from scratch each step, and lap
 * progress, which grows in whole-segment jumps when the car crosses a track
 * point. Halving a jump would lose the other half for good, so a car would
 * never complete a lap. */
#define CAR_FIELDS(T)                                                    \
    {offsetof(T, y), SIM_FIELD_S32},                                     \
    {offsetof(T, motionY), SIM_FIELD_S32},                               \
    {offsetof(T, bodyPitch), SIM_FIELD_ANGLE32},                         \
    {offsetof(T, bodyYaw), SIM_FIELD_ANGLE32},                           \
    {offsetof(T, bodyRoll), SIM_FIELD_ANGLE32},                          \
    {offsetof(T, steeringAngle), SIM_FIELD_S32},                         \
    {offsetof(T, modelPitch), SIM_FIELD_ANGLE32},                        \
    {offsetof(T, modelYaw), SIM_FIELD_ANGLE32},                          \
    {offsetof(T, modelRoll), SIM_FIELD_ANGLE32},                         \
    {offsetof(T, modelY), SIM_FIELD_S32},                                \
    {offsetof(T, bodyRollVelocity), SIM_FIELD_S32},                      \
    {offsetof(T, tiltCounter), SIM_FIELD_S16},                           \
    {offsetof(T, verticalPitch), SIM_FIELD_S16},                         \
    {offsetof(T, bodyKickOffset), SIM_FIELD_S16},                        \
    {offsetof(T, verticalRoll), SIM_FIELD_S16},                          \
    {offsetof(T, headingAngle), SIM_FIELD_ANGLE32},                      \
    {offsetof(T, speed), SIM_FIELD_S32},                                 \
    {offsetof(T, acceleration), SIM_FIELD_S32}

static const SimField kRivalFields[] = {
    CAR_FIELDS(GameCarRuntime),
    {offsetof(GameCarRuntime, x), SIM_FIELD_S32},
    {offsetof(GameCarRuntime, z), SIM_FIELD_S32},
    {offsetof(GameCarRuntime, motionX), SIM_FIELD_S32},
    {offsetof(GameCarRuntime, motionZ), SIM_FIELD_S32},
    {offsetof(GameCarRuntime, worldVelocityX), SIM_FIELD_S32},
    {offsetof(GameCarRuntime, worldVelocityZ), SIM_FIELD_S32},
    {offsetof(GameCarRuntime, yawRate), SIM_FIELD_S32},
    {offsetof(GameCarRuntime, slideInput), SIM_FIELD_S32},
    {offsetof(GameCarRuntime, engineRpm), SIM_FIELD_S32},
    {offsetof(GameCarRuntime, boostTimer), SIM_FIELD_COUNTDOWN_S16},
};

static const SimField kPlayerFields[] = {
    CAR_FIELDS(PlayerCarRuntime),
    {offsetof(PlayerCarRuntime, drive.accelPos), SIM_FIELD_S32},
    {offsetof(PlayerCarRuntime, drive.brakePos), SIM_FIELD_S32},
    {offsetof(PlayerCarRuntime, drive.steerPos), SIM_FIELD_S32},
    {offsetof(PlayerCarRuntime, drive.steeringGrip), SIM_FIELD_S16},
    {offsetof(PlayerCarRuntime, drive.steeringLoadAngle), SIM_FIELD_S32},
};

/* A change of motion state seeds or clears these values in one step. */
static const SimField kMotionFields[] = {
    {offsetof(PlayerCarRuntime, drive.bodyLiftOffset), SIM_FIELD_S16},
    {offsetof(PlayerCarRuntime, drive.spinRate), SIM_FIELD_S32},
    {offsetof(PlayerCarRuntime, drive.launchSpeed), SIM_FIELD_S32},
    {offsetof(PlayerCarRuntime, drive.yawOffset), SIM_FIELD_S32},
    {offsetof(PlayerCarRuntime, drive.jumpTimer), SIM_FIELD_COUNTDOWN_S16},
};

/* Counters the player's step ticks down or up once per call. */
typedef struct CounterSnapshot {
    s32 driveBoostTimer;
    s32 engineRpm;
    s16 gripLossTimer;
    s16 steerHoldFrames;
} CounterSnapshot;

static CounterSnapshot TakeCounters(void) {
    CounterSnapshot snapshot;

    snapshot.driveBoostTimer = g_DriveBoostTimer;
    snapshot.engineRpm = g_EngineRpm;
    snapshot.gripLossTimer = g_GripLossTimer;
    snapshot.steerHoldFrames = g_SteerHoldFrames;
    return snapshot;
}

static void BlendCounters(const CounterSnapshot *before) {
    unsigned parity = s_stepPhase;

    if (g_DriveBoostTimer <= before->driveBoostTimer) {
        g_DriveBoostTimer = before->driveBoostTimer +
            SimStepDelta(g_DriveBoostTimer - before->driveBoostTimer, parity);
    }
    g_EngineRpm = before->engineRpm +
        SimStepDelta(g_EngineRpm - before->engineRpm, parity);
    if (g_GripLossTimer == before->gripLossTimer - 1) {
        g_GripLossTimer = (s16)(before->gripLossTimer +
            SimStepDelta(g_GripLossTimer - before->gripLossTimer, parity));
    }
    /* Full lock increments this counter. Release and shifting assign a baseline. */
    if (g_SteerHoldFrames == before->steerHoldFrames + 1)
        g_SteerHoldFrames = (s16)(before->steerHoldFrames + SimStepDelta(1, parity));
}

static void SimBlendCarSubsystems(GameCarRuntime *after,
                                  const GameCarRuntime *before,
                                  s32 unblendedY, s32 unblendedBodyPitch,
                                  s32 unblendedBodyRoll, unsigned parity) {
    /* Wheel phase advances in the direction of travel, even when one
     * retail step covers more than half a turn. Blur is a separate bit. */
    int wheelStep = ((unsigned)after->wheelRotation - (unsigned)before->wheelRotation) & ANGLE_MASK;
    if (wheelStep && after->speed < 0) wheelStep -= ANGLE_FULL_TURN;
    int phase = ((unsigned)before->wheelRotation + SimStepDelta(wheelStep, parity)) & ANGLE_MASK;
    after->wheelRotation = phase | (after->wheelRotation & CAR_WHEEL_BLUR_FLAG);

    /* Knockback: decay velocity and countdown timer at retail rate while
     * preserving newly triggered knockback impulses intact. Hold the timer on
     * substep 0 and decrement on substep 1 so both half-steps of the final
     * active frame execute. */
    if (after != AsRivalCar(&g_PlayerCar) && before->motionActive != 0 &&
        (int)after->motionTimer == (int)before->motionTimer - 1) {
        int32_t timerDelta =
            (int32_t)after->motionTimer - (int32_t)before->motionTimer;
        after->motionTimer = (u16)((int32_t)before->motionTimer +
                                   SimStepDelta(timerDelta, s_period - 1u - parity));
        after->motionActive = after->motionTimer > 0 ? 1 : 0;
        after->velocityX = (s16)(before->velocityX +
            SimStepDelta(after->velocityX - before->velocityX, parity));
        after->velocityZ = (s16)(before->velocityZ +
            SimStepDelta(after->velocityZ - before->velocityZ, parity));
    }

    /* Body kick: step countdown timer at retail rate (hold on substep 0,
     * decrement on substep 1) and keep motionMode active until zero. */
    if (before->motionMode != CAR_BODY_KICK_INACTIVE &&
        after->motionModeTimer == before->motionModeTimer - 1) {
        after->motionModeTimer = (s16)(before->motionModeTimer +
            SimStepDelta(after->motionModeTimer - before->motionModeTimer,
                         s_period - 1u - parity));
        if (after->motionModeTimer > 0) {
            after->motionMode = before->motionMode;
        } else if (after->motionMode == CAR_BODY_KICK_INACTIVE) {
            after->bodyKickOffset = 0;
        }
    }

    /* Crest hop / airborne jump arc: preserve initial pitch/roll seed on
     * takeoff, and step the airborne parabola tick at retail rate. */
    if (before->verticalMotionState != CAR_VERTICAL_GROUNDED &&
        after->verticalMotionState == CAR_VERTICAL_GROUNDED) {
        after->verticalPitch = 0;
        after->verticalRoll = 0;
    } else if (before->verticalMotionState == CAR_VERTICAL_GROUNDED &&
        after->verticalMotionState != CAR_VERTICAL_GROUNDED) {
        after->verticalPitch = (s16)unblendedBodyPitch;
        after->verticalRoll = (s16)unblendedBodyRoll;
    } else if (before->verticalMotionState != CAR_VERTICAL_GROUNDED &&
               after->verticalMotionState != CAR_VERTICAL_GROUNDED) {
        int32_t tickDelta =
            (int32_t)after->verticalMotionTimer -
            (int32_t)before->verticalMotionTimer;
        after->verticalMotionTimer = (s16)(before->verticalMotionTimer +
            SimStepDelta(tickDelta, parity));
        if (parity + s_step >= s_period) {
            after->y = unblendedY;
        }
        after->bodyPitch = after->verticalPitch;
        after->bodyRoll = after->verticalRoll;
    }
}

static void SimAnchorGroundedCar(GameCarRuntime *car) {
    /* The retail step sampled the road at its full-step destination.
     * Anchor the grounded pose at the actual substep X/Z and retain the
     * vertical displacement of the body relative to its contact plane. */
    s32 ground;
    if (car->verticalMotionState == CAR_VERTICAL_GROUNDED &&
        SampleCarMeshHeight(car->x, car->z, car->modelY, &ground)) {
        car->y = WrapSigned32((int64_t)ground + car->y - car->modelY);
        car->modelY = ground;
    }
}

void SimUpdatePlayerCar(PlayerCarRuntime *car) {
    PlayerCarRuntime before;
    CounterSnapshot counters;
    s32 unblendedY;
    s32 unblendedBodyPitch;
    s32 unblendedBodyRoll;

    if (!s_scaled) {
        UpdatePlayerCar(car);
        return;
    }
    before = *car;
    counters = TakeCounters();
    /* AdvanceCarGearShift subtracts one before computing RPM and engaging
     * the clutch. On an intermediate tick compensate before that subtraction,
     * so the drivetrain consumes the correct countdown throughout the step. */
    if (before.drive.motionState == CAR_MOTION_DRIVING &&
        before.drive.clutch > 0 && before.drive.clutch < INT16_MAX) {
        s_clutchPhase += s_step;
        if (s_clutchPhase < s_period)
            car->drive.clutch++;
        else
            s_clutchPhase -= s_period;
    }
    PlayerContactImpulse impact = UpdatePlayerCar(car);
    car->drive.drivetrainTorque = WrapSigned32((int64_t)car->drive.drivetrainTorque - impact.drivetrainTorque);
    car->speed = WrapSigned32((int64_t)car->speed - impact.speed);
    if (car->drive.clutch <= 0 || car->drive.motionState != CAR_MOTION_DRIVING ||
        car->drive.clutch > before.drive.clutch || car->drive.gear != before.drive.gearDisp)
        s_clutchPhase = 0;
    unblendedY = car->y;
    unblendedBodyPitch = car->bodyPitch;
    unblendedBodyRoll = car->bodyRoll;
    /* Digital and NeGcon steering both clear the old lock on a reversal.
     * Carrying a fraction of it forward retriggers the reset every tick. */
    int centered = car->drive.steerPos == 0 && car->steeringAngle == 0;
    s32 recoveryHeading = car->headingAngle;
    s32 r4Yaw = car->bodyYaw, r4Speed = car->speed;
    SimBlendFields(car, &before, kPlayerFields,
                   sizeof(kPlayerFields) / sizeof(kPlayerFields[0]),
                   s_stepPhase);
    if (impact.r4) {
        /* R4 already advanced its own regional tick. Presentation may blend,
         * but blending authoritative dynamics here would feed false impulses back. */
        car->bodyYaw = r4Yaw;
        car->headingAngle = recoveryHeading;
        car->speed = r4Speed;
    }
    if (centered) {
        car->drive.steerPos = 0;
        car->steeringAngle = 0;
    }
    /* UpdateCarLaunch ends by assigning targetHeading = bodyYaw. Preserve
     * that link after scaling the yaw, or the car steers itself next tick. */
    if (before.drive.motionState == CAR_MOTION_TAKEOFF) {
        car->drive.targetHeading = car->bodyYaw;
        if (car->drive.motionState == CAR_MOTION_AIRBORNE) {
            /* The recovery heading starts at body yaw, then track-line assist
             * turns it. Only the assist is a time-dependent increment. */
            static const SimField angle = {0, SIM_FIELD_ANGLE32};
            SimBlendFields(&recoveryHeading, &car->bodyYaw, &angle, 1, s_stepPhase);
            car->headingAngle = recoveryHeading;
        }
    }
    if (car->drive.motionState == before.drive.motionState) {
        SimBlendFields(car, &before, kMotionFields,
                       sizeof(kMotionFields) / sizeof(kMotionFields[0]), s_stepPhase);
        if (car->drive.motionState == CAR_MOTION_TAKEOFF) {
            static const SimField energy = {offsetof(PlayerCarRuntime, drive.launchEnergy),
                                            SIM_FIELD_S32};
            SimBlendFields(car, &before, &energy, 1, s_stepPhase);
        }
    }
    /* During a shift the RPM is assigned from the clutch countdown, which
     * already runs on its regional clock. Torque follows those same RPM. */
    if (!impact.r4 && (car->drive.clutch <= 0 || car->drive.motionState != CAR_MOTION_DRIVING)) {
        static const SimField engine[] = {
            {offsetof(PlayerCarRuntime, drive.engineRpm), SIM_FIELD_S32},
            {offsetof(PlayerCarRuntime, drive.drivetrainTorque), SIM_FIELD_S32},
        };
        /* On landing or skid recovery the drivetrain seeds torque from
         * wheel speed. Keep the entire initial load for the next tick. */
        int enteringRecovery = car->drive.motionState == CAR_MOTION_AIRBORNE &&
                               before.drive.motionState != CAR_MOTION_AIRBORNE;
        SimBlendFields(car, &before, engine, enteringRecovery ? 1 : 2, s_stepPhase);
    }
    /* A single wall or car hit takes the full retail speed penalty. Hold
     * off repeat penalties for a retail tick while the hulls overlap. */
    if (s_contactCooldown > 0) s_contactCooldown -= (int)s_step;
    if ((impact.speed || impact.drivetrainTorque) && s_contactCooldown <= 0) {
        car->speed = WrapSigned32((int64_t)car->speed + impact.speed);
        car->drive.drivetrainTorque = WrapSigned32((int64_t)car->drive.drivetrainTorque + impact.drivetrainTorque);
        s_contactCooldown += (int)s_period;
    } else if (s_contactCooldown < 0) {
        s_contactCooldown = 0;
    }
    /* The gas pedal consumes all accumulated coasting time in one tick. */
    if (car->drive.coastFrames > before.drive.coastFrames)
        car->drive.coastFrames = before.drive.coastFrames + SimStepDelta(1, s_stepPhase);
    /* Steering integrates a heading increment on each retail step. Takeoff
     * can instead assign the body heading outright when recovering a skid. */
    if (before.drive.motionState != CAR_MOTION_TAKEOFF &&
        car->drive.motionState != CAR_MOTION_TAKEOFF) {
        static const SimField heading = {offsetof(PlayerCarRuntime, drive.targetHeading),
                                         SIM_FIELD_ANGLE32};
        SimBlendFields(car, &before, &heading, 1, s_stepPhase);
    }
    SimBlendCarSubsystems(AsRivalCar(car),
                          (const GameCarRuntime *)&before, unblendedY,
                          unblendedBodyPitch, unblendedBodyRoll, s_stepPhase);
    SimAnchorGroundedCar(AsRivalCar(car));
    BlendCounters(&counters);
}

void SimUpdateRaceCars(void) {
    GameCarRuntime before[RACE_CAR_SLOT_COUNT];
    int index;

    if (!s_scaled) {
        UpdateRaceCars();
        return;
    }
    memcpy(before, g_Cars, sizeof(before));
    UpdateRaceCarsStep(!SimRaceSubstep());
    for (index = 0; index < RACE_CAR_SLOT_COUNT; index++) {
        s32 unblendedY;
        s32 unblendedBodyPitch;
        s32 unblendedBodyRoll;

        if (before[index].activeFlag == -1) continue;
        unblendedY = g_Cars[index].y;
        unblendedBodyPitch = g_Cars[index].bodyPitch;
        unblendedBodyRoll = g_Cars[index].bodyRoll;
        SimBlendFields(&g_Cars[index], &before[index], kRivalFields,
                       sizeof(kRivalFields) / sizeof(kRivalFields[0]),
                       s_stepPhase);
        SimBlendCarSubsystems(&g_Cars[index], &before[index], unblendedY,
                              unblendedBodyPitch, unblendedBodyRoll, s_stepPhase);
        SimAnchorGroundedCar(&g_Cars[index]);
    }
}

static const SimField kChaseFields[] = {
    {offsetof(Camera, chase.previousYaw), SIM_FIELD_ANGLE32},
    {offsetof(Camera, chase.rampNeg), SIM_FIELD_S32},
    {offsetof(Camera, chase.rampPos), SIM_FIELD_S32},
};

void SimUpdateCamera(Camera *camera, CameraViewMode mode, GameCarRuntime *car) {
    Camera before;

    if (!s_scaled) {
        UpdateCamera(camera, mode, car);
        return;
    }
    before = *camera;
    UpdateCamera(camera, mode, car);
    SimBlendFields(camera, &before, kChaseFields,
                   sizeof(kChaseFields) / sizeof(kChaseFields[0]), s_stepPhase);
}

void SimRaceTrace(void) {
    static int enabled = -1;
    const PlayerCarRuntime *car = &g_PlayerCar;

    if (enabled < 0) enabled = RuntimeConfigEnabled("diagnostics.race_trace");
    if (!enabled || g_RacePhase != RACE_PHASE_ACTIVE) {
        if (g_RacePhase < RACE_PHASE_ACTIVE) s_traceTick = 0;
        return;
    }
    fprintf(stderr,
            "racetrace frame=%d tick=%u hz=%d x=%d z=%d speed=%d rpm=%d "
            "gear=%d heading=%d yaw=%d progress=%d rival0=%d,%d timer=%d accelerator=%d "
            "y=%d model_y=%d pitch=%d roll=%d vertical_state=%d "
            "pad=%02x held=%04x brake=%d clutch=%d motion=%d throttle_axis=%d brake_axis=%d steer_pos=%d camera_mode=%d camera_y=%d camera_pitch=%d\n",
            g_FrameCounter, s_traceTick++,
            SimRaceFrameHz(),
            car->x, car->z, car->speed, car->drive.engineRpm, car->drive.gear,
            car->headingAngle & ANGLE_MASK, car->bodyYaw & ANGLE_MASK,
            car->trackProgress, g_Cars[0].x, g_Cars[0].z, g_SceneTimer,
            car->drive.acceleratorInput.value, car->y, car->modelY,
            car->bodyPitch, car->bodyRoll, car->verticalMotionState,
            (unsigned)(u8)g_PadType, (unsigned)(u16)g_PadHeld,
            car->drive.brakeInput, car->drive.clutch, car->drive.motionState,
            g_NegconAnalogI, g_NegconAnalogII, car->drive.steerPos,
            g_Camera.mode, g_Camera.view.y, g_Camera.view.angleX);
}
