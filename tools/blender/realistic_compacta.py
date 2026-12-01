"""Offline Blender authoring for the club-class Compact A rival.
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
meta=next(m for m in r.CAT if m['name']=='Compact A' and m['sourceBank']==88)
key='compacta-rival-early';car='compacta'
bpy.ops.wm.open_mainfile(filepath=str(r.ROOT/meta['body']['blend']))
o=bpy.data.objects[meta['body']['object']];o.hide_set(False);o.hide_render=False
mats={'glass':r.material('Laminated glass',6,(.6,.8,.85),3), 'interior':r.material('Cabin and seals',7,(.03,.04,.05),3), 'rubber':r.material('Rubber',9,(.022,.026,.031),0),'metal':r.material('Machined alloy',10,(.45,.47,.5),0)}
parts=r.prepare_body(o,mats,car,88)
summary={'bodyTriangles':r.export(parts,r.OUT/(key+'-body.obj')),'source':meta['body']['blend'],'wheels':[],'farWheels':[]}
previews=[]
for info in meta['wheels']:
 part=info['submesh'];bounds=info['originalBounds'];width=19;centers=[0] if part==22 else [bounds[0][0]+width,bounds[0][1]-width]
 wh=r.wheel(key+'_wheel'+str(part),info['radius'],width,centers,mats)
 path=key+'-wheel'+str(part)+'.obj';summary['wheels'].append({'part':part,'path':path,'triangles':r.export([wh],r.OUT/path)})
 wh.hide_render=True;wh.hide_set(True)
 for side in ([-1,1] if part==22 else [1]):
  p=wh.copy();p.data=wh.data.copy();bpy.context.collection.objects.link(p)
  if part==22:
   f=meta['frontWheelCenter'];p.matrix_world=r.ROT@Matrix.Translation((side*f[0],f[1],f[2]))@Matrix.Rotation(r.PI if side<0 else 0,4,'Y')
  p.hide_render=False;p.hide_set(False);previews.append(p)
# HD material is only a preview assignment; native material IDs remain intact.
atlas=bpy.data.images.load(str(r.ROOT/'output/compacta-v1/atlas-hd.png'))
for ob in parts:
 for m in ob.data.materials:
  if r.surface(m) in (8,11) and m.use_nodes:
   for n in m.node_tree.nodes:
    if n.type=='TEX_IMAGE':n.image=atlas;n.interpolation='Linear'
r.RENDER=True;r.studio(car,parts,previews,key)
path=r.OUT/'authoring-report.json';report=json.loads(path.read_text());report[key]=summary;path.write_text(json.dumps(report,indent=2)+'\n')
