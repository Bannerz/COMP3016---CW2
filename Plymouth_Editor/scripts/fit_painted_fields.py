"""Lay out farm boundaries, open gates and tracks on the plots used to bake the terrain paint."""

import argparse
import heapq
import json
import math
from pathlib import Path
import sys

import bpy
from mathutils import Vector
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from apply_annotated_layout import apply_boundaries, terrain_reader
from landscape_polish import grass_pixels
from paint_access_paths import stamp_route


ORIGIN = (-1499.5, -1495.5)
SPAN = (2995., 2995.)
STEP = 3.0
AXIS_X = np.arange(-1464., 1465., STEP)
AXIS_Y = np.arange(-255., 1456., STEP)


def plot_sides(outline):
    points = [Vector(point) for point in outline]
    # The bake's edges were clipped to a five-metre terrain grid. Remove the
    # near-collinear clip vertices while retaining the actual plot corners.
    while len(points) > 3:
        def deviation(i):
            a, b, c = points[i-1], points[i], points[(i+1) % len(points)]
            span = c-a
            return abs(span.cross(b-a))/max(.001, span.length)
        index = min(range(len(points)), key=deviation)
        if deviation(index) > .45:
            break
        del points[index]
    return points


def raster_plot(mask, points):
    xs, ys = zip(*points)
    s, e = AXIS_X.searchsorted([min(xs), max(xs)], side='left')
    b, t = AXIS_Y.searchsorted([min(ys), max(ys)], side='left')
    target = mask[b:t, s:e]
    x, y = AXIS_X[None,s:e], AXIS_Y[b:t,None]
    inside = np.zeros(target.shape, dtype=bool)
    for a, c in zip(points, points[1:]+points[:1]):
        if abs(c.y-a.y) > .001:
            inside ^= ((y > a.y) != (y > c.y)) & (x < a.x+(y-a.y)*(c.x-a.x)/(c.y-a.y))
    target |= inside


def route_grid(scene, fields, roads, height, catalog):
    shape = (AXIS_Y.size, AXIS_X.size)
    cropped = np.zeros(shape, dtype=bool)
    for _, points in fields:
        raster_plot(cropped, points)
    ground = np.asarray([[height(x,y) for x in AXIS_X] for y in AXIS_Y])
    dzdy, dzdx = np.gradient(ground, STEP)
    steepness = np.hypot(dzdx, dzdy)
    available = (ground > 1.7) & (steepness < .54) & ~cropped
    for ob in scene.objects:
        if not ob.get('editor_enabled', True):
            continue
        entry = catalog.get(ob.get('template_id'))
        if entry and entry['kind'] in ('house', 'church', 'trade') and not ob.get('placement_cloud'):
            lo, hi = entry['bounds']
            corners = [(ob.matrix_world @ Vector((x,y,0))).xy
                       for x,y in ((lo[0],lo[1]), (hi[0],lo[1]), (hi[0],hi[1]), (lo[0],hi[1]))]
            centre = sum(corners, Vector((0,0)))/4
            grown = [p+(p-centre).normalized()*2.4 for p in corners]
            xs, ys = zip(*grown)
            s, e = AXIS_X.searchsorted([min(xs), max(xs)], side='left')
            b, t = AXIS_Y.searchsorted([min(ys), max(ys)], side='left')
            available[b:t,s:e] = False
    iy = np.floor((AXIS_Y-ORIGIN[1])*roads.shape[0]/SPAN[1]).astype(int)
    ix = np.floor((AXIS_X-ORIGIN[0])*roads.shape[1]/SPAN[0]).astype(int)
    seeds = (roads[iy[:,None],ix] > .22) & available
    # Prefer the middle of a lane and avoid the edge of an escarpment.
    narrow = np.zeros(shape, dtype=float)
    for dj,di in ((-1,0),(1,0),(0,-1),(0,1)):
        narrow += np.roll(cropped, (dj,di), axis=(0,1)) * .35
    return available, seeds, 1.0+steepness*2.8+narrow


