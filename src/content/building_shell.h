#ifndef RAGE_BUILDING_SHELL_H
#define RAGE_BUILDING_SHELL_H
#include <stddef.h>
/* Offline architectural closure only. Loop follows the existing surface edge;
 * output triangles run in the opposite direction. Coordinates are world units.
 * Horizontal caps, vertical walls and exterior sloped roof returns only. */
int BuildingShellTriangulate(const double (*points)[3], size_t count,
                             unsigned (*triangles)[3], size_t capacity,
                             size_t *triangleCount);
#endif
