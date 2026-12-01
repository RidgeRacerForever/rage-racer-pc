"""Offline Blender repair: planar glass, complete Acceron G4 wing, Bayonet deck.
Game-derived authoring only; compiled native converters build the mod package.
"""
import bpy,bmesh,sys,re,json
from pathlib import Path
from mathutils import Vector
from mathutils.geometry import convex_hull_2d
sys.path.insert(0,str(Path(__file__).resolve().parent));import realistic_cars as car
root=car.ROOT;out=root/'output/acceron-glass-fix';out.mkdir(exist_ok=True);report=json.loads((out/'authoring-audit.json').read_text()) if '--textures-only' in sys.argv else []
for name,source in ([] if '--textures-only' in sys.argv else [('acceron','acceron-body'),('acceron-grade1','acceron-grade1'),('acceron-grade2','acceron-grade2'),('acceron-grade3','acceron-grade3'),('bayonet','bayonet-body')]):
 bpy.ops.wm.open_mainfile(filepath=str(root/'assets/cars/realistic'/f'{name}.blend'))
 old=next(o for o in bpy.data.objects if ('curved_glazing' in o.name or 'clean_glazing' in o.name) and not o.hide_render);material=old.data.materials[0]
 with bpy.data.libraries.load(str(root/'assets/cars/rounded'/f'{source}.blend'),link=False) as (src,dst):dst.objects=[s for s in src.objects if 'rounded_body' in s and 'reference' not in s]
 ref=dst.objects[0];bpy.context.collection.objects.link(ref);mesh=ref.data;groups={}
 for f in mesh.polygons:
  if car.surface(mesh.materials[f.material_index])!=1:continue
  n=f.normal;axis=0 if abs(n.x)>abs(n.z) else 2;key=(axis,1 if n[axis]>0 else -1)
  group=groups.setdefault(key,{'points':{},'normal':Vector()});group['normal']+=n*f.area
  for i in f.vertices:
   p=mesh.vertices[i].co.copy();group['points'][tuple(round(x,5) for x in p)]=p
 assert len(groups)==4,(name,len(groups))
 g=car.Geometry()
 for group in groups.values():
  points=list(group['points'].values());n=group['normal'].normalized();center=sum(points,Vector())/len(points)
  if n.y<0:n=-n
  u=n.cross(Vector((0,1,0))).normalized();v=n.cross(u).normalized();projected=[Vector(((p-center).dot(u),(p-center).dot(v))) for p in points]
  hull=convex_hull_2d(projected);polygon=[center+u*projected[i].x+v*projected[i].y+n*.35 for i in hull]
  assert len(polygon)>=3
  if (polygon[1]-polygon[0]).cross(polygon[2]-polygon[0]).dot(n)<0:polygon.reverse()
  g.poly(polygon,(1,1,1))
 pane=g.object(name+'_clean_glazing',[material]);pane['runtime_single_surface']=True
 # Open disconnected panes have no closed volume to orient BMesh normals.
 # Every sloped vehicle pane faces upward/outward, never into the cabin.
 bm=bmesh.new();bm.from_mesh(pane.data);bm.normal_update()
 for f in bm.faces:
  if f.normal.y<0:f.normal_flip()
 bm.normal_update();bm.to_mesh(pane.data);bm.free();pane.data.update()
 assert all(f.normal.y>0 for f in pane.data.polygons)
 for f in pane.data.polygons:f.use_smooth=False
 bpy.data.objects.remove(old,do_unlink=True);bpy.data.objects.remove(ref,do_unlink=True)
 wing_faces=0
 if name=='acceron-grade3':
  # A height cut through subdivided modern faces did not select complete retail
  # quads, leaving a serrated edge and an empty replacement. Use source face IDs.
  for o in list(bpy.data.objects):
   if 'correct_uv_wing' in o.name or 'complete_retail_wing' in o.name:bpy.data.objects.remove(o,do_unlink=True)
  body=next(o for o in bpy.data.objects if o.type=='MESH' and not o.hide_render and 'rounded_body' in o.name)
  with bpy.data.libraries.load(str(root/'assets/cars/rounded/acceron-grade3.blend'),link=False) as (src,dst):dst.objects=[s for s in src.objects if 'retail_reference' in s]
  retail=dst.objects[0];bpy.context.collection.objects.link(retail);indices={10,11,12}
  def raw(m):
   match=re.search(r'rage_(\d+)',m.name);return int(match.group(1)) if match else car.word(m)
  words={raw(retail.data.materials[i])&~0x3c0 for i in indices}
  bm=bmesh.new();bm.from_mesh(body.data);remove=[f for f in bm.faces if raw(body.data.materials[f.material_index])&~0x3c0 in words];removed=len(remove)
  bmesh.ops.delete(bm,geom=remove,context='FACES');bm.to_mesh(body.data);bm.free()
  wing=retail.copy();wing.data=retail.data.copy();bpy.context.collection.objects.link(wing);wing.name='acceron_grade3_complete_retail_wing';wing.hide_render=False;wing.hide_set(False)
  bm=bmesh.new();bm.from_mesh(wing.data);bmesh.ops.delete(bm,geom=[f for f in bm.faces if f.material_index not in indices],context='FACES');bmesh.ops.remove_doubles(bm,verts=list(bm.verts),dist=.00001);bm.to_mesh(wing.data);bm.free()
  wing_faces=len(wing.data.polygons);assert wing_faces==22,(wing_faces,removed)
  for m in wing.data.materials:
   w=raw(m);m['rage_word']=(w&~65535)+8*64+(w&63)
  for f in wing.data.polygons:f.use_smooth=False
  bpy.data.objects.remove(retail,do_unlink=True)
 parts=[o for o in bpy.data.objects if o.type=='MESH' and not o.hide_render and 'wheel' not in o.name and 'floor' not in o.name.lower() and 'reference' not in o.name]
 near=car.export(parts,root/'assets/cars/realistic'/f'{name}-body.obj')
 far=[o for o in parts if not any(s in o.name for s in ['cockpit','hardware','window_seals'])];lod=next((o for o in bpy.data.objects if 'cockpit_lod' in o.name),None)
 if lod:far.append(lod)
 far_count=car.export(far,root/'assets/cars/realistic'/f'{name}-body-lod.obj')
 bpy.context.preferences.filepaths.save_version=0;bpy.ops.wm.save_as_mainfile(filepath=str(root/'assets/cars/realistic'/f'{name}.blend'))
 report.append({'name':name,'panes':len(groups),'glass_triangles':sum(len(f)-2 for f in g.f),'wing_source_faces':wing_faces,'near_triangles':near,'far_triangles':far_count});print('REPAIRED',report[-1],flush=True)
