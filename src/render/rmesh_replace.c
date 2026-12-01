#include "rmesh_replace.h"
#include <stdlib.h>
#include <string.h>

static void Write32(uint8_t *p, uint32_t v) {
    p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8);
    p[2]=(uint8_t)(v>>16); p[3]=(uint8_t)(v>>24);
}

void *RuntimeMeshReplace(const RageRuntimeMesh *base, uint32_t part,
    const RageRuntimeMesh *replacement, const uint32_t *materials,
    size_t materialCount, size_t *size) {
    uint32_t first, removed, rfirst, added, i, cursor=0;
    uint64_t vertices, indices, total, vertexOffset, indexOffset;
    uint8_t *bytes;
    RageRuntimeMesh checkedBase, checkedReplacement;
    if (!size) return NULL;
    *size=0;
    if (!base || !replacement ||
        !RuntimeMeshOpen(&checkedBase,base->bytes,base->size) ||
        !RuntimeMeshOpen(&checkedReplacement,replacement->bytes,replacement->size)) return NULL;
    base=&checkedBase;
    replacement=&checkedReplacement;
    if (!base || !replacement || replacement->meshCount!=1 ||
        !RuntimeMeshRange(base,part,&first,&removed) ||
        !RuntimeMeshRange(replacement,0,&rfirst,&added) || !added) return NULL;
    vertices=(uint64_t)base->vertexCount+replacement->vertexCount;
    indices=(uint64_t)base->indexCount-removed+added;
    vertexOffset=24+((uint64_t)base->meshCount+1)*4;
    indexOffset=vertexOffset+vertices*40;
    total=indexOffset+indices*4;
    if (vertices>UINT32_MAX || indices>UINT32_MAX || total>SIZE_MAX) return NULL;
    bytes=malloc((size_t)total);
    if (!bytes) return NULL;
    memcpy(bytes,"RRMESH1\0",8);
    Write32(bytes+8,1); Write32(bytes+12,base->meshCount);
    Write32(bytes+16,(uint32_t)vertices); Write32(bytes+20,(uint32_t)indices);
    memcpy(bytes+vertexOffset,base->bytes+base->verticesOffset,(size_t)base->vertexCount*40);
    memcpy(bytes+vertexOffset+(size_t)base->vertexCount*40,
        replacement->bytes+replacement->verticesOffset,(size_t)replacement->vertexCount*40);
    for (i=0;i<replacement->vertexCount;i++) {
        RageRuntimeVertex v;
        uint32_t slot;
        if (!RuntimeMeshVertex(replacement,i,&v)) goto fail;
        slot=v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK;
        if (slot!=0xFFFFu && materials) {
            if (slot>=materialCount || materials[slot]>=0xFFFFu) goto fail;
            v.material=(v.material&~(uint32_t)(RAGE_RUNTIME_MATERIAL_INDEX_MASK |
                RAGE_RUNTIME_MATERIAL_CAR_BANK))|materials[slot];
        }
        Write32(bytes+vertexOffset+((size_t)base->vertexCount+i)*40+36,v.material);
    }
    for (i=0;i<base->meshCount;i++) {
        uint32_t begin, count, j;
        const RageRuntimeMesh *source=i==part?replacement:base;
        if (!RuntimeMeshRange(source,i==part?0:i,&begin,&count)) goto fail;
        Write32(bytes+24+(size_t)i*4,cursor);
        for (j=0;j<count;j++) {
            uint32_t index;
            if (!RuntimeMeshIndex(source,begin+j,&index)) goto fail;
            if (i==part) index+=base->vertexCount;
            Write32(bytes+indexOffset+(size_t)cursor++*4,index);
        }
    }
    Write32(bytes+24+(size_t)base->meshCount*4,cursor);
    *size=(size_t)total;
    return bytes;
fail:
    free(bytes);
    return NULL;
}

