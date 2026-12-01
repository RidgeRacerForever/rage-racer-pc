"""Offline Blender fixes for the second rear-review list, 2026-11-17."""
import bpy,bmesh,sys,math
from pathlib import Path
from mathutils import Vector
sys.path.insert(0,str(Path(__file__).resolve().parent));import realistic_cars as car
root=car.ROOT;out=root/'output/rear-feedback'
def export(parts,name):
 car.export(parts,root/'assets/cars/realistic'/f'{name}-body.obj')
 far=[o for o in parts if not any(s in o.name for s in ['cockpit','hardware','window_seals'])]
 lod=next((o for o in bpy.data.objects if 'cockpit_lod' in o.name),None)
 if lod:far.append(lod)
 if 'rival' not in name:car.export(far,root/'assets/cars/realistic'/f'{name}-body-lod.obj')
 bpy.context.preferences.filepaths.save_version=0;bpy.ops.wm.save_as_mainfile(filepath=str(root/'assets/cars/realistic'/f'{name}.blend'))
for name in ['esperanza-grade1','esperanza-grade2','acceron-grade3','bayonet','hijack-rival','hijack-rival-alternate','acceron-rival','ghepardo-rival']:
 bpy.ops.wm.open_mainfile(filepath=str(root/'assets/cars/realistic'/f'{name}.blend'))
 body=next(o for o in bpy.data.objects if o.type=='MESH' and not o.hide_render and 'body' in o.name and 'wheel' not in o.name)
 if name.startswith('esperanza'):
  pane=next(o for o in bpy.data.objects if 'curved_glazing' in o.name)
  mesh=pane.data;mesh.update();groups={}
  for f in mesh.polygons:
   n=f.normal;axis=0 if abs(n.x)>abs(n.z) else 2;key=(axis,1 if n[axis]>0 else -1)
   groups.setdefault(key,Vector());groups[key]+=n*f.area
  normals=[n.vector.copy() for n in mesh.corner_normals]
  for f in mesh.polygons:
   n=f.normal;axis=0 if abs(n.x)>abs(n.z) else 2;key=(axis,1 if n[axis]>0 else -1)
   n=groups[key].normalized()
   for li in f.loop_indices:normals[li]=n
  mesh.normals_split_custom_set(normals)
 if name=='acceron-grade3':
  with bpy.data.libraries.load(str(root/'assets/cars/rounded/acceron-grade3.blend'),link=False) as (src,dst):dst.objects=[s for s in src.objects if 'retail_reference' in s]
  ref=dst.objects[0];bpy.context.collection.objects.link(ref)
  bm=bmesh.new();bm.from_mesh(body.data)
  selected=[f for f in bm.faces if all(v.co.y>=85 and v.co.z<-40 for v in f.verts)]
  print('ACCERON_WING_REMOVED',len(selected),flush=True)
  bmesh.ops.delete(bm,geom=selected,context='FACES');bm.to_mesh(body.data);bm.free()
  wing=ref.copy();wing.data=ref.data.copy();bpy.context.collection.objects.link(wing);wing.name='acceron_grade3_correct_uv_wing';wing.hide_render=False;wing.hide_set(False)
  bm=bmesh.new();bm.from_mesh(wing.data);bmesh.ops.delete(bm,geom=[f for f in bm.faces if not all(v.co.y>=85 and v.co.z<-40 for v in f.verts)],context='FACES');bm.to_mesh(wing.data);bm.free()
  for m in wing.data.materials:
   import re
   w=int(re.search(r'rage_(\d+)',m.name).group(1));m['rage_word']=(w&~65535)+8*64+(w&63)
  bpy.data.objects.remove(ref,do_unlink=True)
 if name=='bayonet':
  # Rear lid has plain paint in the reference. Keep the UV island and colour
  # shading but move it off the nearby reflected rear-window/lettering strip.
  mesh=body.data
  for f in mesh.polygons:
   if car.surface(mesh.materials[f.material_index])==8 and all(mesh.vertices[i].co.z<-10 and mesh.vertices[i].co.y>=70 for i in f.vertices):
    for li in f.loop_indices:mesh.uv_layers.active.data[li].uv=(270/1254,1-940/1254)
 if name in ('hijack-rival','hijack-rival-alternate','acceron-rival'):
  mesh=body.data;mat=car.material(name+'_underbody',7,(.025,.03,.035),0);slot=len(mesh.materials);mesh.materials.append(mat);count=0
  colors=mesh.color_attributes.get('Color')
  for f in mesh.polygons:
   if car.surface(mesh.materials[f.material_index])==8 and all(mesh.vertices[i].co.y<=5 and mesh.vertices[i].co.z<-40 for i in f.vertices):
    f.material_index=slot;count+=1
    if colors:
     for li in f.loop_indices:colors.data[li].color=(.025,.03,.035,1)
  print('UNDERBODY',name,count,flush=True)
 if name=='ghepardo-rival':
  # A recessed continuous rear bulkhead closes the two unintended openings.
  g=car.Geometry();g.poly([(-82,3,-108.7),(82,3,-108.7),(82,51,-108.7),(-82,51,-108.7)],(.025,.075,.13))
  mat=car.material('Ghepardo recessed rear bulkhead',7,(.025,.075,.13),15)
  g.object('ghepardo_rear_bulkhead',[mat])
 parts=[o for o in bpy.data.objects if o.type=='MESH' and not o.hide_render and 'wheel' not in o.name and 'floor' not in o.name and 'reference' not in o.name]
 export(parts,name);print('EXPORTED',name,flush=True)
# Correct disc CLUTs for the class/course-specific red Esperanza, not the
# generic white-and-blue reference that was incorrectly bound to bank 94.
for slot in (0,1,2):
 im=bpy.data.images.load(str(out/f'esperanza94-source{slot}.png'),check_existing=False)
 im.scale(1024,1024);im.filepath_raw=str(out/f'esperanza94-{slot}.png');im.file_format='PNG';im.save()
