"""Paint short approaches from building entrances to the existing road network."""

import json
import math
from collections import deque
from pathlib import Path
from tempfile import TemporaryDirectory

import bpy
import numpy as np
from mathutils import Vector

from build_grass_mask import write_mask


def stamp_route(coverage, points, origin, span, half_width):
    rows, cols = coverage.shape
    scale_x, scale_y = cols/span[0], rows/span[1]
    radius = max(1.4, half_width*scale_x)
    for a, b in zip(points, points[1:]):
        length = math.dist(a, b)
        stations = max(1, math.ceil(length/max(.4, half_width*.5)))
        for i in range(stations + 1):
            t = i/stations
            x = (a[0] + (b[0]-a[0])*t - origin[0])*scale_x
            y = (a[1] + (b[1]-a[1])*t - origin[1])*scale_y
            x1, x2 = max(0, int(x-radius)), min(cols, int(x+radius)+2)
            y1, y2 = max(0, int(y-radius)), min(rows, int(y+radius)+2)
            distance = np.hypot(np.arange(x1, x2)[None, :] - x, np.arange(y1, y2)[:, None] - y)
            stamp = np.clip((radius-distance)/(radius*.35), 0, 1)
            area = coverage[y1:y2, x1:x2]
            np.maximum(area, stamp, out=area)


