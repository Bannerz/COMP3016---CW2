"""Convert editable hedge markers to saplings and write a separate layout file."""

import argparse
from pathlib import Path
import sys

import bpy

sys.path.insert(0, str(Path(__file__).resolve().parent))
from boundary_saplings import BoundarySaplings, mesh_bounds, raise_boundary_saplings


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args(sys.argv[sys.argv.index('--') + 1:])
    output = args.output.resolve()
    if output == Path(bpy.data.filepath).resolve() or bpy.context.scene.get('editor_schema') != 1:
        raise ValueError('Open Map_Layout.blend and choose a separate output file.')

    fitter = BoundarySaplings()
    replacements = {}
    count = 0
    for obj in bpy.context.scene.objects:
        if obj.type != 'MESH' or not (obj.get('editor_field_hedge') or obj.get('editor_inferred_hedge')):
            continue
        source = obj.data
        if source.get('field_boundary_sapling'):
            continue
        if source not in replacements:
            sapling = fitter.fit(source)
            if any(abs(a - b) > .0001 for aa, bb in zip(mesh_bounds(source), mesh_bounds(sapling))
                   for a, b in zip(aa, bb)):
                raise RuntimeError(f'Boundary envelope changed for {source.name}')
            replacements[source] = sapling
        obj.data = replacements[source]
        count += 1

    raise_boundary_saplings(tuple(bpy.context.scene.objects), remember_plan=True)
    output.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=str(output), relative_remap=True, compress=True)
    print(f'BOUNDARY_SAPLINGS {count} objects, {len(set(replacements.values()))} shared sapling meshes', flush=True)


if __name__ == '__main__':
    main()
