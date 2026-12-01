/* Adapted from ridge-racer-type-4-pc 32c693bf, main/car/carparam.c,
 * carphys1.c, carphys2.c and carsteer.c. Keep the integer operation order:
 * low-speed steering, pedal edges, clutch slip and slide exit depend on it. */
#include "handling.h"
#include "game/angle.h"
#include "game/render.h"
#include <stdlib.h>

static int clamp(int value, int lo, int hi) { return value < lo ? lo : value > hi ? hi : value; }
static int pedalEdge(int edge, int pressure) {
    if (!edge)
        return pressure >= 133;
    if (edge == 1)
        return 2;
    return pressure < 124 ? 0 : edge;
}
static int follow(int difference, int divisor) {
    return abs(difference) < divisor ? difference >> 1 : difference / divisor;
}

static void steering(R4Drive *d, const R4Handling *h, const R4DriveInput *i) {
    int limit = h->steeringGain * (i->analog ? 6144 : 5120) / 1000;
    if (!i->racing)
        d->steering = 0;
    else if (i->analog)
        d->steering = limit * i->steer / 127;
    else if (!i->steer)
        d->steering /= 2;
    else if ((i->steer < 0 && d->steering > 0) || (i->steer > 0 && d->steering < 0))
        d->steering = 0;
    else if ((i->steer < 0 && d->steering > -limit) || (i->steer > 0 && d->steering < limit))
        d->steering += i->steer < 0 ? -1280 : 1280;
    if (!i->racing || !i->grounded)
        return;
    int turn = d->steering * d->steeringGrip;
    if (d->starting && d->speed < 512)
        turn = turn / 256 * d->speed / 2;
    else if (!d->slide && !d->starting && d->speed < 256)
        turn = turn / 256 * d->speed;
    d->target = (d->target + turn / 65536) & 4095;
}

static int engine(R4Drive *d, const R4Handling *h, const R4Gear gears[7], const R4DriveInput *i) {
    const R4Gear *gear = &gears[i->gear];
    int grip = h->grip;
    int budget = 380 - (i->throttle * 100 >> 8) + d->recovery * 3 +
                 i->brake * 100 * h->brakeBalance / 256000;
    if (h->gripMode) {
        budget = 300 + (d->speed >= 801 ? d->rollLoad : 0);
        if (d->rollLoad > 0)
            grip += d->rollLoad * h->rollFactor >> 2;
    }
    int bank = (d->steering < 0 ? 1 : d->steering > 0 ? -1 : 0) * i->bank;
    if (bank > 0)
        budget += clamp(bank, 0, h->maxBank) * h->bankFactor / 1000;
    d->steeringGrip += ((budget * grip / 1000 - d->steeringGrip) * 28) / 32;

    int ratio = gear->rate;
    int load = (ratio * d->rpm - d->product) / ratio;
    if (d->previousGear && d->previousGear != i->gear) {
        d->shiftTicks = 10;
        d->shiftLoad = load / 10;
        d->upshift = i->gear > d->previousGear;
        d->recoveryLoad =
            (d->rpm - d->speed * 10000 / (gear->speed * 1168 / 160)) / (d->recovery + 1);
    }
    if (d->shiftTicks) {
        --d->shiftTicks;
        load = d->shiftLoad;
        if (d->upshift && i->gear > 1)
            ratio = (ratio * (10 - d->shiftTicks) + gears[i->gear - 1].rate * d->shiftTicks) / 10;
    }
    d->previousGear = i->gear;
    if (d->recovery)
        load += d->recoveryLoad;
    int torque = 9900 - d->rpm;
    if (d->rpm < 10000) {
        int band = d->rpm / 500, fraction = d->rpm % 500;
        int lower = gear->torque[band];
        if (i->gear == 1 && band < 8)
            lower *= 3;
        torque = (lower * (500 - fraction) + gear->torque[band + 1] * fraction) / 500;
    }
    int thrust = (torque * i->throttle) >> 8;
    if (!d->slide && i->grounded)
        load += d->rpm / 256 + ((d->rpm * i->brake / 256) * h->brakeBalance) / 32000;
    if (torque <= 0 || i->throttle < 127)
        load += abs(torque) / 2;
    int slip = GetAngleDistance(d->yaw, d->heading);
    load += (slip > 1024 ? 2048 - slip : slip) >> 8;
    if (!d->slide && !d->starting)
        load += abs(d->steering / (i->analog ? 2 : 1)) / h->steeringDrag;
    thrust = thrust * (1000 + clamp(i->pitch, -200, 100)) / 1000;
    d->rpm = clamp(d->rpm + thrust - load, 0, 15000);
    d->product = d->rpm * ratio;
    int acceleration = d->product >> 17;
    if (!i->grounded || d->wasAirborne) {
        d->speed = d->speed * 999 / 1000;
        acceleration = 0;
        if (i->grounded) {
            d->recovery = 30;
            d->recoveryLoad = (d->rpm - d->speed * 10000 / (gear->speed * 1168 / 160)) / 30;
        }
    } else if (d->slide) {
        int drag = (4096 - rcos(d->yaw - d->heading)) * 100 >> 12;
        d->speed = d->speed * (9000 + h->slideRetention - drag) / 10000;
        acceleration = 0;
    } else {
        d->speed -= (d->speed * 6 / 100) * (30 - d->recovery) / 30;
        acceleration = acceleration * (30 - d->recovery) / 30;
    }
    if (d->speed < 8)
        d->heading = d->yaw;
    d->wasAirborne = !i->grounded;
    return acceleration;
}

