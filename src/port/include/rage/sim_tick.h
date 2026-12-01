#ifndef RAGE_SIM_TICK_H
#define RAGE_SIM_TICK_H

#include <stddef.h>
#include <stdint.h>

#include "game/camera_types.h"
#include "game/car.h"
#include "game/player_car_internal.h"

/* Active races run at 60 Hz. The regional race clock, cues and replay
 * sampling advance at the original 25 or 30 Hz. */

typedef enum SimFieldKind {
    SIM_FIELD_S32,
    SIM_FIELD_S16,
    SIM_FIELD_COUNTDOWN_S16, /* loaded outright when rising; half-stepped while counting down */
    SIM_FIELD_ANGLE32 /* 12-bit angle held in an s32; delta takes the short way */
} SimFieldKind;

typedef struct SimField {
    size_t offset;
    SimFieldKind kind;
} SimField;

/* Scale a retail delta by the regional step duration, distributing rounding
 * over the steps of a complete cycle. */
int32_t SimStepDelta(int32_t delta, unsigned phase);

/* Replaces each listed field of `current` (the state after a retail step)
 * with `before` plus the scaled delta. Fields that are not listed keep the
 * value the retail step gave them. */
void SimBlendFields(void *current, const void *before, const SimField *fields,
                    size_t count, unsigned parity);

/* Start the next physics tick or reset the cycle outside active driving. */
void SimRaceFrameBegin(int live);
/* Frequency of the current race scene step, including intro and finish. */
int SimRaceFrameHz(void);
/* Sample once per player update when calculating pedal resistance. */
s32 SimRaceBrakeRpm(const GameCarDrive *drive);
/* True on physics-only ticks between regional clock updates. */
int SimRaceSubstep(void);
/* Integrate travel before track queries and boundary correction. */
s32 SimRaceTravelDelta(s32 delta);
/* True at the end of a full regional physics interval. */
int SimRaceCompletesRetailStep(void);
/* Rounding phase within the regional step cycle. */
unsigned SimRaceStepPhase(void);
/* The frame-sync threshold the race scene should wait for this frame. */
int SimRaceFrameSyncThreshold(int retailThreshold);

/* Pad edges seen on a substep are handed to the next full step. */
void SimRaceClearPadEdges(void);
void SimRaceCarryPadEdges(unsigned short *pressed);

/* Use the original step outside active driving. */
void SimUpdatePlayerCar(PlayerCarRuntime *car);
void SimUpdateRaceCars(void);
void SimUpdateCamera(Camera *camera, CameraViewMode mode, GameCarRuntime *car);

/* RAGE_PORT_RACE_TRACE=1 prints one line per live tick on stderr. */
void SimRaceTrace(void);

#endif