def road_connections(available, seeds, cost):
    rows, cols = available.shape
    available, cost = available.ravel(), cost.ravel()
    distance = [math.inf]*(rows*cols)
    parents = [-1]*(rows*cols)
    queue = [(0.,int(index)) for index in np.flatnonzero(seeds)]
    for _, index in queue:
        distance[index] = 0
    heapq.heapify(queue)
    moves = [(-1,0), (1,0), (0,-1), (0,1), (-1,-1), (-1,1), (1,-1), (1,1)]
    while queue:
        accumulated, index = heapq.heappop(queue)
        if accumulated != distance[index]:
            continue
        j,i = divmod(index, cols)
        for dj,di in moves:
            if not (0 <= j+dj < rows and 0 <= i+di < cols):
                continue
            target = index+dj*cols+di
            if not available[target]:
                continue
            diagonal = di != 0 and dj != 0
            if diagonal and not (available[index+di] and available[index+dj*cols]):
                continue
            value = accumulated+cost[target]*(1.4142 if diagonal else 1.)
            if value < distance[target]:
                distance[target], parents[target] = value, index
                heapq.heappush(queue, (value,target))
    return distance,parents


def grid_point(index):
    j,i = divmod(index, AXIS_X.size)
    return Vector((AXIS_X[i], AXIS_Y[j]))


def find_gate(points, distance, height, previous_gates):
    choices = []
    for side,(a,b) in enumerate(zip(points,points[1:]+points[:1])):
        span = b-a
        if span.length < 22.:
            continue
        tangent = span.normalized()
        outward = Vector((tangent.y,-tangent.x))
        count = max(2, math.ceil((span.length-22)/6))
        for position in np.linspace(11,span.length-11,count):
            gate = a+tangent*position
            if any((gate-other).length < 8. for other in previous_gates):
                continue
            z = height(*gate)
            inside, outside = gate-outward*4.8, gate+outward*4.8
            if z < 2.4 or max(abs(height(*q)-z) for q in (inside,outside)) > 1.65:
                continue
            i,j = round((outside.x-AXIS_X[0])/STEP),round((outside.y-AXIS_Y[0])/STEP)
            if not (0<=i<AXIS_X.size and 0<=j<AXIS_Y.size):
                continue
            grid_index = j*AXIS_X.size+i
            if math.isfinite(distance[grid_index]):
                bend = (grid_point(grid_index)-outside).length
                corner = abs(position/span.length-.5)
                choices.append((distance[grid_index]+bend+corner*4,side,gate,tangent,outward,grid_index))
    return min(choices,key=lambda choice:choice[0]) if choices else None


def collection(scene, name):
    result = bpy.data.collections.new(name)
    scene.collection.children.link(result)
    return result


def add_lane(group, name, route, height):
    data = bpy.data.curves.new(name,'CURVE')
    data.dimensions = '3D'
    spline = data.splines.new('POLY')
    spline.points.add(len(route)-1)
    for vertex,p in zip(spline.points,route):
        vertex.co = (*p,height(*p)+.08,1.)
    obj = bpy.data.objects.new(name,data)
    group.objects.link(obj)
    obj.color = (.57,.36,.18,1.)
    obj['editor_field_lane'] = True
    obj['editor_field_lane_width'] = 2.8


