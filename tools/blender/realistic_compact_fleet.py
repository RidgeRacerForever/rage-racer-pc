"""Offline Blender authoring of remaining compact rivals. Not a build dependency."""
import sys,json,re,argparse
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
import realistic_cars as r
from compact_finish import closed_wing, plain_hood
from mathutils import Matrix
from rival_lamps import lamp_definitions
bpy=r.bpy;root=r.ROOT
args=argparse.ArgumentParser();args.add_argument('--key');args.add_argument('--bank',type=int,choices=(88,94,96,102,112));args.add_argument('--render',action='store_true');options=args.parse_args(sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else [])
if options.bank is not None and not options.key:
 args.error('--bank requires --key: class aliases must be authored explicitly')
bpy.context.preferences.filepaths.save_version=0
inventory=json.loads((root/'output/fleet-realism/source-inventory.json').read_text())
lamps=(root/'src/render/car_lamps.c').read_text();report_path=r.OUT/'authoring-report.json';summary=json.loads(report_path.read_text())
for meta in r.CAT:
 key=Path(meta['body']['path']).stem
 if not key.startswith('compact') or (options.bank is None and key in ('compacta-rival-early','compactb-rival-early')):continue
 if options.key and key!=options.key:continue
 car=key.replace('-rival-','_');car=car.replace('_early','')
 info=next(m for m in inventory if m['key']==key);bank=options.bank or meta['sourceBank'];slot=meta['submesh']
 output_key=key if options.bank is None else key+'-bank'+str(bank)
 r.RIVAL_LAMP_PATCHES[car]=lamp_definitions(lamps,bank,slot)
 bpy.ops.wm.open_mainfile(filepath=str(root/meta['body']['blend']));o=bpy.data.objects[meta['body']['object']];o.hide_set(False);o.hide_render=False
 glass=next(m['source'] for m in info['materials'] if m['surface']==1)
 mats={'glass':r.material('Laminated glass',6,(.6,.8,.85),glass),'interior':r.material('Cabin and seals',7,(.03,.04,.05),glass),'rubber':r.material('Rubber',9,(.022,.026,.031),0),'metal':r.material('Machined alloy',10,(.45,.47,.5),0)}
 parts=r.prepare_body(o,mats,car,meta['sourceBank'])
 parts.extend(closed_wing(o,key))
 plain_hood(o,key)
 entry={'bodyTriangles':r.export(parts,r.OUT/(output_key+'-body.obj')),'source':meta['body']['blend'],'sourceKey':key,'targetBank':bank,'wheels':[],'farWheels':[]}
 previews=[];frontpart=slot+2;frontinfo=next(w for w in meta['wheels'] if w['submesh']==frontpart);width=(frontinfo['originalBounds'][0][1]-frontinfo['originalBounds'][0][0])/2
 for info in meta['wheels']:
  part=info['submesh'];bounds=info['originalBounds'];centers=[(bounds[0][0]+bounds[0][1])/2] if part==frontpart else [bounds[0][0]+width,bounds[0][1]-width]
  wh=r.wheel(key+'_wheel'+str(part),info['radius'],width,centers,mats)
  path=output_key+'-wheel'+str(part)+'.obj';entry['wheels'].append({'part':part,'path':path,'triangles':r.export([wh],r.OUT/path)})
  wh.hide_render=True;wh.hide_set(True)
  for side in ([-1,1] if part==frontpart else [1]):
   p=wh.copy();p.data=wh.data.copy();bpy.context.collection.objects.link(p)
   if part==frontpart:
    f=meta['frontWheelCenter'];p.matrix_world=r.ROT@Matrix.Translation((side*f[0],f[1],f[2]))@Matrix.Rotation(r.PI if side<0 else 0,4,'Y')
   p.hide_render=False;p.hide_set(False);previews.append(p)
 atlaspath=root/'output/fleet-realism/atlases'/key/'atlas-hd.png';entry['hdAtlasAuthored']=atlaspath.exists() and options.bank is None
 if atlaspath.exists() and options.bank is None:
  atlas=bpy.data.images.load(str(atlaspath))
  for ob in parts:
   for mat in ob.data.materials:
    if r.surface(mat) in (8,11) and mat.use_nodes:
     for n in mat.node_tree.nodes:
      if n.type=='TEX_IMAGE':n.image=atlas;n.interpolation='Linear'
 r.RENDER=options.render;r.studio(car,parts,previews,output_key);summary[output_key]=entry
 report_path.write_text(json.dumps(summary,indent=2)+'\n')
 print('AUTHORED_COMPACT',output_key,entry['bodyTriangles'],flush=True)
