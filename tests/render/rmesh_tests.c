#include <stdint.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "render/rmesh.h"

static int failures;

#define EXPECT(value) do { if (!(value)) { failures++; \
    fprintf(stderr, "%s:%d: expectation failed: %s\n", __FILE__, __LINE__, #value); \
} } while (0)

static void write_u32(uint8_t *p, uint32_t value) {
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

static void TestCarMaterialRebinding(void) {
    RageRuntimeMeshLayout layout;
    uint8_t bytes[512], before[512];
    uint16_t map[64];
    RageRuntimeMesh mesh;
    EXPECT(RuntimeMeshLayout(1, 3, 3, &layout));
    memset(bytes, 0, sizeof(bytes));
    EXPECT(RuntimeMeshEncodeHeader(bytes, layout.totalSize, 1, 3, 3));
    write_u32(bytes + layout.offsetsOffset + 4, 3);
    const uint32_t materials[] = {
        RAGE_RUNTIME_MATERIAL_FOGGED | (3u << 16) | (8u * 64u + 7u),
        RAGE_RUNTIME_MATERIAL_SCROLL_U | (11u * 64u + 9u),
        UINT32_MAX
    };
    for (unsigned i = 0; i < 3; i++) {
        RageRuntimeVertex v = {.position = {(float)i, 2, 3},
            .normal = {0, 0, 1}, .color = {12, 34, 56, 255},
            .uv = {.125f, .75f}, .material = materials[i]};
        EXPECT(RuntimeVertexEncode(bytes + layout.verticesOffset + i * 40, 40, &v));
        write_u32(bytes + layout.indicesOffset + i * 4, i);
    }
    memcpy(before, bytes, sizeof(bytes));
    for (unsigned i = 0; i < 64; i++) map[i] = UINT16_MAX;
    map[7] = 2;
    /* A missing mapping on the second vertex must leave even the first intact. */
    EXPECT(!RuntimeMeshBindCarMaterials(bytes, layout.totalSize, map));
    EXPECT(!memcmp(bytes, before, sizeof(bytes)));
    map[9] = 64;
    EXPECT(!RuntimeMeshBindCarMaterials(bytes, layout.totalSize, map));
    EXPECT(!memcmp(bytes, before, sizeof(bytes)));
    map[9] = 4;
    EXPECT(RuntimeMeshBindCarMaterials(bytes, layout.totalSize, map));
    EXPECT(RuntimeMeshOpen(&mesh, bytes, layout.totalSize));
    EXPECT(RuntimeMeshCarBindings(&mesh) == 1);
    EXPECT(!memcmp(bytes, before, layout.verticesOffset));
    EXPECT(!memcmp(bytes + layout.indicesOffset, before + layout.indicesOffset,
                   layout.totalSize - layout.indicesOffset));
    for (unsigned i = 0; i < 3; i++) {
        RageRuntimeVertex v;
        EXPECT(RuntimeMeshVertex(&mesh, i, &v));
        EXPECT(!memcmp(bytes + layout.verticesOffset + i * 40,
                       before + layout.verticesOffset + i * 40, 36));
        uint32_t expected = i == 2 ? UINT32_MAX :
            (materials[i] & ~RAGE_RUNTIME_MATERIAL_INDEX_MASK) |
            RAGE_RUNTIME_MATERIAL_CAR_BANK | ((i ? 11u : 8u) * 64u) |
            (i ? 4u : 2u);
        EXPECT(v.material == expected);
    }
    memcpy(before, bytes, sizeof(bytes));
    EXPECT(!RuntimeMeshBindCarMaterials(bytes, layout.totalSize, map));
    EXPECT(!memcmp(bytes, before, sizeof(bytes)));
    write_u32(bytes + layout.verticesOffset + 40 + 36, materials[1]);
    memcpy(before, bytes, sizeof(bytes));
    EXPECT(!RuntimeMeshBindCarMaterials(bytes, layout.totalSize, map));
    EXPECT(!memcmp(bytes, before, sizeof(bytes)));
    EXPECT(!RuntimeMeshBindCarMaterials(bytes, 10, map));
    EXPECT(!RuntimeMeshBindCarMaterials(bytes, layout.totalSize, NULL));
}

static void TestOptionalRoadPaint(void) {
    uint8_t blob[256] = {0};
    RageRuntimeMesh mesh;
    RageRuntimeMeshLayout layout;
    float chart[4];
    EXPECT(RuntimeMeshLayout(1, 3, 3, &layout));
    EXPECT(RuntimeMeshEncodeHeader(blob, sizeof(blob), 1, 3, 3));
    write_u32(blob + layout.offsetsOffset + 4, 3);
    EXPECT(RuntimeMeshOpen(&mesh, blob, layout.totalSize));
    RuntimeMeshRoadPaint(&mesh, 0, chart);
    EXPECT(chart[0] == 0 && chart[3] == 0);
    uint8_t *tail = blob + layout.totalSize;
    memcpy(tail, "RRPAINT1", 8);
    write_u32(tail + 8, 1);
    write_u32(tail + 12, 0x3f800000);
    write_u32(tail + 24, 0x40000000);
    memcpy(tail + 28, "RRROAD01", 8);
    write_u32(tail + 36, 1);
    const size_t size = layout.totalSize + 40;
    EXPECT(RuntimeMeshOpen(&mesh, blob, size));
    RuntimeMeshRoadPaint(&mesh, 0, chart);
    EXPECT(chart[0] == 1 && chart[3] == 2);
    RuntimeMeshRoadPaint(&mesh, 1, chart);
    EXPECT(chart[0] == 0 && chart[3] == 0);
    EXPECT(!RuntimeMeshOpen(&mesh, blob, size - 1));
    write_u32(tail + 12, 0x7f800000);
    EXPECT(!RuntimeMeshOpen(&mesh, blob, size));
}

int main(void) {
    TestOptionalRoadPaint();
    TestCarMaterialRebinding();
    {
        RageRuntimeMeshLayout layout;
        EXPECT(RuntimeMeshLayout(1, 4, 6, &layout));
        EXPECT(layout.offsetsOffset == 24 && layout.verticesOffset == 32);
        EXPECT(layout.indicesOffset == 192 && layout.totalSize == 216);
        EXPECT(RuntimeMeshLayout(0, 0, 0, &layout));
        EXPECT(layout.verticesOffset == 28 && layout.indicesOffset == 28 && layout.totalSize == 28);
        EXPECT(!RuntimeMeshLayout(1, 4, 6, NULL));
        /* No huge allocation: validate the size arithmetic independently. */
        int large = RuntimeMeshLayout(UINT32_MAX, UINT32_MAX, UINT32_MAX, &layout);
        if (SIZE_MAX > UINT32_MAX) {
            EXPECT(large);
            EXPECT((uint64_t)layout.totalSize == UINT64_C(206158430188));
        } else {
            EXPECT(!large);
            EXPECT(layout.totalSize == 0 && layout.offsetsOffset == 0 &&
                   layout.verticesOffset == 0 && layout.indicesOffset == 0);
        }
    }
    uint8_t blob[216] = {0};
    RageRuntimeMesh mesh;
    RageRuntimeVertex vertex;
    uint32_t first, count, index;
    float center[3];
    float radius;
    float position[3] = {3.0f, 4.0f, 5.0f};
    float normal[3] = {0.0f, 1.0f, 0.0f};
    float uv[2] = {0.5f, 0.25f};
    uint32_t indices[6] = {0, 2, 1, 1, 2, 3};

    memcpy(blob, "RRMESH1", 7);
    write_u32(blob + 8, 1);
    write_u32(blob + 12, 1);
    write_u32(blob + 16, 4);
    write_u32(blob + 20, 6);
    {
        uint8_t encoded[sizeof(blob)];
        memset(encoded, 0xA5, sizeof(encoded));
        EXPECT(!RuntimeMeshEncodeHeader(NULL, sizeof(encoded), 1, 4, 6));
        EXPECT(!RuntimeMeshEncodeHeader(encoded, sizeof(encoded) - 1, 1, 4, 6));
        for (size_t i = 0; i < sizeof(encoded); ++i) EXPECT(encoded[i] == 0xA5);
        EXPECT(RuntimeMeshEncodeHeader(encoded, sizeof(encoded), 1, 4, 6));
        EXPECT(memcmp(encoded, blob, 24) == 0);
        for (size_t i = 24; i < sizeof(encoded); ++i) EXPECT(encoded[i] == 0xA5);
        /* Header success does not bless an uninitialized payload. */
        RageRuntimeMesh invalid;
        EXPECT(!RuntimeMeshOpen(&invalid, encoded, sizeof(encoded)));
        uint8_t empty[28] = {0};
        EXPECT(RuntimeMeshEncodeHeader(empty, sizeof(empty), 0, 0, 0));
        EXPECT(RuntimeMeshOpen(&invalid, empty, sizeof(empty)));
        EXPECT(invalid.meshCount == 0 && invalid.vertexCount == 0 && invalid.indexCount == 0);
    }
    write_u32(blob + 24, 0);
    write_u32(blob + 28, 6);
    memcpy(blob + 32, position, sizeof(position));
    memcpy(blob + 44, normal, sizeof(normal));
    blob[56] = 1; blob[57] = 2; blob[58] = 3; blob[59] = 255;
    memcpy(blob + 60, uv, sizeof(uv));
    write_u32(blob + 68, 7);
    memcpy(blob + 192, indices, sizeof(indices));

    EXPECT(RuntimeMeshOpen(&mesh, blob, sizeof(blob)));
    EXPECT(RuntimeMeshRange(&mesh, 0, &first, &count));
    EXPECT(first == 0 && count == 6);
    EXPECT(RuntimeMeshVertex(&mesh, 0, &vertex));
    EXPECT((int)vertex.position[0] == 3 && vertex.color[2] == 3);
    EXPECT((int)(vertex.uv[0] * 100.0f) == 50 && vertex.material == 7);
    EXPECT(RuntimeMeshIndex(&mesh, 1, &index) && index == 2);
    {
        uint8_t encoded[RAGE_RUNTIME_VERTEX_BYTES + 1];
        memset(encoded, 0xA5, sizeof(encoded));
        EXPECT(RuntimeVertexEncode(encoded, sizeof(encoded), &vertex));
        EXPECT(memcmp(encoded, blob + 32, RAGE_RUNTIME_VERTEX_BYTES) == 0);
        EXPECT(encoded[RAGE_RUNTIME_VERTEX_BYTES] == 0xA5);
        /* Independent wire bytes for 3.0f, 0.5f and the material number. */
        EXPECT(encoded[0] == 0 && encoded[1] == 0 && encoded[2] == 0x40 && encoded[3] == 0x40);
        EXPECT(encoded[28] == 0 && encoded[29] == 0 && encoded[30] == 0 && encoded[31] == 0x3F);
        EXPECT(encoded[36] == 7 && encoded[37] == 0 && encoded[38] == 0 && encoded[39] == 0);
        uint8_t saved[sizeof(encoded)];
        memcpy(saved, encoded, sizeof(saved));
        EXPECT(!RuntimeVertexEncode(encoded, RAGE_RUNTIME_VERTEX_BYTES - 1, &vertex));
        EXPECT(!RuntimeVertexEncode(encoded, sizeof(encoded), NULL));
        EXPECT(!RuntimeVertexEncode(NULL, sizeof(encoded), &vertex));
        for (unsigned i = 0; i < 8; ++i) {
            RageRuntimeVertex invalid = vertex;
            float *field = i < 3 ? &invalid.position[i] :
                i < 6 ? &invalid.normal[i - 3] : &invalid.uv[i - 6];
            *field = i % 2 ? INFINITY : NAN;
            EXPECT(!RuntimeVertexEncode(encoded, sizeof(encoded), &invalid));
            EXPECT(memcmp(encoded, saved, sizeof(encoded)) == 0);
        }
        vertex.material = UINT32_MAX;
        EXPECT(RuntimeVertexEncode(encoded, sizeof(encoded), &vertex));
        EXPECT(encoded[36] == 255 && encoded[37] == 255 && encoded[38] == 255 && encoded[39] == 255);
        const uint32_t materials[] = {
            0, UINT32_MAX, RAGE_RUNTIME_MATERIAL_INDEX_MASK,
            RAGE_RUNTIME_MATERIAL_SCROLL_U | 7,
            RAGE_RUNTIME_MATERIAL_METADATA | RAGE_RUNTIME_MATERIAL_TERRAIN_NEAR_ONLY | 9,
            RAGE_RUNTIME_MATERIAL_METADATA | RAGE_RUNTIME_MATERIAL_TERRAIN_ENV_CLUT | 11,
            RAGE_RUNTIME_MATERIAL_METADATA | (255u << RAGE_RUNTIME_MATERIAL_DEPTH_BIAS_SHIFT) | 13
        };
        uint8_t roundTrip[sizeof(blob)];
        memcpy(roundTrip, blob, sizeof(blob));
        for (size_t i = 0; i < sizeof(materials) / sizeof(materials[0]); ++i) {
            RageRuntimeMesh decodedMesh;
            RageRuntimeVertex decoded;
            vertex.material = materials[i];
            EXPECT(RuntimeVertexEncode(roundTrip + 32, RAGE_RUNTIME_VERTEX_BYTES, &vertex));
            EXPECT(RuntimeMeshOpen(&decodedMesh, roundTrip, sizeof(roundTrip)));
            EXPECT(RuntimeMeshVertex(&decodedMesh, 0, &decoded));
            EXPECT(decoded.material == materials[i]);
            EXPECT(memcmp(decoded.position, vertex.position, sizeof(vertex.position)) == 0);
            EXPECT(memcmp(decoded.normal, vertex.normal, sizeof(vertex.normal)) == 0);
            EXPECT(memcmp(decoded.color, vertex.color, sizeof(vertex.color)) == 0);
            EXPECT(memcmp(decoded.uv, vertex.uv, sizeof(vertex.uv)) == 0);
        }
    }
    {
        RageRuntimeMeshBounds bounds[1];
        float expectedCenter[3], expectedRadius;
        EXPECT(RuntimeMeshBounds(&mesh, 0, expectedCenter, &expectedRadius));
        EXPECT(!RuntimeMeshPrepareBounds(&mesh, bounds, 0));
        EXPECT(mesh.bounds == NULL);
        EXPECT(RuntimeMeshPrepareBounds(&mesh, bounds, 1));
        EXPECT(mesh.bounds == bounds);
        EXPECT(RuntimeMeshBounds(&mesh, 0, center, &radius));
        EXPECT(memcmp(center, expectedCenter, sizeof(center)) == 0);
        EXPECT(radius == expectedRadius);
        EXPECT(!RuntimeMeshBounds(&mesh, 1, center, &radius));
        EXPECT(center[0] == 0.0f && radius == 0.0f);
        EXPECT(!RuntimeMeshPrepareBounds(&mesh, NULL, 1));
        EXPECT(RuntimeMeshOpen(&mesh, blob, sizeof(blob)));
        EXPECT(mesh.bounds == NULL);
    }
    blob[0] = 0;
    EXPECT(!RuntimeMeshOpen(&mesh, blob, sizeof(blob)));
    EXPECT(mesh.bytes == NULL && mesh.meshCount == 0);
    blob[0] = 'R';
    write_u32(blob + 28, 7);
    EXPECT(!RuntimeMeshOpen(&mesh, blob, sizeof(blob)));
    write_u32(blob + 28, 6);
    write_u32(blob + 192, 4);
    EXPECT(!RuntimeMeshOpen(&mesh, blob, sizeof(blob)));
    write_u32(blob + 192, 0);

    write_u32(blob + 20, 5);
    write_u32(blob + 28, 5);
    EXPECT(!RuntimeMeshOpen(&mesh, blob, sizeof(blob)));
    write_u32(blob + 20, 6);
    write_u32(blob + 28, 6);

    position[0] = NAN;
    memcpy(blob + 32, position, sizeof(position));
    EXPECT(!RuntimeMeshOpen(&mesh, blob, sizeof(blob)));
    position[0] = 3.0f;
    memcpy(blob + 32, position, sizeof(position));
    uv[1] = INFINITY;
    memcpy(blob + 60, uv, sizeof(uv));
    EXPECT(!RuntimeMeshOpen(&mesh, blob, sizeof(blob)));

    memset(&mesh, 0, sizeof(mesh));
    first = count = index = 123;
    memset(&vertex, 0x7f, sizeof(vertex));
    center[0] = center[1] = center[2] = radius = 123.0f;
    EXPECT(!RuntimeMeshRange(&mesh, 0, &first, &count));
    EXPECT(first == 0 && count == 0);
    EXPECT(!RuntimeMeshVertex(&mesh, 0, &vertex));
    EXPECT(vertex.position[0] == 0.0f && vertex.material == 0);
    EXPECT(!RuntimeMeshIndex(&mesh, 0, &index) && index == 0);
    EXPECT(!RuntimeMeshBounds(&mesh, 0, center, &radius));
    EXPECT(center[0] == 0.0f && center[1] == 0.0f &&
           center[2] == 0.0f && radius == 0.0f);

    mesh.bytes = blob;
    mesh.size = sizeof(blob);
    mesh.meshCount = mesh.vertexCount = mesh.indexCount = 1;
    mesh.offsetsOffset = mesh.verticesOffset = mesh.indicesOffset = SIZE_MAX;
    first = count = index = 123;
    memset(&vertex, 0x7f, sizeof(vertex));
    EXPECT(!RuntimeMeshRange(&mesh, 0, &first, &count));
    EXPECT(first == 0 && count == 0);
    EXPECT(!RuntimeMeshVertex(&mesh, 0, &vertex));
    EXPECT(vertex.position[0] == 0.0f && vertex.material == 0);
    EXPECT(!RuntimeMeshIndex(&mesh, 0, &index) && index == 0);

    uv[1] = 0.25f;
    memcpy(blob + 60, uv, sizeof(uv));
    position[0] = FLT_MAX;
    position[1] = FLT_MAX;
    memcpy(blob + 32, position, sizeof(position));
    position[0] = -FLT_MAX;
    position[1] = -FLT_MAX;
    memcpy(blob + 72, position, sizeof(position));
    EXPECT(RuntimeMeshOpen(&mesh, blob, sizeof(blob)));
    center[0] = center[1] = center[2] = radius = 123.0f;
    EXPECT(!RuntimeMeshBounds(&mesh, 0, center, &radius));
    EXPECT(center[0] == 0.0f && radius == 0.0f);
    {
        RageRuntimeMeshBounds bounds[1];
        EXPECT(RuntimeMeshPrepareBounds(&mesh, bounds, 1));
        EXPECT(!bounds[0].valid);
        EXPECT(!RuntimeMeshBounds(&mesh, 0, center, &radius));
        EXPECT(center[0] == 0.0f && radius == 0.0f);
        EXPECT(!RuntimeMeshOpen(&mesh, NULL, 0));
        EXPECT(mesh.bounds == NULL);
    }
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
