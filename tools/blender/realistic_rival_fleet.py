"""Author named CPU variants from their own source geometry and lamp tables.

Offline Blender authoring only. Exported assets remain candidates until native
review, class-specific binding checks, and compiled geometry checks are done.
"""
import argparse,json,re,sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
import realistic_cars as r
from mathutils import Matrix
from rival_lamps import lamp_definitions

parser=argparse.ArgumentParser()
parser.add_argument('--key',action='append',required=True)
parser.add_argument('--render',action='store_true')
parser.add_argument('--bank',type=int,choices=(88,94,96,102,112,128),help='Author a separate class alias; never overwrite the canonical mesh')
args=parser.parse_args(sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else [])
bpy=r.bpy;root=r.ROOT;bpy.context.preferences.filepaths.save_version=0
inventory=json.loads((root/'output/fleet-realism/source-inventory.json').read_text())
text=(root/'src/render/car_lamps.c').read_text()
report_path=r.OUT/'authoring-report.json';report=json.loads(report_path.read_text())

def closed_rival_cap(o,key):
    """Keep the source wing outline/supports, replace coincident cap sheets."""
    shape={'esperanza-rival':(113,93,-127,116,89,-97,(.015,.215)),
           'esperanza-rival-duplicate':(110,120,-138,112,116,-108,(.39,.1543)),
           'fatalita-rival':(90,78,-120,98,73,-79,(.39,.1543)),
           'ghepardo-rival':(142,95,-130,140,88,-79,(.42,.14))}.get(key)
    if shape is None:return []
    wr,yr,zr,wf,yf,zf,paint=shape;mesh=o.data
    min_y=70 if key=='fatalita-rival' else yf-.01
    selected=[p for p in mesh.polygons if r.surface(mesh.materials[p.material_index])==8
              and all(mesh.vertices[i].co.y>=min_y and mesh.vertices[i].co.z<-60 for i in p.vertices)]
    if not selected:raise RuntimeError(key+': missing wing cap')
    mat=mesh.materials[selected[0].material_index]
    field={tuple(sorted(tuple(mesh.vertices[i].co) for i in f.vertices)):
           {tuple(mesh.vertices[mesh.loops[li].vertex_index].co):mesh.corner_normals[li].vector.copy()
            for li in f.loop_indices} for f in mesh.polygons}
    bm=r.bmesh.new();bm.from_mesh(mesh);bm.faces.ensure_lookup_table()
    r.bmesh.ops.delete(bm,geom=[bm.faces[p.index] for p in selected],context='FACES')
    bm.to_mesh(mesh);bm.free();mesh.update()
    normals=[n.vector.copy() for n in mesh.corner_normals]
    for f in mesh.polygons:
        old=field[tuple(sorted(tuple(mesh.vertices[i].co) for i in f.vertices))]
        for li in f.loop_indices:normals[li]=old[tuple(mesh.vertices[mesh.loops[li].vertex_index].co)]
    mesh.normals_split_custom_set(normals)
    g=r.Geometry();top=[(-wr,yr,zr),(wr,yr,zr),(wf,yf,zf),(-wf,yf,zf)]
    bottom=[(x,y-1.2,z) for x,y,z in top]
    g.poly(top,(1,1,1));g.poly(list(reversed(bottom)),(1,1,1))
    for i in range(4):j=(i+1)%4;g.poly([top[i],bottom[i],bottom[j],top[j]],(1,1,1))
    cap=g.object(key+'_closed_cap',[mat])
    for uv in cap.data.uv_layers.active.data:uv.uv=paint
    if key=='ghepardo-rival':
        # Preserve the source wing's blue/white band instead of stretching
        # the fascia or replacing the livery with a constant paint sample.
        for face in cap.data.polygons:
            for li in face.loop_indices:
                p=cap.data.vertices[cap.data.loops[li].vertex_index].co
                t=max(0,min(1,(p.z-zr)/(zf-zr)))
                half=wr+(wf-wr)*t
                u=108-.5*t+p.x/half*(3.5-.5*t)
                cap.data.uv_layers.active.data[li].uv=(u/256,1-(216.5+7*t)/256)
    bm=r.bmesh.new();bm.from_mesh(cap.data)
    r.bmesh.ops.remove_doubles(bm,verts=list(bm.verts),dist=.00001)
    r.bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    if any(len(e.link_faces)!=2 for e in bm.edges):raise RuntimeError(key+': open wing cap')
    bm.to_mesh(cap.data);bm.free()
    print('CLOSED_RIVAL_CAP',key,len(selected),'faces replaced',flush=True)
    return [cap]