def add_gate(group, name, centre, tangent, outward, height, stone, wood):
    verts, faces, materials = [], [], []
    def beam(a,b,width,bottom,top,material):
        direction = (b-a).normalized()
        cross = Vector((-direction.y,direction.x))*width*.5
        base = len(verts)
        za,zb = height(*a),height(*b)
        verts.extend([(*p,z+offset) for offset in (bottom,top)
                      for q,z in ((a,za),(b,zb)) for p in (q-cross,q+cross)])
        faces.extend(tuple(base+k for k in face) for face in (
            (0,1,3,2),(0,2,6,4),(1,5,7,3),(4,6,7,5),(0,4,5,1),(2,3,7,6)))
        materials.extend([material]*6)
    for side in (-1,1):
        post=centre+tangent*2.70*side
        beam(post-tangent*.29,post+tangent*.29,.56,-.24,1.46,0)
        beam(post-tangent*.34,post+tangent*.34,.65,1.37,1.52,0)
    # The timber leaf is propped open on the field side of the entrance.
    hinge=centre-tangent*2.70-outward*.23
    tip=hinge-outward*3.25-tangent*.45
    for p in (hinge,tip):
        beam(p-outward*.09,p+outward*.09,.16,.24,1.28,1)
    for level in (.42,.75,1.12):
        beam(hinge,tip,.10,level,level+.12,1)
    name=f'{name} | open farm gate'
    mesh=bpy.data.meshes.new(name)
    mesh.from_pydata(verts,[],faces)
    mesh.materials.append(stone)
    mesh.materials.append(wood)
    for face,index in zip(mesh.polygons,materials):
        face.material_index=index
    mesh.update()
    ob=bpy.data.objects.new(name,mesh)
    group.objects.link(ob)
    ob['editor_annotated_geometry']=True
    ob['collision_kind']='triangles'


def simplify_route(route):
    result = [route[0]]
    for a,b,c in zip(route,route[1:],route[2:]):
        if abs((b-a).cross(c-b)) > .01:
            result.append(b)
    if (result[-1]-route[-1]).length > .01:
        result.append(route[-1])
    return result


def deepen_hedges(guides, inward):
    thickened = dict(guides)
    for name, runs in guides.items():
        for row in (2,3):
            depth = .66*(row-1)
            for run in runs:
                a,b = (Vector(p) for p in run)
                if (b-a).length < 10+2*depth:
                    continue
                tangent = (b-a).normalized()
                start = a+inward[name]*depth+tangent*(depth+.45)
                end = b+inward[name]*depth-tangent*(depth+.45)
                thickened[f'{name} | inner row {row}'] = [[list(start),list(end)]]
    return thickened


def nearby_lane(index, available, distance, lanes):
    """Join a nearby branch when the space between them is wide enough for a track."""
    cols = AXIS_X.size
    j,i = divmod(index,cols)
    start = grid_point(index)
    candidates = []
    for dy in range(-8,9):
        for dx in range(-8,9):
            if not (0<=i+dx<cols and 0<=j+dy<AXIS_Y.size):
                continue
            target = index+dy*cols+dx
            separation = math.hypot(dx,dy)
            if target in lanes and separation<=8 and distance[target] <= distance[index]+2:
                candidates.append((separation+distance[target]*.08,target))
    for _,target in sorted(candidates):
        end = grid_point(target)
        count = math.ceil((end-start).length / (STEP*.5))
        if count == 0:
            return end
        points = [start.lerp(end,k/count) for k in range(count+1)]
        if all(available[round((p.y-AXIS_Y[0])/STEP),round((p.x-AXIS_X[0])/STEP)] for p in points):
            return end
    return None


