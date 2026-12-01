#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game/angle.h"
#include "game/car_track_internal.h"
#include "game/race.h"
#include "game/render.h"
#include "game/state.h"
#include "rage/sim_tick.h"

static int failures;
static int shiftFixture;
static int pedalFixture;
static int roadFixture;
static int recoveryFixture;
static int slideFixture;
static int landingFixture;
static int wallFixture;

int SampleCarMeshHeight(s32 x, s32 z, s32 referenceY, s32 *height) {
    (void)referenceY;
    if (!roadFixture) return 0;
    *height = x + 2 * z;
    return 1;
}

#define EXPECT_EQ(expected, actual) do {                                   \
    long long expectedValue = (long long)(expected);                       \
    long long actualValue = (long long)(actual);                           \
    if (expectedValue != actualValue) {                                    \
        fprintf(stderr, "%s:%d: expected %lld, got %lld\n", __FILE__,      \
                __LINE__, expectedValue, actualValue);                     \
        failures++;                                                        \
    }                                                                      \
} while (0)

#define EXPECT_NEAR(expected, actual, tolerance) do {                      \
    long long expectedValue = (long long)(expected);                       \
    long long actualValue = (long long)(actual);                           \
    long long difference = expectedValue - actualValue;                    \
    if (difference < 0) difference = -difference;                          \
    if (difference > (long long)(tolerance)) {                             \
        fprintf(stderr, "%s:%d: expected %lld +/- %lld, got %lld\n",       \
                __FILE__, __LINE__, expectedValue, (long long)(tolerance), \
                actualValue);                                              \
        failures++;                                                        \
    }                                                                      \
} while (0)

/* The game state the wrapper reads. */
PlayerCarRuntime g_PlayerCar;
GameCarRuntime g_Cars[RACE_CAR_SLOT_COUNT];
Camera g_Camera;
u8 g_PadType;
u16 g_PadHeld;
s16 g_NegconAnalogI, g_NegconAnalogII;
s32 g_DriveBoostTimer;
s32 g_AutoShiftCooldown;
s32 g_EngineRpm;
s32 g_StandingStartSpin;
s16 g_GripLossTimer;
s16 g_SteerHoldFrames;
s16 g_RacePhase;
s32 g_FrameCounter;
s32 g_SceneTimer;

const char *RuntimeConfigGet(const char *key) {
    (void)key;
    return NULL;
}

int RuntimeConfigEnabled(const char *key) {
    (void)key;
    return 0;
}

/* A retail step with the shapes the real physics uses: a decay with a push,
 * an integration, a countdown and a wrapping angle. */
static void RetailStep(PlayerCarRuntime *car) {
    /* Lap progress grows in a single jump when a track point is crossed. */
    if (car->drive.jumpTimer == 400) car->progressA += 300;
    car->speed = car->speed * 94 / 100 + 50;
    car->x += car->speed;
    car->drive.jumpTimer--;
    car->bodyYaw = (car->bodyYaw + 16) & ANGLE_MASK;
    car->drive.targetHeading += 16;
    car->drive.gear = 3;
    car->tiltCounter -= 4;

    if (car->motionMode != CAR_BODY_KICK_INACTIVE) {
        if (car->motionModeTimer <= 1) {
            car->motionMode = CAR_BODY_KICK_INACTIVE;
            car->motionModeTimer = 0;
        } else {
            car->motionModeTimer--;
        }
    }
    if (car->verticalMotionState != CAR_VERTICAL_GROUNDED) {
        s16 tick = (s16)(car->verticalMotionTimer + 1);
        car->verticalMotionTimer = tick;
        car->y = car->verticalTargetY + tick * tick;
        car->verticalPitch = (s16)(car->verticalPitch + 6);
        car->bodyPitch = car->verticalPitch;
    }
    g_GripLossTimer--;
}

