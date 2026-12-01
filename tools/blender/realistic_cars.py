"""Blender-only asset authoring, explicitly approved 2026-11-14.
Run: Blender --background --threads 4 --python tools/blender/realistic_cars.py
Runtime/import/build/tests do not invoke this script. Outputs remain reworked.
"""
import bpy, bmesh, math, json, re, hashlib, sys, argparse
from pathlib import Path
from mathutils import Vector, Matrix
from mathutils.bvhtree import BVHTree
from mathutils.geometry import barycentric_transform, closest_point_on_tri
ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT/'assets/cars/realistic'
EVIDENCE = ROOT/'build/car-realism'
ROT = Matrix.Rotation(math.pi/2,4,'X')
INV = ROT.inverted()
CAT = json.loads((ROOT/'assets/cars/rounded/catalog.json').read_text())['models']
PI = math.pi
RENDER = True
# Offline rival authoring supplies per-bank physical/UV lens definitions.
RIVAL_LAMP_PATCHES = {}

def word(m):
    return int(m['rage_word']) if 'rage_word' in m else int(re.search(r'rage_(\d+)',m.name).group(1))
def surface(m): return (word(m)&65535)//64

def material(name, kind, color, source=1):
    m=bpy.data.materials.new(name);m['rage_word']=0x20ec0000+kind*64+source
    m.use_nodes=True
    p=m.node_tree.nodes.get('Principled BSDF')
    p.inputs['Base Color'].default_value=(*color,1)
    p.inputs['Roughness'].default_value={3:.9,4:.23,6:.06,7:.86,9:.95,10:.24}.get(kind,.32)
    p.inputs['Metallic'].default_value=.8 if kind in (4,10) else 0
    vc=m.node_tree.nodes.new('ShaderNodeVertexColor');vc.layer_name='Color'
    if kind!=6:m.node_tree.links.new(vc.outputs['Color'],p.inputs['Base Color'])
    if kind==6:
        p.inputs['Transmission Weight'].default_value=1
        p.inputs['IOR'].default_value=1.5
        p.inputs['Base Color'].default_value=(.96,.98,1,1) if source==6 else (.72,.86,.89,1)
    return m

class Geometry:
    def __init__(self):self.v=[];self.f=[];self.c=[];self.mi=[]
    def poly(self,points,color,mat=0):
        start=len(self.v);self.v.extend([tuple(p) for p in points]);self.c.extend([(*color,1)]*len(points));self.f.append(tuple(range(start,len(self.v))));self.mi.append(mat)
    def box(self,center,size,color,mat=0):
        x,y,z=center;a,b,c=[s*.5 for s in size]
        p=[(x+i*a,y+j*b,z+k*c) for i,j,k in [(-1,-1,-1),(1,-1,-1),(1,1,-1),(-1,1,-1),(-1,-1,1),(1,-1,1),(1,1,1),(-1,1,1)]]
        for f in [(0,3,2,1),(4,5,6,7),(0,1,5,4),(3,7,6,2),(0,4,7,3),(1,2,6,5)]:self.poly([p[i] for i in f],color,mat)
    def tube(self,a,b,r,color,mat=0,n=10,capped=True):
        a,b=Vector(a),Vector(b);d=(b-a).normalized();u=d.cross(Vector((0,1,0)))
        if u.length<.1:u=d.cross(Vector((1,0,0)))
        u.normalize();v=d.cross(u).normalized()
        rings=[[q+r*(u*math.cos(2*PI*i/n)+v*math.sin(2*PI*i/n)) for i in range(n)] for q in [a,b]]
        for i in range(n):j=(i+1)%n;self.poly([rings[0][i],rings[0][j],rings[1][j],rings[1][i]],color,mat)
        if capped:
            self.poly(list(reversed(rings[0])),color,mat);self.poly(rings[1],color,mat)
    def ring(self,c,r,t,color,mat=0,segments=32,axis='X',cross=4):
        c=Vector(c)
        def point(a,b):
            q=((r+t*math.cos(b))*math.cos(a),(r+t*math.cos(b))*math.sin(a),t*math.sin(b))
            return c+Vector((q[2],q[0],q[1]) if axis=='X' else q)
        for i in range(segments):
            for j in range(cross):
                a,b=2*PI*i/segments,2*PI*j/cross;da,db=2*PI/segments,2*PI/cross
                self.poly([point(a,b),point(a+da,b),point(a+da,b+db),point(a,b+db)],color,mat)
    def object(self,name,mats,smooth=False):
        mesh=bpy.data.meshes.new(name);mesh.from_pydata(self.v,[],self.f);mesh.update()
        for m in mats:mesh.materials.append(m)
        col=mesh.color_attributes.new(name='Color',type='FLOAT_COLOR',domain='POINT')
        for i,c in enumerate(self.c):col.data[i].color=c
        for p,mi in zip(mesh.polygons,self.mi):p.material_index=mi;p.use_smooth=smooth
        values=list(self.c);mesh.color_attributes.remove(col)
        col=mesh.color_attributes.new(name='Color',type='FLOAT_COLOR',domain='CORNER')
        for loop in mesh.loops:col.data[loop.index].color=values[loop.vertex_index]
        uv=mesh.uv_layers.new(name='UVMap')
        for d in uv.data:d.uv=(.5,.5)
        bm=bmesh.new();bm.from_mesh(mesh);bmesh.ops.remove_doubles(bm,verts=list(bm.verts),dist=.00001)
        bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
        bm.normal_update()
        for e in bm.edges:
            if len(e.link_faces)==2:e.smooth=e.calc_face_angle()<.65
        bm.to_mesh(mesh);bm.free();mesh.update()
        ob=bpy.data.objects.new(name,mesh);bpy.context.collection.objects.link(ob);ob.matrix_world=ROT
        return ob

def bevel(o,width=.8,segments=1):
    bpy.ops.object.select_all(action='DESELECT');o.select_set(True);bpy.context.view_layer.objects.active=o
    mod=o.modifiers.new('Manufactured edge radii','BEVEL');mod.width=width;mod.segments=segments;mod.limit_method='ANGLE';mod.angle_limit=.45
    bpy.ops.object.modifier_apply(modifier=mod.name)
    # Large faces remain planar; bevel bands carry the smoothly changing normal.
    mod=o.modifiers.new('Panel normals','WEIGHTED_NORMAL');mod.keep_sharp=True;mod.weight=50
    bpy.ops.object.modifier_apply(modifier=mod.name)

def paint_pegase_fenders(o,bank=None):
    """Use a plain body-paint texel, retaining the game's paint-mask mapping."""
    mesh=o.data
    rival=bank==112
    paint_source,fender_source=(13,15) if rival else (4,5)
    paint=next(i for i,m in enumerate(mesh.materials) if (word(m)&63)==paint_source and surface(m)==8)
    m=mesh.materials[paint]
    image=next(n.image for n in m.node_tree.nodes if n.type=='TEX_IMAGE' and n.image)
    width,height=image.size;pixels=list(image.pixels)
    candidates=[]
    for y in range(2,height-2):
        for x in range(2,width-2):
            p=(y*width+x)*4;r,g,b,a=pixels[p:p+4]
            body_color=(r>.15 and r>g*2 and r>b*2) if rival else (r>.35 and g>.26 and b<min(r,g)*.45 and abs(r-g)<.35)
            if a>.99 and body_color:
                # Avoid boundary texels and labels, including filtered samples.
                patch=[pixels[((y+dy)*width+x+dx)*4:((y+dy)*width+x+dx)*4+3] for dy in [-1,0,1] for dx in [-1,0,1]]
                if max(max(abs(c[k]-[r,g,b][k]) for k in range(3)) for c in patch)<.035:
                    candidates.append((abs(x-width*.5)+abs(y-height*.5),x,y))
    if not candidates:raise RuntimeError('No stable body-paint texel found')
    _,x,y=min(candidates);uv=((x+.5)/width,(y+.5)/height)
    color=mesh.color_attributes.get('Color');changed=0
    for p in mesh.polygons:
        center=sum((mesh.vertices[i].co for i in p.vertices),Vector())/len(p.vertices)
        if (word(mesh.materials[p.material_index])&63)==fender_source and abs(center.x)>76 and center.z>220:
            p.material_index=paint;changed+=1
            for li in p.loop_indices:
                mesh.uv_layers.active.data[li].uv=uv
                if color:color.data[li if color.domain=='CORNER' else mesh.loops[li].vertex_index].color=(1,1,1,1)
    if changed<20:raise RuntimeError('Front fender paint selection missed geometry')
    # Replace the cut-up old cap with one closed, continuously painted wing.
    # The original inner closure rose through portions of that cap.
    profile=[(223,-1,1),(240,10,10),(260,26,16),(280,37,18),(300,44,19),
             (320,46,19),(344,46,19),(360,42,19),(376,30,16),(387,12,1)]
    def wing(z,axis):
        j=next((i for i in range(len(profile)-1) if z<=profile[i+1][0]),len(profile)-2)
        left,right=profile[j],profile[j+1];span=right[0]-left[0];t=(z-left[0])/span
        before=profile[max(0,j-1)];after=profile[min(len(profile)-1,j+2)]
        a=(right[axis]-before[axis])/(right[0]-before[0])*span
        b=(after[axis]-left[axis])/(after[0]-left[0])*span
        return (2*t**3-3*t*t+1)*left[axis]+(t**3-2*t*t+t)*a+(-2*t**3+3*t*t)*right[axis]+(t**3-t*t)*b
    bm=bmesh.new();bm.from_mesh(mesh)
    remove=[]
    for f in bm.faces:
        c=f.calc_center_median()
        if f.material_index==paint and abs(c.x)>76 and c.z>220:remove.append(f)
    bmesh.ops.delete(bm,geom=remove,context='FACES')
    liner={v for f in bm.faces if (word(mesh.materials[f.material_index])&65535)==65535 for v in f.verts}
    for v in liner:
        if abs(v.co.x)>85 and 280<v.co.z<387 and v.co.y>0:
            v.co.y=min(v.co.y,wing(v.co.z,1)-4)
    bm.to_mesh(mesh);bm.free();mesh.update()
    g=Geometry();sections=24;cross=[-1,-.86,0,.86,1]
    rings=[]
    for i in range(sections+1):
        z=223+(387-223)*i/sections;y=wing(z,1);w=wing(z,2)
        rings.append([(108+u*w,y-1.2*u**4,z) for u in cross])
    for i in range(sections):
        for j in range(len(cross)-1):
            p=[rings[i][j],rings[i+1][j],rings[i+1][j+1],rings[i][j+1]]
            g.poly(p,(1,1,1));g.poly([(x,y-1.4,z) for x,y,z in reversed(p)],(1,1,1))
        for j in [0,len(cross)-1]:
            a,b=rings[i][j],rings[i+1][j]
            g.poly([a,(a[0],a[1]-1.4,a[2]),(b[0],b[1]-1.4,b[2]),b],(1,1,1))
    for ring in [rings[0],rings[-1]]:g.poly(ring+[(x,y-1.4,z) for x,y,z in reversed(ring)],(1,1,1))
    fenders=g.object('pegase_continuous_front_fenders',[m],True)
    for d in fenders.data.uv_layers.active.data:d.uv=uv
    print('PEGASE_PAINTED_FENDERS',changed,'paint_source=',paint_source,'uv=',uv,flush=True)
    return fenders

