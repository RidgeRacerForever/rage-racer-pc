#include <SDL3/SDL.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "port/native_asset_importer.h"
#include "port/native_mesh_writer.h"
#include "port/mod_assets.h"
#include "port/archive_index.h"
#include "port/platform_paths.h"
#include "port/runtime_config.h"
#include "port/sky_panorama_layout.h"
#include "game/track.h"
#include "game/track_internal.h"
#include "render/asset_id.h"
#include "render/speed_units_poc.h"
#include "render/session_provider.h"
#include "render/asset_path.h"
#include "render/car_paint.h"
#include "render/authored_car_surface.h"
#include "render/authored_car_lod.h"
#include "render/mod_manifest.h"
#include "render/resource_provider.h"
#include "modern_material_transaction.h"
#include "modern_image.h"
#include "modern_prepared_materials.h"
#include "rage/track_asset_identity.h"
#include "render/rmesh_replace.h"
#include "authored_car_data.h"

static int s_textureOverridesEnabled = 1;

/* One entry per bank's first definition. More than one car may share a bank;
 * all matching replacements are assembled before the result is cached. */
static RageRuntimeCachedMesh
    s_authoredCarMesh[RAGE_AUTHORED_CAR_COUNT + RAGE_MOD_ASSET_ENTRY_COUNT];
/* CPU copies move source-image work to the completed logic frame. GPU upload
 * still needs a command buffer, but a first draw never has to reopen a disc
 * file, decode an override, apply paint, or rebuild the material definition. */
static ModernPreparedMaterials s_preparedMaterials;
static uint64_t s_preparedTrackRevision = UINT64_MAX;
static RageTunnelLightCache s_tunnelLights;
static char s_modRoot[1024];
static const RageModManifest *s_modManifest;
static int s_modReady;
static RageModManifest *s_hdManifest;
static char s_hdRoot[1400];
/* One immutable override per course/terrain bank for the asset session. */
static struct {
    RageRuntimeCachedMesh mesh;
    int checked,hd,needsTextureOverrides;
} s_trackMeshes[(24 + RAGE_EXTRA_TRACK_SLOT_COUNT) * 4];

/* The installed HD pack has the same precedence for geometry as textures.
 * Resolve wheel fallbacks within each layer, before considering lower layers. */
static const char *MeshOverride(const char *key,const char *fallback,const char **root,int hdOnly){
 const RageModManifest *layers[]={s_hdManifest,s_modReady?s_modManifest:NULL};
 const char *roots[]={s_hdRoot,s_modRoot};
 for(size_t i=0;i<(hdOnly?1u:2u);i++)if(layers[i]){
  const char *path=ModManifestFindMesh(layers[i],key);
  if(!path&&fallback)path=ModManifestFindMesh(layers[i],fallback);
  if(path){*root=roots[i];return path;}
 }
 return NULL;
}
int ModernAssetsCarLodAvailable(const RenderMeshInstance *body) {
    unsigned overrides = 0;
    const char *assemblyRoot = NULL;
    if (!AuthoredCarHasLod(body)) return 0;
    for (unsigned part = 0; part < 6; ++part) {
        char key[96];
        const char *root = NULL;
        snprintf(key, sizeof(key), "car.player.%u.part.%u", body->assetKey, part);
        if (MeshOverride(key, NULL, &root, 0)) {
            if (assemblyRoot && strcmp(assemblyRoot, root)) return 0;
            assemblyRoot = root;
            overrides |= 1u << part;
        }
    }
    return AuthoredCarLodSourcesAvailable(overrides, RAGE_HAS_REALISTIC_CARS,
                                         ModAssetGeometryChanged(body->assetKey));
}
/* One immutable source atlas, before per-car recolouring. Material slots
 * commonly name the same HD image; decoding it for every slot stalls menus. */
static ModernAssetImage s_carSourceAtlas;
static char s_carSourcePath[1900];
static void ClearCarSourceAtlas(void) {
    SDL_free(s_carSourceAtlas.pixels);
    memset(&s_carSourceAtlas,0,sizeof(s_carSourceAtlas));
    s_carSourcePath[0]=0;
}
static void ClearOverrideMeshes(void){
 RenderTunnelLightsClear(&s_tunnelLights);
 ClearCarSourceAtlas();
 for(size_t i=0;i<sizeof(s_trackMeshes)/sizeof(s_trackMeshes[0]);i++)RuntimeCachedMeshRelease(&s_trackMeshes[i].mesh);
 memset(s_trackMeshes,0,sizeof(s_trackMeshes));
 for(size_t i=0;i<sizeof(s_authoredCarMesh)/sizeof(s_authoredCarMesh[0]);i++)RuntimeCachedMeshRelease(&s_authoredCarMesh[i]);
 memset(s_authoredCarMesh,0,sizeof(s_authoredCarMesh));
 s_preparedTrackRevision=UINT64_MAX;
}
static unsigned TrackMeshSlot(const RenderMeshInstance *instance){
 unsigned part;
 switch(instance->assetSet){
 case RAGE_RENDER_ASSET_COURSE:part=0;break;
 case RAGE_RENDER_ASSET_TERRAIN:part=1;break;
 case RAGE_RENDER_ASSET_TRACK_MODEL_BANK_1:part=2;break;
 case RAGE_RENDER_ASSET_TRACK_MODEL_BANK_2:part=3;break;
 default:return UINT32_MAX;
 }
 if(instance->assetKey<88||instance->assetKey>=136+RAGE_EXTRA_TRACK_SLOT_COUNT*2||(instance->assetKey&1))return UINT32_MAX;
 return (instance->assetKey-88)/2*4+part;
}
static void ReleaseTrackBytes(void *context,const void *bytes) {
    (void)context;SDL_free((void *)bytes);
}
static RageModManifest *s_worldManifest;
static char s_worldRoot[1400];
static RageModManifest *s_r4Manifest;
static char s_r4Root[1400];
static unsigned s_worldBank;
/* Mounted manifests are immutable. Keep just an ordered array of pointers to
 * their texture records so drawing a course doesn't rescan the whole fleet of tracks. */
typedef const RageModTextureOverride *TrackTextureEntry;
static TrackTextureEntry *s_worldTextureIndex,*s_r4TextureIndex;
static int CompareTrackTexture(const void *left,const void *right) {
    TrackTextureEntry a=*(const TrackTextureEntry *)left,b=*(const TrackTextureEntry *)right;
    int order=strcmp(a->key,b->key);
    return order ? order : (a>b)-(a<b);
}
static int IndexTrackTextures(const RageModManifest *manifest,TrackTextureEntry **out) {
    if(!manifest->textureCount)return 1;
    if(manifest->textureCount>RAGE_MOD_MANIFEST_MAX_TEXTURES)return 0;
    TrackTextureEntry *index=malloc(manifest->textureCount*sizeof(*index));
    if(!index)return 0;
    for(size_t i=0;i<manifest->textureCount;i++){
        TrackTextureEntry item=&manifest->textures[i];
        if(!memchr(item->key,0,sizeof(item->key)) || !memchr(item->path,0,sizeof(item->path))){
            free(index);return 0;
        }
        index[i]=item;
    }
    qsort(index,manifest->textureCount,sizeof(*index),CompareTrackTexture);
    *out=index;
    return 1;
}

static RageModManifest *WorldManifest(unsigned bank) {
    return bank==136?s_r4Manifest:TrackIsRetailWorld(bank)?s_worldManifest:NULL;
}

static const char *WorldRoot(unsigned bank) {
    return bank==136?s_r4Root:s_worldRoot;
}

static RageRuntimeCachedMesh s_worldModels[2];

static void CloseWorldPack(void) {
    free(s_worldTextureIndex);s_worldTextureIndex=NULL;
    free(s_r4TextureIndex);s_r4TextureIndex=NULL;
    for (unsigned i=0;i<2;i++) RuntimeCachedMeshRelease(&s_worldModels[i]);
    free(s_r4Manifest);
    s_r4Manifest=NULL;
    free(s_worldManifest);
    s_worldManifest = NULL;
}

const RageRuntimeMesh *ModernAssetsRoadMesh(uint32_t bank) {
    return ModernAssetsTrackChunks(bank)?&s_worldModels[0].mesh:NULL;
}
static int HasDrivingSurface(const char *root,const char *file) {
    char path[2000],tag[8];
    uint32_t chunks=0;
    if(!file || snprintf(path,sizeof(path),"%s/%s",root,file)>=(int)sizeof(path))return 0;
    SDL_IOStream *io=SDL_IOFromFile(path,"rb");
    if(!io)return 0;
    int ok=SDL_SeekIO(io,-12,SDL_IO_SEEK_END)>=0 &&
        SDL_ReadIO(io,tag,sizeof(tag))==sizeof(tag) && !memcmp(tag,"RRROAD01",sizeof(tag)) &&
        SDL_ReadU32LE(io,&chunks) && chunks>0;
    SDL_CloseIO(io);
    return ok;
}

int ModernAssetsMountR4Pack(RageModManifest *manifest,const char *root) {
    if (!manifest || !root || strlen(root)>=sizeof(s_r4Root) || s_r4Manifest ||
        strcmp(manifest->id,"r4-helter-skelter") ||
        !HasDrivingSurface(root,ModManifestFindMesh(manifest,"world.136")) ||
        !ModManifestFindMesh(manifest,"world.136.objects")) return 0;
    if(!IndexTrackTextures(manifest,&s_r4TextureIndex))return 0;
    SDL_strlcpy(s_r4Root,root,sizeof(s_r4Root));
    s_r4Manifest=manifest;
    return 1;
}

int ModernAssetsMountTrackPack(RageModManifest *manifest,const char *root) {
    if (!manifest || !root || strlen(root)>=sizeof(s_worldRoot) || s_worldManifest ||
        strcmp(manifest->id,"rage-track-models")) return 0;
    for (unsigned bank=88;bank<=134;bank+=2) {
        if (!TrackIsRetailWorld(bank)) continue;
        char key[64];
        snprintf(key,sizeof(key),"world.%u",bank);
        if (!HasDrivingSurface(root,ModManifestFindMesh(manifest,key))) return 0;
        snprintf(key,sizeof(key),"world.%u.objects",bank);
        if (!ModManifestFindMesh(manifest,key)) return 0;
    }
    if(!IndexTrackTextures(manifest,&s_worldTextureIndex))return 0;
    if (atexit(CloseWorldPack)) {free(s_worldTextureIndex);s_worldTextureIndex=NULL;return 0;}
    s_worldManifest=manifest;
    SDL_strlcpy(s_worldRoot,root,sizeof(s_worldRoot));
    return 1;
}

