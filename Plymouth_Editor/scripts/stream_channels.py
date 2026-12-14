"""Finish the two authored stream ribbons and fit their banks in the exported scene."""

import math

import bpy

from mathutils import Vector

from ravine_stone import cleft, westbrook


def stream_sections(obj):
    mesh = obj.data
    count = len(mesh.vertices)
    if count < 4 or count % 2 or len(mesh.polygons) != count // 2 - 1:
        return []
    if any(tuple(face.vertices) != (2*i, 2*i+1, 2*i+3, 2*i+2) for i, face in enumerate(mesh.polygons)):
        return []
    return [(obj.matrix_world @ mesh.vertices[i].co, obj.matrix_world @ mesh.vertices[i+1].co)
            for i in range(0, count, 2)]


def bank_material():
    name = 'Stream bank | gravel and wet earth'
    material = bpy.data.materials.get(name)
    if material:
        return material
    material = bpy.data.materials.new(name)
    material.diffuse_color = (.18, .15, .09, 1)
    material.use_nodes = True
    node = material.node_tree.nodes.new('ShaderNodeVertexColor')
    node.layer_name = 'Bank profile'
    material.node_tree.links.new(node.outputs['Color'],
                                 material.node_tree.nodes.get('Principled BSDF').inputs['Base Color'])
    return material


def fit_cleft(obj, terrain_height):
    x, y, _ = obj.matrix_world.translation
    vertices, faces, colours = cleft(x, y, terrain_height)
    inverse = obj.matrix_world.inverted()
    data = bpy.data.meshes.new(obj.name + ' | fractured beds')
    data.from_pydata([inverse @ Vector(p) for p in vertices], [], faces)
    data.update()
    apply_profile(data, colours)
    obj.data = data
    obj['collision_kind'] = 'triangles'


def apply_profile(data, colours):
    for face in data.polygons:
        face.use_smooth = True
    profile = data.color_attributes.new(name='Bank profile', type='FLOAT_COLOR', domain='POINT')
    profile.data.foreach_set('color', [channel for colour in colours for channel in colour])
    data.color_attributes.active_color = profile
    data.materials.append(bank_material())


def fit_stream(obj, collection, terrain_height, sea_level):
    source = stream_sections(obj)
    if not source:
        return None

    original = obj.data
    inverse = obj.matrix_world.inverted()
    rows = [source[0]]
    for (a, b), (c, d) in zip(source, source[1:]):
        rows.extend(((a.lerp(c, .5), b.lerp(d, .5)), (c, d)))
    water, distances, widths = [], [], []
    banks = [[], []]
    travel = distance = 0.
    previous = (rows[0][0]+rows[0][1])*.5
    seed = .017 * rows[0][0].x
    for left, right in rows:
        centre = (left+right)*.5
        step = (centre-previous).length
        distance += step
        previous = centre
        direction = (right-left).xy.normalized()
        # Each bank meanders independently around the authored channel.
        adjusted = []
        for side, point in enumerate((left, right)):
            sign = side*2-1
            phase = distance + 17.4*side
            scallop = (.27*math.sin(.69*phase+seed) + .17*math.sin(1.27*phase-2*seed)
                       + .31*math.sin(.11*phase+1.1*side) + .19*math.sin(.037*phase+seed))
            edge = point.copy()
            edge.xy += direction * sign * scallop
            adjusted.append(edge)
            bank = []
            shore_fade = max(0., min(1., (edge.z-sea_level-.015)/.44))
            lump = .045*math.sin(phase*1.1+seed)
            for offset, elevation, wet in ((-.46,-.22,1.),(-.15,-.065,1.),
                                           (.12,.095,.84),(.51,.12,.38),(1.60,-.055,0.)):
                p = edge.copy()
                p.xy += direction * sign * offset
                bed = terrain_height(p.x,p.y)
                if wet > 0.:
                    p.z = bed + shore_fade * (max(bed-.018, edge.z+elevation+lump*wet)-bed)
                else:
                    p.z = bed + elevation
                bank.append((p,wet))
            banks[side].append((shore_fade,bank))
        channel_width = (adjusted[1]-adjusted[0]).xy.length
        travel += step * max(.54, channel_width / 3.45)
        widths.append(channel_width)
        distances.append(travel)
        water.extend(tuple(inverse @ v) for v in adjusted)

    mesh = bpy.data.meshes.new(obj.name + ' | fitted water')
    mesh.from_pydata(water, [], [(i,i+1,i+3,i+2) for i in range(0,len(water)-2,2)])
    for material in original.materials:
        mesh.materials.append(material)
    flow = mesh.uv_layers.new(name='Stream flow')
    for loop in mesh.loops:
        i = loop.vertex_index
        flow.data[loop.index].uv = (distances[i//2],float(i%2))
    obj.data = mesh

    chunks = triangles = 0
    for side, bank in enumerate(banks):
        for start in range(0,len(bank)-1,48):
            rows = bank[start:start+49]
            vertices = [tuple(p) for _,row in rows for p,_ in row]
            colours = [(wet,wet,wet,1.) for _,row in rows for _,wet in row]
            faces = []
            for i in range(len(rows)-1):
                if max(rows[i][0],rows[i+1][0]) <= 0.:
                    continue
                for j in range(4):
                    a = i*5+j
                    face = (a,a+1,a+6,a+5)
                    faces.append(face if side else face[::-1])
            if not faces:
                continue
            # Orient the strip before appending independently wound closed stones.
            a, b, c, _ = (Vector(vertices[i]) for i in faces[0])
            if (b-a).cross(c-a).z < 0:
                faces = [f[::-1] for f in faces]
            smooth_count = len(faces)
            if obj.name.startswith('Westbrook |'):
                westbrook(vertices, faces, colours, side, start, terrain_height)
            data = bpy.data.meshes.new(f'{obj.name} | bank {side} {start}')
            data.from_pydata(vertices, [], faces)
            data.update()
            apply_profile(data, colours)
            bank_obj = bpy.data.objects.new(data.name,data)
            collection.objects.link(bank_obj)
            bank_obj['collision_kind'] = 'triangles'
            triangles += len(faces) + smooth_count
            chunks += 1

    return {'sections':len(distances), 'bank_chunks':chunks, 'bank_triangles':triangles,
            'min_width':round(min(widths),2), 'max_width':round(max(widths),2)}
