/* Checks exported runtime geometry, not the Blender authoring implementation. */
#include "render/car_lamps.h"
#if RAGE_HAS_REALISTIC_CARS
typedef struct CarAuditPoint { int64_t q[3];uint32_t original; } CarAuditPoint;
typedef struct CarAuditFace { uint32_t p[3],kind; } CarAuditFace;
typedef struct CarAuditEdge { uint32_t a,b;int direction; } CarAuditEdge;
static int CarPointCompare(const void *a,const void*b){const CarAuditPoint*x=a,*y=b;for(int i=0;i<3;i++)if(x->q[i]!=y->q[i])return x->q[i]<y->q[i]?-1:1;return 0;}
static int CarFaceCompare(const void*a,const void*b){const CarAuditFace*x=a,*y=b;if(x->kind!=y->kind)return x->kind<y->kind?-1:1;for(int i=0;i<3;i++)if(x->p[i]!=y->p[i])return x->p[i]<y->p[i]?-1:1;return 0;}
static int CarEdgeCompare(const void*a,const void*b){const CarAuditEdge*x=a,*y=b;if(x->a!=y->a)return x->a<y->a?-1:1;return x->b==y->b?0:x->b<y->b?-1:1;}
static int AuditCarGeometry(const void *data,size_t size,int wheel) {
    RageRuntimeMesh m;CHECK(RuntimeMeshOpen(&m,data,size));
    uint32_t n=m.indexCount/3;
    CarAuditPoint *points=calloc(m.vertexCount,sizeof(*points));
    uint32_t *ids=calloc(m.vertexCount,sizeof(*ids));
    CarAuditFace *faces=calloc(n,sizeof(*faces));CarAuditEdge *edges=calloc(n*3,sizeof(*edges));
    CHECK(points&&ids&&faces&&edges);
    for(uint32_t i=0;i<m.vertexCount;i++){RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&m,i,&v));points[i].original=i;for(int k=0;k<3;k++)points[i].q[k]=llround((double)v.position[k]*10000);}
    qsort(points,m.vertexCount,sizeof(*points),CarPointCompare);
    uint32_t id=0;
    for(uint32_t i=0;i<m.vertexCount;i++){if(i&&CarPointCompare(points+i,points+i-1))id++;ids[points[i].original]=id;}
    for(uint32_t i=0;i<n;i++) {
        RageRuntimeVertex v[3];uint32_t a[3];
        for(int k=0;k<3;k++){uint32_t index;CHECK(RuntimeMeshIndex(&m,i*3+k,&index));CHECK(RuntimeMeshVertex(&m,index,&v[k]));a[k]=ids[index];faces[i].p[k]=a[k];}
        faces[i].kind=(v[0].material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;
        float x[3],y[3],cross[3];for(int k=0;k<3;k++){x[k]=v[1].position[k]-v[0].position[k];y[k]=v[2].position[k]-v[0].position[k];}
        cross[0]=x[1]*y[2]-x[2]*y[1];cross[1]=x[2]*y[0]-x[0]*y[2];cross[2]=x[0]*y[1]-x[1]*y[0];
        CHECK(cross[0]*cross[0]+cross[1]*cross[1]+cross[2]*cross[2]>1e-12f);
        /* Reprojecting old paint normals onto new fascia returns must not
         * turn their lighting inside out. Allow near-tangent smooth normals. */
        float normalDot=0;
        for(int k=0;k<3;k++)normalDot+=cross[k]*(v[0].normal[k]+v[1].normal[k]+v[2].normal[k]);
        CHECK(normalDot>=-.01f*sqrtf(cross[0]*cross[0]+cross[1]*cross[1]+cross[2]*cross[2]));
        for(int k=0;k<3;k++){uint32_t b=a[(k+1)%3];edges[i*3+k]=(CarAuditEdge){a[k]<b?a[k]:b,a[k]<b?b:a[k],a[k]<b?1:-1};}
        for(int j=0;j<3;j++)for(int k=j+1;k<3;k++)if(faces[i].p[j]>faces[i].p[k]){uint32_t t=faces[i].p[j];faces[i].p[j]=faces[i].p[k];faces[i].p[k]=t;}
    }
    qsort(faces,n,sizeof(*faces),CarFaceCompare);
    for(uint32_t i=1;i<n;i++)CHECK(CarFaceCompare(faces+i,faces+i-1));
    if(wheel){
        qsort(edges,n*3,sizeof(*edges),CarEdgeCompare);
        for(uint32_t i=0;i<n*3;){uint32_t j=i+1;int direction=edges[i].direction;while(j<n*3&&!CarEdgeCompare(edges+i,edges+j)){direction+=edges[j].direction;j++;}/* Tire beads remain open under the rim; shared edges must be coherent. */CHECK(j-i<=2&&(j-i==1||direction==0));i=j;}
    }
    free(points);free(ids);free(faces);free(edges);return 0;
}
static int AuditExteriorSymmetry(const RageRuntimeMesh *m) {
    CarAuditPoint *points=calloc(m->vertexCount,sizeof(*points));CHECK(points);uint32_t count=0;
    for(uint32_t i=0;i<m->vertexCount;i++){RageRuntimeVertex v;CHECK(RuntimeMeshVertex(m,i,&v));if((v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE==RAGE_CAR_SURFACE_INTERIOR)continue;for(int k=0;k<3;k++)points[count].q[k]=llround((double)v.position[k]*1000);count++;}
    qsort(points,count,sizeof(*points),CarPointCompare);
    for(uint32_t i=0;i<count;i++){CarAuditPoint mirror=points[i];mirror.q[0]=-mirror.q[0];CHECK(bsearch(&mirror,points,count,sizeof(*points),CarPointCompare));}
    free(points);return 0;
}
/* A mirrored door must keep a continuous number/livery island. Geometry
 * symmetry alone cannot detect UV tears introduced by face-wise projection. */
static int AuditLiveryUV(const RageRuntimeMesh *m,unsigned firstSource,unsigned lastSource,float minAbsX) {
    unsigned shared=0;
    for(uint32_t i=0;i<m->vertexCount;i++) {
        RageRuntimeVertex a;CHECK(RuntimeMeshVertex(m,i,&a));
        unsigned source=a.material%RAGE_CAR_SURFACE_SOURCE_STRIDE;
        if(fabsf(a.position[0])<minAbsX || source<firstSource || source>lastSource)continue;
        for(uint32_t j=i+1;j<m->vertexCount;j++) {
            RageRuntimeVertex b;CHECK(RuntimeMeshVertex(m,j,&b));
            if(a.material!=b.material)continue;
            if(fabsf(a.position[0]-b.position[0])>.0001f ||
               fabsf(a.position[1]-b.position[1])>.0001f ||
               fabsf(a.position[2]-b.position[2])>.0001f)continue;
            CHECK(fabsf(a.uv[0]-b.uv[0])<.005f && fabsf(a.uv[1]-b.uv[1])<.005f);
            shared++;
        }
    }
    CHECK(shared>0);
    return 0;
}
static int AuditEsperanzaDoorUV(const RageRuntimeMesh *m) {
    return AuditLiveryUV(m,14,17,100);
}
/* Ghepardo has a narrow central seat. Check the exported headrest rather
 * than trusting the authoring parameters; the old twin seats pierced the roof. */
static int AuditGhepardoSeat(const RageRuntimeMesh *m) {
    unsigned central=0;
    for(uint32_t i=0;i<m->vertexCount;i++) {
        RageRuntimeVertex v;CHECK(RuntimeMeshVertex(m,i,&v));
        unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;
        if(kind!=RAGE_CAR_SURFACE_INTERIOR)continue;
        float x=fabsf(v.position[0]),y=v.position[1],z=v.position[2];
        if(y>68 && y<75 && z>239 && z<249 && x<12)central++;
        CHECK(!(x>30 && x<55 && y>76 && y<87 && z>220 && z<230));
    }
    CHECK(central>=8);
    return 0;
}
static int ValidateReworkedFleetGeometry(void) {
    /* Rival slots differ from player slots: audit the exact exported parts. */
    {
        RageRuntimeMesh compact;
        CHECK(AuditCarGeometry(s_realistic_compacta_rival_early_body,sizeof(s_realistic_compacta_rival_early_body),0)==0);
        CHECK(AuditCarGeometry(s_realistic_compacta_rival_early_wheel22,sizeof(s_realistic_compacta_rival_early_wheel22),1)==0);
        CHECK(AuditCarGeometry(s_realistic_compacta_rival_early_wheel23,sizeof(s_realistic_compacta_rival_early_wheel23),1)==0);
        CHECK(RuntimeMeshOpen(&compact,s_realistic_compacta_rival_early_body,sizeof(s_realistic_compacta_rival_early_body)));
        CHECK(AuditExteriorSymmetry(&compact)==0);
        CHECK(compact.indexCount/3<12000);
        unsigned glazing=0,lenses=0;
        for(uint32_t i=0;i<compact.vertexCount;i++) {
            RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&compact,i,&v));
            unsigned material=v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK;
            unsigned kind=material/RAGE_CAR_SURFACE_SOURCE_STRIDE;
            unsigned source=material%RAGE_CAR_SURFACE_SOURCE_STRIDE;
            if(material!=RAGE_RUNTIME_MATERIAL_INDEX_MASK) CHECK(source==3||source==23||source==26||source==29);
            if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS)glazing++;
            if(kind==RAGE_CAR_SURFACE_LAMP_LENS)lenses++;
        }
        CHECK(glazing>20&&lenses>20);
    }
    /* Rival slots differ from player slots: audit the exact exported parts. */
    {
        RageRuntimeMesh compact;
        CHECK(AuditCarGeometry(s_realistic_compactb_rival_early_body,sizeof(s_realistic_compactb_rival_early_body),0)==0);
        CHECK(AuditCarGeometry(s_realistic_compactb_rival_early_wheel27,sizeof(s_realistic_compactb_rival_early_wheel27),1)==0);
        CHECK(AuditCarGeometry(s_realistic_compactb_rival_early_wheel28,sizeof(s_realistic_compactb_rival_early_wheel28),1)==0);
        CHECK(RuntimeMeshOpen(&compact,s_realistic_compactb_rival_early_body,sizeof(s_realistic_compactb_rival_early_body)));
        CHECK(AuditExteriorSymmetry(&compact)==0);
        CHECK(compact.indexCount/3<12000);
        unsigned glazing=0,lenses=0;
        for(uint32_t i=0;i<compact.vertexCount;i++) {
            RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&compact,i,&v));
            unsigned material=v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK;
            unsigned kind=material/RAGE_CAR_SURFACE_SOURCE_STRIDE;
            unsigned source=material%RAGE_CAR_SURFACE_SOURCE_STRIDE;
            if(material!=RAGE_RUNTIME_MATERIAL_INDEX_MASK) CHECK(source==4||source==24||source==27||source==30);
            if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS)glazing++;
            if(kind==RAGE_CAR_SURFACE_LAMP_LENS)lenses++;
        }
        CHECK(glazing>20&&lenses>20);
    }
    /* Remaining compact families: geometry checks use exported native bytes. */
    {
        RageRuntimeMesh compact;
        CHECK(AuditCarGeometry(s_realistic_compacta_rival_middle_body,sizeof(s_realistic_compacta_rival_middle_body),0)==0);
        CHECK(RuntimeMeshOpen(&compact,s_realistic_compacta_rival_middle_body,sizeof(s_realistic_compacta_rival_middle_body)));
        CHECK(AuditExteriorSymmetry(&compact)==0);
        CHECK(compact.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_compacta_rival_middle_wheel22,sizeof(s_realistic_compacta_rival_middle_wheel22),1)==0);
        CHECK(AuditCarGeometry(s_realistic_compacta_rival_middle_wheel23,sizeof(s_realistic_compacta_rival_middle_wheel23),1)==0);
        unsigned glazing=0,lenses=0;
        for(uint32_t i=0;i<compact.vertexCount;i++){RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&compact,i,&v));unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS)glazing++;if(kind==RAGE_CAR_SURFACE_LAMP_LENS)lenses++;}
        CHECK(glazing>20&&lenses>20);
    }
    {
        RageRuntimeMesh compact;
        CHECK(AuditCarGeometry(s_realistic_compacta_rival_late_body,sizeof(s_realistic_compacta_rival_late_body),0)==0);
        CHECK(RuntimeMeshOpen(&compact,s_realistic_compacta_rival_late_body,sizeof(s_realistic_compacta_rival_late_body)));
        CHECK(AuditExteriorSymmetry(&compact)==0);
        CHECK(compact.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_compacta_rival_late_wheel22,sizeof(s_realistic_compacta_rival_late_wheel22),1)==0);
        CHECK(AuditCarGeometry(s_realistic_compacta_rival_late_wheel23,sizeof(s_realistic_compacta_rival_late_wheel23),1)==0);
        unsigned glazing=0,lenses=0;
        for(uint32_t i=0;i<compact.vertexCount;i++){RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&compact,i,&v));unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS)glazing++;if(kind==RAGE_CAR_SURFACE_LAMP_LENS)lenses++;}
        CHECK(glazing>20&&lenses>20);
    }
    {
        RageRuntimeMesh compact;
        CHECK(AuditCarGeometry(s_realistic_compactb_rival_middle_body,sizeof(s_realistic_compactb_rival_middle_body),0)==0);
        CHECK(RuntimeMeshOpen(&compact,s_realistic_compactb_rival_middle_body,sizeof(s_realistic_compactb_rival_middle_body)));
        CHECK(AuditExteriorSymmetry(&compact)==0);
        CHECK(compact.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_compactb_rival_middle_wheel27,sizeof(s_realistic_compactb_rival_middle_wheel27),1)==0);
        CHECK(AuditCarGeometry(s_realistic_compactb_rival_middle_wheel28,sizeof(s_realistic_compactb_rival_middle_wheel28),1)==0);
        unsigned glazing=0,lenses=0;
        for(uint32_t i=0;i<compact.vertexCount;i++){RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&compact,i,&v));unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS)glazing++;if(kind==RAGE_CAR_SURFACE_LAMP_LENS)lenses++;}
        CHECK(glazing>20&&lenses>20);
    }
    {
        RageRuntimeMesh compact;
        CHECK(AuditCarGeometry(s_realistic_compactb_rival_late_body,sizeof(s_realistic_compactb_rival_late_body),0)==0);
        CHECK(RuntimeMeshOpen(&compact,s_realistic_compactb_rival_late_body,sizeof(s_realistic_compactb_rival_late_body)));
        CHECK(AuditExteriorSymmetry(&compact)==0);
        CHECK(compact.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_compactb_rival_late_wheel27,sizeof(s_realistic_compactb_rival_late_wheel27),1)==0);
        CHECK(AuditCarGeometry(s_realistic_compactb_rival_late_wheel28,sizeof(s_realistic_compactb_rival_late_wheel28),1)==0);
        unsigned glazing=0,lenses=0;
        for(uint32_t i=0;i<compact.vertexCount;i++){RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&compact,i,&v));unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS)glazing++;if(kind==RAGE_CAR_SURFACE_LAMP_LENS)lenses++;}
        CHECK(glazing>20&&lenses>20);
    }
    {
        RageRuntimeMesh compact;
        CHECK(AuditCarGeometry(s_realistic_compactc_rival_middle_body,sizeof(s_realistic_compactc_rival_middle_body),0)==0);
        CHECK(RuntimeMeshOpen(&compact,s_realistic_compactc_rival_middle_body,sizeof(s_realistic_compactc_rival_middle_body)));
        CHECK(AuditExteriorSymmetry(&compact)==0);
        CHECK(compact.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_compactc_rival_middle_wheel32,sizeof(s_realistic_compactc_rival_middle_wheel32),1)==0);
        CHECK(AuditCarGeometry(s_realistic_compactc_rival_middle_wheel33,sizeof(s_realistic_compactc_rival_middle_wheel33),1)==0);
        unsigned glazing=0,lenses=0;
        for(uint32_t i=0;i<compact.vertexCount;i++){RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&compact,i,&v));unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS)glazing++;if(kind==RAGE_CAR_SURFACE_LAMP_LENS)lenses++;}
        CHECK(glazing>20&&lenses>20);
    }
    {
        RageRuntimeMesh compact;
        CHECK(AuditCarGeometry(s_realistic_compactc_rival_late_body,sizeof(s_realistic_compactc_rival_late_body),0)==0);
        CHECK(RuntimeMeshOpen(&compact,s_realistic_compactc_rival_late_body,sizeof(s_realistic_compactc_rival_late_body)));
        CHECK(AuditExteriorSymmetry(&compact)==0);
        CHECK(compact.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_compactc_rival_late_wheel32,sizeof(s_realistic_compactc_rival_late_wheel32),1)==0);
        CHECK(AuditCarGeometry(s_realistic_compactc_rival_late_wheel33,sizeof(s_realistic_compactc_rival_late_wheel33),1)==0);
        unsigned glazing=0,lenses=0;
        for(uint32_t i=0;i<compact.vertexCount;i++){RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&compact,i,&v));unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS)glazing++;if(kind==RAGE_CAR_SURFACE_LAMP_LENS)lenses++;}
        CHECK(glazing>20&&lenses>20);
    }
    {
        RageRuntimeMesh compact;
        CHECK(AuditCarGeometry(s_realistic_compactc_rival_early_body,sizeof(s_realistic_compactc_rival_early_body),0)==0);
        CHECK(RuntimeMeshOpen(&compact,s_realistic_compactc_rival_early_body,sizeof(s_realistic_compactc_rival_early_body)));
        CHECK(AuditExteriorSymmetry(&compact)==0);
        CHECK(compact.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_compactc_rival_early_wheel32,sizeof(s_realistic_compactc_rival_early_wheel32),1)==0);
        CHECK(AuditCarGeometry(s_realistic_compactc_rival_early_wheel33,sizeof(s_realistic_compactc_rival_early_wheel33),1)==0);
        unsigned glazing=0,lenses=0;
        for(uint32_t i=0;i<compact.vertexCount;i++){RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&compact,i,&v));unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS)glazing++;if(kind==RAGE_CAR_SURFACE_LAMP_LENS)lenses++;}
        CHECK(glazing>20&&lenses>20);
    }
    /* Named rivals: audit their exported bytes, including class-specific slots. */
    {
        RageRuntimeMesh rival;
        CHECK(AuditCarGeometry(s_realistic_esperanza_rival_slot1_body,sizeof(s_realistic_esperanza_rival_slot1_body),0)==0);
        CHECK(RuntimeMeshOpen(&rival,s_realistic_esperanza_rival_slot1_body,sizeof(s_realistic_esperanza_rival_slot1_body)));
        CHECK(AuditEsperanzaDoorUV(&rival)==0);
        CHECK(AuditExteriorSymmetry(&rival)==0);
        CHECK(rival.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_esperanza_rival_slot1_wheel7,sizeof(s_realistic_esperanza_rival_slot1_wheel7),1)==0);
        CHECK(AuditCarGeometry(s_realistic_esperanza_rival_slot1_wheel8,sizeof(s_realistic_esperanza_rival_slot1_wheel8),1)==0);
        unsigned glazing=0,lenses=0;
        for(uint32_t i=0;i<rival.vertexCount;i++){RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&rival,i,&v));unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS)glazing++;if(kind==RAGE_CAR_SURFACE_LAMP_LENS)lenses++;}
        CHECK(glazing>20&&lenses>20);
    }
    {
        RageRuntimeMesh rival;
        CHECK(AuditCarGeometry(s_realistic_esperanza_rival_slot2_body,sizeof(s_realistic_esperanza_rival_slot2_body),0)==0);
        CHECK(RuntimeMeshOpen(&rival,s_realistic_esperanza_rival_slot2_body,sizeof(s_realistic_esperanza_rival_slot2_body)));
        CHECK(AuditEsperanzaDoorUV(&rival)==0);
        CHECK(AuditExteriorSymmetry(&rival)==0);
        CHECK(rival.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_esperanza_rival_slot2_wheel12,sizeof(s_realistic_esperanza_rival_slot2_wheel12),1)==0);
        CHECK(AuditCarGeometry(s_realistic_esperanza_rival_slot2_wheel13,sizeof(s_realistic_esperanza_rival_slot2_wheel13),1)==0);
        unsigned glazing=0,lenses=0;
        for(uint32_t i=0;i<rival.vertexCount;i++){RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&rival,i,&v));unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS)glazing++;if(kind==RAGE_CAR_SURFACE_LAMP_LENS)lenses++;}
        CHECK(glazing>20&&lenses>20);
    }
    {
        RageRuntimeMesh rival;
        CHECK(AuditCarGeometry(s_realistic_esperanza_rival_duplicate_body,sizeof(s_realistic_esperanza_rival_duplicate_body),0)==0);
        CHECK(RuntimeMeshOpen(&rival,s_realistic_esperanza_rival_duplicate_body,sizeof(s_realistic_esperanza_rival_duplicate_body)));
        CHECK(AuditEsperanzaDoorUV(&rival)==0);
        CHECK(AuditExteriorSymmetry(&rival)==0);
        CHECK(rival.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_esperanza_rival_duplicate_wheel17,sizeof(s_realistic_esperanza_rival_duplicate_wheel17),1)==0);
        CHECK(AuditCarGeometry(s_realistic_esperanza_rival_duplicate_wheel18,sizeof(s_realistic_esperanza_rival_duplicate_wheel18),1)==0);
        unsigned glazing=0,lenses=0;
        for(uint32_t i=0;i<rival.vertexCount;i++){RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&rival,i,&v));unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS)glazing++;if(kind==RAGE_CAR_SURFACE_LAMP_LENS)lenses++;}
        CHECK(glazing>20&&lenses>20);
    }
    {
        RageRuntimeMesh rival;
        CHECK(AuditCarGeometry(s_realistic_squaldon_rival_body,sizeof(s_realistic_squaldon_rival_body),0)==0);
        CHECK(RuntimeMeshOpen(&rival,s_realistic_squaldon_rival_body,sizeof(s_realistic_squaldon_rival_body)));
        CHECK(AuditExteriorSymmetry(&rival)==0);
        CHECK(rival.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_squaldon_rival_wheel17,sizeof(s_realistic_squaldon_rival_wheel17),1)==0);
        CHECK(AuditCarGeometry(s_realistic_squaldon_rival_wheel18,sizeof(s_realistic_squaldon_rival_wheel18),1)==0);
        unsigned glazing=0,lenses=0;
        for(uint32_t i=0;i<rival.vertexCount;i++){RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&rival,i,&v));unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS)glazing++;if(kind==RAGE_CAR_SURFACE_LAMP_LENS)lenses++;}
        CHECK(glazing>20&&lenses>20);
    }
    {
        RageRuntimeMesh rival;
        CHECK(AuditCarGeometry(s_realistic_bulshade_rival_body,sizeof(s_realistic_bulshade_rival_body),0)==0);
        CHECK(RuntimeMeshOpen(&rival,s_realistic_bulshade_rival_body,sizeof(s_realistic_bulshade_rival_body)));
        CHECK(AuditExteriorSymmetry(&rival)==0);
        CHECK(rival.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_bulshade_rival_wheel2,sizeof(s_realistic_bulshade_rival_wheel2),1)==0);
        CHECK(AuditCarGeometry(s_realistic_bulshade_rival_wheel3,sizeof(s_realistic_bulshade_rival_wheel3),1)==0);
        unsigned glazing=0,lenses=0;
        for(uint32_t i=0;i<rival.vertexCount;i++){RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&rival,i,&v));unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS)glazing++;if(kind==RAGE_CAR_SURFACE_LAMP_LENS)lenses++;}
        CHECK(glazing>20&&lenses>20);
    }
    {
        RageRuntimeMesh rival;
        CHECK(AuditCarGeometry(s_realistic_bulshade_rival_alternate_body,sizeof(s_realistic_bulshade_rival_alternate_body),0)==0);
        CHECK(RuntimeMeshOpen(&rival,s_realistic_bulshade_rival_alternate_body,sizeof(s_realistic_bulshade_rival_alternate_body)));
        CHECK(AuditExteriorSymmetry(&rival)==0);
        CHECK(rival.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_bulshade_rival_alternate_wheel7,sizeof(s_realistic_bulshade_rival_alternate_wheel7),1)==0);
        CHECK(AuditCarGeometry(s_realistic_bulshade_rival_alternate_wheel8,sizeof(s_realistic_bulshade_rival_alternate_wheel8),1)==0);
        unsigned glazing=0,lenses=0;
        for(uint32_t i=0;i<rival.vertexCount;i++){RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&rival,i,&v));unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS)glazing++;if(kind==RAGE_CAR_SURFACE_LAMP_LENS)lenses++;}
        CHECK(glazing>20&&lenses>20);
    }
    {
        RageRuntimeMesh rival;
        CHECK(AuditCarGeometry(s_realistic_vainqure_rival_body,sizeof(s_realistic_vainqure_rival_body),0)==0);
        CHECK(RuntimeMeshOpen(&rival,s_realistic_vainqure_rival_body,sizeof(s_realistic_vainqure_rival_body)));
        CHECK(AuditExteriorSymmetry(&rival)==0);
        CHECK(rival.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_vainqure_rival_wheel12,sizeof(s_realistic_vainqure_rival_wheel12),1)==0);
        CHECK(AuditCarGeometry(s_realistic_vainqure_rival_wheel13,sizeof(s_realistic_vainqure_rival_wheel13),1)==0);
        unsigned glazing=0,lenses=0;
        for(uint32_t i=0;i<rival.vertexCount;i++){RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&rival,i,&v));unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS)glazing++;if(kind==RAGE_CAR_SURFACE_LAMP_LENS)lenses++;}
        CHECK(glazing>20&&lenses>20);
    }
    {
        RageRuntimeMesh rival;
        CHECK(AuditCarGeometry(s_realistic_ghepardo_rival_body,sizeof(s_realistic_ghepardo_rival_body),0)==0);
        CHECK(RuntimeMeshOpen(&rival,s_realistic_ghepardo_rival_body,sizeof(s_realistic_ghepardo_rival_body)));
        CHECK(AuditGhepardoSeat(&rival)==0);
        /* The two side canopy panels used a gray disc palette sharing a
         * headlamp UV island. An HD atlas must never turn them into lamps. */
        unsigned sideGlass[2]={0,0};
        for(uint32_t i=0;i<rival.vertexCount;i++) {
            RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&rival,i,&v));
            unsigned material=v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK;
            unsigned kind=material/RAGE_CAR_SURFACE_SOURCE_STRIDE;
            CHECK(!((kind==RAGE_CAR_SURFACE_PAINT || kind==RAGE_CAR_SURFACE_COATED_PAINT) &&
                    material%RAGE_CAR_SURFACE_SOURCE_STRIDE==18));
            if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS && fabsf(v.position[0])>65 &&
               v.position[1]>40 && v.position[2]>162 && v.position[2]<252)
                sideGlass[v.position[0]>0]++;
        }
        CHECK(sideGlass[0]>8 && sideGlass[1]>8);
        CHECK(AuditExteriorSymmetry(&rival)==0);
        CHECK(rival.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_ghepardo_rival_wheel17,sizeof(s_realistic_ghepardo_rival_wheel17),1)==0);
        CHECK(AuditCarGeometry(s_realistic_ghepardo_rival_wheel18,sizeof(s_realistic_ghepardo_rival_wheel18),1)==0);
        unsigned glazing=0,lenses=0;
        for(uint32_t i=0;i<rival.vertexCount;i++){RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&rival,i,&v));unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS)glazing++;if(kind==RAGE_CAR_SURFACE_LAMP_LENS)lenses++;}
        CHECK(glazing>20&&lenses>20);
    }
    {
        RageRuntimeMesh rival;
        CHECK(AuditCarGeometry(s_realistic_istante_rival_body,sizeof(s_realistic_istante_rival_body),0)==0);
        CHECK(RuntimeMeshOpen(&rival,s_realistic_istante_rival_body,sizeof(s_realistic_istante_rival_body)));
        /* Recess sidewall normals must not leak onto the upper rear deck. */
        unsigned deckTriangles=0,recessTriangles=0;
        for(uint32_t i=0;i<rival.indexCount;i+=3) {
            RageRuntimeVertex v[3];int deck=1;
            for(int k=0;k<3;k++) {
                uint32_t index;CHECK(RuntimeMeshIndex(&rival,i+k,&index));
                CHECK(RuntimeMeshVertex(&rival,index,&v[k]));
                if((v[k].material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE!=RAGE_CAR_SURFACE_COATED_PAINT ||
                   fabsf(v[k].position[0])<80 || fabsf(v[k].position[0])>120 ||
                   v[k].position[1]<75 || v[k].position[2]<-60 || v[k].position[2]>100)deck=0;
            }
            if(!deck)continue;
            float a[3],b[3],n[3];for(int k=0;k<3;k++){a[k]=v[1].position[k]-v[0].position[k];b[k]=v[2].position[k]-v[0].position[k];}
            n[0]=a[1]*b[2]-a[2]*b[1];n[1]=a[2]*b[0]-a[0]*b[2];n[2]=a[0]*b[1]-a[1]*b[0];
            float length=sqrtf(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]);
            if(length>1e-6f && n[1]/length>.8f) {
                for(int k=0;k<3;k++)CHECK(v[k].normal[1]>.5f);
                deckTriangles++;
            } else if(length>1e-6f && fabsf(n[0])/length>.8f && n[0]*v[0].position[0]<0) {
                for(int k=0;k<3;k++)CHECK(v[k].normal[0]*n[0]/length>.5f);
                recessTriangles++;
            }
        }
        CHECK(deckTriangles>10 && recessTriangles>10);
        CHECK(AuditExteriorSymmetry(&rival)==0);
        CHECK(rival.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_istante_rival_wheel17,sizeof(s_realistic_istante_rival_wheel17),1)==0);
        CHECK(AuditCarGeometry(s_realistic_istante_rival_wheel18,sizeof(s_realistic_istante_rival_wheel18),1)==0);
        unsigned glazing=0,lenses=0;
        for(uint32_t i=0;i<rival.vertexCount;i++){RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&rival,i,&v));unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS)glazing++;if(kind==RAGE_CAR_SURFACE_LAMP_LENS)lenses++;}
        CHECK(glazing>20&&lenses>20);
    }
    {
        RageRuntimeMesh rival;
        CHECK(AuditCarGeometry(s_realistic_fatalita_rival_body,sizeof(s_realistic_fatalita_rival_body),0)==0);
        CHECK(RuntimeMeshOpen(&rival,s_realistic_fatalita_rival_body,sizeof(s_realistic_fatalita_rival_body)));
        CHECK(AuditExteriorSymmetry(&rival)==0);
        CHECK(rival.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_fatalita_rival_wheel17,sizeof(s_realistic_fatalita_rival_wheel17),1)==0);
        CHECK(AuditCarGeometry(s_realistic_fatalita_rival_wheel18,sizeof(s_realistic_fatalita_rival_wheel18),1)==0);
        unsigned glazing=0,lenses=0;
        for(uint32_t i=0;i<rival.vertexCount;i++){RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&rival,i,&v));unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS)glazing++;if(kind==RAGE_CAR_SURFACE_LAMP_LENS)lenses++;}
        CHECK(glazing>20&&lenses>20);
    }
    {
        RageRuntimeMesh rival;
        CHECK(AuditCarGeometry(s_realistic_hijack_rival_alternate_body,sizeof(s_realistic_hijack_rival_alternate_body),0)==0);
        CHECK(RuntimeMeshOpen(&rival,s_realistic_hijack_rival_alternate_body,sizeof(s_realistic_hijack_rival_alternate_body)));
        CHECK(AuditExteriorSymmetry(&rival)==0);
        CHECK(rival.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_hijack_rival_alternate_wheel7,sizeof(s_realistic_hijack_rival_alternate_wheel7),1)==0);
        CHECK(AuditCarGeometry(s_realistic_hijack_rival_alternate_wheel8,sizeof(s_realistic_hijack_rival_alternate_wheel8),1)==0);
        unsigned glazing=0,lenses=0;
        for(uint32_t i=0;i<rival.vertexCount;i++){RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&rival,i,&v));unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS)glazing++;if(kind==RAGE_CAR_SURFACE_LAMP_LENS)lenses++;}
        CHECK(glazing>20&&lenses>20);
    }
    {
        RageRuntimeMesh rival;
        CHECK(AuditCarGeometry(s_realistic_hijack_rival_body,sizeof(s_realistic_hijack_rival_body),0)==0);
        CHECK(RuntimeMeshOpen(&rival,s_realistic_hijack_rival_body,sizeof(s_realistic_hijack_rival_body)));
        CHECK(AuditExteriorSymmetry(&rival)==0);
        CHECK(rival.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_hijack_rival_wheel7,sizeof(s_realistic_hijack_rival_wheel7),1)==0);
        CHECK(AuditCarGeometry(s_realistic_hijack_rival_wheel8,sizeof(s_realistic_hijack_rival_wheel8),1)==0);
        unsigned glazing=0,lenses=0;
        for(uint32_t i=0;i<rival.vertexCount;i++){RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&rival,i,&v));unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS)glazing++;if(kind==RAGE_CAR_SURFACE_LAMP_LENS)lenses++;}
        CHECK(glazing>20&&lenses>20);
    }
    {
        RageRuntimeMesh rival;
        CHECK(AuditCarGeometry(s_realistic_bayonet_rival_body,sizeof(s_realistic_bayonet_rival_body),0)==0);
        CHECK(RuntimeMeshOpen(&rival,s_realistic_bayonet_rival_body,sizeof(s_realistic_bayonet_rival_body)));
        CHECK(AuditExteriorSymmetry(&rival)==0);
        CHECK(rival.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_bayonet_rival_wheel7,sizeof(s_realistic_bayonet_rival_wheel7),1)==0);
        CHECK(AuditCarGeometry(s_realistic_bayonet_rival_wheel8,sizeof(s_realistic_bayonet_rival_wheel8),1)==0);
        unsigned glazing=0,lenses=0;
        for(uint32_t i=0;i<rival.vertexCount;i++){RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&rival,i,&v));unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS)glazing++;if(kind==RAGE_CAR_SURFACE_LAMP_LENS)lenses++;}
        CHECK(glazing>20&&lenses>20);
    }
    {
        RageRuntimeMesh rival;
        CHECK(AuditCarGeometry(s_realistic_acceron_rival_body,sizeof(s_realistic_acceron_rival_body),0)==0);
        CHECK(RuntimeMeshOpen(&rival,s_realistic_acceron_rival_body,sizeof(s_realistic_acceron_rival_body)));
        CHECK(AuditExteriorSymmetry(&rival)==0);
        CHECK(rival.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_acceron_rival_wheel7,sizeof(s_realistic_acceron_rival_wheel7),1)==0);
        CHECK(AuditCarGeometry(s_realistic_acceron_rival_wheel8,sizeof(s_realistic_acceron_rival_wheel8),1)==0);
        unsigned glazing=0,lenses=0;
        for(uint32_t i=0;i<rival.vertexCount;i++){RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&rival,i,&v));unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS)glazing++;if(kind==RAGE_CAR_SURFACE_LAMP_LENS)lenses++;}
        CHECK(glazing>20&&lenses>20);
    }
    {
        RageRuntimeMesh rival;
        CHECK(AuditCarGeometry(s_realistic_erriso_rival_body,sizeof(s_realistic_erriso_rival_body),0)==0);
        CHECK(RuntimeMeshOpen(&rival,s_realistic_erriso_rival_body,sizeof(s_realistic_erriso_rival_body)));
        CHECK(AuditLiveryUV(&rival,19,19,90)==0);
        CHECK(AuditExteriorSymmetry(&rival)==0);
        CHECK(rival.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_erriso_rival_wheel12,sizeof(s_realistic_erriso_rival_wheel12),1)==0);
        CHECK(AuditCarGeometry(s_realistic_erriso_rival_wheel13,sizeof(s_realistic_erriso_rival_wheel13),1)==0);
        unsigned glazing=0,lenses=0;
        for(uint32_t i=0;i<rival.vertexCount;i++){RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&rival,i,&v));unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS)glazing++;if(kind==RAGE_CAR_SURFACE_LAMP_LENS)lenses++;}
        CHECK(glazing>20&&lenses>20);
    }
    {
        RageRuntimeMesh rival;
        CHECK(AuditCarGeometry(s_realistic_abeille_rival_body,sizeof(s_realistic_abeille_rival_body),0)==0);
        CHECK(RuntimeMeshOpen(&rival,s_realistic_abeille_rival_body,sizeof(s_realistic_abeille_rival_body)));
        CHECK(AuditLiveryUV(&rival,17,17,100)==0);
        CHECK(AuditExteriorSymmetry(&rival)==0);
        CHECK(rival.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_abeille_rival_wheel12,sizeof(s_realistic_abeille_rival_wheel12),1)==0);
        CHECK(AuditCarGeometry(s_realistic_abeille_rival_wheel13,sizeof(s_realistic_abeille_rival_wheel13),1)==0);
        unsigned glazing=0,lenses=0;
        for(uint32_t i=0;i<rival.vertexCount;i++){RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&rival,i,&v));unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS)glazing++;if(kind==RAGE_CAR_SURFACE_LAMP_LENS)lenses++;}
        CHECK(glazing>20&&lenses>20);
    }
    {
        RageRuntimeMesh rival;
        CHECK(AuditCarGeometry(s_realistic_pegase_rival_body,sizeof(s_realistic_pegase_rival_body),0)==0);
        CHECK(RuntimeMeshOpen(&rival,s_realistic_pegase_rival_body,sizeof(s_realistic_pegase_rival_body)));
        CHECK(AuditExteriorSymmetry(&rival)==0);
        CHECK(rival.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_pegase_rival_wheel12,sizeof(s_realistic_pegase_rival_wheel12),1)==0);
        CHECK(AuditCarGeometry(s_realistic_pegase_rival_wheel13,sizeof(s_realistic_pegase_rival_wheel13),1)==0);
        unsigned glazing=0,lenses=0;
        for(uint32_t i=0;i<rival.vertexCount;i++){RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&rival,i,&v));unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS)glazing++;if(kind==RAGE_CAR_SURFACE_LAMP_LENS)lenses++;}
        CHECK(glazing>20&&lenses>20);
    }
    {
        RageRuntimeMesh rival;
        CHECK(AuditCarGeometry(s_realistic_esperanza_rival_body,sizeof(s_realistic_esperanza_rival_body),0)==0);
        CHECK(RuntimeMeshOpen(&rival,s_realistic_esperanza_rival_body,sizeof(s_realistic_esperanza_rival_body)));
        CHECK(AuditEsperanzaDoorUV(&rival)==0);
        CHECK(AuditExteriorSymmetry(&rival)==0);
        CHECK(rival.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_esperanza_rival_wheel2,sizeof(s_realistic_esperanza_rival_wheel2),1)==0);
        CHECK(AuditCarGeometry(s_realistic_esperanza_rival_wheel3,sizeof(s_realistic_esperanza_rival_wheel3),1)==0);
        unsigned glazing=0,lenses=0;
        for(uint32_t i=0;i<rival.vertexCount;i++){RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&rival,i,&v));unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS)glazing++;if(kind==RAGE_CAR_SURFACE_LAMP_LENS)lenses++;}
        CHECK(glazing>20&&lenses>20);
    }
    {
        RageRuntimeMesh rival;
        CHECK(AuditCarGeometry(s_realistic_esperanza_rival_late_body,sizeof(s_realistic_esperanza_rival_late_body),0)==0);
        CHECK(RuntimeMeshOpen(&rival,s_realistic_esperanza_rival_late_body,sizeof(s_realistic_esperanza_rival_late_body)));
        CHECK(AuditEsperanzaDoorUV(&rival)==0);
        CHECK(AuditExteriorSymmetry(&rival)==0);
        CHECK(rival.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_esperanza_rival_late_wheel2,sizeof(s_realistic_esperanza_rival_late_wheel2),1)==0);
        CHECK(AuditCarGeometry(s_realistic_esperanza_rival_late_wheel3,sizeof(s_realistic_esperanza_rival_late_wheel3),1)==0);
        unsigned glazing=0,lenses=0;
        for(uint32_t i=0;i<rival.vertexCount;i++){RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&rival,i,&v));unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS)glazing++;if(kind==RAGE_CAR_SURFACE_LAMP_LENS)lenses++;}
        CHECK(glazing>20&&lenses>20);
    }
    /* Class aliases need their own lamp cuts, not the canonical lens mesh. */
    {
        RageRuntimeMesh alias;
        CHECK(AuditCarGeometry(s_realistic_compacta_rival_middle_bank112_body,sizeof(s_realistic_compacta_rival_middle_bank112_body),0)==0);
        CHECK(RuntimeMeshOpen(&alias,s_realistic_compacta_rival_middle_bank112_body,sizeof(s_realistic_compacta_rival_middle_bank112_body)));
        CHECK(AuditExteriorSymmetry(&alias)==0);
        CHECK(alias.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_compacta_rival_middle_bank112_wheel22,sizeof(s_realistic_compacta_rival_middle_bank112_wheel22),1)==0);
        CHECK(AuditCarGeometry(s_realistic_compacta_rival_middle_bank112_wheel23,sizeof(s_realistic_compacta_rival_middle_bank112_wheel23),1)==0);
    }
    {
        RageRuntimeMesh alias;
        CHECK(AuditCarGeometry(s_realistic_compactb_rival_middle_bank112_body,sizeof(s_realistic_compactb_rival_middle_bank112_body),0)==0);
        CHECK(RuntimeMeshOpen(&alias,s_realistic_compactb_rival_middle_bank112_body,sizeof(s_realistic_compactb_rival_middle_bank112_body)));
        CHECK(AuditExteriorSymmetry(&alias)==0);
        CHECK(alias.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_compactb_rival_middle_bank112_wheel27,sizeof(s_realistic_compactb_rival_middle_bank112_wheel27),1)==0);
        CHECK(AuditCarGeometry(s_realistic_compactb_rival_middle_bank112_wheel28,sizeof(s_realistic_compactb_rival_middle_bank112_wheel28),1)==0);
    }
    {
        RageRuntimeMesh alias;
        CHECK(AuditCarGeometry(s_realistic_compactc_rival_middle_bank112_body,sizeof(s_realistic_compactc_rival_middle_bank112_body),0)==0);
        CHECK(RuntimeMeshOpen(&alias,s_realistic_compactc_rival_middle_bank112_body,sizeof(s_realistic_compactc_rival_middle_bank112_body)));
        CHECK(AuditExteriorSymmetry(&alias)==0);
        CHECK(alias.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_compactc_rival_middle_bank112_wheel32,sizeof(s_realistic_compactc_rival_middle_bank112_wheel32),1)==0);
        CHECK(AuditCarGeometry(s_realistic_compactc_rival_middle_bank112_wheel33,sizeof(s_realistic_compactc_rival_middle_bank112_wheel33),1)==0);
    }
    {
        RageRuntimeMesh alias;
        CHECK(AuditCarGeometry(s_realistic_compacta_rival_early_bank96_body,sizeof(s_realistic_compacta_rival_early_bank96_body),0)==0);
        CHECK(RuntimeMeshOpen(&alias,s_realistic_compacta_rival_early_bank96_body,sizeof(s_realistic_compacta_rival_early_bank96_body)));
        CHECK(AuditExteriorSymmetry(&alias)==0);
        CHECK(alias.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_compacta_rival_early_bank96_wheel22,sizeof(s_realistic_compacta_rival_early_bank96_wheel22),1)==0);
        CHECK(AuditCarGeometry(s_realistic_compacta_rival_early_bank96_wheel23,sizeof(s_realistic_compacta_rival_early_bank96_wheel23),1)==0);
    }
    {
        RageRuntimeMesh alias;
        CHECK(AuditCarGeometry(s_realistic_compactb_rival_early_bank96_body,sizeof(s_realistic_compactb_rival_early_bank96_body),0)==0);
        CHECK(RuntimeMeshOpen(&alias,s_realistic_compactb_rival_early_bank96_body,sizeof(s_realistic_compactb_rival_early_bank96_body)));
        CHECK(AuditExteriorSymmetry(&alias)==0);
        CHECK(alias.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_compactb_rival_early_bank96_wheel27,sizeof(s_realistic_compactb_rival_early_bank96_wheel27),1)==0);
        CHECK(AuditCarGeometry(s_realistic_compactb_rival_early_bank96_wheel28,sizeof(s_realistic_compactb_rival_early_bank96_wheel28),1)==0);
    }
    {
        RageRuntimeMesh alias;
        CHECK(AuditCarGeometry(s_realistic_compactc_rival_early_bank96_body,sizeof(s_realistic_compactc_rival_early_bank96_body),0)==0);
        CHECK(RuntimeMeshOpen(&alias,s_realistic_compactc_rival_early_bank96_body,sizeof(s_realistic_compactc_rival_early_bank96_body)));
        CHECK(AuditExteriorSymmetry(&alias)==0);
        CHECK(alias.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_compactc_rival_early_bank96_wheel32,sizeof(s_realistic_compactc_rival_early_bank96_wheel32),1)==0);
        CHECK(AuditCarGeometry(s_realistic_compactc_rival_early_bank96_wheel33,sizeof(s_realistic_compactc_rival_early_bank96_wheel33),1)==0);
    }
    {
        RageRuntimeMesh alias;
        CHECK(AuditCarGeometry(s_realistic_esperanza_rival_duplicate_bank96_body,sizeof(s_realistic_esperanza_rival_duplicate_bank96_body),0)==0);
        CHECK(RuntimeMeshOpen(&alias,s_realistic_esperanza_rival_duplicate_bank96_body,sizeof(s_realistic_esperanza_rival_duplicate_bank96_body)));
        CHECK(AuditExteriorSymmetry(&alias)==0);
        CHECK(alias.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_esperanza_rival_duplicate_bank96_wheel17,sizeof(s_realistic_esperanza_rival_duplicate_bank96_wheel17),1)==0);
        CHECK(AuditCarGeometry(s_realistic_esperanza_rival_duplicate_bank96_wheel18,sizeof(s_realistic_esperanza_rival_duplicate_bank96_wheel18),1)==0);
    }
    {
        RageRuntimeMesh alias;
        CHECK(AuditCarGeometry(s_realistic_pegase_rival_bank94_body,sizeof(s_realistic_pegase_rival_bank94_body),0)==0);
        CHECK(RuntimeMeshOpen(&alias,s_realistic_pegase_rival_bank94_body,sizeof(s_realistic_pegase_rival_bank94_body)));
        CHECK(AuditExteriorSymmetry(&alias)==0);
        CHECK(alias.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_pegase_rival_bank94_wheel12,sizeof(s_realistic_pegase_rival_bank94_wheel12),1)==0);
        CHECK(AuditCarGeometry(s_realistic_pegase_rival_bank94_wheel13,sizeof(s_realistic_pegase_rival_bank94_wheel13),1)==0);
    }
    {
        RageRuntimeMesh alias;
        CHECK(AuditCarGeometry(s_realistic_esperanza_rival_bank96_body,sizeof(s_realistic_esperanza_rival_bank96_body),0)==0);
        CHECK(RuntimeMeshOpen(&alias,s_realistic_esperanza_rival_bank96_body,sizeof(s_realistic_esperanza_rival_bank96_body)));
        CHECK(AuditExteriorSymmetry(&alias)==0);
        CHECK(alias.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_esperanza_rival_bank96_wheel2,sizeof(s_realistic_esperanza_rival_bank96_wheel2),1)==0);
        CHECK(AuditCarGeometry(s_realistic_esperanza_rival_bank96_wheel3,sizeof(s_realistic_esperanza_rival_bank96_wheel3),1)==0);
    }
    {
        RageRuntimeMesh alias;
        CHECK(AuditCarGeometry(s_realistic_esperanza_rival_late_bank102_body,sizeof(s_realistic_esperanza_rival_late_bank102_body),0)==0);
        CHECK(RuntimeMeshOpen(&alias,s_realistic_esperanza_rival_late_bank102_body,sizeof(s_realistic_esperanza_rival_late_bank102_body)));
        CHECK(AuditExteriorSymmetry(&alias)==0);
        CHECK(alias.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_esperanza_rival_late_bank102_wheel2,sizeof(s_realistic_esperanza_rival_late_bank102_wheel2),1)==0);
        CHECK(AuditCarGeometry(s_realistic_esperanza_rival_late_bank102_wheel3,sizeof(s_realistic_esperanza_rival_late_bank102_wheel3),1)==0);
    }
    {
        RageRuntimeMesh alias;
        CHECK(AuditCarGeometry(s_realistic_esperanza_rival_late_bank112_body,sizeof(s_realistic_esperanza_rival_late_bank112_body),0)==0);
        CHECK(RuntimeMeshOpen(&alias,s_realistic_esperanza_rival_late_bank112_body,sizeof(s_realistic_esperanza_rival_late_bank112_body)));
        CHECK(AuditExteriorSymmetry(&alias)==0);
        CHECK(alias.indexCount/3<12000);
        CHECK(AuditCarGeometry(s_realistic_esperanza_rival_late_bank112_wheel2,sizeof(s_realistic_esperanza_rival_late_bank112_wheel2),1)==0);
        CHECK(AuditCarGeometry(s_realistic_esperanza_rival_late_bank112_wheel3,sizeof(s_realistic_esperanza_rival_late_bank112_wheel3),1)==0);
    }
    {
        const struct {unsigned bank, part; const unsigned char *bytes; size_t size;} aliases[]={
            {112,20,s_realistic_compacta_rival_middle_bank112_body,sizeof(s_realistic_compacta_rival_middle_bank112_body)},
            {112,22,s_realistic_compacta_rival_middle_bank112_wheel22,sizeof(s_realistic_compacta_rival_middle_bank112_wheel22)},
            {112,23,s_realistic_compacta_rival_middle_bank112_wheel23,sizeof(s_realistic_compacta_rival_middle_bank112_wheel23)},
            {114,20,s_realistic_compacta_rival_middle_bank112_body,sizeof(s_realistic_compacta_rival_middle_bank112_body)},
            {114,22,s_realistic_compacta_rival_middle_bank112_wheel22,sizeof(s_realistic_compacta_rival_middle_bank112_wheel22)},
            {114,23,s_realistic_compacta_rival_middle_bank112_wheel23,sizeof(s_realistic_compacta_rival_middle_bank112_wheel23)},
            {116,20,s_realistic_compacta_rival_middle_bank112_body,sizeof(s_realistic_compacta_rival_middle_bank112_body)},
            {116,22,s_realistic_compacta_rival_middle_bank112_wheel22,sizeof(s_realistic_compacta_rival_middle_bank112_wheel22)},
            {116,23,s_realistic_compacta_rival_middle_bank112_wheel23,sizeof(s_realistic_compacta_rival_middle_bank112_wheel23)},
            {118,20,s_realistic_compacta_rival_middle_bank112_body,sizeof(s_realistic_compacta_rival_middle_bank112_body)},
            {118,22,s_realistic_compacta_rival_middle_bank112_wheel22,sizeof(s_realistic_compacta_rival_middle_bank112_wheel22)},
            {118,23,s_realistic_compacta_rival_middle_bank112_wheel23,sizeof(s_realistic_compacta_rival_middle_bank112_wheel23)},
            {112,25,s_realistic_compactb_rival_middle_bank112_body,sizeof(s_realistic_compactb_rival_middle_bank112_body)},
            {112,27,s_realistic_compactb_rival_middle_bank112_wheel27,sizeof(s_realistic_compactb_rival_middle_bank112_wheel27)},
            {112,28,s_realistic_compactb_rival_middle_bank112_wheel28,sizeof(s_realistic_compactb_rival_middle_bank112_wheel28)},
            {114,25,s_realistic_compactb_rival_middle_bank112_body,sizeof(s_realistic_compactb_rival_middle_bank112_body)},
            {114,27,s_realistic_compactb_rival_middle_bank112_wheel27,sizeof(s_realistic_compactb_rival_middle_bank112_wheel27)},
            {114,28,s_realistic_compactb_rival_middle_bank112_wheel28,sizeof(s_realistic_compactb_rival_middle_bank112_wheel28)},
            {116,25,s_realistic_compactb_rival_middle_bank112_body,sizeof(s_realistic_compactb_rival_middle_bank112_body)},
            {116,27,s_realistic_compactb_rival_middle_bank112_wheel27,sizeof(s_realistic_compactb_rival_middle_bank112_wheel27)},
            {116,28,s_realistic_compactb_rival_middle_bank112_wheel28,sizeof(s_realistic_compactb_rival_middle_bank112_wheel28)},
            {118,25,s_realistic_compactb_rival_middle_bank112_body,sizeof(s_realistic_compactb_rival_middle_bank112_body)},
            {118,27,s_realistic_compactb_rival_middle_bank112_wheel27,sizeof(s_realistic_compactb_rival_middle_bank112_wheel27)},
            {118,28,s_realistic_compactb_rival_middle_bank112_wheel28,sizeof(s_realistic_compactb_rival_middle_bank112_wheel28)},
            {112,30,s_realistic_compactc_rival_middle_bank112_body,sizeof(s_realistic_compactc_rival_middle_bank112_body)},
            {112,32,s_realistic_compactc_rival_middle_bank112_wheel32,sizeof(s_realistic_compactc_rival_middle_bank112_wheel32)},
            {112,33,s_realistic_compactc_rival_middle_bank112_wheel33,sizeof(s_realistic_compactc_rival_middle_bank112_wheel33)},
            {114,30,s_realistic_compactc_rival_middle_bank112_body,sizeof(s_realistic_compactc_rival_middle_bank112_body)},
            {114,32,s_realistic_compactc_rival_middle_bank112_wheel32,sizeof(s_realistic_compactc_rival_middle_bank112_wheel32)},
            {114,33,s_realistic_compactc_rival_middle_bank112_wheel33,sizeof(s_realistic_compactc_rival_middle_bank112_wheel33)},
            {116,30,s_realistic_compactc_rival_middle_bank112_body,sizeof(s_realistic_compactc_rival_middle_bank112_body)},
            {116,32,s_realistic_compactc_rival_middle_bank112_wheel32,sizeof(s_realistic_compactc_rival_middle_bank112_wheel32)},
            {116,33,s_realistic_compactc_rival_middle_bank112_wheel33,sizeof(s_realistic_compactc_rival_middle_bank112_wheel33)},
            {118,30,s_realistic_compactc_rival_middle_bank112_body,sizeof(s_realistic_compactc_rival_middle_bank112_body)},
            {118,32,s_realistic_compactc_rival_middle_bank112_wheel32,sizeof(s_realistic_compactc_rival_middle_bank112_wheel32)},
            {118,33,s_realistic_compactc_rival_middle_bank112_wheel33,sizeof(s_realistic_compactc_rival_middle_bank112_wheel33)},
            {96,20,s_realistic_compacta_rival_early_bank96_body,sizeof(s_realistic_compacta_rival_early_bank96_body)},
            {96,22,s_realistic_compacta_rival_early_bank96_wheel22,sizeof(s_realistic_compacta_rival_early_bank96_wheel22)},
            {96,23,s_realistic_compacta_rival_early_bank96_wheel23,sizeof(s_realistic_compacta_rival_early_bank96_wheel23)},
            {98,20,s_realistic_compacta_rival_early_bank96_body,sizeof(s_realistic_compacta_rival_early_bank96_body)},
            {98,22,s_realistic_compacta_rival_early_bank96_wheel22,sizeof(s_realistic_compacta_rival_early_bank96_wheel22)},
            {98,23,s_realistic_compacta_rival_early_bank96_wheel23,sizeof(s_realistic_compacta_rival_early_bank96_wheel23)},
            {100,20,s_realistic_compacta_rival_early_bank96_body,sizeof(s_realistic_compacta_rival_early_bank96_body)},
            {100,22,s_realistic_compacta_rival_early_bank96_wheel22,sizeof(s_realistic_compacta_rival_early_bank96_wheel22)},
            {100,23,s_realistic_compacta_rival_early_bank96_wheel23,sizeof(s_realistic_compacta_rival_early_bank96_wheel23)},
            {96,25,s_realistic_compactb_rival_early_bank96_body,sizeof(s_realistic_compactb_rival_early_bank96_body)},
            {96,27,s_realistic_compactb_rival_early_bank96_wheel27,sizeof(s_realistic_compactb_rival_early_bank96_wheel27)},
            {96,28,s_realistic_compactb_rival_early_bank96_wheel28,sizeof(s_realistic_compactb_rival_early_bank96_wheel28)},
            {98,25,s_realistic_compactb_rival_early_bank96_body,sizeof(s_realistic_compactb_rival_early_bank96_body)},
            {98,27,s_realistic_compactb_rival_early_bank96_wheel27,sizeof(s_realistic_compactb_rival_early_bank96_wheel27)},
            {98,28,s_realistic_compactb_rival_early_bank96_wheel28,sizeof(s_realistic_compactb_rival_early_bank96_wheel28)},
            {100,25,s_realistic_compactb_rival_early_bank96_body,sizeof(s_realistic_compactb_rival_early_bank96_body)},
            {100,27,s_realistic_compactb_rival_early_bank96_wheel27,sizeof(s_realistic_compactb_rival_early_bank96_wheel27)},
            {100,28,s_realistic_compactb_rival_early_bank96_wheel28,sizeof(s_realistic_compactb_rival_early_bank96_wheel28)},
            {96,30,s_realistic_compactc_rival_early_bank96_body,sizeof(s_realistic_compactc_rival_early_bank96_body)},
            {96,32,s_realistic_compactc_rival_early_bank96_wheel32,sizeof(s_realistic_compactc_rival_early_bank96_wheel32)},
            {96,33,s_realistic_compactc_rival_early_bank96_wheel33,sizeof(s_realistic_compactc_rival_early_bank96_wheel33)},
            {98,30,s_realistic_compactc_rival_early_bank96_body,sizeof(s_realistic_compactc_rival_early_bank96_body)},
            {98,32,s_realistic_compactc_rival_early_bank96_wheel32,sizeof(s_realistic_compactc_rival_early_bank96_wheel32)},
            {98,33,s_realistic_compactc_rival_early_bank96_wheel33,sizeof(s_realistic_compactc_rival_early_bank96_wheel33)},
            {100,30,s_realistic_compactc_rival_early_bank96_body,sizeof(s_realistic_compactc_rival_early_bank96_body)},
            {100,32,s_realistic_compactc_rival_early_bank96_wheel32,sizeof(s_realistic_compactc_rival_early_bank96_wheel32)},
            {100,33,s_realistic_compactc_rival_early_bank96_wheel33,sizeof(s_realistic_compactc_rival_early_bank96_wheel33)},
            {96,15,s_realistic_esperanza_rival_duplicate_bank96_body,sizeof(s_realistic_esperanza_rival_duplicate_bank96_body)},
            {96,17,s_realistic_esperanza_rival_duplicate_bank96_wheel17,sizeof(s_realistic_esperanza_rival_duplicate_bank96_wheel17)},
            {96,18,s_realistic_esperanza_rival_duplicate_bank96_wheel18,sizeof(s_realistic_esperanza_rival_duplicate_bank96_wheel18)},
            {98,15,s_realistic_esperanza_rival_duplicate_bank96_body,sizeof(s_realistic_esperanza_rival_duplicate_bank96_body)},
            {98,17,s_realistic_esperanza_rival_duplicate_bank96_wheel17,sizeof(s_realistic_esperanza_rival_duplicate_bank96_wheel17)},
            {98,18,s_realistic_esperanza_rival_duplicate_bank96_wheel18,sizeof(s_realistic_esperanza_rival_duplicate_bank96_wheel18)},
            {100,15,s_realistic_esperanza_rival_duplicate_bank96_body,sizeof(s_realistic_esperanza_rival_duplicate_bank96_body)},
            {100,17,s_realistic_esperanza_rival_duplicate_bank96_wheel17,sizeof(s_realistic_esperanza_rival_duplicate_bank96_wheel17)},
            {100,18,s_realistic_esperanza_rival_duplicate_bank96_wheel18,sizeof(s_realistic_esperanza_rival_duplicate_bank96_wheel18)},
            {94,10,s_realistic_pegase_rival_bank94_body,sizeof(s_realistic_pegase_rival_bank94_body)},
            {94,12,s_realistic_pegase_rival_bank94_wheel12,sizeof(s_realistic_pegase_rival_bank94_wheel12)},
            {94,13,s_realistic_pegase_rival_bank94_wheel13,sizeof(s_realistic_pegase_rival_bank94_wheel13)},
            {120,10,s_realistic_pegase_rival_bank94_body,sizeof(s_realistic_pegase_rival_bank94_body)},
            {120,12,s_realistic_pegase_rival_bank94_wheel12,sizeof(s_realistic_pegase_rival_bank94_wheel12)},
            {120,13,s_realistic_pegase_rival_bank94_wheel13,sizeof(s_realistic_pegase_rival_bank94_wheel13)},
            {122,10,s_realistic_pegase_rival_bank94_body,sizeof(s_realistic_pegase_rival_bank94_body)},
            {122,12,s_realistic_pegase_rival_bank94_wheel12,sizeof(s_realistic_pegase_rival_bank94_wheel12)},
            {122,13,s_realistic_pegase_rival_bank94_wheel13,sizeof(s_realistic_pegase_rival_bank94_wheel13)},
            {124,10,s_realistic_pegase_rival_bank94_body,sizeof(s_realistic_pegase_rival_bank94_body)},
            {124,12,s_realistic_pegase_rival_bank94_wheel12,sizeof(s_realistic_pegase_rival_bank94_wheel12)},
            {124,13,s_realistic_pegase_rival_bank94_wheel13,sizeof(s_realistic_pegase_rival_bank94_wheel13)},
            {126,10,s_realistic_pegase_rival_bank94_body,sizeof(s_realistic_pegase_rival_bank94_body)},
            {126,12,s_realistic_pegase_rival_bank94_wheel12,sizeof(s_realistic_pegase_rival_bank94_wheel12)},
            {126,13,s_realistic_pegase_rival_bank94_wheel13,sizeof(s_realistic_pegase_rival_bank94_wheel13)},
            {96,0,s_realistic_esperanza_rival_bank96_body,sizeof(s_realistic_esperanza_rival_bank96_body)},
            {96,2,s_realistic_esperanza_rival_bank96_wheel2,sizeof(s_realistic_esperanza_rival_bank96_wheel2)},
            {96,3,s_realistic_esperanza_rival_bank96_wheel3,sizeof(s_realistic_esperanza_rival_bank96_wheel3)},
            {98,0,s_realistic_esperanza_rival_bank96_body,sizeof(s_realistic_esperanza_rival_bank96_body)},
            {98,2,s_realistic_esperanza_rival_bank96_wheel2,sizeof(s_realistic_esperanza_rival_bank96_wheel2)},
            {98,3,s_realistic_esperanza_rival_bank96_wheel3,sizeof(s_realistic_esperanza_rival_bank96_wheel3)},
            {100,0,s_realistic_esperanza_rival_bank96_body,sizeof(s_realistic_esperanza_rival_bank96_body)},
            {100,2,s_realistic_esperanza_rival_bank96_wheel2,sizeof(s_realistic_esperanza_rival_bank96_wheel2)},
            {100,3,s_realistic_esperanza_rival_bank96_wheel3,sizeof(s_realistic_esperanza_rival_bank96_wheel3)},
            {102,0,s_realistic_esperanza_rival_late_bank102_body,sizeof(s_realistic_esperanza_rival_late_bank102_body)},
            {102,2,s_realistic_esperanza_rival_late_bank102_wheel2,sizeof(s_realistic_esperanza_rival_late_bank102_wheel2)},
            {102,3,s_realistic_esperanza_rival_late_bank102_wheel3,sizeof(s_realistic_esperanza_rival_late_bank102_wheel3)},
            {104,0,s_realistic_esperanza_rival_late_bank102_body,sizeof(s_realistic_esperanza_rival_late_bank102_body)},
            {104,2,s_realistic_esperanza_rival_late_bank102_wheel2,sizeof(s_realistic_esperanza_rival_late_bank102_wheel2)},
            {104,3,s_realistic_esperanza_rival_late_bank102_wheel3,sizeof(s_realistic_esperanza_rival_late_bank102_wheel3)},
            {106,0,s_realistic_esperanza_rival_late_bank102_body,sizeof(s_realistic_esperanza_rival_late_bank102_body)},
            {106,2,s_realistic_esperanza_rival_late_bank102_wheel2,sizeof(s_realistic_esperanza_rival_late_bank102_wheel2)},
            {106,3,s_realistic_esperanza_rival_late_bank102_wheel3,sizeof(s_realistic_esperanza_rival_late_bank102_wheel3)},
            {108,0,s_realistic_esperanza_rival_late_bank102_body,sizeof(s_realistic_esperanza_rival_late_bank102_body)},
            {108,2,s_realistic_esperanza_rival_late_bank102_wheel2,sizeof(s_realistic_esperanza_rival_late_bank102_wheel2)},
            {108,3,s_realistic_esperanza_rival_late_bank102_wheel3,sizeof(s_realistic_esperanza_rival_late_bank102_wheel3)},
            {110,0,s_realistic_esperanza_rival_late_bank102_body,sizeof(s_realistic_esperanza_rival_late_bank102_body)},
            {110,2,s_realistic_esperanza_rival_late_bank102_wheel2,sizeof(s_realistic_esperanza_rival_late_bank102_wheel2)},
            {110,3,s_realistic_esperanza_rival_late_bank102_wheel3,sizeof(s_realistic_esperanza_rival_late_bank102_wheel3)},
            {112,0,s_realistic_esperanza_rival_late_bank112_body,sizeof(s_realistic_esperanza_rival_late_bank112_body)},
            {112,2,s_realistic_esperanza_rival_late_bank112_wheel2,sizeof(s_realistic_esperanza_rival_late_bank112_wheel2)},
            {112,3,s_realistic_esperanza_rival_late_bank112_wheel3,sizeof(s_realistic_esperanza_rival_late_bank112_wheel3)},
            {114,0,s_realistic_esperanza_rival_late_bank112_body,sizeof(s_realistic_esperanza_rival_late_bank112_body)},
            {114,2,s_realistic_esperanza_rival_late_bank112_wheel2,sizeof(s_realistic_esperanza_rival_late_bank112_wheel2)},
            {114,3,s_realistic_esperanza_rival_late_bank112_wheel3,sizeof(s_realistic_esperanza_rival_late_bank112_wheel3)},
            {116,0,s_realistic_esperanza_rival_late_bank112_body,sizeof(s_realistic_esperanza_rival_late_bank112_body)},
            {116,2,s_realistic_esperanza_rival_late_bank112_wheel2,sizeof(s_realistic_esperanza_rival_late_bank112_wheel2)},
            {116,3,s_realistic_esperanza_rival_late_bank112_wheel3,sizeof(s_realistic_esperanza_rival_late_bank112_wheel3)},
            {118,0,s_realistic_esperanza_rival_late_bank112_body,sizeof(s_realistic_esperanza_rival_late_bank112_body)},
            {118,2,s_realistic_esperanza_rival_late_bank112_wheel2,sizeof(s_realistic_esperanza_rival_late_bank112_wheel2)},
            {118,3,s_realistic_esperanza_rival_late_bank112_wheel3,sizeof(s_realistic_esperanza_rival_late_bank112_wheel3)},
        };
        for(size_t a=0;a<sizeof(aliases)/sizeof(*aliases);a++){
            unsigned matches=0;
            for(size_t i=0;i<RAGE_AUTHORED_CAR_COUNT;i++){
                const AuthoredCarReplacement *entry=&s_authoredCars[i];
                if(entry->assetSet!=RAGE_RENDER_ASSET_TRACK_MODEL_BANK_1||entry->assetKey!=aliases[a].bank||entry->submesh!=aliases[a].part)continue;
                CHECK(entry->byteCount==aliases[a].size);
                CHECK(entry->bytes==aliases[a].bytes);
                matches++;
            }
            CHECK(matches==1);
        }
    }
    unsigned banks[]={10,12,14,16,18,20,22,24,26,28,30,32,34,36,38,40,42,44,46,48,50,52,54,56,58,60,62,64,66,68,70,72};
    for(unsigned car=0;car<sizeof(banks)/sizeof(banks[0]);car++) {
        uint32_t triangles[22]={0};
        for(size_t i=0;i<RAGE_AUTHORED_CAR_COUNT;i++) {
            const AuthoredCarReplacement *entry=&s_authoredCars[i];
            if(entry->assetSet!=RAGE_RENDER_ASSET_MODEL_BANK||entry->assetKey!=banks[car])continue;
            RageRuntimeMesh m;CHECK(RuntimeMeshOpen(&m,entry->bytes,entry->byteCount));
            triangles[entry->submesh]=m.indexCount/3;
            if(AuditCarGeometry(entry->bytes,entry->byteCount,entry->submesh>=2)){fprintf(stderr,"car audit bank=%u part=%u\n",entry->assetKey,entry->submesh);return 1;}
            if(entry->submesh==0) {
                CHECK(AuditExteriorSymmetry(&m)==0);
                if (banks[car]==66) {
                    CHECK(AuditGhepardoSeat(&m)==0);
                    unsigned rearGlass[2]={0,0};
                    for(uint32_t j=0;j<m.vertexCount;j++) {
                        RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&m,j,&v));
                        unsigned material=v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK;
                        unsigned kind=material/RAGE_CAR_SURFACE_SOURCE_STRIDE;
                        float x=v.position[0],y=v.position[1],z=v.position[2];
                        if(fabsf(x)>45 && y>45 && z>162 && z<250) {
                            CHECK(!(kind==RAGE_CAR_SURFACE_COATED_PAINT && material%RAGE_CAR_SURFACE_SOURCE_STRIDE==12));
                            if(kind==RAGE_CAR_SURFACE_CLEAR_GLASS)rearGlass[x>0]++;
                        }
                    }
                    CHECK(rearGlass[0]>8 && rearGlass[1]>8);
                }
                if (banks[car]==68) {
                    unsigned arch=0,headrest=0;
                    for(uint32_t j=0;j<m.vertexCount;j++) {
                        RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&m,j,&v));
                        unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;
                        float x=fabsf(v.position[0]),y=v.position[1],z=v.position[2];
                        if(x>100 && z>350 && z<378 && y>40){CHECK(y<48.5f);arch++;}
                        /* A single central headrest, not two passenger seats. */
                        if(kind==RAGE_CAR_SURFACE_INTERIOR && y>70 && y<80 && z>175 && z<190){CHECK(x<20);headrest++;}
                    }
                    CHECK(arch>10 && headrest>=8);
                }
                if (banks[car]==58 || banks[car]==60) {
                    unsigned lettering=0;
                    for(uint32_t j=0;j<m.vertexCount;j++) {
                        RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&m,j,&v));
                        unsigned material=v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK;
                        if(material/RAGE_CAR_SURFACE_SOURCE_STRIDE==RAGE_CAR_SURFACE_COATED_PAINT &&
                           material%RAGE_CAR_SURFACE_SOURCE_STRIDE==(banks[car]==58?10u:9u) &&
                           v.position[1]>(banks[car]==58?86:74) && v.position[2]<-73) {
                            /* NAMCO spans the whole wing: no mirrored half-word. */
                            float u=(v.position[0]+105.0f)/210.0f*95.0f/256.0f;
                            CHECK(fabsf(v.uv[0]-u)<.0001f);lettering++;
                        }
                    }
                    CHECK(lettering>=8);
                }
                if (banks[car]>=38 && banks[car]<=44) {
                    unsigned bonnetSeam=0;
                    for(uint32_t j=0;j<m.vertexCount;j++) {
                        RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&m,j,&v));
                        unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;
                        if(kind==RAGE_CAR_SURFACE_COATED_PAINT && fabsf(v.position[0])<.01f &&
                           v.position[2]>283 && v.position[2]<421 && v.position[1]>50 &&
                           v.uv[0]<96.f/256 && v.uv[1]>144.f/256 && v.uv[1]<180.f/256) {
                            CHECK(fabsf(v.uv[1]-(144.5f+((banks[car]==44?423.f:421.f)-v.position[2])*35.f/(banks[car]==44?138.f:139.f))/256)<.00001f);
                            bonnetSeam++;
                        }
                    }
                    CHECK(bonnetSeam>=2);
                }
                if (banks[car]==48 || banks[car]==50) {
                    unsigned lettering=0;
                    float y0=(banks[car]==48?32.f:225.f)/256.f;
                    float y1=(banks[car]==48?36.f:230.f)/256.f;
                    for(uint32_t j=0;j<m.vertexCount;j++) {
                        RageRuntimeVertex v;CHECK(RuntimeMeshVertex(&m,j,&v));
                        unsigned kind=(v.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;
                        if(kind==RAGE_CAR_SURFACE_COATED_PAINT && v.position[2]>440 &&
                           v.uv[0]>=0 && v.uv[0]<=96.f/256 && v.uv[1]>y0+.0001f && v.uv[1]<y1-.0001f) {
                            /* Both front sponsor labels read in the same direction
                             * as the base car, even on the mirrored retail upgrades. */
                            CHECK((v.uv[0]-48.f/256)*v.position[0]>=-.01f);lettering++;
                        }
                    }
                    CHECK(lettering>=6);
                }
                const Lamp *lamps;RenderMeshInstance body={.assetSet=RAGE_RENDER_ASSET_MODEL_BANK,.assetKey=banks[car]};
                unsigned count=CarLamps(&body,&lamps);CHECK(count==((banks[car]>=38 && banks[car]<=44)?6u:4u));
                for(unsigned lamp=0;lamp<count;lamp++) {
                    unsigned lenses=0;float minU=1,minV=1,maxU=0,maxV=0;

                    for(uint32_t j=0;j<m.vertexCount;j++) {
                        RageRuntimeVertex point;CHECK(RuntimeMeshVertex(&m,j,&point));
                        unsigned kind=(point.material&RAGE_RUNTIME_MATERIAL_INDEX_MASK)/RAGE_CAR_SURFACE_SOURCE_STRIDE;
                        float distance=0;for(int k=0;k<3;k++){float center=k==0?lamps[lamp].position.x:k==1?lamps[lamp].position.y:lamps[lamp].position.z;float d=point.position[k]-center;distance+=d*d;}
                        if(distance>40*40)continue;
                        if(kind==RAGE_CAR_SURFACE_LAMP_LENS &&
                           point.uv[0]>=(lamps[lamp].bounds[0]-2)/256 && point.uv[0]<=(lamps[lamp].bounds[2]+2)/256 &&
                           point.uv[1]>=(lamps[lamp].bounds[1]-2)/256 && point.uv[1]<=(lamps[lamp].bounds[3]+2)/256) {
                            lenses++;minU=fminf(minU,point.uv[0]);maxU=fmaxf(maxU,point.uv[0]);minV=fminf(minV,point.uv[1]);maxV=fmaxf(maxV,point.uv[1]);
                        }
                    }
                    /* The full original lens image must be mapped across the
                     * relief, not collapsed to one sampled texel as before. */
                    CHECK(lenses>=6 && maxU-minU>.5f/256 && maxV-minV>.5f/256);
                }
            }
        }
        /* Wide-body upgrades and Vainqure retain denser curved arch shells. */
        unsigned base=banks[car]==10||banks[car]==18||banks[car]==24||banks[car]==28;
        CHECK(triangles[0]+2*triangles[2]+triangles[3]<(base?15000:18000));
        CHECK(triangles[1]<triangles[0]&&triangles[1]>500);
        CHECK(triangles[4]*10<triangles[2]*6&&triangles[5]*10<triangles[3]*6);
        CHECK(triangles[12]<=triangles[2]&&triangles[13]<=triangles[3]);
    }
    return 0;
}
static int CarLodUnavailable(const RenderMeshInstance *body) {
    (void)body;
    return 0;
}
static int ValidateAuthoredCarLod(void) {
    CHECK(AuthoredCarLodSourcesAvailable(0x3f,0,0));
    CHECK(AuthoredCarLodSourcesAvailable(0x3f,0,1));
    CHECK(!AuthoredCarLodSourcesAvailable(0,0,0));
    CHECK(AuthoredCarLodSourcesAvailable(0,1,0));
    CHECK(!AuthoredCarLodSourcesAvailable(0,1,1));
    for(unsigned missing=0;missing<6;missing++)
        CHECK(!AuthoredCarLodSourcesAvailable(0x3f^(1u<<missing),1,0));
    RenderMeshInstance parts[8]={0};RenderWorld world={.instances=parts,.instanceCount=8,.hasCamera=1};
    for(int car=0;car<2;car++)for(int p=0;p<4;p++){
        RenderMeshInstance *i=&parts[car*4+p];i->assetSet=RAGE_RENDER_ASSET_MODEL_BANK;i->assetKey=car?18:10;i->entity=car+1;
        i->component=p? p+1:0;i->mesh=p==1?13:p?12:0;i->transform.position.z=car?500:100;
    }
    AuthoredCarSelectAvailableLod(&world,CarLodUnavailable);
    CHECK(parts[4].mesh==0&&parts[5].mesh==13&&parts[6].mesh==12);
    AuthoredCarSelectLod(&world);CHECK(parts[0].mesh==0&&parts[1].mesh==13&&parts[2].mesh==12);
    CHECK(parts[4].mesh==1&&parts[5].mesh==5&&parts[6].mesh==4);
    world.hasMirrorCamera=world.mirrorActive=1;world.mirrorCamera.transform.position.z=490;
    AuthoredCarSelectLod(&world);CHECK(parts[4].mesh==0&&parts[5].mesh==3);
    parts[4].assetKey=38;parts[4].mesh=0;world.mirrorActive=0;AuthoredCarSelectLod(&world);CHECK(parts[4].mesh==1);
    parts[4].assetSet=RAGE_RENDER_ASSET_TRACK_MODEL_BANK_1;parts[4].mesh=0;AuthoredCarSelectLod(&world);CHECK(parts[4].mesh==0);
    return 0;
}
#endif