uint32_t ModernAssetsTrackChunks(uint32_t bank) {
    RageModManifest *manifest=WorldManifest(bank); if(!manifest)return 0;
    if (s_worldBank != bank) {
        RageRuntimeMesh opened[2];
        void *bytes[2] = {NULL, NULL};
        for (unsigned i=0;i<2;i++) {
            char key[64],path[2000];
            snprintf(key,sizeof(key),"world.%u%s",bank,i?".objects":"");
            snprintf(path,sizeof(path),"%s/%s",WorldRoot(bank),ModManifestFindMesh(manifest,key));
            size_t size=0;
            bytes[i]=SDL_LoadFile(path,&size);
            if (!RuntimeMeshOpen(&opened[i],bytes[i],size)) {
                SDL_free(bytes[0]);
                SDL_free(bytes[1]);
                fprintf(stderr,"rage-port: failed to load track model %s\n",key);
                return 0;
            }
        }
        /* The road and scenery have a single bank identity. Keep the current
         * pair usable until both replacement files validate, then retire its
         * decoded geometry before allocating decoded geometry for the new pair. */
        for (unsigned i=0;i<2;i++)
            RuntimeCachedMeshRelease(&s_worldModels[i]);
        for (unsigned i=0;i<2;i++) {
            RuntimeCachedMeshAdoptOpened(&s_worldModels[i], opened[i], ReleaseTrackBytes, NULL);
            s_worldModels[i].assetSet=RAGE_RENDER_ASSET_COURSE;
            s_worldModels[i].assetKey=i?bank:(bank|RAGE_WORLD_MODEL_KEY);
        }
        s_worldBank=bank;
        fprintf(stderr,"rage-port: external track world %u loaded (%u chunks)\n",bank,s_worldModels[0].mesh.meshCount);
    }
    return s_worldModels[0].mesh.meshCount;
}

static int WorldInstance(const RenderMeshInstance *instance) {
    return instance->assetSet==RAGE_RENDER_ASSET_COURSE && WorldManifest(instance->assetKey & ~RAGE_WORLD_MODEL_KEY);
}
static const char *WorldTexturePath(const RenderMeshInstance *instance,uint32_t material,uint8_t variant,char key[96]) {
    unsigned bank=instance->assetKey & ~RAGE_WORLD_MODEL_KEY;
    if(instance->assetKey & RAGE_WORLD_MODEL_KEY)
        snprintf(key,96,"world.%u.material.%u",bank,material);
    else snprintf(key,96,"world.%u.objects.%u.%u",bank,material,(variant>>2)&1);
    TrackTextureEntry *index=bank==136?s_r4TextureIndex:s_worldTextureIndex;
    size_t lo=0,hi=WorldManifest(bank)->textureCount;
    /* Last declaration wins, as in ModManifestFindTexture. */
    while(lo<hi){
        size_t mid=lo+(hi-lo)/2;
        if(strcmp(index[mid]->key,key)<=0)lo=mid+1;
        else hi=mid;
    }
    return lo && !strcmp(index[lo-1]->key,key) ? index[lo-1]->path : NULL;
}
const char *ModernAssetsWorldTexturePath(const RenderMeshInstance *instance,uint32_t material,uint8_t variant) {
    char key[96];
    if(!instance || !WorldInstance(instance) ||
       (SessionProviderActive() && (instance->assetKey & 0x80000000u))) return NULL;
    return WorldTexturePath(instance,material,variant,key);
}
static const RageRuntimeCachedMesh *WorldMesh(const RenderMeshInstance *instance) {
    if ((instance->assetKey & ~RAGE_WORLD_MODEL_KEY)!=s_worldBank) return NULL;
    return &s_worldModels[(instance->assetKey & RAGE_WORLD_MODEL_KEY)?0:1];
}

static const RageRuntimeCachedMesh *TrackMeshOverride(
    const RageRuntimeCachedMesh *base,const RenderMeshInstance *instance,
    int residentOnly) {
    char key[96],file[1600];
    if(!base||(!s_modReady&&!s_hdManifest)||!AssetTrackMeshId(key,sizeof(key),instance->assetKey,
        instance->assetSet))return base;
    unsigned slot=TrackMeshSlot(instance);
    if(slot>=sizeof(s_trackMeshes)/sizeof(s_trackMeshes[0]))return base;
    if(s_trackMeshes[slot].mesh.ownedBytes)
        return s_trackMeshes[slot].needsTextureOverrides&&!s_textureOverridesEnabled
            ?base:&s_trackMeshes[slot].mesh;
    if(residentOnly||s_trackMeshes[slot].checked)return base;
    s_trackMeshes[slot].checked=1;
    const char *root=NULL;
    const char *relative=MeshOverride(key,NULL,&root,0);
    if(!relative)return base;
    int length=snprintf(file,sizeof(file),"%s/%s",root,relative);
    SDL_PathInfo info;size_t size=0;void *bytes=NULL;RageRuntimeMesh mesh;
    if(length<0||(size_t)length>=sizeof(file)||!SDL_GetPathInfo(file,&info)||
       info.type!=SDL_PATHTYPE_FILE||info.size>128u*1024u*1024u)goto failed;
    bytes=SDL_LoadFile(file,&size);
    if(!bytes||!RuntimeMeshOpen(&mesh,bytes,size)||mesh.meshCount!=base->mesh.meshCount)goto failed;
    s_trackMeshes[slot].needsTextureOverrides=RuntimeMeshNeedsTextureOverrides(&mesh);
    if(s_trackMeshes[slot].needsTextureOverrides&&!s_textureOverridesEnabled){
        SDL_free(bytes);
        fprintf(stderr,"rage-port: track mesh %s requires replacement textures; using imported geometry in memory-saving mode\n",key);
        return base;
    }
    if(!RuntimeCachedMeshAdopt(&s_trackMeshes[slot].mesh,bytes,size,ReleaseTrackBytes,NULL))goto failed;
    s_trackMeshes[slot].hd=root==s_hdRoot;
    s_trackMeshes[slot].mesh.assetKey=instance->assetKey;
    s_trackMeshes[slot].mesh.assetSet=instance->assetSet;
    return &s_trackMeshes[slot].mesh;
failed:
    SDL_free(bytes);fprintf(stderr,"rage-port: invalid track mesh override %s\n",key);
    return base;
}

static void AuthoredCarKey(const AuthoredCarReplacement *car, char *key, size_t size) {
    snprintf(key, size, "car.%s.%u.part.%u",
             car->assetSet == RAGE_RENDER_ASSET_MODEL_BANK ? "player" : "rival",
             (unsigned)car->assetKey, (unsigned)car->submesh);
}

int ModernAssetsCarCatalog(void) {
    size_t i;
    puts("{\"parts\":[");
    for (i = 0; i != RAGE_AUTHORED_CAR_COUNT; i++) {
        const AuthoredCarReplacement *car = &s_authoredCars[i];
        RageRuntimeMesh mesh;
        char key[96];
        const unsigned char *name = (const unsigned char *)car->name;
        if (!RuntimeMeshOpen(&mesh, car->bytes, car->byteCount)) return 0;
        AuthoredCarKey(car, key, sizeof(key));
        printf("%s{\"key\":\"%s\",\"name\":\"", i ? "," : "", key);
        for (; *name; name++) {
            if (*name == '"' || *name == '\\') putchar('\\');
            if (*name < 32 || *name >= 127) printf("\\u%04x", *name);
            else putchar(*name);
        }
        printf("\",\"bank\":%u,\"part\":%u,\"rival\":%s,\"vertices\":%u,\"triangles\":%u}",
               (unsigned)car->assetKey, (unsigned)car->submesh,
               car->assetSet == RAGE_RENDER_ASSET_MODEL_BANK ? "false" : "true",
               mesh.vertexCount, mesh.indexCount / 3);
    }
    puts("]}");
    return !ferror(stdout);
}

int ModernAssetsExportCar(const char *key, const char *path) {
    size_t i;
    if (!key || !path || !*path) return 0;
    for (i = 0; i != RAGE_AUTHORED_CAR_COUNT; i++) {
        const AuthoredCarReplacement *car = &s_authoredCars[i];
        char candidate[96];
        FILE *file;
        int ok;
        AuthoredCarKey(car, candidate, sizeof(candidate));
        if (strcmp(key, candidate)) continue;
        file = fopen(path, "wb");
        if (!file) return 0;
        ok = fwrite(car->bytes, 1, car->byteCount, file) == car->byteCount;
        if (fclose(file)) ok = 0;
        if (!ok) remove(path);
        if (ok) {
            size_t m;
            printf("{\"materials\":[");
            for (m = 0; m < car->materialCount; m++) {
                const AuthoredCarMaterial *material = &car->materials[m];
                printf("%s{\"source\":%u,\"page\":%u,\"clut\":%u}",
                       m ? "," : "", material->source, material->page, material->clut);
            }
            puts("]}");
        }
        return ok;
    }
    fprintf(stderr, "rage-port: unknown car mesh %s\n", key);
    return 0;
}

static int AuthoredCarMatches(const AuthoredCarReplacement *car,
                             const RenderMeshInstance *instance) {
    uint32_t assetKey = instance->assetKey;
    if (instance->assetSet == RAGE_RENDER_ASSET_TRACK_MODEL_BANK_1 &&
        assetKey >= 136 && assetKey < RAGE_MOD_ASSET_ENTRY_COUNT &&
        (assetKey & 1u) == 0) {
        assetKey = 88;
    }
    return car->assetKey == assetKey &&
           car->assetSet == instance->assetSet;
}

static void ReleaseAuthoredBytes(void *context, const void *bytes) {
    (void)context;
    free((void *)bytes);
}

