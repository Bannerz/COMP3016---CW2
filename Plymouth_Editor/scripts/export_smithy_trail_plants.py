"""Export reusable trailside plants from the existing Blender templates."""

from pathlib import Path

import bpy
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from pack_world import export_runtime_glb


ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT.parent / 'assets' / 'objects' / 'Smithy_Trail'
PLANTS = {
    'Hawthorn': 'Shrubs/Shrub_Hawthorn.blend',
    'Bramble': 'Shrubs/Shrub_Bramble.blend',
    'Gorse': 'Shrubs/Shrub_Gorse.blend',
    'Fern': 'Grass/Coast_Grass_Fern.blend',
    'Hazel': 'Trees/Tree_Hazel_Coppice.blend',
}


def export_plants():
    OUTPUT.mkdir(parents=True, exist_ok=True)
    for name, source in PLANTS.items():
        bpy.ops.wm.open_mainfile(filepath=str(ROOT / 'Templates' / source))
        bpy.ops.object.select_all(action='DESELECT')
        for obj in bpy.context.scene.objects:
            if obj.type == 'MESH':
                obj.select_set(True)
                if name != 'Hazel':
                    for material in obj.data.materials:
                        # MapPreview uses these prefixes to select alpha testing and wind.
                        if material.name.startswith(('Wildflower cutout |', 'Tree leaves |')):
                            continue
                        material.name = f'Detail foliage | supplied {obj.name}'
        export_runtime_glb(OUTPUT / f'{name}.glb', use_selection=True,
                           export_yup=True, export_animations=False)


if __name__ == '__main__':
    export_plants()
