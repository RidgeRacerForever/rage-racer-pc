#include "rage/driving_model.h"
#include "rage/sim_tick.h"
#include "handling.h"
#include "game/car_internal.h"
#include "game/audio.h"
#include "game/input_internal.h"
#include "game/race.h"
#include "game/random.h"
#include "game/state.h"
#include "game/track.h"
#include "runtime_config.h"
#include <stdio.h>
#include <string.h>

static int preference = -1;
static DrivingModel active;
static R4Drive drive;
static R4Handling handling;
static R4Gear gears[7];
static int lastSpeed, lastYaw, lastHeading, lastProduct;
static unsigned short shiftButtons;
static int trace;

DrivingModel PortDrivingPreference(void) {
    if (preference < 0) {
        const char *value = RuntimeConfigGet("gameplay.driving_model");
        preference = value && !strcmp(value, "r4-drift")  ? DRIVING_R4_DRIFT
                     : value && !strcmp(value, "r4-grip") ? DRIVING_R4_GRIP
                                                          : DRIVING_RAGE_RACER;
    }
    return (DrivingModel)preference;
}
void PortSetDrivingPreference(DrivingModel model) { preference = model; }
int PortUsesR4Handling(void) { return active != DRIVING_RAGE_RACER; }

void PortStartPlayerHandling(PlayerCarRuntime *car) {
    active = PortDrivingPreference();
    if (!active)
        return;
    memset(&drive, 0, sizeof(drive));
    shiftButtons = 0;
    trace = RuntimeConfigEnabled("diagnostics.race_trace");
    drive.starting = 1;
    drive.target = drive.yaw = lastYaw = car->bodyYaw;
    drive.heading = lastHeading = car->headingAngle;
    drive.speed = lastSpeed = car->speed;
    drive.product = lastProduct = car->drive.drivetrainTorque;
    drive.rpm = car->drive.engineRpm;
    /* Adapt the selected RR grade and tyre setup to R4's gear and handling
     * inputs. No R4 disc data or precomputed car records are needed. */
    const int gripMode = active == DRIVING_R4_GRIP;
    handling = (R4Handling){.grip = car->drive.steeringGripResponse,
                            .trackAssist = 32,
                            .minSlideDivisor = 128,
                            .steeringDrag = 320,
                            .steeringGain = 1000,
                            .gripMode = gripMode ? 8 : 0,
                            .brakeBalance = 1000,
                            .slideRetention = 980,
                            .slideHeadingDivisor = 24,
                            .maxBank = 100,
                            .bankFactor = 1000,
                            .slideThreshold = car->drive.launchEnergyThreshold / 14 * 10,
                            .rollFactor = 16,
                            .gripAssist = 24,
                            .headingDamping = gripMode ? 3 : 0,
                            .slideSteeringDivisor = 0};
    if (handling.grip < 1)
        handling.grip = 1000;
    if (handling.slideThreshold < 10000)
        handling.slideThreshold = 10000;
    for (int gear = 1; gear <= g_CarSpec->topGear; ++gear) {
        R4Gear *out = &gears[gear];
        out->speed = GetPositiveCarGearRatio(g_CarSpec, gear);
        out->rate = (int)(((int64_t)out->speed * 0x36c000 / 1600) * 256 / 100000);
        if (!out->rate)
            out->rate = 1;
        for (int band = 0; band <= 20; ++band) {
            GameCarDrive sample = {.gear = (s16)gear, .engineRpm = band * 500};
            int torque = 0, loss = 0;
            ReadCarEngineTorque(&sample, g_CarSpec, g_GearTorqueCurve[gear].values, &torque, &loss);
            out->torque[band] = torque;
        }
    }
    fprintf(stderr, "rage-port: R4 %s player dynamics, %d gears\n", gripMode ? "grip" : "drift",
            g_CarSpec->topGear);
}

