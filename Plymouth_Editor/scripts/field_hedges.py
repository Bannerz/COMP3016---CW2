"""Build shared field-hedge meshes and fit them beside existing boundaries."""

import json
import math
import struct
from collections import Counter, defaultdict
from itertools import product
from random import Random

import bpy
import numpy as np
from mathutils import Matrix, Quaternion, Vector

from landscape_polish import mask_sampler
from boundary_saplings import BoundarySaplings, planning_matrix


CLEARANCE = 0.16
MIN_PLANT_SPACING_SQUARED = .6 ** 2
HEDGE_VARIANTS = (
    ('Low laid hawthorn', 51, 1.30, .51),
    ('Tall hawthorn', 28, 1.79, .54),
    ('Blackthorn hedge', 42, 1.60, .49),
    ('Mixed Devon hedge', 67, 1.48, .59),
)


def bounds(points):
    axes = list(zip(*points))
    return tuple(min(axis) for axis in axes), tuple(max(axis) for axis in axes)


def corner_points(lo, hi):
    return [Vector(point) for point in product(*zip(lo, hi))]


class Clearance:
    def __init__(self):
        self.cells = defaultdict(list)
        self.active = set()

    def cells_for(self, box):
        lo, hi = box
        for i in range(math.floor(lo[0] / 8), math.floor(hi[0] / 8) + 1):
            for j in range(math.floor(lo[1] / 8), math.floor(hi[1] / 8) + 1):
                yield i, j

    def add(self, box, owner, kind):
        entry = (box, owner, kind)
        for cell in self.cells_for(box):
            if cell in self.active:
                self.cells[cell].append(entry)

    def obstruction(self, box, own_wall, joining_wall=None):
        lo, hi = box
        padded = (tuple(x - CLEARANCE for x in lo), tuple(x + CLEARANCE for x in hi))
        for cell in self.cells_for(padded):
            for (other_lo, other_hi), owner, kind in self.cells.get(cell, ()):
                if owner != own_wall and (joining_wall is None or owner != joining_wall) and all(
                    lo[i] < other_hi[i] + CLEARANCE and hi[i] > other_lo[i] - CLEARANCE for i in range(3)
                ):
                    return kind
        return None


def hedge_mesh(name, seed, height, width, saplings=None):
    # Preserve the original module envelopes so old placements and gap checks stay valid.
    if saplings is None:
        saplings = BoundarySaplings()
    rng = Random(seed)
    vertices = []

    # Wood and foliage are modelled separately so the bottom has visible stems.
    def stem(start, tip, radius):
        section = [Vector((math.cos(i*math.tau/4), math.sin(i*math.tau/4), 0)) * radius for i in range(4)]
        for a, b in zip(section, section[1:] + section[:1]):
            vertices.extend((start + a, start + b, tip + b*.28, tip + a*.28))

    for x in (-.72, -.44, -.09, .26, .58, .78):
        start = Vector((x, rng.uniform(-.12, .12), 0))
        tip = Vector((x + rng.uniform(-.22, .22), rng.uniform(-.30, .30), height * rng.uniform(.55, .76)))
        stem(start, tip, rng.uniform(.023, .043))
        for side in (-1, 1):
            branch = start.lerp(tip, rng.uniform(.30, .63))
            end = tip + Vector((rng.uniform(-.18, .18), side*.24, rng.uniform(-.13, .06)))
            stem(branch, end, .018)

    # Vary the height along each hedge and build a ragged silhouette from individual leaves.
    for _ in range(1700):
        x = rng.uniform(-1.05, 1.05)
        span = math.sqrt(max(0, 1 - (x / 1.17)**4))
        top = height * (.90 + .10 * math.sin(5*x + seed) + .04 * math.sin(13*x)) * span
        z = rng.uniform(.19, max(.20, top))
        fringe = (1 - .50 * (z / height)**3) * width * span
        y = rng.uniform(-fringe, fringe)
        origin = Vector((x, y, z))
        angle = rng.uniform(0, math.tau)
        tip = Vector((math.cos(angle), math.sin(angle), rng.uniform(-.85, .85))).normalized()
        length = rng.uniform(.092, .220)
        half_leaf = tip.cross(Vector((0, 0, 1))).normalized() * length * .53
        rng.randrange(4)  # Preserve the original footprint seed sequence.
        vertices.extend((origin - tip*length*.40, origin + half_leaf,
                         origin + tip*length*.60 + Vector((0, 0, .022)), origin - half_leaf))

    low, high = bounds(vertices)
    return saplings.fit_bounds(name, low, high), corner_points(low, high)