def symmetric_exterior(o,project_uv=False,upgrade=False,continuous_uv=False):
    """Mirror native +X geometry, preserving original opposite-side livery UVs."""
    original=o.data.copy();original.calc_loop_triangles()
    tris=list(original.loop_triangles)
    groups={}
    for tri in tris:groups.setdefault(surface(original.materials[tri.material_index]),[]).append(tri)
    trees={kind:BVHTree.FromPolygons([v.co for v in original.vertices],[t.vertices for t in group],all_triangles=True) for kind,group in groups.items()}
    material_groups={}
    for tri in tris:material_groups.setdefault(tri.material_index,[]).append(tri)
    material_trees={i:BVHTree.FromPolygons([v.co for v in original.vertices],[t.vertices for t in group],all_triangles=True) for i,group in material_groups.items()}
    bm=bmesh.new();bm.from_mesh(o.data)
    if upgrade:
        # Tessellate reduced pane ngons before mirroring. Independent ngon
        # tessellation otherwise drops different collinear vertices per side.
        bmesh.ops.triangulate(bm,faces=list(bm.faces))
    bmesh.ops.bisect_plane(bm,geom=list(bm.verts)+list(bm.edges)+list(bm.faces),dist=.00001,
        plane_co=(0,0,0),plane_no=(1,0,0),clear_inner=True,clear_outer=False)
    if any(v.co.x<-.0001 for v in bm.verts):raise RuntimeError('Symmetry retained the wrong half')
    for v in bm.verts:
        if abs(v.co.x)<.0001:v.co.x=0
    bm.to_mesh(o.data);bm.free()
    bpy.ops.object.select_all(action='DESELECT');o.select_set(True);bpy.context.view_layer.objects.active=o
    mod=o.modifiers.new('Exact bilateral exterior','MIRROR');mod.use_clip=True;mod.use_mirror_merge=True;mod.merge_threshold=.0001
    while o.modifiers.find(mod.name)>0:bpy.ops.object.modifier_move_up(modifier=mod.name)
    bpy.ops.object.modifier_apply(modifier=mod.name)
    if project_uv:
        mesh=o.data;uv=mesh.uv_layers.active;old_uv=original.uv_layers.active
        col=mesh.color_attributes.get('Color');old_col=original.color_attributes.get('Color')
        for p in mesh.polygons:
            if p.center.x>=-.00001:continue
            center=sum((mesh.vertices[i].co for i in p.vertices),Vector())/len(p.vertices)
            kind=surface(mesh.materials[p.material_index])
            wanted=word(mesh.materials[p.material_index]);source=wanted&63
            if source in (7,8):wanted=(wanted&~63)+(15-source)
            match=next((i for i,m in enumerate(original.materials) if word(m)==wanted),None)
            # Grade-specific atlases assign other panels to slots 7/8. Find
            # the actual opposite-side source face instead of swapping the
            # base car's side-panel identities into an upgraded headlamp.
            if upgrade:match=None
            if match in material_trees:
                near=material_trees[match].find_nearest(center);tri=material_groups[match][near[2]]
            else:
                near=trees[kind].find_nearest(center)
                if near[2] is None:raise RuntimeError('Missing original livery projection')
                tri=groups[kind][near[2]]
            p.material_index=tri.material_index
            coords=[original.vertices[i].co for i in tri.vertices]
            tex=[Vector((*old_uv.data[x].uv,0)) for x in tri.loops]
            for li in p.loop_indices:
                point=mesh.vertices[mesh.loops[li].vertex_index].co
                if continuous_uv:
                    # These CPU side panels have different triangulations
                    # on the two sides. Extrapolating one source triangle per
                    # destination face tears lettering at shared vertices.
                    # Sample the same original material at each corner so
                    # adjacent faces agree without mirroring the lettering.
                    hit=material_trees[p.material_index].find_nearest(point)
                    tri=material_groups[p.material_index][hit[2]]
                    coords=[original.vertices[i].co for i in tri.vertices]
                    tex=[Vector((*old_uv.data[x].uv,0)) for x in tri.loops]
                    point=hit[0]
                # Affine UVs continue across a split coplanar quad. Clamping
                # to one old triangle collapses the other half of its label.
                at=point
                uv.data[li].uv=barycentric_transform(at,*coords,*tex).xy
                if col and old_col:
                    colors=[old_col.data[x if old_col.domain=='CORNER' else original.loops[x].vertex_index].color for x in tri.loops]
                    rgb=barycentric_transform(at,*coords,*[Vector(c[:3]) for c in colors])
                    col.data[li if col.domain=='CORNER' else mesh.loops[li].vertex_index].color=(*rgb,1)
    bpy.data.meshes.remove(original)

def shaped_cockpit(car,mats):
    """Open floor/door surfaces and continuous seat shells, not stacked boxes."""
    half,front,rear={'pegase':(52,122,0),'esperanza':(92,254,-26),'erriso':(77,220,-12),'abeille':(93,253,2),'vainqure':(54,284,155),'fatalita':(80,244,30),'ghepardo':(40,330,230),'istante':(93,314,140),'bulshade':(75,210,-25),'squaldon':(90,315,110),'hijack':(105,310,142),'bayonet':(85,194,21),'acceron':(98,267,-27),'compacta':(82,277,10),'compactb':(82,277,10),'compactc':(82,277,10),'compacta_middle':(102,260,1),'compactb_middle':(102,260,1),'compactc_middle':(102,260,1),'compacta_late':(102,260,1),'compactb_late':(102,260,1),'compactc_late':(102,260,1)}[car]
    mid=(front+rear)*.5;small=car in ('pegase','vainqure');single=car in ('vainqure','ghepardo');g=Geometry()
    g.poly([(-half,34,rear),(half,34,rear),(half,34,front),(-half,34,front)],(.018,.022,.027))
    # Dashboard fascia and crowned upper pad; unseen bottom faces are absent.
    for y0,z0,y1,z1 in [(47,front-30,62,front-28),(62,front-28,70,front-15),(70,front-15,66,front)]:
        g.poly([(-half,y0,z0),(half,y0,z0),(half,y1,z1),(-half,y1,z1)],(.025,.031,.039))
    for side in [-1,1]:
        g.poly([(side*half,35,rear),(side*half,35,front-22),(side*(half-3),69,front-25),(side*(half-3),69,rear)],(.035,.042,.052))
        if single and side==1:continue
        x=0 if single else side*(27 if small else 43)
        w=44 if single else 34 if small else 46
        # Rounded octagonal sections follow one continuous cushion/back shell.
        path=[(mid+17,43,w*.92,4),(mid+8,43,w,6),(mid-16,42,w,6),
              (mid-27,48,w*.97,5),(mid-32,68,w*.94,4),(mid-36,88,w*.90,4),(mid-35,94,w*.82,2.5)]
        rings=[]
        outline=[(-.85,-1),(.85,-1),(1,-.4),(1,.55),(.83,1),(-.83,1),(-1,.55),(-1,-.4)]
        for j,(z,y,width,thickness) in enumerate(path):
            before=path[max(0,j-1)];after=path[min(len(path)-1,j+1)]
            tangent=Vector((0,after[1]-before[1],after[0]-before[0])).normalized();normal=Vector((1,0,0)).cross(tangent).normalized()
            rings.append([Vector((x+u*width*.5,y,z))+normal*(v*thickness) for u,v in outline])
        for j in range(len(rings)-1):
            for k in range(8):g.poly([rings[j][k],rings[j][(k+1)%8],rings[j+1][(k+1)%8],rings[j+1][k]],(.045,.053,.067))
        g.poly(list(reversed(rings[0])),(.03,.036,.045));g.poly(rings[-1],(.03,.036,.045))
        # Headrest is visually separate, not merged into touching seat boxes.
        g.box((x,102,mid-36),(21,12,8),(.028,.035,.043))
    # Narrow console surface, avoiding duplicate floor slabs underneath.
    console=32 if single else 0
    g.poly([(console-7,35,mid-25),(console+7,35,mid-25),(console+7,46,mid+24),(console-7,46,mid+24)],(.024,.03,.038))
    g.tube((console,46,mid+15),(console,58,mid+15),1.5,(.12,.12,.13),n=6)
    return g.object(car+'_cockpit',[mats['interior']],True)

def exposed_patch_edges(edges):
    """Return only exposed portions; neighbouring triangles may subdivide
    the same straight edge differently. Do not cap those internal seams."""
    singles=[uses[0] for uses in edges.values() if len(uses)==1]
    for i,use in enumerate(singles):
        a,b=use[:2];delta=b[0]-a[0];length2=delta.length_squared
        if length2<1e-10:continue
        intervals=[]
        for j,other in enumerate(singles):
            if i==j:continue
            c,d=other[:2]
            lo=(c[0]-a[0]).dot(delta)/length2;hi=(d[0]-a[0]).dot(delta)/length2
            if max(lo,hi)<0 or min(lo,hi)>1:continue
            if (a[0]+delta*lo-c[0]).length_squared>1e-6 or (a[0]+delta*hi-d[0]).length_squared>1e-6:continue
            intervals.append((max(0,min(lo,hi)),min(1,max(lo,hi))))
        cuts=sorted({0.,1.,*(x for pair in intervals for x in pair)})
        for lo,hi in zip(cuts,cuts[1:]):
            if hi-lo<1e-5 or any(l-1e-6<(lo+hi)*.5<h+1e-6 for l,h in intervals):continue
            yield (tuple(a[k].lerp(b[k],lo) for k in range(3)),tuple(a[k].lerp(b[k],hi) for k in range(3)),*use[2:])

