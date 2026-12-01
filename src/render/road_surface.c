#include "road_surface.h"
#include "rmesh.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Modern track models append a count of the leading spatial chunks whose
 * triangles form the drivable surface. The same indices go to the GPU. */
uint32_t RuntimeMeshRoadChunks(const RageRuntimeMesh *mesh) {
    if (!mesh)
        return 0;
    size_t end = mesh->indicesOffset + (size_t)mesh->indexCount * 4;
    if (end > mesh->size || mesh->size - end < 12 ||
        (mesh->size - end != 12 && !mesh->roadPaint))
        return 0;
    end = mesh->size - 12;
    if (memcmp(mesh->bytes + end, "RRROAD01", 8))
        return 0;
    uint32_t chunks = (uint32_t)mesh->bytes[end + 8] | ((uint32_t)mesh->bytes[end + 9] << 8) |
                      ((uint32_t)mesh->bytes[end + 10] << 16) | ((uint32_t)mesh->bytes[end + 11] << 24);
    return chunks <= mesh->meshCount ? chunks : 0;
}

static int SampleRoadContact(const RageRuntimeMesh *mesh, double x, double z, double referenceY,
                             RageRoadContact *contact, int chassisPose) {
    uint32_t chunks = RuntimeMeshRoadChunks(mesh);
    double best = HUGE_VAL;
    for (uint32_t i = 0; i < chunks; i++) {
        uint32_t start, count;
        if (mesh->bounds && mesh->bounds[i].valid) {
            const RageRuntimeMeshBounds *b = &mesh->bounds[i];
            if (fabs(x - b->center[0]) > b->radius + 0.001 || fabs(z - b->center[2]) > b->radius + 0.001)
                continue;
        }
        if (!RuntimeMeshRange(mesh, i, &start, &count))
            return 0;
        for (uint32_t k = 0; k < count; k += 3) {
            RageRuntimeVertex v[3];
            for (int j = 0; j < 3; j++) {
                uint32_t index;
                if (!RuntimeMeshIndex(mesh, start + k + j, &index) ||
                    !RuntimeMeshVertex(mesh, index, &v[j]))
                    return 0;
            }
            const float *a = v[0].position, *b = v[1].position, *c = v[2].position;
            double bx = b[0] - a[0], bz = b[2] - a[2], cx = c[0] - a[0], cz = c[2] - a[2];
            double det = bx * cz - bz * cx;
            if (fabs(det) < 1e-12)
                continue;
            double u = ((x - a[0]) * cz - (z - a[2]) * cx) / det;
            double w = (bx * (z - a[2]) - bz * (x - a[0])) / det;
            // Adjacent triangles share the exact same float endpoints. Only
            // allow roundoff of the double-precision edge calculation.
            if (u < -1e-12 || w < -1e-12 || u + w > 1. + 1e-12)
                continue;
            double by = b[1] - a[1], cy = c[1] - a[1], height = a[1] + u * by + w * cy;
            double error = fabs(height - referenceY);
            if (error >= best)
                continue;
            best = error;
            contact->height = height;
            contact->dyDx = (by * cz - cy * bz) / det;
            contact->dyDz = (bx * cy - cx * by) / det;
            if (chassisPose && v[0].material != UINT32_MAX &&
                (v[0].material & RAGE_RUNTIME_MATERIAL_METADATA)) {
                double normal[3];
                for (int j = 0; j < 3; j++)
                    normal[j] = (1 - u - w) * v[0].normal[j] + u * v[1].normal[j] + w * v[2].normal[j];
                if (normal[1] > .5) {
                    contact->dyDx = -normal[0] / normal[1];
                    contact->dyDz = -normal[2] / normal[1];
                }
            }
        }
    }
    return best < HUGE_VAL;
}

int RuntimeMeshRoadContact(const RageRuntimeMesh *mesh, double x, double z, double referenceY,
                           RageRoadContact *contact) {
    return SampleRoadContact(mesh,x,z,referenceY,contact,0);
}

typedef struct RoadSpanPiece {
    double lo, hi, y0, y1;
} RoadSpanPiece;

static int OrderRoadSpan(const void *a, const void *b) {
    const RoadSpanPiece *l = a, *r = b;
    return l->lo < r->lo ? -1 : l->lo > r->lo ? 1 : 0;
}
static double SpanY(const RoadSpanPiece *s, double t) {
    return s->y0 + (s->y1 - s->y0) * ((t - s->lo) / (s->hi - s->lo));
}

/* Intersect a lateral line through the route centre with the rendered faces.
 * Follow connected intervals on this deck so a bridge or a nearby hairpin
 * cannot widen the current driving lane. The direction is a unit XZ vector. */
