"""Apply the annotated field network, stone crossings and Mount Batten to a Blender layout."""

import argparse
import json
import math
import struct
import sys
from collections import defaultdict
from pathlib import Path

import bpy
import numpy as np
from mathutils import Vector

sys.path.insert(0,str(Path(__file__).resolve().parent))
from landscape_polish import grass_pixels
from repair_boundaries import rebuild, rectangle, rectangle_bins, intersects


def smooth(low, high, value):
    t = max(0.,min(1.,(value-low)/(high-low)))
    return t*t*(3-2*t)


def terrain_reader(path):
    raw=path.read_bytes()
    w,h,x0,z0,dx,dz=struct.unpack_from('<IIffff',raw)
    grid=memoryview(raw)[24:].cast('f')
    def height(x,y):
        u=max(0,min(w-1.0001,(x-x0)/dx))
        v=max(0,min(h-1.0001,(-y-z0)/dz))
        i,j=int(u),int(v)
        a,b=u-i,v-j
        k=j*w+i
        return (grid[k]+(grid[k+1]-grid[k])*a)*(1-b)+(grid[k+w]+(grid[k+w+1]-grid[k+w])*a)*b
    return height


def add_bridge(collection, material, name, start, end, height, millbay):
    length=(end-start).length
    tangent=(end-start)/length
    normal=Vector((-tangent.y,tangent.x))
    entrance,exit=height(*start)+.035,height(*end)+.035
    span_count=math.ceil(length/(15.5 if millbay else 14.0))
    span=length/span_count
    vertices,faces=[],[]
    def xyz(u,v,z):
        p=start+tangent*u+normal*v
        return (p.x,p.y,z)
    def deck(u):
        t=u/length
        return (1-t)*entrance+t*exit + (3.8 if millbay else .38)*math.sin(math.pi*t)**2
    def strip(stations, half, lower, upper):
        root=len(vertices)
        for u in stations:
            vertices.extend((xyz(u,-half,lower(u)),xyz(u,half,lower(u)),
                             xyz(u,-half,upper(u)),xyz(u,half,upper(u))))
        for i in range(len(stations)-1):
            a,b=root+4*i,root+4*i+4
            faces.extend(((a,a+1,b+1,b),(a,b,b+2,a+2),(a+1,a+3,b+3,b+1),(a+2,b+2,b+3,a+3)))
        a,b=root,root+4*(len(stations)-1)
        faces.extend(((a,a+2,a+3,a+1),(b,b+1,b+3,b+2)))
    stations=np.linspace(0,length,span_count*18+1)
    def arch_bottom(u):
        centre=min(span_count-1,int(u/span))*span + span*.5
        radial=abs(u-centre)/(span*.5-.76)
        if radial>=1:
            return min(height(*(start+tangent*u))-.43, -.8 if millbay else 7.5)
        rise=3.2 if millbay else 6.7
        return deck(u)-1.03-rise+rise*math.sqrt(1-radial*radial)
    strip(stations,2.7,arch_bottom,deck)
    # Thin parapets and continuous stone caps on each side of the deck.
    for v in (-2.50,2.50):
        offset=len(vertices)
        strip(stations,.21,lambda u:deck(u)-.025,lambda u:deck(u)+.88)
        for i in range(offset,len(vertices)):
            x,y,z=vertices[i]
            vertices[i]=(x+normal.x*v,y+normal.y*v,z)
    mesh=bpy.data.meshes.new(name)
    mesh.from_pydata(vertices,[],faces)
    mesh.update()
    mesh.materials.append(material)
    obj=bpy.data.objects.new(name,mesh)
    collection.objects.link(obj)
    obj['editor_annotated_geometry']=True
    obj['collision_kind']='triangles'
    return {'name':name,'length':length,'arches':span_count,'ends':[list(start),list(end)],
            'deck_heights':[entrance,exit]}


