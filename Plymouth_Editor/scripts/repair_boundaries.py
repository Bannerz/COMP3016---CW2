"""Repair the existing field boundary meshes in a separate copy of the Blender layout."""

import argparse
import json
import math
import sys
from collections import defaultdict
from pathlib import Path

import bpy
import numpy as np
from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
from landscape_polish import grass_pixels


def boundary(obj):
    name = obj.name.lower()
    return obj.type == 'MESH' and obj.get('editor_geometry') and any(part in name for part in (
        'dry stone field wall', 'west and north enclosure', 'southern enclosure left', 'southern enclosure right'))


def source_spans(obj):
    points = [obj.matrix_world @ v.co for v in obj.data.vertices]
    if obj.get('editor_boundary_spans'):
        previous = json.loads(obj['editor_boundary_spans'])
        return [(obj.matrix_world@Vector(a), obj.matrix_world@Vector(b), width, ah, bh)
                for a,b,width,ah,bh in previous]
    if len(points) % 8:
        raise ValueError(f'Unexpected boundary mesh: {obj.name}')
    spans = []
    for i in range(0, len(points), 8):
        v = points[i:i+8]
        a, b = (v[0]+v[1])/2, (v[2]+v[3])/2
        width = (v[1]-v[0]).xy.length
        if (b-a).xy.length > .12 and width > .15:
            spans.append((a, b, width, (v[4].z+v[5].z)/2-a.z, (v[6].z+v[7].z)/2-b.z))
    return spans


def rectangle(a, b, width):
    tangent = (b.xy-a.xy).normalized()
    normal = Vector((-tangent.y, tangent.x))
    return ((a.xy+b.xy)*.5, tangent, normal, (b.xy-a.xy).length*.5, width*.5)


def intersects(first, second, tolerance=.025):
    a, u, v, l, w = first
    b, s, t, m, n = second
    for axis in (u, v, s, t):
        reach = l*abs(u.dot(axis)) + w*abs(v.dot(axis)) + m*abs(s.dot(axis)) + n*abs(t.dot(axis))
        if abs((a-b).dot(axis)) >= reach - tolerance:
            return False
    return True


def rectangle_bins(shape):
    centre, _, _, length, width = shape
    radius = length + width
    for x in range(math.floor((centre.x-radius)/8), math.floor((centre.x+radius)/8)+1):
        for y in range(math.floor((centre.y-radius)/8), math.floor((centre.y+radius)/8)+1):
            yield x, y


def rebuild(obj, spans):
    runs = []
    for a,b,width,ah,bh in spans:
        if runs and (runs[-1][-1][0].xy-a.xy).length < .045:
            previous, last_width, last_height = runs[-1][-1]
            runs[-1][-1] = ((previous+a)*.5, (last_width+width)*.5, (last_height+ah)*.5)
        else:
            runs.append([(a,width,ah)])
        runs[-1].append((b,width,bh))
    vertices,faces = [],[]
    for points in runs:
        start = len(vertices)
        for i,(centre,width,height) in enumerate(points):
            before = (centre.xy-points[i-1][0].xy).normalized() if i else None
            after = (points[i+1][0].xy-centre.xy).normalized() if i+1<len(points) else None
            tangent = (before+after).normalized() if before is not None and after is not None else (before if after is None else after)
            normal = Vector((-tangent.y,tangent.x))
            alignment = abs(tangent.dot(after if after is not None else before))
            offset = normal * (width*.5/max(.72, alignment))
            for raised in (False,True):
                for side in (-1,1):
                    p = centre.xy + offset*side*(.84 if raised else 1.0)
                    vertices.append((p.x,p.y,centre.z+height if raised else centre.z-.18))
        for i in range(len(points)-1):
            a=start+4*i
            b=a+4
            faces.extend(((a,a+1,b+1,b),(a,b,b+2,a+2),(a+1,a+3,b+3,b+1),(a+2,b+2,b+3,a+3)))
        end=start+4*(len(points)-1)
        faces.extend(((start,start+2,start+3,start+1),(end,end+1,end+3,end+2)))
    mesh=bpy.data.meshes.new(obj.data.name+' | fitted boundary')
    mesh.from_pydata(vertices,[],faces)
    mesh.update()
    for material in obj.data.materials:
        mesh.materials.append(material)
    obj.data=mesh
    obj.matrix_world.identity()
    obj['editor_outward_wall_normals']=True
    obj['editor_boundary_spans']=json.dumps([[list(a),list(b),w,ah,bh] for a,b,w,ah,bh in spans])
    return len(runs)