static const RageRuntimeCachedMesh *ModernAuthoredCar(
    const RageRuntimeCachedMesh *base, const RenderMeshInstance *instance,
    int imported) {
    RageRuntimeMeshReplacement *parts=NULL;
    void **partBytes=NULL;
    uint32_t partCount=0;
    RageRuntimeCachedMesh *entry;
    size_t ownedSize = 0;
    void *owned = NULL;
    size_t first, i;
    int raw=ModAssetGeometryChanged(instance->assetKey);
    int authored = !raw&&RuntimeConfigInt("modern.authored_cars", 1, 0, 1);
    if (!base) return NULL;
    unsigned trackSlot=TrackMeshSlot(instance);
    int fullTrack=trackSlot<sizeof(s_trackMeshes)/sizeof(s_trackMeshes[0])&&base==&s_trackMeshes[trackSlot].mesh;
    int fullHdTrack=fullTrack&&s_trackMeshes[trackSlot].hd;
    if(fullTrack)authored=0; /* Do not repaint a supplied bank with embedded rivals. */
    if (instance->assetSet != RAGE_RENDER_ASSET_MODEL_BANK &&
        instance->assetSet != RAGE_RENDER_ASSET_TRACK_MODEL_BANK_1) return base;
    for (first = 0; first != RAGE_AUTHORED_CAR_COUNT; first++)
        if (AuthoredCarMatches(&s_authoredCars[first], instance)) break;
    int nativeOnly = first == RAGE_AUTHORED_CAR_COUNT;
    if ( (nativeOnly || instance->assetKey >= 136) && instance->assetKey >= RAGE_MOD_ASSET_ENTRY_COUNT) return base;
    if (nativeOnly && (!s_modReady || !s_modManifest->meshCount) &&
        (!s_hdManifest || !s_hdManifest->meshCount)) return base;
    if (nativeOnly) authored = 0;
    entry = &s_authoredCarMesh[(nativeOnly || instance->assetKey >= 136) ? RAGE_AUTHORED_CAR_COUNT + instance->assetKey : first];
    if (entry->ownedBytes) return entry;
    parts=calloc(base->mesh.meshCount,sizeof(*parts));
    partBytes=calloc(base->mesh.meshCount,sizeof(*partBytes));
    if(!parts || !partBytes)goto failed;
    for (i = nativeOnly ? 0 : first;
         i < (nativeOnly ? base->mesh.meshCount : RAGE_AUTHORED_CAR_COUNT); i++) {
        AuthoredCarReplacement original = {.name="Original", .assetKey=instance->assetKey,
            .assetSet=instance->assetSet, .submesh=(uint16_t)i};
        const AuthoredCarReplacement *car = nativeOnly ? &original : &s_authoredCars[i];
        AuthoredCarReplacement keyCar;
        RageRuntimeMesh body;
        uint32_t map[RAGE_CAR_SURFACE_SOURCE_STRIDE * RAGE_CAR_SURFACE_COUNT];
        size_t j;
        void *modBytes = NULL;
        const char *override;
        char key[96], fullPath[1600];
        if (!AuthoredCarMatches(car, instance)) continue;
        keyCar = *car;
        keyCar.assetKey = instance->assetKey;
        AuthoredCarKey(&keyCar, key, sizeof(key));
        const char *meshRoot=NULL;char fallbackKey[96]={0};
        if(car->assetSet==RAGE_RENDER_ASSET_MODEL_BANK&&car->submesh>=4&&car->submesh<=21){
            AuthoredCarReplacement fallback=keyCar;fallback.submesh=(car->submesh&1u)?3u:2u;
            AuthoredCarKey(&fallback,fallbackKey,sizeof(fallbackKey));
        }
        override=MeshOverride(key,*fallbackKey?fallbackKey:NULL,&meshRoot,fullHdTrack);
        if (!authored && !override) continue;
        if (override) {
            size_t modSize;
            snprintf(fullPath, sizeof(fullPath), "%s/%s", meshRoot, override);
            modBytes = SDL_LoadFile(fullPath, &modSize);
            if (!modBytes || !RuntimeMeshOpen(&body, modBytes, modSize) ||
                body.meshCount != 1) {
                fprintf(stderr, "rage-port: invalid car mesh override %s: %s\n", key, fullPath);
                SDL_free(modBytes);
                goto failed;
            }
        } else if (!RuntimeMeshOpen(&body, car->bytes, car->byteCount)) {
            fprintf(stderr, "rage-port: authored %s asset %u submesh %u: embedded mesh unreadable\n",
                    car->name, car->assetKey, car->submesh);
            goto failed;
        }
        for (j = 0; j < sizeof(map)/sizeof(map[0]); j++) map[j] = UINT32_MAX;
        int bankBindings = override ? RuntimeMeshCarBindings(&body) : 0;
        if (bankBindings < 0) {
            SDL_free(modBytes);
            fprintf(stderr, "rage-port: mixed car material bindings %s\n", key);
            goto failed;
        }
        if (bankBindings || (raw && override)) {
            RageImportedTextureKey texture;
            for (j=0; j<RAGE_CAR_SURFACE_SOURCE_STRIDE &&
                 NativeAssetImporterMaterialKey(instance,(uint32_t)j,&texture); j++) {
                for (unsigned surface=0; surface<RAGE_CAR_SURFACE_COUNT; surface++)
                    map[j + surface*RAGE_CAR_SURFACE_SOURCE_STRIDE] =
                        (uint32_t)j + surface*RAGE_CAR_SURFACE_RUNTIME_STRIDE;
            }
        }else for (j = 0; j < car->materialCount; j++) {
            const AuthoredCarMaterial *material = &car->materials[j];
            int slot = imported ? NativeAssetImporterMaterialSlot(instance,
                material->page, material->clut) : material->cacheSlot;
            if (slot < 0 || slot >= RAGE_CAR_SURFACE_RUNTIME_STRIDE ||
                material->source >= RAGE_CAR_SURFACE_SOURCE_STRIDE) {
                fprintf(stderr, "rage-port: %s asset %u material %u unavailable\n",
                        car->name, car->assetKey, material->source);
                SDL_free(modBytes);
                goto failed;
            }
            map[material->source] = (uint32_t)slot;
            for (unsigned surface = 1; surface < RAGE_CAR_SURFACE_COUNT; surface++)
                map[material->source + surface * RAGE_CAR_SURFACE_SOURCE_STRIDE] =
                    (uint32_t)slot + surface * RAGE_CAR_SURFACE_RUNTIME_STRIDE;
        }
        if(partCount>=base->mesh.meshCount){SDL_free(modBytes);goto failed;}
        uint32_t *materialMap=malloc(sizeof(map));
        if(!materialMap){SDL_free(modBytes);goto failed;}
        memcpy(materialMap,map,sizeof(map));
        parts[partCount]=(RageRuntimeMeshReplacement){car->submesh,body,
            materialMap,sizeof(map)/sizeof(map[0])};
        partBytes[partCount++]=modBytes;
        if (override)
            fprintf(stderr, "rage-port: car mesh override %s <- %s (%u triangles, %s bindings)\n",
                    key, fullPath, body.indexCount / 3,
                    bankBindings || raw ? "bank" : "built-in");
        fprintf(stderr, "rage-port: authored %s %s %s installed asset=%u (%u triangles)\n",
                car->name, car->assetSet == RAGE_RENDER_ASSET_MODEL_BANK ? "player" : "rival",
                (car->assetSet == RAGE_RENDER_ASSET_MODEL_BANK ? car->submesh == 0 : car->submesh % 5 == 0) ? "body" : "wheel",
                car->assetKey, body.indexCount/3);
    }
    if (!partCount) { free(parts);free(partBytes);return base; }
    owned=RuntimeMeshReplaceMany(&base->mesh,parts,partCount,&ownedSize);
    for(uint32_t p=0;p<partCount;p++){free((void *)parts[p].materials);SDL_free(partBytes[p]);}
    free(parts);free(partBytes);parts=NULL;partBytes=NULL;partCount=0;
    if(!owned)goto failed;
    if (!RuntimeCachedMeshAdopt(entry, owned, ownedSize, ReleaseAuthoredBytes, NULL))
        goto failed;
    entry->assetKey = base->assetKey;
    entry->assetSet = base->assetSet;
    entry->location = base->location;
    return entry;
failed:
    for(uint32_t p=0;p<partCount;p++){free((void *)parts[p].materials);SDL_free(partBytes[p]);}
    free(parts);free(partBytes);
    free(owned);
    return NULL;
}

enum {
    MODERN_ASSET_CACHE_CAPACITY = 4096,
    MODERN_ASSET_MAX_IMAGE_DIMENSION = 16384,
};

static char s_root[1024];
static void *s_indexBytes;
static size_t s_indexSize;
static void *s_environmentIndexBytes;
static size_t s_environmentIndexSize;
static RageRuntimeCachedMesh s_entries[MODERN_ASSET_CACHE_CAPACITY];
static RageRuntimeMeshCache s_cache;
static uint64_t s_generation;
/* Publish a source only after its initialization succeeds. Readiness and
 * provider selection are one state, not independently mutable flags. */
typedef enum ModernAssetSource {
    MODERN_ASSET_SOURCE_NONE,
    MODERN_ASSET_SOURCE_CACHE,
    MODERN_ASSET_SOURCE_DISC
} ModernAssetSource;
static ModernAssetSource s_source;
typedef struct ModernMaterialCatalog {
    struct ModernMaterialCatalog *next;
    RageMaterialCatalog catalog;
    size_t pathLength;
    char path[];
} ModernMaterialCatalog;
/* Like resident meshes, validated definitions belong to the asset session.
 * Catalogs share by relative sidecar path, not by a particular mesh/variant.
 * Pixel buffers remain caller-owned and are loaded separately. */
static ModernMaterialCatalog *s_materialCatalogs;

static void ModernAssetsInitModProvider(void) {
    const char *root = ModAssetsDirectory();
    size_t rootLength;
    s_modRoot[0] = '\0';
    s_modManifest = NULL;
    s_modReady = 0;
    if (root == NULL || root[0] == '\0') return;
    rootLength = strlen(root);
    if (rootLength >= sizeof(s_modRoot)) {
        fprintf(stderr, "rage-port: semantic mod path is too long\n");
        return;
    }
    memcpy(s_modRoot, root, rootLength + 1);
    s_modManifest = ModAssetsManifest();
    if (s_modManifest == NULL) return;
    s_modReady = 1;
    fprintf(stderr, "rage-port: semantic asset mod %s from %s\n",
            s_modManifest->id[0] != '\0' ? s_modManifest->id : "(unnamed)",
            s_modRoot);
}

static int ModernAssetReadFile(void *context, const char *path,
                               size_t pathLength, const void **bytes,
                               size_t *size) {
    char fullPath[sizeof(s_root) + 1024];
    size_t rootLength = strlen(s_root);
    void *file;
    (void)context;
    if (bytes == NULL || size == NULL) return 0;
    *bytes = NULL;
    *size = 0;
    if (!AssetPathIsRelativeFile(path, pathLength)) return 0;
    if (rootLength + 1 + pathLength + 1 > sizeof(fullPath)) return 0;
    memcpy(fullPath, s_root, rootLength);
    fullPath[rootLength] = '/';
    memcpy(fullPath + rootLength + 1, path, pathLength);
    fullPath[rootLength + 1 + pathLength] = '\0';
    file = SDL_LoadFile(fullPath, size);
    if (file == NULL) return 0;
    *bytes = file;
    return 1;
}

static void ModernAssetFreeFile(void *context, const void *bytes) {
    (void)context;
    SDL_free((void *)bytes);
}

static SDL_EnumerationResult SDLCALL ModernFindEnvironmentIndex(
    void *context, const char *directory, const char *name) {
    (void)directory;
    /* Case-insensitive comparison also covers Windows' default filesystem.
     * An oddly cased entry on a case-sensitive filesystem is rejected if the
     * canonical name cannot be opened, rather than treated as absent. */
    if (SDL_strcasecmp(name, "environment-index.txt") == 0) {
        *(int *)context = 1;
        return SDL_ENUM_SUCCESS;
    }
    return SDL_ENUM_CONTINUE;
}

