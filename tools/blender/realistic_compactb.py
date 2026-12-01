"""Offline Blender authoring for the club-class Compact B rival.
Uses existing approved bpy authoring tools; never a build/runtime dependency.
The shared slot name in later classes denotes different cars and is untouched.
"""
import sys,json
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
import realistic_cars as r
from mathutils import Matrix
bpy=r.bpy
bpy.context.preferences.filepaths.save_version=0
meta=next(m for m in r.CAT if m['name']=='Compact B' and m['sourceBank']==88)
key='compactb-rival-early';car='compactb'
bpy.ops.wm.open_mainfile(filepath=str(r.ROOT/meta['body']['blend']))
o=bpy.data.objects[meta['body']['object']];o.hide_set(False);o.hide_render=False
mats={'glass':r.material('Laminated glass',6,(.6,.8,.85),4), 'interior':r.material('Cabin and seals',7,(.03,.04,.05),4), 'rubber':r.material('Rubber',9,(.022,.026,.031),0),'metal':r.material('Machined alloy',10,(.45,.47,.5),0)}
parts=r.prepare_body(o,mats,car,88)
# Replace coplanar, oppositely-facing wing fragments with one closed plate.
mesh=o.data;mesh.calc_loop_triangles()
selected=[f for f in mesh.polygons if r.surface(mesh.materials[f.material_index])==8 and min(mesh.vertices[i].co.y for i in f.vertices)>90 and max(mesh.vertices[i].co.z for i in f.vertices)<0]
if len(selected)<4:raise RuntimeError('Wing selection missed source')
mat=mesh.materials[selected[0].material_index]
# The wing is plain paint; retain its original palette and center UV sample.
uv=mesh.uv_layers.active.data[selected[0].loop_start].uv.copy()
normal_field={tuple(sorted(tuple(mesh.vertices[i].co) for i in f.vertices)):{tuple(mesh.vertices[mesh.loops[li].vertex_index].co):mesh.corner_normals[li].vector.copy() for li in f.loop_indices} for f in mesh.polygons}
bm=r.bmesh.new();bm.from_mesh(mesh);bm.faces.ensure_lookup_table()
r.bmesh.ops.delete(bm,geom=[bm.faces[f.index] for f in selected],context='FACES');bm.to_mesh(mesh);bm.free();mesh.update()
normals=[n.vector.copy() for n in mesh.corner_normals]
for f in mesh.polygons:
 field=normal_field[tuple(sorted(tuple(mesh.vertices[i].co) for i in f.vertices))]
 for li in f.loop_indices:normals[li]=field[tuple(mesh.vertices[mesh.loops[li].vertex_index].co)]
mesh.normals_split_custom_set(normals)
top=[(-69,108,-75),(69,108,-75),(81,103,-38),(-81,103,-38)]
bottom=[(x,y-.8,z) for x,y,z in top];g=r.Geometry();g.poly(top,(1,1,1));g.poly(list(reversed(bottom)),(1,1,1))
for i in range(4):j=(i+1)%4;g.poly([top[i],bottom[i],bottom[j],top[j]],(1,1,1))
wing=g.object('Compact B closed spoiler',[mat])
for loop in wing.data.uv_layers.active.data:loop.uv=uv
parts.append(wing)
print('COMPACT_B_CLOSED_WING',len(selected),'source faces replaced',flush=True)
summary={'bodyTriangles':r.export(parts,r.OUT/(key+'-body.obj')),'source':meta['body']['blend'],'wheels':[],'farWheels':[]}
previews=[]
for info in meta['wheels']:
 part=info['submesh'];bounds=info['originalBounds'];width=19;centers=[0] if part==27 else [bounds[0][0]+width,bounds[0][1]-width]
 wh=r.wheel(key+'_wheel'+str(part),info['radius'],width,centers,mats)
 path=key+'-wheel'+str(part)+'.obj';summary['wheels'].append({'part':part,'path':path,'triangles':r.export([wh],r.OUT/path)})
 wh.hide_render=True;wh.hide_set(True)
 for side in ([-1,1] if part==27 else [1]):
  p=wh.copy();p.data=wh.data.copy();bpy.context.collection.objects.link(p)
  if part==27:
   f=meta['frontWheelCenter'];p.matrix_world=r.ROT@Matrix.Translation((side*f[0],f[1],f[2]))@Matrix.Rotation(r.PI if side<0 else 0,4,'Y')
  p.hide_render=False;p.hide_set(False);previews.append(p)
# HD material is only a preview assignment; native material IDs remain intact.
atlas=bpy.data.images.load(str(r.ROOT/'output/compactb-v1/atlas-hd.png'))
for ob in parts:
 for m in ob.data.materials:
  if r.surface(m) in (8,11) and m.use_nodes:
   for n in m.node_tree.nodes:
    if n.type=='TEX_IMAGE':n.image=atlas;n.interpolation='Linear'
r.RENDER=True;r.studio(car,parts,previews,key)
path=r.OUT/'authoring-report.json';report=json.loads(path.read_text());report[key]=summary;path.write_text(json.dumps(report,indent=2)+'\n')
