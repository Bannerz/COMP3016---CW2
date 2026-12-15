"""Convert Blender's intermediate GLB into shared world models and placement files."""

import argparse
from collections import defaultdict
from copy import deepcopy
import hashlib
import json
import math
from pathlib import Path
import struct
from tempfile import TemporaryDirectory

import numpy as np


CELL = 256
PACK_LIMIT = 5_000_000
CORE_NAMES = ("Door | ", " | moored fishing boat ", "Waterwheel_and_axle", "Wind_Sails_and_shaft",
              "Sanctuary steps and aisle flagstones", "Hearth | stacked charred logs", " | Forge_Flame",
              " | Hearth fuel and flame", " farm haystack")
CORE_MATERIALS = ("Plymouth terrain | painted ground", "Muted estuarine water", "Freshwater stream",
                  "Tree leaves |", "Tree bark |", "Woodland | supplied ")
NORMAL_MATERIALS = ("Plymouth terrain | painted ground", "Hoe limestone |", "Tree bark |",
                     "Stream bank | ", "Hayrick | layered straw")
FIELD_SAPLING = "Tree leaves | Field boundary sapling"


def read_glb(path):
    with path.open("rb") as file:
        magic, version, _ = struct.unpack("<4sII", file.read(12))
        length, kind = struct.unpack("<I4s", file.read(8))
        if (magic, version, kind) != (b"glTF", 2, b"JSON"):
            raise ValueError("Expected a Blender-exported glTF 2 GLB")
        document = json.loads(file.read(length))
        length, kind = struct.unpack("<I4s", file.read(8))
        if kind != b"BIN\x00":
            raise ValueError("The world GLB has no binary geometry")
        return document, memoryview(file.read(length))


def runtime_textures(document):
    """Expose Blender's WebP source to the game's Assimp 5.4 texture reader.

    Use the same direct image index as the shipped GLBs. The game decodes the
    bytes itself. Keep other extensions and the original binary payload intact.
    """
    images = document.get("images", [])
    for texture in document.get("textures", []):
        extensions = texture.get("extensions", {})
        if "EXT_texture_webp" not in extensions:
            continue
        source = extensions.pop("EXT_texture_webp").get("source")
        if (type(source) is not int or not 0 <= source < len(images)
                or images[source].get("mimeType") != "image/webp"):
            raise ValueError(f"Invalid WebP image reference: {source}")
        texture["source"] = source
        if not extensions:
            del texture["extensions"]
    for key in ("extensionsUsed", "extensionsRequired"):
        if "EXT_texture_webp" in document.get(key, []):
            document[key].remove("EXT_texture_webp")
            if not document[key]:
                del document[key]


def write_glb(output, document, binary):
    metadata = json.dumps(document, separators=(",", ":")).encode()
    metadata += b" " * (-len(metadata) % 4)
    with output.open("wb") as file:
        file.write(struct.pack("<4sII", b"glTF", 2, 28 + len(metadata) + len(binary)))
        file.write(struct.pack("<I4s", len(metadata), b"JSON"))
        file.write(metadata)
        file.write(struct.pack("<I4s", len(binary), b"BIN\x00"))
        file.write(binary)


def export_runtime_glb(filepath, **options):
    """Publish standalone Blender exports only after fixing their texture bindings."""
    import bpy
    output = Path(filepath)
    with TemporaryDirectory(dir=output.parent) as staging:
        intermediate = Path(staging) / output.name
        if 'FINISHED' not in bpy.ops.export_scene.gltf(filepath=str(intermediate),
                export_format='GLB', export_image_format='WEBP', **options):
            raise RuntimeError(f"Blender could not export {output.name}")
        document, binary = read_glb(intermediate)
        runtime_textures(document)
        write_glb(intermediate, document, binary)
        intermediate.replace(output)


def local_transform(node):
    if "matrix" in node:
        return np.asarray(node["matrix"], dtype=float).reshape((4, 4), order="F")
    x, y, z, w = node.get("rotation", (0, 0, 0, 1))
    matrix = np.eye(4)
    matrix[:3, :3] = np.array([
        [1 - 2*(y*y + z*z), 2*(x*y - z*w), 2*(x*z + y*w)],
        [2*(x*y + z*w), 1 - 2*(x*x + z*z), 2*(y*z - x*w)],
        [2*(x*z - y*w), 2*(y*z + x*w), 1 - 2*(x*x + y*y)]
    ]) * node.get("scale", (1, 1, 1))
    matrix[:3, 3] = node.get("translation", (0, 0, 0))
    return matrix