static int ModernAssetsTryRoot(const char *root) {
    char indexPath[sizeof(s_root) + 32];
    char environmentIndexPath[sizeof(s_root) + 32];
    size_t rootLength;
    if (root == NULL || root[0] == '\0') return 0;
    rootLength = strlen(root);
    if (rootLength == 0 || rootLength >= sizeof(s_root) ||
        rootLength + sizeof("/runtime-index.txt") > sizeof(indexPath)) {
        fprintf(stderr, "rage-port: native asset path is too long\n");
        return 0;
    }
    memcpy(s_root, root, rootLength + 1);
    snprintf(indexPath, sizeof(indexPath), "%s/runtime-index.txt", s_root);
    s_indexBytes = SDL_LoadFile(indexPath, &s_indexSize);
    if (s_indexBytes == NULL) return 0;
    if (RuntimeIndexVersion(s_indexBytes, s_indexSize) !=
        RAGE_RUNTIME_INDEX_VERSION) {
        fprintf(stderr,
                "rage-port: native asset cache %s uses an incompatible "
                "material contract; regenerate it with this build\n", s_root);
        SDL_free(s_indexBytes);
        s_indexBytes = NULL;
        s_indexSize = 0;
        return 0;
    }
    size_t errorLine;
    if (!RuntimeIndexValidate(s_indexBytes, s_indexSize, &errorLine)) {
        fprintf(stderr, "rage-port: invalid native asset index %s:%zu\n",
                indexPath, errorLine);
        SDL_free(s_indexBytes);
        s_indexBytes = NULL;
        s_indexSize = 0;
        return 0;
    }
    snprintf(environmentIndexPath, sizeof(environmentIndexPath),
             "%s/environment-index.txt", s_root);
    /* SDL_LoadFile/GetPathInfo do not distinguish absence from other errors.
     * Only a successful directory enumeration proves this optional file is
     * absent. Any existing but unreadable entry invalidates the asset root. */
    int environmentExists = 0;
    if (!SDL_EnumerateDirectory(root, ModernFindEnvironmentIndex, &environmentExists)) {
        fprintf(stderr, "rage-port: cannot inspect native asset directory %s: %s\n",
                root, SDL_GetError());
        goto invalidEnvironment;
    }
    if (environmentExists) {
        SDL_PathInfo info;
        if (!SDL_GetPathInfo(environmentIndexPath, &info) || info.type != SDL_PATHTYPE_FILE) {
            fprintf(stderr, "rage-port: environment asset index is not a readable file: %s\n",
                    environmentIndexPath);
            goto invalidEnvironment;
        }
        s_environmentIndexBytes = SDL_LoadFile(environmentIndexPath, &s_environmentIndexSize);
        if (s_environmentIndexBytes == NULL) {
            fprintf(stderr, "rage-port: cannot read environment asset index %s: %s\n",
                    environmentIndexPath, SDL_GetError());
            goto invalidEnvironment;
        }
    }
    if (s_environmentIndexBytes != NULL &&
        !EnvironmentIndexValidate(s_environmentIndexBytes, s_environmentIndexSize,
                                  MODERN_ASSET_MAX_IMAGE_DIMENSION, &errorLine)) {
        fprintf(stderr, "rage-port: invalid environment asset index %s:%zu\n",
                environmentIndexPath, errorLine);
        goto invalidEnvironment;
    }
    RuntimeMeshCacheInit(&s_cache, s_indexBytes, s_indexSize,
                             ModernAssetReadFile, ModernAssetFreeFile, NULL,
                             s_entries, MODERN_ASSET_CACHE_CAPACITY);
    fprintf(stderr, "rage-port: native asset cache %s\n", s_root);
    return 1;
invalidEnvironment:
    SDL_free(s_environmentIndexBytes);
    s_environmentIndexBytes = NULL;
    s_environmentIndexSize = 0;
    SDL_free(s_indexBytes);
    s_indexBytes = NULL;
    s_indexSize = 0;
    return 0;
}

int ModernAssetsInit(void) {
    const char *configured;
    configured = RuntimeConfigGetForced("modern.assets");
    if (s_source != MODERN_ASSET_SOURCE_NONE) {
        if (configured == NULL || configured[0] == '\0') return 1;
        if (strcmp(configured, "disc") != 0)
            return ModernAssetsInitRoot(configured);
        if (s_source == MODERN_ASSET_SOURCE_DISC) return 1;
        fprintf(stderr, "rage-port: cannot switch an active native cache session to disc assets\n");
        return 0;
    }
    ModernAssetsInitModProvider();
    /* Normal startup always follows the selected disc. A prebuilt cache has
     * no verified disc/importer identity, so it is an explicit developer
     * override only, never an implicitly discovered source. */
    if (configured != NULL && strcmp(configured, "disc") == 0) {
        configured = NULL;
    } else if (configured != NULL && configured[0] != '\0') {
        if (ModernAssetsTryRoot(configured)) {
            s_source = MODERN_ASSET_SOURCE_CACHE;
            ++s_generation;
            return 1;
        }
        fprintf(stderr, "rage-port: native asset cache unavailable: %s\n",
                configured);
        return 0;
    }
    if (NativeAssetImporterReady()) {
        s_source = MODERN_ASSET_SOURCE_DISC;
        ++s_generation;
        fprintf(stderr, "rage-port: native assets generated by C importer\n");
        return 1;
    }
    fprintf(stderr,
            "rage-port: could not generate modern renderer assets from the "
            "selected disc image; select a valid Rage Racer CUE or Track 01 BIN\n");
    return 0;
}

int ModernAssetsInitRoot(const char *root) {
    if (s_source != MODERN_ASSET_SOURCE_NONE) {
        if (root == NULL ||
            (s_source == MODERN_ASSET_SOURCE_CACHE && strcmp(root, s_root) == 0))
            return 1;
        fprintf(stderr, "rage-port: cannot change native asset source in an active session; shut down the session first\n");
        return 0;
    }
    ModernAssetsInitModProvider();
    if (ModernAssetsTryRoot(root)) {
        s_source = MODERN_ASSET_SOURCE_CACHE;
        ++s_generation;
        return 1;
    }
    fprintf(stderr, "rage-port: native asset cache unavailable: %s\n",
            root != NULL ? root : "(null)");
    return 0;
}

uint64_t ModernAssetsGeneration(void) { return s_generation + SessionProviderRevision(); }

void ModernAssetsShutdown(void) {
    if (s_source != MODERN_ASSET_SOURCE_NONE) ++s_generation;
    ModernPreparedMaterialsClear(&s_preparedMaterials);
    s_preparedTrackRevision = UINT64_MAX;
    ClearOverrideMeshes();
    RuntimeMeshCacheRelease(&s_cache);
    while (s_materialCatalogs) {
        ModernMaterialCatalog *entry = s_materialCatalogs;
        s_materialCatalogs = entry->next;
        RenderMaterialCatalogRelease(&entry->catalog);
        SDL_free(entry);
    }
    NativeAssetImporterShutdown();
    if (s_indexBytes != NULL) SDL_free(s_indexBytes);
    if (s_environmentIndexBytes != NULL) SDL_free(s_environmentIndexBytes);
    s_indexBytes = NULL;
    s_indexSize = 0;
    s_environmentIndexBytes = NULL;
    s_environmentIndexSize = 0;
    s_source = MODERN_ASSET_SOURCE_NONE;
    s_root[0] = '\0';
    s_modRoot[0] = '\0';
    s_modManifest = NULL;
    s_modReady = 0;
    free(s_hdManifest);s_hdManifest=NULL;s_hdRoot[0]=0;
    /* Full asset-session shutdown only. Presentation/device restart must keep
     * the manifest alive together with the meshes that were derived from it. */
    ModAssetsShutdown();
}

typedef struct MeshProviderRequest {
    const RenderMeshInstance *instance;
    const RageRuntimeCachedMesh *mesh;
    int residentOnly;
} MeshProviderRequest;
static RageResourceStatus ResolveImportedMesh(void *context) {
    MeshProviderRequest *request=context;
    if(s_source != MODERN_ASSET_SOURCE_DISC)return RAGE_RESOURCE_MISSING;
    request->mesh=request->residentOnly
        ? NativeAssetImporterPeek(request->instance->assetKey,request->instance->assetSet)
        : NativeAssetImporterFind(request->instance);
    return request->mesh?RAGE_RESOURCE_READY:RAGE_RESOURCE_ERROR;
}
static RageResourceStatus ResolveCachedMesh(void *context) {
    MeshProviderRequest *request=context;
    if (s_source == MODERN_ASSET_SOURCE_DISC)return RAGE_RESOURCE_MISSING;
    if (request->residentOnly) {
        request->mesh = RuntimeMeshCachePeek(&s_cache,
            request->instance->assetKey, request->instance->assetSet);
        return request->mesh ? RAGE_RESOURCE_READY : RAGE_RESOURCE_MISSING;
    }
    RageRuntimeMeshStatus status = RuntimeMeshCacheResolve(&s_cache,
        request->instance->assetKey, request->instance->assetSet, &request->mesh);
    return status == RAGE_RUNTIME_MESH_READY ? RAGE_RESOURCE_READY :
        status == RAGE_RUNTIME_MESH_MISSING ? RAGE_RESOURCE_MISSING : RAGE_RESOURCE_ERROR;
}
static const RageRuntimeCachedMesh *ResolveBaseMesh(const RenderMeshInstance *instance,int residentOnly) {
    MeshProviderRequest request={instance,NULL,residentOnly};
    const RageResourceProvider providers[]={{ResolveImportedMesh,&request},{ResolveCachedMesh,&request}};
    if(ResourceProviderResolve(providers,2,NULL)!=RAGE_RESOURCE_READY)return NULL;
    return TrackMeshOverride(request.mesh,instance,residentOnly);
}
const RageRuntimeCachedMesh *ModernAssetsFind(
    const RenderMeshInstance *instance) {
    if (instance && (instance->flags & RAGE_SESSION_INSTANCE)) return SessionProviderMesh(instance);
    if (s_source == MODERN_ASSET_SOURCE_NONE || instance == NULL) return NULL;
    if (WorldInstance(instance)) return WorldMesh(instance);
    return ModernAuthoredCar(ResolveBaseMesh(instance,0),instance,(s_source == MODERN_ASSET_SOURCE_DISC));
}

int ModernAssetsReady(void) {
    return (s_source != MODERN_ASSET_SOURCE_NONE);
}

static int ModernAssetsLoadRootPngFile(const char *root,const char *key,
                                      const char *relativePath,
                                      ModernAssetImage *image) {
    if (!s_textureOverridesEnabled && (!key || strncmp(key,"world.",6))) return 0;
    char fullPath[1900];
    SDL_Surface *source = NULL, *converted = NULL;
    uint8_t *pixels = NULL;
    size_t rowSize, size;
    int row;
    if (relativePath == NULL ||
        snprintf(fullPath, sizeof(fullPath), "%s/%s", root,
                 relativePath) >= (int)sizeof(fullPath)) return 0;
    int cacheAtlas = key && !strncmp(key,"car.",4) && strstr(key,".paintable");
    if (cacheAtlas && s_carSourceAtlas.pixels && !strcmp(fullPath,s_carSourcePath)) {
        *image=s_carSourceAtlas;
        image->pixels=SDL_malloc(image->size);
        if(!image->pixels)return 0;
        memcpy(image->pixels,s_carSourceAtlas.pixels,image->size);
        return 1;
    }
    source = ModernLoadImage(SDL_IOFromFile(fullPath, "rb"),
                           MODERN_ASSET_MAX_IMAGE_DIMENSION);
    if (source == NULL) {
        fprintf(stderr, "rage-port: cannot load texture override %s: %s\n",
                fullPath, SDL_GetError());
        return 0;
    }
    if(source->format == SDL_PIXELFORMAT_RGBA32 && SDL_GetSurfaceColorspace(source)==SDL_COLORSPACE_SRGB &&
       !SDL_SurfaceHasColorKey(source)) converted = source;
    else {
        converted = SDL_ConvertSurface(source, SDL_PIXELFORMAT_RGBA32);
        SDL_DestroySurface(source);
    }
    if (converted == NULL || converted->w <= 0 || converted->h <= 0 ||
        converted->w > MODERN_ASSET_MAX_IMAGE_DIMENSION ||
        converted->h > MODERN_ASSET_MAX_IMAGE_DIMENSION) goto fail;
    rowSize = (size_t)converted->w * 4u;
    if ((size_t)converted->h > SIZE_MAX / rowSize) goto fail;
    size = rowSize * (size_t)converted->h;
    if (size > UINT32_MAX) goto fail;
    pixels = SDL_malloc(size);
    if (pixels == NULL) goto fail;
    for (row = 0; row < converted->h; row++)
        memcpy(pixels + (size_t)row * rowSize,
               (const uint8_t *)converted->pixels +
                   (size_t)row * (size_t)converted->pitch,
               rowSize);
    if (!RageSpeedUnitsPatchRGBA(key, pixels, (unsigned)converted->w, (unsigned)converted->h)) goto fail;
    image->pixels = pixels;
    image->size = size;
    image->width = (uint32_t)converted->w;
    image->height = (uint32_t)converted->h;
    if(cacheAtlas && size <= 16u*1024u*1024u) {
        ClearCarSourceAtlas();
        s_carSourceAtlas=*image;
        s_carSourceAtlas.pixels=SDL_malloc(size);
        if(s_carSourceAtlas.pixels) {
            memcpy(s_carSourceAtlas.pixels,pixels,size);
            snprintf(s_carSourcePath,sizeof(s_carSourcePath),"%s",fullPath);
        }
    }
    SDL_DestroySurface(converted);
    fprintf(stderr, "rage-port: native texture override %s <- %s (%ux%u)\n",
            key, relativePath, image->width, image->height);
    return 1;
fail:
    if (pixels != NULL) SDL_free(pixels);
    if (converted != NULL) SDL_DestroySurface(converted);
    fprintf(stderr, "rage-port: invalid texture override %s\n", fullPath);
    return 0;
}

