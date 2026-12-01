#include "track_round.h"
#include <math.h>
#include <float.h>

static double Clamp(double x, double low, double high) {
    return fmin(high, fmax(low, x));
}
static double Fade(double x) {
    x = Clamp(x, 0, 1);
    return x*x*(3-2*x);
}
TrackRoundFrame TrackRoundFrameAt(const Road *road, const double p[3]) {
    TrackRoundFrame result = {{1, 0}, 0, 0};
    double nearest = DBL_MAX;
    if (!road || !p) return result;
    for (uint32_t i = 0; i < road->count; ++i) {
        RoadPoint a, b;
        if (!RoadRead(road, i, &a) ||
            !RoadRead(road, (i+1)%road->count, &b)) return result;
        double dx = (double)b.x-a.x, dz = (double)b.z-a.z;
        double length2 = dx*dx+dz*dz;
        if (length2 < 1) continue;
        double t = Clamp(((p[0]-a.x)*dx+(-p[2]-a.z)*dz)/length2, 0, 1);
        double x = a.x+t*dx, z = a.z+t*dz, y = a.y+t*(b.y-a.y);
        double lateral = hypot(p[0]-x, -p[2]-z), height = fabs(p[1]+y);
        double distance = lateral*lateral+height*height;
        if (distance >= nearest) continue;
        nearest = distance;
        result.segment = i;
        int change = ((b.angle-a.angle+6144)&4095)-2048;
        double angle = (a.angle+t*change)*(6.283185307179586/4096.0);
        result.tangent[0] = cos(angle);
        result.tangent[1] = -sin(angle);
        double width = fmax(a.leftWidth, a.rightWidth);
        /* Full strength covers asphalt, kerbs, guardrails and tunnel walls.
         * Fade before distant scenery, and separate overlapping elevations. */
        result.weight = (1-Fade((lateral-width-100)/400))*
                        (1-Fade((height-180)/400));
    }
    return result;
}
void TrackRoundEdge(const double a[3], const double b[3],
                    TrackRoundFrame fa, TrackRoundFrame fb,
                    double t, double out[3]) {
    out[0] = out[1] = out[2] = 0;
    double dx = b[0]-a[0], dz = b[2]-a[2], length = hypot(dx, dz);
    double tx = fa.tangent[0]+fb.tangent[0];
    double tz = fa.tangent[1]+fb.tangent[1], norm = hypot(tx, tz);
    double dot = fa.tangent[0]*fb.tangent[0]+fa.tangent[1]*fb.tangent[1];
    /* Never curl large scenery spans or edges across a hairpin's two arms. */
    if (length < 1 || length > 1600 || norm < 1 || dot < 0.5) return;
    tx /= norm; tz /= norm;
    double along = dx*tx+dz*tz, across = -dx*tz+dz*tx;
    double weight = fmin(fa.weight, fb.weight);
    double h0 = t*(1-t)*(1-t), h1 = -t*t*(1-t);
    out[0] = weight*(h0*(along*fa.tangent[0]-across*fa.tangent[1]-dx)+
                     h1*(along*fb.tangent[0]-across*fb.tangent[1]-dx));
    out[2] = weight*(h0*(along*fa.tangent[1]+across*fa.tangent[0]-dz)+
                     h1*(along*fb.tangent[1]+across*fb.tangent[0]-dz));
}
void TrackRoundPatch(const double p[3][3], const TrackRoundFrame f[3],
                     const double w[3], unsigned edgeMask, double out[3]) {
    for (int axis = 0; axis < 3; ++axis)
        out[axis] = w[0]*p[0][axis]+w[1]*p[1][axis]+w[2]*p[2][axis];
    for (int i = 0; i < 3; ++i) {
        if (!(edgeMask & (1u << i))) continue;
        int j = (i+1)%3;
        double sum = w[i]+w[j], delta[3];
        if (sum <= 0) continue;
        TrackRoundEdge(p[i], p[j], f[i], f[j], w[j]/sum, delta);
        for (int axis = 0; axis < 3; ++axis)
            out[axis] += sum*sum*delta[axis];
    }
}