PlayerContactImpulse UpdatePlayerCar(PlayerCarRuntime *car) {
    if (slideFixture) {
        car->bodyYaw += 48;
        car->drive.targetHeading = car->bodyYaw;
        if (slideFixture == 2) {
            car->drive.motionState = CAR_MOTION_AIRBORNE;
            car->headingAngle = car->bodyYaw + 12;
        }
        return (PlayerContactImpulse){0};
    }
    if (wallFixture) {

        car->speed -= 72;
        car->drive.drivetrainTorque -= 150;
        return (PlayerContactImpulse){.speed=-72, .drivetrainTorque=-150};
    }
    if (landingFixture) {
        car->wheelRotation = ((car->wheelRotation + 3000) & ANGLE_MASK) | CAR_WHEEL_BLUR_FLAG;
        car->drive.motionState = CAR_MOTION_AIRBORNE;
        car->drive.drivetrainTorque = 73500;
        car->drive.standingStartBounceX = car->drive.standingStartBounceY = 0;
        car->verticalMotionState = CAR_VERTICAL_GROUNDED;
        car->verticalPitch = car->verticalRoll = 0;
        g_GripLossTimer = g_AutoShiftCooldown = 0;
    } else if (pedalFixture) {
        if (car->drive.acceleratorLatch) {
            car->drive.launchEnergy = car->speed * car->drive.coastFrames;
            car->drive.coastFrames = 0;
        } else {
            car->drive.coastFrames++;
            car->drive.launchEnergy = 0;
        }
        g_SteerHoldFrames = -10;
        if (--car->drive.clutch <= 0) {
            car->drive.clutch = 0;
            car->drive.drivetrainCoupled = 1;
            car->drive.engineLoad = 0;
        }
    } else if (recoveryFixture) {
        if (car->drive.motionState == CAR_MOTION_AIRBORNE &&
            --car->drive.jumpTimer == 0) {
            car->drive.motionState = CAR_MOTION_DRIVING;
            car->drive.launchSpeed = 0;
            car->drive.yawOffset = 0;
            car->drive.bodyLiftOffset = 0;
        }
    } else if (shiftFixture && car->drive.clutch > 0) {
        car->drive.clutch--;
        car->drive.engineRpm = 4000 + 300 * car->drive.clutch;
        car->drive.drivetrainTorque = 600 * car->drive.engineRpm;
    } else if (shiftFixture) {
        /* BeginCarGearShift snapshots wheel speed, then engine presentation
         * publishes the new gear. This is a discrete clutch initial state. */
        car->drive.gear = 2;
        car->drive.gearDisp = 2;
        car->drive.clutch = 10;
        car->drive.engineLoad = 800;
    } else {
        s32 x = car->x;
        RetailStep(car);
        car->x = x + SimRaceTravelDelta(car->x - x);
    }
    return (PlayerContactImpulse){0};
}

static int rivalDecisions;
void UpdateRaceCarsStep(int updateDecisions) {
    int index;
    rivalDecisions += updateDecisions;

    for (index = 0; index < RACE_CAR_SLOT_COUNT; index++) {
        if (g_Cars[index].activeFlag == -1) continue;
        g_Cars[index].speed = g_Cars[index].speed * 94 / 100 + 50;
        g_Cars[index].x += g_Cars[index].speed;
    }
}

void UpdateRaceCars(void) { UpdateRaceCarsStep(1); }

void UpdateCamera(Camera *camera, CameraViewMode mode, GameCarRuntime *car) {
    (void)mode;
    (void)car;
    camera->chase.rampPos += 8;
    camera->chase.previousYaw = (camera->chase.previousYaw + 20) & ANGLE_MASK;
    camera->chase.damping = 7;
}

static int baseHz = 60;
int TimingBaseHz(void) { return baseHz; }

static void BeginLiveFrame(void) { SimRaceFrameBegin(1); }

static void TestHalfDelta(void) {
    EXPECT_EQ(0, SimStepDelta(0, 0));
    EXPECT_EQ(0, SimStepDelta(0, 1));
    EXPECT_EQ(5, SimStepDelta(10, 0));
    EXPECT_EQ(5, SimStepDelta(10, 1));
    /* An odd change alternates so two ticks add up to the full step. */
    EXPECT_EQ(1, SimStepDelta(1, 0) + SimStepDelta(1, 1));
    EXPECT_EQ(-1, SimStepDelta(-1, 0) + SimStepDelta(-1, 1));
    EXPECT_EQ(7, SimStepDelta(7, 0) + SimStepDelta(7, 1));
    EXPECT_EQ(-7, SimStepDelta(-7, 0) + SimStepDelta(-7, 1));
    EXPECT_EQ(INT32_MAX / 2, SimStepDelta(INT32_MAX - 1, 0));
}