static int ModernAssetsExpandSkyStripIfNeeded(
    ModernAssetImage *image, const RageSkyPanoramaLayout *layout) {
    size_t expandedSize;
    uint8_t *expanded;
    if (image == NULL || layout == NULL) return 0;
    if (image->width < 512u || image->height < 128u ||
        (image->width % 8u) != 0u || image->width != image->height * 4u ||
        image->height > MODERN_ASSET_MAX_IMAGE_DIMENSION / 2u) {
        return 1;
    }
    expandedSize = (size_t)image->width * (size_t)image->height * 2u * 4u;
    expanded = SDL_malloc(expandedSize);
    if (expanded == NULL ||
        !RageSkyExpandPanoramaLayoutScaled(expanded, expandedSize,
                                           image->pixels, image->size,
                                           image->width, image->height,
                                           layout)) {
        SDL_free(expanded);
        return 0;
    }
    ModernAssetFreeFile(NULL, image->pixels);
    image->pixels = expanded;
    image->size = expandedSize;
    image->height *= 2u;
    return 1;
}

int ModernAssetsLoadSkyImage(uint32_t assetKey,
    const RageSkyPanoramaLayout *capturedLayout, ModernAssetImage *image) {
    if(SessionProviderActive()) {
        memset(image,0,sizeof(*image));
        if(!SessionProviderSky(&image->pixels,&image->width,&image->height))return 0;
        image->size=(size_t)image->width*image->height*4u;return 1;
    }
    RageSkyPanoramaLayout layout;
    const char *bytes = (const char *)s_environmentIndexBytes;
    RageRuntimeEnvironmentLocation location;
    const void *pixels;
    size_t size, expectedSize;
    if (image == NULL) return 0;
    memset(image, 0, sizeof(*image));
    if (capturedLayout != NULL) layout = *capturedLayout;
    else RageSkyCapturePanoramaLayout(&layout, g_SkyTileMap, g_SkyRowBase);
    /* The main view uses the authored page atlas. Expand that same atlas for
     * the native mirror, preserving its palette and captured tile selection. */
    if (ModernAssetsLoadSkyAtlas(assetKey, image)) {
        size_t panoramaSize = image->size * 2u;
        uint8_t *panorama = SDL_malloc(panoramaSize);
        if (panorama == NULL || !RageSkyExpandTexturePageLayoutScaled(
                panorama, panoramaSize, image->pixels, image->size,
                image->width, &layout)) {
            SDL_free(panorama);
            ModernAssetsFreeMaterialImage(image);
            return 0;
        }
        uint32_t width = image->width * 2u, height = image->height;
        ModernAssetsFreeMaterialImage(image);
        image->pixels = panorama;
        image->size = panoramaSize;
        image->width = width;
        image->height = height;
        return 1;
    }
    if (s_hdManifest) {
        char id[64];const char *path;
        if(AssetSkyId(id,sizeof(id),assetKey)&&(path=ModManifestFindTexture(s_hdManifest,id))&&
           ModernAssetsLoadRootPngFile(s_hdRoot,id,path,image)){
            if(!ModernAssetsExpandSkyStripIfNeeded(image,&layout)){ModernAssetsFreeMaterialImage(image);return 0;}
            return 1;
        }
    }
    if (s_modReady) {
        char skyId[64];
        const char *relativePath;
        if (AssetSkyId(skyId, sizeof(skyId), assetKey) &&
            (relativePath = ModManifestFindTexture(s_modManifest, skyId)) != NULL &&
            ModernAssetsLoadRootPngFile(s_modRoot,skyId, relativePath, image)) {
            if (!ModernAssetsExpandSkyStripIfNeeded(image, &layout)) {
                ModernAssetsFreeMaterialImage(image);
                return 0;
            }
            return 1;
        }
    }
    if (s_source == MODERN_ASSET_SOURCE_DISC)
        return NativeAssetImporterLoadSky(assetKey, &layout, image);
    if (s_source == MODERN_ASSET_SOURCE_NONE || bytes == NULL) return 0;
    if (!EnvironmentIndexFind(bytes, s_environmentIndexSize, assetKey,
                               MODERN_ASSET_MAX_IMAGE_DIMENSION, &location)) return 0;
    expectedSize = (size_t)location.width * location.height * 4u;
    if (!ModernAssetReadFile(NULL, location.path, location.pathLength, &pixels, &size))
        return 0;
    if (size != expectedSize) {
        ModernAssetFreeFile(NULL, pixels);
        return 0;
    }
    image->pixels = (void *)pixels;
    image->size = size;
    image->width = location.width;
    image->height = location.height;
    if (!ModernAssetsExpandSkyStripIfNeeded(image, &layout)) {
        ModernAssetsFreeMaterialImage(image);
        return 0;
    }
    return 1;
}

uint32_t ModernAssetsCachedMeshCount(void) {
    if (s_source == MODERN_ASSET_SOURCE_NONE) return 0;
    return (s_source == MODERN_ASSET_SOURCE_DISC) ? NativeAssetImporterMeshCount()
                            : s_cache.count;
}

const RageRuntimeMesh *ModernAssetsMeshLookup(
    void *context, const RenderMeshInstance *instance) {
    const RageRuntimeCachedMesh *cached;
    (void)context;
    cached = ModernAssetsFind(instance);
    return cached != NULL ? &cached->mesh : NULL;
}

const RageRuntimeMesh *ModernAssetsResidentMeshLookup(
    void *context, const RenderMeshInstance *instance) {
    (void)context;
    if(instance && (instance->flags & RAGE_SESSION_INSTANCE)) {
        const RageRuntimeCachedMesh *mesh=SessionProviderMesh(instance);
        return mesh?&mesh->mesh:NULL;
    }
    if (s_source == MODERN_ASSET_SOURCE_NONE || instance == NULL) return NULL;
    if (WorldInstance(instance)) {
        const RageRuntimeCachedMesh *mesh=WorldMesh(instance);
        return mesh?&mesh->mesh:NULL;
    }
    for (size_t i = 0; i != RAGE_AUTHORED_CAR_COUNT; ++i) {
        if (AuthoredCarMatches(&s_authoredCars[i], instance) &&
            s_authoredCarMesh[i].ownedBytes != NULL)
            return &s_authoredCarMesh[i].mesh;
    }
    if (instance->assetKey < RAGE_MOD_ASSET_ENTRY_COUNT &&
        (instance->assetSet == RAGE_RENDER_ASSET_MODEL_BANK ||
         instance->assetSet == RAGE_RENDER_ASSET_TRACK_MODEL_BANK_1)) {
        const RageRuntimeCachedMesh *original = &s_authoredCarMesh[RAGE_AUTHORED_CAR_COUNT + instance->assetKey];
        if (original->ownedBytes) return &original->mesh;
    }
    const RageRuntimeCachedMesh *cached = ResolveBaseMesh(instance,1);
    return cached != NULL ? &cached->mesh : NULL;
}

static const char *ModernAssetsFindModMaterialProperties(
    const RenderMeshInstance *instance, uint32_t material,
    uint8_t variant) {
    char exactId[160], baseId[160];
    if ((!s_modReady && !s_hdManifest) || !AssetMaterialVariantId(
            exactId, sizeof(exactId), instance->assetKey,
            instance->assetSet, material, variant) ||
        !AssetMaterialId(baseId, sizeof(baseId), instance->assetKey,
                        instance->assetSet, material)) return NULL;
    RageModResolution resolved = ModManifestResolve(s_hdManifest, exactId, baseId, RAGE_MOD_RESOLVE_MATERIAL);
    if(!resolved.material)resolved=ModManifestResolve(s_modManifest,exactId,baseId,RAGE_MOD_RESOLVE_MATERIAL);
    return resolved.material != NULL ? resolved.material->properties : NULL;
}

static const RageMaterialCatalog *ModernAssetsMaterialCatalog(
    const char *path, size_t pathLength) {
    ModernMaterialCatalog *entry;
    const void *bytes;
    size_t size;
    if (!path || !pathLength || (pathLength == 1 && path[0] == '-')) return NULL;
    for (entry = s_materialCatalogs; entry; entry = entry->next)
        if (entry->pathLength == pathLength && !memcmp(entry->path, path, pathLength))
            return &entry->catalog;
    if (pathLength > SIZE_MAX - sizeof(*entry) ||
        !ModernAssetReadFile(NULL, path, pathLength, &bytes, &size)) return NULL;
    entry = SDL_calloc(1, sizeof(*entry) + pathLength);
    if (!entry) {
        ModernAssetFreeFile(NULL, bytes);
        return NULL;
    }
    int valid = RenderMaterialCatalogOpen(&entry->catalog, bytes, size);
    ModernAssetFreeFile(NULL, bytes);
    if (!valid) { SDL_free(entry); return NULL; }
    entry->pathLength = pathLength;
    memcpy(entry->path, path, pathLength);
    entry->next = s_materialCatalogs;
    s_materialCatalogs = entry;
    return &entry->catalog;
}

static int ModernAssetsFindMaterial(
    const RenderMeshInstance *instance, uint32_t material,
    uint8_t variant, RageRenderMaterial *definition,RageRenderMaterialStorage *storage) {
    const RageRuntimeCachedMesh *cached;
    const RageMaterialCatalog *catalog;
    if (definition == NULL || instance == NULL) return 0;
    cached = ModernAssetsFind(instance);
    if (!cached) return 0;
    catalog = ModernAssetsMaterialCatalog(cached->location.materialPath,
                                          cached->location.materialPathLength);
    if (!catalog || !RenderMaterialCatalogFind(catalog, material, variant, definition) ||
        !RenderMaterialStorePaths(definition, storage)) return 0;
    if (RuntimeConfigEnabled("diagnostics.modern_asset_trace")) {
        fprintf(stderr,
                "rage-port: native material asset=%u set=%u material=%u "
                "variant=%u path=%s\n",
                instance->assetKey, (unsigned)instance->assetSet, material,
                variant, storage->baseColorTexture);
    }
    return 1;
}

