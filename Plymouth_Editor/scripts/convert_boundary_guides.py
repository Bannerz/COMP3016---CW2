"""Replace the placeholder boundary meshes with mapped hedge guides in a staged layout."""

import argparse
import json
import sys
from collections import Counter, defaultdict
from pathlib import Path

import bpy


def ridge_runs(obj):
    points = [obj.matrix_world@vertex.co for vertex in obj.data.vertices]
    keys = [(round(p.x,3),round(p.y,3)) for p in points]
    counts = Counter(keys)
    ridge = {i for i,key in enumerate(keys) if counts[key]==1}
    neighbours = defaultdict(list)
    for edge in obj.data.edges:
        a,b=edge.vertices
        if a in ridge and b in ridge:
            neighbours[a].append(b)
            neighbours[b].append(a)
    if len(ridge)*5 != len(points) or not all(1<=len(neighbours[i])<=2 for i in ridge):
        raise ValueError(f'Unexpected boundary topology: {obj.name}')
    remaining = ridge.copy()
    runs = []
    for start in sorted(i for i in ridge if len(neighbours[i])==1):
        if start not in remaining:
            continue
        current = start
        run = []
        while current in remaining:
            remaining.remove(current)
            run.append([round(points[current].x,3),round(points[current].y,3)])
            following = [i for i in neighbours[current] if i in remaining]
            if not following:
                break
            current = following[0]
        runs.append(run)
    if remaining:
        raise ValueError(f'Untraced boundary segment in {obj.name}')
    return runs


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--environment',action='store_true')
    args=parser.parse_args(sys.argv[sys.argv.index('--')+1:])
    scene=bpy.context.scene
    assert Path(bpy.data.filepath).resolve()!=args.output.resolve()
    if args.environment:
        assert scene.name.startswith('ENVIRONMENT |')
        obsolete=[obj for obj in scene.objects if obj.get('editor_source_name','').startswith(
            'Field boundary | inferred visual completion')]
        for obj in obsolete:
            bpy.data.objects.remove(obj,do_unlink=True)
        bpy.ops.wm.save_as_mainfile(filepath=str(args.output.resolve()),relative_remap=False)
        print('REMOVED_DETAILED_PLACEHOLDERS',len(obsolete),flush=True)
        return
    assert scene.get('editor_schema')==1
    assert not scene.get('editor_inferred_hedge_guides')
    prefix='Ground | Field boundary | inferred visual completion'
    sources=sorted((obj for obj in scene.objects if obj.get('editor_geometry') and obj.name.startswith(prefix)),
                   key=lambda obj:obj.name)
    assert sources
    guides={}
    for obj in sources:
        if obj.get('editor_enabled',True):
            name=obj.name[len(prefix):].removeprefix('.') or '000'
            guides[name]=ridge_runs(obj)
    scene['editor_inferred_hedge_guides']=json.dumps(guides,separators=(',',':'))
    for obj in sources:
        bpy.data.objects.remove(obj,do_unlink=True)
    bpy.ops.wm.save_as_mainfile(filepath=str(args.output.resolve()),relative_remap=False)
    print('INFERRED_BOUNDARY_GUIDES',len(sources),sum(map(len,guides.values())),flush=True)


if __name__=='__main__':
    main()
