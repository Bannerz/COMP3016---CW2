"""Build a shared torch model and place it against interior wall geometry."""
import math
from collections import defaultdict
from pathlib import Path

import bpy
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree


def wall_mounts(parts, bounds, large):
    vertices, faces = [], []
    for part in parts:
        if part['door']:
            continue
        mesh = part['mesh']
        offset = len(vertices)
        vertices.extend(part['matrix'] @ vertex.co for vertex in mesh.vertices)
        for face in mesh.polygons:
            material = mesh.materials[face.material_index] if mesh.materials else None
            if material and any(word in material.name.lower() for word in ('glass', 'glazing')):
                continue
            faces.append(tuple(offset + index for index in face.vertices))
    if not faces:
        return []
    walls = BVHTree.FromPolygons(vertices, faces)
    lo, hi = bounds
    up = Vector((0, 0, 1))
    sides = [Vector(direction) for direction in ((1, 0, 0), (0, 1, 0), (-1, 0, 0), (0, -1, 0))]
    floors = defaultdict(list)
    steps = max(5, min(19, math.ceil(max(hi[i] - lo[i] for i in (0, 1)) / 2)))
    for u in range(1, steps):
        for v in range(1, steps):
            probe = Vector((lo[0] + (hi[0] - lo[0]) * u / steps,
                            lo[1] + (hi[1] - lo[1]) * v / steps, hi[2] + 0.1))
            floor_levels = []
            while probe.z > lo[2]:
                floor, normal, _, _ = walls.ray_cast(probe, -up)
                if floor is None:
                    break
                probe.z = floor.z - 0.03
                if normal.z < 0.70:
                    continue
                nearby = (sides[0] * 0.30, sides[1] * 0.30, sides[2] * 0.30, sides[3] * 0.30)
                supported = [walls.ray_cast(floor + offset + up * 0.12, -up, 0.24)[0]
                             for offset in nearby]
                if sum(p is not None and abs(p.z - floor.z) < 0.10 for p in supported) < 3:
                    continue
                floor_levels.append(floor)
            if not any(abs(floor.z) < 0.35 for floor in floor_levels):
                # Some sheds and workshops have a dirt floor supplied by the terrain.
                floor_levels.append(Vector((probe.x, probe.y, 0.0)))
            for floor in sorted(floor_levels, key=lambda point: point.z):
                mount_height = floor + up * 1.32
                roof, _, _, _ = walls.ray_cast(floor + up * 0.12, up)
                if roof is None or roof.z - floor.z < 2.16:
                    continue
                hits = [walls.ray_cast(mount_height, direction, 8.0) for direction in sides]
                if sum(hit[0] is not None for hit in hits) < 3:
                    continue
                for direction, (point, normal, _, distance) in zip(sides, hits):
                    if point is None or not 0.55 < distance < 7 or normal.dot(direction) > -0.86:
                        continue
                    # Check the wall spans the bracket and flame, and avoid window edges.
                    samples = (up * 0.78, -up * 0.23, up.cross(direction) * 0.16, -up.cross(direction) * 0.16)
                    checks = [walls.ray_cast(mount_height + offset, direction, distance + 0.15) for offset in samples]
                    if any(hit[0] is None or abs(hit[3] - distance) > 0.15 for hit in checks):
                        continue
                    inward = Vector((normal.x, normal.y, 0)).normalized()
                    floors[round(floor.z / 0.8)].append((abs(distance - 2.5), point, inward))
    mounts = []
    for _, candidates in sorted(floors.items()):
        if len(mounts) >= (30 if large else 4):
            break
        selected = []
        for _, point, inward in sorted(candidates, key=lambda candidate: candidate[0]):
            if any((point - old).length < 4.2 for old in selected):
                continue
            if any(abs(point.z - old.z) < 1.35 and (point.xy - old.xy).length < 4.2 for old, _ in mounts):
                continue
            mounts.append((point, inward))
            selected.append(point)
            if len(selected) == (10 if large else 2):
                break
    return mounts


def candle_flames(parts):
    for part in parts:
        mesh = part['mesh']
        flame_slots = {i for i, material in enumerate(mesh.materials)
                       if material and material.name.startswith('Candles |') and 'flame' in material.name}
        edges = defaultdict(set)
        for polygon in mesh.polygons:
            if polygon.material_index not in flame_slots:
                continue
            a = polygon.vertices[0]
            for b in polygon.vertices[1:]:
                edges[a].add(b)
                edges[b].add(a)
        while edges:
            pending = [next(iter(edges))]
            points = []
            while pending:
                index = pending.pop()
                if index in edges:
                    pending.extend(edges.pop(index))
                    points.append(part['matrix'] @ mesh.vertices[index].co)
            if len(points) > 3:
                yield Vector(((min(v.x for v in points) + max(v.x for v in points)) / 2,
                              (min(v.y for v in points) + max(v.y for v in points)) / 2,
                              min(v.z for v in points)))


