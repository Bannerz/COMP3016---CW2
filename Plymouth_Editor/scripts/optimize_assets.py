"""Compact runtime assets. Run with Blender's Python and NumPy, or import from the exporters."""
import argparse
import ctypes
from functools import lru_cache
import hashlib
import os
from pathlib import Path
import struct
import sys
from tempfile import TemporaryDirectory

import numpy as np


def write_triangles(file, xyz):
    # Compare float bit patterns, including signed zero. Order vertices by first use.
    points = xyz.view('<u4').reshape(-1, 3)
    count = len(points) // 3
    if len(points) != 3 * count or count > 5000000:
        raise ValueError("Invalid collider size")
    _, first, inverse = np.unique(points.view('V12').ravel(), return_index=True, return_inverse=True)
    if not count or len(first) * 12 + len(points) * 4 + 4 >= points.nbytes:
        file.write(struct.pack('<I', count))
        file.write(points.tobytes())
        return
    order = np.argsort(first)
    vertices = points[first[order]]
    indices = np.argsort(order)[inverse.ravel()].astype('<u4')
    file.write(struct.pack('<II', count | 0x80000000, len(vertices)))
    for axis in vertices.T:
        diff = axis.copy()
        diff[1:] ^= axis[:-1]
        file.write(diff.view('u1').reshape(-1, 4).T.tobytes())
    indices[1:] -= indices[:-1]
    file.write(indices.view('u1').reshape(-1, 4).T.tobytes())


def compact_colliders(path):
    data = path.read_bytes()
    start = 4 + 24 * struct.unpack_from('<I', data)[0]
    count, = struct.unpack_from('<I', data, start)
    if count & 0x80000000:
        return
    if len(data) != start + 4 + count * 36:
        raise ValueError("Incomplete collider file")
    with TemporaryDirectory(dir=path.parent) as folder:
        temp = Path(folder) / path.name
        with temp.open('wb') as file:
            file.write(data[:start])
            write_triangles(file, np.frombuffer(data, '<f4', offset=start + 4))
        temp.replace(path)


@lru_cache(None)
def meshoptimizer():
    """Offline only. Blender ships the native library on supported installations."""
    root = Path(sys.executable).resolve().parent
    paths = [root, root / 'lib', root.parent / 'Resources/lib', *(p / "lib" for p in root.parents[:4]), *root.parents[:4]]
    candidates = [p / name for p in paths for name in
                  ('libmeshoptimizer.dylib', 'meshoptimizer.dll', 'libmeshoptimizer.so')]
    if os.environ.get('MESHOPT_LIBRARY'):
        candidates.insert(0, Path(os.environ['MESHOPT_LIBRARY']))
    for path in candidates:
        if path.is_file():
            lib = ctypes.CDLL(str(path))
            ptr, size = ctypes.c_void_p, ctypes.c_size_t
            lib.meshopt_optimizeVertexCache.argtypes = [ptr, ptr, size, size]
            lib.meshopt_optimizeVertexCache.restype = None
            return lib
    print("No meshoptimizer library. Keeping source triangle order.")
    return None


def array(doc, binary, index):
    a = doc['accessors'][index]
    view = doc['bufferViews'][a['bufferView']]
    width = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}[a['type']]
    dtype = {5121: 'u1', 5123: '<u2', 5125: '<u4', 5126: '<f4'}[a['componentType']]
    offset = view.get('byteOffset', 0) + a.get('byteOffset', 0)
    return np.frombuffer(binary, dtype, count=a['count'] * width, offset=offset).reshape(-1, width)


def repack(doc, binary, replacements):
    """Update offsets after shrinking geometry or moving embedded images to shared files."""
    out = bytearray()
    remap, views = {}, []
    for i, view in enumerate(doc['bufferViews']):
        data = replacements.get(i)
        if i in replacements and data is None:
            continue
        if data is None:
            start = view.get('byteOffset', 0)
            data = binary[start:start + view['byteLength']]
        remap[i] = len(views)
        views.append(dict(view, byteOffset=len(out), byteLength=len(data)))
        out.extend(data)
        out.extend(bytes(-len(out) % 4))
    for entry in doc['accessors'] + doc.get('images', []):
        if 'bufferView' in entry:
            entry['bufferView'] = remap[entry['bufferView']]
    doc['bufferViews'] = views
    doc['buffers'][0]['byteLength'] = len(out)
    return out