def smooth_rear_shading(o,key):
    """Keep vertical recess normals out of the adjacent upper deck."""
    if key!='istante-rival':return
    mesh=o.data;field={}
    def point(p):return tuple(round(c,4) for c in p)
    def group(f):
        if f.normal.y>.5:return 0
        if f.normal.x*f.center.x<-.5*abs(f.center.x):return 1
        return -1
    faces=[f for f in mesh.polygons
           if r.surface(mesh.materials[f.material_index])==8 and group(f)>=0]
    for face in faces:
        for vi in face.vertices:
            keypoint=(group(face),point(mesh.vertices[vi].co))
            field.setdefault(keypoint,r.Vector((0,0,0)))
            field[keypoint]+=face.normal*face.area
    normals=[n.vector.copy() for n in mesh.corner_normals];changed=0
    for face in faces:
        for li in face.loop_indices:
            p=mesh.vertices[mesh.loops[li].vertex_index].co
            if not (p.y>65 and -90<p.z<140 and 70<abs(p.x)<135):continue
            weight=min(1,(p.y-65)/5,(p.z+90)/10,(140-p.z)/10,
                       (abs(p.x)-70)/8,(135-abs(p.x))/8)
            normal=field[(group(face),point(p))].normalized()
            normals[li]=normals[li].lerp(normal,weight).normalized();changed+=1
    if not changed:raise RuntimeError('Missing Istante upper rear deck normals')
    mesh.normals_split_custom_set(normals)
    print('SMOOTH_REAR_SHADING',key,changed,'corners',flush=True)

for key in args.key:
    info=next((m for m in inventory if m['key']==key),None)
    if not info or key.startswith('compact'):raise RuntimeError('Unknown named rival '+key)
    meta=next(m for m in r.CAT if Path(m['body']['path']).stem==key)
    car=key.split('-')[0];bank=args.bank or meta['sourceBank'];part=meta['submesh']
    output_key=key if args.bank is None else key+'-bank'+str(bank)
    r.RIVAL_LAMP_PATCHES[car]=lamp_definitions(text,bank,part)
    bpy.ops.wm.open_mainfile(filepath=str(root/meta['body']['blend']))
    o=bpy.data.objects[meta['body']['object']];o.hide_set(False);o.hide_render=False
    if key=='ghepardo-rival':
        # Palette 18 encodes opaque gray side glazing in the disc atlas.
        # Its shared UV island is a lamp in other palettes. Treat the actual
        # canopy panels as glass before replacing imported opaque windows.
        changed=0
        for material in o.data.materials:
            w=r.word(material)
            if w%64==18 and r.surface(material)==2:
                material['rage_word']=(w&~65535)|64|18
                changed+=1
        if not changed:raise RuntimeError('Missing Ghepardo side glazing palette')
    glass=next(m['source'] for m in info['materials'] if m['surface']==1)
    mats={'glass':r.material('Laminated glass',6,(.6,.8,.85),glass),
          'interior':r.material('Cabin and seals',7,(.03,.04,.05),glass),
          'rubber':r.material('Rubber',9,(.022,.026,.031),0),
          'metal':r.material('Machined alloy',10,(.45,.47,.5),0)}
    # Mesh material IDs and body corrections belong to the source geometry;
    # the overridden lamp definitions above belong to the target class.
    parts=r.prepare_body(o,mats,car,meta['sourceBank'])
    smooth_rear_shading(o,key)
    parts.extend(closed_rival_cap(o,key))
    entry={'bodyTriangles':r.export(parts,r.OUT/(output_key+'-body.obj')),
           'source':meta['body']['blend'],'sourceKey':key,'targetBank':bank,'wheels':[],'farWheels':[],
           'reviewStatus':'candidate_pending_native_QA'}
    previews=[];frontpart=part+2
    front=next(w for w in meta['wheels'] if w['submesh']==frontpart)
    width=(front['originalBounds'][0][1]-front['originalBounds'][0][0])/2
    for w in meta['wheels']:
        slot=w['submesh'];bounds=w['originalBounds']
        centers=[(bounds[0][0]+bounds[0][1])/2] if slot==frontpart else [bounds[0][0]+width,bounds[0][1]-width]
        ob=r.wheel(key+'_wheel'+str(slot),w['radius'],width,centers,mats)
        path=output_key+'-wheel'+str(slot)+'.obj'
        entry['wheels'].append({'part':slot,'path':path,'triangles':r.export([ob],r.OUT/path)})
        ob.hide_render=True;ob.hide_set(True)
        for side in ([-1,1] if slot==frontpart else [1]):
            preview=ob.copy();preview.data=ob.data.copy();bpy.context.collection.objects.link(preview)
            if slot==frontpart:
                center=meta['frontWheelCenter']
                preview.matrix_world=r.ROT@Matrix.Translation((side*center[0],center[1],center[2]))@Matrix.Rotation(r.PI if side<0 else 0,4,'Y')
            preview.hide_render=False;preview.hide_set(False);previews.append(preview)
    r.RENDER=args.render;r.studio(car,parts,previews,output_key)
    report[output_key]=entry;report_path.write_text(json.dumps(report,indent=2)+'\n')
    print('AUTHORED_NAMED_RIVAL',output_key,entry['bodyTriangles'],flush=True)