def index_woodland(path, clearance):
    if not path.is_file():
        return
    with path.open('rb') as source:
        _, _, _, size, tag = struct.unpack('<4sIII4s', source.read(20))
        if tag != b'JSON':
            raise ValueError(f'Invalid woodland GLB: {path}')
        gltf = json.loads(source.read(size))
    foliage = {}
    for i, mesh in enumerate(gltf['meshes']):
        if mesh['name'].startswith(('Understorey leaves', 'Young hazel', 'Canopy leaves')):
            positions = [gltf['accessors'][p['attributes']['POSITION']] for p in mesh['primitives']]
            lo = [min(p['min'][axis] for p in positions) for axis in range(3)]
            hi = [max(p['max'][axis] for p in positions) for axis in range(3)]
            foliage[i] = corner_points(lo, hi)
    def instances():
        if gltf['nodes'][0].get('name') == 'Prototype 0':
            data = path.with_suffix('.bin').read_bytes()
            tag, models, count = struct.unpack_from('<4sII', data)
            if tag != b'PWP1' or models != len(gltf['meshes']) or len(data) != 12 + count*52:
                raise ValueError(f'Invalid woodland placements: {path}')
            for index, *rows in struct.iter_unpack('<I12f', memoryview(data)[12:]):
                yield index, Matrix((rows[:4], rows[4:8], rows[8:], (0, 0, 0, 1)))
            return
        for node in gltf['nodes']:
            qx, qy, qz, qw = node.get('rotation', (0, 0, 0, 1))
            yield node.get('mesh'), Matrix.LocRotScale(Vector(node.get('translation', (0, 0, 0))),
                Quaternion((qw, qx, qy, qz)), Vector(node.get('scale', (1, 1, 1))))

    for index, transform in instances():
        corners = foliage.get(index)
        if corners is None:
            continue
        points = [transform @ p for p in corners]
        clearance.add(bounds((p.x, -p.z, p.y) for p in points), None, 'woodland foliage')


def guide_stations(points, stagger=0.):
    """Sample separate runs by distance, preserving the original breaks."""
    points = [Vector(point) for point in points]
    lengths = [(b-a).length for a,b in zip(points,points[1:])]
    travelled, station = 0.0, 2.35+stagger
    limit = sum(lengths)-2.35
    for a,b,length in zip(points,points[1:],lengths):
        if length < .001:
            continue
        while station < min(travelled+length,limit):
            yield a.lerp(b,(station-travelled)/length), math.atan2(b.y-a.y,b.x-a.x)
            station += 2.4
        travelled += length


def separated(first, second, axes):
    for axis in axes:
        a,b = [q.xy.dot(axis) for q in first],[q.xy.dot(axis) for q in second]
        if max(a)+CLEARANCE <= min(b) or max(b)+CLEARANCE <= min(a):
            return True
    return False


def authored_footprint(marker, matrix):
    footprint = planning_matrix(marker)
    footprint.translation = matrix.translation
    # Test the planting envelope so stretching adjacent leaf canopies can close the row.
    for axis in (0, 1):
        column = footprint.col[axis]
        if column.length > 1:
            footprint.col[axis] = column.normalized()
    return footprint


def hedge_row(source):
    boundary, sep, inner = source.rpartition(' | inner row ')
    return (boundary,int(inner)) if sep and inner in ('2','3') else (source,1)


