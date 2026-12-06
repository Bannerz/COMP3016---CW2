"""Place scenery against the exported terrain and preserve working waterways."""

import json
import math
import random
from collections import defaultdict

import bpy
import numpy as np
from mathutils import Matrix, Quaternion, Vector

from editor_common import identity, tree_growth


def clear_existing_field_lanes(records, templates, layout):
    """Clear existing trees and tall shrubs whose stems land on the new farm tracks."""
    cell_size = 12.
    segments = defaultdict(list)
    for lane in layout.objects:
        if not lane.get('editor_field_lane') or not lane.get('editor_enabled',True):
            continue
        spline, = lane.data.splines
        points = [(lane.matrix_world @ Vector(point.co[:3])).xy for point in spline.points]
        half_width = lane['editor_field_lane_width']*.5
        for a,b in zip(points,points[1:]):
            direction = b-a
            length_sq = direction.length_squared
            if length_sq < .001:
                continue
            x0,x1 = sorted((a.x,b.x))
            y0,y1 = sorted((a.y,b.y))
            margin = half_width+2.5
            for x in range(math.floor((x0-margin)/cell_size),math.floor((x1+margin)/cell_size)+1):
                for y in range(math.floor((y0-margin)/cell_size),math.floor((y1+margin)/cell_size)+1):
                    segments[x,y].append((a,direction,length_sq,half_width))
    kept, moved = [], []
    for record in records:
        template = templates[record['template']]
        key = record['template']
        if template['entry']['kind'] == 'tree' or key.startswith('Shrub_'):
            p = record['matrix'].translation.xy
            cell = math.floor(p.x/cell_size),math.floor(p.y/cell_size)
            margin = 1.2 if key.startswith('Shrub_') else .85
            for a,direction,length_sq,width in segments.get(cell,()):
                t = max(0.,min(1.,(p-a).dot(direction)/length_sq))
                if (p-a-direction*t).length < width+margin:
                    moved.append(record['name'])
                    break
            else:
                kept.append(record)
            continue
        kept.append(record)
    records[:] = kept
    return moved


def streams_in(layout):
    streams = []
    for obj in layout.objects:
        if obj.type == 'MESH' and obj.name.endswith(' | artistic stream'):
            vertices = obj.data.vertices
            streams.append([obj.matrix_world @ ((vertices[i].co + vertices[i + 1].co) * 0.5)
                            for i in range(0, len(vertices) - 1, 2)])
    return streams


def place_watermills(records, streams, terrain):
    moves = []
    for record in records:
        if record['template'] != 'Trade_Watermill' or not streams:
            continue
        anchor = record['matrix'].translation
        scale = record['matrix'].to_scale()
        stream, index = min(((stream, i) for stream in streams for i in range(1, len(stream) - 1)),
                            key=lambda item: (item[0][item[1]] - anchor).xy.length_squared)
        # Keep the original bank and seek a nearby stretch where the wheel can
        # reach the channel while the floor sits close to dry ground.
        candidates = []
        for i in range(max(1, index - 12), min(index + 13, len(stream) - 1)):
            centre = stream[i]
            tangent = (stream[i + 1] - stream[i - 1]).xy.normalized()
            bank = Vector((-tangent.y, tangent.x))
            if bank.dot((anchor - centre).xy) < 0:
                bank.negate()
            pos = centre.copy()
            pos.xy = centre.xy + bank * (4.72 * scale.x)
            ground = terrain.height(pos.x, pos.y)
            wheel_level = centre.z + 0.82 * scale.z
            pos.z = max(wheel_level - 0.35, min(ground, wheel_level + 0.6))
            cost = (pos - anchor).xy.length * 0.035 + abs(ground - wheel_level)
            candidates.append((cost, pos, math.atan2(-bank.y, -bank.x)))
        _, position, angle = min(candidates, key=lambda item: item[0])
        record['matrix'] = Matrix.LocRotScale(position, Quaternion((0, 0, 1), angle), scale)
        moves.append(record['name'])
    return moves