def heightmap_proxy(doc, binary, path):
    # TerrainLod builds the full grid, normals and stitched LODs from terrain.bin.
    # Keep the material, UV channel and bounds in core.glb for ground paint lookup.
    if not path.is_file():
        return binary
    data = path.read_bytes()
    w, h, x, z, dx, dz = struct.unpack_from('<IIffff', data)
    heights = np.frombuffer(data, '<f4', offset=24)
    for mesh in doc['meshes']:
        for p in mesh['primitives']:
            if 'material' not in p or not doc['materials'][p['material']].get('name', '').startswith(
                    'Plymouth terrain | painted ground'):
                continue
            attrs = p['attributes']
            pos = array(doc, binary, attrs['POSITION'])
            if len(pos) != w*h or len(pos) <= 4:
                continue
            cols = np.rint((pos[:, 0]-x)/dx).astype(int)
            rows = np.rint((pos[:, 2]-z)/dz).astype(int)
            ids = rows*w + cols
            if (cols.min() < 0 or cols.max() >= w or rows.min() < 0 or rows.max() >= h or
                    len(np.unique(ids)) != w*h or not np.array_equal(pos[:, 1], heights[ids]) or
                    not np.array_equal(pos[:, 0], x+cols*dx) or not np.array_equal(pos[:, 2], z+rows*dz)):
                raise ValueError("Painted ground does not match terrain.bin")
            corners = np.argsort(ids)[[0, w-1, w*(h-1), w*h-1]]
            replacements = {}
            for i in [*attrs.values(), p['indices']]:
                a = doc['accessors'][i]
                values = array(doc, binary, i)
                view = a['bufferView']
                if values.nbytes != doc['bufferViews'][view]['byteLength'] or view in replacements:
                    raise ValueError("Expected separate terrain buffers")
                small = (np.array([[0, 2, 1, 1, 2, 3]], dtype=values.dtype).T
                         if i == p['indices'] else values[corners].copy())
                if i == attrs['POSITION']:
                    small[0, 1], small[3, 1] = heights.min(), heights.max()
                a['count'] = len(small)
                for key in ('min', 'max'):
                    if key in a:
                        a[key] = getattr(small, key)(axis=0).tolist()
                replacements[view] = small.tobytes()
            mesh['name'] = 'Plymouth heightmap proxy'
            return repack(doc, binary, replacements)
    return binary


def optimize_geometry(doc, binary):
    """Keep standard glTF accessors. Rounding improves ZIP compression without a decoder."""
    from collections import Counter
    import zlib
    if doc.get('skins') or doc.get('animations') or doc['asset'].get('extras', {}).get('plyPacked'):
        return binary
    binary = bytearray(binary)
    primitives = [p for m in doc['meshes'] if m.get('name') != 'Plymouth heightmap proxy'
                  for p in m['primitives']]
    # pack_world aliases identical views, including index streams used by different meshes.
    # Never permute an aliased stream independently of its other consumers.
    offsets = [doc['bufferViews'][a['bufferView']].get('byteOffset', 0)
               if 'bufferView' in a else None for a in doc['accessors']]
    uses = Counter(offsets[i] for p in primitives for i in [*p['attributes'].values(), p.get('indices')]
                   if i is not None)
    for p in primitives:
        if 'indices' not in p or p.get('mode', 4) != 4 or p.get('targets'):
            continue
        refs = [*p['attributes'].values(), p['indices']]
        if any(offsets[i] is None or 'sparse' in doc['accessors'][i] or
               'byteStride' in doc['bufferViews'][doc['accessors'][i]['bufferView']] for i in refs):
            continue
        attrs = {k: array(doc, binary, i) for k, i in p['attributes'].items()}
        indices = array(doc, binary, p['indices']).ravel()
        if (indices.dtype.kind != 'u' or len(indices) % 3 or not len(indices) or
                indices.max() >= len(attrs['POSITION']) or
                any(len(v) != len(attrs['POSITION']) for v in attrs.values())):
            raise ValueError("Invalid indexed primitive")
        for key, scale in [('POSITION', 2048), ('NORMAL', 1024), ('TEXCOORD_0', 8192)]:
            values = attrs.get(key)
            if values is None or values.dtype != np.float32 or uses[offsets[p['attributes'][key]]] > 1:
                continue
            rounded = np.rint(values * scale) / scale
            if key == 'POSITION':
                # Keep precision on tiny features if snapping would collapse or invert a face.
                def normals(v):
                    a, b, c = v[indices.reshape(-1, 3)].transpose(1, 0, 2)
                    return np.cross(b-a, c-a)
                old, new = normals(values), normals(rounded)
                if np.any((np.sum(old*new, axis=1) <= 0) & np.any(old != 0, axis=1)):
                    continue
            values[:] = rounded
            accessor = doc['accessors'][p['attributes'][key]]
            for bound in ('min', 'max'):
                if bound in accessor:
                    accessor[bound] = getattr(values, bound)(axis=0).tolist()
        material = doc['materials'][p['material']] if 'material' in p else {}
        if (len(indices) < 192 or material.get('alphaMode') == 'BLEND' or
                any(uses[offsets[i]] > 1 for i in refs) or not meshoptimizer()):
            continue
        # Cache order followed by first-use vertex order. Reject regressions on highly regular meshes.
        original = indices.astype('<u4')
        reordered = np.empty_like(original)
        meshoptimizer().meshopt_optimizeVertexCache(reordered.ctypes.data, original.ctypes.data,
                                                   len(indices), len(attrs['POSITION']))
        unique, first, inverse = np.unique(reordered, return_index=True, return_inverse=True)
        if len(unique) != len(attrs['POSITION']):
            continue
        order = np.argsort(first)
        remapped = np.argsort(order)[inverse.ravel()].astype(indices.dtype)
        before = [indices, *attrs.values()]
        after = [remapped, *(v[order] for v in attrs.values())]
        def size(arrays):
            return sum(len(zlib.compress(v, 3)) for v in arrays)
        if size(after) <= size(before):
            for dest, src in zip(before, after):
                dest[:] = src
    doc['asset'].setdefault('extras', {})['plyPacked'] = 1
    return binary


