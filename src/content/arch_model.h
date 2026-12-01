#ifndef RAGE_ARCH_MODEL_H
#define RAGE_ARCH_MODEL_H
#include "render/rmesh.h"
enum { RAGE_ARCH_TRIANGLE_BUDGET = 3000 };
typedef struct RageArchModel { RageRuntimeVertex *vertices; uint32_t count,capacity; } RageArchModel;
/* Local X across the road, Y up from the original foundation, Z through
 * the passage. Materials: limestone, relief, rosette, cut stone, frieze. */
int RageArchModelBuild(RageArchModel *model);
void RageArchModelFree(RageArchModel *model);
#endif