def grass_pixels(path):
    image = bpy.data.images.load(str(path), check_existing=False)
    width, height = image.size
    data = np.empty(width * height * 4, dtype=np.float32)
    image.pixels.foreach_get(data)
    bpy.data.images.remove(image)
    return data.reshape(height, width, 4)[:, :, 0].copy()


def mask_sampler(terrain, pixels):
    depth, width = pixels.shape
    span_x = (terrain.heights.shape[1] - 1) * terrain.step
    span_y = (terrain.heights.shape[0] - 1) * terrain.step
    bottom = terrain.max_y - span_y

    def pixel(p):
        return ((p.x - terrain.min_x) * width / span_x, (p.y - bottom) * depth / span_y)

    def value(p, radius=0):
        x, y = pixel(p)
        i, j = math.floor(x), math.floor(y)
        if not (0 <= i < width and 0 <= j < depth):
            return 0
        if radius == 0:
            return pixels[j, i]
        dx, dy = math.ceil(radius * width / span_x), math.ceil(radius * depth / span_y)
        return pixels[max(0, j-dy):j+dy+1, max(0, i-dx):i+dx+1].max()

    return value


def plant(records, terrain, key, label, p, scale, angle, sink=0.04):
    name = f'{label} | {key} | {p.x:.2f} {p.y:.2f}'
    position = Vector((p.x, p.y, terrain.height(p.x, p.y) - sink))
    records.append({'template': key, 'id': identity(name), 'name': name,
                    'matrix': Matrix.LocRotScale(position, Quaternion((0, 0, 1), angle), scale), 'props': {}})


def ground_woody_plants(records, templates, surface, ray_top):
    """Seat trunks and shrubs on the rendered terrain triangles after earthworks."""
    down = Vector((0, 0, -1))
    grounded = {'trees': 0, 'shrubs': 0}
    for record in records:
        template = templates[record['template']]
        shrub = record['template'].startswith(('Shrub_', 'Detail_Low_berry_scrub'))
        if template['entry']['kind'] != 'tree' and not shrub:
            continue
        matrix = record['matrix']
        if shrub:
            lo, hi = template['bounds']
            height = (hi[2] - lo[2]) * matrix.to_scale().z
            if 0 < height < .85:
                matrix = matrix @ Matrix.Diagonal(Vector((1., 1., .85 / height, 1.)))
                record['matrix'] = matrix
        base = matrix @ Vector((0, 0, template['bounds'][0][2]))
        hit, _, _, _ = surface.ray_cast(Vector((base.x, base.y, ray_top)), down)
        if hit is not None:
            matrix.translation.z += hit.z - base.z - (.035 if shrub else .11)
            grounded['shrubs' if shrub else 'trees'] += 1
    return grounded