static void TestBlendFields(void) {
    typedef struct Sample {
        int32_t value;
        int16_t small;
        int16_t countdown;
        int32_t angle;
        int32_t untouched;
    } Sample;
    static const SimField fields[] = {
        {offsetof(Sample, value), SIM_FIELD_S32},
        {offsetof(Sample, small), SIM_FIELD_S16},
        {offsetof(Sample, countdown), SIM_FIELD_COUNTDOWN_S16},
        {offsetof(Sample, angle), SIM_FIELD_ANGLE32},
    };
    Sample before = {100, 10, 0, 4090, 5};
    Sample after = {120, 4, 10, 10, 9};

    SimBlendFields(&after, &before, fields, 4, 0);
    EXPECT_EQ(110, after.value);
    EXPECT_EQ(7, after.small);
    /* A newly loaded countdown keeps its full initial value. */
    EXPECT_EQ(10, after.countdown);
    /* 4090 -> 10 is a step of +16 across the wrap; half of it is +8. */
    EXPECT_EQ(4098, after.angle);
    EXPECT_EQ(9, after.untouched);

    after.angle = 4080;
    before.angle = 4090;
    before.countdown = 10;
    after.countdown = 8;
    SimBlendFields(&after, &before, fields, 4, 0);
    EXPECT_EQ(4085, after.angle);
    EXPECT_EQ(9, after.countdown);
}

static void TestFrameSequence(void) {
    SimRaceFrameBegin(0);
    EXPECT_EQ(30, SimRaceFrameHz());
    EXPECT_EQ(0, SimRaceSubstep());
    EXPECT_EQ(0x180, SimRaceFrameSyncThreshold(0x180));

    SimRaceFrameBegin(0);
    BeginLiveFrame();
    EXPECT_EQ(60, SimRaceFrameHz());
    EXPECT_EQ(0, SimRaceSubstep());
    EXPECT_EQ(0x80, SimRaceFrameSyncThreshold(0x180));
    BeginLiveFrame();
    EXPECT_EQ(1, SimRaceSubstep());
    EXPECT_EQ(1, SimRaceStepPhase());
    BeginLiveFrame();
    EXPECT_EQ(0, SimRaceSubstep());
    BeginLiveFrame();
    EXPECT_EQ(1, SimRaceSubstep());

    /* Leaving the live phase falls back to the retail cadence, and the next
     * live run opens a fresh pair. */
    SimRaceFrameBegin(0);
    EXPECT_EQ(30, SimRaceFrameHz());
    EXPECT_EQ(0, SimRaceSubstep());
    EXPECT_EQ(0x180, SimRaceFrameSyncThreshold(0x180));
    BeginLiveFrame();
    EXPECT_EQ(0, SimRaceSubstep());
}

static void TestPalCadence(void) {
    baseHz = 50;
    SimRaceFrameBegin(0);
    int clockTicks = 0, distance = 0;
    for (int tick = 0; tick < 60; ++tick) {
        BeginLiveFrame();
        clockTicks += !SimRaceSubstep();
        distance += SimStepDelta(7, SimRaceStepPhase());
    }
    EXPECT_EQ(25, clockTicks);
    EXPECT_EQ(25 * 7, distance);
    baseHz = 60;
    SimRaceFrameBegin(0);
}

static void TestPadEdges(void) {
    unsigned short pressed;

    SimRaceFrameBegin(0);
    BeginLiveFrame();
    pressed = 0x0010;
    SimRaceCarryPadEdges(&pressed);
    EXPECT_EQ(0x0010, pressed);

    BeginLiveFrame(); /* substepwitholds edge until next full step */
    pressed = 0x0800;
    SimRaceCarryPadEdges(&pressed);
    EXPECT_EQ(0, pressed);

    BeginLiveFrame(); /* next full step receives the edge from the substep */
    pressed = 0x0001;
    SimRaceCarryPadEdges(&pressed);
    EXPECT_EQ(0x0801, pressed);

    /* Resume consumes Start from the menu, including an edge deferred by
     * the preceding physics tick. Held pedals use the live input packet. */
    BeginLiveFrame();
    pressed = 0x0800;
    SimRaceCarryPadEdges(&pressed);
    SimRaceClearPadEdges();
    BeginLiveFrame();
    SimRaceCarryPadEdges(&pressed);
    EXPECT_EQ(0, pressed);

    BeginLiveFrame();
    BeginLiveFrame();
    pressed = 0;
    SimRaceCarryPadEdges(&pressed);
    EXPECT_EQ(0, pressed);
}

