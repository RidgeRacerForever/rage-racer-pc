#ifndef RAGE_SESSION_PROVIDER_H
#define RAGE_SESSION_PROVIDER_H
#include "render_world.h"
#include "rmesh_cache.h"
#include "render_material.h"
#include "retail_tachometer.h"
#include "session_hud.h"
/* An explicit race owner supplies immutable meshes and decoded material
 * pixels. No legacy global/importer fallback is allowed for its instances. */
typedef struct RageSessionProvider {
    void *context;
    const RenderWorld *(*world)(void *,float aspect);
    const RageRuntimeCachedMesh *(*mesh)(void *,const RenderMeshInstance *);
    int (*material)(void *,const RenderMeshInstance *,uint32_t,uint8_t,RageRenderMaterial *,void **,uint32_t *,uint32_t *);
    int (*sky)(void *,void **,uint32_t *,uint32_t *);
    uint64_t (*revision)(void *);
    int (*tachometer)(void *,RageRetailTachometer *);
    uint64_t (*contentRevision)(void *);
    uint64_t (*materialRevision)(void *,const RenderMeshInstance *,uint32_t,uint8_t);
    int (*hud)(void *,RageSessionHud *);
} RageSessionProvider;
void SessionProviderSet(const RageSessionProvider *provider);
/* Presentation resources borrowed from the offline game must be returned
 * synchronously, before a provider is replaced or removed. */
void SessionProviderSetChangeHook(void (*hook)(void));
int SessionProviderActive(void);
const RenderWorld *SessionProviderWorld(float aspect);
const RageRuntimeCachedMesh *SessionProviderMesh(const RenderMeshInstance *instance);
int SessionProviderMaterial(const RenderMeshInstance *,uint32_t,uint8_t,RageRenderMaterial *,void **,uint32_t *,uint32_t *);
int SessionProviderSky(void **,uint32_t *,uint32_t *);
uint64_t SessionProviderRevision(void);
int SessionProviderTachometer(RageRetailTachometer *);
int SessionProviderHud(RageSessionHud *);
uint64_t SessionProviderContentRevision(void);
uint64_t SessionProviderMaterialRevision(const RenderMeshInstance *,uint32_t,uint8_t);
#endif
