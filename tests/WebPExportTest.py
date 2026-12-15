"""Run with blender -b --factory-startup --python-exit-code 1 -P tests/WebPExportTest.py."""
from pathlib import Path
import sys
from tempfile import TemporaryDirectory

import bpy

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'Plymouth_Editor' / 'scripts'))
from pack_world import export_runtime_glb, pack_world, read_glb
from export_peasants import encode_atlas
from refine_npc_models import paint_atlas


def check_bindings(path, expected):
    document, binary = read_glb(path)
    assert 'EXT_texture_webp' not in document.get('extensionsRequired', [])
    assert len(document['textures']) == len(document['images']) == expected
    indices = {texture['source'] for texture in document['textures']}
    assert indices == set(range(expected))
    for image in document['images']:
        if 'uri' in image:
            payload = (path.parent / image['uri']).read_bytes()
        else:
            view = document['bufferViews'][image['bufferView']]
            start = view.get('byteOffset', 0)
            payload = binary[start:start+view['byteLength']]
            assert image['mimeType'] == 'image/webp'
        assert payload[:4] == b'RIFF' and payload[8:12] == b'WEBP'


def test_export(folder):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    for i, name in enumerate(('gauntlet_cursor.png', 'technology/physx.png')):
        bpy.ops.mesh.primitive_cube_add(location=(100+300*i, 100, 0))
        material = bpy.data.materials.new('Test ' + str(i))
        material.use_nodes = True
        nodes = material.node_tree.nodes
        tex = nodes.new('ShaderNodeTexImage')
        tex.image = bpy.data.images.load(str(ROOT / 'assets' / 'ui' / name))
        material.node_tree.links.new(tex.outputs[0], nodes.get('Principled BSDF').inputs[0])
        bpy.context.object.data.materials.append(material)

    # Force a third mesh into core.glb, reusing one of the two images.
    bpy.ops.mesh.primitive_cube_add(location=(0, 0, 0))
    bpy.context.object.name = 'Door | WebP test'
    bpy.context.object.data.materials.append(material)

    standalone = folder / 'standalone.glb'
    export_runtime_glb(standalone)
    check_bindings(standalone, 2)

    raw = folder / 'world.glb'
    bpy.ops.export_scene.gltf(filepath=str(raw), export_format='GLB', export_image_format='WEBP')
    chunks = folder / 'chunks'
    pack_world(raw, chunks)
    check_bindings(chunks / "core.glb", 1)
    parts = list(chunks.glob('part_*.glb'))
    assert len(parts) == 2
    for part in parts:
        check_bindings(part, 1)
    assert len({read_glb(p)[0]['images'][0]['uri'] for p in parts}) == 2
    atlas = encode_atlas(paint_atlas('peasant_1'))
    assert atlas[:4] == b'RIFF' and atlas[8:12] == b'WEBP'


if __name__ == '__main__':
    with TemporaryDirectory() as directory:
        test_export(Path(directory))
    print("WebP export checks passed")