def sculpt_bumpers(o,car,mats):
    """Split fascia polygons at the band, then offset only its skin and returns.
    Interpolate loop UVs/colors explicitly: no coincident extrusion caps or
    global bisects through unrelated roof, glazing and wheel-well topology.
    """
    mesh=o.data;materials=list(mesh.materials)+[mats['interior']];trim=len(materials)-1
    specs={'erriso':((15,26),(-7,12),317,3.0),'abeille':((-6,18),(-7,18),375,3.5),
           'esperanza':((-15,8),(4,28),440,3.0),'pegase':((-12,9),(4,18),350,1.5),'vainqure':((-18,-5),(-18,-5),440,1.0),'fatalita':((-24,-10),(-22,-8),420,1.5),'ghepardo':((-38,-24),(-20,-7),505,1.2),'istante':((-34,-22),(-16,-4),492,1.2),'bulshade':((-38,-24),(-40,-25),400,1.0),'squaldon':((-20,-8),(-20,-8),510,1.0),'hijack':((-40,22),(-18,8),500,2.0),'bayonet':((-13,25),(-15,3),450,1.5),'acceron':((-15,15),(-10,15),470,1.5),'compacta':((-16,8),(-12,10),430,1.3),'compactb':((-16,8),(-12,10),430,1.3),'compactc':((-16,8),(-12,10),430,1.3),'compacta_middle':((-16,8),(-12,10),455,1.3),'compactb_middle':((-16,8),(-12,10),455,1.3),'compactc_middle':((-16,8),(-12,10),455,1.3),'compacta_late':((-16,8),(-12,10),455,1.3),'compactb_late':((-16,8),(-12,10),455,1.3),'compactc_late':((-16,8),(-12,10),455,1.3)}[car]
    front,rear,zcut,depth=specs;faces=[];band=[];oldcol=mesh.color_attributes.get('Color');uv=mesh.uv_layers.active
    def clip(poly,height,above):
        result=[]
        for i,a in enumerate(poly):
            b=poly[(i+1)%len(poly)];ain=(a[0].y>=height-1e-6) if above else (a[0].y<=height+1e-6);bin=(b[0].y>=height-1e-6) if above else (b[0].y<=height+1e-6)
            if ain:result.append(a)
            if ain!=bin:
                t=(height-a[0].y)/(b[0].y-a[0].y)
                result.append(tuple(a[k].lerp(b[k],t) for k in range(3)))
        # Clipping through an existing corner must not insert a zero-length edge.
        clean=[]
        for a in result:
            if not clean or (clean[-1][0]-a[0]).length>1e-6:clean.append(a)
        if len(clean)>1 and (clean[0][0]-clean[-1][0]).length<1e-6:clean.pop()
        return clean if len(clean)>=3 else []
    for p in mesh.polygons:
        poly=[]
        for li in p.loop_indices:
            loop=mesh.loops[li];c=oldcol.data[li if oldcol.domain=='CORNER' else loop.vertex_index].color if oldcol else (1,1,1,1)
            poly.append((mesh.vertices[loop.vertex_index].co.copy(),Vector(uv.data[li].uv),Vector(c)))
        center=sum((a[0] for a in poly),Vector())/len(poly)
        direction=1 if center.z>zcut else -1 if center.z<-25 else 0
        if surface(mesh.materials[p.material_index])!=2 or not direction:
            faces.append((poly,p.material_index,p.use_smooth));continue
        lo,hi=front if direction==1 else rear
        if max(a[0].y for a in poly)<=lo+1e-6 or min(a[0].y for a in poly)>=hi-1e-6:
            faces.append((poly,p.material_index,p.use_smooth));continue
        low=clip(poly,lo,False);middle=clip(clip(poly,lo,True),hi,False) if clip(poly,lo,True) else [];high=clip(poly,hi,True)
        for part in [low,high]:
            if part:faces.append((part,p.material_index,p.use_smooth))
        if middle:band.append((middle,p.material_index,p.use_smooth,direction))
    def key(p):return tuple(round(x,3) for x in p)
    edges={}
    def move(point,direction):
        v=point.copy();amount=depth
        if car=='erriso' and direction==1:
            # Terminate the fascia ahead of the wheel opening. Extruding the
            # arch itself creates a ledge at the upper bumper cut (Y=26).
            t=max(0,min(1,(point.z-337)/18));amount*=t*t*(3-2*t)
        v.z+=direction*amount
        if abs(v.x)>70:v.x+=math.copysign(amount*.25,v.x)
        return v
    for poly,mi,smooth,direction in band:
        faces.append(([(move(p,direction),t,c) for p,t,c in poly],mi,smooth))
        for i,a in enumerate(poly):
            b=poly[(i+1)%len(poly)];edge=tuple(sorted((key(a[0]),key(b[0]))))
            edges.setdefault(edge,[]).append((a,b,direction,mi))
    for a,b,direction,mi in exposed_patch_edges(edges):
        if (move(a[0],direction)-a[0]).length<1e-5 and (move(b[0],direction)-b[0]).length<1e-5:continue
        color=Vector((.012,.016,.021,1))
        wall=[(a[0],a[1],color),(b[0],b[1],color),(move(b[0],direction),b[1],color),(move(a[0],direction),a[1],color)]
        if car=='erriso' and direction==1:
            # The fascia return is painted bodywork, not a black rubber gap.
            wall=[a,b,(move(b[0],direction),b[1],b[2]),(move(a[0],direction),a[1],a[2])]
            faces.append((wall,mi,False))
        else:faces.append((wall,trim,False))
    # A tapered return can end in a single point. Emit a triangle there,
    # never a quad with the same vertex repeated (invalid BMesh topology).
    cleanfaces=[]
    for poly,mi,smooth in faces:
        clean=[]
        for entry in poly:
            if not clean or (clean[-1][0]-entry[0]).length>.0002:clean.append(entry)
        if len(clean)>1 and (clean[0][0]-clean[-1][0]).length<=.0002:clean.pop()
        if len(clean)<3:continue
        area=sum((clean[i][0].cross(clean[(i+1)%len(clean)][0]) for i in range(len(clean))),Vector())
        if area.length<1e-7:continue
        cleanfaces.append((clean,mi,smooth))
    faces=cleanfaces
    positions=[];polygons=[];lookup={}
    for poly,mi,smooth in faces:
        ids=[]
        for p,t,c in poly:
            k=tuple(round(x,5) for x in p)
            if k not in lookup:lookup[k]=len(positions);positions.append(p)
            ids.append(lookup[k])
        polygons.append(ids)
    new=bpy.data.meshes.new(mesh.name+'_sculpted_fascia');new.from_pydata(positions,[],polygons)
    for m in materials:new.materials.append(m)
    tex=new.uv_layers.new(name='UVMap');col=new.color_attributes.new(name='Color',type='FLOAT_COLOR',domain='CORNER')
    for face,(poly,mi,smooth) in zip(new.polygons,faces):
        face.material_index=mi;face.use_smooth=smooth
        for li,(_,t,c) in zip(face.loop_indices,poly):tex.data[li].uv=t;col.data[li].color=c
    new.update();o.data=new

def lamp_specs(car):
    # Physical emitter centers and UV regions are paired with car_lamps.c.
    return {
      'erriso':[(64.6581,41.61765,342.825,(204,118,212,129),(204,46,212,57)),
                (74.2431,47,-48.1176,(110,13,113,17),(174,13,177,17))],
      'abeille':[(58.925,41.2,416.225,(15,8,33,13),(62,8,80,13)),
                 (107.1715,48.2174,-51.8123,(102,15,110,20),(177,15,185,20))],
      'pegase':[(50.0781,33.1875,381.5469,(80,3,89,11),(7,3,16,11)),
                (102.3326,39.5693,-74.7732,(100,6,109,11),(178,6,187,11))],
      'esperanza':[(68.95835,29.66667,482.3095,(65,2,86,9),(10,2,30,9)),
                   (92.50227,65.14545,-126.82045,(104,6,120,9),(167,6,184,9))]}[car]

def lamp_patches(car,bank):
    if car in RIVAL_LAMP_PATCHES:
        for source,box,position,front in RIVAL_LAMP_PATCHES[car]:
            point=Vector(position)
            yield 0 if front else 1,1 if point.x>=0 else -1,source,point,box
        return
    if car=='compactb':
        # Club-class Compact B, slot 25; paired with clubCars[5].
        for x,y,z,box,index in [(-68.54348,23.85294,458.25064,(10,53,26,59),0),(68.54348,23.85294,458.25064,(69,53,85,59),0),(63.07609,56.71875,-87.25136,(104,57,123,61),1),(-65.32813,56.71875,-85.84896,(166,57,184,61),1)]:
            yield index,1 if x>=0 else -1,24,Vector((x,y,z)),box
        return
    if car=='compacta':
        # Club-class Compact A, slot 20; same physical/UV bounds as clubCars[4].
        for x,y,z,box,index in [(-74.52174,23.17647,455.12532,(7,5,22,12),0),(74.52174,23.17647,455.12532,(73,5,88,12),0),(70.78261,62.5,-80.97826,(107,5,114,12),1),(-73,62.5,-79.16667,(174,5,181,12),1)]:
            yield index,1 if x>=0 else -1,23,Vector((x,y,z)),box
        return
    if car=='vainqure' and bank is None:bank=68
    if car in ('fatalita','ghepardo','istante','bulshade','squaldon','hijack','bayonet','acceron') and bank is None:bank={'fatalita':56,'ghepardo':66,'istante':62,'bulshade':70,'squaldon':72,'hijack':52,'bayonet':46,'acceron':38}[car]
    if bank is None:
        for index,(x,y,z,posuv,neguv) in enumerate(lamp_specs(car)):
            for side,box in [(1,posuv),(-1,neguv)]:
                yield index,side,6 if index==0 else 3,Vector((side*x,y,z)),box
        return
    # Consume the same per-bank lens rectangles as the compiled renderer.
    # Upgrades change both texture slots and UV layouts; base-car masks do
    # not describe them. This is Blender authoring only, never runtime parsing.
    text=(ROOT/'src/render/car_lamps.c').read_text()
    players=text.split('} players[] = {',1)[1].split('};',1)[0]
    name=re.search(r'\{'+str(bank)+r',\s*(\w+),',players).group(1)
    array=text.split('static const Lamp '+name+'[] = {',1)[1].split('};',1)[0]
    rows=re.findall(r'\{(\d+),\s*\{([^}]+)\},\s*\{([^}]+)\},\s*(LAMP_\w+),',array)
    if len(rows)!=(6 if car=='acceron' else 4):raise RuntimeError('Unexpected lens count: '+str(bank))
    for slot,uv,position,kind in rows:
        point=Vector(tuple(float(x.strip().rstrip('f')) for x in position.split(',')))
        # Squaldon has one continuous rear lens, not two overlapping panels.
        if bank==72 and kind!='LAMP_HEAD':
            if point.x<0:continue
            point.x=0
        yield 0 if kind=='LAMP_HEAD' else 1,1 if point.x>=0 else -1,int(slot)+3,point,tuple(float(x) for x in uv.split(','))

