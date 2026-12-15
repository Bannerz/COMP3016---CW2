"""Refine the original NPC GLBs while keeping their rigs and clips intact.

Run with Blender's Python and pass an unrefined runtime directory and a separate
output directory. Use --models to limit the pass to selected GLB names.
"""

import argparse
from collections import defaultdict
import json
from pathlib import Path
import struct
import zlib

import numpy as np


CAST = tuple(f"peasant_{number}" for number in range(1, 7)) + (
    "blacksmith", "bandit_swordsman", "bandit_clubman")

# The supplied 64-by-64 atlas is a set of material swatches.
SWATCHES = (
    (0, 0, 0), (113, 91, 75), (204, 183, 145), (107, 110, 124),
    (198, 161, 121), (255, 255, 255), (255, 211, 186), (255, 235, 211),
    (130, 109, 94), (132, 148, 199), (77, 107, 78), (151, 75, 66),
    (232, 220, 139), (247, 231, 4),
)
MATERIALS = (
    (43, 39, 35), (104, 79, 59), (172, 152, 116), (84, 88, 91),
    (149, 113, 79), (205, 198, 171), (200, 146, 117), (211, 185, 150),
    (102, 79, 62), (89, 108, 135), (91, 111, 75), (130, 67, 52),
    (176, 151, 96), (140, 117, 68), (143, 106, 62), (80, 52, 39),
)
DYES = {
    "peasant_1": {2: (145, 128, 102), 4: (132, 107, 76)},
    "peasant_2": {4: (143, 119, 76), 8: (81, 86, 58), 11: (116, 55, 42)},
    "peasant_3": {4: (105, 111, 69), 3: (75, 68, 54)},
    "peasant_4": {9: (83, 102, 128), 2: (181, 154, 108)},
    "peasant_5": {1: (85, 87, 65), 4: (124, 108, 82), 8: (106, 77, 53)},
    "peasant_6": {4: (141, 125, 93), 11: (126, 68, 49), 12: (180, 149, 84)},
    "blacksmith": {1: (74, 63, 55), 2: (91, 61, 44), 4: (104, 81, 62),
                   5: (171, 157, 132), 6: (188, 135, 106), 7: (181, 162, 136)},
    "bandit_swordsman": {0: (47, 43, 40), 4: (89, 82, 74), 5: (155, 145, 127),
                         8: (74, 65, 63), 11: (110, 56, 46)},
    "bandit_clubman": {1: (68, 71, 55), 2: (109, 103, 78), 4: (102, 91, 71),
                       7: (156, 146, 117), 8: (84, 67, 52)},
}
TILE = 128
ATLAS_SIZE = TILE * 4
EYE_TILE = 13
EYE_SHAPES = (
    (.031, 1.6325, .0118, .0046), (.027, 1.5576, .0118, .0039),
    (.0335, 1.6333, .0135, .0051), (.0285, 1.556, .0116, .0041),
    (.032, 1.647, .0118, .0046), (.0245, 1.572, .0106, .0042),
)
VARIANT_BASES = {"blacksmith": 0, "bandit_swordsman": 1, "bandit_clubman": 4}
IRISES = ((116, 84, 55), (105, 112, 65), (86, 117, 132), (94, 117, 86),
          (104, 73, 48), (122, 96, 62), (108, 81, 51), (83, 108, 98), (104, 75, 51))


def unit(vector):
    length = np.linalg.norm(vector)
    return vector / length if length > 1e-10 else np.array((0.0, 1.0, 0.0))


def png_chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))