static void TestRetailPassThrough(void) {
    PlayerCarRuntime reference;

    memset(&g_PlayerCar, 0, sizeof(g_PlayerCar));
    SimRaceFrameBegin(0);
    reference = g_PlayerCar;
    RetailStep(&reference);
    SimUpdatePlayerCar(&g_PlayerCar);
    EXPECT_EQ(reference.speed, g_PlayerCar.speed);
    EXPECT_EQ(reference.x, g_PlayerCar.x);
    EXPECT_EQ(reference.bodyYaw, g_PlayerCar.bodyYaw);
}

/* Two half steps per retail step track the retail trajectory and share its
 * steady state. */
static void TestDoubleTracksRetail(void) {
    PlayerCarRuntime retail;
    int step;

    memset(&retail, 0, sizeof(retail));
    retail.drive.jumpTimer = 400;
    retail.motionMode = CAR_BODY_KICK_CORNERING;
    retail.motionModeTimer = 16;
    retail.verticalMotionState = CAR_VERTICAL_RISING;
    retail.verticalTargetY = 100;
    for (step = 0; step < 60; step++) RetailStep(&retail);

    memset(&g_PlayerCar, 0, sizeof(g_PlayerCar));
    g_PlayerCar.drive.jumpTimer = 400;
    g_PlayerCar.motionMode = CAR_BODY_KICK_CORNERING;
    g_PlayerCar.motionModeTimer = 16;
    g_PlayerCar.verticalMotionState = CAR_VERTICAL_RISING;
    g_PlayerCar.verticalTargetY = 100;
    g_GripLossTimer = 400;
    SimRaceFrameBegin(0);
    for (step = 0; step < 120; step++) {
        BeginLiveFrame();
        SimUpdatePlayerCar(&g_PlayerCar);

        if (step == 30) {
            /* Mid-last-frame of the 16-frame body kick: still active on substep 0. */
            EXPECT_EQ(CAR_BODY_KICK_CORNERING, g_PlayerCar.motionMode);
            EXPECT_EQ(1, g_PlayerCar.motionModeTimer);
        }
    }
    /* Same time, same place, within a percent. */
    EXPECT_NEAR(retail.x, g_PlayerCar.x, retail.x / 100);
    EXPECT_NEAR(retail.speed, g_PlayerCar.speed, 8);
    /* A countdown covers the same number of retail steps. */
    EXPECT_EQ(retail.drive.jumpTimer, g_PlayerCar.drive.jumpTimer);
    EXPECT_EQ(400 - 60, g_GripLossTimer);
    EXPECT_EQ(CAR_BODY_KICK_INACTIVE, g_PlayerCar.motionMode);
    EXPECT_EQ(0, g_PlayerCar.motionModeTimer);
    EXPECT_EQ(retail.tiltCounter, g_PlayerCar.tiltCounter);
    EXPECT_EQ(retail.verticalMotionTimer, g_PlayerCar.verticalMotionTimer);
    EXPECT_EQ(retail.y, g_PlayerCar.y);
    EXPECT_EQ(retail.verticalPitch, g_PlayerCar.verticalPitch);
    /* The angle advanced by the same amount, and values the retail step
     * assigns outright keep that value. */
    EXPECT_EQ(retail.bodyYaw, g_PlayerCar.bodyYaw & ANGLE_MASK);
    EXPECT_EQ(retail.drive.targetHeading, g_PlayerCar.drive.targetHeading);
    EXPECT_EQ(3, g_PlayerCar.drive.gear);
    /* A one-off jump is not halved: it would never be made up. */
    EXPECT_EQ(300, retail.progressA);
    EXPECT_EQ(300, g_PlayerCar.progressA);

    for (step = 0; step < 4000; step++) RetailStep(&retail);
    for (step = 0; step < 8000; step++) {
        BeginLiveFrame();
        SimUpdatePlayerCar(&g_PlayerCar);
    }
    EXPECT_NEAR(retail.speed, g_PlayerCar.speed, 3);
}