static void normal(R4Drive *d, const R4Handling *h, const R4DriveInput *i, int acceleration) {
    int turn = GetAngleDelta(d->yaw, d->target);
    d->yaw = (d->yaw + follow(turn, 4)) & 4095;
    if (d->recovery > 0)
        --d->recovery;
    d->speed += acceleration * rcos(d->heading - d->yaw) / 4096;
    if (!h->gripMode && d->recovery)
        d->heading += ((GetAngleDelta(d->heading, i->roadHeading) * d->recovery) >> 2) / 60;
    int damping = 4 + d->recovery;
    if (h->gripMode) {
        int shift = d->rollLoad < 0 ? (d->speed < 960 ? 4 : 3) : 2;
        damping = 4 + (abs(d->pitchLoad) >> shift) / (h->headingDamping + 1);
    } else if (h->headingDamping > 0)
        damping += abs(d->pitchLoad) / h->headingDamping;
    if (i->grounded)
        d->heading += follow(GetAngleDelta(d->heading, d->yaw), damping);
    d->heading &= 4095;
    d->velocityX = d->speed * rsin(d->heading) >> 8;
    d->velocityZ = d->speed * rcos(d->heading) >> 8;
    if (h->gripMode) {
        int assist = GetAngleDelta(d->heading, i->roadHeading) * h->gripAssist /
                     (d->rollLoad > 0 ? 400 - d->rollLoad : 540);
        int amount = clamp(abs(i->lateralOffset) * h->gripMode >> 7, 0, 1024);
        int angle = clamp(GetAngleDistance(d->heading, d->yaw), 0, 1024);
        d->heading = (d->heading + ((assist * angle / 1024) * amount >> 10)) & 4095;
        return;
    }
    if (d->throttleEdge == 1) {
        d->energy = d->speed * abs(turn) * d->coast / 64;
    } else if (i->throttle < 128 && d->brakeEdge == 1) {
        d->energy = d->speed * abs(turn) / 5;
    } else {
        if (i->throttle < 128 && !d->recovery && d->coast < 60)
            ++d->coast;
        return;
    }
    d->coast = 0;
    if (d->speed <= 960 || d->energy <= h->slideThreshold)
        return;
    d->slide = 1;
    d->slideDivisor = 512;
    int gain = 1000 - (h->grip - 1000) * 8;
    d->spin = turn * (gain < 1000 ? 1000 : gain) / 1000 * 64;
    d->entryOffset = (int16_t)(turn * (i->backwards ? -i->lateralOffset : i->lateralOffset) / 16);
}