int RuntimeMeshRoadSpan(const RageRuntimeMesh *mesh, double x, double z, double y, double dx, double dz,
                        double *left, double *right) {
    RageRoadContact anchor;
    if (!RuntimeMeshRoadContact(mesh, x, z, y, &anchor))
        return 0;
    RoadSpanPiece local[64], *pieces = local;
    size_t used = 0, capacity = 64;
    uint32_t chunks = RuntimeMeshRoadChunks(mesh);
    for (uint32_t i = 0; i < chunks; i++) {
        if (mesh->bounds && mesh->bounds[i].valid) {
            const RageRuntimeMeshBounds *b = &mesh->bounds[i];
            if (fabs((b->center[0] - x) * dz - (b->center[2] - z) * dx) > b->radius + .01)
                continue;
        }
        uint32_t first, count;
        if (!RuntimeMeshRange(mesh, i, &first, &count))
            continue;
        for (uint32_t k = 0; k < count; k += 3) {
            double t[3], n[3], height[3], lo = HUGE_VAL, hi = -HUGE_VAL, yl = 0, yh = 0;
            for (int j = 0; j < 3; j++) {
                RageRuntimeVertex v;
                uint32_t idx;
                if (!RuntimeMeshIndex(mesh, first + k + j, &idx) || !RuntimeMeshVertex(mesh, idx, &v))
                    goto done;
                double vx = v.position[0] - x, vz = v.position[2] - z;
                t[j] = vx * dx + vz * dz;
                n[j] = vx * dz - vz * dx;
                height[j] = v.position[1];
            }
            for (int j = 0; j < 3; j++) {
                int h = (j + 1) % 3;
                if ((n[j] > 0 && n[h] > 0) || (n[j] < 0 && n[h] < 0))
                    continue;
                double f = n[j] == n[h] ? 0 : n[j] / (n[j] - n[h]);
                double at = t[j] + f * (t[h] - t[j]), py = height[j] + f * (height[h] - height[j]);
                if (at < lo) {
                    lo = at;
                    yl = py;
                }
                if (at > hi) {
                    hi = at;
                    yh = py;
                }
            }
            if (hi - lo <= 1e-8)
                continue;
            if (used == capacity) {
                if (capacity > SIZE_MAX / 2 / sizeof(*pieces))
                    goto done;
                RoadSpanPiece *newPieces = malloc(capacity * 2 * sizeof(*pieces));
                if (!newPieces)
                    goto done;
                memcpy(newPieces, pieces, used * sizeof(*pieces));
                if (pieces != local)
                    free(pieces);
                pieces = newPieces;
                capacity *= 2;
            }
            pieces[used++] = (RoadSpanPiece){lo, hi, yl, yh};
        }
    }
    qsort(pieces, used, sizeof(*pieces), OrderRoadSpan);
    double low = 0, high = 0, lowY = anchor.height, highY = anchor.height;
    for (size_t j = 0; j < used; j++) {
        const RoadSpanPiece *s = &pieces[j];
        if (s->lo > high + .015 || s->hi <= high || fabs(SpanY(s, high) - highY) > .1)
            continue;
        high = s->hi;
        highY = s->y1;
    }
    for (size_t j = used; j > 0; j--) {
        const RoadSpanPiece *s = &pieces[j - 1];
        if (s->hi < low - .015 || s->lo >= low || fabs(SpanY(s, low) - lowY) > .1)
            continue;
        low = s->lo;
        lowY = s->y0;
    }
    if (pieces != local)
        free(pieces);
    if (high <= low)
        return 0;
    *left = -low;
    *right = high;
    return 1;
done:
    if (pieces != local)
        free(pieces);
    return 0;
}

int RoadGameHeight(const RageRuntimeMesh *mesh, int32_t x, int32_t z, int32_t referenceY,
                   int32_t *height, int32_t *dx, int32_t *dz) {
    RageRoadContact hit;
    if (!SampleRoadContact(mesh, x, -(double)z, -(double)referenceY, &hit, 1))
        return 0;
    *height = (int32_t)lround(-hit.height);
    *dx = (int32_t)lround(-4096 * fmax(-16., fmin(16., hit.dyDx)));
    *dz = (int32_t)lround(4096 * fmax(-16., fmin(16., hit.dyDz)));
    return 1;
}
int RoadGameWidths(const RageRuntimeMesh *mesh, int32_t x, int32_t z, int32_t y, int32_t lateral,
                   int32_t sine, int32_t cosine, int16_t *left, int16_t *right) {
    double length = hypot(sine, cosine), l, r;
    if (!length)
        return 0;
    double dx = -sine / length, dz = -cosine / length;
    if (!RuntimeMeshRoadSpan(mesh, x - lateral * dx, -(double)z - lateral * dz, -(double)y, dx, dz, &l,
                             &r) ||
        l > INT16_MAX || r > INT16_MAX)
        return 0;
    *left = (int16_t)lround(l);
    *right = (int16_t)lround(r);
    return 1;
}
