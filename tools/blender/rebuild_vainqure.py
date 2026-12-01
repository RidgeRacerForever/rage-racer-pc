"""Offline Blender rebuild from rounded disc-derived source, 2026-11-17.
No runtime/import dependency. Textures are imported from the user's disc.
"""
import bpy,bmesh,sys,math
from pathlib import Path
from mathutils import Vector
sys.path.insert(0,str(Path(__file__).resolve().parent))
import realistic_cars as car
root=car.ROOT
bpy.ops.wm.open_mainfile(filepath=str(root/'assets/cars/rounded/vainqure-body.blend'))
o=bpy.data.objects['vainqure_body_rounded_body.001'];o.hide_render=False;o.hide_set(False)
# Preserve the rounded source rather than dissolving its curved rear panels.
car.clean_vainqure_panels=lambda mesh:None
car.smooth_vainqure_panels=lambda mesh:None
# The new model retains the original lens UVs and atlas. No HD-region clipping.
car.modeled_lamps=lambda *args:[]
mats={'glass':car.material('Vainqure tinted canopy',6,(.6,.8,.85)), 'interior':car.material('Vainqure cabin',7,(.03,.04,.05)), 'rubber':car.material('Rubber',9,(.022,.026,.031),0), 'metal':car.material('Exhaust steel',10,(.24,.25,.27),1)}
parts=car.prepare_body(o,mats,'vainqure',None)
# Use connected-position face averages, never the old 28-unit neighbourhood
# smoothing that blended unrelated rear panels and produced blotchy normals.
mesh=o.data;mesh.update();groups={}
for f in mesh.polygons:
 if car.surface(mesh.materials[f.material_index]) not in (2,8):continue
 f.use_smooth=True
 for li in f.loop_indices:
  p=mesh.vertices[mesh.loops[li].vertex_index].co
  groups.setdefault(tuple(round(x,4) for x in p),[]).append(f)
normals=[n.vector.copy() for n in mesh.corner_normals]
for f in mesh.polygons:
 if car.surface(mesh.materials[f.material_index]) not in (2,8):continue
 for li in f.loop_indices:
  p=mesh.vertices[mesh.loops[li].vertex_index].co;n=Vector()
  for q in groups[tuple(round(x,4) for x in p)]:
   if q.normal.dot(f.normal)>.6:n+=q.normal*q.area
  if n.length_squared>1e-12:normals[li]=n.normalized()
mesh.normals_split_custom_set(normals)
# The original centre panel contains two exhausts. Model the open bores,
# including the return wall, instead of painting a rectangular metal badge.
g=car.Geometry()
for x in (-11,11):
 g.tube((x,23,-85),(x,23,-96),7.6,(.24,.25,.27),n=24,capped=False)
 # Annular lip and inner wall; the dark bore is recessed behind the lip.
 for i in range(24):
  a=i*2*math.pi/24;b=(i+1)*2*math.pi/24
  g.poly([(x+r*math.cos(t),23+r*math.sin(t),-96) for r,t in [(7.6,a),(7.6,b),(5.6,b),(5.6,a)]],(.40,.42,.44))
 g.tube((x,23,-96),(x,23,-83),5.6,(.045,.049,.055),n=24,capped=False)
exhaust=g.object('vainqure_twin_exhaust',[mats['metal']],True);parts.append(exhaust)
# Physical coloured rear lenses retain the disc's red/amber hierarchy even
# when the engine's palette lighting is inactive in menus.
lensmat=car.material('Vainqure rear coloured lenses',7,(1,1,1),2)
for side in (-1,1):
 for upper in (True,False):
  lens=car.Geometry();x=side*104.75;y=43.54 if upper else 25.0;z=-81 if upper else -85
  color=(.58,.006,.003) if upper else (.65,.16,.006)
  for i in range(32):
   a=i*2*math.pi/32;b=(i+1)*2*math.pi/32
   lens.poly([(x,y,z-1.2),(x+6.4*math.cos(a),y+5.9*math.sin(a),z),
              (x+6.4*math.cos(b),y+5.9*math.sin(b),z)],color)
  ob=lens.object('vainqure_rear_'+('red' if upper else 'amber')+str(side),[lensmat],True)
  for uv in ob.data.uv_layers.active.data:uv.uv=(77/256,1-225/256) if upper else (.5,.5)
  parts.append(ob)

car.export(parts,root/'assets/cars/realistic/vainqure-body.obj')
far=[p for p in parts if not any(s in p.name for s in ['cockpit','hardware','window_seals'])]
dark=car.Geometry();dark.box((0,45,219.5),(100,25,121),(.018,.023,.03));far.append(dark.object('vainqure_cockpit_lod',[mats['interior']]))
car.export(far,root/'assets/cars/realistic/vainqure-body-lod.obj')
for p in far:
 if p not in parts:p.hide_render=True
# Retain only the rebuilt source assembly and the hidden disc reference.
for ob in list(bpy.data.objects):
 if ob.type=='MESH' and ob not in parts and ob.name!='vainqure_body_retail_reference':ob.hide_render=True;ob.hide_set(True)
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(root/'assets/cars/realistic/vainqure.blend'))
print('VAINQURE_REBUILD_COMPLETE',flush=True)
