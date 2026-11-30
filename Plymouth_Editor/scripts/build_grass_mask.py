"""Build the game's world-aligned density PNG from the saved Blender layout."""

import argparse
import json
import struct
import sys
import zlib
from pathlib import Path

import bpy
import numpy as np
from mathutils import Vector


def smoothstep(low, high, value):
    t = np.clip((value - low) / (high - low), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def inset(edges, pixels):
    """Take the local minimum to leave a margin around excluded surfaces."""
    padded = np.pad(edges, pixels, mode="edge")
    rows, columns = edges.shape
    result = edges.copy()
    for row in range(2 * pixels + 1):
        for col in range(2 * pixels + 1):
            np.minimum(result, padded[row:row + rows, col:col + columns], out=result)
    return result


def sample_grid(grid, columns, rows):
    # The exported heightfield is Z-major. Interpolate first across X, then Z.
    col = np.minimum(columns.astype(np.intp), grid.shape[1] - 2)
    row = np.minimum(rows.astype(np.intp), grid.shape[0] - 2)
    u = columns - col.astype(np.float32)
    v = (rows - row.astype(np.float32))[:, None]
    horizontal = grid[:, col] * (1.0 - u) + grid[:, col + 1] * u
    return horizontal[row] * (1.0 - v) + horizontal[row + 1] * v


def write_mask(path, pixels):
    # One byte per texel. PNG's Sub filter makes the smooth density fields compress well.
    def chunk(tag, data):
        return (struct.pack("!I", len(data)) + tag + data
                + struct.pack("!I", zlib.crc32(tag + data)))

    height, width = pixels.shape
    filtered = np.empty((height, width + 1), dtype=np.uint8)
    filtered[:, 0] = 1
    filtered[:, 1] = pixels[:, 0]
    np.subtract(pixels[:, 1:], pixels[:, :-1], out=filtered[:, 2:])
    header = struct.pack("!2I5B", width, height, 8, 0, 0, 0, 0)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
                     + chunk(b"IDAT", zlib.compress(filtered, 7)) + chunk(b"IEND", b""))