static void TestRivalsAndCamera(void) {
    int step;

    memset(g_Cars, 0, sizeof(g_Cars));
    memset(&g_Camera, 0, sizeof(g_Camera));
    g_Cars[0].activeFlag = 1;
    g_Cars[1].activeFlag = -1;
    g_Cars[1].speed = 999;
    SimRaceFrameBegin(0);
    for (step = 0; step < 40; step++) {
        BeginLiveFrame();
        SimUpdateRaceCars();
        SimUpdateCamera(&g_Camera, CAMERA_VIEW_CHASE, &g_Cars[0]);
    }
    /* Twenty retail steps of the stub: the same speed and ramp growth. */
    {
        s32 speed = 0;
        int retail;

        for (retail = 0; retail < 20; retail++) speed = speed * 94 / 100 + 50;
        EXPECT_NEAR(speed, g_Cars[0].speed, 6);
    }
    EXPECT_EQ(20, rivalDecisions);
    EXPECT_EQ(999, g_Cars[1].speed);
    /* The car finishes the step on the road at its actual x/z. */
    roadFixture = 1;
    baseHz = 50;
    rivalDecisions = 0;
    SimRaceFrameBegin(0);
    for (step = 0; step < 60; step++) {
        BeginLiveFrame();
        SimUpdateRaceCars();
        EXPECT_EQ(g_Cars[0].x + 2 * g_Cars[0].z, g_Cars[0].modelY);
    }
    EXPECT_EQ(25, rivalDecisions);
    roadFixture = 0;
    baseHz = 60;
    EXPECT_EQ(8 * 20, g_Camera.chase.rampPos);
    EXPECT_EQ((20 * 20) & ANGLE_MASK, g_Camera.chase.previousYaw);
    /* Unlisted camera state keeps what the retail update wrote. */
    EXPECT_EQ(7, g_Camera.chase.damping);
}

static void TestGearShiftKeepsWheelSpeed(void) {
    shiftFixture = 1;
    for (int parity = 0; parity < 2; ++parity) {
        memset(&g_PlayerCar, 0, sizeof(g_PlayerCar));
        g_PlayerCar.drive.gear = g_PlayerCar.drive.gearDisp = 1;
        SimRaceFrameBegin(0);
        BeginLiveFrame();
        if (parity) BeginLiveFrame();
        SimUpdatePlayerCar(&g_PlayerCar);
        EXPECT_EQ(800, g_PlayerCar.drive.engineLoad);
        EXPECT_EQ(10, g_PlayerCar.drive.clutch);
        for (int i = 0; i < 8; ++i) {
            BeginLiveFrame();
            SimUpdatePlayerCar(&g_PlayerCar);
            EXPECT_EQ(4000 + 300 * g_PlayerCar.drive.clutch, g_PlayerCar.drive.engineRpm);
            EXPECT_EQ(600 * g_PlayerCar.drive.engineRpm, g_PlayerCar.drive.drivetrainTorque);
        }
    }
    shiftFixture = 0;
}

static void TestGroundHeightAtSubstepPosition(void) {
    roadFixture = 1;
    memset(&g_PlayerCar, 0, sizeof(g_PlayerCar));
    g_PlayerCar.y = -3;
    g_PlayerCar.z = 10;
    SimRaceFrameBegin(0);
    for (int step = 0; step < 8; step++) {
        BeginLiveFrame();
        SimUpdatePlayerCar(&g_PlayerCar);
        EXPECT_EQ(g_PlayerCar.x + 2 * g_PlayerCar.z, g_PlayerCar.modelY);
        EXPECT_EQ(g_PlayerCar.modelY - 3, g_PlayerCar.y);
    }
    roadFixture = 0;
}

static void TestSkidRecoveryTimerAtEverySubstep(void) {
    recoveryFixture = 1;
    for (baseHz = 50; baseHz <= 60; baseHz += 10) {
        SimRaceFrameBegin(0);
        for (int tick = 0; tick < 12; ++tick) {
            memset(&g_PlayerCar, 0, sizeof(g_PlayerCar));
            g_PlayerCar.drive.launchSpeed = 120;
            g_PlayerCar.drive.bodyLiftOffset = 20;
            g_PlayerCar.drive.yawOffset = -80;
            g_PlayerCar.drive.jumpTimer = 1;
            g_PlayerCar.drive.motionState = CAR_MOTION_AIRBORNE;
            BeginLiveFrame();
            SimUpdatePlayerCar(&g_PlayerCar);
            EXPECT_EQ(CAR_MOTION_DRIVING, g_PlayerCar.drive.motionState);
            EXPECT_EQ(0, g_PlayerCar.drive.jumpTimer);
            EXPECT_EQ(0, g_PlayerCar.drive.launchSpeed);
            EXPECT_EQ(0, g_PlayerCar.drive.bodyLiftOffset);
            EXPECT_EQ(0, g_PlayerCar.drive.yawOffset);
        }
    }
    baseHz = 60;
    recoveryFixture = 0;
}

