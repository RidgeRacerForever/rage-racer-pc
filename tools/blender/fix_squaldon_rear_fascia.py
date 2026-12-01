"""Offline material repair for the Squaldon panel above its rear lamp."""
import bpy,sys,json
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent));import realistic_cars as car
root=car.ROOT
bpy.ops.wm.open_mainfile(filepath=str(root/'assets/cars/realistic/squaldon.blend'))
body=next(o for o in bpy.data.objects if o.type=='MESH' and not o.hide_render and 'rounded_body' in o.name)
count=car.squaldon_rear_fascia(body);assert count==28,count
parts=[o for o in bpy.data.objects if o.type=='MESH' and not o.hide_render and 'wheel' not in o.name and 'floor' not in o.name.lower() and 'reference' not in o.name]
near=car.export(parts,root/'assets/cars/realistic/squaldon-body.obj');far=[o for o in parts if not any(s in o.name for s in ['cockpit','hardware','window_seals'])];lod=next((o for o in bpy.data.objects if 'cockpit_lod' in o.name),None)
if lod:far.append(lod)
far_count=car.export(far,root/'assets/cars/realistic/squaldon-body-lod.obj');bpy.context.preferences.filepaths.save_version=0;bpy.ops.wm.save_as_mainfile(filepath=str(root/'assets/cars/realistic/squaldon.blend'))
(root/'output/squaldon-rear-lip/authoring-audit.json').write_text(json.dumps({'changedFaces':count,'nearTriangles':near,'farTriangles':far_count,'positionsChanged':False},indent=2))
