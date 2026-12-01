"""Offline Blender fixes for the rear fleet review, 2026-11-17.
Retains source UVs, body geometry outside wing faces and existing HD atlases.
"""
import bpy,bmesh,sys,math,json
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
import realistic_cars as car
root=car.ROOT;out=root/'output/rear-feedback';out.mkdir(exist_ok=True)
# Retail source wing face sets: preserve text/UV direction, never mirror UVs.
for name,source,indices in [('fatalita','fatalita-body',[11,12]),('fatalita-grade1','fatalita-grade1',[12,13]),('fatalita-grade2','fatalita-grade2',[12,13,14]),('squaldon','squaldon-body',[12])]:
 bpy.ops.wm.open_mainfile(filepath=str(root/'assets/cars/realistic'/f'{name}.blend'))
 body=next(o for o in bpy.data.objects if o.type=='MESH' and not o.hide_render and 'body' in o.name and 'wheel' not in o.name)
 with bpy.data.libraries.load(str(root/'assets/cars/rounded'/f'{source}.blend'),link=False) as (src,dst):
  dst.objects=[n for n in src.objects if 'retail_reference' in n]
 ref=dst.objects[0];bpy.context.collection.objects.link(ref)
 refmats=[ref.data.materials[i] for i in indices]
 # Resolve the same original words in the modern mesh, independent of index.
 def rawword(m):
  import re
  match=re.search(r'rage_(\d+)',m.name)
  return int(match.group(1)) if match else car.word(m)
 words={rawword(m)&~0x3c0 for m in refmats}
 remove=[f.index for f in body.data.polygons if rawword(body.data.materials[f.material_index])&~0x3c0 in words]
 # The final Fatalita upgrade had a separate replacement wing.
 for o in list(bpy.data.objects):
  if o!=body and ('clean_wing' in o.name or '_retail_profile_wing' in o.name):bpy.data.objects.remove(o,do_unlink=True)
 bm=bmesh.new();bm.from_mesh(body.data);bm.faces.ensure_lookup_table()
 bmesh.ops.delete(bm,geom=[bm.faces[i] for i in remove],context='FACES');bm.to_mesh(body.data);bm.free();body.data.update()
 wing=ref.copy();wing.data=ref.data.copy();bpy.context.collection.objects.link(wing);wing.name=name+'_retail_profile_wing';wing.hide_render=False;wing.hide_set(False)
 bm=bmesh.new();bm.from_mesh(wing.data)
 bmesh.ops.delete(bm,geom=[f for f in bm.faces if f.material_index not in indices],context='FACES')
 bmesh.ops.remove_doubles(bm,verts=list(bm.verts),dist=.00001);bm.normal_update();bm.to_mesh(wing.data);bm.free()
 for m in wing.data.materials:
  w=rawword(m);m['rage_word']=(w&~65535)+8*64+(w&63)
 # Keep the already authored source shell; give the one-sided Squaldon lip
 # real thickness instead of changing its profile or UV footprint.
 if name=='squaldon':
  mod=wing.modifiers.new('Closed trailing lip','SOLIDIFY');mod.thickness=1.2;mod.offset=-1;mod.use_rim=True
  bpy.context.view_layer.objects.active=wing;wing.select_set(True);bpy.ops.object.modifier_apply(modifier=mod.name)
 for f in wing.data.polygons:f.use_smooth=False
 parts=[o for o in bpy.data.objects if o.type=='MESH' and not o.hide_render and 'wheel' not in o.name and 'floor' not in o.name and 'reference' not in o.name]
 car.export(parts,root/'assets/cars/realistic'/f'{name}-body.obj')
 far=[o for o in parts if not any(x in o.name for x in ['cockpit','hardware','window_seals'])]
 lod=next((o for o in bpy.data.objects if 'cockpit_lod' in o.name),None)
 if lod:far.append(lod)
 car.export(far,root/'assets/cars/realistic'/f'{name}-body-lod.obj')
 bpy.data.objects.remove(ref,do_unlink=True)
 bpy.context.preferences.filepaths.save_version=0
 bpy.ops.wm.save_as_mainfile(filepath=str(root/'assets/cars/realistic'/f'{name}.blend'))
 print('WING_FIXED',name,len(remove),flush=True)

def load(path):
 im=bpy.data.images.load(str(path),check_existing=False);w,h=im.size;return im,w,h,list(im.pixels[:])
