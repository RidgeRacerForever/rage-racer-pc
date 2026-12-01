#include "handling.h"
#include <stdio.h>
#include <stdint.h>

/* Captured by running carparam.c and carphys1/2.c from Type 4 PC at 32c693bf
 * with the same synthetic car, course heading and PSY-Z trigonometry. Each
 * digest covers all 500 states, including slide exit and both shift directions. */
static int compareDrive(int grip, int analog, uint32_t expected) {
    R4Drive drive = {0};
    R4Handling handling = {650, 32,  128,  320,   1000, grip ? 8 : 0, 1000,         980,
                           24,  100, 1000, 10000, 16,   24,           grip ? 3 : 0, 0};
    R4Gear gears[7] = {0};
    for (int gear = 1; gear <= 2; ++gear) {
        gears[gear].rate = 1100 * gear;
        gears[gear].speed = 160 * gear;
        for (int band = 0; band <= 20; ++band)
            gears[gear].torque[band] = 100 + band;
    }
    uint32_t hash = 2166136261u;
    for (int tick = 0; tick < 500; ++tick) {
        int phase = tick % 100;
        R4DriveInput input = {.grounded = 1,
                              .racing = 1,
                              .analog = analog,
                              .gear = tick >= 320 && tick < 420 ? 2 : 1,
                              .steer = phase < 55   ? 0
                                       : phase < 85 ? -110
                                                    : 60,
                              .throttle = phase < 60 || phase > 69 ? 256 : 0,
                              .brake = phase == 64 ? 256 : 0,
                              .roadHeading = (4000 + tick) & 4095,
                              .lateralOffset = 120};
        R4DriveStep(&drive, &handling, gears, &input);
        int fields[] = {drive.rpm,           drive.speed,     drive.yaw,       drive.heading & 4095,
                        drive.target & 4095, drive.velocityX, drive.velocityZ, drive.slide};
        for (unsigned n = 0; n < sizeof(fields) / sizeof(fields[0]); n++)
            hash = (hash ^ (uint32_t)fields[n]) * 16777619u;
    }
    if (hash == expected)
        return 1;
    fprintf(stderr, "R4 handling mismatch: grip=%d analog=%d digest=%08x expected=%08x\n", grip,
            analog, (unsigned)hash, (unsigned)expected);
    return 0;
}
int main(void) {
    return !(compareDrive(0, 0, 0x24d196a6u) && compareDrive(0, 1, 0x34e682e8u) &&
             compareDrive(1, 0, 0x3e486f99u) && compareDrive(1, 1, 0x856b6e67u));
}
