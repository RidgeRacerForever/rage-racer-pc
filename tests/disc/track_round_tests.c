#include "content/track_round.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static void Near(double a, double b) { assert(fabs(a-b) < 0.000001); }
static void Put16(unsigned char *p, unsigned v) { p[0]=(unsigned char)v; p[1]=(unsigned char)(v>>8); }
static void Put32(unsigned char *p, unsigned v) {
    Put16(p,v); Put16(p+2,v>>16);
}
int main(void) {
    unsigned char bytes[52] = {0}; Road road;
    Put32(bytes,2);
    for (int i = 0; i < 2; ++i) {
        unsigned char *point = bytes+4+i*24;
        Put32(point,(unsigned)i*1000); Put16(point+8,100);
        Put16(point+10,i ? 6 : 4090);
        Put16(point+16,250); Put16(point+18,250); Put16(point+22,1000);
    }
    assert(RoadOpen(bytes,sizeof(bytes),&road));
    double onRoad[3] = {500,-100,0}, farAway[3] = {500,-100,3000};
    TrackRoundFrame frame = TrackRoundFrameAt(&road,onRoad);
    Near(frame.weight,1); Near(frame.tangent[0],1); Near(frame.tangent[1],0);
    frame=TrackRoundFrameAt(&road,farAway); Near(frame.weight,0);
    onRoad[1]=-900;
    frame=TrackRoundFrameAt(&road,onRoad); Near(frame.weight,0);
    frame=TrackRoundFrameAt(NULL,onRoad); Near(frame.weight,0);
    const double angle = 0.25, radius = 1000;
    double a[3] = {radius, 20, 0};
    double b[3] = {radius*cos(angle), 30, radius*sin(angle)};
    TrackRoundFrame f[3] = {{{0,1},1,0}, {{-sin(angle),cos(angle)},1,0}, {{0,1},1,0}};
    double delta[3], reverse[3];
    TrackRoundEdge(a, b, f[0], f[1], 0.5, delta);
    double r = hypot((a[0]+b[0])*0.5+delta[0], (a[2]+b[2])*0.5+delta[2]);
    assert(radius-hypot((a[0]+b[0])*0.5, (a[2]+b[2])*0.5) > 7);
    assert(fabs(r-radius) < 0.1);
    Near(delta[1], 0);
    for (int step = 0; step <= 16; ++step) {
        double t = step/16.0;
        TrackRoundEdge(a, b, f[0], f[1], t, delta);
        TrackRoundEdge(b, a, f[1], f[0], 1-t, reverse);
        for (int k = 0; k < 3; ++k) Near(delta[k], reverse[k]);
        if (step == 0 || step == 16)
            for (int k = 0; k < 3; ++k) Near(delta[k], 0);
    }
    double p[3][3] = {{a[0],a[1],a[2]}, {b[0],b[1],b[2]}, {800,20,0}};
    double other[3][3] = {{b[0],b[1],b[2]}, {a[0],a[1],a[2]}, {1200,20,0}};
    TrackRoundFrame backwards[3] = {f[1],f[0],f[2]};
    for (int step = 0; step <= 4; ++step) {
        double w[3] = {1-step/4.0, step/4.0, 0};
        double rw[3] = {w[1],w[0],0}, x[3], y[3];
        TrackRoundPatch(p, f, w, 7, x);
        TrackRoundPatch(other, backwards, rw, 7, y);
        for (int k = 0; k < 3; ++k) Near(x[k], y[k]);
        TrackRoundPatch(p, f, w, 6, x); /* Edge touching a rigid facade. */
        for (int k = 0; k < 3; ++k) Near(x[k], w[0]*p[0][k]+w[1]*p[1][k]);
    }
    TrackRoundFrame straight = {{0,1},1,0}, off = {{0,1},0,0};
    TrackRoundEdge(a,b,straight,straight,0.5,delta);
    for (int k = 0; k < 3; ++k) Near(delta[k],0);
    TrackRoundEdge(a,b,off,f[1],0.5,delta);
    for (int k = 0; k < 3; ++k) Near(delta[k],0);
    puts("track rounding: arc accuracy, fixed endpoints, reversed shared edges, patch continuity, straight/fade OK");
    return 0;
}
