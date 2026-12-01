// Cook the viewer geometry into spatially bounded draw groups. Split by the
// longest horizontal axis; no retail terrain grid or road spline is involved.
struct WorldTriangle {
    RageRuntimeVertex v[3]{};
    float center[3]{};
};
static void partitionWorld(std::vector<WorldTriangle>& faces,size_t first,size_t last,
                           std::vector<uint32_t>& ends, size_t maxFaces=160) {
    if(last-first<=maxFaces) {
        std::stable_sort(faces.begin()+first,faces.begin()+last,[](auto &a,auto &b){return a.v[0].material<b.v[0].material;});
        ends.push_back(static_cast<uint32_t>(last*3));
        return;
    }
    Point lo{},hi{};
    std::copy_n(faces[first].center,3,lo.begin());hi=lo;
    for(size_t i=first;i<last;i++)for(int k:{0,2}){
        lo[k]=std::min(lo[k],faces[i].center[k]);hi[k]=std::max(hi[k],faces[i].center[k]);
    }
    int axis=hi[2]-lo[2]>hi[0]-lo[0]?2:0;
    size_t mid=(first+last)/2;
    std::stable_sort(faces.begin()+first,faces.begin()+last,[axis](auto &a,auto &b){return a.center[axis]<b.center[axis];});
    partitionWorld(faces,first,mid,ends,maxFaces);partitionWorld(faces,mid,last,ends,maxFaces);
}
static std::string storePayload(const fs::path &root,const char *folder,const char *ext,const void *data,size_t size) {
    Sha256 sha;char hash[65];Sha256Init(&sha);Sha256Update(&sha,data,size);Sha256Finish(&sha,hash);
    auto relative=std::string(folder)+"/"+hash+ext;
    auto path=root/relative;
    if(!fs::exists(path)){
        std::ofstream out(path,std::ios::binary);
        require(bool(out.write(static_cast<const char*>(data),size)),"Cannot write pack payload");
        out.close();require(bool(out),"Cannot finish pack payload");
    }
    return relative;
}
// Bake the road tilt over roughly a car length. Sampling the same continuous
// surface on both sides of a vertex keeps the chassis from pitching at paint seams.
static void bakeRoadNormals(Bytes &bytes, RageRuntimeMesh mesh, const RageRuntimeMeshLayout &layout,
                            uint32_t count) {
    std::vector<RageRuntimeMeshBounds> bounds(mesh.meshCount);
    require(RuntimeMeshPrepareBounds(&mesh, bounds.data(), bounds.size()), "Cannot prepare road bounds");
    std::map<Point, Point> normals;
    constexpr double radius = 1.5 * unitsPerMetre;
    for (uint32_t i = 0; i < count; i++) {
        RageRuntimeVertex v;
        require(RuntimeMeshVertex(&mesh, i, &v), "Invalid road vertex");
        Point key = {v.position[0], v.position[1], v.position[2]};
        auto [it, inserted] = normals.try_emplace(key);
        if (inserted) {
            Point n = {0, 1, 0};
            for (int axis : {0, 2}) {
                double heights[2] = {key[1], key[1]}, span = 0;
                for (int side = 0; side < 2; side++) {
                    const double offset = side ? radius : -radius;
                    RageRoadContact hit;
                    if (RuntimeMeshRoadContact(&mesh, key[0] + (axis == 0 ? offset : 0),
                                               key[2] + (axis == 2 ? offset : 0), key[1], &hit) &&
                        std::abs(hit.height - key[1]) < radius * .5) {
                        heights[side] = hit.height;
                        span += radius;
                    }
                }
                n[axis] = span ? float((heights[0] - heights[1]) / span)
                               : v.normal[axis] / std::max(.01f, v.normal[1]);
            }
            float length = std::hypot(n[0], n[1], n[2]);
            for (int k = 0; k < 3; k++)
                it->second[k] = n[k] / length;
        }
        std::copy_n(it->second.begin(), 3, v.normal);
        if (v.material != UINT32_MAX) v.material |= RAGE_RUNTIME_MATERIAL_METADATA;
        require(RuntimeVertexEncode(bytes.data() + layout.verticesOffset + i * 40, 40, &v),
                "Cannot bake road pose");
    }
}
static Bytes encodeWorld(const std::vector<WorldTriangle>& triangles, const std::vector<uint32_t>& ends,
                         uint32_t roadChunks, RageRuntimeMeshLayout &layout) {
    uint32_t count=static_cast<uint32_t>(triangles.size()*3);
    require(RuntimeMeshLayout(ends.size(),count,count,&layout),"Oversize world");
    Bytes cooked(layout.totalSize);require(RuntimeMeshEncodeHeader(cooked.data(),cooked.size(),ends.size(),count,count),"World header");
    auto writeU32 = [&](size_t offset,uint32_t value) {
        for(unsigned byte=0;byte<4;byte++) cooked[offset+byte]=static_cast<uint8_t>(value>>(byte*8));
    };
    for(size_t i=0;i<ends.size();i++)writeU32(layout.offsetsOffset+(i+1)*4,ends[i]);
    for(uint32_t i=0;i<count;i++){
        require(RuntimeVertexEncode(cooked.data()+layout.verticesOffset+i*40,40,&triangles[i/3].v[i%3]),"Invalid world vertex");
        writeU32(layout.indicesOffset+i*4,i);
    }
    cooked.resize(layout.totalSize+12);
    memcpy(cooked.data()+layout.totalSize,"RRROAD01",8);
    writeU32(layout.totalSize+8,roadChunks);
    return cooked;
}
#include "road_grade.inc"
#include "road_paint.inc"
#include "coast_scenery.inc"
#include "coast_corners.inc"
#include "coast_shoulders.inc"