def modeled_lamps(o,car,mats,shading_source=None,bank=None):
    """Give the existing painted lenses depth without replacing their artwork.
    Clip actual UV triangles, retain every UV/color sample, and replace the
    underlying skin with a shallow curved textured surface and its returns.
    """
    if car=='vainqure' and bank is None:bank=68
    if car in ('fatalita','ghepardo','istante','bulshade','squaldon','hijack','bayonet','acceron') and bank is None:bank={'fatalita':56,'ghepardo':66,'istante':62,'bulshade':70,'squaldon':72,'hijack':52,'bayonet':46,'acceron':38}[car]
    mesh=o.data;mesh.calc_loop_triangles();uv=mesh.uv_layers.active;col=mesh.color_attributes.get('Color')
    materials=list(mesh.materials);lens_materials={}
    records=[]
    for tri in mesh.loop_triangles:
        poly=[]
        for li in tri.loops:
            vi=mesh.loops[li].vertex_index
            color=col.data[li if col.domain=='CORNER' else vi].color if col else (1,1,1,1)
            poly.append((mesh.vertices[vi].co.copy(),Vector(uv.data[li].uv),Vector(color)))
        records.append((poly,tri.material_index,mesh.polygons[tri.polygon_index].use_smooth))
    def clip(poly,axis,value,above):
        out=[]
        for i,a in enumerate(poly):
            b=poly[(i+1)%len(poly)];ain=a[1][axis]>=value-1e-8 if above else a[1][axis]<=value+1e-8;bin=b[1][axis]>=value-1e-8 if above else b[1][axis]<=value+1e-8
            if ain:out.append(a)
            if ain!=bin:
                t=(value-a[1][axis])/(b[1][axis]-a[1][axis]);out.append(tuple(a[k].lerp(b[k],t) for k in range(3)))
        clean=[]
        for a in out:
            if not clean or (clean[-1][0]-a[0]).length>1e-6:clean.append(a)
        if len(clean)>1 and (clean[0][0]-clean[-1][0]).length<1e-6:clean.pop()
        return clean if len(clean)>=3 else []
    for index,side,source,target,box in lamp_patches(car,bank):
        if bank is not None:
            # Source palette IDs and imported runtime material order differ
            # by grade. Resolve the painted atlas panel at the physical lens,
            # rather than assuming a fixed offset between those identities.
            texpoint=Vector(((box[0]+box[2])/512,1-(box[1]+box[3])/512,0))
            candidates=[]
            for tri in mesh.loop_triangles:
                material=mesh.materials[tri.material_index]
                if surface(material)!=8:continue
                tex=[Vector((*uv.data[li].uv,0)) for li in tri.loops]
                at=closest_point_on_tri(texpoint,*tex)
                coords=[mesh.vertices[i].co for i in tri.vertices]
                point=barycentric_transform(at,*tex,*coords)
                distance=(point-target).length
                if distance<65:candidates.append((distance+10000*(at-texpoint).length,word(material)&63))
            if not candidates:raise RuntimeError('No lamp atlas panel for bank '+str(bank))
            source=min(candidates)[1]
        if source not in lens_materials:
            material_index=next(i for i,m in enumerate(materials) if surface(m)==8 and (word(m)&63)==source)
            lens=materials[material_index].copy();lens.name=car+'_textured_lens_'+str(index)
            lens['rage_word']=(word(lens)&~65535)+11*64+source
            if lens.use_nodes:
                shader=lens.node_tree.nodes.get('Principled BSDF');shader.inputs['Roughness'].default_value=.38;shader.inputs['Metallic'].default_value=0;shader.inputs['Coat Weight'].default_value=.05
            lens_materials[source]=len(materials);materials.append(lens)
        # Metadata marks luminous pixels. Include the existing lens border.
        player_vainqure=car=='vainqure' and bank!=128
        padding=0 if player_vainqure else .6
        if player_vainqure and index==0:
            box=(8,129,32,145) if side>0 else (81,129,105,145)
        elif player_vainqure:
            box=tuple(v*256/1254 for v in (361,1083,402,1125))
        bounds=((box[0]-padding)/256,(box[2]+padding)/256,1-(box[3]+padding)/256,1-(box[1]-padding)/256)
        tree=BVHTree.FromPolygons([v.co for v in mesh.vertices],[t.vertices for t in mesh.loop_triangles],all_triangles=True)
        _,normal,_,_=tree.find_nearest(target)
        if normal.z*(1 if index==0 else -1)<0:normal=-normal
        result=[];patches=[];edges={}
        for poly,mi,smooth in records:
            if surface(materials[mi])!=8 or (word(materials[mi])&63)!=source:
                result.append((poly,mi,smooth));continue
            inside=poly;outside=[]
            for axis,value,above in [(0,bounds[0],True),(0,bounds[1],False),(1,bounds[2],True),(1,bounds[3],False)]:
                if not inside:break
                part=clip(inside,axis,value,not above)
                if part:outside.append(part)
                inside=clip(inside,axis,value,above)
            if not inside or (sum((a[0] for a in inside),Vector())/len(inside)-target).length>(135 if car=='squaldon' and index==1 else 65):
                result.append((poly,mi,smooth));continue
            for p in outside:result.append((p,mi,smooth))
            patches.append(inside)
            for j,a in enumerate(inside):
                b=inside[(j+1)%len(inside)];key=tuple(sorted(tuple(round(v,3) for v in q[0]) for q in [a,b]));edges.setdefault(key,[]).append((a,b))
        if not patches:raise RuntimeError('No original textured lens found: '+car+' '+str((index,side)))
        def raised(a):
            point,t,c=a;u=(t.x-(bounds[0]+bounds[1])*.5)/((bounds[1]-bounds[0])*.5);v=(t.y-(bounds[2]+bounds[3])*.5)/((bounds[3]-bounds[2])*.5)
            depth=(.15+1.0*max(0,1-u*u)*max(0,1-v*v)) if car=='vainqure' else .35+2.4*max(0,1-u*u)*max(0,1-v*v)
            if car=='vainqure' and index==1:depth=.15+max(0,1-u*u-v*v)
            return (point+normal*depth,t,c)
        def midpoint(a,b):return tuple((a[k]+b[k])*.5 for k in range(3))
        def subdivide(tri,levels):
            if not levels:return [tri]
            a,b,c=tri;ab,bc,ca=midpoint(a,b),midpoint(b,c),midpoint(c,a)
            return sum((subdivide(t,levels-1) for t in [(a,ab,ca),(ab,b,bc),(ca,bc,c),(ab,bc,ca)]),[])
        for poly in patches:
            for j in range(1,len(poly)-1):
                for tri in subdivide([poly[0],poly[j],poly[j+1]],1 if car=='vainqure' and index==1 else 2):result.append(([raised(a) for a in tri],lens_materials[source],True))
        for a,b in exposed_patch_edges(edges):
            result.append(([a,b,raised(b),raised(a)],lens_materials[source],True))
        records=result
    positions=[];faces=[];lookup={}
    for poly,mi,smooth in records:
        ids=[]
        for point,t,c in poly:
            key=tuple(round(v,6) for v in point)
            if key not in lookup:lookup[key]=len(positions);positions.append(point)
            ids.append(lookup[key])
        faces.append(ids)
    new=bpy.data.meshes.new(car+'_textured_lamp_relief');new.from_pydata(positions,[],faces)
    for m in materials:new.materials.append(m)
    tex=new.uv_layers.new(name='UVMap');colors=new.color_attributes.new(name='Color',type='FLOAT_COLOR',domain='CORNER')
    for face,(poly,mi,smooth) in zip(new.polygons,records):
        face.material_index=mi;face.use_smooth=smooth
        for li,(_,t,c) in zip(face.loop_indices,poly):tex.data[li].uv=t;colors.data[li].color=c
    new.update()
    # Retain hard body-panel boundaries after rebuilding the UV-clipped mesh.
    bm=bmesh.new();bm.from_mesh(new);bm.normal_update()
    for edge in bm.edges:
        if len(edge.link_faces)==2:edge.smooth=edge.calc_face_angle()<.60
    bm.to_mesh(new);bm.free();new.update();o.data=new
    symmetric_exterior(o,project_uv=True,upgrade=bank is not None)
    remove_coincident_triangles(o)
    if shading_source:
        shading_source.calc_loop_triangles()
        triangles=[t for t in shading_source.loop_triangles if surface(shading_source.materials[t.material_index]) in (2,8)]
        tree=BVHTree.FromPolygons([v.co for v in shading_source.vertices],[t.vertices for t in triangles],all_triangles=True)
        mesh=o.data;normals=[n.vector.copy() for n in mesh.corner_normals]
        for face in mesh.polygons:
            if surface(mesh.materials[face.material_index])!=8:continue
            for li in face.loop_indices:
                point=mesh.vertices[mesh.loops[li].vertex_index].co
                at,_,index,_=tree.find_nearest(point);tri=triangles[index]
                coords=[shading_source.vertices[i].co for i in tri.vertices]
                values=[shading_source.corner_normals[i].vector for i in tri.loops]
                candidate=barycentric_transform(at,*coords,*values).normalized()
                # New fascia returns point across the old painted skin.
                # Projecting that skin's normal onto a return can turn its
                # lighting inward; retain the return's own surface normal.
                if candidate.dot(face.normal)>.05:normals[li]=candidate
                elif normals[li].dot(face.normal)<=0:normals[li]=face.normal.copy()
        mesh.normals_split_custom_set(normals)
        bpy.data.meshes.remove(shading_source)
    return []

def remove_coincident_triangles(o):
    # Clean the editable source as well as protecting the final export. Some
    # imported overlapping paint panels only coincide after triangulation.
    mesh=o.data;mesh.calc_loop_triangles();seen=set();duplicate=False
    def key(material,vertices):
        return (surface(mesh.materials[material]),tuple(sorted(tuple(round(x,5) for x in v) for v in vertices)))
    for t in mesh.loop_triangles:
        k=key(t.material_index,[mesh.vertices[i].co for i in t.vertices])
        if k in seen:duplicate=True;break
        seen.add(k)
    if not duplicate:return
    bm=bmesh.new();bm.from_mesh(mesh);bmesh.ops.triangulate(bm,faces=list(bm.faces))
    seen=set();remove=[]
    for face in bm.faces:
        k=key(face.material_index,[v.co for v in face.verts])
        if k in seen:remove.append(face)
        else:seen.add(k)
    bmesh.ops.delete(bm,geom=remove,context='FACES_ONLY');bm.normal_update();bm.to_mesh(mesh);bm.free();mesh.update()
    o['removed_coincident_triangles']=len(remove)
    print('CLEAN_SOURCE',o.name,'removed_triangles=',len(remove),flush=True)

def smooth_erriso_arch_normals(mesh,bank):
    """Remove the pinched shading fan without moving the shared arch boundary.

    The source uses T-junctions; independently warping its edge samples opens
    cracks. Keep positions/UVs exact and fair only the exterior normal field.
    """
    if bank not in (None,12):return
    normals=[n.vector.copy() for n in mesh.corner_normals]
    samples=[]
    for face in mesh.polygons:
        if surface(mesh.materials[face.material_index])!=2:continue
        for li in face.loop_indices:
            p=mesh.vertices[mesh.loops[li].vertex_index].co
            if abs(p.x)>78 and 290<p.z<355 and 5<p.y<65:samples.append((p.copy(),normals[li]))
    def ramp(a,b,x):
        t=max(0,min(1,(x-a)/(b-a)));return t*t*(3-2*t)
    for face in mesh.polygons:
        if surface(mesh.materials[face.material_index])!=2:continue
        for li in face.loop_indices:
            p=mesh.vertices[mesh.loops[li].vertex_index].co
            weight=ramp(300,316,p.z)*(1-ramp(337,351,p.z))*ramp(12,23,p.y)*(1-ramp(45,60,p.y))*ramp(80,90,abs(p.x))
            if not weight:continue
            normal=Vector();total=0
            for q,n in samples:
                d=(p-q).length_squared
                if d<196 and normals[li].dot(n)>.6:
                    w=(1-d/196)**2/(9+d);normal+=n*w;total+=w
            if total: normals[li]=normals[li].lerp(normal.normalized(),weight).normalized()
    mesh.normals_split_custom_set(normals)

def clean_vainqure_panels(mesh):
    """Remove redundant subdivisions without moving shared panel samples."""
    bm=bmesh.new();bm.from_mesh(mesh)
    bmesh.ops.remove_doubles(bm,verts=list(bm.verts),dist=.0002)
    bm.normal_update()
    def paint(f):return surface(mesh.materials[f.material_index])==2
    # T-junction panel samples must stay fixed: independent vertex smoothing
    # opens cracks even when ordinary mesh boundary vertices are protected.
    # Dissolve only nearly coplanar interior subdivisions, preserving UV and
    # material seams. Curved arch contours and their boundary samples survive.
    edges=[e for e in bm.edges if len(e.link_faces)==2 and
           all(paint(f) for f in e.link_faces) and
           all(abs(v.co.x)>85 and v.co.y<45 and 75<v.co.z<285
               for f in e.link_faces for v in f.verts)]
    before=sum(len(f.verts)-2 for f in bm.faces)
    bmesh.ops.dissolve_limit(bm,angle_limit=.018,use_dissolve_boundaries=False,
        verts=[],edges=edges,delimit={'MATERIAL','UV'})
    bm.normal_update();bm.to_mesh(mesh);bm.free();mesh.update()
    mesh.calc_loop_triangles()
    print('VAINQURE_PANEL_CLEAN',before,'->',len(mesh.loop_triangles),flush=True)
def smooth_vainqure_panels(mesh):
    # Replace the noisy imported custom normal field with area-weighted local
    # surface normals. Restrict averaging to the same side of a panel crease.
    from mathutils.kdtree import KDTree
    faces=[f for f in mesh.polygons if surface(mesh.materials[f.material_index]) in (2,8)]
    tree=KDTree(len(faces))
    for i,f in enumerate(faces):tree.insert(f.center,i)
    tree.balance()
    normals=[n.vector.copy() for n in mesh.corner_normals]
    for f in faces:
        for li in f.loop_indices:
            p=mesh.vertices[mesh.loops[li].vertex_index].co
            if p.y>61 or p.z>285 or (abs(p.x)<75 and p.z>80):continue
            n=Vector()
            for _,i,d in tree.find_range(p,28):
                q=faces[i]
                if q.normal.dot(f.normal)>.65:
                    n+=q.normal*q.area*(1-d/28)**2
            if n.length_squared>1e-12:normals[li]=n.normalized()
    mesh.normals_split_custom_set(normals)

def round_vainqure_canopy(mesh):
    """Refine the connected roof/panes together, retaining their common seams."""
    bm=bmesh.new();bm.from_mesh(mesh)
    bmesh.ops.remove_doubles(bm,verts=list(bm.verts),dist=.0002)
    def cabin(v):return abs(v.co.x)<75 and 130<v.co.z<340 and v.co.y>45
    edges=[e for e in bm.edges if all(cabin(v) for v in e.verts) and e.calc_length()>10
           and all(surface(mesh.materials[f.material_index])==2 for f in e.link_faces)]
    bmesh.ops.subdivide_edges(bm,edges=edges,cuts=2,use_grid_fill=True)
    for v in bm.verts:
        if not cabin(v):continue
        x,y,z=v.co
        height=min(1,max(0,(y-50)/46))
        ends=min(1,max(0,(z-130)/25))*min(1,max(0,(340-z)/25))
        v.co.x=x*(1-.065*height*height*ends)
        v.co.y=y+2.8*height*ends*max(0,1-(x/70)**2)
    bm.normal_update();bm.to_mesh(mesh);bm.free();mesh.update()