def placements(document):
    nodes = document["nodes"]
    result = defaultdict(list)
    identity = np.eye(4)
    def visit(index, parent, root=False):
        node = nodes[index]
        transform = parent @ local_transform(node)
        if "mesh" in node:
            name = node.get("name", "")
            # Preserve the original TRS on flat nodes to avoid decompose/recompose drift.
            core_node = {key: node[key] for key in ("name", "translation", "rotation", "scale", "matrix") if key in node}
            if not root:
                core_node = {"name": name, "matrix": transform.T.ravel().tolist()}
            result[node["mesh"]].append((name, transform, core_node))
        for child in node.get("children", ()):
            visit(child, transform)
    for index in document["scenes"][document.get("scene", 0)]["nodes"]:
        visit(index, identity, root=True)
    return result


def compact_glb(output, document, binary, meshes, nodes, image_paths):
    # Resolve before filtering images so each chunk remaps its own indices.
    runtime_textures(document)
    target = {"asset": {"version": "2.0", "generator": "Battle for Plymouth world packer"},
              "scene": 0, "scenes": [{"nodes": list(range(len(nodes)))}], "nodes": nodes}
    if document.get("extensionsUsed"):
        target["extensionsUsed"] = document["extensionsUsed"]
    if document.get("extensionsRequired"):
        target["extensionsRequired"] = document["extensionsRequired"]
    saved = bytearray()
    mappings = defaultdict(dict)
    view_cache = {}

    def add(kind, index, transform):
        previous = mappings[kind].get(index)
        if previous is not None:
            return previous
        item = transform(deepcopy(document[kind][index]), index)
        output_list = target.setdefault(kind, [])
        mappings[kind][index] = len(output_list)
        output_list.append(item)
        return mappings[kind][index]

    def view(item, index):
        start = item.get("byteOffset", 0)
        data = binary[start:start + item["byteLength"]]
        key = hashlib.sha256(data).digest()
        if key not in view_cache:
            saved.extend(bytes(-len(saved) % 4))
            view_cache[key] = len(saved)
            saved.extend(data)
        item["buffer"] = 0
        item["byteOffset"] = view_cache[key]
        return item

    def accessor(item, index):
        if "bufferView" in item:
            item["bufferView"] = add("bufferViews", item["bufferView"], view)
        if "sparse" in item:
            for section in ("indices", "values"):
                sparse = item["sparse"][section]
                sparse["bufferView"] = add("bufferViews", sparse["bufferView"], view)
        return item

    def texture(item, index):
        def image(data, source):
            return {"name": data.get("name", ""), "uri": image_paths[source]}
        if "source" in item:
            item["source"] = add("images", item["source"], image)
        if "sampler" in item:
            item["sampler"] = add("samplers", item["sampler"], lambda source, _: source)
        return item

    def material(item, index):
        def rewrite(value):
            if not isinstance(value, dict):
                return
            for key, child in value.items():
                if key.endswith("Texture") and isinstance(child, dict) and "index" in child:
                    child["index"] = add("textures", child["index"], texture)
                else:
                    rewrite(child)
        rewrite(item)
        return item

    materials = document.get("materials", [])
    def model(item, index):
        for primitive in item["primitives"]:
            if "material" in primitive:
                source = primitive["material"]
                if not materials[source].get("name", "").startswith(NORMAL_MATERIALS):
                    primitive["attributes"].pop("NORMAL", None)
                primitive["material"] = add("materials", source, material)
            primitive["attributes"] = {key: add("accessors", number, accessor)
                                       for key, number in primitive["attributes"].items()}
            if "indices" in primitive:
                primitive["indices"] = add("accessors", primitive["indices"], accessor)
        return item

    for mesh in meshes:
        add("meshes", mesh, model)
    saved.extend(bytes(-len(saved) % 4))
    target["buffers"] = [{"byteLength": len(saved)}]
    from optimize_assets import heightmap_proxy, optimize_geometry
    if output.name == "core.glb":
        saved = heightmap_proxy(target, saved, output.parent.parent / "terrain.bin")
    write_glb(output, target, optimize_geometry(target, saved))


