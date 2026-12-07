"""Build row directions, a compact field mask and seed positions from painted field outlines."""

import argparse
from collections import Counter
import json
import math
from pathlib import Path
import struct
import sys

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from landscape_polish import grass_pixels


SIZE = 2048
ORIGIN = -1499.5
SPAN = 2995.0
CROPS = ("wheat", "barley", "oats", "broad beans")


def polygon_interior(x, z, polygon, margin):
    inside = np.zeros(np.broadcast_shapes(x.shape, z.shape), dtype=bool)
    edge = np.full(inside.shape, np.inf)
    for a, b in zip(polygon, np.roll(polygon, -1, axis=0)):
        dx, dz = b - a
        if dz:
            inside ^= ((z > a[1]) != (z > b[1])) & (x < a[0] + (z - a[1]) * dx / dz)
        if dx or dz:
            t = np.clip(((x - a[0]) * dx + (z - a[1]) * dz) / (dx * dx + dz * dz), 0, 1)
            edge = np.minimum(edge, (x - a[0] - t * dx)**2 + (z - a[1] - t * dz)**2)
    return inside & (edge >= margin * margin)


def building_clearances(placements, assets):
    result = []
    for placement in placements:
        entry = assets.get(placement["template"], {})
        if entry.get("kind") not in ("house", "trade", "church") or not entry.get("bounds"):
            continue
        lo, hi = entry["bounds"]
        radius = math.hypot(max(abs(lo[0]), abs(hi[0])), max(abs(lo[1]), abs(hi[1]))) * 1.65 + 1.6
        x, y, _ = placement["position"]
        result.append((x, -y, radius))
    return result


def export_field_crops(output, outlines, roads, access=None, buildings=()):
    fields = json.loads(Path(outlines).read_text(encoding="utf-8"))
    route_masks = [grass_pixels(Path(path))[::-1] for path in (roads, access) if path and Path(path).is_file()]
    mask = np.zeros((SIZE, SIZE), dtype=np.uint8)
    descriptors, plants, totals = [], [[] for _ in CROPS], Counter()
    centres = ORIGIN + (np.arange(SIZE) + .5) * SPAN / SIZE
    planted = harvested = 0

    def clear_of_obstacles(x, z):
        clear = np.ones(np.broadcast_shapes(x.shape, z.shape), dtype=bool)
        for road in route_masks:
            height, width = road.shape
            column = np.clip(((x - ORIGIN) * width / SPAN).astype(int), 0, width - 1)
            row = np.clip(((z - ORIGIN) * height / SPAN).astype(int), 0, height - 1)
            clear &= road[row, column] < .16
        lo_x, hi_x, lo_z, hi_z = x.min(), x.max(), z.min(), z.max()
        for bx, bz, radius in buildings:
            if lo_x - radius <= bx <= hi_x + radius and lo_z - radius <= bz <= hi_z + radius:
                clear &= (x - bx)**2 + (z - bz)**2 >= radius**2
        return clear

    for field in fields:
        title = field["name"]
        if not title.startswith("Field "):
            continue
        surface = title.rsplit("|", 1)[-1].strip()
        if surface not in ("cultivated soil", "fallow earth", "stubble"):
            continue
        if surface == "fallow earth":
            crop, kind = -1, 0
            totals["ploughed"] += 1
        elif surface == "stubble" and harvested % 3 == 0:
            crop, kind = -1, 5
            totals["stubble"] += 1
        else:
            crop = planted % len(CROPS)
            planted += 1
            kind = crop + 1
        if surface == "stubble":
            harvested += 1

        polygon = np.array(field["polygon"], dtype=float) * (1, -1)
        centre = polygon.mean(axis=0)
        _, vectors = np.linalg.eigh(np.cov(polygon.T))
        along = vectors[:, -1]
        across = np.array((-along[1], along[0]))
        spacing = (1.30, 1.24, 1.33, 1.50)[crop] if crop >= 0 else 1.14
        direction = across / spacing
        descriptors.append((*direction, -float(direction @ centre), float(kind)))
        low, high = polygon.min(axis=0), polygon.max(axis=0)
        x0, z0 = centres.searchsorted(low)
        x1, z1 = centres.searchsorted(high, side="right")
        gx, gz = centres[None, x0:x1], centres[z0:z1, None]
        within = polygon_interior(gx, gz, polygon, 1.9) & clear_of_obstacles(gx, gz)
        mask[z0:z1, x0:x1][within] = len(descriptors)
        if crop < 0:
            continue

        across_extent = np.max(np.abs((polygon - centre) @ across))
        along_extent = np.max(np.abs((polygon - centre) @ along))
        rows = np.arange(-np.ceil(across_extent / spacing), np.ceil(across_extent / spacing) + 1)
        stations = np.arange(-along_extent, along_extent, 1.37 if crop == 3 else 1.16)
        rng = np.random.default_rng(int(title.split()[1]))
        shape = (rows.size, stations.size)
        r = rows[:, None] * spacing + rng.uniform(-.075, .075, shape)
        t = stations[None, :] + rng.uniform(-.30, .30, (shape[0], 1)) + rng.uniform(-.19, .19, shape)
        x = centre[0] + across[0] * r + along[0] * t
        z = centre[1] + across[1] * r + along[1] * t
        inside = (polygon_interior(x, z, polygon, 3.3) & clear_of_obstacles(x, z) &
                  (rng.random(shape) > .075))
        plants[crop].append(np.rint(np.column_stack((x[inside], z[inside])) * 16).astype("<i2"))
        totals[CROPS[crop]] += 1

    if not descriptors or len(descriptors) > 255:
        raise ValueError("The field mask needs between one and 255 field IDs")
    flat = mask.ravel()
    breaks = np.flatnonzero(flat[1:] != flat[:-1]) + 1
    encoded = bytearray()
    for start, stop in zip(np.r_[0, breaks], np.r_[breaks, flat.size]):
        length = stop - start
        while length:
            count = min(65535, length)
            encoded.extend(struct.pack("<HB", count, flat[start]))
            length -= count

    output = Path(output)
    output.parent.mkdir(parents=True, exist_ok=True)
    with output.open("wb") as file:
        file.write(struct.pack("<4sIII", b"FLD1", SIZE, len(descriptors), len(encoded) // 3))
        file.write(np.asarray(descriptors, dtype="<f4").tobytes())
        file.write(encoded)
        kinds = np.array([0.0] + [plot[3] for plot in descriptors])
        point_count = 0
        for crop, species in enumerate(plants, 1):
            points = np.concatenate(species) if species else np.zeros((0, 2), dtype="<i2")
            grid = np.clip(((points / 16.0 - ORIGIN) * SIZE / SPAN).astype(int), 0, SIZE - 1)
            points = points[kinds[mask[grid[:, 1], grid[:, 0]]] == crop]
            file.write(struct.pack("<I", len(points)))
            file.write(points.tobytes())
            point_count += len(points)
    print("FIELD_CROPS", dict(totals), planted, "planted plots,", point_count, "crop clumps", flush=True)


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser()
    parser.add_argument("--output", type=Path, default=root.parent / "assets/terrain/Field_Plots.bin")
    parser.add_argument("--access", type=Path)
    parser.add_argument("--assembly-report", type=Path)
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else [])
    buildings = []
    if args.assembly_report:
        report = json.loads(args.assembly_report.read_text(encoding="utf-8"))
        assets = json.loads((root / "catalog.json").read_text(encoding="utf-8"))["assets"]
        buildings = building_clearances(report["placements"], assets)
    export_field_crops(args.output, root / "Planting_Exclusions.json", root / "Boundary_Roads.png", args.access,
                       buildings)
