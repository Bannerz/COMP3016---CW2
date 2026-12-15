"""Build shared foliage meshes and a ground-cover mask from the exported Plymouth layout."""

import argparse
from array import array
from collections import defaultdict
from math import ceil, cos, floor, hypot, sin, sqrt, tau
from pathlib import Path
from random import Random
import json
import struct
import sys

import bpy
import numpy as np
from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
from pack_world import export_runtime_glb
from optimize_assets import optimize_woodland
from build_grass_mask import write_mask
from editor_common import tree_growth


ROOT = Path(__file__).resolve().parents[2]
TERRAIN = ROOT / "assets" / "terrain"


class Sites:
    def __init__(self, cell):
        self.cell = cell
        self.buckets = defaultdict(list)

    def add(self, x, y):
        self.buckets[floor(x / self.cell), floor(y / self.cell)].append((x, y))

    def near(self, x, y, radius):
        return sum((px - x) ** 2 + (py - y) ** 2 < radius ** 2
                   for row in range(floor((y - radius) / self.cell), floor((y + radius) / self.cell) + 1)
                   for col in range(floor((x - radius) / self.cell), floor((x + radius) / self.cell) + 1)
                   for px, py in self.buckets.get((col, row), ()))


def make_branches(name, material, rng, layers):
    """Arrange curved sprays around an irregular crown with projecting and drooping twigs."""
    points, faces, colors, uvs = [], [], [], []
    shrub = name.startswith("Understorey leaves")
    lean = Vector((rng.uniform(-0.20, 0.20), rng.uniform(-0.20, 0.20), 0))
    lobes = rng.uniform(0, tau)
    for count, radius, base_z, reach, rise, width in layers:
        turn = rng.uniform(0, tau)
        for i in range(count):
            angle = turn + (i + rng.uniform(-0.32, 0.32)) * tau / count
            radial = Vector((cos(angle), sin(angle), 0))
            tangent = Vector((-sin(angle), cos(angle), 0))
            # Neighbouring twigs share a bough, but turn their leaves in different directions.
            bough = sin(3 * angle + lobes) + 0.5 * sin(5 * angle - lobes)
            tilt = rng.uniform(-0.55, 0.55)
            across = (tangent + tilt * radial + Vector((0, 0, rng.uniform(-0.44, 0.44)))).normalized()
            root = radial * radius * (rng.uniform(0.65, 1.15) + 0.18 * bough)
            root += lean * max(0, base_z)
            root.z = base_z + rise * (rng.uniform(-0.24, 0.17) + 0.20 * bough)
            size = rng.uniform(0.70, 1.22)
            drift = tangent * rng.uniform(-0.47, 0.47) * width
            lift = rng.uniform(0.58, 1.05)
            droop = rng.uniform(0.12, 0.34)
            first = len(points)
            tone = rng.uniform(0.68, 1.13)
            mirror = rng.random() < 0.5
            for t in (0.0, 1/3, 2/3, 1.0):
                centre = root + size * (radial * reach * t + drift * t * t)
                centre.z += size * rise * (lift * t + 3 * droop * t * (1 - t))
                for side in (-1, 1):
                    points.append(centre + across * (size * width * 0.5 * side))
                    uvs.append((float((side == 1) != mirror), t))
                    # Shade inner twigs more than exposed tips, across the whole spray.
                    light = tone * (0.63 + 0.37 * t)
                    if shrub:
                        light = 0.24 + 0.84 * light
                    colors.extend((0.85 * light, light, 0.90 * light, 1.0))
            for row in range(first, first + 6, 2):
                faces.append((row, row + 1, row + 3, row + 2))

    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(points, [], faces)
    mesh.update()
    uv = mesh.uv_layers.new(name="Branch UV")
    for loop in mesh.loops:
        uv.data[loop.index].uv = uvs[loop.vertex_index]
    attribute = mesh.color_attributes.new(name="Leaf colour", type="FLOAT_COLOR", domain="POINT")
    attribute.data.foreach_set("color", colors)
    mesh.color_attributes.active_color = attribute
    mesh.materials.append(material)
    return mesh


def make_young_hazel(name, material, rng):
    return make_branches(name, material, rng, [
        (6, 0.04, -0.03, 0.44, 1.14, 0.36), (14, 0.36, 0.77, 0.74, 0.75, 0.54),
        (15, 0.38, 1.16, 0.69, 0.87, 0.54), (11, 0.22, 1.59, 0.56, 0.84, 0.49),
        (5, 0.04, 1.90, 0.27, 0.76, 0.43)])


