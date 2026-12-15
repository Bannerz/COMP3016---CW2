"""Run with Blender's Python or any Python with NumPy installed."""
from pathlib import Path
import struct
import sys
from tempfile import TemporaryDirectory

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'Plymouth_Editor/scripts'))
from optimize_assets import array, heightmap_proxy, optimize_geometry, woodland_instances
from pack_world import read_glb


def test_grid(folder):
    w, h = 4, 3
    heights = np.arange(w*h, dtype='<f4')
    x, z = np.meshgrid(np.arange(w)*2-3, np.arange(h)*3-2)
    positions = np.column_stack((x.ravel(), heights, z.ravel())).astype('<f4')
    indices = np.array([0, 4, 1, 1, 4, 5], dtype='<u2')
    binary = positions.tobytes() + indices.tobytes()
    doc = {
        'buffers': [{'byteLength': len(binary)}],
        'bufferViews': [{'byteLength': positions.nbytes},
                        {'byteOffset': positions.nbytes, 'byteLength': indices.nbytes}],
        'accessors': [
            {'type': 'VEC3', 'componentType': 5126, 'count': len(positions), 'bufferView': 0},
            {'type': 'SCALAR', 'componentType': 5123, 'count': len(indices), 'bufferView': 1}],
        'materials': [{'name': 'Plymouth terrain | painted ground'}],
        'meshes': [{'primitives': [{'attributes': {'POSITION': 0}, 'indices': 1, 'material': 0}]}]
    }
    path = folder / 'terrain.bin'
    header = struct.pack('<IIffff', w, h, -3., -2., 2., 3.)
    path.write_bytes(header + (heights+1).tobytes())
    try:
        heightmap_proxy(doc, binary, path)
    except ValueError:
        pass
    else:
        raise AssertionError('Mismatched heightmap accepted')
    path.write_bytes(header + heights.tobytes())
    result = heightmap_proxy(doc, binary, path)
    corners = array(doc, result, 0)
    assert corners.shape == (4, 3)
    assert np.array_equal(corners.min(axis=0), positions.min(axis=0))
    assert np.array_equal(corners.max(axis=0), positions.max(axis=0))
    assert array(doc, result, 1).ravel().tolist() == [0, 2, 1, 1, 2, 3]
    assert heightmap_proxy(doc, result, path) == result


def test_woodland(folder):
    doc = {'scenes': [{'nodes': [0, 1]}], 'meshes': [{}],
           'nodes': [{'mesh': 0}, {'mesh': 0, 'translation': [1, 2, 3], 'scale': [2, 3, 4]}]}
    path = folder / 'plants.glb'
    woodland_instances(path, doc)
    assert doc['nodes'] == [{'name': 'Prototype 0', 'mesh': 0}]
    data = path.with_suffix('.bin').read_bytes()
    assert struct.unpack_from('<4sII', data) == (b'PWP1', 1, 2)
    assert struct.unpack_from('<I12f', data, 64) == (0, 2,0,0,1, 0,3,0,2, 0,0,4,3)


def test_runtime():
    assets = ROOT / 'assets'
    doc, binary = read_glb(assets / 'world/chunks/core.glb')
    assert any(m.get('name') == 'Plymouth heightmap proxy' for m in doc['meshes'])
    assert optimize_geometry(doc, binary) == binary
    for path in assets.rglob('*.glb'):
        doc, _ = read_glb(path)
        for image in doc.get('images', []):
            if 'uri' in image:
                target = path.parent / image['uri']
                assert target.is_file() or target.with_suffix('.webp').is_file(), target


if __name__ == '__main__':
    with TemporaryDirectory() as tmp:
        test_grid(Path(tmp))
        test_woodland(Path(tmp))
    test_runtime()
    print('Asset packing checks passed')