def wall_gaps(walls):
    """Find breaks bounded by real wall ends, including joins between meshes."""
    ends = []
    gaps = []
    for wall in sorted(walls, key=lambda obj: obj.name):
        spans = [(wall.matrix_world @ Vector(a), wall.matrix_world @ Vector(b))
                 for a, b, *_ in json.loads(wall.get('editor_boundary_spans', '[]'))]
        if not spans:
            continue
        start, finish = spans[0]
        ends.append((start, (start-finish).xy.normalized(), wall.name))
        for (a, b), (c, d) in zip(spans, spans[1:]):
            delta = (c-b).xy
            if .32 < delta.length <= 16. and delta.normalized().dot((b-a).xy.normalized()) > .55:
                gaps.append((b, c, wall.name, wall.name))
            elif delta.length > .32:
                ends.extend(((b, (b-a).xy.normalized(), wall.name), (c, (c-d).xy.normalized(), wall.name)))
        start, finish = spans[-1]
        ends.append((finish, (finish-start).xy.normalized(), wall.name))
    pairs = []
    for i, (a, out, first) in enumerate(ends):
        for j in range(i+1, len(ends)):
            b, back, second = ends[j]
            distance = (b-a).xy.length
            if first == second or not .32 < distance <= 9:
                continue
            direction = (b-a).xy / distance
            if direction.dot(out) > .68 and -direction.dot(back) > .68:
                pairs.append((distance, i, j))
    joined = set()
    for _, i, j in sorted(pairs):
        if i not in joined and j not in joined:
            a, _, first = ends[i]
            b, _, second = ends[j]
            gaps.append((a, b, first, second))
            joined.update((i, j))
    return gaps


