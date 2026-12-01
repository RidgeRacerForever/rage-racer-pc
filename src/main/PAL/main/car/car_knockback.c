#include "game/angle.h"
#include "game/car_motion_internal.h"
#include "game/player_car_internal.h"
#include "game/integer.h"
#include "psyq/gte.h"

enum {
    LOW_SPEED_KNOCKBACK_THRESHOLD = 0x321,
    MAX_SPEED_SCALED_KNOCKBACK = 0x708,
    TRACK_BOUNDARY_KNOCKBACK_DURATION = 0x1E,
    CAR_COLLISION_KNOCKBACK_DURATION = 0x0F,
    FIXED_TRACK_KNOCKBACK_FIRST_MODE = CAR_TRACK_CONTACT_FRONT_RIGHT,
    LOW_SPEED_STRENGTH_SCALE = 50,
    KNOCKBACK_BASE_STRENGTH = 10,
    FIXED_TRIG_SCALE = 4096,
    HIGH_SPEED_STRENGTH_DIVISOR = 65536,
    SUPPLIED_VECTOR_DIVISOR = 2,
    KNOCKBACK_DECAY_NUMERATOR = 7,
    KNOCKBACK_DECAY_DENOMINATOR = 8,
    FIXED_TRACK_KNOCKBACK_STRENGTH = 20,
};

static unsigned s_playerKnockbackPhase;

static s32 TrackOutwardAngle(const GameCarRuntime *car) {
    return WrapSigned16(
        ANGLE_THREE_QUARTER_TURN - (u16)car->trackHeading);
}

/* The road-edge response points a quarter turn into the course from the
 * outward track normal. Which quarter turn is chosen depends on the side of
 * the centre line the car occupies. */
static s32 TrackBoundaryPushAngle(const GameCarRuntime *car) {
    s32 outward = TrackOutwardAngle(car);

    return (outward + (car->trackLateralOffset < 0 ? -ANGLE_QUARTER_TURN
                                                   : ANGLE_QUARTER_TURN)) &
           ANGLE_MASK;
}

static s32 TrackBoundaryPushStrength(const GameCarRuntime *car) {
    s32 outward = TrackOutwardAngle(car);
    s32 approach = GetAngleDistance(outward, car->bodyYaw);
    s32 sine = rsin(approach);
    s32 speed;

    if (car->speed < LOW_SPEED_KNOCKBACK_THRESHOLD) {
        return (sine * LOW_SPEED_STRENGTH_SCALE) / FIXED_TRIG_SCALE +
               KNOCKBACK_BASE_STRENGTH;
    }

    speed = car->speed <= MAX_SPEED_SCALED_KNOCKBACK
        ? car->speed
        : MAX_SPEED_SCALED_KNOCKBACK;
    return (speed * sine) / HIGH_SPEED_STRENGTH_DIVISOR +
           KNOCKBACK_BASE_STRENGTH;
}

static void SetKnockbackVector(GameCarRuntime *car, s32 angle, s32 strength,
                               u16 duration) {
    if (car == AsRivalCar(&g_PlayerCar)) s_playerKnockbackPhase = 0;
    car->motionActive = 1;
    car->motionTimer = duration;
    car->velocityX = WrapSigned16(
        (rsin(angle) * strength) / FIXED_TRIG_SCALE);
    car->velocityZ = WrapSigned16(
        (rcos(angle) * strength) / FIXED_TRIG_SCALE);
}

void SetCarCollisionKnockback(GameCarRuntime *car, s32 x, s32 z) {
    if (car == AsRivalCar(&g_PlayerCar)) s_playerKnockbackPhase = 0;
    car->motionActive = 1;
    car->motionTimer = CAR_COLLISION_KNOCKBACK_DURATION;
    car->velocityX = WrapSigned16(x / SUPPLIED_VECTOR_DIVISOR);
    car->velocityZ = WrapSigned16(z / SUPPLIED_VECTOR_DIVISOR);
}

static void FinishKnockbackStep(GameCarRuntime *car) {
    if (car->motionTimer <= 1) {
        car->motionActive = 0;
        car->motionTimer = 0;
    } else {
        car->motionTimer--;
    }

    car->velocityX = car->velocityX * KNOCKBACK_DECAY_NUMERATOR /
                     KNOCKBACK_DECAY_DENOMINATOR;
    car->velocityZ = car->velocityZ * KNOCKBACK_DECAY_NUMERATOR /
                     KNOCKBACK_DECAY_DENOMINATOR;
}

void ApplyCarKnockback(GameCarRuntime *car) {
    if (!car->motionActive) return;
    car->x = WrapSigned32((int64_t)car->x - car->velocityX);
    car->z = WrapSigned32((int64_t)car->z - car->velocityZ);
    FinishKnockbackStep(car);
}

/* Integrate between two points on the same displacement. Their difference
 * preserves the entire signed push even when a PAL tick straddles two steps. */
static int KnockbackTravel(int velocity, int from, int to) {
    return velocity * to / CAR_KNOCKBACK_STEP_UNITS -
           velocity * from / CAR_KNOCKBACK_STEP_UNITS;
}

void ApplyPlayerKnockback(GameCarRuntime *car, unsigned units) {
    while (car->motionActive && units > 0) {
        unsigned from = s_playerKnockbackPhase;
        unsigned span = CAR_KNOCKBACK_STEP_UNITS - from;
        if (span > units) span = units;
        unsigned to = from + span;
        car->x = WrapSigned32((int64_t)car->x - KnockbackTravel(car->velocityX, from, to));
        car->z = WrapSigned32((int64_t)car->z - KnockbackTravel(car->velocityZ, from, to));
        units -= span;
        s_playerKnockbackPhase = to;
        if (to == CAR_KNOCKBACK_STEP_UNITS) {
            FinishKnockbackStep(car);
            s_playerKnockbackPhase = 0;
        }
    }
}

void SetTrackBoundaryKnockback(GameCarRuntime *car, s32 x, s32 z,
                               CarTrackContact contact) {
    /* Track contact passes its one-based hull-corner value. The front-left
     * contact uses a speed-scaled response, the next two use fixed strength,
     * and rear-right shares the supplied-vector mode used by car collisions. */
    if ((int)contact < (int)FIXED_TRACK_KNOCKBACK_FIRST_MODE) {
        SetKnockbackVector(car, TrackBoundaryPushAngle(car),
                           TrackBoundaryPushStrength(car),
                           TRACK_BOUNDARY_KNOCKBACK_DURATION);
    } else if (contact < CAR_TRACK_CONTACT_REAR_RIGHT) {
        SetKnockbackVector(car, TrackBoundaryPushAngle(car),
                           FIXED_TRACK_KNOCKBACK_STRENGTH,
                           CAR_COLLISION_KNOCKBACK_DURATION);
    } else {
        SetCarCollisionKnockback(car, x, z);
    }
}