def main():
    root = Path(__file__).resolve().parents[1]
    assets = root.parent / "assets"
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=assets / "terrain" / "Grass_Density.png")
    parser.add_argument("--terrain", type=Path, default=assets / "world" / "terrain.bin")
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else [])
    scene = bpy.context.scene
    if scene.get("editor_schema") != 1:
        raise RuntimeError("Open Plymouth_Editor/Map_Layout.blend in background mode.")

    with args.terrain.open("rb") as terrain:
        nx, nz, min_x, min_z, step_x, step_z = struct.unpack("<IIffff", terrain.read(24))
        heights = np.fromfile(terrain, dtype="<f4").reshape(nz, nx)

    image = bpy.data.images.load(str(root / "Terrain_Paint.png"), check_existing=False)
    width, height = image.size
    paint = np.empty(width * height * 4, dtype=np.float32)
    image.pixels.foreach_get(paint)
    paint = paint.reshape(height, width, 4)[::-1]
    columns = (np.arange(width, dtype=np.float32) + 0.5) * (nx - 1) / width
    rows = (np.arange(height, dtype=np.float32) + 0.5) * (nz - 1) / height
    x = min_x + step_x * columns
    y = -(min_z + step_z * rows)

    def region(minimum, maximum, margin=0.0):
        left, right = x.searchsorted([minimum[0] - margin, maximum[0] + margin])
        top, bottom = (-y).searchsorted([-maximum[1] - margin, -minimum[1] + margin])
        return slice(top, bottom), slice(left, right)

    catalog = json.loads((root / "catalog.json").read_text(encoding="utf-8"))["assets"]
    bpy.context.view_layer.update()
    active_objects = [obj for obj in scene.objects
                      if obj.get("editor_enabled", True) and not obj.get("editor_preview")]
    neighbours = np.zeros((height, width), dtype=np.float32)
    for obj in active_objects:
        entry = catalog.get(obj.get("template_id"))
        if not entry or obj.get("placement_cloud") or entry["kind"] not in {"house", "church"}:
            continue
        centre = obj.matrix_world.translation
        sy, sx = region(centre, centre, 62.0)
        distance = np.hypot(x[sx][None, :] - centre.x, y[sy][:, None] - centre.y)
        neighbours[sy, sx] += 1.0 - smoothstep(18.0, 62.0, distance)
    # Overlapping buildings identify built-up areas and leave isolated farms at their original density.
    settlement = smoothstep(2.0, 5.0, neighbours)
    del neighbours

    # Dirt, stone, dry crops and sand are warmer than painted grass.
    green = paint[:, :, 1] - paint[:, :, 0]
    color = smoothstep(0.023, 0.058, green)
    # Fill muted olive grass between plots while keeping the same cutoff for brown ground.
    color += settlement * (smoothstep(0.023, 0.040, green) - color)
    color *= smoothstep(0.020, 0.075, paint[:, :, 1] - paint[:, :, 2])
    del green, paint
    density = inset(color, 1)
    del color

    # Seeded, eased noise at two scales gives both meadow patches and small gaps.
    rng = np.random.default_rng(3016)
    patch = np.full((height, width), 0.30, dtype=np.float32)
    for spacing, amplitude in ((39.0, 0.44), (8.0, 0.22)):
        px = (x - x[0]) / spacing
        py = (y[0] - y) / spacing
        lattice = rng.random((int(py[-1]) + 2, int(px[-1]) + 2), dtype=np.float32)
        ix, iy = np.floor(px), np.floor(py)
        patch += amplitude * sample_grid(lattice, ix + smoothstep(0.0, 1.0, px - ix),
                                         iy + smoothstep(0.0, 1.0, py - iy))
    patch += 0.60 * settlement * (1.0 - patch)
    density *= patch
    del patch, settlement
    density *= smoothstep(0.55, 1.65, sample_grid(heights, columns, rows))
    dz, dx = np.gradient(heights, step_z, step_x)
    density *= 1.0 - smoothstep(0.52, 0.76, sample_grid(np.hypot(dx, dz), columns, rows))

    def clear_footprint(matrix, lower, upper):
        corners = [matrix @ Vector((a, b, c)) for a in (lower[0], upper[0])
                   for b in (lower[1], upper[1]) for c in (lower[2], upper[2])]
        low = [min(p[i] for p in corners) for i in (0, 1)]
        high = [max(p[i] for p in corners) for i in (0, 1)]
        sy, sx = region(low, high, 2.0)
        # Invert the XY transform so a rotated building clears its own footprint.
        u = x[sx][None, :] - matrix[0][3]
        v = y[sy][:, None] - matrix[1][3]
        a, b = matrix[0][:2]
        c, d = matrix[1][:2]
        determinant = a * d - b * c
        if abs(determinant) < 1e-6:
            return
        lx = (d * u - b * v) / determinant
        ly = (a * v - c * u) / determinant
        outside = np.maximum(np.maximum(lower[0] - lx, lx - upper[0]),
                             np.maximum(lower[1] - ly, ly - upper[1]))
        density[sy, sx] *= smoothstep(0.65, 2.0, outside)

    hardscape = np.ones((height, width), dtype=np.uint8)

    def clear_mesh(obj):
        # Rasterize thin and L-shaped geometry by its triangles so the grass beside it survives.
        mesh = obj.data
        mesh.calc_loop_triangles()
        world = np.array([obj.matrix_world @ v.co for v in mesh.vertices], dtype=np.float32)
        for triangle in mesh.loop_triangles:
            points = world[list(triangle.vertices), :2]
            a, b, c = points
            ab, ac = b - a, c - a
            area = ab[0] * ac[1] - ab[1] * ac[0]
            if abs(area) < 1e-5:
                continue
            sy, sx = region(points.min(axis=0), points.max(axis=0))
            px, py = x[sx][None, :] - a[0], y[sy][:, None] - a[1]
            u = (px * ac[1] - py * ac[0]) / area
            v = (ab[0] * py - ab[1] * px) / area
            hardscape[sy, sx][(u >= 0.0) & (v >= 0.0) & (u + v <= 1.0)] = 0

    # These prop templates also contain solid surfaces near terrain level.
    solid_props = {"Harbour_Sutton_Quay", "Coast_Fallen_Limestone",
                   "Detail_Village_well_curb_roof_and_windlass"}
    footprints = meshes = 0
    for obj in active_objects:
        key = obj.get("template_id")
        entry = catalog.get(key)
        if entry and not obj.get("placement_cloud"):
            if entry["kind"] in {"house", "church", "trade"} or key in solid_props:
                clear_footprint(obj.matrix_world, *entry["bounds"])
                footprints += 1
        elif obj.type == "MESH" and obj.get("editor_geometry"):
            if any(part in obj.name for part in (
                "Dry stone field wall", " enclosure", "artistic stream", "bridge deck",
                "Mill approach outbuilding", "Broken rock at",
            )):
                clear_mesh(obj)
                meshes += 1

    density *= inset(hardscape, 1)
    pixels = np.rint(density * 255.0).astype(np.uint8)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    write_mask(args.output, pixels)
    print(f"Grass mask saved to {args.output}")
    print(f"{np.count_nonzero(pixels):,} planted texels, {footprints} template footprints, "
          f"{meshes} scenery meshes")


if __name__ == "__main__":
    main()