def clean_fatalita_grade2(o):
    """Inset the retail well lining and replace the folded wing shell."""
    mesh=o.data
    liner={i for f in mesh.polygons if (word(mesh.materials[f.material_index])&65535)==65535 for i in f.vertices}
    for i in liner:
        v=mesh.vertices[i]
        if abs(v.co.x)>110 and v.co.z>260:
            v.co.x-=math.copysign(5.0,v.co.x)
            if v.co.y>0:v.co.y-=3.0
    # The last upgrade's three wing materials overlap with incompatible
    # triangulation. Preserve its sloping profile with one closed shell.
    paint=mesh.materials[11].copy();paint['rage_word']=(word(paint)&~65535)+8*64+(word(paint)&63);paint.name='Fatalita grade 3 wing'
    bm=bmesh.new();bm.from_mesh(mesh)
    bmesh.ops.delete(bm,geom=[f for f in bm.faces if f.material_index in (11,12,13)],context='FACES')
    bm.to_mesh(mesh);bm.free();mesh.update()
    g=Geometry();profile=[(75,-74),(79,-74),(98,-131),(94,-132)]
    a=[(-105,y,z) for y,z in profile];b=[(105,y,z) for y,z in profile]
    g.poly(list(reversed(a)),(1,1,1));g.poly(b,(1,1,1))
    for j in range(4):
        k=(j+1)%4;g.poly([a[j],a[k],b[k],b[j]],(1,1,1))
    wing=g.object('fatalita_grade2_clean_wing',[paint])
    for loop in wing.data.loops:
        v=wing.data.vertices[loop.vertex_index].co
        wing.data.uv_layers.active.data[loop.index].uv=((v.x+105)/210*95/256,1-(225+(v.z+132)/58*15)/256)
    # A thin, continuous painted return closes the retail wide-body's
    # stair-stepped arch rim, within its existing 152-unit half-width.
    rimpaint=mesh.materials[7].copy();rimpaint['rage_word']=(word(rimpaint)&~65535)+8*64+(word(rimpaint)&63);rimpaint.name='Fatalita front arch return'
    rim=Geometry()
    for side in [-1,1]:
        rings=[]
        for i in range(41):
            a=-.22+(PI+.44)*i/40
            rings.append([(side*(145-.04*r*math.cos(a)-inset),-8+r*math.sin(a),344+r*math.cos(a)) for inset,r in [(0,51),(15,55),(15,54),(0,50)]])
        for a,b in zip(rings,rings[1:]):
            for j in range(4):
                k=(j+1)%4;rim.poly([a[j],a[k],b[k],b[j]],(1,1,1))
        rim.poly(list(reversed(rings[0])),(1,1,1));rim.poly(rings[-1],(1,1,1))
    arch=rim.object('fatalita_front_arch_return',[rimpaint],True)
    for uv in arch.data.uv_layers.active.data:uv.uv=(.5,1-180/256)
    return [wing,arch]

def vainqure_spoiler(o,mats,replace_retail=True):
    """Closed symmetric wing retaining the retail rake, thickness and supports."""
    mesh=o.data
    paint=next(m for m in mesh.materials if surface(m) in (2,8) and (word(m)&63)==1).copy()
    paint['rage_word']=(word(paint)&~65535)+8*64+1;paint.name='Vainqure wing paint'
    if replace_retail:
        bm=bmesh.new();bm.from_mesh(mesh)
        old=[f for f in bm.faces if
             (f.calc_center_median().z<-10 and min(v.co.y for v in f.verts)>95) or
             ((word(mesh.materials[f.material_index])&63)==8 and f.calc_center_median().z<0)]
        bmesh.ops.delete(bm,geom=old,context='FACES');bm.to_mesh(mesh);bm.free();mesh.update()
    g=Geometry();xs=[-114,-76,-38,0,38,76,114]
    ts=[0,.04,.1,.2,.35,.5,.7,.85,.95,1]
    # Disc reference: top (130,-22)..(136,-85), lower skin
    # (113,-21)..(120,-73). The former six-unit foil lost this silhouette.
    profile=[(130+6*t+1.2*math.sin(PI*t),-22-63*t) for t in ts]
    profile += [(113+7*t,-21-52*t) for t in reversed(ts)]
    rings=[[(x,y,z) for y,z in profile] for x in xs]
    for a,b in zip(rings,rings[1:]):
        for j in range(len(profile)):
            k=(j+1)%len(profile);g.poly([a[j],a[k],b[k],b[j]],(1,1,1))
    g.poly(list(reversed(rings[0])),(1,1,1));g.poly(rings[-1],(1,1,1))
    wing=g.object('vainqure_airfoil',[paint],True)
    for loop in wing.data.loops:
        p=wing.data.vertices[loop.vertex_index].co
        wing.data.uv_layers.active.data[loop.index].uv=(.40+(p.x+114)/228*.32,.02+(p.z+80)/57*.08)
    plates=Geometry()
    outline=[(98,-19),(111,-77),(136,-85),(130,-22)]
    for side in [-1,1]:
        a=[(side*112.8,y,z) for y,z in outline];b=[(side*115.2,y,z) for y,z in outline]
        plates.poly(list(reversed(a)),(1,1,1));plates.poly(b,(1,1,1))
        for j in range(len(a)):
            k=(j+1)%len(a);plates.poly([a[j],a[k],b[k],b[j]],(1,1,1))
    endplates=plates.object('vainqure_wing_endplates',[paint])
    for d in endplates.data.uv_layers.active.data:d.uv=(.53,.06)
    # Retain the raked triangular support and its atlas UVs. Mirror the right
    # reference, then close the two ends; no folded or double-sided triangles.
    reference=next(ob for ob in bpy.data.objects if 'retail_reference' in ob.name)
    src=reference.data;bm=bmesh.new();uv=bm.loops.layers.uv.new('UVMap')
    support_material=next(m for m in mesh.materials if (word(m)&63)==8)
    for p in src.polygons:
        if (word(src.materials[p.material_index])&63)!=8:continue
        if min(src.vertices[i].co.x for i in p.vertices)<0:continue
        for side in [1,-1]:
            loops=list(p.loop_indices)
            if side<0:loops.reverse()
            face=bm.faces.new([bm.verts.new((side*src.vertices[src.loops[li].vertex_index].co.x,
                src.vertices[src.loops[li].vertex_index].co.y,
                src.vertices[src.loops[li].vertex_index].co.z)) for li in loops])
            for dst,li in zip(face.loops,loops):dst[uv].uv=src.uv_layers.active.data[li].uv
    bmesh.ops.remove_doubles(bm,verts=list(bm.verts),dist=.00001)
    bmesh.ops.holes_fill(bm,edges=[e for e in bm.edges if e.is_boundary],sides=3)
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    data=bpy.data.meshes.new('Vainqure closed wing supports');bm.to_mesh(data);bm.free()
    data.materials.append(support_material)
    supports=bpy.data.objects.new('vainqure_wing_supports',data);bpy.context.collection.objects.link(supports);supports.matrix_world=ROT
    return [wing,endplates,supports]

def hijack_window_nets(o,mats):
    """Replace the opaque atlas net with sparse, open safety-webbing geometry."""
    mesh=o.data;bm=bmesh.new();bm.from_mesh(mesh);uv=bm.loops.layers.uv.active
    selected=[];g=Geometry()
    def clip(poly,axis,value,above):
        result=[]
        for i,a in enumerate(poly):
            b=poly[(i+1)%len(poly)];ain=a[axis]>=value if above else a[axis]<=value;bin=b[axis]>=value if above else b[axis]<=value
            if ain:result.append(a)
            if ain!=bin:result.append(a.lerp(b,(value-a[axis])/(b[axis]-a[axis])))
        return result
    for f in bm.faces:
        center=f.calc_center_median();tex=sum((loop[uv].uv for loop in f.loops),Vector((0,0)))/len(f.loops)
        if surface(mesh.materials[f.material_index])!=2 or abs(center.x)<100 or center.y<75 or not 180<center.z<340:continue
        if not .75<tex.x<.95 or not .46<tex.y<.64:continue
        selected.append(f);poly=[v.co.copy() for v in f.verts];normal=f.normal.normalized()
        for axis,levels,offset in [(1,range(87,146,12),.4),(2,range(198,325,14),.9)]:
            for level in levels:
                band=clip(poly,axis,level-1.0,True)
                if band:band=clip(band,axis,level+1.0,False)
                clean=[]
                for v in band:
                    if not clean or (v-clean[-1]).length>1e-5:clean.append(v)
                if len(clean)>2 and (clean[0]-clean[-1]).length<1e-5:clean.pop()
                if len(clean)>=3:g.poly([v+normal*offset for v in clean],(.025,.028,.032))
    if len(selected)!=4:raise RuntimeError('Hijack safety-net panels: '+str(len(selected)))
    bmesh.ops.delete(bm,geom=selected,context='FACES');bm.to_mesh(mesh);bm.free();mesh.update()
    return [g.object('hijack_safety_webbing',[mats['interior']])]

def bayonet_front_lettering(o,bank,car='bayonet'):
    """Retail upgrade fascia reverses U; keep its lamps unchanged and unmirror
    only the horizontal sponsor band. Preserve split normals at every cut."""
    erriso_cpu=car=='erriso' and bank==96
    if not erriso_cpu and (car!='bayonet' or bank not in (48,50)):return
    mesh=o.data;mesh.calc_loop_triangles();uv=mesh.uv_layers.active;col=mesh.color_attributes.get('Color');faces=[]
    lo,hi=((1-109/256,1-98/256) if erriso_cpu else
           (1-38/256,1-30/256) if bank==48 else (1-232/256,1-223/256))
    def clip(poly,y,above,axis=1):
        out=[]
        for i,a in enumerate(poly):
            b=poly[(i+1)%len(poly)];ain=a[1][axis]>=y if above else a[1][axis]<=y;bin=b[1][axis]>=y if above else b[1][axis]<=y
            if ain:out.append(a)
            if ain!=bin:
                t=(y-a[1][axis])/(b[1][axis]-a[1][axis]);out.append(tuple(a[k].lerp(b[k],t) for k in range(4)))
        clean=[]
        for a in out:
            if not clean or (a[0]-clean[-1][0]).length>1e-6:clean.append(a)
        if len(clean)>1 and (clean[0][0]-clean[-1][0]).length<1e-6:clean.pop()
        return clean if len(clean)>2 else []
    for f in mesh.polygons:
        poly=[(mesh.vertices[mesh.loops[li].vertex_index].co.copy(),Vector(uv.data[li].uv),Vector(col.data[li].color),mesh.corner_normals[li].vector.copy()) for li in f.loop_indices]
        center=sum((p[0] for p in poly),Vector())/len(poly)
        if (surface(mesh.materials[f.material_index])!=8 or
            (erriso_cpu and (word(mesh.materials[f.material_index])&63)!=13) or
            center.z<(0 if erriso_cpu else 400) or max(p[1].x for p in poly)>96/256):
            faces.append((poly,f.material_index,f.use_smooth));continue
        for part,flip in [(clip(poly,lo,False),False),(clip(clip(poly,lo,True),hi,False),True),(clip(poly,hi,True),False)]:
            if not part:continue
            if flip:
                if erriso_cpu:
                    # Only the central word is reversed. The round lamp rims
                    # share this atlas row and must retain their original UVs.
                    for outside in (clip(part,30/256,False,0),clip(part,66/256,True,0)):
                        if outside:faces.append((outside,f.material_index,f.use_smooth))
                    part=clip(clip(part,30/256,True,0),66/256,False,0)
                    if not part:continue
                part=[(p,Vector((96/256-t.x,t.y)),c,n) for p,t,c,n in part]
            faces.append((part,f.material_index,f.use_smooth))
    new=bpy.data.meshes.new(mesh.name+'_readable_lettering');positions=[];indices=[]
    for poly,_,_ in faces:
        indices.append(list(range(len(positions),len(positions)+len(poly))));positions.extend(a[0] for a in poly)
    new.from_pydata(positions,[],indices)
    for m in mesh.materials:new.materials.append(m)
    tex=new.uv_layers.new(name='UVMap');colors=new.color_attributes.new(name='Color',type='FLOAT_COLOR',domain='CORNER');normals=[]
    for f,(poly,mi,smooth) in zip(new.polygons,faces):
        f.material_index=mi;f.use_smooth=smooth
        for li,(_,t,c,n) in zip(f.loop_indices,poly):tex.data[li].uv=t;colors.data[li].color=c;normals.append(n.normalized())
    new.update();new.normals_split_custom_set(normals);o.data=new