def main():
    root = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--terrain',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--report',type=Path,required=True)
    args = parser.parse_args(sys.argv[sys.argv.index('--')+1:])
    scene = bpy.context.scene
    assert scene.get('editor_has_map_markup') and not scene.get('editor_has_painted_field_network')
    assert Path(bpy.data.filepath).resolve()!=args.output.resolve()
    fields = [(entry['name'].split(' | ')[0],plot_sides(entry['polygon']))
              for entry in json.loads((root/'Planting_Exclusions.json').read_text())
              if entry['name'].startswith('Field ')]
    roads = grass_pixels(root/'Boundary_Roads.png')
    catalog = json.loads((root/'catalog.json').read_text())['assets']
    height = terrain_reader(args.terrain)
    available,seeds,cost = route_grid(scene,fields,roads,height,catalog)
    distance,parents = road_connections(available,seeds,cost)
    print('FIELD_GRID',len(fields),'plots',int(seeds.sum()),'road cells',flush=True)

    markup = bpy.data.collections['MAP MARKUP | boundaries and stone bridges']
    markup.name = 'MAP MARKUP | stone bridges'
    for obj in list(scene.objects):
        if obj.get('editor_inferred_hedge') or (markup.objects.get(obj.name) and obj.name.startswith('Annotated wall ')):
            bpy.data.objects.remove(obj,do_unlink=True)
    old_hedges = bpy.data.collections.get('Inferred hedgerows | editable')
    if old_hedges and not old_hedges.objects:
        bpy.data.collections.remove(old_hedges)
    group = collection(scene,'FARM FIELDS | walls and gates')
    lanes = collection(scene,'FARM FIELDS | painted access lanes')
    stone = bpy.data.materials.get('Devon field bank | annotated stonework')
    wood = bpy.data.materials.new('Timber | silvered oak field gates')
    wood.diffuse_color=(.23,.15,.085,1.)
    coverage = np.zeros_like(roads)
    guides, inward, wall_names, taken, gates, missing = {},{},set(),set(),[],[]
    gate_locations = []
    for name,points in fields:
        entrance = find_gate(points,distance,height,gate_locations)
        if entrance:
            _, entry_side, gate, tangent, outward, index = entrance
            gate_locations.append(gate)
            route = [gate-outward*4.0,gate,gate+outward*4.8]
            branch = []
            while index >= 0:
                p = grid_point(index)
                if (p-route[-1]).length > .03:
                    route.append(p)
                if index in taken:
                    break
                if len(branch) % 3 == 0:
                    join = nearby_lane(index,available,distance,taken)
                    if join is not None:
                        route.append(join)
                        break
                branch.append(index)
                index = parents[index]
            taken.update(branch)
            route = simplify_route(route)
            stamp_route(coverage,route,ORIGIN,SPAN,1.8)
            add_lane(lanes,f'{name} | access lane',route,height)
            add_gate(group,name,gate,tangent,outward,height,stone,wood)
            gates.append({'plot':name,'position':list(gate),'direction':list(outward),'points':[list(q) for q in route]})
        else:
            missing.append(name)
            entry_side = -1
        for side,(a,b) in enumerate(zip(points,points[1:]+points[:1])):
            length = (b-a).length
            if length < 3.:
                continue
            key = f'{name} edge {side+1}'
            dx,dy = (b-a).normalized()
            side_inward = Vector((-dy,dx))
            if side == entry_side:
                for end,segment in enumerate(((a,gate-tangent*2.70),(gate+tangent*2.70,b)),1):
                    label=f'{key} gate side {end}'
                    guides[label] = [list(p) for p in segment]
                    inward[label] = side_inward
                    wall_names.add(label)
            else:
                guides[key] = [list(a),list(b)]
                inward[key] = side_inward
                # Keep some stone faces along the lanes and allow taller growth on the back boundaries.
                if side == (entry_side+2)%len(points) and length>34 and int(name.split()[-1])%3==0:
                    wall_names.add(key)
    np.maximum(roads,coverage,out=roads)
    walls,hedges = apply_boundaries(scene,group,stone,guides,roads,height,[],wall_names)
    hedge_rows = deepen_hedges(hedges,inward)
    scene['editor_inferred_hedge_guides']=json.dumps(hedge_rows,separators=(',',':'))
    scene['editor_has_inferred_hedgerows']=False
    scene['editor_has_painted_field_network']=True
    args.report.write_text(json.dumps({'walls':walls,'gates':gates,'plots':len(fields),
                                     'missing':missing,'hedge_guides':len(hedges),
                                     'hedge_rows':len(hedge_rows)},indent=2),encoding='utf8')
    bpy.ops.wm.save_as_mainfile(filepath=str(args.output.resolve()),relative_remap=False)
    print('PAINTED_FIELDS',walls,'wall runs',len(gates),'gates',len(hedges),'hedge guides; without gates:',missing,flush=True)


if __name__ == '__main__':
    main()