def lane_verges(routes, zones, ground, grassy, near_approach, buildings, trees, existing_shrubs):
    """Follow the original track ribbons and leave room for junctions and gateways."""
    plots = []
    for zone in zones:
        polygon = zone['polygon']
        xs, ys = zip(*polygon)
        plots.append((min(xs), max(xs), min(ys), max(ys), polygon))

    def protected(x, y):
        for left, right, bottom, top, polygon in plots:
            if left <= x <= right and bottom <= y <= top:
                crossings = ((ay > y) != (by > y) and x < ax + (bx - ax) * (y - ay) / (by - ay)
                             for (ax, ay), (bx, by) in zip(polygon, polygon[1:] + polygon[:1]))
                if sum(crossings) % 2:
                    return True
        return any((x - bx)**2 + (y - by)**2 < radius**2 for bx, by, radius in buildings)

    spacing = 3.2
    rng = Random(301657)
    for name, route in routes.items():
        lengths = [hypot(bx - ax, by - ay) for (ax, ay, _), (bx, by, _) in zip(route, route[1:])]
        limit = sum(lengths) - 10
        travelled, station = 0, 10.0
        for (ax, ay, aw), (bx, by, bw), length in zip(route, route[1:], lengths):
            if length == 0:
                continue
            nx, ny = -(by - ay) / length, (bx - ax) / length
            while station < min(travelled + length, limit):
                t = (station - travelled) / length
                cx, cy = ax + t * (bx - ax), ay + t * (by - ay)
                half_width = aw + t * (bw - aw)
                # Stagger occasional taller plants behind the front row.
                for side in (-1, 1):
                    for tall in (False, True):
                        if tall and rng.random() > 0.52:
                            continue
                        offset = half_width + (3.4 if tall else 1.65) + rng.uniform(-0.22, 0.28)
                        x, y = cx + side * nx * offset, cy + side * ny * offset
                        if (not grassy(x, y, 0.65) or near_approach(x, y) or protected(x, y)
                                or trees.near(x, y, 1.8) or existing_shrubs.near(x, y, 1.55)):
                            continue
                        z = ground(x, y)
                        if z <= 1.1 or any(abs(ground(x + dx, y + dy) - z) > 0.6
                                           for dx, dy in ((1.4, 0), (-1.4, 0), (0, 1.4), (0, -1.4))):
                            continue
                        existing_shrubs.add(x, y)
                        yield name, x, y, z, tall, side
                station += spacing
            travelled += length


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--terrain", type=Path, default=ROOT / "assets" / "world" / "terrain.bin")
    parser.add_argument("--output", type=Path, default=TERRAIN)
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else [])
    args.terrain = args.terrain.resolve()
    args.output = args.output.resolve()
    data = args.terrain.read_bytes()
    width, depth, west, south, dx, dz = struct.unpack_from("<IIffff", data)
    heights = array("f")
    heights.frombytes(data[24:])
    span_x, span_y = (width - 1) * dx, (depth - 1) * dz
    image = bpy.data.images.load(str(TERRAIN / "Grass_Density.png"))
    mw, mh = image.size
    rgba = np.empty(mw * mh * 4, np.float32)
    image.pixels.foreach_get(rgba)
    grass = rgba.reshape(mh, mw, 4)[::-1, :, 0].copy()

    def ground(x, y):
        u, v = (x - west) / dx, (-y - south) / dz
        if not (0 <= u < width - 1 and 0 <= v < depth - 1):
            return -100.0
        col, row = int(u), int(v)
        a, b = u - col, v - row
        i = row * width + col
        # Match TerrainData's diagonal, especially along steep valley walls.
        east, south_height = heights[i + 1], heights[i + width]
        if a + b <= 1:
            return (1 - a - b) * heights[i] + a * east + b * south_height
        return (a + b - 1) * heights[i + width + 1] + (1 - b) * east + (1 - a) * south_height

    def density(x, y):
        u, v = int((x - west) / span_x * mw), int((-y - south) / span_y * mh)
        return grass[v, u] if 0 <= u < mw and 0 <= v < mh else 0.0

    def grassy(x, y, radius):
        return min(density(x, y), density(x - radius, y), density(x + radius, y),
                   density(x, y - radius), density(x, y + radius)) > 0.07

    approach_file = args.terrain.with_name("Access_Paths.png")
    approach_mask = None
    if approach_file.is_file():
        image = bpy.data.images.load(str(approach_file), check_existing=False)
        aw, ah = image.size
        pixels = np.empty(aw * ah * 4, np.float32)
        image.pixels.foreach_get(pixels)
        approach_mask = pixels.reshape(ah, aw, 4)[::-1, :, 0].copy()
        bpy.data.images.remove(image)
        del pixels

    def near_approach(x, y):
        if approach_mask is None:
            return False
        u, v = int((x - west) / span_x * aw), int((-y - south) / span_y * ah)
        if not (0 <= u < aw and 0 <= v < ah):
            return True
        margin_x, margin_y = ceil(1.45 * aw / span_x), ceil(1.45 * ah / span_y)
        return approach_mask[max(0, v-margin_y):v+margin_y+1, max(0, u-margin_x):u+margin_x+1].max() > 0.08

    catalog = json.loads((ROOT / "Plymouth_Editor/catalog.json").read_text())["assets"]
    routes = json.loads((ROOT / "Plymouth_Editor/Woodland_Lanes.json").read_text(encoding="utf-8"))
    zones = json.loads((ROOT / "Plymouth_Editor/Planting_Exclusions.json").read_text(encoding="utf-8"))
    trees = Sites(16)
    buildings = []
    woody = []
    extra_crowns = []
    growth = {}
    planted_shrubs = []
    for marker in bpy.context.scene.objects:
        key = marker.get("template_id", "")
        entry = catalog.get(key)
        if not entry or not marker.get("editor_enabled", True):
            continue
        if entry['kind'] in ('house', 'church', 'trade') and not marker.get("placement_cloud"):
            x, y, _ = marker.matrix_world.translation
            sx, sy, _ = marker.matrix_world.to_scale()
            lo, hi = entry['bounds']
            radius = hypot((hi[0]-lo[0])*sx, (hi[1]-lo[1])*sy) * 0.5 + 4
            buildings.append((x, y, radius))
        is_shrub = key.startswith("Shrub_") or entry.get("woodland_cover_only", False)
        if entry["kind"] != "tree" and not is_shrub:
            continue
        if marker.get("placement_cloud"):
            scales = marker.data.attributes["PlacementScale"]
            points = [(marker.matrix_world @ v.co, scales.data[v.index].vector.copy()) for v in marker.data.vertices]
        else:
            points = [(marker.matrix_world.translation, marker.matrix_world.to_scale())]
        for location, scale in points:
            x, y = location.x, location.y
            z = ground(x, y)
            lo, hi = entry["bounds"]
            plant = (x, y, location.z, (hi[0] - lo[0]) * 0.5 * scale.x,
                     (hi[1] - lo[1]) * 0.5 * scale.y, (hi[2] - lo[2]) * scale.z)
            if is_shrub:
                if z > 0.65 and not near_approach(x, y):
                    planted_shrubs.append((x, y, z, *plant[3:]))
                continue
            growth[x,y] = tree_growth(key, x, y)
            if z < -1.0:
                continue
            if z <= 0.65:
                extra_crowns.append((x, y, z, *plant[3:]))
                continue
            trees.add(x, y)
            woody.append((x, y, z, *plant[3:]))

    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    material = bpy.data.materials.new("Woodland | hazel branch cutout")
    material.use_nodes = True
    material.use_backface_culling = False
    nodes = material.node_tree
    image = nodes.nodes.new("ShaderNodeTexImage")
    image.image = bpy.data.images.load(str(ROOT / "Plymouth_Editor/Templates/Shrubs/Hazel_Branch.png"))
    image.extension = "CLIP"
    bsdf = nodes.nodes.get("Principled BSDF")
    nodes.links.new(image.outputs["Color"], bsdf.inputs["Base Color"])
    # A hard threshold also exports the glTF material as MASK for other viewers.
    cutout = nodes.nodes.new("ShaderNodeMath")
    cutout.operation = "GREATER_THAN"
    cutout.inputs[1].default_value = 0.35
    nodes.links.new(image.outputs["Alpha"], cutout.inputs[0])
    nodes.links.new(cutout.outputs[0], bsdf.inputs["Alpha"])
    rng = Random(5907)
    # Count, starting radius, base elevation, outward reach, rise, spray width.
    crowns = [make_branches(f"Canopy leaves {i+1}", material, rng, [
        (20, 0.59, -0.40, 0.48, 0.34, 0.49), (21, 0.64, -0.17, 0.43, 0.52, 0.49),
        (19, 0.54, 0.09, 0.45, 0.59, 0.48), (14, 0.40, 0.39, 0.37, 0.51, 0.46),
        (8, 0.17, 0.55, 0.28, 0.55, 0.43)]) for i in range(3)]
    shrubs = [make_branches(f"Understorey leaves {i+1}", material, rng, [
        (15, 0.35, -0.67, 0.65, 0.57, 0.56), (16, 0.29, -0.42, 0.67, 0.79, 0.58),
        (13, 0.26, -0.10, 0.58, 0.78, 0.56), (9, 0.12, 0.08, 0.45, 0.87, 0.51),
        (4, 0.05, 0.17, 0.22, 0.95, 0.46)]) for i in range(3)]
    saplings = [make_young_hazel(f"Young hazel {i+1}", material, rng) for i in range(2)]
    carpet = make_branches("Woodland ground leaves", material, rng, [
        (12, 0.25, -0.04, 0.62, 0.20, 0.45), (7, 0.12, -0.02, 0.45, 0.36, 0.40)])
    rng = Random(5907)  # Keep planting positions independent of mesh detail.
    counts = defaultdict(int)

    def place(mesh, x, y, z, sx, sy, sz, name=None):
        counts[mesh.name] += 1
        obj = bpy.data.objects.new(name or mesh.name, mesh)
        scene.collection.objects.link(obj)
        obj.location = (x, y, z)
        obj.rotation_euler.z = rng.uniform(0, tau)
        obj.scale = (sx, sy, sz)

    shrub_levels = {mesh.name: (min(v.co.z for v in mesh.vertices), max(v.co.z for v in mesh.vertices))
                    for mesh in shrubs}

    def place_shrub(x, y, z, sx, sy, height, name=None):
        mesh = rng.choice(shrubs)
        low, high = shrub_levels[mesh.name]
        scale = max(.88, min(2.70, height)) / (high - low)
        place(mesh, x, y, z - low * scale - .035, sx, sy, scale, name)

    def inner_crown(x, y, z, rx, ry, h):
        width, height = growth[x,y]
        # The template supplies the silhouette and the species-specific outer leaves.
        place(rng.choice(crowns), x, y, z + h * height * 0.66,
              rx * width * 0.62, ry * width * 0.62, h * height * 0.19)

    for x, y, z, rx, ry, h in woody:
        if h < 2.3 or not (trees.near(x, y, 22) >= 3 or grassy(x, y, 1.2)):
            extra_crowns.append((x, y, z, rx, ry, h))
            continue
        inner_crown(x, y, z, rx, ry, h)

    # Mark shaded planted ground in the same coordinate system as Grass_Density.png.
    mask_size = 1024
    yy, xx = np.ogrid[0:mask_size, 0:mask_size]
    grove = np.zeros((mask_size, mask_size), dtype=np.float32)
    def stamp_cover(x, y, metres):
        col, row = (x - west) / span_x * mask_size, (-y - south) / span_y * mask_size
        radius = metres / span_x * mask_size
        xa, xb = max(0, floor(col - radius)), min(mask_size, ceil(col + radius) + 1)
        ya, yb = max(0, floor(row - radius)), min(mask_size, ceil(row + radius) + 1)
        falloff = np.clip(1.45 - ((xx[:, xa:xb] - col) ** 2 + (yy[ya:yb, :] - row) ** 2) / radius ** 2, 0, 1)
        grove[ya:yb, xa:xb] = np.maximum(grove[ya:yb, xa:xb], falloff)

    for x, y, _, rx, ry, _ in woody:
        if trees.near(x, y, 24) >= 3 or (-590 < x < -522 and 164 < y < 217):
            stamp_cover(x, y, max(10.0, min(20.0, (rx + ry) * 1.45)))

    def shade(x, y):
        u, v = int((x - west) / span_x * mask_size), int((-y - south) / span_y * mask_size)
        return grove[v, u] if 0 <= u < mask_size and 0 <= v < mask_size else 0.0

    for y0 in range(-1480, 1481, 7):
        for x0 in range(-1480, 1481, 7):
            x, y = x0 + rng.uniform(-1.7, 1.7), y0 + rng.uniform(-1.7, 1.7)
            if shade(x, y) < 0.67 or not grassy(x, y, 1.45):
                continue
            z = ground(x, y)
            if z <= 1.0 or abs(ground(x + 2, y) - z) > 1.1 or abs(ground(x, y + 2) - z) > 1.1:
                continue
            if trees.near(x, y, 2.3) == 0:
                spread = rng.uniform(1.20, 2.15)
                height = rng.uniform(0.55, 1.10)
                gap = trees.near(x, y, 21) >= 3 and trees.near(x, y, 5.2) == 0
                if gap and ((x0 + y0) // 7) % 7 == 1:
                    place(rng.choice(saplings), x, y, z, spread, spread * 0.86, height * 1.42)
                else:
                    place_shrub(x, y, z, spread, spread * 0.86, height * 2.25)
            floor_x, floor_y = x - 1.1, y + 1.0
            if grassy(floor_x, floor_y, 1.15):
                place(carpet, floor_x, floor_y, ground(floor_x, floor_y), 1.45, 1.45, 1.28)

    # Close both verges at Brookfield with staggered shrubs while keeping the gate axis clear.
    for side in (-1, 1):
        for row in range(2):
            for y0 in range(181, 204, 3):
                x = -560 + side * (5.9 + row * 3.0) + rng.uniform(-0.45, 0.45)
                y = y0 + row * 1.4
                if not grassy(x, y, 1.35):
                    continue
                z = ground(x, y)
                height = rng.uniform(0.82, 1.30) if row == 0 else rng.uniform(1.32, 1.79)
                if row == 1 and (y0 - 181) % 6 == 0 and trees.near(x, y, 2.8) == 0:
                    place(rng.choice(saplings), x, y, z, 2.45, 2.12, height * 1.14)
                else:
                    place_shrub(x, y, z, 1.78, 1.68, height * 2.05)
                floor_x, floor_y = x - side * 0.96, y - 0.7
                if grassy(floor_x, floor_y, 1.10):
                    place(carpet, floor_x, floor_y, ground(floor_x, floor_y), 1.23, 1.35, 1.43)
                    stamp_cover(floor_x, floor_y, 4.1)

    # Add authored outliers last to preserve the seeded planting in established groves.
    for x, y, z, rx, ry, h in extra_crowns:
        inner_crown(x, y, z, rx, ry, h)
    for x, y, z, rx, ry, h in planted_shrubs:
        place_shrub(x, y, z, rx, ry, h * 1.18)
        if grassy(x, y, 1.0):
            stamp_cover(x, y, max(2.0, rx + ry))
    print(f"Authored cover: {len(extra_crowns)} additional crowns, {len(planted_shrubs)} shrubs")

    existing_shrubs = Sites(4)
    for x, y, *_ in planted_shrubs:
        existing_shrubs.add(x, y)
    lane_counts = defaultdict(int)
    for route, x, y, z, tall, side in lane_verges(routes, zones, ground, grassy, near_approach,
                                                buildings, trees, existing_shrubs):
        if tall:
            place(rng.choice(saplings), x, y, z, 2.1, 1.85, rng.uniform(1.12, 1.48), f"Lane hazel | {route}")
        else:
            height = rng.uniform(0.86, 1.22)
            spread = rng.uniform(1.60, 1.93)
            place_shrub(x, y, z, spread, spread * 0.90, height * 2.18, f"Lane shrub | {route}")
        stamp_cover(x, y, 2.25)
        lane_counts[(route, side)] += 1
    print("LANE_VERGES", dict(sorted(lane_counts.items())), flush=True)

    # Roads and construction remain dark in the original mask. Never plant into those zeros.
    sample_rows = ((np.arange(mask_size) + 0.5) * mh / mask_size).astype(int)
    sample_cols = ((np.arange(mask_size) + 0.5) * mw / mask_size).astype(int)
    grove *= np.clip(grass[np.ix_(sample_rows, sample_cols)] * 5.0, 0, 1)
    args.output.mkdir(parents=True, exist_ok=True)
    write_mask(args.output / "Woodland_Cover.png", np.rint(grove * 255.0).astype(np.uint8))
    export_runtime_glb(args.output / "Woodland_Cover.glb", export_animations=False,
                       export_materials="EXPORT", export_vertex_color="ACTIVE",
                       export_all_vertex_colors=True)
    optimize_woodland(args.output / "Woodland_Cover.glb")
    print("WOODLAND_COVER", dict(counts), "total", sum(counts.values()), flush=True)


if __name__ == "__main__":
    main()