def istante_rear_glass(o, glass):
    """The base car's rear pane shares a painted disc palette, not a glass tag."""
    mesh=o.data;mesh.update()
    faces=[]
    for f in mesh.polygons:
        if surface(mesh.materials[f.material_index]) not in (0,2,8):continue
        points=[mesh.vertices[i].co for i in f.vertices]
        if f.normal.z<-.7 and all(60<=p.y<=98 and 60<=p.z<=81 and abs(p.x)<=92 for p in points):faces.append(f)
    # Grade 2 replaces this area with an engine cover; the CPU already has glass.
    if not faces:return 0
    normals=[n.vector.copy() for n in mesh.corner_normals]
    normal=sum((f.normal*f.area for f in faces),Vector()).normalized()
    material=glass.copy();material.name='Istante rear window glass'
    material['rage_word']=(word(glass)&~65535)|6*64|12
    slot=len(mesh.materials);mesh.materials.append(material)
    colors=mesh.color_attributes.get('Color');uv=mesh.uv_layers.active
    for f in faces:
        f.material_index=slot;f.use_smooth=False
        for li in f.loop_indices:
            normals[li]=normal
            if colors:colors.data[li if colors.domain=='CORNER' else mesh.loops[li].vertex_index].color=(1,1,1,1)
            if uv:uv.data[li].uv=(.5,.5)
    mesh.normals_split_custom_set(normals)
    print('ISTANTE_REAR_GLASS',len(faces),flush=True)
    return len(faces)

def squaldon_rear_fascia(o):
    """Plain black backing below the lip; the lamp is separate lens geometry."""
    mesh=o.data;mesh.update();faces=[]
    for f in mesh.polygons:
        m=mesh.materials[f.material_index]
        if surface(m)!=8 or word(m)%64!=1:continue
        if all(34.9<=mesh.vertices[i].co.y<=64.1 and mesh.vertices[i].co.z<-146.9 and abs(mesh.vertices[i].co.x)<=120.1 for i in f.vertices):faces.append(f)
    if not faces:return 0
    black=material('Squaldon plain rear fascia',7,(.015,.018,.024),1)
    slot=len(mesh.materials);mesh.materials.append(black)
    colors=mesh.color_attributes.get('Color');uv=mesh.uv_layers.active
    for f in faces:
        f.material_index=slot
        for li in f.loop_indices:
            if colors:colors.data[li if colors.domain=='CORNER' else mesh.loops[li].vertex_index].color=(.015,.018,.024,1)
            if uv:uv.data[li].uv=(.5,.5)
    print('SQUALDON_BLACK_FASCIA',len(faces),flush=True)
    return len(faces)

def prepare_body(o,mats,car,bank=None):
    mesh=o.data.copy();o.data=mesh
    if car=='ghepardo' and bank in (None,66):
        # Only the rear side canopy panes use this gray paint palette.
        # Other source-12 faces are bodywork and must retain their material.
        glass_slots={};changed=0
        for face in mesh.polygons:
            material=mesh.materials[face.material_index]
            if word(material)%64!=12 or surface(material)!=2:continue
            points=[mesh.vertices[i].co for i in face.vertices]
            if not all(162<=p.z<=252 and p.y>=42 and abs(p.x)>=45 for p in points):continue
            original=face.material_index
            if original not in glass_slots:
                glazing=material.copy();glazing['rage_word']=(word(material)&~65535)|64|12
                mesh.materials.append(glazing);glass_slots[original]=len(mesh.materials)-1
            face.material_index=glass_slots[original];changed+=1
        if changed<2:raise RuntimeError('Missing Ghepardo player side canopy panes')
        print('GHEPARDO_PLAYER_SIDE_GLASS',changed,flush=True)
    if car=='acceron' and bank in (None,38,40,42,44):
        # The retail upper bonnet repeats the start of its gradient at Z=375.
        # Use one continuous longitudinal mapping across both adjacent panels.
        uv=mesh.uv_layers.active
        front,rear=(423,285) if bank==44 else (421,282)
        changed=0
        for face in mesh.polygons:
            if surface(mesh.materials[face.material_index])!=2:continue
            points=[mesh.vertices[mesh.loops[li].vertex_index].co for li in face.loop_indices]
            coords=[uv.data[li].uv for li in face.loop_indices]
            if min(p.y for p in points)<50 or min(p.z for p in points)<rear-1 or max(p.z for p in points)>front+1:continue
            if any(t.x<0 or t.x>96/256 or (1-t.y)*256<144 or (1-t.y)*256>180 for t in coords):continue
            for li,point in zip(face.loop_indices,points):
                uv.data[li].uv.y=1-(144.5+(front-point.z)*35/(front-rear))/256
            changed+=1
        if changed<4:raise RuntimeError('Missing Acceron upper bonnet panels')
        print('ACCERON_CONTINUOUS_HOOD_UV',bank,changed,flush=True)
    if car=='istante':
        # The retail lining is almost coplanar with the rounded front lip.
        # Keep that hidden lining inside the shell, without moving paint.
        lining={i for f in mesh.polygons if (word(mesh.materials[f.material_index])&65535)==65535 for i in f.vertices}
        for i in lining:
            v=mesh.vertices[i]
            if abs(v.co.x)>130 and 280<v.co.z<430:
                v.co.x-=math.copysign(1.0,v.co.x)
                if v.co.y>0:v.co.y-=1.5
    if car=='istante' and bank==64:
        # The wide arch returns and wing supports are plain painted panels.
        # Their tiny legacy swatches border a decal island in the HD atlas;
        # sample a clean paint swatch rather than stretching that decal.
        for face in mesh.polygons:
            if mesh.materials[face.material_index].name.split('.')[0] in ('rage_552599691','rage_552403083'):
                for li in face.loop_indices:mesh.uv_layers.active.data[li].uv=(155.5/256,1-45.5/256)
    if car=='fatalita' and bank==58:
        # The first upgrade uses a different wing UV island. Map its full
        # physical width to the lettering strip, before symmetry projection.
        for face in mesh.polygons:
            if mesh.materials[face.material_index].name.split('.')[0] not in ('rage_552272010','rage_552206474'):continue
            for li in face.loop_indices:
                v=mesh.vertices[mesh.loops[li].vertex_index].co
                mesh.uv_layers.active.data[li].uv=((v.x+105)/210*95/256,1-(225+(v.z+133)/59*15)/256)
    if car=='vainqure':
        # Retail arch crown is 46 units above a radius-43 tire. The earlier
        # rounded source raised it to 51; restore a restrained 47-unit crown.
        # Use one continuous positional transform across paint and well lining.
        for v in mesh.vertices:
            z=v.co.z
            weight=min(1,max(0,(z-260)/40))*min(1,max(0,(480-z)/50))
            if v.co.y>0:v.co.y*=1-.08*weight
        mesh.update()
    if car=='erriso':smooth_erriso_arch_normals(mesh,bank)
    # Erriso's rounded source has authored split normals. Keep that shading
    # field across bumper reconstruction and lamp UV cuts (including their
    # T-junctions), rather than replacing it with polygon-angle averages.
    # CPU Hijacks use glazed side windows, not the player truck's atlas net.
    net_parts=hijack_window_nets(o,mats) if car=='hijack' and bank in (None,52,54) else []
    shading_source=mesh.copy() if car in ('erriso','vainqure','fatalita','ghepardo','istante','bulshade','squaldon','hijack','bayonet','acceron','compacta','compactb','compactc','compacta_middle','compactb_middle','compactc_middle','compacta_late','compactb_late','compactc_late') or bank is not None else None
    # Preserve colour seams through welding and bevel interpolation.
    old=mesh.color_attributes.active_color
    if old and old.domain=='POINT':
        values=[tuple(d.color) for d in old.data]
        mesh.color_attributes.remove(old)
        col=mesh.color_attributes.new(name='Color',type='FLOAT_COLOR',domain='CORNER')
        for loop in mesh.loops:col.data[loop.index].color=values[loop.vertex_index]
    wing_parts=list(net_parts)
    if car=='fatalita' and bank==60:wing_parts=clean_fatalita_grade2(o)
    if car=='vainqure':
        clean_vainqure_panels(mesh)
        round_vainqure_canopy(mesh)
        # The CPU coupe has an integrated rear deck, without the player wing.
        if bank!=128:wing_parts=vainqure_spoiler(o,mats)
        bpy.data.meshes.remove(shading_source);shading_source=mesh.copy()
    for m in mesh.materials:
        m['rage_word']=word(m)
        if m.use_nodes:
            p=next((n for n in m.node_tree.nodes if n.type=='BSDF_PRINCIPLED'),None)
            if p and surface(m)==2:
                p.inputs['Roughness'].default_value=.28;p.inputs['Metallic'].default_value=.16;p.inputs['Coat Weight'].default_value=.65;p.inputs['Coat Roughness'].default_value=.14
            if p and surface(m)==5:
                texture=next((n for n in m.node_tree.nodes if n.type=='TEX_IMAGE'),None)
                if texture:m.node_tree.links.new(texture.outputs['Alpha'],p.inputs['Alpha'])
    sculpt_bumpers(o,car,mats)
    mesh=o.data
    bm=bmesh.new();bm.from_mesh(mesh);bmesh.ops.remove_doubles(bm,verts=list(bm.verts),dist=.0002)
    glass_faces=[f for f in bm.faces if surface(mesh.materials[f.material_index])==1]
    # Save native panes, then remove the opaque painted windows completely.
    panes=[]
    for f in glass_faces:panes.append([v.co.copy() for v in f.verts])
    bmesh.ops.delete(bm,geom=glass_faces,context='FACES')
    # Above the wheel wells only: do not disturb the tested arch/liner joins.
    edges=[e for e in bm.edges if len(e.link_faces)==2 and min(v.co.y for v in e.verts)>61 and all(surface(mesh.materials[f.material_index])==2 for f in e.link_faces) and .30<e.calc_face_angle()<2.6]
    # The source already has rounded panel edges. Beveling its triangulated
    # material seams introduces pinched junctions; retain those clean boundaries.
    roof=max(v.co.y for v in bm.verts)
    roof_edges=[e for e in bm.edges if min(v.co.y for v in e.verts)>roof-3 and e.calc_length()>18 and all(surface(mesh.materials[f.material_index])==2 for f in e.link_faces)]
    if roof_edges and car!='vainqure':bmesh.ops.subdivide_edges(bm,edges=roof_edges,cuts=2,use_grid_fill=True)
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    for edge in bm.edges:
        if len(edge.link_faces)==2:edge.smooth=edge.calc_face_angle()<.60
    bm.to_mesh(mesh);bm.free();mesh.update()
    # A mild crown on the formerly perfectly flat roof.
    roof=max(v.co.y for v in mesh.vertices)
    roof_half=max(abs(v.co.x) for v in mesh.vertices if v.co.y>roof-3)
    for v in mesh.vertices:
        # Some CPU roofs already peak only along the centerline. Their crown
        # has no finite half-width to round; retain the existing shape.
        if car!='vainqure' and roof_half>1e-5 and v.co.y>roof-3:v.co.y+=1.6*max(0,1-(v.co.x/roof_half)**2)
    for p in mesh.polygons:
        if surface(mesh.materials[p.material_index])==2:p.use_smooth=True
    parts=[o]+wing_parts
    g=Geometry()
    for points in panes:g.poly(points,(1,1,1))
    pane=g.object(car+'_curved_glazing',[mats['glass']])
    bm=bmesh.new();bm.from_mesh(pane.data);bmesh.ops.remove_doubles(bm,verts=list(bm.verts),dist=.001)
    if bank is not None or car in ('istante','bulshade','squaldon','hijack','bayonet','acceron','compacta','compactb','compactc','compacta_middle','compactb_middle','compactc_middle','compacta_late','compactb_late','compactc_late'):
        # Warped upgrade sources also subdivided their planar glass. Merge
        # those coplanar grids before making pane curvature and perimeter seals.
        bm.normal_update()
        bmesh.ops.dissolve_limit(bm,angle_limit=.025,use_dissolve_boundaries=False,
            verts=list(bm.verts),edges=list(bm.edges),delimit=set())
        straight=[v for v in bm.verts if len(v.link_edges)==2 and all(e.is_boundary for e in v.link_edges)
            and (v.link_edges[0].other_vert(v).co-v.co).normalized().dot((v.link_edges[1].other_vert(v).co-v.co).normalized())<-.9999]
        if straight:bmesh.ops.dissolve_verts(bm,verts=straight,use_face_split=False,use_boundary_tear=False)
    # Rubber perimeter seals follow pane boundaries, never internal triangle diagonals.
    trim=Geometry()
    if car in ('bulshade','squaldon','hijack','bayonet','acceron','compacta','compactb','compactc','compacta_middle','compactb_middle','compactc_middle','compacta_late','compactb_late','compactc_late'):
        # Imported pane triangles can meet at T-junctions. Their partial
        # overlapping edges are internal seams, not rubber window surrounds.
        edges={i:[tuple((v.co.copy(),Vector((0,0)),Vector((1,1,1,1))) for v in e.verts)]
            for i,e in enumerate(bm.edges) if len(e.link_faces)==1}
        for a,b in exposed_patch_edges(edges):
            trim.tube(a[0],b[0],.8,(.016,.019,.022),n=4,capped=False)
    else:
        for e in bm.edges:
            if len(e.link_faces)==1:trim.tube(e.verts[0].co,e.verts[1].co,.8,(.016,.019,.022),n=4 if bank is not None or car=='istante' else 8,capped=False)
    if not bm.faces:raise RuntimeError('Missing window panes: '+car+' bank='+str(bank))
    bmesh.ops.subdivide_edges(bm,edges=list(bm.edges),cuts=2 if bank is not None or car in ('istante','bulshade','squaldon','hijack','bayonet','acceron','compacta','compactb','compactc','compacta_middle','compactb_middle','compactc_middle','compacta_late','compactb_late','compactc_late') else 3,use_grid_fill=True)
    boundary={v for e in bm.edges if len(e.link_faces)==1 for v in e.verts}
    bm.normal_update()
    for v in bm.verts:
        if v not in boundary and car not in ('bulshade','squaldon','hijack','bayonet','acceron','compacta','compactb','compactc','compacta_middle','compactb_middle','compactc_middle','compacta_late','compactb_late','compactc_late'):v.co+=v.normal*1.05
    bm.to_mesh(pane.data);bm.free()
    for p in pane.data.polygons:p.use_smooth=True
    # Real thickness for refraction in Blender; exported as one surface in-game
    # to avoid drawing the same glass twice with alpha blending.
    mod=pane.modifiers.new('Laminated glass thickness (preview)','SOLIDIFY');mod.thickness=.55;mod.show_viewport=True
    pane['runtime_single_surface']=True
    parts.extend([pane,trim.object(car+'_window_seals',[mats['interior']],True)])
    interior=shaped_cockpit(car,mats)
    if car in ('vainqure','fatalita','ghepardo','istante','bulshade','squaldon','hijack','bayonet','acceron','compacta','compactb','compactc','compacta_middle','compactb_middle','compactc_middle','compacta_late','compactb_late','compactc_late'):
        for v in interior.data.vertices:v.co.y*=.68 if car=='ghepardo' else .72 if car=='vainqure' else .82 if car=='istante' else 1 if car in ('bulshade','hijack') else .85
    if car in ('bulshade','hijack'):
        for v in interior.data.vertices:v.co.y+=38 if car=='bulshade' else 25
    parts.append(interior)
    # Door handles are geometry. Do not invent mirrors absent from the source.
    g=Geometry()
    if car=='esperanza':
        for s in [-1,1]:
            g.box((s*128,71,175),(3,4,19),(.06,.07,.08))
    if car in ('erriso','abeille'):
        width=111 if car=='erriso' else 126;mid=104 if car=='erriso' else 127.5
        for side in [-1,1]:
            g.box((side*(width+1),73,mid+12),(3,4,16),(.05,.06,.07))
    if g.v:
        details=g.object(car+'_hardware',[mats['interior']]);bevel(details,.9);parts.append(details)
    for m in mesh.materials:
        if surface(m)==2:
            mw=word(m);m['rage_word']=(mw&~65535)+8*64+(mw&63)
    if car=='pegase':parts.append(paint_pegase_fenders(o,bank))
    if car in ('bayonet','erriso'):bayonet_front_lettering(o,bank,car)
    if car in ('esperanza','pegase','erriso','abeille','vainqure','fatalita','ghepardo','istante','bulshade','squaldon','hijack','bayonet','acceron','compacta','compactb','compactc','compacta_middle','compactb_middle','compactc_middle','compacta_late','compactb_late','compactc_late'):
        for part in parts:
            if part!=interior:
                # Geometry is bilateral; lettering and decals are not.
                # Reproject authored paint parts too (e.g. a separate wing),
                # otherwise Mirror duplicates one half of a word across X=0.
                textured=part==o or any(surface(m) in (2,8) for m in part.data.materials)
                symmetric_exterior(part,project_uv=textured,upgrade=bank is not None or car in ('istante','bulshade','squaldon','hijack','bayonet','acceron','compacta','compactb','compactc','compacta_middle','compactb_middle','compactc_middle','compacta_late','compactb_late','compactc_late'),continuous_uv=car in ('esperanza','erriso','abeille') and bank is not None and bank>=88)
    remove_coincident_triangles(o)
    parts.extend(modeled_lamps(o,car,mats,shading_source,bank))
    if car=='vainqure':smooth_vainqure_panels(o.data)
    if car=='istante':istante_rear_glass(o,mats['glass'])
    if car=='squaldon' and bank in (None,72):squaldon_rear_fascia(o)
    return parts

