"""Fit level building plots into the render and collision heightfield."""

import math

import numpy as np
from mathutils import Vector


LAND_TRADES = {
    'Trade_Barn', 'Trade_Stable', 'Trade_Byre', 'Trade_Pigsty', 'Trade_Windmill',
    'Trade_Blacksmith_Workshop', 'Trade_Market_Alehouse', 'Trade_Courtyard_Inn',
    'Trade_Fishery_Shed', 'Trade_Fish_Packing_Shelter',
}


class TerrainGrade:
    """Keep the original heights available for moving ground-level scenery."""

    def __init__(self, terrain):
        self.mesh = terrain.data
        self.coords = np.empty(len(self.mesh.vertices) * 3, dtype=np.float32)
        self.mesh.vertices.foreach_get('co', self.coords)
        self.coords = self.coords.reshape(600, 600, 3)
        self.original = self.coords[:, :, 2].copy()
        self.heights = self.coords[:, :, 2]
        self.min_x, self.max_y = map(float, self.coords[0, 0, :2])
        self.step = float(self.coords[0, 1, 0] - self.min_x)

    def _sample(self, heights, x, y):
        rows, columns = heights.shape
        u = min(columns - 1.000001, max(0.0, (x - self.min_x) / self.step))
        v = min(rows - 1.000001, max(0.0, (self.max_y - y) / self.step))
        i, j = int(u), int(v)
        a, b = u - i, v - j
        return float(
            (heights[j, i] * (1 - a) + heights[j, i + 1] * a) * (1 - b)
            + (heights[j + 1, i] * (1 - a) + heights[j + 1, i + 1] * a) * b
        )

    def height(self, x, y):
        return self._sample(self.heights, x, y)

    def original_height(self, x, y):
        return self._sample(self.original, x, y)

    def offset(self, x, y):
        return self.height(x, y) - self.original_height(x, y)

    def _plot(self, record, bounds):
        matrix = record['matrix']
        lo, hi = bounds
        plane = np.array(((matrix[0][0], matrix[0][1]), (matrix[1][0], matrix[1][1])))
        if abs(np.linalg.det(plane)) < 1e-5:
            return None
        inverse = np.linalg.inv(plane)
        centre = matrix @ Vector(((lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, lo[2]))
        scale_x, scale_y = np.linalg.norm(plane, axis=0)
        # A narrow apron takes the grading outside the walls without levelling the street.
        half = np.array(((hi[0] - lo[0]) / 2 + 0.55 / scale_x,
                         (hi[1] - lo[1]) / 2 + 0.55 / scale_y))
        extent = np.abs(plane) @ half
        reach = self.step * np.abs(inverse).sum(axis=1)
        margin = 4 * self.step
        left = max(0, math.floor((centre.x - extent[0] - margin - self.min_x) / self.step))
        right = min(self.heights.shape[1], math.ceil((centre.x + extent[0] + margin - self.min_x) / self.step) + 1)
        top = max(0, math.floor((self.max_y - centre.y - extent[1] - margin) / self.step))
        bottom = min(self.heights.shape[0], math.ceil((self.max_y - centre.y + extent[1] + margin) / self.step) + 1)
        if left >= right or top >= bottom:
            return None

        dx = self.min_x + np.arange(left, right)[None, :] * self.step - centre.x
        dy = self.max_y - np.arange(top, bottom)[:, None] * self.step - centre.y
        u = np.abs(inverse[0, 0] * dx + inverse[0, 1] * dy)
        v = np.abs(inverse[1, 0] * dx + inverse[1, 1] * dy)
        # Fix all four corners of each heightfield cell that intersects the apron.
        core = ((u <= half[0] + reach[0]) & (v <= half[1] + reach[1])
                & (np.abs(dx) <= extent[0] + self.step) & (np.abs(dy) <= extent[1] + self.step))
        if not core.any():
            return None
        window = np.s_[top:bottom, left:right]
        grade = self.original[window]
        ground = self.original_height(centre.x, centre.y)
        # Keep existing elevated structures and plots beside water or on steep banks.
        if ground < 1.8 or grade[core].min() < 0.75 or np.ptp(grade[core]) > 4.0 or abs(centre.z - ground) > 2.5:
            return None
        target = float(np.median(grade[core]))
        distance = np.hypot(np.maximum(0, u - half[0]) * scale_x, np.maximum(0, v - half[1]) * scale_y)
        rows, cols = np.nonzero(core)
        cells = (rows + top) * self.heights.shape[1] + cols + left
        return {'record': record, 'window': window, 'core': core, 'cells': cells,
                'distance': distance, 'target': target, 'base': centre.z}

    def apply(self, records, templates):
        plots = []
        skipped = []
        for record in records:
            template = templates.get(record['template'])
            if not template:
                continue
            if template['entry']['kind'] not in ('house', 'church') and record['template'] not in LAND_TRADES:
                continue
            if record['props'].get('editor_keep_foundation'):
                skipped.append(record['name'])
                continue
            plot = self._plot(record, template['footprint'])
            if plot is None:
                skipped.append(record['name'])
                continue
            plots.append(plot)

        # Neighbouring houses can share heightfield vertices. Give them the same
        # elevation where feasible and retain the support at abrupt grade changes.
        owners = {}
        groups = {}
        for plot in sorted(plots, key=lambda p: (abs(p['target'] - p['base']), p['record']['id'])):
            touching = {owners[cell] for cell in plot['cells'] if cell in owners}
            joined = [plot] + [neighbour for token in sorted(touching) for neighbour in groups[token]]
            targets = [p['target'] for p in joined]
            target = (min(targets) + max(targets)) / 2
            if max(targets) - min(targets) > 1.8 or any(abs(target - p['base']) > 2.1 for p in joined):
                skipped.append(plot['record']['name'])
                continue
            for token in touching:
                del groups[token]
            token = plot['record']['id']
            groups[token] = joined
            for member in joined:
                for cell in member['cells']:
                    owners[cell] = token

        weighted = np.zeros_like(self.heights)
        total = np.zeros_like(self.heights)
        influence = np.zeros_like(self.heights)
        dry = np.clip((self.original - 0.75) / 1.25, 0.0, 1.0)
        graded = set()
        for group in groups.values():
            target = (min(p['target'] for p in group) + max(p['target'] for p in group)) / 2
            for plot in group:
                window = plot['window']
                grade = self.original[window]
                distance = np.maximum(0.0, plot['distance'] - self.step)
                blend_width = max(8.0, 4.0 * abs(target - plot['target']) + 6.0)
                weight = np.clip(1.0 - distance / blend_width, 0.0, 1.0)
                weight = weight * weight * (3.0 - 2.0 * weight) * dry[window]
                weighted[window] += (target - grade) * weight
                total[window] += weight
                np.maximum(influence[window], weight, out=influence[window])

        self.heights[:] = self.original + np.divide(
            weighted, total, out=np.zeros_like(weighted), where=total > 0) * influence
        for group in groups.values():
            target = (min(p['target'] for p in group) + max(p['target'] for p in group)) / 2
            for plot in group:
                self.heights[plot['window']][plot['core']] = target
                record = plot['record']
                position = record['matrix'].translation
                position.z += target - plot['base'] - 0.015
                record['matrix'].translation = position
                graded.add(record['id'])

        self.mesh.vertices.foreach_set('co', self.coords.reshape(-1))
        self.mesh.update()
        return graded, {'buildings': len(graded), 'shared_plots': len(groups),
                        'changed_vertices': int(np.count_nonzero(np.abs(self.heights - self.original) > 1e-4)),
                        'graded_sites': sorted(r['name'] for r in records if r['id'] in graded),
                        'retained_sites': sorted(skipped)}