def idx(x,y,w,h):return ((h-1-y)*w+x)*4
base=root/'output/fleet-realism/pack-v31-complete/textures'
im,w,h,p=load(base/'6a51b7939e7306e00bb0fe720a267204d22e3cca368724f030f0f59e194871b3.webp')
for y in range(round(h*740/1254),round(h*910/1254)):
 for x in range(round(w*260/1254),round(w*785/1254)):
  i=idx(x,y,w,h);r,g,b=p[i:i+3]
  # Orange/copper hardware only; keep the surrounding paint and dark bores.
  if r>g*1.12 and g>b*1.20:
   lum=.2126*r+.7152*g+.0722*b
   t=min(1,max(0,(r-b)*4));target=lum*.42
   for c,v in enumerate((target*.90,target*.96,target)):
    p[i+c]=p[i+c]*(1-t)+v*t
im.pixels[:]=p;im.filepath_raw=str(out/'istante-atlas.png');im.file_format='PNG';im.save()
im,w,h,p=load(base/'34cc43a2bbcec05194fa28de0e474644c2848de4c51c2dd120dca200d24df4f9.webp')
# Remove the fake long dark reflection from the rear fender metal island.
for box in [(292,357,375,731),(570,467,610,743)]:
 x0,y0,x1,y1=[round(v*w/1254) for v in box]
 for y in range(y0,y1):
  for x in range(x0,x1):
   u=(x-x0)/(x1-x0);v=(y-y0)/(y1-y0)
   edge=min(1,u*12,(1-u)*12,v*12,(1-v)*12)
   shade=.42+.12*math.sin(u*math.pi)
   i=idx(x,y,w,h)
   for c in range(3):p[i+c]=p[i+c]*(1-edge)+shade*edge
# High-resolution, symmetric scrollwork on the rear hatch only.
# Retains the original ornamental motif without enlarging its pixel grid.
mask={}
def stroke(a,b,r=.8):
 x0,y0=a;x1,y1=b;dx=x1-x0;dy=y1-y0;den=dx*dx+dy*dy
 for y in range(math.floor(min(y0,y1)-r-1),math.ceil(max(y0,y1)+r+2)):
  for x in range(math.floor(min(x0,x1)-r-1),math.ceil(max(x0,x1)+r+2)):
   t=max(0,min(1,((x-x0)*dx+(y-y0)*dy)/den)) if den else 0
   cov=max(0,min(1,r+.5-math.hypot(x-x0-t*dx,y-y0-t*dy)))
   mask[x,y]=max(mask.get((x,y),0),cov)
for side in (-1,1):
 for vertical in (-1,1):
  cx=140+side*28;cy=235+vertical*40
  last=None
  for j in range(181):
   t=j/180;angle=t*math.pi*3.2;radius=12*(1-t)+1
   point=(cx+side*radius*math.cos(angle),cy+vertical*radius*math.sin(angle))
   if last:stroke(last,point,.75)
   last=point
  stroke((cx+side*13,cy),(cx+side*13,235),.7)
for side in (-1,1):
 stroke((140+side*41,235),(140+side*41,210),.65)
 stroke((140+side*41,235),(140+side*41,260),.65)
 for vert in (-1,1):
  stroke((140+side*28,235+vert*40),(140,235+vert*40),.7)
  stroke((140,235+vert*40),(140+side*5,235+vert*35),.7)
for (x,y),coverage in mask.items():
 i=idx(round(x*w/1254),round(y*h/1254),w,h)
 for c,target in enumerate((.43,.31,.10)):p[i+c]=p[i+c]*(1-coverage*.85)+target*coverage*.85
im.pixels[:]=p;im.filepath_raw=str(out/'bulshade-atlas.png');im.file_format='PNG';im.save()
print('REAR_TEXTURES_FIXED',flush=True)

# Hardware in the central exhaust panel must not inherit secondary paint.
import re
manifest=(root/'output/fleet-realism/pack-v31-complete/mod.toml').read_text()
paths=set(re.findall(r'"car\.(?:26|27)\.material\.\d+\.paintmask"\s*=\s*"([^"]+)"',manifest))
for path in paths:
 im,w,h,p=load(root/'output/fleet-realism/pack-v31-complete'/path)
 for y in range(round(h*740/1254),round(h*910/1254)):
  for x in range(round(w*260/1254),round(w*785/1254)):
   p[idx(x,y,w,h)+3]=0
 im.pixels[:]=p;im.filepath_raw=str(out/(Path(path).stem+'-mask.png'));im.file_format='PNG';im.save()