def read_swatch_png(data):
    width, height, depth, colour, _, _, interlace = struct.unpack_from(">IIBBBBB", data, 16)
    if depth != 8 or colour not in (2, 6) or interlace:
        raise ValueError("Expected an un-interlaced RGB or RGBA source atlas")
    components = 3 if colour == 2 else 4
    stride = width * components
    chunks = []
    offset = 8
    while offset < len(data):
        count, kind = struct.unpack_from(">I4s", data, offset)
        if kind == b"IDAT":
            chunks.append(data[offset + 8:offset + 8 + count])
        offset += count + 12
    raw = zlib.decompress(b"".join(chunks))
    rows = []
    for y in range(height):
        start = y * (stride + 1)
        mode = raw[start]
        row = list(raw[start + 1:start + 1 + stride])
        previous = rows[-1] if rows else [0] * stride
        for x in range(stride):
            left = row[x - components] if x >= components else 0
            up = previous[x]
            corner = previous[x - components] if x >= components else 0
            errors = (abs(up - corner), abs(left - corner), abs(left + up - 2 * corner))
            paeth = (left, up, corner)[errors.index(min(errors))]
            row[x] = (row[x] + (0, left, up, (left + up) // 2, paeth)[mode]) & 255
        rows.append(row)
    return np.array(rows, dtype=np.float32).reshape(height, width, components)[:, :, :3]


def paint_atlas(profile):
    rng = np.random.default_rng(1450 + CAST.index(profile))
    y, x = np.mgrid[0:TILE, 0:TILE].astype(float)
    atlas = np.empty((ATLAS_SIZE, ATLAS_SIZE, 3), dtype=np.uint8)
    for index, original in enumerate(MATERIALS):
        base = np.array(DYES[profile].get(index, original), dtype=float)
        fold = np.sin(x * .14 + np.sin(y * .08) * 1.65)
        wear = np.sin(x * .062 + y * .077) + .45 * np.cos(y * .16 - x * .075)
        grain = rng.normal(0, 1, (TILE, TILE))
        if index in (6, 7):
            variation = wear * 1.8 + grain * 1.65
        elif index in (0, 1, 8, 14, 15):
            pores = np.sin(x * 1.47 + np.cos(y * .63) * .9) * np.cos(y * 1.77)
            variation = wear * 3.8 + fold * 2.1 + pores * 2.4 + grain * 3.0
        else:
            warp = np.cos(x * 2.25 + np.sin(y * .08) * .55)
            weft = np.cos(y * 2.05 + .7 * np.cos(x * 1.04))
            variation = wear * 5.8 + fold * 3.2 + warp * 2.7 + weft * 2.9 + grain * 2.6
        if profile in ("blacksmith", "bandit_swordsman", "bandit_clubman"):
            variation -= np.maximum(0, np.cos(x * .11 - y * .075)) ** 5 * 6.0
        tile = np.clip(base + variation[:, :, None], 16, 243).astype(np.uint8)
        row, column = divmod(index, 4)
        atlas[row*TILE:(row+1)*TILE, column*TILE:(column+1)*TILE] = tile
    # Store the eye pigments in an otherwise unused cloth swatch.
    iris = np.array(IRISES[CAST.index(profile)])
    eye_colours = [(36, 28, 25), (222, 211, 191), tuple(iris * .65),
                  tuple(iris), (20, 17, 15), (233, 224, 201)]
    tile_y, tile_x = divmod(EYE_TILE, 4)
    for index, colour in enumerate(eye_colours):
        row, column = divmod(index, 3)
        y0, y1 = (TILE * row) // 2, (TILE * (row + 1)) // 2
        x0, x1 = (TILE * column) // 3, (TILE * (column + 1)) // 3
        atlas[tile_y*TILE+y0:tile_y*TILE+y1, tile_x*TILE+x0:tile_x*TILE+x1] = colour
    # A left-pixel filter saves space on broad colour washes.
    filtered = atlas.copy()
    filtered[:, 1:] = atlas[:, 1:] - atlas[:, :-1]
    rows = b"".join(b"\x01" + row.tobytes() for row in filtered)
    header = struct.pack(">IIBBBBB", ATLAS_SIZE, ATLAS_SIZE, 8, 2, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + png_chunk(b"IHDR", header) +
            png_chunk(b"IDAT", zlib.compress(rows, 9)) + png_chunk(b"IEND", b""))


class Glb:
    def __init__(self, path):
        source = path.read_bytes()
        size, = struct.unpack_from("<I", source, 12)
        self.doc = json.loads(source[20:20 + size])
        self.data = bytearray(source[28 + size:])

    def read(self, index):
        accessor = self.doc["accessors"][index]
        view = self.doc["bufferViews"][accessor["bufferView"]]
        dtype = {5121: "u1", 5123: "<u2", 5125: "<u4", 5126: "<f4"}[accessor["componentType"]]
        size = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[accessor["type"]]
        offset = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
        width = np.dtype(dtype).itemsize
        return np.ndarray((accessor["count"], size), dtype=dtype, buffer=self.data, offset=offset,
                          strides=(view.get("byteStride", size * width), width)).copy()

    def replace_view(self, index, data):
        self.data.extend(bytes((-len(self.data)) % 4))
        self.doc["bufferViews"][index].update(byteOffset=len(self.data), byteLength=len(data))
        self.data.extend(data)

    def stream(self, values, component=5126, normalised=False, bounds=False, index=False):
        values = np.ascontiguousarray(values, dtype={5121: "u1", 5123: "<u2", 5126: "<f4"}[component])
        view = len(self.doc["bufferViews"])
        self.doc["bufferViews"].append(dict(buffer=0, target=34963 if index else 34962))
        self.replace_view(view, values.tobytes())
        kind = ("SCALAR", "VEC2", "VEC3", "VEC4")[values.shape[1] - 1]
        accessor = dict(bufferView=view, componentType=component, count=len(values), type=kind)
        if normalised:
            accessor["normalized"] = True
        if bounds:
            accessor.update(min=values.min(axis=0).tolist(), max=values.max(axis=0).tolist())
        self.doc["accessors"].append(accessor)
        return len(self.doc["accessors"]) - 1

    def save(self, path):
        references = []
        for mesh in self.doc["meshes"]:
            for item in mesh["primitives"]:
                references.extend((item["attributes"], key) for key in item["attributes"])
                if "indices" in item:
                    references.append((item, "indices"))
        for animation in self.doc["animations"]:
            for sampler in animation["samplers"]:
                references.extend(((sampler, "input"), (sampler, "output")))
        references.extend((skin, "inverseBindMatrices") for skin in self.doc["skins"])
        used = sorted({owner[key] for owner, key in references})
        lookup = {old: new for new, old in enumerate(used)}
        self.doc["accessors"] = [self.doc["accessors"][old] for old in used]
        for owner, key in references:
            owner[key] = lookup[owner[key]]

        view_owners = self.doc["accessors"] + self.doc["images"]
        views = sorted({owner["bufferView"] for owner in view_owners})
        lookup = {old: new for new, old in enumerate(views)}
        binary = bytearray()
        compact = []
        for old in views:
            view = self.doc["bufferViews"][old].copy()
            start = view.get("byteOffset", 0)
            binary.extend(bytes((-len(binary)) % 4))
            view["byteOffset"] = len(binary)
            binary.extend(self.data[start:start + view["byteLength"]])
            compact.append(view)
        for owner in view_owners:
            owner["bufferView"] = lookup[owner["bufferView"]]
        self.doc["bufferViews"] = compact
        self.doc["buffers"][0]["byteLength"] = len(binary)
        binary.extend(bytes((-len(binary)) % 4))
        metadata = json.dumps(self.doc, separators=(",", ":")).encode()
        metadata += b" " * ((-len(metadata)) % 4)
        path.write_bytes(struct.pack("<4sII", b"glTF", 2, 28 + len(metadata) + len(binary)) +
                         struct.pack("<I4s", len(metadata), b"JSON") + metadata +
                         struct.pack("<I4s", len(binary), b"BIN\x00") + binary)


def source_geometry(glb, primitive, profile):
    attributes = primitive["attributes"]
    positions = glb.read(attributes["POSITION"])
    fields = glb.read(attributes["TEXCOORD_0"])
    joints = glb.read(attributes["JOINTS_0"])
    weights = glb.read(attributes["WEIGHTS_0"])
    triangles = glb.read(primitive["indices"]).reshape(-1, 3)
    image = glb.doc["bufferViews"][glb.doc["images"][0]["bufferView"]]
    start = image.get("byteOffset", 0)
    samples = read_swatch_png(glb.data[start:start + image["byteLength"]])
    height, width = samples.shape[:2]

    weld = {}
    points, influences = [], []
    inverse = []
    for i, position in enumerate(positions):
        key = tuple(np.rint(position * 100000).astype(int))
        if key not in weld:
            weld[key] = len(points)
            points.append(position.astype(float))
            packed = np.zeros(len(glb.doc["skins"][0]["joints"]))
            np.add.at(packed, joints[i], weights[i])
            influences.append(packed)
        inverse.append(weld[key])

    faces, pigments = [], []
    swatches = np.asarray(SWATCHES)
    for triangle in triangles:
        vertices = tuple(inverse[int(i)] for i in triangle)
        if len(set(vertices)) < 3:
            continue
        uv = fields[triangle].mean(axis=0)
        u, v = np.clip((uv * (width, height)).astype(int), (0, 0), (width - 1, height - 1))
        pigment = int(np.argmin(np.sum((swatches - samples[v, u]) ** 2, axis=1)))
        if pigment == EYE_TILE:
            pigment = 12
        centre = positions[triangle].mean(axis=0)
        # Raised linen necklines on the men's work tunics.
        if profile in ("peasant_1", "peasant_3", "peasant_5", "blacksmith", "bandit_clubman"):
            if pigment == 6 and abs(centre[0]) < .215 and 1.04 < centre[2] < 1.33:
                pigment = 7
        faces.append(vertices)
        pigments.append(pigment)
    return np.array(points), np.array(influences), np.array(faces), pigments


def subdivide(points, weights, faces, pigments):
    """Round skin and cloth using shared vertices and crease-aware edge stencils."""
    normals = [unit(np.cross(points[b] - points[a], points[c] - points[a])) for a, b, c in faces]
    edges = defaultdict(list)
    adjacent = defaultdict(set)
    for face_index, (a, b, c) in enumerate(faces):
        for first, second, other in ((a,b,c), (b,c,a), (c,a,b)):
            edges[tuple(sorted((first, second)))].append((face_index, other))
            adjacent[first].add(second)
            adjacent[second].add(first)
    creases = defaultdict(set)
    sharp = set()
    for edge, sides in edges.items():
        if len(sides) != 2 or normals[sides[0][0]] @ normals[sides[1][0]] < .36:
            sharp.add(edge)
            a, b = edge
            creases[a].add(b)
            creases[b].add(a)
    new_points, new_weights = list(points.copy()), list(weights.copy())
    for i, row in adjacent.items():
        if len(creases[i]) > 2:
            continue
        if len(creases[i]) == 2:
            neighbours = sorted(creases[i])
            beta = .085
        else:
            neighbours = sorted(row)
            beta = .24 / len(neighbours)
        # Keep boot contact height and sharpen the head without retaining flat triangles.
        if points[i, 2] < .055:
            beta *= .25
        elif points[i, 2] > 1.39:
            beta *= .80
        for result, values in ((new_points, points), (new_weights, weights)):
            result[i] = values[i] * (1 - len(neighbours) * beta) + values[neighbours].sum(axis=0) * beta
    midpoint = {}
    for (a, b), sides in edges.items():
        midpoint[a, b] = len(new_points)
        for result, values in ((new_points, points), (new_weights, weights)):
            if (a,b) in sharp:
                result.append((values[a] + values[b]) * .5)
            else:
                result.append(.405 * (values[a] + values[b]) +
                              .095 * (values[sides[0][1]] + values[sides[1][1]]))
    refined, material_ids, charts = [], [], []
    for (a,b,c), pigment, normal in zip(faces, pigments, normals):
        ab, bc, ca = (midpoint[tuple(sorted(pair))] for pair in ((a,b),(b,c),(c,a)))
        refined.extend(((a,ab,ca), (ab,b,bc), (ca,bc,c), (ab,bc,ca)))
        material_ids.extend((pigment,) * 4)
        charts.extend((int(np.argmax(np.abs(normal))),) * 4)
    return new_points, new_weights, refined, material_ids, charts


def front_surface(points, weights, faces):
    body = np.asarray(points)
    body_weights = np.asarray(weights)
    body_faces = np.asarray(faces)
    positions = body[body_faces]
    a, b, c = (positions[:, i, (0, 2)] for i in range(3))
    d = (b[:, 1]-c[:, 1])*(a[:, 0]-c[:, 0]) + (c[:, 0]-b[:, 0])*(a[:, 1]-c[:, 1])
    good = abs(d) > 1e-9
    inv = np.divide(1.0, d, out=np.zeros_like(d), where=good)

    def front(x, z, offset):
        u = ((b[:, 1]-c[:, 1])*(x-c[:, 0]) + (c[:, 0]-b[:, 0])*(z-c[:, 1])) * inv
        v = ((c[:, 1]-a[:, 1])*(x-c[:, 0]) + (a[:, 0]-c[:, 0])*(z-c[:, 1])) * inv
        w = 1-u-v
        ys = u*positions[:, 0, 1] + v*positions[:, 1, 1] + w*positions[:, 2, 1]
        hits = good & (u >= -.0001) & (v >= -.0001) & (w >= -.0001)
        if not hits.any():
            return None
        hit = np.argmin(np.where(hits, ys, np.inf))
        return np.array((x, ys[hit] - offset, z)), np.array((u[hit],v[hit],w[hit])) @ body_weights[body_faces[hit]]

    return front


def add_workwear(points, weights, faces, materials, charts, profile):
    if profile not in VARIANT_BASES:
        return
    front = front_surface(points, weights, faces)

    def panel(rows, pigment, offset, columns):
        row_ids = []
        for z, left, right in rows:
            ids = []
            for x in np.linspace(left, right, columns):
                sample = front(x, z, offset)
                ids.append(None if sample is None else len(points))
                if sample is not None:
                    point, influence = sample
                    points.append(point)
                    weights.append(influence)
            row_ids.append(ids)
        for lower, upper in zip(row_ids, row_ids[1:]):
            for i in range(columns - 1):
                for face in ((lower[i], lower[i+1], upper[i]), (lower[i+1], upper[i+1], upper[i])):
                    if None not in face:
                        faces.append(face)
                        materials.append(pigment)
                        charts.append(1)

    def strap(low, high, half_width, pigment=15, offset=.010):
        z0,x0 = low
        z1,x1 = high
        rows = [(z, x-half_width, x+half_width) for z,x in
                zip(np.linspace(z0,z1,12), np.linspace(x0,x1,12))]
        panel(rows, pigment, offset, 3)

    if profile == "blacksmith":
        apron = [(.87,-.174,.174), (.94,-.171,.171), (1.02,-.152,.152),
                 (1.10,-.125,.125), (1.18,-.115,.115), (1.25,-.112,.112)]
        panel(apron, 15, .012, 9)
        for side in (-1, 1):
            strap((1.21,side*.085), (1.375,side*.14), .017)
            strap((.93,side*.152), (1.22,side*.095), .0032, 1, .018)
        panel([(1.233,-.108,.108),(1.239,-.108,.108)], 1, .018, 9)
        panel([(.931,-.034,.034),(.943,-.034,.034),(.972,-.034,.034)], 14, .024, 5)
        panel([(.943,-.020,.020),(.963,-.020,.020)], 15, .028, 3)
    else:
        z0, z1 = (.96, 1.34) if profile == "bandit_swordsman" else (.975, 1.40)
        strap((z0,.113), (z1,-.153), .021, 15, .012)
        strap((z0,.127), (z1,-.139), .0027, 1, .017)
        strap((1.127,-.018), (1.154,-.036), .023, 14, .020)
        strap((1.133,-.022), (1.148,-.032), .012, 15, .023)


def add_eyes(points, weights, faces, materials, charts, profile, head_joint):
    front = front_surface(points, weights, faces)
    index = VARIANT_BASES[profile] if profile in VARIANT_BASES else int(profile.rsplit("_", 1)[1]) - 1
    distance, level, half_width, half_height = EYE_SHAPES[index]
    head = np.zeros(len(weights[0]))
    head[head_joint] = 1.0
    count = 16
    angles = np.linspace(0, 2 * np.pi, count, endpoint=False)

    def vertex(x, z, depth):
        result = front(x, z, depth)
        if result is None:
            raise ValueError(f"{profile}: no skin surface beneath the eye at {(x, z)}")
        point, _ = result
        points.append(point)
        weights.append(head)
        return len(points) - 1

    def triangle(vertices, material):
        faces.append(vertices)
        materials.append(material)
        charts.append(1)

    for side in (-1, 1):
        centre = side * distance
        pupil = vertex(centre, level, .0036)
        rings = []
        for width, height, depth, almond in (
            (.0027, .0025, .0035, False), (.0053, half_height * .86, .0032, False),
            (.0062, half_height * .94, .0028, False), (half_width, half_height, .0016, True),
            (half_width + .0011, half_height + .0011, .0009, True),
        ):
            ring = []
            for angle in angles:
                x = width * np.cos(angle)
                z = height * np.sin(angle)
                if almond:
                    z *= .62 + .38 * abs(np.sin(angle))
                    z += side * x * .075
                ring.append(vertex(centre + x, level + z, depth))
            rings.append(ring)
        for i in range(count):
            j = (i + 1) % count
            triangle((pupil, rings[0][i], rings[0][j]), 20)
            for inner, outer, material in zip(rings[:-1], rings[1:], (19, 18, 17, 16)):
                triangle((inner[i], outer[i], outer[j]), material)
                triangle((inner[i], outer[j], inner[j]), material)
        # A restrained glint remains readable at the game's normal camera distance.
        gx, gz = centre - .00145, level + .00165
        glint = vertex(gx, gz, .0042)
        rim = [vertex(gx + .00083 * np.cos(angle), gz + .0008 * np.sin(angle), .0042)
               for angle in angles[::2]]
        for i in range(len(rim)):
            triangle((glint, rim[i], rim[(i + 1) % len(rim)]), 21)


def surface_arrays(points, weights, faces, materials, charts):
    points, weights = np.asarray(points), np.asarray(weights)
    faces = np.asarray(faces)
    normals = np.cross(points[faces[:, 1]] - points[faces[:, 0]], points[faces[:, 2]] - points[faces[:, 0]])
    normal_strength = np.linalg.norm(normals, axis=1)
    normal_directions = np.divide(normals, normal_strength[:, None],
                                  out=np.zeros_like(normals), where=normal_strength[:, None] > 1e-10)
    smoothing = defaultdict(list)
    for index, face in enumerate(faces):
        for vertex in face:
            smoothing[vertex].append(index)
    lookup = {}
    packed = [[], [], [], [], [], []]
    indices = []
    for index, (triangle, pigment, axis) in enumerate(zip(faces, materials, charts)):
        if normal_strength[index] < 1e-10:
            continue
        for vertex in triangle:
            p = points[vertex]
            surrounding = smoothing[vertex]
            shared = [k for k in surrounding if normal_directions[k] @ normal_directions[index] > .36]
            n = unit(normals[shared].sum(axis=0))
            key = (vertex, pigment, axis, *np.round(n, 3))
            if key not in lookup:
                lookup[key] = len(packed[0])
                first, second = ((1, 2), (0, 2), (0, 1))[axis]
                u = np.clip(.5 + p[first] * .48, .065, .935)
                v = np.clip(.88 - p[second] * .45, .065, .935) if second == 2 else .5 + p[second] * .48
                if pigment >= 16:
                    row, column = divmod(EYE_TILE, 4)
                    eye_row, eye_column = divmod(pigment - 16, 3)
                    u, v = (eye_column + .5) / 3, (eye_row + .5) / 2
                else:
                    row, column = divmod(pigment, 4)
                selected = np.argsort(weights[vertex])[-4:][::-1]
                influence = np.maximum(0.0, weights[vertex, selected])
                if influence.sum() <= 1e-8:
                    influence[0] = 1.0
                influence /= influence.sum()
                dirt = np.clip((.50 - p[2]) * 1.7, 0, .57)
                grime = dirt * (23 + 15 * np.sin(p[0] * 34 + p[1] * 25 + p[2] * 15))
                fold = np.sin(p[0] * 38 + np.sin(p[2] * 9) * 1.5) * np.sin(p[2] * 14)
                crease = (1 - np.linalg.norm(normal_directions[shared].mean(axis=0))) * 49
                if pigment in (6,7):
                    grime *= .12
                    fold *= .24
                darken = 0 if pigment >= 16 else int(np.clip(grime + crease + fold * 9 + 4, 0, 34))
                vertex_colour = (255-darken, 255-darken, 255-darken, 255)
                for stream, value in zip(packed, (p, n, ((column+u)*.25,(row+v)*.25),
                                                  vertex_colour, selected, influence)):
                    stream.append(value)
            indices.append((lookup[key],))
    return packed, indices


def refine_model(source, destination, profile, encode_webp=None):
    glb = Glb(source)
    asset = glb.doc["asset"].setdefault("extras", {})
    if asset.get("plymouthCharacterArt"):
        raise ValueError(f"{source.name} has already been refined")
    primitive = glb.doc["meshes"][0]["primitives"][0]
    geometry = subdivide(*source_geometry(glb, primitive, profile))
    head_joint = next(index for index, node in enumerate(glb.doc["skins"][0]["joints"])
                      if glb.doc["nodes"][node]["name"] == "Head")
    add_eyes(*geometry, profile, head_joint)
    add_workwear(*geometry, profile)
    attributes, indices = surface_arrays(*geometry)
    positions, normals, uv, colours, joints, weights = attributes
    primitive["attributes"] = {
        "POSITION": glb.stream(positions, bounds=True),
        "NORMAL": glb.stream(normals),
        "TEXCOORD_0": glb.stream(uv),
        "COLOR_0": glb.stream(colours, 5121, normalised=True),
        "JOINTS_0": glb.stream(joints, 5121),
        "WEIGHTS_0": glb.stream(weights),
    }
    primitive["indices"] = glb.stream(indices, 5123, index=True)
    atlas = paint_atlas(profile)
    if encode_webp:
        atlas = encode_webp(atlas)
    glb.doc["images"][0]["mimeType"] = "image/webp" if encode_webp else "image/png"
    glb.replace_view(glb.doc["images"][0]["bufferView"], atlas)
    glb.doc["images"][0]["name"] = profile + "_cloth_and_leather"
    material = glb.doc["materials"][primitive["material"]]
    material.pop("extensions", None)
    material["name"] = "Plymouth cloth and leather"
    material["pbrMetallicRoughness"].update(metallicFactor=0.0, roughnessFactor=.88)
    if not any(m.get("extensions") for m in glb.doc["materials"]):
        glb.doc["extensionsUsed"] = [name for name in glb.doc.get("extensionsUsed", [])
                                     if name != "KHR_materials_specular"]
    asset["plymouthCharacterArt"] = profile
    glb.save(destination)
    print(f"{profile}: {len(indices)//3:,} body triangles, {destination.stat().st_size:,} bytes")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--models", nargs="+", choices=CAST, default=CAST)
    args = parser.parse_args()
    if args.source.resolve() == args.output.resolve():
        parser.error("Use a separate output directory to preserve the source rigs")
    args.output.mkdir(parents=True, exist_ok=True)
    for profile in args.models:
        original = "peasant_1" if profile == "blacksmith" else profile
        refine_model(args.source / f"{original}.glb", args.output / f"{profile}.glb", profile)