void PortStepR4Handling(PlayerCarRuntime *car) {
    GameCarDrive *rr = &car->drive;
    /* The host resolves impacts every 60 Hz tick. Feed those impulses back
     * even between R4's regional updates; keep its integrators on their clock. */
    drive.speed += car->speed - lastSpeed;
    drive.product += rr->drivetrainTorque - lastProduct;
    int yawCorrection = GetAngleDelta(lastYaw, car->bodyYaw);
    drive.yaw += yawCorrection;
    drive.target = (drive.target + yawCorrection) & 4095;
    drive.heading += GetAngleDelta(lastHeading, car->headingAngle);
    shiftButtons |= g_PadPressed;
    if (SimRaceCompletesRetailStep()) {
        int analog = g_PadType == PAD_TYPE_NEGCON;
        int steer = analog ? g_NegconSteer * 127 / GetNegconSteerRange()
                    : (g_PadHeld & g_PadButtonMapping[0]) ? -127
                    : (g_PadHeld & g_PadButtonMapping[1]) ? 127
                                                          : 0;
        int road = car->headingAngle;
        if (g_TrackPointCount > 0 && g_TrackPoints)
            road = CalculateTrackOffsetHeading(
                WrapTrackPointIndex(car->trackPointIndex + (car->facingBackwards ? 2 : -2)),
                car->segmentFraction, car->x, car->z, car->trackLateralOffset);
        if (g_RacePhase >= RACE_PHASE_FINISHED || g_PlayerAutoSteer) {
            analog = 1;
            steer = rr->steerPos * 127 / 4096;
        }
        int gear = ClampCarGear(rr->gear, g_CarSpec->topGear);
        int mapping = analog ? 8 : 0;
        int up = rr->manual ? (shiftButtons & g_PadButtonMapping[4 + mapping]) != 0
                            : drive.speed >= g_CarSpec->shiftPoints[gear - 1].upshiftSpeed;
        int down = rr->manual ? (shiftButtons & g_PadButtonMapping[5 + mapping]) != 0
                              : drive.speed < g_CarSpec->shiftPoints[gear - 1].downshiftSpeed;
        if (up && gear < g_CarSpec->topGear && !drive.shiftTicks)
            ++gear;
        else if (down && gear > 1)
            --gear;
        if (!rr->manual && !drive.speed && !drive.starting)
            gear = 1;
        rr->gear = (s16)gear;
        shiftButtons = 0;
        R4DriveInput input = {
            .throttle = rr->acceleratorInput.value,
            .brake = rr->brakeInput,
            .steer = steer < -127  ? -127
                     : steer > 127 ? 127
                                   : steer,
            .analog = analog,
            .gear = rr->gear,
            .racing = g_RacePhase >= RACE_PHASE_ACTIVE,
            .grounded = car->verticalMotionState == CAR_VERTICAL_GROUNDED,
            .roadHeading = road,
            .lateralOffset = car->normalizedLateralOffset,
            .backwards = car->facingBackwards,
            .pitch = GetAngleDelta(0, car->bodyPitch),
            .bank = GetAngleDelta(0, car->bodyRoll),
            .spinDirection = drive.starting && drive.wheelspin > 0 && (Random15() & 2) ? 1 : -1};
        if (g_RacePhase >= RACE_PHASE_FINISHED) {
            int offset = car->normalizedLateralOffset;
            if (offset < 0)
                offset = -offset;
            if (offset > 1024)
                offset = 1024;
            input.throttle = (1024 - offset) / 4;
            input.brake = offset / 8;
        }
        if (input.throttle > 256)
            input.throttle = 256;
        if (input.brake > 256)
            input.brake = 256;
        int wasSliding = drive.slide;
        R4DriveStep(&drive, &handling, gears, &input);
        if (trace && wasSliding != drive.slide)
            fprintf(stderr, "rage-port: R4 slide %s speed=%d gear=%d\n",
                    drive.slide ? "started" : "ended", drive.speed, gear);
        if (input.grounded && drive.slide) {
            int slip = GetAngleDistance(drive.yaw, drive.heading);
            SetIndexedEffectVoice(0, slip < 513 ? 0x1800 + slip * 3 : 0x1e00,
                                  slip < 513 ? 64 + slip / 8 : 127);
        } else if (wasSliding)
            SetIndexedEffectVoice(-1, 0, 0);
    }
    car->speed = lastSpeed = drive.speed;
    car->bodyYaw = lastYaw = drive.yaw & 4095;
    car->headingAngle = lastHeading = drive.heading & 4095;
    rr->drivetrainTorque = lastProduct = drive.product;
    rr->engineRpm = drive.rpm;
    rr->steerPos = drive.steering;
    car->steeringAngle = -drive.steering;
    rr->targetHeading = drive.target;
    rr->accelPos = drive.velocityX;
    rr->brakePos = drive.velocityZ;
    rr->motionState = drive.starting ? CAR_MOTION_STANDING_START : CAR_MOTION_DRIVING;
}