static void TestPedalAndShiftEdges(void) {
    pedalFixture = 1;
    for (baseHz = 50; baseHz <= 60; baseHz += 10) {
        SimRaceFrameBegin(0);
        for (int tick = 0; tick < 12; ++tick) {
            memset(&g_PlayerCar, 0, sizeof(g_PlayerCar));
            g_PlayerCar.drive.coastFrames = 12;
            g_PlayerCar.drive.acceleratorLatch = 1;
            g_PlayerCar.drive.clutch = 1;
            g_PlayerCar.drive.engineLoad = 320;
            g_PlayerCar.speed = 50;
            g_SteerHoldFrames = 40;
            BeginLiveFrame();
            SimUpdatePlayerCar(&g_PlayerCar);
            EXPECT_EQ(600, g_PlayerCar.drive.launchEnergy);
            EXPECT_EQ(0, g_PlayerCar.drive.coastFrames);
            EXPECT_EQ(-10, g_SteerHoldFrames);
            EXPECT_EQ(g_PlayerCar.drive.clutch == 0, g_PlayerCar.drive.drivetrainCoupled);
            EXPECT_EQ(g_PlayerCar.drive.clutch == 0 ? 0 : 320, g_PlayerCar.drive.engineLoad);
        }
        g_PlayerCar.drive.acceleratorLatch = 0;
        for (int tick = 0; tick < 12; ++tick) {
            BeginLiveFrame();
            SimUpdatePlayerCar(&g_PlayerCar);
        }
        EXPECT_EQ(baseHz / 10, g_PlayerCar.drive.coastFrames);
        EXPECT_EQ(0, g_PlayerCar.drive.launchEnergy);
    }
    baseHz = 60;
    pedalFixture = 0;
}

static void TestWheelRotationAndResets(void) {
    landingFixture = 1;
    for (baseHz = 50; baseHz <= 60; baseHz += 10) {
        memset(&g_PlayerCar, 0, sizeof(g_PlayerCar));
        g_PlayerCar.speed = 1000;
        SimRaceFrameBegin(0);
        int rotation = 0;
        for (int tick = 0; tick < 12; ++tick) {
            BeginLiveFrame();
            g_PlayerCar.drive.standingStartBounceX = g_PlayerCar.drive.standingStartBounceY = 6;
            g_PlayerCar.drive.motionState = CAR_MOTION_DRIVING;
            g_PlayerCar.drive.drivetrainTorque = 50000;
            g_PlayerCar.verticalMotionState = CAR_VERTICAL_FALLING;
            g_PlayerCar.verticalPitch = 60;
            g_PlayerCar.verticalRoll = -42;
            g_AutoShiftCooldown = 13;
            g_GripLossTimer = 8;
            SimUpdatePlayerCar(&g_PlayerCar);
            rotation = (rotation + 3000 * baseHz / 120) & ANGLE_MASK;
            EXPECT_EQ(rotation | CAR_WHEEL_BLUR_FLAG, g_PlayerCar.wheelRotation);
            EXPECT_EQ(0, g_PlayerCar.drive.standingStartBounceX);
            EXPECT_EQ(0, g_PlayerCar.drive.standingStartBounceY);
            EXPECT_EQ(73500, g_PlayerCar.drive.drivetrainTorque);
            EXPECT_EQ(0, g_PlayerCar.verticalPitch);
            EXPECT_EQ(0, g_PlayerCar.verticalRoll);
            EXPECT_EQ(0, g_AutoShiftCooldown);
            EXPECT_EQ(0, g_GripLossTimer);
        }
    }
    landingFixture = 0;
    baseHz = 60;
}

