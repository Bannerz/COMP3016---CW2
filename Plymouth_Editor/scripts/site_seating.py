"""Seat buildings and harbour props against the surfaces that support them."""

from math import cos, pi, sin
from statistics import median

from mathutils import Vector
from mathutils.bvhtree import BVHTree

from terrain_grading import WATERFRONT_STRUCTURES, is_building


DOWN = Vector((0, 0, -1))


def footprint(record, template, stations=(0., .25, .5, .75, 1.)):
    lo, hi = template['footprint']
    return [record['matrix'] @ Vector((lo[0] + (hi[0] - lo[0]) * u,
                                       lo[1] + (hi[1] - lo[1]) * v, lo[2]))
            for u in stations for v in stations]


def harbour_surfaces(records, templates, layout):
    vertices, faces = [], []
    for record in records:
        if record['template'] != 'Harbour_Sutton_Quay':
            continue
        for part in templates[record['template']]['parts']:
            if not part['part'].startswith(('01 |', '03 |')):
                continue
            transform = record['matrix'] @ part['matrix']
            offset = len(vertices)
            vertices.extend(transform @ v.co for v in part['mesh'].vertices)
            for polygon in part['mesh'].polygons:
                points = [vertices[offset + i] for i in polygon.vertices]
                if len(points) >= 3 and (points[1] - points[0]).cross(points[2] - points[0]).length_squared > 1e-12:
                    faces.append(tuple(offset + i for i in polygon.vertices))
    quay = BVHTree.FromPolygons(vertices, faces) if faces else None

    def deck(x, y):
        if quay:
            point, normal, _, _ = quay.ray_cast(Vector((x, y, 60)), DOWN)
            if point is not None and abs(normal.z) >= .72:
                return point.z
        return None

    water = [obj for obj in layout.objects if obj.get('editor_geometry') and obj.type == 'MESH'
             and 'illustrative tide' in obj.name.lower() and obj.get('editor_enabled', True)]
    sea_level = median((o.matrix_world @ o.data.vertices[0].co).z for o in water) if water else .45
    return deck, sea_level


def quay_sites(records, templates, deck):
    sites = {}
    for record in records:
        key = record['template']
        if key not in ('Harbour_Fish_Shed', 'Harbour_Quay_Warehouse', 'Harbour_Quay_Cargo',
                       'Trade_Fishery_Shed', 'Trade_Fish_Packing_Shelter', 'Trade_Harbour_Tavern') or key not in templates:
            continue
        samples = footprint(record, templates[key], (.15, .5, .85))
        levels = [level for p in samples if (level := deck(p.x, p.y)) is not None]
        if len(levels) >= 3:
            sites[record['id']] = median(levels)
    return sites


def seat_sites(records, templates, graded, sites, terrain, surface, deck, sea_level):
    top = float(terrain.heights.max()) + 5

    def ground(x, y):
        hit, _, _, _ = surface.ray_cast(Vector((x, y, top)), DOWN)
        return hit.z if hit is not None else terrain.height(x, y)

    def support(x, y):
        level = deck(x, y)
        height = ground(x, y)
        return max(level, height) if level is not None else height

    footings, report = {}, {'buildings': [], 'boats': [], 'cargo': []}
    for record in records:
        key, matrix = record['template'], record['matrix']
        template = templates.get(key)
        if template is None:
            continue
        if key == 'Harbour_Clinker_Boat':
            # The template origin marks the waterline. Check the whole keel
            # line before accepting a mooring close to the shore or quay.
            pos = matrix.translation.copy()
            matrix.translation.z = sea_level
            keel = matrix @ Vector((0, 0, template['bounds'][0][2]))
            lo, hi = template['bounds']
            trial = [matrix @ Vector((x, lo[1] + (hi[1]-lo[1])*t, 0))
                     for x in (lo[0]*.57, 0, hi[0]*.57) for t in (.12,.31,.5,.69,.88)]
            offsets = [(0., 0.)] + [(radius*cos(i*pi/12), radius*sin(i*pi/12))
                                     for radius in range(1, 31) for i in range(24)]
            for dx, dy in offsets:
                if all(support(p.x+dx, p.y+dy) < keel.z + .12 for p in trial):
                    matrix.translation.x += dx
                    matrix.translation.y += dy
                    break
            else:
                raise RuntimeError(f"No water clearance for {record['name']}")
            report['boats'].append({'name': record['name'], 'waterline': sea_level,
                                    'shift': (matrix.translation - pos).length})
            continue
        if key == 'Harbour_Quay_Cargo':
            base = matrix @ Vector((0, 0, template['footprint'][0][2]))
            if record['id'] in sites:
                matrix.translation.z += support(base.x, base.y) - base.z - .015
                report['cargo'].append(record['name'])
            continue
        if not is_building(key, template):
            continue
        points = footprint(record, template)
        heights = [support(p.x, p.y) for p in points]
        mode = 'graded' if record['id'] in graded else 'terrain'
        if record['id'] in sites:
            # Use the highest supporting ground under the slab. A stepped
            # footing meets the lower edge of a sloping quay or approach.
            level = max(sites[record['id']], sorted(heights)[-3])
            matrix.translation.z += level - points[len(points)//2].z - .025
            mode = 'quay'
        elif (record['id'] not in graded and key not in WATERFRONT_STRUCTURES
              and not record['props'].get('editor_keep_foundation')):
            level = max(heights)
            if level > sea_level + .2:
                matrix.translation.z += level - points[len(points)//2].z - .025
            mode = 'terrain'
        elif key in WATERFRONT_STRUCTURES:
            mode = 'waterfront'
        points = footprint(record, template)
        gap = max(p.z - height for p, height in zip(points, heights))
        # A little overlap prevents light leaking through the seam. Use the
        # current template's rotated footprint instead of the old support mesh.
        if gap > .025 or key == 'Trade_Watermill' or template['entry'].get('fit_terrain_footing'):
            rim = footprint(record, template, (0., 1.))
            rim = [rim[i] for i in (0, 2, 3, 1)]
            # Recess slightly to keep the overlap behind the original stone.
            centre = sum(rim, Vector()) / 4
            for p in rim:
                p += (centre-p).normalized()*.009
                p.z += .025
            # Follow long walls between corners, including dips at the downhill edge.
            for a,b in zip(rim, rim[1:]+rim[:1]):
                n = max(1, round((a-b).length/.45))
                for i in range(1,n):
                    p = a.lerp(b,i/n)
                    heights.append(support(p.x,p.y))
            footings[record['id']] = (rim, min(min(heights) - .32, min(p.z for p in rim) - .12))
        report['buildings'].append({'name': record['name'], 'mode': mode,
                                    'maximum_gap': round(gap, 3), 'fitted_footing': record['id'] in footings})
    return footings, report, support