def wheel(name,radius,halfwidth,centers,mats,blur=False,style=0,lod=False):
    g=Geometry();r=radius;w=halfwidth;n=20 if lod else (32 if blur else 40)
    # Rounded shoulders plus one broad tread groove. Fine tread belongs in shading.
    profile=[(-w,.65),(-w,.82),(-w*.75,.97),(-w*.45,1),(0,.985),(w*.45,1),(w*.75,.97),(w,.82),(w,.65)]
    if lod:profile=[(-w,.65),(-w,.86),(-w*.55,1),(w*.55,1),(w,.86),(w,.65)]
    for cx in centers:
        for j in range(len(profile)-1):
            x0,q0=profile[j];x1,q1=profile[j+1]
            for i in range(n):
                a,b=2*PI*i/n,2*PI*(i+1)/n
                g.poly([(cx+x0,r*q0*math.cos(a),r*q0*math.sin(a)),(cx+x0,r*q0*math.cos(b),r*q0*math.sin(b)),(cx+x1,r*q1*math.cos(b),r*q1*math.sin(b)),(cx+x1,r*q1*math.cos(a),r*q1*math.sin(a))],(.022,.026,.031),0)
        side=1 if len(centers)==1 or cx>0 else -1;x=cx+side*w*.88
        # One outer rim; its hidden inner side has a plain return, not duplicated bolts.
        g.ring((x,0,0),r*.62,r*.033,(.42,.45,.49),1,segments=n,cross=4)
        g.tube((cx-side*w*.75,0,0),(cx-side*w*.70,0,0),r*.66,(.028,.033,.04),0,n=n)
        g.tube((cx+side*w*.25,0,0),(cx+side*w*.32,0,0),r*.51,(.17,.18,.20),1,n=16 if lod else 24)
        g.tube((x-side*2,0,0),(x,0,0),r*.15,(.38,.40,.43),1,n=8 if lod else 12)
        spokes=4 if lod else (10 if style else 6)
        for i in range(spokes):
            a=2*PI*i/spokes;da=.11 if blur else .075
            pts=[]
            for rr,aa in [(r*.13,a-da),(r*.13,a+da),(r*.59,a+da*.45+.08),(r*.59,a-da*.45+.08)]:pts.append((x,rr*math.cos(aa),rr*math.sin(aa)))
            back=[(p[0]-side*1.4,p[1],p[2]) for p in pts]
            g.poly(pts,(.44,.47,.51),1);g.poly(list(reversed(back)),(.18,.21,.25),1)
            for j in range(4):k=(j+1)%4;g.poly([pts[k],pts[j],back[j],back[k]],(.28,.31,.35),1)
        if not lod and not blur:
            for i in range(5):
                a=2*PI*i/5;y,z=r*.12*math.cos(a),r*.12*math.sin(a)
                g.tube((x-side,y,z),(x+side,y,z),r*.022,(.5,.52,.55),1,n=6)
    # The hidden axle is a separate simulation part; no redundant tube across the chassis.
    return g.object(name,[mats['rubber'],mats['metal']],True)

def srgb(x):return 12.92*x if x<=.0031308 else 1.055*max(x,0)**(1/2.4)-.055