def apply_boundaries(scene, collection, material, guides, image, height, bridge_boxes, wall_names=None):
    rows,cols=image.shape
    occupied=defaultdict(list)
    def add_shape(shape):
        for cell in rectangle_bins(shape):
            occupied[cell].append(shape)
    for shape in bridge_boxes:
        add_shape(shape)
    for obj in scene.objects:
        n=obj.name.lower()
        if obj.type!='MESH' or not obj.get('editor_geometry') or obj.hide_render:
            continue
        if any(k in n for k in (' enclosure',' gate ')):
            # These enclosure meshes contain disconnected straight strips. Reserve actual faces.
            verts=[obj.matrix_world@v.co for v in obj.data.vertices]
            for face in obj.data.polygons:
                xy=[verts[i] for i in face.vertices]
                left,right=min(q.x for q in xy),max(q.x for q in xy)
                bottom,top=min(q.y for q in xy),max(q.y for q in xy)
                yc=(bottom+top)*.5
                if min(right-left,top-bottom)<.04:
                    continue
                add_shape(rectangle(Vector((left,yc,0)),Vector((right,yc,0)),top-bottom+.09))
        elif n.endswith(' | artistic stream'):
            verts=[obj.matrix_world@v.co for v in obj.data.vertices]
            for i in range(0,len(verts)-3,2):
                a,b=(verts[i]+verts[i+1])*.5,(verts[i+2]+verts[i+3])*.5
                if (b-a).xy.length>.03:
                    add_shape(rectangle(a,b,max((verts[i]-verts[i+1]).xy.length,
                                                 (verts[i+2]-verts[i+3]).xy.length)+.5))
    def road(p, shoulder):
        for s in (-.63,0,.63):
            q=p+shoulder*s
            i,j=math.floor((q.x+1499.5)*cols/2995),math.floor((q.y+1495.5)*rows/2995)
            if 0<=i<cols and 0<=j<rows and image[j,i]>.12:
                return True
        return False
    hedge_guides={}
    walls=0
    for index,(name,line) in enumerate(guides.items()):
        points=[Vector(p) for p in line]
        length=sum((b-a).length for a,b in zip(points,points[1:]))
        # Use dry-stone walls on selected long runs and leafy hedges on the closer divisions.
        stone = name in wall_names if wall_names is not None else length>=42 and index%3==0
        if not stone:
            hedge_guides[name]=[line]
            continue
        spans=[]
        for start,end in zip(points,points[1:]):
            length=(end-start).length
            count=max(1,math.ceil(length/.4))
            if length<.025:continue
            d=(end-start).normalized()
            shoulder=Vector((-d.y,d.x))
            run=None
            for k in range(count+1):
                keep=False
                if k<count:
                    a,b=start.lerp(end,k/count),start.lerp(end,(k+1)/count)
                    p=(a+b)*.5
                    z=height(*p)
                    shape=rectangle(Vector((*a,0)),Vector((*b,0)),.76)
                    candidates={id(o):o for cell in rectangle_bins(shape) for o in occupied[cell]}
                    keep=(z>1.4 and not road(p,shoulder) and abs(height(*a)-height(*b))<.45
                          and not any(intersects(shape,other,.035) for other in candidates.values()))
                if keep:
                    if run is None:run=k
                elif run is not None:
                    a,b=start.lerp(end,run/count),start.lerp(end,k/count)
                    if (b-a).length>=1.25:
                        za,zb=height(*a),height(*b)
                        spans.append((Vector((*a,za)),Vector((*b,zb)),.76,1.04,1.04))
                    run=None
        if not spans:
            hedge_guides[name]=[line]
            continue
        # Resample long continuous runs so the wall base follows the slopes.
        split=[]
        for a,b,width,start_height,end_height in spans:
            count=max(1,math.ceil((b-a).xy.length/3.5))
            for i in range(count):
                u,v=a.lerp(b,i/count),a.lerp(b,(i+1)/count)
                u.z,v.z=height(*u.xy),height(*v.xy)
                split.append((u,v,width,start_height,end_height))
            add_shape(rectangle(a,b,width))
        mesh=bpy.data.meshes.new(f'Annotated wall {name}')
        mesh.materials.append(material)
        body=bpy.data.objects.new(mesh.name,mesh)
        collection.objects.link(body)
        rebuild(body,split)
        body['editor_annotated_geometry']=True
        body['collision_kind']='triangles'
        walls+=1
    return walls,hedge_guides


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--data',type=Path,required=True)
    parser.add_argument('--terrain',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args(sys.argv[sys.argv.index('--')+1:])
    scene=bpy.context.scene
    assert scene.get('editor_schema')==1
    assert Path(bpy.data.filepath).resolve()!=args.output.resolve()
    assert not scene.get('editor_has_map_markup')
    data=json.loads(args.data.read_text(encoding='utf-8'))
    height=terrain_reader(args.terrain)
    collection=bpy.data.collections.new('MAP MARKUP | boundaries and stone bridges')
    scene.collection.children.link(collection)
    material=bpy.data.materials.new('Devon field bank | annotated stonework')
    material.diffuse_color=(.35,.30,.24,1)
    for obj in list(scene.objects):
        n=obj.name.lower()
        if obj.get('editor_inferred_hedge') or obj.get('editor_field_hedge'):
            bpy.data.objects.remove(obj,do_unlink=True)
        elif obj.get('editor_geometry') and ('dry stone field wall' in n or 'westbrook footbridge' in n):
            obj['editor_enabled']=False
            obj.hide_render=obj.hide_viewport=True
    for name in ('Field hedgerows | editable','Inferred hedgerows | editable'):
        previous=bpy.data.collections.get(name)
        if previous and not previous.objects and not previous.children:
            bpy.data.collections.remove(previous)
    scene['editor_has_hedgerows']=True
    scene['editor_has_inferred_hedgerows']=False
    bridges=[]
    blockers=[]
    for name,(a,b) in data['bridges'].items():
        a,b=Vector(a),Vector(b)
        millbay='Millbay' in name
        bridges.append(add_bridge(collection,material,name,a,b,height,millbay))
        t=(b-a).normalized()
        blockers.append(rectangle(Vector((*(a-t*5),0)),Vector((*(b+t*5),0)),9.0))
    roads=grass_pixels(args.data.resolve().with_name('Boundary_Roads.png'))
    walls,hedges=apply_boundaries(scene,collection,material,data['guides'],roads,height,blockers)
    scene['editor_inferred_hedge_guides']=json.dumps(hedges,separators=(',',':'))
    terrain=next(o for o in scene.objects if o.get('editor_terrain'))
    cx,cy=data['mount_batten']
    peak=0
    for vert in terrain.data.vertices:
        x,y,z=vert.co
        distance=math.hypot((x-cx)/116.,(y-cy)/125.)
        seaward=smooth(cx-12,cx-78,x)
        rim=(1-.76*seaward)
        lift=20.*(1-smooth(.59,.90+.27*rim,distance))*smooth(.65,3.25,z)
        if lift>.001:
            vert.co.z+=lift
            peak=max(peak,float(vert.co.z))
    terrain.data.update()
    scene['editor_has_map_markup']=True
    args.report.write_text(json.dumps({'walls':walls,'hedge_guides':len(hedges),'bridges':bridges,
                                       'mount_batten_peak':peak},indent=2),encoding='utf8')
    bpy.ops.wm.save_as_mainfile(filepath=str(args.output.resolve()),relative_remap=False)
    print('MARKUP',walls,'wall runs',len(hedges),'hedge guides',len(bridges),'bridges',peak,flush=True)


if __name__=='__main__':
    main()