static int ModernAssetsLoadModImage(const RenderMeshInstance *instance,
                                    uint32_t material, uint8_t variant,
                                    ModernAssetImage *image, int *paintable) {
    char exactId[160], baseId[160];
    char paintExact[176], paintBase[176];
    char maskExact[176], maskBase[176];
    *paintable = 0;
    if ((!s_modReady && !s_hdManifest) ||
        !AssetMaterialVariantId(exactId, sizeof(exactId),
                                    instance->assetKey, instance->assetSet,
                                    material, variant) ||
        !AssetMaterialId(baseId, sizeof(baseId), instance->assetKey,
                             instance->assetSet, material)) return 0;
    snprintf(paintExact,sizeof(paintExact),"%s.paintable",exactId);
    snprintf(paintBase,sizeof(paintBase),"%s.paintable",baseId);
    snprintf(maskExact,sizeof(maskExact),"%s.paintmask",exactId);
    snprintf(maskBase,sizeof(maskBase),"%s.paintmask",baseId);
    const RageModManifest *layers[] = {s_hdManifest, s_modManifest};
    const char *roots[] = {s_hdRoot, s_modRoot};
    for (unsigned layer=0;layer<2;layer++) {
        if (instance->assetSet == RAGE_RENDER_ASSET_MODEL_BANK) {
            RageModResolution painted=ModManifestResolve(layers[layer],paintExact,paintBase,RAGE_MOD_RESOLVE_TEXTURE);
            if(painted.texture&&ModernAssetsLoadRootPngFile(roots[layer],painted.texture->key,painted.texture->path,image)){
                RageModResolution mask=ModManifestResolve(layers[layer],maskExact,maskBase,RAGE_MOD_RESOLVE_TEXTURE);
                if (mask.texture) {
                    if (!instance->hasCarPaint) return 1;
                    ModernAssetImage reference={0};
                    int ok=ModernAssetsLoadRootPngFile(roots[layer],mask.texture->key,mask.texture->path,&reference) &&
                        reference.width==image->width && reference.height==image->height &&
                        (!instance->hasCarPaint || CarPaintApplyAuthored(image->pixels,
                            reference.pixels,(size_t)image->width*image->height,
                            instance->carPaintColor1,instance->carPaintColor2));
                    ModernAssetsFreeMaterialImage(&reference);
                    if (!ok) {
                        ModernAssetsFreeMaterialImage(image);
                        fprintf(stderr,"rage-port: invalid authored paint mask %s\n",mask.texture->path);
                        return -1;
                    }
                    return 1;
                }
                *paintable=1;return 1;
            }
        }
        RageModResolution resolved=ModManifestResolve(layers[layer],exactId,baseId,RAGE_MOD_RESOLVE_TEXTURE);
        if(resolved.texture&&ModernAssetsLoadRootPngFile(roots[layer],resolved.texture->key,resolved.texture->path,image))return 1;
    }
    return 0;
}

static int ModernAssetsApplyCachedCarPaint(const RenderMeshInstance *instance,
                                           uint32_t material,
                                           const RageRenderMaterial *definition,
                                           ModernAssetImage *image) {
    const char *path = definition->baseColorTexture.text;
    const char *paintPath = definition->paintMask.text;
    size_t paintPathLength = definition->paintMask.length;
    const void *mask = NULL;
    size_t maskSize = 0;
    if (!instance->hasCarPaint || paintPath == NULL) return 1;
    if (!ModernAssetReadFile(NULL, paintPath, paintPathLength, &mask,
                             &maskSize) || maskSize != 256u * 256u ||
        !CarPaintApplyScaled(image->pixels, image->width, image->height,
                             mask, 256u, 256u,
                             instance->carPaintColor1,
                             instance->carPaintColor2)) {
        if (mask != NULL) ModernAssetFreeFile(NULL, mask);
        fprintf(stderr,
                "rage-port: native car paint mask unavailable for %s\n",
                path != NULL ? path : "(override)");
        return 0;
    }
    ModernAssetFreeFile(NULL, mask);
    if (RuntimeConfigEnabled("diagnostics.modern_asset_trace"))
        fprintf(stderr,
                "rage-port: native car paint asset=%u material=%u "
                "colors=%u,%u mask=%s\n",
                instance->assetKey, material,
                (unsigned)instance->carPaintColor1,
                (unsigned)instance->carPaintColor2, paintPath);
    return 1;
}

static int ModernAssetsLoadCachedImage(const RenderMeshInstance *instance,
                             uint32_t material,
                             RageRenderMaterial *definition,
                             ModernAssetImage *image) {
    const char *path;
    const void *pixels = NULL;
    size_t pathLength;
    uint32_t dimension = 0;
    path = definition->baseColorTexture.text;
    pathLength = definition->baseColorTexture.length;
    if (!ModernAssetReadFile(NULL, path, pathLength, &pixels, &image->size)) {
        memset(image, 0, sizeof(*image));
        return 0;
    }
    for (uint32_t d = 256u; d <= MODERN_ASSET_MAX_IMAGE_DIMENSION; d *= 2u) {
        if (image->size == (size_t)d * (size_t)d * 4u) {
            dimension = d;
            break;
        }
    }
    if (dimension == 0u) {
        ModernAssetFreeFile(NULL, pixels);
        memset(image, 0, sizeof(*image));
        return 0;
    }
    image->pixels = (void *)pixels;
    image->width = dimension;
    image->height = dimension;
    if (!ModernAssetsApplyCachedCarPaint(instance, material, definition, image)) {
        ModernAssetFreeFile(NULL, image->pixels);
        memset(image, 0, sizeof(*image));
        return 0;
    }
    return 1;
}

typedef struct MaterialProviderRequest {
    const RenderMeshInstance *instance;
    uint32_t material;
    uint8_t variant;
    RageRenderMaterial *definition;
    ModernAssetImage *image;
    RageRenderMaterialStorage *storage;
} MaterialProviderRequest;
static RageResourceStatus ResolveImportedMaterial(void *context) {
    MaterialProviderRequest *request=context;
    if(s_source != MODERN_ASSET_SOURCE_DISC)return RAGE_RESOURCE_MISSING;
    return NativeAssetImporterLoadMaterial(request->instance,request->material,
        request->variant,request->definition,request->image)
        ? RAGE_RESOURCE_READY : RAGE_RESOURCE_ERROR;
}
static RageResourceStatus ResolveCachedMaterial(void *context) {
    MaterialProviderRequest *request=context;
    if (s_source == MODERN_ASSET_SOURCE_DISC)return RAGE_RESOURCE_MISSING;
    /* Defer cached pixel I/O until after the mod image has had first choice. */
    return ModernAssetsFindMaterial(request->instance,request->material,
        request->variant,request->definition,request->storage)?RAGE_RESOURCE_READY:RAGE_RESOURCE_ERROR;
}
static RageResourceStatus ResolveModMaterialImage(void *context) {
    MaterialProviderRequest *request=context;
    ModernAssetImage replacement={0};
    int paintable=0;
    int loaded=ModernAssetsLoadModImage(request->instance,request->material,request->variant,&replacement,&paintable);
    if(loaded<=0)
        return loaded<0?RAGE_RESOURCE_ERROR:RAGE_RESOURCE_MISSING;
    if (RuntimeConfigEnabled("diagnostics.performance_trace") && request->image->pixels) {
        int sourceZero=0,sourcePartial=0,hdZero=0,hdPartial=0;
        const uint8_t *source=request->image->pixels,*hd=replacement.pixels;
        for(size_t i=3;i<request->image->size;i+=4){sourceZero|=source[i]==0;sourcePartial|=source[i]!=0&&source[i]!=255;}
        for(size_t i=3;i<replacement.size;i+=4){hdZero|=hd[i]==0;hdPartial|=hd[i]!=0&&hd[i]!=255;}
        fprintf(stderr,"hd-alpha asset=%u set=%u material=%u variant=%u source_zero=%d source_partial=%d hd_zero=%d hd_partial=%d mode=%d\n",
            request->instance->assetKey,(unsigned)request->instance->assetSet,request->material,
            (unsigned)request->variant,sourceZero,sourcePartial,hdZero,hdPartial,(int)request->definition->alphaMode);
    }
    if(paintable && !(s_source==MODERN_ASSET_SOURCE_DISC
        ? NativeAssetImporterApplyCarPaint(request->instance,request->material,request->variant,&replacement)
        : ModernAssetsApplyCachedCarPaint(request->instance,request->material,request->definition,&replacement))){
        ModernAssetsFreeMaterialImage(&replacement);return RAGE_RESOURCE_ERROR;
    }
    /* Ordinary PNG overrides remain finished artwork. Only an explicitly
     * paintable override opts into the retail mask; existing artwork must
     * not have its authored details recolored implicitly. */
    ModernAssetsFreeMaterialImage(request->image);
    *request->image=replacement;
    return RAGE_RESOURCE_READY;
}
static RageResourceStatus ResolveBaseMaterialImage(void *context) {
    MaterialProviderRequest *request=context;
    if (s_source == MODERN_ASSET_SOURCE_DISC)return RAGE_RESOURCE_READY; /* Importer already supplied pixels. */
    return ModernAssetsLoadCachedImage(request->instance,request->material,
        request->definition,request->image)?RAGE_RESOURCE_READY:RAGE_RESOURCE_ERROR;
}
static int ModernAssetsLoadBaseMaterial(const RenderMeshInstance *instance,
                             uint32_t material,uint8_t variant,
                             RageRenderMaterial *definition,ModernAssetImage *image,RageRenderMaterialStorage *storage) {
    if(!instance||!definition||!image||!storage)return 0;
    memset(image,0,sizeof(*image));
    MaterialProviderRequest request={instance,material,variant,definition,image,storage};
    const RageResourceProvider definitions[]={{ResolveImportedMaterial,&request},{ResolveCachedMaterial,&request}};
    if(ResourceProviderResolve(definitions,2,NULL)!=RAGE_RESOURCE_READY)return 0;
    const RageResourceProvider images[]={{ResolveModMaterialImage,&request},{ResolveBaseMaterialImage,&request}};
    return ResourceProviderResolve(images,2,NULL)==RAGE_RESOURCE_READY;
}

static uint16_t ModernPlayerMarkingClut(const RenderMeshInstance *instance,
                                      uint32_t slot) {
    size_t i, j;
    if (instance->assetSet != RAGE_RENDER_ASSET_MODEL_BANK) return 0;
    for (i = 0; i != RAGE_AUTHORED_CAR_COUNT; ++i) {
        const AuthoredCarReplacement *car = &s_authoredCars[i];
        if (!AuthoredCarMatches(car, instance)) continue;
        for (j = 0; j < car->materialCount; ++j) {
            const AuthoredCarMaterial *m = &car->materials[j];
            int resolved;
            if (m->page != 10 || (m->clut != 0x3bef && m->clut != 0x7801))
                continue;
            resolved = (s_source == MODERN_ASSET_SOURCE_DISC) ? NativeAssetImporterMaterialSlot(
                instance, m->page, m->clut) : m->cacheSlot;
            if (resolved >= 0 && (uint32_t)resolved == slot) return m->clut;
        }
    }
    return 0;
}

