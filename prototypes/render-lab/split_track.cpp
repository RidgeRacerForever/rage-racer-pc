// Repackage the single-mesh track export for renderers with a surface limit.
// Only the JSON scene graph changes. The indexed geometry and images stay byte-identical.
#include "yyjson.h"
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <vector>
#include <memory>

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    std::ifstream in(argv[1], std::ios::binary);
    std::vector<char> bytes((std::istreambuf_iterator<char>(in)), {});
    uint32_t jsonSize;
    if (bytes.size()<20 || memcmp(bytes.data(),"glTF",4)) return 1;
    memcpy(&jsonSize, bytes.data()+12, 4);
    if (jsonSize > bytes.size()-20) return 1;
    std::unique_ptr<yyjson_doc, decltype(&yyjson_doc_free)> data(
        yyjson_read(bytes.data()+20,jsonSize,0),yyjson_doc_free);
    if (!data) return 1;
    std::unique_ptr<yyjson_mut_doc, decltype(&yyjson_mut_doc_free)> model(
        yyjson_doc_mut_copy(data.get(),nullptr),yyjson_mut_doc_free);
    auto* doc=model.get();
    if (!doc) return 1;
    auto* root=yyjson_mut_doc_get_root(doc);
    auto* meshes=yyjson_mut_obj_get(root,"meshes");
    auto* nodes=yyjson_mut_obj_get(root,"nodes");
    if (yyjson_mut_arr_size(meshes)!=1 || yyjson_mut_arr_size(nodes)!=1) return 1;
    auto* parent=yyjson_mut_arr_get_first(nodes);
    auto* mesh=yyjson_mut_arr_get_first(meshes);
    if (yyjson_mut_obj_size(mesh)!=1 || yyjson_mut_obj_get(parent,"children") ||
        !yyjson_mut_obj_remove_key(parent,"mesh")) return 1;
    auto* primitives=yyjson_mut_obj_get(mesh,"primitives");
    if (!yyjson_mut_arr_size(primitives)) return 1;
    auto* children=yyjson_mut_obj_add_arr(doc,parent,"children");
    yyjson_mut_arr_clear(meshes);
    size_t i,count;
    yyjson_mut_val *prim, *batch=nullptr;
    yyjson_mut_arr_foreach(primitives,i,count,prim) {
        if (i%128==0) {
            auto* group=yyjson_mut_arr_add_obj(doc,meshes);
            batch=yyjson_mut_obj_add_arr(doc,group,"primitives");
            auto* child=yyjson_mut_arr_add_obj(doc,nodes);
            yyjson_mut_obj_add_uint(doc,child,"mesh",yyjson_mut_arr_size(meshes)-1);
            yyjson_mut_arr_add_uint(doc,children,yyjson_mut_arr_size(nodes)-1);
        }
        yyjson_mut_arr_append(batch,yyjson_mut_val_mut_copy(doc,prim));
    }
    size_t length;
    std::unique_ptr<char, decltype(&free)> json(yyjson_mut_write(doc,0,&length),free);
    if (!json) return 1;
    uint32_t padded=(length+3)&~3u;
    uint32_t total=bytes.size()-jsonSize+padded;
    std::ofstream out(argv[2],std::ios::binary);
    out.write(bytes.data(),8).write(reinterpret_cast<char*>(&total),4)
       .write(reinterpret_cast<char*>(&padded),4).write("JSON",4)
       .write(json.get(),length).write("   ",padded-length)
       .write(bytes.data()+20+jsonSize,bytes.size()-20-jsonSize);
    std::cout << count << " primitives across " << yyjson_mut_arr_size(meshes) << " meshes\n";
    return out ? 0 : 1;
}
