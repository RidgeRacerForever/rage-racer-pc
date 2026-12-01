#ifndef RAGE_RMESH_REPLACE_H
#define RAGE_RMESH_REPLACE_H
#include "rmesh.h"
typedef struct RageRuntimeMeshReplacement {
    uint32_t part;
    RageRuntimeMesh mesh;
    const uint32_t *materials;
    size_t materialCount;
} RageRuntimeMeshReplacement;
/* Append vertices in replacement order, preserving the single-replace byte
 * layout, but allocate and validate the complete bank only once. */
void *RuntimeMeshReplaceMany(const RageRuntimeMesh *base,
    const RageRuntimeMeshReplacement *replacements, uint32_t count, size_t *size);
/* Return malloc-owned bytes. Only the selected index range is replaced;
 * other parts, including animated wheels, retain their vertices and indices. */
void *RuntimeMeshReplace(const RageRuntimeMesh *base, uint32_t part,
    const RageRuntimeMesh *replacement, const uint32_t *materials,
    size_t materialCount, size_t *size);
#endif