// The cofactor matrix, divided by the determinant, is the inverse transpose
// for transforming authored normals under a node's rotation and scale.
static void makeNormalMatrix(const float world[16], float out[3][3]) {
    for (int col = 0; col < 3; ++col) {
        const float *a = world + 4 * ((col + 1) % 3);
        const float *b = world + 4 * ((col + 2) % 3);
        for (int row = 0; row < 3; ++row) {
            int i = (row + 1) % 3, j = (row + 2) % 3;
            out[row][col] = a[i] * b[j] - a[j] * b[i];
        }
    }
    float det = world[0]*out[0][0] + world[1]*out[1][0] + world[2]*out[2][0];
    require(std::isfinite(det) && det != 0, "Singular authored normal transform");
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) out[i][j] /= det;
}

static void compilePack(const fs::path &models,const fs::path &extras,const fs::path &out,const fs::path &metadata,bool r4=false) {
    require(fs::create_directory(out),"Pack output exists");
    fs::create_directory(out/"textures");fs::create_directory(out/"meshes");
    std::ostringstream meshes,textures;
    for(int bank=r4?136:88;bank<=(r4?136:134);bank+=2){
        if(bank==94||bank==102)continue;
        const auto key="world."+std::to_string(bank);
        const auto tag=std::to_string(bank);
        auto bytes=load(models/("track-"+tag+".glb"));
        cgltf_options options{};cgltf_data *data=nullptr;
        require(cgltf_parse(&options,bytes.data(),bytes.size(),&data)==cgltf_result_success,"Invalid GLB");
        std::unique_ptr<cgltf_data,decltype(&cgltf_free)> guard(data,cgltf_free);
        require(data->buffers_count==1 && !data->buffers[0].uri &&
            cgltf_load_buffers(&options,data,nullptr)==cgltf_result_success && cgltf_validate(data)==cgltf_result_success,"Invalid GLB buffers");
        std::vector<WorldTriangle> road, triangles;
        unsigned sidewalkMaterial = UINT32_MAX, rockMaterial = UINT32_MAX;
        require(data->scene,"Missing scene");
        std::vector<const cgltf_node*> nodes(data->scene->nodes,data->scene->nodes+data->scene->nodes_count);
        for(size_t n=0;n<nodes.size();n++){
            const auto &node=*nodes[n];
            for(size_t child=0;child<node.children_count;child++)nodes.push_back(node.children[child]);
            if(!node.mesh)continue;
            float matrix[16];cgltf_node_transform_world(&node,matrix);
            for(size_t p=0;p<node.mesh->primitives_count;p++){
                auto &prim=node.mesh->primitives[p];
                auto *pos=cgltf_find_accessor(&prim,cgltf_attribute_type_position,0);
                auto *uv=cgltf_find_accessor(&prim,cgltf_attribute_type_texcoord,0);
                auto *color=cgltf_find_accessor(&prim,cgltf_attribute_type_color,0);
                require(prim.type==cgltf_primitive_type_triangles && pos && prim.material,"Unsupported GLB primitive");
                size_t count=prim.indices?prim.indices->count:pos->count;
                require(count%3==0 && triangles.size()+count/3<=1000000,"Invalid face count");
                auto texture=prim.material->pbr_metallic_roughness.base_color_texture.texture;
                require(!texture || texture->image,"Texture has no embedded image");
                unsigned material=texture?static_cast<unsigned>(texture->image-data->images):UINT32_MAX;
                if (prim.material->name && !strcmp(prim.material->name,
                        bank == 128 ? "Scenery 281" : "Scenery 283"))
                    sidewalkMaterial = material;
                if (prim.material->name && !strcmp(prim.material->name, "Scenery 65659"))
                    rockMaterial = material;
                const char *extras=prim.material->extras.data;
                std::unique_ptr<yyjson_doc,decltype(&yyjson_doc_free)> info(
                    extras?yyjson_read(extras,strlen(extras),0):nullptr,yyjson_doc_free);
                const char *role=info?yyjson_get_str(yyjson_obj_get(yyjson_doc_get_root(info.get()),"rrSurface")):nullptr;
                const bool useNormals = info && yyjson_get_bool(yyjson_obj_get(yyjson_doc_get_root(info.get()), "rrUseVertexNormals"));
                const auto *normals = useNormals ? cgltf_find_accessor(&prim, cgltf_attribute_type_normal, 0) : nullptr;
                float normalMatrix[3][3];
                if (useNormals) {
                    require(normals && normals->count == pos->count, "Missing authored normals");
                    makeNormalMatrix(matrix, normalMatrix);
                }
                auto *bias=info?yyjson_obj_get(yyjson_doc_get_root(info.get()),"rrDepthBias"):nullptr;
                if (bias && material != UINT32_MAX) {
                    require(yyjson_is_int(bias) && yyjson_get_sint(bias) >= -128 &&
                                yyjson_get_sint(bias) <= 127 && material < UINT16_MAX,
                            "Invalid material depth priority");
                    material |=
                        RAGE_RUNTIME_MATERIAL_METADATA | (uint32_t(uint8_t(yyjson_get_sint(bias)))
                                                          << RAGE_RUNTIME_MATERIAL_DEPTH_BIAS_SHIFT);
                }
                if (r4 && !prim.material->double_sided && material != UINT32_MAX)
                    material |= RAGE_RUNTIME_MATERIAL_METADATA | RAGE_RUNTIME_MATERIAL_WORLD_SINGLE_SIDED;
                auto &faces = role && !strcmp(role, "road") ? road : triangles;
                for (size_t i = 0; i < count; i += 3) {
                    WorldTriangle t;
                    for (int k = 0; k < 3; k++) {
                        auto index = prim.indices ? cgltf_accessor_read_index(prim.indices, i + k) : i + k;
                        float xyz[3],rgba[4]={1,1,1,1};
                        auto &v=t.v[k];require(cgltf_accessor_read_float(pos,index,xyz,3),"Missing position");
                        for(int a=0;a<3;a++){
                            v.position[a]=(matrix[a]*xyz[0]+matrix[4+a]*xyz[1]+matrix[8+a]*xyz[2]+matrix[12+a])*unitsPerMetre;
                            t.center[a]+=v.position[a]/3;
                        }
                        if (useNormals) {
                            float n[3];
                            require(cgltf_accessor_read_float(normals,index,n,3), "Invalid authored normal");
                            for (int a=0; a<3; ++a)
                                v.normal[a] = normalMatrix[a][0]*n[0] + normalMatrix[a][1]*n[1] + normalMatrix[a][2]*n[2];
                            float length = std::hypot(v.normal[0],v.normal[1],v.normal[2]);
                            require(std::isfinite(length) && length > 0, "Invalid authored normal length");
                            for (auto &component : v.normal) component /= length;
                        }
                        if(uv)require(cgltf_accessor_read_float(uv,index,v.uv,2),"Missing UV");
                        if(color)require(cgltf_accessor_read_float(color,index,rgba,4),"Missing colour");
                        for(int a=0;a<4;a++)v.color[a]=static_cast<uint8_t>(std::lround(std::clamp(rgba[a],0.f,1.f)*255));
                        v.material=material;
                    }
                    if (!useNormals) {
                        float normal[3];
                        for(int k=0;k<3;k++){int a=(k+1)%3,b=(k+2)%3;normal[k]=(t.v[1].position[a]-t.v[0].position[a])*(t.v[2].position[b]-t.v[0].position[b])-(t.v[1].position[b]-t.v[0].position[b])*(t.v[2].position[a]-t.v[0].position[a]);}
                        float len=std::hypot(normal[0],normal[1],normal[2]);
                        for(auto &v:t.v)for(int k=0;k<3;k++)v.normal[k]=len>0?normal[k]/len:(k==1?1.f:0.f);
                    }
                    faces.push_back(t);
                }
            }
        }
        require(!road.empty(),"Track has no drivable geometry");
        const bool mythicalCoast = bank >= 88 && bank <= 128 && (bank - 88) % 8 == 0;
        if (mythicalCoast) repairCoastScenery(road, triangles);
        if (!r4) {
            refineRoadDeck(road);
            roundRoadCorners(road, triangles);
        }
        std::vector<uint32_t> ends;
        partitionWorld(road,0,road.size(),ends);
        const uint32_t roadChunks=static_cast<uint32_t>(ends.size());
        const size_t sceneryStart=road.size();
        road.insert(road.end(),triangles.begin(),triangles.end());
        triangles.swap(road);
        // Keep the denser cliff mesh in the same number of spatial draw groups.
        if(sceneryStart<triangles.size())
            partitionWorld(triangles,sceneryStart,triangles.size(),ends,mythicalCoast ? 192 : 160);
        RageRuntimeMeshLayout layout;
        Bytes cooked=encodeWorld(triangles,ends,roadChunks,layout);
        RageRuntimeMesh check;require(RuntimeMeshOpen(&check,cooked.data(),cooked.size()),"Invalid cooked world");
        // Sample each retail road from its own surveyed path and banked mesh.
        if (!r4) {
            bakeRoadGrade(cooked, check, *data->scene, sceneryStart * 3, mythicalCoast);
            require(RuntimeMeshOpen(&check, cooked.data(), cooked.size()), "Invalid graded road");
        }
        bakeRoadNormals(cooked,check,layout,static_cast<uint32_t>(sceneryStart*3));
        if (mythicalCoast) {
            const size_t oldSize = triangles.size();
            for (size_t i=0; i<oldSize; ++i)
                for (unsigned k=0; k<3; ++k)
                    require(RuntimeMeshVertex(&check, uint32_t(3*i+k), &triangles[i].v[k]), "Invalid graded shoulder");
            std::vector<WorldTriangle> foundations;
            joinCoastShoulders(triangles, sceneryStart, foundations, sidewalkMaterial);
            seatCoastTunnelWalls(triangles, sceneryStart, bank);
            stitchCoastPanels(triangles, sceneryStart, bank);
            triangles.insert(triangles.end(), foundations.begin(), foundations.end());
            seatCoastRockFoot(triangles, sceneryStart, rockMaterial, check);
            if (triangles.size() > oldSize)
                partitionWorld(triangles,oldSize,triangles.size(),ends);
            // A fitted verge can collapse a narrow remnant onto its neighbour.
            // Compact within the existing scenery groups to preserve draw order.
            size_t read = sceneryStart, write = sceneryStart, groups = roadChunks;
            for (size_t group = roadChunks; group < ends.size(); ++group) {
                size_t end = ends[group] / 3, start = write;
                for (; read < end; ++read) {
                    if (!sceneryHasArea(triangles[read])) continue;
                    if (write != read) triangles[write] = triangles[read];
                    ++write;
                }
                if (write > start) ends[groups++] = uint32_t(write * 3);
            }
            ends.resize(groups);
            triangles.resize(write);
            Bytes paint(cooked.begin()+layout.totalSize,cooked.end()-12);
            cooked=encodeWorld(triangles,ends,roadChunks,layout);
            cooked.insert(cooked.end()-12,paint.begin(),paint.end());
            require(RuntimeMeshOpen(&check,cooked.data(),cooked.size()) && check.roadPaintCount==sceneryStart*3,"Invalid joined world");
        }
        auto entry=[&](auto &stream,const std::string &id,const std::string &path){stream<<'"'<<id<<"\" = \""<<path<<"\"\n";};
        entry(meshes,key,storePayload(out,"meshes",".rmesh",cooked.data(),cooked.size()));
        auto props=load(extras/("course-"+tag+".rmesh"));
        entry(meshes,key+".objects",storePayload(out,"meshes",".rmesh",props.data(),props.size()));
        for(size_t i=0;i<data->images_count;i++){
            auto &image=data->images[i];require(image.buffer_view && image.mime_type && !strcmp(image.mime_type,"image/png"),"Expected embedded PNG");
            entry(textures,key+".material."+std::to_string(i),storePayload(out,"textures",".png",
                cgltf_buffer_view_data(image.buffer_view),image.buffer_view->size));
        }
        // Animated course models still use the original animation and material
        // slots, with images sourced from the separate course model export.
        auto list=load(extras/("objects-"+tag+".txt"));
        std::istringstream input(std::string(list.begin(),list.end()));unsigned slot,page;std::string file;
        while(input>>slot>>page>>file){
            auto png=load(extras/file);
            entry(textures,key+".objects."+std::to_string(slot)+"."+std::to_string(page),
                storePayload(out,"textures",".png",png.data(),png.size()));
        }
    }
    std::ofstream manifest(out/"mod.toml");
    manifest<<"[mod]\nid=\""<<(r4?"r4-helter-skelter":"rage-track-models")<<"\"\n[meshes]\n"<<meshes.str()<<"[textures]\n"<<textures.str();
    manifest.close();require(bool(manifest),"Manifest write failed");
    if(r4)for(auto file:{"asset_135.bin","asset_136.bin"})fs::copy_file(extras/file,out/file);
    fs::copy_file(metadata,out/"pack.json");
}
