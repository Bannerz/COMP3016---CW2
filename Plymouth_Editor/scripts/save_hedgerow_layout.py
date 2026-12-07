"""Put the validated field hedge placements into the Blender authoring layout."""

import argparse
import json
import sys
from pathlib import Path

import bpy
from mathutils import Matrix

sys.path.insert(0,str(Path(__file__).resolve().parent))
from field_hedges import HEDGE_VARIANTS, hedge_mesh
from boundary_saplings import BoundarySaplings, raise_boundary_saplings

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--report',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--inferred-only',action='store_true')
    args=parser.parse_args(sys.argv[sys.argv.index('--')+1:])
    scene=bpy.context.scene
    assert scene.get('editor_schema')==1
    flag = 'editor_has_inferred_hedgerows' if args.inferred_only else 'editor_has_hedgerows'
    assert not scene.get(flag), 'This layout already contains these editable hedges.'
    assert Path(bpy.data.filepath).resolve()!=args.output.resolve()
    placements=json.loads(args.report.read_text(encoding='utf-8'))['field_hedges']['placements']
    placements=[p for p in placements if ('guide' in p)==args.inferred_only]
    assert placements
    saplings = BoundarySaplings()
    variants = {variant[0]: variant for variant in HEDGE_VARIANTS}
    fallbacks = {}
    rows=bpy.data.collections.new('Inferred hedgerows | editable' if args.inferred_only else 'Field hedgerows | editable')
    scene.collection.children.link(rows)
    for placement in placements:
        source_name = placement.get('source_model', placement['model'])
        existing = bpy.data.meshes.get(placement['model']) or bpy.data.meshes.get(source_name)
        if existing:
            mesh = saplings.fit(existing)
        else:
            variant = source_name.partition('.')[0]
            if variant not in fallbacks:
                fallbacks[variant] = hedge_mesh(*variants[variant], saplings)[0]
            mesh = fallbacks[variant]
        obj=bpy.data.objects.new(placement['name'].replace('Field hedge','Hedge edit',1),mesh)
        rows.objects.link(obj)
        obj.matrix_world=Matrix(placement['matrix'])
        if args.inferred_only:
            obj['editor_inferred_hedge']=placement['guide']
        else:
            obj['editor_field_hedge']=placement['wall']
        obj['editor_field_hedge_name']=placement['name']
    scene[flag]=True
    raise_boundary_saplings(tuple(scene.objects), remember_plan=True)
    bpy.ops.wm.save_as_mainfile(filepath=str(args.output.resolve()),relative_remap=False)
    print('EDITABLE_HEDGES',len(placements),flush=True)

if __name__=='__main__':
    main()