def add_field_hedges(world, terrain_mesh, terrain, terrain_surface, roads, approaches, owners, woodland, layout=None):
    clearance = Clearance()
    walls = [obj for obj in world.objects if obj.type == 'MESH' and obj.get('editor_boundary_spans')]
    gaps = wall_gaps(walls)
    guides = {} if layout is None else json.loads(layout.get('editor_inferred_hedge_guides','{}'))
    for runs in guides.values():
        for run in runs:
            for a,b in zip(run,run[1:]):
                lo,hi = bounds((a,b))
                clearance.active.update(clearance.cells_for(((lo[0]-4,lo[1]-4),(hi[0]+4,hi[1]+4))))
    for wall in walls:
        lo, hi = bounds(wall.matrix_world @ Vector(p) for p in wall.bound_box)
        clearance.active.update(clearance.cells_for(((lo[0]-4, lo[1]-4), (hi[0]+4, hi[1]+4))))
    for a, b, _, _ in gaps:
        lo, hi = bounds((a,b))
        clearance.active.update(clearance.cells_for(((lo[0]-2,lo[1]-2),(hi[0]+2,hi[1]+2))))
    for obj in world.objects:
        if obj == terrain_mesh or obj.type not in ('MESH', 'CURVE', 'FONT'):
            continue
        if obj.hide_render:
            continue
        if obj.get('asset_role') == 'detail' and obj.dimensions.z < .28:
            continue  # Low ground cover can grow below a hedge.
        box = bounds(obj.matrix_world @ Vector(p) for p in obj.bound_box)
        if not any(cell in clearance.active for cell in clearance.cells_for(box)):
            continue
        # Low-level water planes are clipped by the terrain. Still check exposed streams.
        if box[1][2] < 1.3 and ('water' in obj.name.lower() or 'ebb' in obj.name.lower()):
            continue
        if (obj.type == 'MESH' and obj.get('asset_role') not in ('tree', 'detail', 'house', 'church', 'trade')
                and max(box[1][i]-box[0][i] for i in range(2)) > 28):
            vertices = [obj.matrix_world @ v.co for v in obj.data.vertices]
            for face in obj.data.polygons:
                clearance.add(bounds(vertices[i] for i in face.vertices), obj.name, 'world geometry')
        else:
            clearance.add(box, obj.name, 'world geometry')
    for door, _, _, _ in owners:
        p = Vector(door['entry_outside'])
        clearance.add(((p.x-1.65, p.y-1.65, p.z-.45), (p.x+1.65, p.y+1.65, p.z+2.35)), door.name, 'entrances')
    index_woodland(woodland, clearance)

    use_layout = layout is not None and layout.get('editor_has_hedgerows')
    saplings = BoundarySaplings()
    variants = [] if use_layout else [hedge_mesh(*variant, saplings) for variant in HEDGE_VARIANTS]
    collection = bpy.data.collections.new('Field hedgerows')
    world.collection.children.link(collection)
    road = mask_sampler(terrain, roads)
    path = mask_sampler(terrain, approaches)
    rng = Random(48131)
    down = Vector((0, 0, -1))
    ray_top = float(terrain.heights.max()) + 5
    rejected = Counter()
    sections = []

    def add_section(name, boundary, mesh, matrix, box, inferred=False, clearance_owner=None,
                    clearance_box=None):
        obj = bpy.data.objects.new(name, mesh)
        collection.objects.link(obj)
        obj.matrix_world = matrix
        obj['asset_role'] = 'detail'
        obj['replacement_source'] = 'generated field hedgerow'
        obj['collision_kind'] = 'none'
        clearance.add(clearance_box or box, clearance_owner or boundary, 'other hedge')
        sections.append({'name': obj.name, 'guide' if inferred else 'wall': boundary, 'model': mesh.name,
                         'source_model': mesh.get('field_boundary_source', mesh.name),
                         'bounds': box, 'matrix': [list(row) for row in matrix]})

    def clear_route(matrix, box):
        p = matrix.translation.xy
        radius = max((Vector(corner).xy-p).length for corner in corner_points(*box))
        return max(road(p, radius+.20), path(p, radius+.20)) <= .045

    def seat(matrix):
        p = matrix.translation
        hit, _, _, _ = terrain_surface.ray_cast(Vector((p.x,p.y,ray_top)), down)
        if hit is None or hit.z < 1.6:
            return False
        matrix.translation.z = hit.z-.11
        return True

    if use_layout:
        walls_by_name = {wall.name: wall for wall in walls}
        accepted = defaultdict(list)
        for marker in sorted(layout.objects, key=lambda obj: obj.name):
            if not marker.get('editor_field_hedge') or not marker.get('editor_enabled', True):
                continue
            wall = walls_by_name.get(marker.get('editor_field_hedge'))
            if wall is None:
                rejected['missing wall'] += 1
                continue
            matrix = marker.matrix_world.copy()
            if not seat(matrix):
                rejected['terrain'] += 1
                continue
            footprint = authored_footprint(marker, matrix)
            corners = [footprint@Vector(v) for v in marker.bound_box]
            box = bounds(corners)
            axes = [matrix.to_3x3().col[axis].xy.normalized() for axis in (0,1)]

            wall_vertices = [wall.matrix_world@v.co for v in wall.data.vertices]
            if (not separated(corners, wall_vertices, axes)
                    or any((matrix.translation-centre).xy.length_squared < MIN_PLANT_SPACING_SQUARED
                           for centre in accepted[wall.name])
                    or clearance.obstruction(box, wall.name) or not clear_route(footprint, box)):
                rejected['edited placement without clearance'] += 1
                continue
            visual_box = bounds(matrix @ Vector(v) for v in marker.bound_box)
            add_section(marker.get('editor_field_hedge_name',marker.name), wall.name, saplings.fit(marker.data),
                        matrix, visual_box, clearance_box=box)
            accepted[wall.name].append(matrix.translation.copy())

    for wall in sorted(walls, key=lambda obj: obj.name) if not use_layout else ():
        points = np.array([(wall.matrix_world @ v.co).xy for v in wall.data.vertices])
        centre = points.mean(axis=0)
        tangent, sideways = np.linalg.svd(points-centre, full_matrices=False)[2]
        frame = (points-centre) @ np.array([tangent, sideways]).T
        left, near = frame.min(axis=0)
        right, far = frame.max(axis=0)
        if right - left < 7.0 or (far - near) * 3 > right - left:
            continue
        runs = []
        for a,b,*_ in json.loads(wall.get('editor_boundary_spans','[]')):
            a,b = np.array((wall.matrix_world@Vector(a)).xy),np.array((wall.matrix_world@Vector(b)).xy)
            if runs and np.linalg.norm(runs[-1][-1]-a)<.045:
                runs[-1].append(b)
            else:
                runs.append([a,b])
        limits = [(min(values)+2.55,max(values)-2.55)
                  for run in runs if len(run)>1 for values in [(np.array(run)-centre)@tangent]]
        angle = math.atan2(tangent[1], tangent[0])
        # Compare both shoulders and plant the side with the longest clear row.
        candidates = []
        for side in (-1, 1):
            row = []
            edge = far if side > 0 else near
            for station in np.arange(left + 3.7, right - 3.2, 2.5):
                if runs and not any(a <= station <= b for a,b in limits):
                    continue
                mesh, corners = rng.choice(variants)
                width = max(abs(p.y) for p in corners)
                p = Vector(centre + tangent*station + sideways*(edge + side*(width + .28)))
                hit, _, _, _ = terrain_surface.ray_cast(Vector((p.x, p.y, ray_top)), down)
                if hit is None or hit.z < 1.6:
                    rejected['terrain'] += 1
                    continue
                slope = [terrain.height(*(p + Vector(offset))) for offset in ((1,0), (-1,0), (0,1), (0,-1))]
                if max(slope) - min(slope) > .72:
                    rejected['terrain'] += 1
                    continue
                scale = Vector((rng.uniform(.87, .99), 1, rng.uniform(.89, 1.10)))
                matrix = Matrix.LocRotScale(Vector((p.x, p.y, hit.z - .11)), Quaternion((0, 0, 1), angle), scale)
                box = bounds(matrix @ v for v in corners)
                if not clear_route(matrix, box):
                    rejected['routes and yards'] += 1
                    continue
                rejection = clearance.obstruction(box, wall.name)
                if rejection:
                    rejected[rejection] += 1
                    continue
                row.append((station, mesh, matrix, box))
            candidates.append(row)
        row = max(candidates, key=len)
        # A stray single module reads as random scrub instead of a boundary.
        if len(row) < 2:
            continue
        for station, mesh, matrix, box in row:
            if clearance.obstruction(box, wall.name):
                continue
            # On the same wall, the 2.5 m spacing already separates the scaled sections.
            add_section(f'Field hedge | {wall.name} | {station:.2f}', wall.name, mesh, matrix, box)

    accepted = defaultdict(list)

    def place_inferred(name, guide, mesh, local_corners, matrix, joining=False, marker=None):
        if not seat(matrix):
            rejected['inferred terrain'] += 1
            return
        footprint = authored_footprint(marker, matrix) if marker is not None else matrix
        corners = [footprint @ p for p in local_corners]
        box = bounds(corners)
        axes = [matrix.to_3x3().col[axis].xy.normalized() for axis in (0,1)]
        if not clear_route(footprint, box):
            rejected['inferred road or yard'] += 1
            return
        source, _, run = guide.rpartition('.')
        boundary, _ = hedge_row(source)
        # Staggered rows of one boundary share a canopy. Keep all route and
        # scenery checks, and still check spacing within each individual row.
        owner = f'{boundary}.{run}' if source else guide
        obstruction = clearance.obstruction(box, owner)
        if obstruction:
            rejected['inferred '+obstruction] += 1
            return
        if not joining:
            for centre, other, other_axes, _ in accepted[guide]:
                distance = (matrix.translation-centre).xy.length_squared
                crowded = distance < MIN_PLANT_SPACING_SQUARED if marker is not None else (
                    distance < 16 and not separated(corners, other, axes+other_axes))
                if crowded:
                    rejected['inferred bend spacing'] += 1
                    return
        visual_corners = corners if marker is None else [matrix @ p for p in local_corners]
        add_section(name, guide, saplings.fit(mesh), matrix, bounds(visual_corners), inferred=True,
                    clearance_owner=owner, clearance_box=box)
        accepted[guide].append((matrix.translation.copy(), corners, axes, visual_corners))

    if guides and layout.get('editor_has_inferred_hedgerows'):
        def marker_order(marker):
            source, _, run = marker['editor_inferred_hedge'].rpartition('.')
            return (*hedge_row(source), int(run), marker.get('editor_field_hedge_name',marker.name))
        markers = (obj for obj in layout.objects if obj.get('editor_inferred_hedge'))
        for marker in sorted(markers, key=marker_order):
            guide = marker.get('editor_inferred_hedge')
            if not guide or not marker.get('editor_enabled',True):
                continue
            place_inferred(marker.get('editor_field_hedge_name',marker.name),guide,marker.data,
                           [Vector(p) for p in marker.bound_box],marker.matrix_world.copy(),marker=marker)
    elif guides:
        hedge_meshes = {obj.data.name:obj.data for obj in layout.objects if obj.get('editor_field_hedge')}
        inferred_variants = []
        for variant in HEDGE_VARIANTS:
            mesh = hedge_meshes.get(variant[0])
            inferred_variants.append((mesh,corner_points(*bounds(v.co for v in mesh.vertices)))
                                     if mesh is not None else hedge_mesh(*variant, saplings))
        inferred_rng = Random(7753)
        slope_offsets = [Vector(v) for v in ((1,0),(-1,0),(0,1),(0,-1))]
        for source, runs in sorted(guides.items(),key=lambda item: hedge_row(item[0])):
            _, row = hedge_row(source)
            stagger = (0.,1.2,.6)[row-1]
            for index, points in enumerate(runs):
                guide = f'{source}.{index+1}'
                for station,(p,yaw) in enumerate(guide_stations(points,stagger)):
                    levels = [terrain.height(*(p+offset)) for offset in slope_offsets]
                    if max(levels)-min(levels) > .95:
                        rejected['inferred steep ground'] += 1
                        continue
                    mesh,corners = inferred_rng.choice(inferred_variants)
                    scale = Vector((inferred_rng.uniform(.92,.99),inferred_rng.uniform(.92,1.06),inferred_rng.uniform(.88,1.12)))
                    matrix = Matrix.LocRotScale(Vector((p.x,p.y,0)),Quaternion((0,0,1),yaw),scale)
                    place_inferred(f'Field hedge | Inferred {guide} | {station:03}',guide,mesh,corners,matrix)

    # Use a shared module for small links. Allow its canopy to overlap the
    # boundary it joins, with all road, gate and scenery checks still active.
    mesh, local_corners = hedge_mesh(*HEDGE_VARIANTS[1], saplings)
    length = max(c.x for c in local_corners) - min(c.x for c in local_corners)
    closed = wall_links = guide_links = 0
    for index, (a, b, first, second) in enumerate(gaps):
        distance = (b-a).xy.length
        samples = max(1, math.ceil(distance/1.85))
        yaw = math.atan2(b.y-a.y, b.x-a.x)
        pending = []
        for i in range(samples):
            p = a.lerp(b, (i+.5)/samples)
            scale = Vector(((distance/samples+.24)/length, .87, .97))
            matrix = Matrix.LocRotScale(p, Quaternion((0,0,1), yaw), scale)
            if not seat(matrix):
                rejected['wall link terrain'] += 1
                break
            box = bounds(matrix @ c for c in local_corners)
            if not clear_route(matrix, box) or clearance.obstruction(box, first, second):
                rejected['wall link protected opening'] += 1
                break
            pending.append((matrix, box))
        if len(pending) == samples:
            for i, (matrix, box) in enumerate(pending):
                add_section(f'Field hedge | Wall link {index:03} {i:02}', first, mesh, matrix, box)
                wall_links += 1
            closed += 1

    for guide, row in sorted(accepted.items()):
        if hedge_row(guide.rpartition('.')[0])[1] != 1:
            continue
        # The outer row ties the run together. Measure the gap between
        # canopies so the normal spacing does not get a duplicate module.
        for i, ((a, _, _, first), (b, _, _, second)) in enumerate(zip(row, row[1:])):
            distance = (b-a).xy.length
            if not 2.35 < distance < 6.8:
                continue
            axis = (b-a).xy / distance
            end = max((p-a).xy.dot(axis) for p in first)
            start = min((p-a).xy.dot(axis) for p in second)
            gap = start-end
            if gap < .64:
                continue
            p = a.lerp(b,(start+end)/(2*distance))
            yaw = math.atan2(b.y-a.y, b.x-a.x)
            scale = Vector(((gap+.24)/length, .73, .89))
            matrix = Matrix.LocRotScale(p, Quaternion((0,0,1),yaw), scale)
            before = len(sections)
            place_inferred(f'Field hedge | Link {guide} {i:03}',guide,mesh,local_corners,matrix,joining=True)
            guide_links += len(sections)-before

    return {'sections': len(sections), 'walls': len({s['wall'] for s in sections if 'wall' in s}),
            'wall_breaks_assessed': len(gaps), 'wall_breaks_linked': closed, 'wall_link_sections': wall_links,
            'guide_link_sections': guide_links,
            'inferred_sections': sum('guide' in s for s in sections),
            'inferred_runs': len({s['guide'] for s in sections if 'guide' in s}),
            'models': sorted({s['model'] for s in sections}), 'rejected': dict(rejected), 'placements': sections}
