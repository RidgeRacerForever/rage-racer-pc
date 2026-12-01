#include "render/tunnel_lights.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"failed %s:%d: %s\n",__FILE__,__LINE__,#x); abort(); } } while (0)
static void U32(unsigned char *p,uint32_t v) { for(unsigned i=0;i<4;i++) p[i]=(unsigned char)(v>>(8*i)); }

int main(int argc,char **argv) {
    RageTunnelLightCache cache = {0};
    if (argc == 3) {
        FILE *f=fopen(argv[1],"rb"); CHECK(f);
        CHECK(!fseek(f,0,SEEK_END)); long size=ftell(f); CHECK(size>0);
        CHECK(!fseek(f,0,SEEK_SET)); void *bytes=malloc((size_t)size); CHECK(bytes);
        CHECK(fread(bytes,1,(size_t)size,f)==(size_t)size); fclose(f);
        RageRuntimeMesh mesh; CHECK(RuntimeMeshOpen(&mesh,bytes,(size_t)size));
        CHECK(RenderTunnelLightsBuild(&cache,&mesh,(uint32_t)strtoul(argv[2],NULL,10)));
        printf("{\"sources\":%u,\"parts\":%u,\"activeLimit\":%u}\n",cache.count,cache.partCount,RAGE_TUNNEL_VISIBLE_LIGHTS);
        CHECK(cache.count>0); RenderTunnelLightsClear(&cache); free(bytes); return 0;
    }
    for (unsigned bank = 88; bank <= 128; bank += 8) {
        uint32_t world = RAGE_WORLD_MODEL_KEY | bank;
        CHECK(RenderTunnelMaterial(world, RAGE_RENDER_ASSET_COURSE, 20) == 88);
        CHECK(RenderTunnelMaterial(world, RAGE_RENDER_ASSET_COURSE, bank < 104 ? 43 : 44) == 120);
        CHECK(!RenderTunnelLightSource(world, RAGE_RENDER_ASSET_TERRAIN));
        CHECK(RenderTunnelMaterial(world+2, RAGE_RENDER_ASSET_COURSE,26)==88);
        CHECK(RenderTunnelMaterial(world+2, RAGE_RENDER_ASSET_COURSE,bank==88?61:62)==120);
        CHECK(RenderTunnelMaterial(world+4, RAGE_RENDER_ASSET_COURSE,8)==88);
        CHECK(RenderTunnelMaterial(world+4, RAGE_RENDER_ASSET_COURSE,66)==120);
        CHECK(!RenderTunnelLightSource(world+6, RAGE_RENDER_ASSET_COURSE));
    }
    CHECK(RenderTunnelMaterial(128,RAGE_RENDER_ASSET_TERRAIN,118)==120);
    CHECK(RenderTunnelMaterial(88,RAGE_RENDER_ASSET_COURSE,120)==-1);
    CHECK(RenderTunnelMaterial(90,RAGE_RENDER_ASSET_TERRAIN,120)==-1);
    CHECK(RenderTunnelMaterial(RAGE_SESSION_INSTANCE|88,RAGE_RENDER_ASSET_TERRAIN,120)==120);
    CHECK(RenderTunnelMaterial(88,RAGE_RENDER_ASSET_TERRAIN,UINT32_MAX)==-1);
    /* The cooked Mythical Coast banks contain 1088 parts. Exercise a light
     * in a late part as well as the empty parts leading up to it. */
    const uint32_t parts = 1088, ceiling = parts - 2;
    RageRuntimeMeshLayout layout; CHECK(RuntimeMeshLayout(parts,8,27,&layout));
    unsigned char *bytes=calloc(1,layout.totalSize); CHECK(bytes);
    CHECK(RuntimeMeshEncodeHeader(bytes,layout.totalSize,parts,8,27));
    U32(bytes+layout.offsetsOffset+4*(parts-1),24); U32(bytes+layout.offsetsOffset+4*parts,27);
    const float positions[8][3]={{0,800,0},{1000,800,0},{1000,800,1000},{0,800,1000},{500,800,500},
                               {0,0,0},{0,800,0},{0,0,1000}};
    const float uv[8][2]={{0,0},{1,0},{1,1},{0,1},{.5f,.5f},{0,0},{1,0},{0,1}};
    for(unsigned i=0;i<8;i++) {
        RageRuntimeVertex v={0}; memcpy(v.position,positions[i],sizeof(v.position));
        memcpy(v.uv,uv[i],sizeof(v.uv)); v.normal[1]=-1; v.material=120;
        CHECK(RuntimeVertexEncode(bytes+layout.verticesOffset+i*40,40,&v));
    }
    /* Four split ceiling triangles, repeated as identical overlapping faces,
     * plus one vertical wall using the same material. Neither adds sources. */
    const unsigned indices[27]={0,1,4,1,2,4,2,3,4,3,0,4,0,1,4,1,2,4,2,3,4,3,0,4,5,6,7};
    for(unsigned i=0;i<27;i++) U32(bytes+layout.indicesOffset+i*4,indices[i]);
    RageRuntimeMesh mesh; CHECK(RuntimeMeshOpen(&mesh,bytes,layout.totalSize));
    CHECK(RenderTunnelLightsBuild(&cache,&mesh,88)); CHECK(cache.count==16);
    CHECK(cache.partCount==parts && cache.offsets[ceiling]==0 &&
          cache.offsets[ceiling+1]==16 && cache.offsets[parts]==16);
    RenderMeshInstance instances[3]={0};
    for(unsigned i=0;i<3;i++) {
        instances[i].assetSet=RAGE_RENDER_ASSET_TERRAIN; instances[i].assetKey=88;
        instances[i].mesh=ceiling;
        instances[i].transform.scale=(Vec3){.25f,.25f,.25f};
        instances[i].transform.position=(Vec3){100,0,200};
    }
    instances[1].pass=RAGE_RENDER_PASS_MIRROR;
    RenderWorld world={0}; world.hasCamera=1; world.instances=instances; world.instanceCount=3;
    world.camera.transform.position=(Vec3){225,20,325};
    SpotLight lights[RAGE_TUNNEL_VISIBLE_LIGHTS];
    CHECK(RenderTunnelLightsSelect(&cache,&world,lights)==8);
    for(unsigned i=0;i<8;i++) {
        CHECK(lights[i].position.y==198 && lights[i].direction.y==-1);
        CHECK(lights[i].position.x>100 && lights[i].position.x<350);
        CHECK(lights[i].position.z>200 && lights[i].position.z<450);
        CHECK(lights[i].color.x>0 && lights[i].range==700);
        CHECK(lights[i].color.x>lights[i].color.y && lights[i].color.z<lights[i].color.y*.15f);
        for(unsigned j=0;j<i;j++) CHECK(fabsf(lights[i].position.x-lights[j].position.x)>.01f ||
                                      fabsf(lights[i].position.z-lights[j].position.z)>.01f);
    }
    world.camera.transform.position.x=10000;
    CHECK(RenderTunnelLightsSelect(&cache,&world,lights)==0);
    /* Seven nearby lamps stay lit. The two at +/-200 exchange the last
     * budgeted slot as the camera crosses x=0. */
    cache.count=9;
    cache.offsets[ceiling+1]=cache.offsets[parts]=9;
    for(unsigned i=0;i<7;++i) cache.positions[i]=(Vec3){0,2,5.0f*i};
    cache.positions[7]=(Vec3){-200,2,0};
    cache.positions[8]=(Vec3){200,2,0};
    world.instanceCount=1;
    instances[0].transform.position=(Vec3){0,0,0};
    instances[0].transform.scale=(Vec3){1,1,1};
    for(int side=-1;side<=1;side++) {
        world.camera.transform.position=(Vec3){(float)side,0,0};
        CHECK(RenderTunnelLightsSelect(&cache,&world,lights)==8);
        CHECK(lights[0].color.x==3 && lights[7].color.x<.01f);
        if(side) CHECK(side*lights[7].position.x>0 && lights[7].color.x>0);
        else CHECK(lights[7].color.x==0);
    }
    CHECK(!RenderTunnelLightsBuild(&cache,NULL,88) && !cache.source && !cache.count);
    CHECK(RenderTunnelLightsSelect(&cache,&world,lights)==0);
    free(bytes); puts("tunnel_lights: split UVs, duplicate faces/views, wall rejection, transforms, budget and distance passed");
    return 0;
}
