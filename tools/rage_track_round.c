/* Offline terrain authoring. Output is disc-derived reworked content and must
 * travel in an external RRHD pack, never in the base application. */
#include "content/track_round.h"
#include "render/rmesh.h"
#include "render/terrain_seams.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Output {
    RageRuntimeVertex *vertices;
    uint32_t count, capacity;
} Output;
typedef struct RigidEdge { int32_t q[6]; int used; } RigidEdge;
static int Materials(const char *path, unsigned char allowed[65536]) {
    FILE *file=fopen(path,"r"); char line[256]; unsigned count=0;
    if (!file) return 0;
    while (fgets(line,sizeof(line),file)) {
        char *p=line+strspn(line," \t\r\n"); unsigned material; char tail;
        if (!*p || *p=='#') continue;
        int fields=sscanf(p,"%u %c",&material,&tail);
        if (fields<1 || material>65535 || (fields==2 && tail!='#') ||
            allowed[material] || (!strchr(line,'\n') && !feof(file))) {
            fclose(file); return 0;
        }
        allowed[material]=1; ++count;
    }
    int ok=count && !ferror(file); fclose(file); return ok;
}
static uint32_t EdgeSlot(RigidEdge *edges, uint32_t capacity,
                          const double a[3], const double b[3], int insert) {
    int32_t q[6];
    int reverse=0;
    for (int k=0;k<3;++k) if (a[k]!=b[k]) { reverse=a[k]>b[k]; break; }
    for (int k=0;k<3;++k) {
        q[k]=(int32_t)llround((reverse?b[k]:a[k])*4);
        q[k+3]=(int32_t)llround((reverse?a[k]:b[k])*4);
    }
    uint32_t hash=2166136261u;
    for (int k=0;k<6;++k) hash=(hash^(uint32_t)q[k])*16777619u;
    uint32_t slot=hash&(capacity-1);
    while (edges[slot].used && memcmp(edges[slot].q,q,sizeof(q))) slot=(slot+1)&(capacity-1);
    if (insert) { edges[slot].used=1; memcpy(edges[slot].q,q,sizeof(q)); }
    return edges[slot].used;
}
static void WorldPosition(const RageRuntimeVertex *v, const double offset[3],
                           RenderTerrainSeams *seams, const RenderMeshInstance *instance,
                           double p[3]) {
    Vec3 pos={(float)(v->position[0]*0.25+offset[0]),
              (float)(v->position[1]*0.25+offset[1]),
              (float)(v->position[2]*0.25+offset[2])};
    pos.x=RenderSnapTerrainCellBoundary(pos.x);
    pos.z=RenderSnapTerrainCellBoundary(pos.z);
    pos=RenderTerrainSeamsPosition(seams,instance,pos);
    p[0]=pos.x; p[1]=pos.y; p[2]=pos.z;
}
static const RageRuntimeMesh *Lookup(void *context, const RenderMeshInstance *instance) {
    (void)instance;
    return context;
}
static void *ReadFile(const char *path, size_t *size) {
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;
    if (fseek(file, 0, SEEK_END)) { fclose(file); return NULL; }
    long length = ftell(file);
    if (length <= 0 || length > 128*1024*1024 || fseek(file, 0, SEEK_SET)) {
        fclose(file); return NULL;
    }
    void *bytes = malloc((size_t)length);
    int ok = bytes && fread(bytes, 1, (size_t)length, file) == (size_t)length;
    fclose(file);
    if (!ok) { free(bytes); return NULL; }
    *size = (size_t)length;
    return bytes;
}
static int Append(Output *out, RageRuntimeVertex v) {
    if (out->count == out->capacity) {
        uint32_t capacity = out->capacity ? out->capacity*2 : 65536;
        if (capacity > 8*1024*1024) return 0;
        void *next = realloc(out->vertices, (size_t)capacity*sizeof(v));
        if (!next) return 0;
        out->vertices = next; out->capacity = capacity;
    }
    out->vertices[out->count++] = v;
    return 1;
}
static int Selected(const RageRuntimeVertex v[3], const unsigned char *allowed) {
    for (int k=0;k<3;++k)
        if (v[k].material==UINT32_MAX || !allowed[v[k].material&65535]) return 0;
    return 1;
}
static int VerifyProtected(const RageRuntimeMesh *source, const Output *out,
                            const uint32_t *offsets, const unsigned char *allowed) {
    for (uint32_t part=0;part<source->meshCount;++part) {
        uint32_t first,count,at=offsets[part],end=offsets[part+1];
        if (!RuntimeMeshRange(source,part,&first,&count)) return 0;
        for (uint32_t face=first;face<first+count;face+=3) {
            RageRuntimeVertex v[3];
            for (int k=0;k<3;++k) {
                uint32_t index;
                if (!RuntimeMeshIndex(source,face+(unsigned)k,&index) ||
                    !RuntimeMeshVertex(source,index,&v[k])) return 0;
            }
            if (Selected(v,allowed)) continue;
            while (at+3<=end && Selected(out->vertices+at,allowed)) at+=3;
            if (at+3>end) return 0;
            for (int k=0;k<3;++k) {
                unsigned char a[40],b[40];
                if (!RuntimeVertexEncode(a,40,&v[k]) ||
                    !RuntimeVertexEncode(b,40,&out->vertices[at+(unsigned)k]) ||
                    memcmp(a,b,40)) return 0;
            }
            at+=3;
        }
        for (;at<end;at+=3) if (!Selected(out->vertices+at,allowed)) return 0;
    }
    return 1;
}
static void Write32(unsigned char *p, uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) p[i] = (unsigned char)(v>>(i*8));
}
static int WriteMesh(const char *path, uint32_t meshes, const uint32_t *offsets,
                      const Output *out, uint32_t *vertexCount) {
    RageRuntimeMeshLayout layout;
    RageRuntimeMesh check;
    uint32_t slotCount = 1, unique = 0;
    while (slotCount < out->count*2) slotCount *= 2;
    uint32_t *slots = calloc(slotCount, sizeof(*slots));
    uint32_t *indices = malloc((size_t)out->count*sizeof(*indices));
    unsigned char *encoded = malloc((size_t)out->count*40);
    if (!slots || !indices || !encoded) {
        free(slots); free(indices); free(encoded); return 0;
    }
    for (uint32_t i = 0; i < out->count; ++i) {
        unsigned char wire[40]; uint32_t hash = 2166136261u;
        if (!RuntimeVertexEncode(wire, sizeof(wire), &out->vertices[i])) {
            free(slots); free(indices); free(encoded); return 0;
        }
        for (unsigned k = 0; k < sizeof(wire); ++k) hash=(hash^wire[k])*16777619u;
        uint32_t slot = hash & (slotCount-1);
        while (slots[slot] && memcmp(encoded+(size_t)(slots[slot]-1)*40, wire, 40))
            slot=(slot+1)&(slotCount-1);
        if (!slots[slot]) {
            memcpy(encoded+(size_t)unique*40,wire,40);
            slots[slot]=++unique;
        }
        indices[i]=slots[slot]-1;
    }
    free(slots);
    if (!RuntimeMeshLayout(meshes, unique, out->count, &layout)) {
        free(indices); free(encoded); return 0;
    }
    unsigned char *bytes = calloc(1, layout.totalSize);
    if (!bytes) { free(indices); free(encoded); return 0; }
    int ok = RuntimeMeshEncodeHeader(bytes, layout.totalSize, meshes,
                                    unique, out->count);
    for (uint32_t i = 0; ok && i <= meshes; ++i)
        Write32(bytes+layout.offsetsOffset+i*4, offsets[i]);
    memcpy(bytes+layout.verticesOffset,encoded,(size_t)unique*40);
    for (uint32_t i = 0; ok && i < out->count; ++i)
        Write32(bytes+layout.indicesOffset+(size_t)i*4, indices[i]);
    ok = ok && RuntimeMeshOpen(&check, bytes, layout.totalSize);
    /* Index compaction must reproduce the exact authored triangle stream. */
    for (uint32_t i = 0; ok && i < out->count; ++i) {
        uint32_t index; unsigned char expected[40];
        ok = RuntimeMeshIndex(&check,i,&index) &&
             RuntimeVertexEncode(expected,40,&out->vertices[i]) &&
             !memcmp(bytes+layout.verticesOffset+(size_t)index*40,expected,40);
    }
    FILE *file = ok ? fopen(path, "wbx") : NULL;
    if (!file) ok = 0;
    else {
        ok = fwrite(bytes, 1, layout.totalSize, file) == layout.totalSize;
        if (fclose(file)) ok = 0;
        if (!ok) remove(path);
    }
    free(bytes); free(indices); free(encoded);
    if (ok) *vertexCount=unique;
    return ok;
}
static RageRuntimeVertex Sample(const RageRuntimeVertex v[3],
                                const double p[3][3], const TrackRoundFrame f[3],
                                const double offset[3], unsigned edgeMask, int i, int j, int steps) {
    double w[3] = {1-(double)(i+j)/steps, (double)i/steps, (double)j/steps};
    double position[3]; TrackRoundPatch(p, f, w, edgeMask, position);
    RageRuntimeVertex out = v[0];
    for (int k = 0; k < 3; ++k) {
        out.position[k] = (float)((position[k]-offset[k])*4);
        out.normal[k] = (float)(w[0]*v[0].normal[k]+w[1]*v[1].normal[k]+w[2]*v[2].normal[k]);
    }
    for (int k = 0; k < 2; ++k)
        out.uv[k] = (float)(w[0]*v[0].uv[k]+w[1]*v[1].uv[k]+w[2]*v[2].uv[k]);
    for (int k = 0; k < 4; ++k)
        out.color[k] = (uint8_t)lround(w[0]*v[0].color[k]+w[1]*v[1].color[k]+w[2]*v[2].color[k]);
    return out;
}
int main(int argc, char **argv) {
    if (argc != 5) {
        fprintf(stderr, "usage: rage-track-round TRACK.bin TERRAIN.rmesh OUTPUT.rmesh SURFACE-MATERIALS.txt\n");
        return 2;
    }
    size_t rawSize = 0, meshSize = 0;
    void *raw = ReadFile(argv[1], &rawSize), *bytes = ReadFile(argv[2], &meshSize);
    TrackBlock blocks[TRACK_PACK_BLOCK_COUNT]; Road road; Terrain terrain;
    RageRuntimeMesh mesh; Output out = {0}; uint32_t *offsets = NULL;
    double (*origins)[3] = NULL; unsigned *owners = NULL;
    uint32_t *arcFaces = NULL;
    RenderMeshInstance *instances = NULL;
    RenderTerrainSeams *seams = NULL;
    RenderWorld world = {0};
    unsigned char *allowed=calloc(65536,1);
    RigidEdge *rigid=NULL; uint32_t edgeCapacity=1, protectedFaces=0;
    int ok = 0; uint32_t changed = 0, folded = 0, vertexCount = 0;
    double maxDisplacement = 0;
    unsigned passes=0;
    if (!allowed || !Materials(argv[4],allowed) || !TrackPackOpen(raw, rawSize, blocks) ||
        !RoadOpen(blocks[4].data, blocks[4].size, &road) ||
        !TerrainOpen(blocks[7].data, blocks[7].size, &terrain) ||
        !RuntimeMeshOpen(&mesh, bytes, meshSize) || mesh.meshCount != terrain.models)
        goto done;
    offsets = calloc((size_t)mesh.meshCount+1, sizeof(*offsets));
    origins = calloc(mesh.meshCount, sizeof(*origins));
    owners = calloc(mesh.meshCount, sizeof(*owners));
    instances = calloc(mesh.meshCount, sizeof(*instances));
    arcFaces = calloc((size_t)road.arcCount+1, sizeof(*arcFaces));
    if (!offsets || !origins || !owners || !instances || !arcFaces) goto done;
    world.instances = instances; world.instanceCapacity = mesh.meshCount;
    for (uint32_t cell = 0; cell < TERRAIN_GRID_CELLS; ++cell) {
        uint16_t word;
        if (!TerrainRead(&terrain, cell, &word)) goto done;
        unsigned model = word & 1023;
        if (model == TERRAIN_EMPTY_MODEL) continue;
        if (++owners[model] > 1) {
            fprintf(stderr, "terrain model %u is instanced: refusing inconsistent deformation\n", model);
            goto done;
        }
        origins[model][0] = (cell%32)*2048+1024;
        origins[model][2] = -(double)((31-cell/32)*2048+1024);
        RenderMeshInstance *instance = &instances[model];
        instance->entity = 0x20000u | cell;
        instance->mesh = model;
        instance->assetKey = 1;
        instance->assetSet = RAGE_RENDER_ASSET_TERRAIN;
        instance->transform.position = (Vec3){(float)origins[model][0], 0, (float)origins[model][2]};
        instance->transform.scale = (Vec3){0.25f, 0.25f, 0.25f};
    }
    world.instanceCount = mesh.meshCount;
    RenderTerrainSeamsPrepare(&seams, &world, -1, Lookup, &mesh);
    while (edgeCapacity < mesh.indexCount*2u) edgeCapacity*=2;
    rigid=calloc(edgeCapacity,sizeof(*rigid));
    if (!rigid) goto done;
    /* A road face meeting rigid geometry retains their original common edge.
     * Architectural faces themselves bypass welding, interpolation and remeshing. */
    for (uint32_t part=0;part<mesh.meshCount;++part) {
        uint32_t first,count;
        if (!RuntimeMeshRange(&mesh,part,&first,&count) || count%3) goto done;
        for (uint32_t at=first;at<first+count;at+=3) {
            RageRuntimeVertex v[3]; double p[3][3]; int selected=1;
            for (int k=0;k<3;++k) {
                uint32_t index;
                if (!RuntimeMeshIndex(&mesh,at+(unsigned)k,&index) ||
                    !RuntimeMeshVertex(&mesh,index,&v[k])) goto done;
                for (int axis=0;axis<3;++axis)
                    if (fabs(v[k].position[axis])>10000000) goto done;
                if (v[k].material==UINT32_MAX || !allowed[v[k].material&65535]) selected=0;
                WorldPosition(&v[k],origins[part],seams,&instances[part],p[k]);
            }
            if (!selected) for (int k=0;k<3;++k)
                EdgeSlot(rigid,edgeCapacity,p[k],p[(k+1)%3],1);
        }
    }
rebuild:
    for (uint32_t part = 0; part < mesh.meshCount; ++part) {
        uint32_t first, count;
        if (!RuntimeMeshRange(&mesh, part, &first, &count) || count%3) goto done;
        offsets[part] = out.count;
        for (uint32_t face = first; face < first+count; face += 3) {
            RageRuntimeVertex v[3]; double p[3][3]; TrackRoundFrame f[3];
            RageRuntimeVertex original[3]; int selected=1;
            for (int k = 0; k < 3; ++k) {
                uint32_t index;
                if (!RuntimeMeshIndex(&mesh, face+(unsigned)k, &index) ||
                    !RuntimeMeshVertex(&mesh, index, &v[k])) goto done;
                original[k]=v[k];
                if (v[k].material==UINT32_MAX || !allowed[v[k].material&65535]) selected=0;
                for (int axis = 0; axis < 3; ++axis)
                    p[k][axis] = v[k].position[axis]*0.25+origins[part][axis];
                if (owners[part]) {
                    Vec3 pos = {(float)p[k][0], (float)p[k][1], (float)p[k][2]};
                    pos.x = RenderSnapTerrainCellBoundary(pos.x);
                    pos.z = RenderSnapTerrainCellBoundary(pos.z);
                    pos = RenderTerrainSeamsPosition(seams, &instances[part], pos);
                    p[k][0] = pos.x; p[k][1] = pos.y; p[k][2] = pos.z;
                    for (int axis = 0; axis < 3; ++axis)
                        v[k].position[axis] = (float)((p[k][axis]-origins[part][axis])*4);
                }
                f[k] = TrackRoundFrameAt(&road, p[k]);
                if (!owners[part]) f[k].weight = 0;
            }
            if (!selected) {
                ++protectedFaces;
                for (int k=0;k<3;++k) if (!Append(&out,original[k])) goto done;
                continue;
            }
            unsigned edgeMask=0;
            for (int k=0;k<3;++k)
                if (!EdgeSlot(rigid,edgeCapacity,p[k],p[(k+1)%3],0)) edgeMask|=1u<<k;
            int steps = 1;
            for (int k = 0; k < 3; ++k) {
                if (!(edgeMask & (1u<<k))) continue;
                double delta[3];
                TrackRoundEdge(p[k], p[(k+1)%3], f[k], f[(k+1)%3], 0.5, delta);
                if (hypot(delta[0], delta[2]) > 0.03) steps = 4;
            }
            if (steps == 1) {
                for (int k = 0; k < 3; ++k) if (!Append(&out, v[k])) goto done;
                continue;
            }
            if (v[0].material != v[1].material || v[1].material != v[2].material)
                goto done;
            ++changed;
            for (int k = 0; k < 3; ++k) {
                RoadPoint point;
                if (RoadRead(&road, f[k].segment, &point) && (point.arc&3))
                    ++arcFaces[point.arc>>4];
            }
            uint32_t outputStart = out.count;
            for (int i = 0; i < steps; ++i) for (int j = 0; j < steps-i; ++j) {
                int coords[6][2] = {{i,j},{i+1,j},{i,j+1},
                                     {i+1,j},{i+1,j+1},{i,j+1}};
                int vertices = i+j+1 < steps ? 6 : 3;
                for (int k = 0; k < vertices; ++k)
                    if (!Append(&out, Sample(v, p, f, origins[part],
                                             edgeMask, coords[k][0], coords[k][1], steps))) goto done;
            }
            double ab[3], ac[3], normal[3];
            for (int k = 0; k < 3; ++k) { ab[k]=p[1][k]-p[0][k]; ac[k]=p[2][k]-p[0][k]; }
            for (int k = 0; k < 3; ++k)
                normal[k]=ab[(k+1)%3]*ac[(k+2)%3]-ab[(k+2)%3]*ac[(k+1)%3];
            for (uint32_t at = outputStart; at < out.count; at += 3) {
                double u[3], w[3], dot = 0;
                for (int k = 0; k < 3; ++k) {
                    u[k]=out.vertices[at+1].position[k]-out.vertices[at].position[k];
                    w[k]=out.vertices[at+2].position[k]-out.vertices[at].position[k];
                }
                for (int k = 0; k < 3; ++k)
                    dot+=normal[k]*(u[(k+1)%3]*w[(k+2)%3]-u[(k+2)%3]*w[(k+1)%3]);
                if (dot < -0.001) {
                    ++folded;
                    /* Pin an unsafe transition consistently for every neighbour,
                     * then rebuild the complete bank with those shared edges. */
                    for (int k=0;k<3;++k)
                        EdgeSlot(rigid,edgeCapacity,p[k],p[(k+1)%3],1);
                }
            }
            for (int i = 0; i <= steps; ++i) for (int j = 0; j <= steps-i; ++j) {
                double w[3] = {1-(double)(i+j)/steps,(double)i/steps,(double)j/steps}, position[3];
                TrackRoundPatch(p,f,w,edgeMask,position);
                double x = position[0]-(w[0]*p[0][0]+w[1]*p[1][0]+w[2]*p[2][0]);
                double z = position[2]-(w[0]*p[0][2]+w[1]*p[1][2]+w[2]*p[2][2]);
                maxDisplacement=fmax(maxDisplacement,hypot(x,z));
            }
        }
    }
    offsets[mesh.meshCount] = out.count;
    if (folded) {
        if (++passes>=16) {
            fprintf(stderr, "refusing %u inverted generated triangles\n", folded);
            goto done;
        }
        out.count=changed=folded=protectedFaces=0; maxDisplacement=0;
        memset(arcFaces,0,((size_t)road.arcCount+1)*sizeof(*arcFaces));
        goto rebuild;
    }
    if (!VerifyProtected(&mesh,&out,offsets,allowed)) {
        fprintf(stderr,"rigid source geometry changed; refusing output\n");
        goto done;
    }
    ok = WriteMesh(argv[3], mesh.meshCount, offsets, &out, &vertexCount);
    if (ok) printf("{\"roadPoints\":%u,\"arcs\":%u,\"meshes\":%u,"
                   "\"sourceTriangles\":%u,\"roundedTriangles\":%u,\"outputTriangles\":%u,"
                   "\"foldedTriangles\":%u,\"protectedTriangles\":%u,\"outputVertices\":%u,\"maxDisplacement\":%.4f,\"arcFaces\":[",
                   road.count, road.arcCount, mesh.meshCount, mesh.indexCount/3,
                   changed, out.count/3, folded, protectedFaces, vertexCount, maxDisplacement);
    if (ok) {
        for (uint32_t i = 0; i < road.arcCount; ++i)
            printf("%s%u", i ? "," : "", arcFaces[i]);
        puts("]}");
    }
done:
    if (!ok) fprintf(stderr, "track rounding failed; no output published\n");
    free(raw); free(bytes); free(out.vertices); free(offsets); free(origins); free(owners);
    free(instances); RenderTerrainSeamsRelease(seams);
    free(arcFaces);
    free(allowed); free(rigid);
    return ok ? 0 : 1;
}
