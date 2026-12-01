#ifndef RAGE_ROAD_SURFACE_H
#define RAGE_ROAD_SURFACE_H
#include <stdint.h>
struct RageRuntimeMesh;
typedef struct RageRoadContact {
    double height, dyDx, dyDz;
} RageRoadContact;
uint32_t RuntimeMeshRoadChunks(const struct RageRuntimeMesh *mesh);
int RuntimeMeshRoadContact(const struct RageRuntimeMesh *mesh, double x, double z, double referenceY,
                           RageRoadContact *contact);

int RuntimeMeshRoadSpan(const struct RageRuntimeMesh *mesh, double x, double z, double y, double dx,
                        double dz, double *left, double *right);

int RoadGameHeight(const struct RageRuntimeMesh *mesh, int32_t x, int32_t z, int32_t referenceY,
                   int32_t *height, int32_t *dx, int32_t *dz);
int RoadGameWidths(const struct RageRuntimeMesh *mesh, int32_t x, int32_t z, int32_t y, int32_t lateral,
                   int32_t sine, int32_t cosine, int16_t *left, int16_t *right);
#endif