/* The Esperanza hood unwrap expands the 96 x 12 texel paint strip into a
 * separate texture. Composite the team's editable 64 x 64 canvas after
 * resolving the player's paint and HD atlas, before generating mipmaps. */
static int BuildTeamHood(ModernAssetImage *paint) {
    ModernAssetImage markings = {.width=256,.height=256,.size=256*256*4};
    markings.pixels=SDL_calloc(1,markings.size);
    if (!markings.pixels) return 0;
    if (!NativeAssetImporterApplyPlayerMarkings(0x7801,&markings)) {
        SDL_free(markings.pixels);
        return 0;
    }
    unsigned width=SDL_max(256u,paint->width*96u/256u);
    unsigned height=SDL_max(192u,paint->height*12u/256u);
    size_t size=(size_t)width*height*4;
    uint8_t *pixels=SDL_malloc(size);
    if (!pixels) { SDL_free(markings.pixels); return 0; }
    for (unsigned y=0;y<height;y++) {
        float v=150.f+12.f*(y+.5f)/height;
        unsigned py=(unsigned)(v*paint->height/256.f);
        float logoV=(v-152.95f)*64.f/6.15f-.5f;
        int logoY=(int)SDL_floorf(logoV);
        for (unsigned x=0;x<width;x++) {
            float u=96.f*(x+.5f)/width;
            unsigned px=(unsigned)(u*paint->width/256.f);
            const uint8_t *color=(const uint8_t *)paint->pixels+4*((size_t)py*paint->width+px);
            uint8_t *dst=pixels+4*((size_t)y*width+x);
            memcpy(dst,color,4);
            float logoU=(76.3f-u)*64.f/57.6f-.5f;
            int logoX=(int)SDL_floorf(logoU);
            if (logoX < -1 || logoX >= 64 || logoY < -1 || logoY >= 64) continue;
            float inkWeight=0, rgb[3]={0};
            for (int j=0;j<2;j++) for (int i=0;i<2;i++) {
                if ((unsigned)(logoX+i)>=64 || (unsigned)(logoY+j)>=64) continue;
                const uint8_t *ink=(const uint8_t *)markings.pixels+
                    4*((48+logoY+j)*256+64+logoX+i);
                float weight=(i ? logoU-logoX : 1.f-(logoU-logoX))*
                    (j ? logoV-logoY : 1.f-(logoV-logoY))*(ink[3]/255.f);
                inkWeight+=weight;
                for (int c=0;c<3;c++) rgb[c]+=ink[c]*weight;
            }
            for (int c=0;c<3;c++) dst[c]=(uint8_t)SDL_roundf(rgb[c]+color[c]*(1.f-inkWeight));
        }
    }
    SDL_free(markings.pixels);
    ModernAssetsFreeMaterialImage(paint);
    *paint=(ModernAssetImage){.pixels=pixels,.width=width,.height=height,.size=size};
    return 1;
}

static int ModernAssetsBuildMaterial(const RenderMeshInstance *instance,
                             uint32_t material, uint8_t variant,
                             RageRenderMaterial *definition,
                             ModernAssetImage *image,RageRenderMaterialStorage *storage) {
    if(instance && SessionProviderActive() && (instance->assetKey & 0x80000000u)) {
        (void)storage;memset(image,0,sizeof(*image));
        if(!SessionProviderMaterial(instance,material,variant,definition,&image->pixels,&image->width,&image->height))return 0;
        image->size=(size_t)image->width*image->height*4u;return 1;
    }
    if (instance && WorldInstance(instance)) {
        char key[96];
        const char *path=WorldTexturePath(instance,material,variant,key);
        RenderMaterialDefault(definition);
        definition->alphaMode=RAGE_RENDER_MATERIAL_ALPHA_MASK;
        memset(storage,0,sizeof(*storage));
        unsigned bank=instance->assetKey & ~RAGE_WORLD_MODEL_KEY;
        return ModernAssetsLoadRootPngFile(WorldRoot(bank),key,path,image);
    }
    uint32_t runtimeMaterial = material;

    unsigned surface = 0;
    if (instance && (instance->assetSet == RAGE_RENDER_ASSET_MODEL_BANK ||
                     instance->assetSet == RAGE_RENDER_ASSET_TRACK_MODEL_BANK_1)) {
        surface = material / RAGE_CAR_SURFACE_RUNTIME_STRIDE;
        if (surface >= RAGE_CAR_SURFACE_COUNT) return 0;
        material %= RAGE_CAR_SURFACE_RUNTIME_STRIDE;
    }
    int solid = surface == RAGE_CAR_SURFACE_CLEAR_GLASS || surface == RAGE_CAR_SURFACE_INTERIOR ||
        surface == RAGE_CAR_SURFACE_SOLID_RUBBER || surface == RAGE_CAR_SURFACE_SOLID_METAL;
    if (solid) {
        /* These authored surfaces have no atlas dependency. In particular,
         * glass must not decode and recolour a body atlas just to discard it. */
        RenderMaterialDefault(definition);
        memset(storage, 0, sizeof(*storage));
        *image = (ModernAssetImage){.pixels=SDL_malloc(4),.size=4,.width=1,.height=1};
        if (!image->pixels) return 0;
        memset(image->pixels,255,4);
    } else if (!ModernAssetsLoadBaseMaterial(instance, material, variant, definition, image,storage))
        return 0;
    if(!ModernAssetImageValidRGBA(image)) {
        ModernAssetsFreeMaterialImage(image);return 0;
    }
    if (surface == RAGE_CAR_SURFACE_GLASS || surface == RAGE_CAR_SURFACE_DECAL) {
        uint16_t clut = ModernPlayerMarkingClut(instance, material);
        if (clut && !NativeAssetImporterApplyPlayerMarkings(clut, image)) {
            ModernAssetsFreeMaterialImage(image);
            return 0;
        }
    }
    /* HD atlas properties describe the old model. The new glass, cabin,
     * paint and wheel surfaces have their own independent material slots. */
    const char *properties = ModernAssetsFindModMaterialProperties(
        instance, runtimeMaterial, variant);
    const char *baseProperties = runtimeMaterial != material
        ? ModernAssetsFindModMaterialProperties(instance, material, variant) : NULL;
    if (!AuthoredCarSurfaceResolveOverrides(surface, baseProperties, properties, definition)) {
        ModernAssetsFreeMaterialImage(image);
        return 0;
    }
    /* The prototype has a single, tinted canopy rather than open side glass.
     * Exact mod material properties still take precedence over this default. */
    if (surface == RAGE_CAR_SURFACE_CLEAR_GLASS && instance &&
        instance->assetSet == RAGE_RENDER_ASSET_MODEL_BANK && instance->assetKey == 68 && !properties) {
        definition->baseColorFactor[0] = .24f;
        definition->baseColorFactor[1] = .34f;
        definition->baseColorFactor[2] = .42f;
        definition->baseColorFactor[3] = .90f;
    }
    /* The prototype's blue bodywork is satin, including the replacement wing.
     * Keep the window and lens responses independent from the paint. */
    if (instance && instance->assetSet == RAGE_RENDER_ASSET_MODEL_BANK &&
        instance->assetKey == 68 && !properties &&
        (surface == RAGE_CAR_SURFACE_PAINT || surface == RAGE_CAR_SURFACE_COATED_PAINT)) {
        definition->roughness = .62f;
        definition->metallic = 0;
    }
    if (surface == RAGE_CAR_SURFACE_TEAM_HOOD && !BuildTeamHood(image)) {
        ModernAssetsFreeMaterialImage(image);
        return 0;
    }
    AuthoredCarSurfaceTexture(surface, image->pixels, image->size);
    return 1;
}

typedef struct MaterialBuildRequest {
    const RenderMeshInstance *instance;
    uint32_t material;
    uint8_t variant;
} MaterialBuildRequest;
static int BuildMaterialTransaction(void *context,RageRenderMaterial *definition,
                                     ModernAssetImage *image,RageRenderMaterialStorage *storage) {
    MaterialBuildRequest *request=context;
    return ModernAssetsBuildMaterial(request->instance,request->material,request->variant,
                                     definition,image,storage);
}
static void ModernAssetsSyncTrackRevision(void) {
    static uint64_t sessionRevision,contentRevision;
    uint64_t now=SessionProviderRevision();
    uint64_t content=SessionProviderContentRevision();
    if(now!=sessionRevision||content!=contentRevision){
        ModernPreparedMaterialsClear(&s_preparedMaterials);
        RenderTunnelLightsClear(&s_tunnelLights);
        sessionRevision=now;contentRevision=content;
    }
    uint64_t revision = TrackAssetIdentityRevision();
    if (revision != s_preparedTrackRevision) {
        ModernPreparedMaterialsClear(&s_preparedMaterials);
        RenderTunnelLightsClear(&s_tunnelLights);
        s_preparedTrackRevision = revision;
    }
}
int ModernAssetsLoadMaterial(const RenderMeshInstance *instance,
                             uint32_t material,uint8_t variant,
                             RageRenderMaterial *definition,
                             ModernAssetImage *image,RageRenderMaterialStorage *storage) {
    if(!instance)return 0;
    ModernAssetsSyncTrackRevision();
    if (ModernPreparedMaterialsCopy(&s_preparedMaterials, instance, material,
                                    variant, definition, image, storage))
        return 1;
    MaterialBuildRequest request={instance,material,variant};
    /* Publish only after all providers, surface effects and path copies pass.
     * A failed build never exposes borrowed sidecar pointers or partial images. */
    if (!ModernMaterialTransaction(BuildMaterialTransaction, &request,
            ModernAssetsFreeMaterialImage, definition, image, storage)) return 0;
    return ModernPreparedMaterialsStore(&s_preparedMaterials, instance,
                                        material, variant, definition, image,
                                        storage);
}

void ModernAssetsFreeMaterialImage(ModernAssetImage *image) {
    if (image != NULL && image->pixels != NULL)
        ModernAssetFreeFile(NULL, image->pixels);
    if (image != NULL) memset(image, 0, sizeof(*image));
}