static void TestClutchDuration(void) {
    pedalFixture = 1;
    for (baseHz = 50; baseHz <= 60; baseHz += 10) {
        int ticks = baseHz == 50 ? 24 : 20;
        for (int start = 0; start < 12; ++start) {
            SimRaceFrameBegin(0);
            for (int i = 0; i < start; ++i) BeginLiveFrame();
            memset(&g_PlayerCar, 0, sizeof(g_PlayerCar));
            g_PlayerCar.drive.clutch = 10;
            g_PlayerCar.drive.engineLoad = 320;
            for (int i = 1; i <= ticks; ++i) {
                BeginLiveFrame();
                SimUpdatePlayerCar(&g_PlayerCar);
                EXPECT_EQ(i == ticks, g_PlayerCar.drive.drivetrainCoupled);
                EXPECT_EQ(i == ticks ? 0 : 320, g_PlayerCar.drive.engineLoad);
            }
        }
    }
    baseHz = 60;
    pedalFixture = 0;
}

static void TestContactSpeedImpulse(void) {
    wallFixture = 1;
    for (baseHz = 50; baseHz <= 60; baseHz += 10) {
        SimRaceFrameBegin(0);
        memset(&g_PlayerCar, 0, sizeof(g_PlayerCar));
        g_PlayerCar.speed = 4000;
        for (int tick = 0; tick < 60; ++tick) {
            BeginLiveFrame();
            SimUpdatePlayerCar(&g_PlayerCar);
            if (!tick) EXPECT_EQ(3928, g_PlayerCar.speed);
        }
        EXPECT_EQ(4000 - 72 * (baseHz / 2), g_PlayerCar.speed);
        EXPECT_EQ(-150 * (baseHz / 2), g_PlayerCar.drive.drivetrainTorque);
    }
    wallFixture = 0;
    baseHz = 60;
}

static void TestBrakeRpmSampling(void) {
    GameCarDrive drive = {0};
    baseHz = 50;
    SimRaceFrameBegin(0);
    BeginLiveFrame();
    drive.brakeInput = 128;
    drive.engineRpm = 5000;
    EXPECT_EQ(5000, SimRaceBrakeRpm(&drive));
    BeginLiveFrame();
    drive.engineRpm = 4900;
    EXPECT_EQ(5000, SimRaceBrakeRpm(&drive));
    BeginLiveFrame();
    drive.brakeInput = 0;
    EXPECT_EQ(4900, SimRaceBrakeRpm(&drive));
    BeginLiveFrame();
    drive.brakeInput = 200;
    drive.engineRpm = 4750;
    EXPECT_EQ(4750, SimRaceBrakeRpm(&drive));
    BeginLiveFrame();
    drive.clutch = 1;
    drive.engineRpm = 4000;
    EXPECT_EQ(4000, SimRaceBrakeRpm(&drive));
    BeginLiveFrame();
    drive.clutch = 0;
    drive.engineRpm = 4500;
    EXPECT_EQ(4500, SimRaceBrakeRpm(&drive));
    SimRaceFrameBegin(0);
    baseHz = 60;
}

int main(void) {
    for (baseHz = 50; baseHz <= 60; baseHz += 10) {
        SimRaceFrameBegin(0);
        memset(&g_PlayerCar, 0, sizeof(g_PlayerCar));
        g_PlayerCar.bodyYaw = 4050;
        g_PlayerCar.headingAngle = 1000;
        g_PlayerCar.drive.motionState = CAR_MOTION_TAKEOFF;
        for (slideFixture = 1; slideFixture <= 2; ++slideFixture) {
            BeginLiveFrame();
            SimUpdatePlayerCar(&g_PlayerCar);
            EXPECT_EQ(g_PlayerCar.bodyYaw, g_PlayerCar.drive.targetHeading);
        }
        EXPECT_EQ(1, ((g_PlayerCar.headingAngle - g_PlayerCar.bodyYaw) & ANGLE_MASK) < 32);
    }
    slideFixture = 0;
    baseHz = 60;
    TestBrakeRpmSampling();


    TestContactSpeedImpulse();
    TestClutchDuration();
    TestWheelRotationAndResets();
    TestPedalAndShiftEdges();
    TestSkidRecoveryTimerAtEverySubstep();
    TestGroundHeightAtSubstepPosition();
    TestHalfDelta();
    TestBlendFields();
    TestFrameSequence();
    TestPalCadence();
    TestPadEdges();
    TestRetailPassThrough();
    TestDoubleTracksRetail();
    TestRivalsAndCamera();
    TestGearShiftKeepsWheelSpeed();
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