def main():
    cli=argparse.ArgumentParser()
    cli.add_argument('--roads',type=Path,required=True)
    cli.add_argument('--output',type=Path,required=True)
    cli.add_argument('--report',type=Path,required=True)
    args=cli.parse_args(sys.argv[sys.argv.index('--')+1:])
    scene=bpy.context.scene
    assert scene.get('editor_schema')==1
    assert Path(bpy.data.filepath).resolve()!=args.output.resolve()
    roads=grass_pixels(args.roads.resolve())
    rows,cols=roads.shape
    def on_road(point):
        x=int((point.x+1499.5)*cols/2995)
        y=int((point.y+1495.5)*rows/2995)
        return 0<=x<cols and 0<=y<rows and roads[y,x]>.10

    objects=[(obj,source_spans(obj)) for obj in scene.objects if boundary(obj) and obj.get('editor_enabled',True)]
    objects.sort(key=lambda pair: ('dry stone' in pair[0].name.lower(),-sum((b-a).xy.length for a,b,*_ in pair[1]),pair[0].name))
    bins=defaultdict(list)
    catalogue=json.loads((Path(__file__).resolve().parents[1]/'catalog.json').read_text(encoding='utf-8'))['assets']
    report={'walls':[],'gate_meshes':0,'parapets':0,'building_and_bridge_footprints':0,'stream_spans':0}
    for obj in scene.objects:
        name=obj.name.lower()
        is_gate=obj.get('editor_geometry') and ' gate ' in name
        is_parapet=obj.get('template_id')=='Trade_Harbour_Defence_Wall'
        entry=catalogue.get(obj.get('template_id'))
        is_building=entry and entry['kind'] in ('house','church','trade') and not obj.get('placement_cloud')
        is_bridge=obj.get('editor_geometry') and 'bridge' in name
        if obj.type=='MESH' and name.endswith(' | artistic stream'):
            points=[obj.matrix_world@v.co for v in obj.data.vertices]
            for i in range(0,len(points)-3,2):
                a,b=(points[i]+points[i+1])*.5,(points[i+2]+points[i+3])*.5
                if (b-a).xy.length<.03:
                    continue
                width=max((points[i+1]-points[i]).xy.length,(points[i+3]-points[i+2]).xy.length)
                shape=rectangle(a,b,width+.30)
                for cell in rectangle_bins(shape):
                    bins[cell].append(shape)
                report['stream_spans']+=1
        if not (is_gate or is_parapet or is_building or is_bridge):
            continue
        if obj.type not in ('MESH','CURVE') or not obj.get('editor_enabled',True):
            continue
        corners=[obj.matrix_world@Vector(v) for v in obj.bound_box]
        lo=Vector((min(v.x for v in corners),min(v.y for v in corners),0))
        hi=Vector((max(v.x for v in corners),max(v.y for v in corners),0))
        if hi.x-lo.x>.04 and hi.y-lo.y>.04:
            mid=(lo.y+hi.y)*.5
            shape=rectangle(Vector((lo.x,mid,0)),Vector((hi.x,mid,0)),hi.y-lo.y+.10)
            for cell in rectangle_bins(shape):
                bins[cell].append(shape)
        report['gate_meshes' if is_gate else 'parapets' if is_parapet else 'building_and_bridge_footprints']+=1

    for obj, spans in objects:
        kept=[]
        hits=defaultdict(int)
        for a,b,width,ah,bh in spans:
            direction=(b-a).xy
            normal=Vector((-direction.y,direction.x)).normalized()
            count=max(1,math.ceil(direction.length/.12))
            broad=rectangle(a,b,width+.50)
            neighbours={id(other):other for cell in rectangle_bins(broad) for other in bins[cell]
                        if intersects(broad,other,0.0)}
            start=None
            for i in range(count+1):
                reason=None
                if i==count:
                    reason='end'
                else:
                    u,v=a.lerp(b,i/count),a.lerp(b,(i+1)/count)
                    centre=(u+v)*.5
                    roadside=[centre.xy+normal*(width*.5+.32)*f for f in (-1,-.5,0,.5,1)]
                    if any(on_road(point) for point in roadside):
                        reason='painted road'
                    elif neighbours and any(intersects(rectangle(u,v,width),other) for other in neighbours.values()):
                        reason='wall or gate'
                if reason is None:
                    start=i if start is None else start
                    continue
                if reason!='end':
                    hits[reason]+=1
                if start is not None:
                    t0,t1=start/count,i/count
                    if (t1-t0)*direction.length>.28:
                        kept.append((a.lerp(b,t0),a.lerp(b,t1),width,ah+(bh-ah)*t0,ah+(bh-ah)*t1))
                    start=None
        if kept:
            runs=rebuild(obj,kept)
            for a,b,width,*_ in kept:
                shape=rectangle(a,b,width)
                for cell in rectangle_bins(shape):
                    bins[cell].append(shape)
        else:
            # Keep the source and stable ID in the Blender file for later editing.
            obj['editor_enabled']=False
            obj.hide_render=True
            obj.hide_viewport=True
            runs=0
        report['walls'].append({'name':obj.name,'runs':runs,'source_spans':len(spans),
                                'kept_spans':len(kept),'clipped_samples':dict(hits)})
    args.report.write_text(json.dumps(report,indent=2),encoding='utf-8')
    bpy.ops.wm.save_as_mainfile(filepath=str(args.output.resolve()),relative_remap=False)
    print('BOUNDARIES',len(objects),sum(w['runs'] for w in report['walls']),
          sum(bool(w['clipped_samples']) for w in report['walls']),flush=True)


if __name__=='__main__':
    main()
