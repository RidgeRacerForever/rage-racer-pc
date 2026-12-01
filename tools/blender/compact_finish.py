"""Offline finishing for the compact fleet; not a runtime dependency."""
import realistic_cars as r

def closed_wing(o, key):
    """Replace the retail wing's overlapping front/back sheets with closed solids.

    Coordinates retain the original upper outline. Thickness grows inward and
    unaffected body corner normals survive removal of the source triangles.
    """
    if key not in ('compactb-rival-middle', 'compactb-rival-late',
                   'compactc-rival-middle', 'compactc-rival-late'):
        return []
    c = key.startswith('compactc')
    wr, yr, zr, wf, yf, zf = (110,120,-138,112,116,-108) if c else (113,93,-127,116,89,-97)
    mesh=o.data
    selected=[f for f in mesh.polygons
              if r.surface(mesh.materials[f.material_index])==8
              and all(mesh.vertices[i].co.y>75 and mesh.vertices[i].co.z<-60
                      and (abs(mesh.vertices[i].co.x)>100 or mesh.vertices[i].co.y>=yf-.1)
                      for i in f.vertices)]
    if len(selected)!=20:
        raise RuntimeError(f'{key}: expected 20 overlapping wing faces, got {len(selected)}')
    mat=mesh.materials[selected[0].material_index]
    normal_field={tuple(sorted(tuple(mesh.vertices[i].co) for i in f.vertices)):
                  {tuple(mesh.vertices[mesh.loops[li].vertex_index].co):mesh.corner_normals[li].vector.copy()
                   for li in f.loop_indices} for f in mesh.polygons}
    bm=r.bmesh.new();bm.from_mesh(mesh);bm.faces.ensure_lookup_table()
    r.bmesh.ops.delete(bm,geom=[bm.faces[f.index] for f in selected],context='FACES')
    bm.to_mesh(mesh);bm.free();mesh.update()
    normals=[n.vector.copy() for n in mesh.corner_normals]
    for f in mesh.polygons:
        field=normal_field[tuple(sorted(tuple(mesh.vertices[i].co) for i in f.vertices))]
        for li in f.loop_indices:
            normals[li]=field[tuple(mesh.vertices[mesh.loops[li].vertex_index].co)]
    mesh.normals_split_custom_set(normals)
    g=r.Geometry()
    def shell(a,b):
        g.poly(a,(1,1,1));g.poly(list(reversed(b)),(1,1,1))
        for i in range(len(a)):
            j=(i+1)%len(a);g.poly([a[i],b[i],b[j],a[j]],(1,1,1))
    top=[(-wr,yr,zr),(wr,yr,zr),(wf,yf,zf),(-wf,yf,zf)]
    shell(top,[(x,y-1.2,z) for x,y,z in top])
    for side in (-1,1):
        outline=[(side*123,77,-80),(side*122,76,-124),(side*wr,yr-1.2,zr),(side*wf,yf-1.2,zf)]
        a=[(x+side*.4,y,z) for x,y,z in outline]
        b=[(x-side*.4,y,z) for x,y,z in outline]
        if side<0:a.reverse();b.reverse()
        shell(a,b)
    wing=g.object(key+'_closed_wing',[mat])
    # The late C atlas puts an orange livery swatch at the left edge.
    paint_uv=(.25,.43) if key=='compactc-rival-late' else (.02,.43)
    for uv in wing.data.uv_layers.active.data:uv.uv=paint_uv
    # Each cap/support is closed; orient all connected components outwards.
    bm=r.bmesh.new();bm.from_mesh(wing.data)
    r.bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    if any(len(e.link_faces)!=2 for e in bm.edges):
        raise RuntimeError(key+': replacement wing has an open or non-manifold edge')
    bm.to_mesh(wing.data);bm.free()
    print('COMPACT_CLOSED_WING',key,len(selected),'faces replaced',flush=True)
    return [wing]

def plain_hood(o,key):
    """The club C hood/roof sample is flat paint, not a grille UV island."""
    if key!='compactc-rival-early':return
    mesh=o.data;uv=mesh.uv_layers.active.data;changed=0
    for face in mesh.polygons:
        mat=mesh.materials[face.material_index]
        if r.surface(mat)!=8 or r.word(mat)&63!=25:continue
        coords=[uv[li].uv.copy() for li in face.loop_indices]
        if all(0<=t.x<=.375 and .375<=t.y<=.407 for t in coords):
            for li in face.loop_indices:uv[li].uv=(.02,.43)
            changed+=1
    if changed<20:raise RuntimeError('Compact C flat paint selection missed the hood')
    print('COMPACT_PLAIN_HOOD',key,changed,flush=True)