def planting_exclusions(zones, buildings, streams, layout, field_margin=12, building_margin=68, stream_margin=17):
    # A four-metre grid keeps the large set of field and settlement tests cheap.
    axis = np.arange(-1500, 1501, 4)
    blocked = np.zeros((axis.size, axis.size), dtype=bool)

    def area(left, bottom, right, top, margin):
        s, e = axis.searchsorted([left - margin, right + margin], side='left')
        b, t = axis.searchsorted([bottom - margin, top + margin], side='left')
        return blocked[b:t, s:e], axis[None, s:e], axis[b:t, None]

    def circle(x, y, radius):
        mask, gx, gy = area(x, y, x, y, radius)
        mask |= (gx - x)**2 + (gy - y)**2 <= radius**2

    for zone in zones:
        polygon = zone['polygon']
        xs, ys = zip(*polygon)
        margin = field_margin
        mask, gx, gy = area(min(xs), min(ys), max(xs), max(ys), margin)
        inside = np.zeros(mask.shape, dtype=bool)
        for (ax, ay), (bx, by) in zip(polygon, polygon[1:] + polygon[:1]):
            dx, dy = bx - ax, by - ay
            if dy:
                inside ^= ((ay > gy) != (by > gy)) & (gx < ax + dx * (gy - ay) / dy)
            along = np.clip(((gx - ax) * dx + (gy - ay) * dy) / (dx*dx + dy*dy), 0, 1)
            mask |= (gx - ax - along * dx)**2 + (gy - ay - along * dy)**2 <= margin**2
        mask |= inside

    for centre in buildings:
        circle(centre.x, centre.y, building_margin)
    for stream in streams:
        for centre in stream:
            circle(centre.x, centre.y, stream_margin)
    for obj in layout.objects:
        if obj.type == 'MESH' and 'west and north enclosure' in obj.name.lower():
            corners = [obj.matrix_world @ Vector(point) for point in obj.bound_box]
            mask, _, _ = area(min(p.x for p in corners), min(p.y for p in corners),
                              max(p.x for p in corners), max(p.y for p in corners), 12)
            mask[:] = True

    def excludes(p):
        i, j = round((p.x - axis[0]) / 4), round((p.y - axis[0]) / 4)
        return blocked[j, i]

    return excludes


def plant_open_countryside(records, templates, terrain, layout, streams, grass, accesses, exclusions_path):
    zones = json.loads(exclusions_path.read_text(encoding='utf-8'))
    buildings = [r['matrix'].translation.xy for r in records
                 if templates[r['template']]['entry']['kind'] in ('house', 'church', 'trade')]
    excludes = planting_exclusions(zones, buildings, streams, layout)
    density = mask_sampler(terrain, grass)
    path = mask_sampler(terrain, accesses)
    rng = random.Random(217046)
    tree_species = [key for key in ('Tree_English_Oak', 'Tree_Sessile_Oak', 'Tree_Field_Maple',
                                   'Tree_Silver_Birch', 'Tree_Hazel_Coppice', 'Tree_Rowan') if key in templates]
    shrub_species = [key for key in ('Shrub_Hawthorn', 'Shrub_Gorse', 'Shrub_Bramble') if key in templates]
    tree_bins, shrub_bins = defaultdict(list), defaultdict(list)
    authored_scales = defaultdict(list)
    for r in records:
        key = r['template']
        if templates[key]['entry']['kind'] == 'tree':
            p = r['matrix'].translation.xy
            tree_bins[math.floor(p.x / 12), math.floor(p.y / 12)].append(p)
            authored_scales[key].append(list(r['matrix'].to_scale()))
        if key in shrub_species:
            p = r['matrix'].translation.xy
            shrub_bins[math.floor(p.x / 12), math.floor(p.y / 12)].append(p)
    scales = {key: np.median(authored_scales[key], axis=0) if authored_scales[key] else (0.65,) * 3
              for key in tree_species}

    def reserve(bins, p, spacing):
        i, j = math.floor(p.x / 12), math.floor(p.y / 12)
        if any((p - other).length_squared < spacing**2
               for a in range(i-1, i+2) for b in range(j-1, j+2) for other in bins.get((a, b), ())):
            return False
        bins[i, j].append(p)
        return True

    def suitable(p, clearance):
        if max(abs(p.x), abs(p.y)) >= 1420 or excludes(p) or density(p) < 0.27 or path(p, clearance) > 0.08:
            return False
        for dx, dy in ((clearance, 0), (-clearance, 0), (0, clearance), (0, -clearance)):
            if density(p + Vector((dx, dy))) < 0.13:
                return False
        height = terrain.height(p.x, p.y)
        return height >= 1.8 and all(abs(terrain.height(p.x + dx, p.y + dy) - height) < 0.95
                                     for dx, dy in ((2, 0), (-2, 0), (0, 2), (0, -2)))

    new_trees, new_shrubs = 0, 0
    for y in range(-1420, 1420, 32):
        for x in range(-1420, 1420, 32):
            # Nearby groves share a dominant species and alternate dense and light patches.
            patch = math.sin(x / 49 + math.sin(y / 113)) + math.cos(y / 57 - x / 152)
            grove = [key for key in tree_species if key in
                     (('Tree_English_Oak', 'Tree_Field_Maple', 'Tree_Hazel_Coppice') if patch > 0 else
                      ('Tree_Sessile_Oak', 'Tree_Silver_Birch', 'Tree_Rowan'))] or tree_species
            trees_in_tile = 0
            for _ in range(5):
                if trees_in_tile >= (2 if patch > 0.4 else 1) or not grove:
                    break
                p = Vector((x + rng.uniform(0, 32), y + rng.uniform(0, 32)))
                if not suitable(p, 5) or not reserve(tree_bins, p, rng.uniform(7.5, 11.5)):
                    continue
                key = rng.choice(grove)
                width, height = tree_growth(key, p.x, p.y)
                size = rng.uniform(0.68, 1.02)
                sx, sy, sz = scales[key]
                plant(records, terrain, key, 'Countryside woodland', p,
                      (sx * size * width, sy * size * width, sz * size * height), rng.uniform(0, math.tau), 0.11)
                trees_in_tile += 1
                new_trees += 1

            # Separate scrub samples also fill small clearings between existing woodlands.
            centre = Vector((x + rng.uniform(3, 29), y + rng.uniform(3, 29)))
            for _ in range(3 if patch > -0.4 else 2):
                if not shrub_species:
                    break
                p = centre + Vector((rng.uniform(-6, 6), rng.uniform(-6, 6)))
                if not suitable(p, 2.5) or not reserve(shrub_bins, p, 2.3):
                    continue
                key = rng.choice(shrub_species)
                size = rng.uniform(0.92, 1.65)
                plant(records, terrain, key, 'Countryside scrub', p, (size, size, size), rng.uniform(0, math.tau))
                new_shrubs += 1
    return {'new_trees': new_trees, 'new_shrubs': new_shrubs, 'planting_exclusion_zones': len(zones)}