def fire_mesh(name, pieces):
    vertices, faces, slots, materials = [], [], [], []
    for start, end, rings, material_name, colour, sides in pieces:
        if material_name not in [m.name for m in materials]:
            material = bpy.data.materials.get(material_name) or bpy.data.materials.new(material_name)
            material.diffuse_color = (*colour, 1)
            material.use_nodes = True
            surface = material.node_tree.nodes.get('Principled BSDF')
            surface.inputs['Base Color'].default_value = (*colour, 1)
            surface.inputs['Roughness'].default_value = 0.76
            if material_name.startswith('Fire |'):
                surface.inputs['Emission Color'].default_value = (*colour, 1)
                surface.inputs['Emission Strength'].default_value = 1.0
            materials.append(material)
        slot = next(i for i, m in enumerate(materials) if m.name == material_name)
        start, end = Vector(start), Vector(end)
        axis = (end - start).normalized()
        tangent = axis.cross(Vector((0, 1, 0))).normalized()
        bitangent = axis.cross(tangent)
        offset = len(vertices)
        for fraction, radius in rings:
            centre = start.lerp(end, fraction)
            for i in range(sides):
                angle = math.tau * i / sides
                vertices.append(centre + radius * (math.cos(angle) * tangent + math.sin(angle) * bitangent))
        faces.append(tuple(offset + i for i in reversed(range(sides))))
        slots.append(slot)
        for row in range(len(rings) - 1):
            for i in range(sides):
                a, b = offset + row * sides + i, offset + row * sides + (i + 1) % sides
                faces.append((a, b, b + sides, a + sides))
                slots.append(slot)
        faces.append(tuple(offset + (len(rings) - 1) * sides + i for i in range(sides)))
        slots.append(slot)
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(vertices, [], faces)
    for material in materials:
        mesh.materials.append(material)
    for polygon, slot in zip(mesh.polygons, slots):
        polygon.material_index = slot
    return mesh


def export_fire(path, templates, records):
    previous = bpy.context.window.scene
    scene = bpy.data.scenes.new('Building fire')
    bpy.context.window.scene = scene
    try:
        iron = ('Torch | blackened iron', (0.055, 0.044, 0.036))
        oak = ('Torch | charred oak', (0.16, 0.066, 0.023))
        fixture = fire_mesh('Wall torch and iron sconce', [
            ((0, -0.03, 0.09), (0, 0.025, 0.09), [(0, 0.17), (1, 0.17)], *iron, 8),
            ((0, 0, 0.06), (0, 0.30, 0.20), [(0, 0.045), (1, 0.048)], *iron, 8),
            ((0, 0.16, -0.22), (0, 0.37, 0.47), [(0, 0.043), (0.75, 0.050), (1, 0.086)], *oak, 8),
            ((0, 0.25, 0.10), (0, 0.28, 0.24), [(0, 0.065), (1, 0.073)], *iron, 10),
            ((0, 0.34, 0.38), (0, 0.38, 0.49), [(0, 0.078), (1, 0.106)], *iron, 10),
        ])
        flame = fire_mesh('Flickering flame', [
            ((0, 0, 0), (0.035, 0, 0.39), [(0, 0.072), (0.30, 0.101), (0.57, 0.069), (1, 0.003)],
             'Fire | amber', (1, 0.22, 0.015), 9),
            ((-0.055, 0, 0.01), (-0.085, 0.025, 0.26), [(0, 0.036), (0.36, 0.060), (1, 0.003)],
             'Fire | gold', (1, 0.58, 0.10), 7),
        ])

        def add(name, mesh, transform):
            obj = bpy.data.objects.new(name, mesh)
            scene.collection.objects.link(obj)
            obj.matrix_world = transform

        mounts, candles = {}, {}
        for key, template in templates.items():
            bounds = template['bounds']
            large = template['entry']['kind'] == 'church' or max(bounds[1][i] - bounds[0][i] for i in (0, 1)) > 14
            mounts[key] = wall_mounts(template['parts'], bounds, large)
            if template['entry']['kind'] == 'church':
                positions = {}
                for p in candle_flames(template['parts']):
                    positions.setdefault((round(p.x, 1), round(p.y, 1)), p)
                candles[key] = list(positions.values())
            print('FIRE_TEMPLATE', key, len(mounts[key]), len(candles.get(key, [])), flush=True)

        torches = candle_count = 0
        for record in records:
            key, matrix = record['template'], record['matrix']
            for point, inward in mounts.get(key, []):
                turn = math.atan2(-inward.x, inward.y)
                transform = matrix @ Matrix.Translation(point + inward * 0.017) @ Matrix.Rotation(turn, 4, 'Z')
                add('Wall torch', fixture, transform)
                add('Torch flame', flame, transform @ Matrix.Translation((0, 0.374, 0.47)))
                add('Torch light', None, transform @ Matrix.Translation((0, 0.45, 0.62)))
                torches += 1
            clusters = []
            for point in candles.get(key, []):
                add('Candle flame', flame, matrix @ Matrix.Translation(point)
                    @ Matrix.Diagonal((0.24, 0.24, 0.43, 1)))
                for cluster in clusters:
                    if (point - cluster[0]).length < 3.2:
                        cluster.append(point)
                        break
                else:
                    clusters.append([point])
                candle_count += 1
            for cluster in clusters:
                centre = sum(cluster, Vector((0, 0, 0))) / len(cluster)
                add('Candle light', None, matrix @ Matrix.Translation(centre + Vector((0, 0, 0.08))))

        path = Path(path)
        bpy.ops.export_scene.gltf(filepath=str(path), export_format='GLB', use_active_scene=True,
                                  export_animations=False)
        print('INTERIOR_FIRE', torches, 'wall torches,', candle_count, 'candle flames', flush=True)
    finally:
        bpy.context.window.scene = previous
        bpy.data.scenes.remove(scene)
