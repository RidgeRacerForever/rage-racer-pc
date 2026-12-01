#ifndef RAGE_R4_HANDLING_H
#define RAGE_R4_HANDLING_H
#include <stdint.h>

/* R4 player dynamics. Angular units are 1/4096 turn; speed is 1168/160 per km/h.
 * One call advances one original physics tick. Road and input come from the host. */
typedef struct {
    int grip, trackAssist, minSlideDivisor, steeringDrag, steeringGain, gripMode;
    int brakeBalance, slideRetention, slideHeadingDivisor, maxBank, bankFactor;
    int slideThreshold, rollFactor, gripAssist, headingDamping, slideSteeringDivisor;
} R4Handling;
typedef struct {
    int rate, speed, torque[21];
} R4Gear;
typedef struct {
    int speed, yaw, heading, target, rpm, product, shiftTicks, shiftLoad, upshift, previousGear;
    int steering, steeringGrip, throttleEdge, brakeEdge, coast, slide, energy, spin;
    int slideDivisor, entryOffset, recovery, recoveryLoad, pitchLoad, rollLoad;
    int velocityX, velocityZ;
    int starting, launched, wheelspin, wasAirborne;
} R4Drive;
typedef struct {
    int throttle, brake, steer, analog, gear, racing, grounded;
    int roadHeading, lateralOffset, backwards, pitch, bank, spinDirection;
} R4DriveInput;
void R4DriveStep(R4Drive *d, const R4Handling *h, const R4Gear gears[7], const R4DriveInput *i);
#endif