static void slide(R4Drive *d, const R4Handling *h, const R4Gear *gear, const R4DriveInput *i) {
    int turn = GetAngleDelta(d->yaw, d->target);
    d->target = (d->yaw + clamp(turn, -1024, 1024)) & 4095;
    if (i->grounded)
        d->yaw += follow(turn, 20);
    int slip = GetAngleDelta(d->heading, d->yaw);
    int angle = i->grounded ? abs(slip) : 512;
    int entry = d->entryOffset >> 8;
    if (entry < 0)
        entry >>= 2;
    int edge = clamp(abs(i->lateralOffset) - entry, 0, 1024);
    if (abs(slip) <= 1536 && i->grounded) {
        d->heading += follow(slip, h->slideHeadingDivisor);
        d->heading +=
            ((GetAngleDelta(d->heading, i->roadHeading) * h->trackAssist >> 8) * edge) / 1024;
    }
    d->heading &= 4095;
    d->speed -= edge / 256;
    d->velocityX = d->speed * rsin(d->heading) >> 8;
    d->velocityZ = d->speed * rcos(d->heading) >> 8;
    d->yaw = (d->yaw + d->spin / (d->slideDivisor + angle / 2)) & 4095;
    d->energy -= 384 + (angle >> 2) + (d->speed < 840 ? (840 - d->speed) * 8 : 0);
    d->spin = clamp(d->spin + d->steering / (h->slideSteeringDivisor + 8), -38400, 38400);
    if (d->steering && d->slideDivisor > h->minSlideDivisor)
        d->slideDivisor -= 8;
    if (i->throttle < 128) {
        d->energy -= 128;
        d->spin = d->spin * 31 / 32;
    } else if (d->throttleEdge == 1)
        d->spin += d->spin >> 9;
    if (d->energy < 0) {
        d->target = d->yaw;
        d->slide = 0;
        d->recovery = 30;
        d->recoveryLoad = (d->rpm - d->speed * 10000 / (gear->speed * 1168 / 160)) / 30;
    }
}

void R4DriveStep(R4Drive *d, const R4Handling *h, const R4Gear gears[7], const R4DriveInput *i) {
    int oldSpeed = d->speed;
    if (i->racing && d->starting && !d->launched) {
        d->launched = 1;
        d->wheelspin = d->rpm - 6500;
        if (i->gear >= 2)
            d->product = 0;
        if (d->wheelspin < 0) {
            d->wheelspin >>= 2;
            d->product = d->product * 7 / 10;
        } else {
            d->rpm -= d->wheelspin;
            d->product -= d->wheelspin;
        }
    }
    steering(d, h, i);
    d->throttleEdge = pedalEdge(d->throttleEdge, i->throttle);
    d->brakeEdge = pedalEdge(d->brakeEdge, i->brake);
    int acceleration = engine(d, h, gears, i);
    if (!i->racing) {
        d->speed = d->velocityX = d->velocityZ = 0;
        return;
    }
    if (d->starting) {
        d->yaw += GetAngleDelta(d->yaw, d->target) / 4;
        d->heading += GetAngleDelta(d->heading, d->yaw) / 10;
        d->speed /= 10;
        d->velocityX = d->speed * rsin(d->heading) >> 8;
        d->velocityZ = d->speed * rcos(d->heading) >> 8;
        if (d->wheelspin > 0) {
            d->wheelspin -= 48 + i->brake * 2 + (i->throttle < 128 ? 48 : 0);
            d->target += (d->wheelspin >> 10) * i->spinDirection;
            if (i->gear >= 2)
                d->speed = d->product = d->wheelspin = 0;
        } else
            d->starting = 0;
    } else if (d->slide)
        slide(d, h, &gears[i->gear], i);
    else
        normal(d, h, i, acceleration);
    if (!i->throttle && d->speed < 32)
        d->speed >>= 1;
    int load = (oldSpeed - d->speed) * 4;
    int lateral = GetAngleDelta(d->heading, d->yaw) * 4;
    lateral = lateral * (d->speed < 1000 ? 1 : 1000) / 1800;
    d->rollLoad = (d->rollLoad + (load < -16 ? -16 : load > 16 ? 16 : 0)) * 26 / 32;
    d->pitchLoad = (d->pitchLoad + (lateral < -32 ? -32 : lateral > 32 ? 32 : 0)) * 24 / 32;
}