def export(objects,path):
    # Explicit corner export preserves colour/material/UV seams. Native import
    # is always the compiled rage-mesh-obj converter, never this authoring code.
    lines=['# Blender realistic car study; native Y-up; reworked game geometry','mtllib '+path.with_suffix('.mtl').name];last=None;materials={};count=0;vertices={};faces=set()
    for ob in objects:
        if ob.get('runtime_single_surface'):
            mesh=ob.data.copy();matrix=INV@ob.matrix_world
        else:
            evaluated=ob.evaluated_get(bpy.context.evaluated_depsgraph_get());mesh=bpy.data.meshes.new_from_object(evaluated);matrix=INV@ob.matrix_world
        mesh.calc_loop_triangles();normals=matrix.to_3x3().inverted().transposed();colors=mesh.color_attributes.get('Color');uv=mesh.uv_layers.active
        for tri in mesh.loop_triangles:
            m=mesh.materials[tri.material_index];mw=word(m);materials[mw]=m
            # UV clipping and planar-pane reduction can leave collinear
            # slivers. Test the rounded coordinates actually written to OBJ.
            points=[Vector(tuple(round(x,6) for x in matrix@mesh.vertices[i].co)) for i in tri.vertices]
            if (points[1]-points[0]).cross(points[2]-points[0]).length_squared<1e-10:continue
            key=(surface(m),tuple(sorted(tuple(int(math.copysign(math.floor(abs(x)*10000+.5),x)) for x in p) for p in points)))
            if key in faces:continue
            faces.add(key)
            if mw!=last:lines.append('usemtl rage_'+str(mw));last=mw
            # Curved glazing can leave tiny rim triangles whose interpolated
            # corner normals point through the surface. Use their geometric
            # normal rather than exporting inverted lighting.
            face_normal=(points[1]-points[0]).cross(points[2]-points[0]).normalized()
            corner_sum=sum(((normals@mesh.corner_normals[li].vector).normalized() for li in tri.loops),Vector())
            inverted=corner_sum.dot(face_normal)<-.01
            indices=[]
            for li in tri.loops:
                loop=mesh.loops[li];v=matrix@mesh.vertices[loop.vertex_index].co;n=(normals@mesh.corner_normals[li].vector).normalized()
                if inverted:n=face_normal
                color=colors.data[li if colors.domain=='CORNER' else loop.vertex_index].color if colors else (1,1,1,1)
                t=uv.data[li].uv if uv else (.5,.5)
                records=('v '+' '.join(f'{x:.6f}' for x in v)+' '+' '.join(f'{min(1,max(0,srgb(x))):.6f}' for x in color[:3]),f'vt {t[0]:.6f} {t[1]:.6f}','vn '+' '.join(f'{x:.6f}' for x in n))
                if records not in vertices:vertices[records]=len(vertices)+1;lines.extend(records)
                indices.append(vertices[records])
            lines.append('f '+' '.join(f'{i}/{i}/{i}' for i in indices));count+=1
        bpy.data.meshes.remove(mesh)
    text='\n'.join(lines)+'\n'
    if not path.exists() or path.read_text()!=text:path.write_text(text)
    mtl=path.with_suffix('.mtl');text='\n'.join(f'newmtl rage_{m}\nKd 1 1 1\nd 1\n' for m in materials)
    if not mtl.exists() or mtl.read_text()!=text:mtl.write_text(text)
    return count

def studio(car,parts,previews,key=None):
    key=key or car
    scene=bpy.context.scene
    keep=set(parts+previews)
    for o in scene.objects:
        o.hide_render=o not in keep;o.hide_set(o not in keep)
    floor=Geometry();floor.box((0,-45,170),(2200,3,2200),(.075,.083,.095));f=floor.object('Studio floor',[material('Studio floor',7,(.1,.1,.1))])
    scene.world=bpy.data.worlds.new('Neutral studio');scene.world.use_nodes=True;scene.world.node_tree.nodes['Background'].inputs[0].default_value=(.18,.20,.24,1);scene.world.node_tree.nodes['Background'].inputs[1].default_value=.35
    target=Vector((0,-160,45))
    for name,loc,power,size in [('Key',(-430,-270,650),14000000,650),('Rim',(450,200,490),18000000,550),('Front',(100,-650,290),8500000,420)]:
        d=bpy.data.lights.new(name,'AREA');d.energy=power;d.shape='DISK';d.size=size;o=bpy.data.objects.new(name,d);scene.collection.objects.link(o);o.location=loc;o.rotation_euler=(target-o.location).to_track_quat('-Z','Y').to_euler()
    d=bpy.data.cameras.new('Review camera');d.clip_end=10000;cam=bpy.data.objects.new('Review camera',d);scene.collection.objects.link(cam);scene.camera=cam;cam.location=(680,-850,365);cam.rotation_euler=(target-cam.location).to_track_quat('-Z','Y').to_euler();d.type='ORTHO';d.ortho_scale={'esperanza':800,'pegase':690,'erriso':650,'abeille':730,'vainqure':780,'fatalita':780,'ghepardo':840,'istante':840,'bulshade':800,'squaldon':850,'hijack':880,'bayonet':860,'acceron':880,'compacta':760,'compactb':760,'compactc':760,'compacta_middle':840,'compactb_middle':840,'compactc_middle':840,'compacta_late':840,'compactb_late':840,'compactc_late':840}[car]
    scene.render.engine='CYCLES';scene.cycles.samples=24;scene.cycles.use_denoising=True
    scene.render.resolution_x=1400;scene.render.resolution_y=900;scene.render.resolution_percentage=100
    scene.view_settings.view_transform='AgX'
    scene.render.image_settings.file_format='PNG';scene.render.filepath=str(EVIDENCE/(key+'-front.png'))
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT/(key+'.blend')),compress=True)
    if RENDER:bpy.ops.render.render(write_still=True)
    cam.location=(-650,570,310);cam.rotation_euler=(target-cam.location).to_track_quat('-Z','Y').to_euler();scene.render.filepath=str(EVIDENCE/(key+'-rear.png'))
    if RENDER:bpy.ops.render.render(write_still=True)

def main():
    bpy.context.preferences.filepaths.save_version=0
    global RENDER
    args=argparse.ArgumentParser();args.add_argument('--car',choices=['esperanza','pegase','erriso','abeille','vainqure','fatalita','ghepardo','istante','bulshade','squaldon','hijack','bayonet','acceron']);args.add_argument('--no-render',action='store_true');args.add_argument('--upgrades',action='store_true')
    options=args.parse_args(sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else []);selected=options.car;RENDER=not options.no_render
    OUT.mkdir(parents=True,exist_ok=True);EVIDENCE.mkdir(parents=True,exist_ok=True)
    report=OUT/'authoring-report.json';summary=json.loads(report.read_text()) if report.exists() else {}
    models=[(car,source,body,None,car) for car,source,body in [('esperanza','assets/cars/esperanza-rounded.blend','Esperanza_rounded_body'),('pegase','assets/cars/rounded/pegase-body.blend','pegase_body_rounded_body.001'),('erriso','assets/cars/rounded/erriso-body.blend','errisoBody_rounded_body.001'),('abeille','assets/cars/rounded/abeille-body.blend','abeille_body_rounded_body.004'),('vainqure','assets/cars/rounded/vainqure-body.blend','vainqure_body_rounded_body.001'),('fatalita','assets/cars/rounded/fatalita-body.blend','fatalita_body_rounded_body.001'),('ghepardo','assets/cars/rounded/ghepardo-body.blend','ghepardo_body_rounded_body.001'),('istante','assets/cars/rounded/istante-body.blend','istante_body_rounded_body.001'),('bulshade','assets/cars/rounded/bulshade-body.blend','bulshade_body_rounded_body.001'),('squaldon','assets/cars/rounded/squaldon-body.blend','squaldon_body_rounded_body.001'),('hijack','assets/cars/rounded/hijack-body.blend','hijack_body_rounded_body.001'),('bayonet','assets/cars/rounded/bayonet-body.blend','bayonet_body_rounded_body.001'),('acceron','assets/cars/rounded/acceron-body.blend','acceron_body_rounded_body.001')]]
    if options.upgrades:
        models=[(m['name'].lower(),m['body']['blend'],m['body']['object'],m['sourceBank'],Path(m['body']['path']).stem) for m in CAT if m['name'].lower() in ('erriso','abeille','pegase','esperanza','fatalita','istante','hijack','bayonet','acceron') and 'player-grade' in m['scene']]
    for car,source,body,bank,key in models:
        if selected and car!=selected:continue
        bpy.ops.wm.open_mainfile(filepath=str(ROOT/source));o=bpy.data.objects[body];o.hide_set(False);o.hide_render=False
        mats={'glass':material('Laminated glass',6,(.6,.8,.85)),'interior':material('Cabin and seals',7,(.03,.04,.05)),'rubber':material('Rubber',9,(.022,.026,.031),0),'metal':material('Machined alloy',10,(.45,.47,.5),0)}
        parts=prepare_body(o,mats,car,bank);summary[key]={'bodyTriangles':export(parts,OUT/(key+'-body.obj')),'source':source,'wheels':[],'farWheels':[]}
        farparts=[p for p in parts if not any(s in p.name for s in ['cockpit','hardware','window_seals'])]
        dark=Geometry();half,front,rear={'pegase':(48,120,5),'esperanza':(88,250,-20),'erriso':(73,215,-8),'abeille':(89,249,7),'vainqure':(50,280,159),'fatalita':(76,240,34),'ghepardo':(36,326,234),'istante':(89,310,144),'bulshade':(71,206,-21),'squaldon':(86,311,114),'hijack':(101,306,146),'bayonet':(81,190,25),'acceron':(94,263,-23)}[car]
        dark.box((0,83 if car=='bulshade' else 70 if car=='hijack' else 45,(front+rear)*.5),(half*2,25,front-rear),(.018,.023,.03))
        farparts.append(dark.object(car+'_cockpit_lod',[mats['interior']]))
        summary[key]['bodyLodTriangles']=export(farparts,OUT/(key+'-body-lod.obj'))
        meta=next((m for m in CAT if m['name'].lower()==car and m['sourceBank']==(bank or {'esperanza':28,'pegase':24,'erriso':10,'abeille':18,'vainqure':68,'fatalita':56,'ghepardo':66,'istante':62,'bulshade':70,'squaldon':72,'hijack':52,'bayonet':46,'acceron':38}[car])),None)
        previews=[];wheel_exports={}
        for part in range(2,22):
            if car=='esperanza' and bank is None:
                src=bpy.data.objects['Esperanza_rounded_wheel_'+str(part)];bounds=[[min(v.co[i] for v in src.data.vertices),max(v.co[i] for v in src.data.vertices)] for i in range(3)];r=43
            else:
                info=next(x for x in meta['wheels'] if x['submesh']==part);bounds=info['originalBounds'];r=info['radius']
            width=(bounds[0][1]-bounds[0][0])*.5
            if width>50:
                w=20 if car=='esperanza' and bank is None else (next(x for x in meta['wheels'] if x['submesh']==2)['originalBounds'][0][1]-next(x for x in meta['wheels'] if x['submesh']==2)['originalBounds'][0][0])*.5;centers=[bounds[0][0]+w,bounds[0][1]-w]
            else:w=width;centers=[(bounds[0][0]+bounds[0][1])*.5]
            wh=wheel(car+'_wheel_'+str(part),r,w,centers,mats,part>=12,car in ('pegase','abeille'))
            wheel_key=(r,w,tuple(centers),part>=12)
            if wheel_key not in wheel_exports:
                path=key+'-wheel'+str(part)+'.obj';tris=export([wh],OUT/path);wheel_exports[wheel_key]=(path,tris)
            path,tris=wheel_exports[wheel_key]
            summary[key]['wheels'].append({'part':part,'path':path,'triangles':tris,'radius':r,'halfWidth':w})
            if part in (2,3):
                far=wheel(car+'_wheel_far_'+str(part),r,w,centers,mats,lod=True)
                farpath=key+'-wheel'+str(part+2)+'.obj'
                summary[key]['farWheels'].append({'part':part+2,'path':farpath,'triangles':export([far],OUT/farpath)})
                far.hide_render=True;far.hide_set(True)
            wh.hide_render=True;wh.hide_set(True)
            if part==2:
                front=(123,0,368) if car=='esperanza' and bank is None else tuple(meta['frontWheelCenter'])
                for side in [-1,1]:
                    p=wh.copy();p.data=wh.data.copy();bpy.context.collection.objects.link(p);p.matrix_world=ROT@Matrix.Translation((side*front[0],front[1],front[2]))@Matrix.Rotation(PI if side<0 else 0,4,'Y');p.hide_render=False;p.hide_set(False);previews.append(p)
            elif part==3:
                p=wh.copy();p.data=wh.data.copy();bpy.context.collection.objects.link(p);p.hide_render=False;p.hide_set(False);previews.append(p)
        studio(car,parts,previews,key)
    (OUT/'authoring-report.json').write_text(json.dumps(summary,indent=2)+'\n')
    expected={w['path'] for c in summary.values() for w in c['wheels']+c.get('farWheels',[])}
    for path in OUT.glob('*-wheel*.obj'):
        if path.name not in expected:path.unlink();path.with_suffix('.mtl').unlink(missing_ok=True)
if __name__=='__main__':main()
