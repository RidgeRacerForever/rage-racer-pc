#ifndef RAGE_RENDER_RIDE_SPRING_H
#define RAGE_RENDER_RIDE_SPRING_H

#include <math.h>

typedef struct {
    float offset;   /* Sprung body relative to the moving contact plane. */
    float velocity; /* Body velocity in world units per second. */
} RideSpring;

/* Exact critically damped response to an axle moving at constant speed
 * during this simulation tick. A sustained grade settles at zero travel. */
static inline void RideSpringStep(RideSpring *spring, float travel, float dt,
                                  float frequency, float decay, float limit) {
    float axleSpeed = travel / dt;
    float relativeSpeed = spring->velocity - axleSpeed;
    float impulse = relativeSpeed + frequency * spring->offset;
    float offset = (spring->offset + impulse * dt) * decay;
    relativeSpeed = (relativeSpeed - frequency * impulse * dt) * decay;
    if (offset > limit || offset < -limit) {
        offset = copysignf(limit, offset);
        if (offset * relativeSpeed > 0) relativeSpeed = 0;
    }
    spring->velocity = axleSpeed + relativeSpeed;
    spring->offset = offset;
}

#endif