def add_greenery(records, templates, terrain, layout, streams, grass):
    rng = random.Random(217046)
    buildings = [record['matrix'].translation.xy for record in records
                 if templates[record['template']]['entry']['kind'] in ('house', 'church', 'trade')]
    bin_size = 12
    building_bins = defaultdict(list)

    def cell(p):
        return math.floor(p.x / bin_size), math.floor(p.y / bin_size)

    def neighbours(bins, p):
        x, y = cell(p)
        for i in range(x - 1, x + 2):
            for j in range(y - 1, y + 2):
                yield from bins[i, j]

    def clear(p, edge=5.0):
        return not any((p - centre).length_squared < edge * edge for centre in neighbours(building_bins, p))

    density = mask_sampler(terrain, grass)

    for centre in buildings:
        building_bins[cell(centre)].append(centre)
    rock = 'Coast_Fallen_Limestone'
    rocks = 0
    if rock in templates:
        for stream in streams:
            for centre in stream[8:-8:9]:
                for side in (-1, 1):
                    p = centre.xy + Vector((side * rng.uniform(5.0, 16.0), rng.uniform(-4, 4)))
                    height = terrain.height(p.x, p.y)
                    rise = math.hypot(terrain.height(p.x + 2, p.y) - height, terrain.height(p.x, p.y + 2) - height)
                    if height < 2.0 or rise < 0.82 or not clear(p, 8.0):
                        continue
                    size = rng.uniform(1.5, 3.75)
                    plant(records, terrain, rock, 'Ravine limestone', p, (size, size * 0.82, size * 1.24),
                          rng.uniform(0, math.tau), 0.26 * size)
                    rocks += 1
    return {'ravine_rocks': rocks}