static void ModernAssetsPrepareInstance(const RenderMeshInstance *instance) {
    const RageRuntimeCachedMesh *cached = ModernAssetsFind(instance);
    uint32_t first, count;
    uint32_t previousRawMaterial = UINT32_MAX;
    int havePrevious = 0;
    if (cached == NULL || instance->pass != RAGE_RENDER_PASS_MAIN ||
        !RuntimeMeshRange(&cached->mesh, instance->mesh, &first, &count)) return;
    if (RenderTunnelLightSource(instance->assetKey, instance->assetSet) &&
        (s_tunnelLights.source != cached->mesh.bytes ||
         s_tunnelLights.assetKey != instance->assetKey)) {
        if (RenderTunnelLightsBuild(&s_tunnelLights, &cached->mesh, instance->assetKey))
            fprintf(stderr,"rage-port: tunnel ceiling sources=%u asset=%u active_limit=%u\n",
                s_tunnelLights.count,instance->assetKey,RAGE_TUNNEL_VISIBLE_LIGHTS);
        else {
            /* An incompatible mod must not trigger a whole-bank scan for
             * every terrain instance on every frame. Retry after retirement. */
            s_tunnelLights.source=cached->mesh.bytes;
            s_tunnelLights.assetKey=instance->assetKey;
            fprintf(stderr,"rage-port: tunnel light source build skipped asset=%u\n",instance->assetKey);
        }
    }
    /* Geometry must become resident even after the texture-preparation budget
     * fills. Otherwise a long course can starve cars submitted later in the
     * same frame, which leaves every vehicle invisible in the native renderer. */
    if (ModernPreparedMaterialsBudgetReached(&s_preparedMaterials)) return;
    for (uint32_t offset = 0; offset < count; ++offset) {
            RageRuntimeVertex vertex;
            uint32_t index, material;
            uint8_t variant = instance->materialVariant;
            RageRenderMaterial definition;
            RageRenderMaterialStorage storage;
            ModernAssetImage image = {0};
            if (!RuntimeMeshIndex(&cached->mesh, first + offset, &index) ||
                !RuntimeMeshVertex(&cached->mesh, index, &vertex)) continue;
            if (havePrevious && vertex.material == previousRawMaterial) continue;
            previousRawMaterial = vertex.material;
            havePrevious = 1;
            material = vertex.material;
            if (material == UINT32_MAX) continue;
            material &= ~RAGE_RUNTIME_MATERIAL_SCROLL_U;
            if ((material & RAGE_RUNTIME_MATERIAL_METADATA) != 0) {
                material &= RAGE_RUNTIME_MATERIAL_INDEX_MASK;
                if (material == RAGE_RUNTIME_MATERIAL_INDEX_MASK) continue;
            }
            if (instance->assetSet == RAGE_RENDER_ASSET_TERRAIN &&
                (vertex.material & RAGE_RUNTIME_MATERIAL_TERRAIN_ENV_CLUT) == 0)
                variant &= (uint8_t)~1u;
            if (ModernPreparedMaterialsContains(&s_preparedMaterials, instance,
                                                material, variant))
                continue;
            if (ModernPreparedMaterialsBudgetReached(&s_preparedMaterials)) return;
            if (ModernAssetsLoadMaterial(instance, material, variant,
                    &definition, &image, &storage))
                ModernAssetsFreeMaterialImage(&image);
    }
}

void ModernAssetsPrepareWorld(const RenderWorld *world) {
    uint32_t i, pass;
    if (s_source == MODERN_ASSET_SOURCE_NONE || world == NULL) return;
    ModernAssetsSyncTrackRevision();
    /* Vehicles have a small, bounded material set. Prepare them before the
     * dense course world consumes the shared cache, then prepare all remaining
     * geometry. */
    for (pass = 0; pass < 2; ++pass) {
        for (i = 0; i < world->instanceCount; ++i) {
            const RenderMeshInstance *instance = &world->instances[i];
            int vehicle = instance->assetSet == RAGE_RENDER_ASSET_MODEL_BANK ||
                instance->assetSet == RAGE_RENDER_ASSET_TRACK_MODEL_BANK_1;
            if ((pass == 0) != vehicle) continue;
            ModernAssetsPrepareInstance(instance);
        }
    }
}

unsigned ModernAssetsTunnelLights(const RenderWorld *world,
    SpotLight out[RAGE_TUNNEL_VISIBLE_LIGHTS]) {
    return RenderTunnelLightsSelect(&s_tunnelLights,world,out);
}

int ModernAssetsLoadUiImage(const char *key,ModernAssetImage *image) {
 const char *path=s_hdManifest?ModManifestFindTexture(s_hdManifest,key):NULL;
 if(path&&ModernAssetsLoadRootPngFile(s_hdRoot,key,path,image))return 1;
 path=s_modReady?ModManifestFindTexture(s_modManifest,key):NULL;
 return path&&ModernAssetsLoadRootPngFile(s_modRoot,key,path,image);
}

void ModernAssetsSetTextureOverridesEnabled(int enabled) {
    enabled = enabled != 0;
    if (s_textureOverridesEnabled == enabled) return;
    s_textureOverridesEnabled = enabled;
    if(enabled)for(size_t i=0;i<sizeof(s_trackMeshes)/sizeof(s_trackMeshes[0]);i++)
        if(s_trackMeshes[i].needsTextureOverrides&&!s_trackMeshes[i].mesh.ownedBytes)
            s_trackMeshes[i].checked=0;
    ModernPreparedMaterialsClear(&s_preparedMaterials);
    s_generation++;
}

int ModernAssetsSetHdPack(const char *root,const RageModManifest *manifest) {
 RageModManifest *copy=NULL;
 if(root&&manifest){if(strlen(root)>=sizeof(s_hdRoot))return 0;copy=malloc(sizeof(*copy));if(!copy)return 0;*copy=*manifest;}
 free(s_hdManifest);s_hdManifest=copy;SDL_strlcpy(s_hdRoot,copy?root:"",sizeof(s_hdRoot));
 ClearOverrideMeshes();ModernPreparedMaterialsClear(&s_preparedMaterials);s_generation++;return 1;
}

int ModernAssetsHasUiScene(int scene) {
 if(!s_textureOverridesEnabled||scene<0||scene>=40)return 0;
 char prefix[48];int n=snprintf(prefix,sizeof(prefix),"ui.scene.%d.",scene);
 const RageModManifest *layers[]={s_hdManifest,s_modReady?s_modManifest:NULL};
 for(size_t layer=0;layer<2;layer++)if(layers[layer]&&layers[layer]->error==RAGE_MOD_MANIFEST_OK&&layers[layer]->textureCount<=RAGE_MOD_MANIFEST_MAX_TEXTURES)
  for(size_t i=0;i<layers[layer]->textureCount;i++)
   if(!strncmp(layers[layer]->textures[i].key,prefix,(size_t)n))return 1;
 return 0;
}

static int UiRegionNumbers(const char *text,unsigned values[4]) {
    for(int i=0;i<4;i++) {
        unsigned value=0;int digits=0;
        while(*text>='0'&&*text<='9') {
            value=value*10u+(unsigned)(*text++-'0');
            if(value>256u||++digits>3)return 0;
        }
        if(!digits)return 0;
        values[i]=value;
        if(i<3){if(*text++!='.')return 0;}else if(*text)return 0;
    }
    return values[2]&&values[3]&&values[0]+values[2]<=256u&&values[1]+values[3]<=256u;
}
static int FindUiFamily(const char *family,unsigned u,unsigned v,unsigned w,unsigned h,ModernUiRegion *out) {
    const RageModManifest *layers[]={s_hdManifest,s_modReady?s_modManifest:NULL};
    if(!s_textureOverridesEnabled)return 0;
    size_t prefix=strlen(family);
    for(size_t layer=0;layer<2;layer++) {
        const RageModManifest *m=layers[layer];
        if(!m||m->error!=RAGE_MOD_MANIFEST_OK||m->textureCount>RAGE_MOD_MANIFEST_MAX_TEXTURES)continue;
        /* Region declarations take priority within a layer; later matching
         * declarations win. An HD full-page declaration precedes ordinary mods. */
        for(size_t i=m->textureCount;i>0;i--) {
            const char *key=m->textures[i-1].key;unsigned rect[4];
            if(strncmp(key,family,prefix)||strncmp(key+prefix,".region.",8)||!UiRegionNumbers(key+prefix+8,rect))continue;
            if(u<rect[0]||v<rect[1]||u+w>rect[0]+rect[2]||v+h>rect[1]+rect[3])continue;
            ModernUiRegion result={.x=rect[0],.y=rect[1],.width=rect[2],.height=rect[3]};
            SDL_strlcpy(result.key,key,sizeof(result.key));*out=result;return 1;
        }
        if(ModManifestFindTexture(m,family)) {
            ModernUiRegion result={.width=256,.height=256};
            SDL_strlcpy(result.key,family,sizeof(result.key));*out=result;return 1;
        }
    }
    return 0;
}
static int ResolveCarUiRegionUncached(int car,int scene,unsigned page,unsigned clut,int hud,
    unsigned u,unsigned v,unsigned width,unsigned height,ModernUiRegion *out) {
    if(!out||scene<0||scene>=40||page>511||clut>65535||!width||!height||
       u>255||v>255||width>256-u||height>256-v)return 0;
    char family[96];
    snprintf(family,sizeof(family),"ui.scene.%d.page.%u.clut.%u",scene,page,clut);
    if(FindUiFamily(family,u,v,width,height,out))return 1;
    if(hud&&(scene==12||scene==17)&&page<32) {
        if(car>=0&&car<13) {
            snprintf(family,sizeof(family),"ui.hud.car.%d.page.%u.clut.%u",car,page,clut);
            if(FindUiFamily(family,u,v,width,height,out))return 1;
        }
        snprintf(family,sizeof(family),"ui.hud.page.%u.clut.%u",page,clut);
        return FindUiFamily(family,u,v,width,height,out);
    }
    return 0;
}

int ModernAssetsResolveCarUiRegion(int car,int scene,unsigned page,unsigned clut,int hud,
    unsigned u,unsigned v,unsigned width,unsigned height,ModernUiRegion *out) {
    enum { UI_REGION_CACHE_SIZE=512 };
    static struct {
        uint64_t generation;
        unsigned key[9];
        int valid,found;
        ModernUiRegion region;
    } cache[UI_REGION_CACHE_SIZE];
    if(!out)return 0;
    unsigned key[9]={(unsigned)car,(unsigned)scene,page,clut,(unsigned)hud,u,v,width,height};
    uint32_t hash=2166136261u;
    for(unsigned i=0;i<9;i++)hash=(hash^key[i])*16777619u;
    unsigned slot=hash&(UI_REGION_CACHE_SIZE-1);
    if(cache[slot].valid&&cache[slot].generation==s_generation&&
       !memcmp(cache[slot].key,key,sizeof(key))){
        if(cache[slot].found)*out=cache[slot].region;
        return cache[slot].found;
    }
    ModernUiRegion region;
    int found=ResolveCarUiRegionUncached(car,scene,page,clut,hud,u,v,width,height,&region);
    cache[slot].generation=s_generation;
    memcpy(cache[slot].key,key,sizeof(key));
    cache[slot].valid=1;cache[slot].found=found;
    if(found){cache[slot].region=region;*out=region;}
    return found;
}

int ModernAssetsResolveUiRegion(int scene,unsigned page,unsigned clut,int hud,
    unsigned u,unsigned v,unsigned width,unsigned height,ModernUiRegion *out) {
    return ModernAssetsResolveCarUiRegion(-1,scene,page,clut,hud,u,v,width,height,out);
}

int ModernAssetsLoadSkyAtlas(uint32_t assetKey, ModernAssetImage *image) {
    char key[80],base[64];
    if(!image||!AssetSkyId(base,sizeof(base),assetKey))return 0;
    memset(image,0,sizeof(*image));
    snprintf(key,sizeof(key),"%s.atlas",base);
    const RageModManifest *layers[]={s_hdManifest,s_modReady?s_modManifest:NULL};
    const char *roots[]={s_hdRoot,s_modRoot};
    for(int i=0;i<2;i++)if(layers[i]){
        const char *path=ModManifestFindTexture(layers[i],key);
        if(path&&ModernAssetsLoadRootPngFile(roots[i],key,path,image)){
            if(image->width==image->height&&image->width>=256&&image->width%256==0)return 1;
            ModernAssetsFreeMaterialImage(image);return 0;
        }
    }
    return 0;
}