def pack_world(source, output):
    document, binary = read_glb(Path(source))
    output = Path(output)
    output.mkdir(parents=True, exist_ok=True)
    (output / "textures").mkdir(exist_ok=True)
    image_paths, hashes, aliases = [], {}, {}
    for image in document.get("images", []):
        view = document["bufferViews"][image["bufferView"]]
        start = view.get("byteOffset", 0)
        data = binary[start:start + view["byteLength"]]
        digest = hashlib.sha256(data).digest()
        if digest not in hashes:
            extensions = {"image/jpeg": "jpg", "image/png": "png", "image/webp": "webp"}
            mime_type = image.get("mimeType")
            if mime_type not in extensions:
                raise ValueError(f"Unsupported packed image type: {mime_type}")
            path = f"textures/{len(hashes):03}.{extensions[mime_type]}"
            (output / path).write_bytes(data)
            hashes[digest] = path
        path = hashes[digest]
        image_paths.append(path)
        if image.get("name"):
            aliases.setdefault(image["name"], path)
    with (output / "textures.txt").open("w", encoding="utf-8", newline="\n") as file:
        for name, path in aliases.items():
            if "\t" not in name and "\n" not in name:
                file.write(f"{path}\t{name}\n")

    groups = placements(document)
    by_sector = defaultdict(list)
    core, cells_by_mesh = [], {}
    meshes = document["meshes"]
    accessors = document["accessors"]
    views = document["bufferViews"]
    materials = document["materials"]
    mesh_sizes = {}
    for index, instances in sorted(groups.items()):
        primitives = meshes[index]["primitives"]
        material_names = [materials[p["material"]].get("name", "") for p in primitives if "material" in p]
        low = np.min([accessors[p["attributes"]["POSITION"]]["min"] for p in primitives], axis=0)
        high = np.max([accessors[p["attributes"]["POSITION"]]["max"] for p in primitives], axis=0)
        centre, half = (low + high) * .5, (high - low) * .5
        if (any(name.startswith(CORE_MATERIALS) and not name.startswith(FIELD_SAPLING) for name in material_names) or
                any(any(key in name for key in CORE_NAMES) for name, _, _ in instances) or
                max(half[0], half[2]) > CELL):
            core.append(index)
            continue
        mesh_views = set()
        for primitive in primitives:
            refs = list(primitive["attributes"].values())
            if "indices" in primitive:
                refs.append(primitive["indices"])
            mesh_views.update(accessors[a]["bufferView"] for a in refs if "bufferView" in accessors[a])
        mesh_sizes[index] = sum(views[v]["byteLength"] for v in mesh_views)
        occupied = set()
        for _, transform, _ in instances:
            midpoint = transform[:3, :3] @ centre + transform[:3, 3]
            radius = np.abs(transform[:3, :3]) @ half
            bounds = [(math.floor((midpoint[a]-radius[a])/CELL),
                       math.floor((midpoint[a]+radius[a])/CELL)) for a in (0, 2)]
            for x in range(bounds[0][0], bounds[0][1]+1):
                for z in range(bounds[1][0], bounds[1][1]+1):
                    occupied.add((x, z))
        cells_by_mesh[index] = occupied
        # Repeated assets are stored once, even if their placements span districts.
        anchor = min(occupied) if len(occupied) <= 4 else None
        by_sector[anchor].append(index)

    canonical = {mesh: local for local, mesh in enumerate(core)}
    core_nodes = [dict(node, mesh=canonical[mesh]) for mesh in core for _, _, node in groups[mesh]]
    compact_glb(output / "core.glb", document, binary, core, core_nodes, image_paths)

    packs = []
    for sector in sorted(by_sector, key=lambda cell: cell if cell is not None else (-1000, -1000)):
        current, size = [], 0
        for mesh in by_sector[sector]:
            if current and size + mesh_sizes[mesh] > PACK_LIMIT:
                packs.append(current)
                current, size = [], 0
            current.append(mesh)
            size += mesh_sizes[mesh]
        if current:
            packs.append(current)

    with (output / "index.bin").open("wb") as catalog:
        catalog.write(struct.pack("<4sII", b"PWC1", CELL, len(packs)))
        tracked = 0
        for pack, models in enumerate(packs):
            nodes = [{"name": f"Prototype {i}", "mesh": i} for i in range(len(models))]
            compact_glb(output / f"part_{pack}.glb", document, binary, models, nodes, image_paths)
            placement_count = sum(len(groups[mesh]) for mesh in models)
            tracked += placement_count
            with (output / f"part_{pack}.bin").open("wb") as file:
                file.write(struct.pack("<4sII", b"PWP1", len(models), placement_count))
                for prototype, mesh in enumerate(models):
                    for _, matrix, _ in groups[mesh]:
                        file.write(struct.pack("<I12f", prototype, *matrix[:3].ravel()))
            cells = sorted(set().union(*(cells_by_mesh[mesh] for mesh in models)))
            catalog.write(struct.pack("<II", len(cells), placement_count))
            for x, z in cells:
                catalog.write(struct.pack("<hh", x, z))
    print(f"PACKED_WORLD {len(core_nodes)} core placements, {tracked} streamed placements, "
          f"{len(packs)} packs and {len(hashes)} shared images", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    pack_world(args.source, args.output)