def paint_access_paths(terrain_mesh, terrain, records, templates, owners, mask_path, layout):
    material = terrain_mesh.data.materials[0]
    texture = next(node for node in material.node_tree.nodes if node.type == 'TEX_IMAGE' and node.image)
    image = texture.image
    width, height = image.size
    pixels = np.empty(width * height * 4, np.float32)
    image.pixels.foreach_get(pixels)
    paint = pixels.reshape(height, width, 4)
    x0 = terrain.min_x
    y0 = terrain.max_y - (terrain.heights.shape[0] - 1) * terrain.step
    span_x = (terrain.heights.shape[1] - 1) * terrain.step
    span_y = terrain.max_y - y0
    step = 2.5
    cols, rows = int(span_x / step), int(span_y / step)
    col = np.linspace(0, width - 1, cols, dtype=int)
    row = np.linspace(0, height - 1, rows, dtype=int)
    coarse = paint[row[:, None], col]
    road = (coarse[:, :, 0] - coarse[:, :, 1] > 0.018) & (coarse[:, :, 0] - coarse[:, :, 2] > 0.039)
    h_rows = np.linspace(terrain.heights.shape[0] - 1, 0, rows, dtype=int)
    h_cols = np.linspace(0, terrain.heights.shape[1] - 1, cols, dtype=int)
    ground = terrain.heights[h_rows[:, None], h_cols]
    dy, dx = np.gradient(ground, step, step)
    walkable = (ground > 0.95) & (np.hypot(dx, dy) < 0.67)
    road &= walkable
    blocked = np.zeros((rows, cols), dtype=np.int32)
    footprint = {}
    for record in records:
        template = templates[record['template']]
        if template['entry']['kind'] not in ('house', 'church'):
            continue
        lo, hi = template['footprint']
        matrix = record['matrix']
        points = [matrix @ Vector((x, y, lo[2])) for x in (lo[0], hi[0]) for y in (lo[1], hi[1])]
        footprint[record['name']] = len(footprint) + 1
        left = max(0, math.floor((min(p.x for p in points) - x0) / step))
        right = min(cols, math.ceil((max(p.x for p in points) - x0) / step) + 1)
        bottom = max(0, math.floor((min(p.y for p in points) - y0) / step))
        top = min(rows, math.ceil((max(p.y for p in points) - y0) / step) + 1)
        inverse = matrix.inverted()
        gx = x0 + np.arange(left, right)[None, :] * step - matrix.translation.x
        gy = y0 + np.arange(bottom, top)[:, None] * step - matrix.translation.y
        u = inverse[0][0]*gx + inverse[0][1]*gy
        v = inverse[1][0]*gx + inverse[1][1]*gy
        inside = (u >= lo[0]-.40) & (u <= hi[0]+.40) & (v >= lo[1]-.40) & (v <= hi[1]+.40)
        blocked[bottom:top, left:right][inside] = footprint[record['name']]
    for obj in layout.objects:
        if (obj.type != 'MESH' or not obj.get('editor_enabled', True)
                or not (obj.get('editor_boundary_spans') or
                        (obj.get('editor_geometry') and 'dry stone field wall' in obj.name.lower()))):
            continue
        if obj.get('editor_boundary_spans'):
            for a,b,*_ in json.loads(obj['editor_boundary_spans']):
                start,end=(obj.matrix_world@Vector(a)).xy,(obj.matrix_world@Vector(b)).xy
                steps=max(1,math.ceil((end-start).length/(step*.42)))
                for index in range(steps+1):
                    x,y=start.lerp(end,index/steps)
                    i,j=round((x-x0)/step),round((y-y0)/step)
                    if 0<=i<cols and 0<=j<rows and blocked[j,i]==0:
                        blocked[j,i]=-1
            continue
        points = np.array([(obj.matrix_world @ Vector(v)).xy for v in obj.bound_box])
        centre = points.mean(axis=0)
        _, _, axes = np.linalg.svd(points-centre, full_matrices=False)
        half, width_wall = np.ptp((points-centre) @ axes.T, axis=0)*0.5
        if half < 4 or width_wall * 3 > half:
            continue
        # Leave gaps around each end where fields meet a gate or a roadway.
        for offset in np.arange(-half+2.8, half-2.8, step*.42):
            x,y = centre + axes[0]*offset
            i,j = round((x-x0)/step),round((y-y0)/step)
            if 0 <= i < cols and 0 <= j < rows and blocked[j,i] == 0:
                blocked[j,i] = -1
    road &= blocked == 0
    doors = {}
    for door, owner, _, _ in owners:
        if owner in footprint:
            doors.setdefault(owner, door)
    coverage = np.zeros((height, width), dtype=np.float32)
    lanes = [ob for ob in layout.objects if ob.get('editor_field_lane') and ob.get('editor_enabled', True)]
    for lane in lanes:
        spline, = lane.data.splines
        points = [(lane.matrix_world @ Vector(p.co[:3])).xy for p in spline.points]
        stamp_route(coverage, points, (x0, y0), (span_x, span_y), lane['editor_field_lane_width']*.5)
    joined, detached, missing = 0, [], []
    route = None

    def routes_to_roads():
        targets = np.where(road.ravel())[0]
        links = np.full(rows*cols, -2, dtype=np.int32)
        links[targets] = -1
        available = np.logical_and(walkable, blocked == 0).ravel()
        queue = deque(int(ix) for ix in targets)
        while queue:
            current = queue.popleft()
            j, i = divmod(current, cols)
            adjacent = (current - 1 if i else current, current + 1 if i < cols-1 else current,
                        current - cols if j else current, current + cols if j < rows-1 else current)
            for ix in adjacent:
                if available[ix] and links[ix] == -2:
                    links[ix] = current
                    queue.append(ix)
        return links

    def route_from(start, owner):
        nonlocal route
        if route is None:
            route = routes_to_roads()
        i,j = round((start.x-x0)/step),round((start.y-y0)/step)
        nearby = sorted((a*a+b*b,a,b) for a in range(-5,6) for b in range(-5,6))
        for _, a, b in nearby:
            x,y=i+a,j+b
            if not (0<=x<cols and 0<=y<rows):
                continue
            index=y*cols+x
            first=Vector((x0+x*step,y0+y*step))
            if route[index] == -2 or not clear(start, first, owner):
                continue
            points = [start,first]
            while route[index] >= 0 and len(points) < 155:
                index = int(route[index])
                y,x = divmod(index,cols)
                points.append(Vector((x0+x*step,y0+y*step)))
            if route[index] != -1:
                continue
            compact=[start]
            k=0
            while k<len(points)-1:
                end=min(k+10,len(points)-1)
                while end>k+1 and not clear(points[k],points[end],owner):
                    end-=1
                compact.append(points[end]);k=end
            return compact
        return None

    def sample_line(a, b):
        length = (a - b).length
        return [a.lerp(b, t / max(1, int(length))) for t in range(max(1, int(length)) + 1)]

    def clear(a, b, owner):
        last = None
        for point in sample_line(a, b):
            i, j = int((point.x - x0)/step), int((point.y - y0)/step)
            if not (0 <= i < cols and 0 <= j < rows) or blocked[j, i] not in (0, owner):
                return False
            level = terrain.height(point.x, point.y)
            if level < 0.85 or (last is not None and abs(level - last) > 0.78):
                return False
            last = level
        return True

    for record in records:
        name = record['name']
        if name not in footprint:
            continue
        matrix = record['matrix']
        door = doors.get(name)
        if door:
            outward = Vector(door['door_outward']).xy
            start = Vector(door['entry_outside']).xy
        else:
            lo, hi = templates[record['template']]['footprint']
            outward = (matrix.to_3x3() @ Vector((0, -1, 0))).xy.normalized()
            start = (matrix @ Vector(((lo[0] + hi[0])*0.5, lo[1], lo[2]))).xy + outward * 0.3
        ahead = start + outward * 2.35
        i, j = int((ahead.x - x0)/step), int((ahead.y - y0)/step)
        r0, c0 = max(0, j-80), max(0, i-80)
        yy, xx = np.nonzero(road[r0:min(rows, j+81), c0:min(cols, i+81)])
        xx, yy = xx * step + x0 + c0 * step, yy * step + y0 + r0 * step
        dx, dy = xx - ahead.x, yy - ahead.y
        priority = np.hypot(dx, dy) - 4.0 * (dx*outward.x + dy*outward.y) / np.maximum(1, np.hypot(dx, dy))
        target = None
        knots = {}
        for index in np.argsort(priority):
            point = Vector((xx[index], yy[index]))
            bucket = int((point.x - x0) / 6), int((point.y - y0) / 6)
            if bucket in knots:
                continue
            if len(knots) >= 55:
                break
            knots[bucket] = True
            if clear(ahead, point, footprint[name]):
                target = point
                break
        if target is None:
            points = route_from(start, footprint[name])
            if points is None:
                # Keep a visible short approach at plots fenced off from the road grid.
                cross = Vector((-outward.y, outward.x))
                access = [start + outward*distance + cross*side for distance in (9.5, 7, 4.5, 2.5, 1.5)
                          for side in (0, 1.5, -1.5, 3.0, -3.0)]
                end = next((p for p in access if clear(start,p,footprint[name])),None)
                if end is None:
                    missing.append(name)
                    continue
                detached.append(name)
                points = [start,end]
            else:
                joined += 1
        else:
            joined += 1
            points = [start,ahead,target]
        # Continue into the existing roadway so the join is blended rather than squared off.
        for point in (p for a,b in zip(points,points[1:]) for p in sample_line(a,b)):
            x = (point.x - x0) * width / span_x
            y = (point.y - y0) * height / span_y
            radius = max(1.4, 1.25 * width / span_x)
            x1, x2 = max(0, int(x-radius)), min(width, int(x+radius)+2)
            y1, y2 = max(0, int(y-radius)), min(height, int(y+radius)+2)
            d = np.hypot(np.arange(x1, x2)[None, :] - x, np.arange(y1, y2)[:, None] - y)
            stamp = np.clip((radius-d) / (radius*0.35), 0, 1)
            area = coverage[y1:y2, x1:x2]
            np.maximum(area, stamp, out=area)

    report = {'connected': joined, 'local_approaches': detached, 'unresolved': missing, 'field_lanes': len(lanes)}
    if mask_path is None:
        return report, coverage

    # Use a sampled shade from the authored road paint to keep the new joins in the same palette.
    road_colour = np.median(coarse[road][:, :3], axis=0) if road.any() else (0.37, 0.31, 0.22)
    for index in range(3):
        paint[:, :, index] += coverage * 0.87 * (road_colour[index] - paint[:, :, index])
    result = bpy.data.images.new('Plymouth ground with access paths', width, height, alpha=False)
    result.colorspace_settings.name = image.colorspace_settings.name
    result.pixels.foreach_set(paint.reshape(-1))
    result.file_format = 'PNG'
    with TemporaryDirectory(prefix='plymouth-ground-') as folder:
        path = Path(folder) / 'Terrain_Paint.png'
        result.filepath_raw = str(path)
        result.save()
        packed = bpy.data.images.load(str(path), check_existing=False)
        packed.pack()
        texture.image = packed
    bpy.data.images.remove(result)
    # Runtime grass reads masks by increasing game Z, opposite Blender's image row order.
    write_mask(mask_path, np.rint(coverage[::-1] * 255.0).astype(np.uint8))
    return report, coverage
