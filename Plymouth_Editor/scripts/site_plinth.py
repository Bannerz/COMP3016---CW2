"""Recover the stone courses at the base of an edited building template."""
import numpy as np


def plinth_profile(parts, footprint, key):
    # A joined Body can include both the ground floor and projecting eaves.
    # Fit planes from structural stone faces, ignoring little quoins and sills.
    planes = {}
    centre = [(a+b)*.5 for a,b in zip(*footprint)]
    for part in parts:
        mesh, matrix = part['mesh'], part['matrix']
        if not mesh.uv_layers.active:
            continue
        stone = {i for i,m in enumerate(mesh.materials) if m and
                 any(word in m.name.lower() for word in ('rubble', 'stone', 'granite'))
                 and 'soot' not in m.name.lower()}
        if not stone:
            continue
        for face in mesh.polygons:
            if face.material_index not in stone or face.area < .09:
                continue
            p = matrix @ face.center
            if not -.35 <= p.z <= .72:
                continue
            vertices = [matrix @ mesh.vertices[i].co for i in face.vertices]
            axis = min((0,1), key=lambda a: max(v[a] for v in vertices)-min(v[a] for v in vertices))
            if max(abs(v[axis]-p[axis]) for v in vertices) > .005:
                continue
            side = int(p[axis] > centre[axis])
            span = footprint[1][axis]-footprint[0][axis]
            if abs(p[axis]-centre[axis]) < .29*span:
                continue
            uv = [mesh.uv_layers.active.data[i].uv.copy() for i in face.loop_indices]
            section = (axis, side, round(p[axis], 3))
            planes.setdefault(section, []).append((face.area, vertices, uv, mesh.materials[face.material_index]))
    mapping = {}
    for axis, side in ((0,0),(0,1),(1,0),(1,1)):
        choices = [(sum(f[0] for f in faces), coord, faces)
                   for (a,s,coord),faces in planes.items() if (a,s)==(axis,side)]
        if not choices:
            continue
        largest = max(c[0] for c in choices)
        _,coord,faces = max((c for c in choices if c[0] >= .6*largest),
                            key=lambda c: abs(c[1]-centre[axis]))
        _,vertices,uv,mat = max(faces,key=lambda f:f[0])
        rows = [[v[1-axis],v.z,1.] for v in vertices]
        projection = np.linalg.lstsq(rows, np.array(uv), rcond=None)[0]
        if .04 < np.linalg.norm(projection[:2]) < 3:
            mapping[axis,side] = (coord,mat,projection)
    # Retain bespoke supports for the mill wheel, circular and irregular sites.
    if len(mapping)==4 and key not in ('Trade_Watermill','Trade_Windmill','Trade_Plymouth_Castle',
                                     'Church_St_Andrews_Minster'):
        for axis in (0,1):
            lo,hi = [mapping[axis,s][0] for s in (0,1)]
            if hi-lo >= .68*(footprint[1][axis]-footprint[0][axis]):
                footprint[0][axis], footprint[1][axis] = lo,hi
    return mapping


def dress_footing(ob, record, template):
    """Continue each wall's UV projection in local space, including mirrored sides."""
    local = record['matrix'].inverted()
    mesh = ob.data
    mesh.materials.clear()
    layer = mesh.uv_layers.new(name='StoneUV')
    slots = []
    sides = [None, None, (1,0), (0,1), (1,1), (0,0)]
    for face,side in zip(mesh.polygons,sides):
        profile = template['plinth'].get(side)
        mat = profile[1] if profile else template['stones'][0]
        if mat not in slots:
            slots.append(mat)
            mesh.materials.append(mat)
        face.material_index = slots.index(mat)
        for loop in face.loop_indices:
            p = local @ mesh.vertices[mesh.loops[loop].vertex_index].co
            if side is None:
                uv = (p.x/2.7,p.y/2.7)
            elif profile:
                uv = np.array([p[1-side[0]],p.z,1.]) @ profile[2]
            else:
                uv = (p[1-side[0]]/2.7,p.z/2.7)
            layer.data[loop].uv = uv
    ob['collision_kind'] = 'triangles'
    ob['replacement_source'] = 'Fitted stone plinth'
    ob['asset_role'] = 'masonry'