def woodland_instances(path, doc):
    from pack_world import local_transform
    nodes = doc['nodes']
    if nodes[0].get('name') == 'Prototype 0':
        return
    models = len(doc['meshes'])
    if len(doc['scenes']) != 1 or sorted(doc['scenes'][0]['nodes']) != list(range(len(nodes))):
        raise ValueError("Expected a flat woodland scene")
    with TemporaryDirectory(dir=path.parent) as folder:
        table = Path(folder) / 'instances.bin'
        with table.open('wb') as file:
            file.write(struct.pack('<4sII', b'PWP1', models, len(nodes)))
            for node in nodes:
                file.write(struct.pack('<I12f', node['mesh'], *local_transform(node)[:3].ravel()))
        table.replace(path.with_suffix('.bin'))
    doc['nodes'] = [{'mesh': i, 'name': f'Prototype {i}'} for i in range(models)]
    doc['scenes'][0]['nodes'] = list(range(models))


def publish(path, doc, binary):
    from pack_world import write_glb
    with TemporaryDirectory(dir=path.parent) as folder:
        temp = Path(folder) / path.name
        write_glb(temp, doc, binary)
        temp.replace(path)


def optimize_woodland(path):
    from pack_world import read_glb
    doc, binary = read_glb(path)
    woodland_instances(path, doc)
    # Preserve spray topology and triangle order for the runtime canopy LOD.
    publish(path, doc, binary)


def share_images(root):
    from collections import defaultdict
    from pack_world import read_glb
    groups = defaultdict(list)
    # Only MapPreview models support the shared image directory.
    for folder in ('objects', 'people/runtime', 'terrain'):
        for path in sorted((root / folder).rglob('*.glb')):
            doc, binary = read_glb(path)
            for i, image in enumerate(doc.get('images', [])):
                if image.get('mimeType') != 'image/webp' or 'bufferView' not in image:
                    continue
                view = doc['bufferViews'][image['bufferView']]
                start = view.get('byteOffset', 0)
                data = binary[start:start + view['byteLength']]
                groups[hashlib.sha256(data).hexdigest()].append((path, i))
    updates = defaultdict(dict)
    for digest, group in groups.items():
        dest = root / 'shared' / (digest + '.webp')
        if len(group) > 1 or dest.is_file():
            for path, i in group:
                updates[path][i] = dest
    for path, images in updates.items():
        doc, binary = read_glb(path)
        remove = {}
        for i, dest in images.items():
            image = doc['images'][i]
            index = image.pop('bufferView')
            view = doc['bufferViews'][index]
            start = view.get('byteOffset', 0)
            data = binary[start:start + view['byteLength']]
            dest.parent.mkdir(exist_ok=True)
            if not dest.exists():
                dest.write_bytes(data)
            if dest.read_bytes() != data:
                raise ValueError(f"Invalid shared texture {dest}")
            image['uri'] = Path(os.path.relpath(dest, path.parent)).as_posix()
            remove[index] = None
        publish(path, doc, repack(doc, binary, remove))


def optimize_assets(root):
    from pack_world import read_glb
    world = root / 'world'
    compact_colliders(world / 'colliders.bin')
    for path in sorted((world / 'chunks').glob('*.glb')):
        doc, binary = read_glb(path)
        if path.name == 'core.glb':
            binary = heightmap_proxy(doc, binary, world / 'terrain.bin')
        publish(path, doc, optimize_geometry(doc, binary))
    for path in sorted((root / 'objects').rglob('*.glb')):
        doc, binary = read_glb(path)
        publish(path, doc, optimize_geometry(doc, binary))
    optimize_woodland(root / 'terrain/Woodland_Cover.glb')
    share_images(root)


if __name__ == '__main__':
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('assets', type=Path)
    args = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else sys.argv[1:]
    optimize_assets(parser.parse_args(args).assets)
