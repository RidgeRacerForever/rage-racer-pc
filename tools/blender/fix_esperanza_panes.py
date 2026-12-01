"""Offline rebuild of Esperanza grade 2/3 glazing as planar convex panes."""
import bpy,sys,math
from pathlib import Path
from mathutils import Vector
from mathutils.geometry import convex_hull_2d
sys.path.insert(0,str(Path(__file__).resolve().parent));import realistic_cars as car
root=car.ROOT
for name in ['esperanza-grade1','esperanza-grade2']:
 bpy.ops.wm.open_mainfile(filepath=str(root/'assets/cars/realistic'/f'{name}.blend'))
 old=next(o for o in bpy.data.objects if 'curved_glazing' in o.name);material=old.data.materials[0]
 with bpy.data.libraries.load(str(root/'assets/cars/rounded'/f'{name}.blend'),link=False) as (src,dst):dst.objects=[s for s in src.objects if 'rounded_body' in s and 'reference' not in s]
 ref=dst.objects[0];bpy.context.collection.objects.link(ref);mesh=ref.data;groups={}
 for f in mesh.polygons:
  if car.surface(mesh.materials[f.material_index])!=1:continue
  n=f.normal;axis=0 if abs(n.x)>abs(n.z) else 2;key=(axis,1 if n[axis]>0 else -1)
  group=groups.setdefault(key,{'points':{},'normal':Vector()})
  group['normal']+=n*f.area
  for i in f.vertices:
   p=mesh.vertices[i].co.copy();group['points'][tuple(round(x,5) for x in p)]=p
 g=car.Geometry()
 for group in groups.values():
  points=list(group['points'].values());n=group['normal'].normalized();center=sum(points,Vector())/len(points)
  u=n.cross(Vector((0,1,0))).normalized();v=n.cross(u).normalized()
  projected=[Vector(((p-center).dot(u),(p-center).dot(v))) for p in points]
  hull=convex_hull_2d(projected)
  polygon=[center+u*projected[i].x+v*projected[i].y+n*.35 for i in hull]
  g.poly(polygon,(1,1,1))
 pane=g.object(name+'_clean_glazing',[material]);pane['runtime_single_surface']=True
 bpy.data.objects.remove(old,do_unlink=True);bpy.data.objects.remove(ref,do_unlink=True)
 parts=[o for o in bpy.data.objects if o.type=='MESH' and not o.hide_render and 'wheel' not in o.name and 'floor' not in o.name and 'reference' not in o.name]
 car.export(parts,root/'assets/cars/realistic'/f'{name}-body.obj')
 far=[o for o in parts if not any(s in o.name for s in ['cockpit','hardware','window_seals'])];lod=next((o for o in bpy.data.objects if 'cockpit_lod' in o.name),None)
 if lod:far.append(lod)
 car.export(far,root/'assets/cars/realistic'/f'{name}-body-lod.obj')
 bpy.context.preferences.filepaths.save_version=0;bpy.ops.wm.save_as_mainfile(filepath=str(root/'assets/cars/realistic'/f'{name}.blend'))
 print('CLEAN_PANES',name,len(groups),sum(len(f)-2 for f in g.f),flush=True)