# Bayonet's generated engine lid invented chrome outlines, hinges and a filler
# cap. Retain the original two groups of three dark vents in plain painted metal.
base=root/'output/fleet-realism/pack-v32-complete';atlas='textures/f55d23e5ccae320e92f2e47accbb37f8204c857294e4b2c3bc87c31af47b7915.webp'
im=bpy.data.images.load(str(base/atlas),check_existing=False);w,h=im.size;p=list(im.pixels[:]);original=p[:]
def idx(x,y):return ((h-1-y)*w+x)*4
paint=original[idx(250,900):idx(250,900)+3]
for y in range(780,985):
 for x in range(470,860):
  i=idx(x,y);shade=1-.07*(y-780)/205;p[i:i+3]=[v*shade for v in paint]
for x0 in (532,696):
 for y0 in (819,843,867):
  for y in range(y0,y0+10):
   for x in range(x0,x0+66):
    i=idx(x,y);p[i:i+3]=[.006,.008,.010] if y>y0 else [.025,.032,.04]
im.pixels[:]=p;im.filepath_raw=str(out/'bayonet-atlas.png');im.file_format='PNG';im.save()
manifest=(base/'mod.toml').read_text();paths=set(re.findall(r'"car\.18\.material\.\d+\.paintmask"\s*=\s*"([^"]+)"',manifest))
for path in paths:
 im=bpy.data.images.load(str(base/path),check_existing=False);p=list(im.pixels[:]);sample=p[idx(250,900):idx(250,900)+4]
 for y in range(780,985):
  for x in range(470,860):p[idx(x,y):idx(x,y)+4]=sample
 for x0 in (532,696):
  for y0 in (819,843,867):
   for y in range(y0,y0+10):
    for x in range(x0,x0+66):p[idx(x,y)+3]=0
 im.pixels[:]=p;im.filepath_raw=str(out/(Path(path).stem+'-mask.png'));im.file_format='PNG';im.save()
(out/'authoring-audit.json').write_text(json.dumps(report,indent=2))