void *RuntimeMeshReplaceMany(const RageRuntimeMesh *base,
    const RageRuntimeMeshReplacement *replacements, uint32_t count, size_t *size) {
    RageRuntimeMesh checkedBase, *meshes=NULL;
    uint32_t *offsets=NULL, cursor=0;
    uint64_t vertices, indices, vertexOffset, indexOffset, total;
    uint8_t *bytes=NULL;
    if(!size)return NULL;
    *size=0;
    if(!base || !replacements || !count ||
       !RuntimeMeshOpen(&checkedBase,base->bytes,base->size) || count>checkedBase.meshCount)return NULL;
    base=&checkedBase;
    meshes=calloc(count,sizeof(*meshes));offsets=calloc(count,sizeof(*offsets));
    if(!meshes || !offsets)goto fail;
    vertices=base->vertexCount;indices=base->indexCount;
    for(uint32_t r=0;r<count;r++) {
        uint32_t first,removed,added;
        const RageRuntimeMeshReplacement *replacement=&replacements[r];
        for(uint32_t j=0;j<r;j++)if(replacements[j].part==replacement->part)goto fail;
        if(!RuntimeMeshOpen(&meshes[r],replacement->mesh.bytes,replacement->mesh.size) ||
           meshes[r].meshCount!=1 || !RuntimeMeshRange(base,replacement->part,&first,&removed) ||
           !RuntimeMeshRange(&meshes[r],0,&first,&added) || !added)goto fail;
        offsets[r]=(uint32_t)vertices;
        vertices+=meshes[r].vertexCount;indices=indices-removed+added;
        if(vertices>UINT32_MAX || indices>UINT32_MAX)goto fail;
    }
    vertexOffset=24+((uint64_t)base->meshCount+1)*4;
    indexOffset=vertexOffset+vertices*40;total=indexOffset+indices*4;
    if(total>SIZE_MAX)goto fail;
    bytes=malloc((size_t)total);if(!bytes)goto fail;
    memcpy(bytes,"RRMESH1\0",8);
    Write32(bytes+8,1);Write32(bytes+12,base->meshCount);
    Write32(bytes+16,(uint32_t)vertices);Write32(bytes+20,(uint32_t)indices);
    memcpy(bytes+vertexOffset,base->bytes+base->verticesOffset,(size_t)base->vertexCount*40);
    for(uint32_t r=0;r<count;r++) {
        const RageRuntimeMeshReplacement *replacement=&replacements[r];
        memcpy(bytes+vertexOffset+(size_t)offsets[r]*40,
            meshes[r].bytes+meshes[r].verticesOffset,(size_t)meshes[r].vertexCount*40);
        for(uint32_t v=0;v<meshes[r].vertexCount;v++) {
            RageRuntimeVertex vertex;
            if(!RuntimeMeshVertex(&meshes[r],v,&vertex))goto fail;
            uint32_t slot=vertex.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK;
            if(slot!=0xFFFFu && replacement->materials) {
                if(slot>=replacement->materialCount || replacement->materials[slot]>=0xFFFFu)goto fail;
                vertex.material=(vertex.material&~(uint32_t)(RAGE_RUNTIME_MATERIAL_INDEX_MASK |
                    RAGE_RUNTIME_MATERIAL_CAR_BANK))|replacement->materials[slot];
            }
            Write32(bytes+vertexOffset+((size_t)offsets[r]+v)*40+36,vertex.material);
        }
    }
    for(uint32_t part=0;part<base->meshCount;part++) {
        const RageRuntimeMesh *source=base;
        uint32_t submesh=part,offset=0,first,length;
        for(uint32_t r=0;r<count;r++)if(replacements[r].part==part) {
            source=&meshes[r];submesh=0;offset=offsets[r];break;
        }
        if(!RuntimeMeshRange(source,submesh,&first,&length))goto fail;
        Write32(bytes+24+(size_t)part*4,cursor);
        for(uint32_t j=0;j<length;j++) {
            uint32_t index;
            if(!RuntimeMeshIndex(source,first+j,&index))goto fail;
            Write32(bytes+indexOffset+(size_t)cursor++*4,index+offset);
        }
    }
    Write32(bytes+24+(size_t)base->meshCount*4,cursor);
    *size=(size_t)total;free(meshes);free(offsets);return bytes;
fail:
    free(bytes);free(meshes);free(offsets);return NULL;
}
