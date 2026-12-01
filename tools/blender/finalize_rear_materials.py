"""Offline colour-correct exhaust hardware while preserving paint masks."""
import bpy,re,sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent));import realistic_cars as car
root=car.ROOT;out=root/'output/rear-feedback';base=root/'output/fleet-realism/pack-v31-complete'
im=bpy.data.images.load(str(base/'textures/6a51b7939e7306e00bb0fe720a267204d22e3cca368724f030f0f59e194871b3.webp'),check_existing=False);w,h=im.size;original=list(im.pixels[:]);p=original[:];regions=[(260,740,785,910),(1175,45,1254,595)]
def hardware(x,y):
 i=((h-1-y)*w+x)*4;r,g,b=original[i:i+3]
 return r>=g*.90 and g>b*1.1
for x0,y0,x1,y1 in regions:
 for y in range(y0,y1):
  for x in range(x0,x1):
   if hardware(x,y):
    i=((h-1-y)*w+x)*4;r,g,b=p[i:i+3];lum=(.2126*r+.7152*g+.0722*b)*.55;p[i:i+3]=[lum*.90,lum*.96,lum]
im.pixels[:]=p;im.filepath_raw=str(out/'istante-atlas.png');im.file_format='PNG';im.save()
manifest=(base/'mod.toml').read_text()
for path in set(re.findall(r'"car\.(?:26|27)\.material\.\d+\.paintmask"\s*=\s*"([^"]+)"',manifest)):
 im=bpy.data.images.load(str(base/path),check_existing=False);p=list(im.pixels[:])
 for x0,y0,x1,y1 in regions:
  for y in range(y0,y1):
   for x in range(x0,x1):
    if hardware(x,y):p[((h-1-y)*w+x)*4+3]=0
 im.pixels[:]=p;im.filepath_raw=str(out/(Path(path).stem+'-mask.png'));im.file_format='PNG';im.save()
# The Squaldon lip is black in the retail design; remove the atlas's fake
# cutouts from the rebuilt lip while retaining its exact profile and thickness.
bpy.ops.wm.open_mainfile(filepath=str(root/'assets/cars/realistic/squaldon.blend'))
wing=next(o for o in bpy.data.objects if '_retail_profile_wing' in o.name)
old=wing.data.materials[wing.data.polygons[0].material_index];source=car.word(old)&63
mat=car.material('Squaldon black rear lip',7,(.015,.018,.024),source);wing.data.materials.clear();wing.data.materials.append(mat)
col=wing.data.color_attributes.get('Color')
for f in wing.data.polygons:f.material_index=0
if col:
 for d in col.data:d.color=(.015,.018,.024,1)
parts=[o for o in bpy.data.objects if o.type=='MESH' and not o.hide_render and 'wheel' not in o.name and 'floor' not in o.name and 'reference' not in o.name]
car.export(parts,root/'assets/cars/realistic/squaldon-body.obj');far=[o for o in parts if not any(s in o.name for s in ['cockpit','hardware','window_seals'])];lod=next((o for o in bpy.data.objects if 'cockpit_lod' in o.name),None)
if lod:far.append(lod)
car.export(far,root/'assets/cars/realistic/squaldon-body-lod.obj');bpy.context.preferences.filepaths.save_version=0;bpy.ops.wm.save_as_mainfile(filepath=str(root/'assets/cars/realistic/squaldon.blend'))
