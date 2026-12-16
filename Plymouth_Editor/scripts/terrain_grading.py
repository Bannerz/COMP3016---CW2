"""Fit level building plots into the render and collision heightfield."""

import math

import numpy as np
from mathutils import Vector


NON_BUILDING_TRADES = {'Trade_Harbour_Defence_Wall', 'Trade_Fish_Drying_Rack', 'Trade_Farm_Stall_Fittings'}
WATERFRONT_STRUCTURES = {'Trade_Watermill', 'Trade_Harbour_Landing_Stage'}


def is_building(key, template):
    return template['entry']['kind'] in ('house', 'church', 'trade') and key not in NON_BUILDING_TRADES

# The narrow north/south lane between Middle Cross Lane and Southside.
# Stations are Blender Y, lane centre X and walking height in metres.
YARD_LANE = (
    (-307.0, -73.7, 8.51),
    (-284.0, -72.5, 8.32),
    (-266.0, -71.5, 7.90),
    (-246.0, -70.3, 7.82),
    (-231.0, -71.0, 8.35),
    (-218.0, -72.5, 9.05),
)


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

    def grade_quay(self, records, templates):
        """Follow the landward edge of the Sutton deck, leaving the tidal face alone."""
        for record in records:
            if record['template'] != 'Harbour_Sutton_Quay':
                continue
            parts = templates[record['template']]['parts']
            # The main slab has two top vertices per station. The three approach
            # paths are a separate, shorter mesh with the same part prefix.
            slab = max((p for p in parts if p['part'].startswith('01 |')),
                       key=lambda p: len(p['mesh'].vertices))
            stations = {}
            for vertex in slab['mesh'].vertices:
                x, y, z = slab['matrix'] @ vertex.co
                if z > 0 and (y not in stations or x < stations[y][0]):
                    stations[y] = (x, z)
            ys = sorted(stations)
            xs, levels = np.array([stations[y] for y in ys]).T
            transform = record['matrix']
            inv = transform.inverted()
            east, north = self.coords[:, :, 0], self.coords[:, :, 1]
            x = inv[0][0]*east + inv[0][1]*north + inv[0][3]
            y = inv[1][0]*east + inv[1][1]*north + inv[1][3]
            inland = np.interp(y, ys, xs) - x
            # Overlap one grid cell under the paving and feather into town.
            end = np.maximum(ys[0]-y, y-ys[-1])
            weight = np.clip(np.minimum((18-inland)/13, (13+inland)/7), 0, 1)
            weight *= np.clip((10-end)/8, 0, 1)
            weight = weight**2 * (3 - 2*weight)
            # Leave room for the sloping paving at the three street entrances.
            distance = np.minimum.reduce([np.abs(y-s) for s in (-60, 4, 82)])
            apron = np.clip((11-distance)/6, 0, 1)
            target = np.interp(y, ys, levels) - .055 - apron * np.clip(inland*.065, 0, .78)
            target = transform[2][2]*target + transform[2][3]
            # Interpolate from undisturbed ground instead of retaining the
            # trough between the street and the raised back of the slab.
            rows, cols = np.where((inland > 5) & (weight > 0))
            for row, col in zip(rows, cols):
                street = transform @ Vector((x[row, col] + inland[row, col] - 18, y[row, col], 0))
                anchor = self.height(street.x, street.y)
                blend = (inland[row, col] - 5) / 13
                ramp = target[row, col] + (anchor - target[row, col]) * blend
                # Use the full ramp away from the entrances, where the path
                # mesh itself already supplies a continuous walking surface.
                mix = (1 - apron[row, col]) * np.clip((8-end[row, col])/6, 0, 1)
                old = self.heights[row, col]
                feather = old + (target[row, col] - old) * weight[row, col]
                target[row, col] = feather + mix * (ramp - feather)
                weight[row, col] = 1
            self.heights[:] += (target - self.heights) * weight
            self.mesh.vertices.foreach_set('co', self.coords.reshape(-1))
            self.mesh.update()

    def _grade_yard_lane(self, records, templates):
        stations, centreline, levels = np.array(YARD_LANE).T
        eastings = self.min_x + np.arange(self.heights.shape[1]) * self.step
        northings = self.max_y - np.arange(self.heights.shape[0]) * self.step
        lane_x = np.interp(northings, stations, centreline)
        lane_z = np.interp(northings, stations, levels)
        # Level the street and both frontages together, then feather to neighbouring plots.
        lateral = np.clip((28.0 - np.abs(eastings[None, :] - lane_x[:, None])) / 9.0, 0, 1)
        end_distance = np.maximum(stations[0] - northings, northings - stations[-1])
        longitudinal = np.clip(1.0 - end_distance / 15.0, 0, 1)
        weight = lateral * longitudinal[:, None]
        weight = weight**2 * (3.0 - 2.0 * weight)
        previous = self.heights.copy()
        self.heights[:] += (lane_z[:, None] - self.heights) * weight

        frontages = set()
        for record in records:
            template = templates.get(record['template'])
            if not template or template['entry']['kind'] != 'house' or record['props'].get('editor_keep_foundation'):
                continue
            matrix = record['matrix']
            position = matrix.translation
            if not stations[0] - 18 <= position.y <= stations[-1] + 18:
                continue
            setback = abs(position.x - np.interp(position.y, stations, centreline))
            if setback > 31:
                continue
            entrances = []
            for part in template['parts']:
                if not part['door']:
                    continue
                points = [matrix @ corner for corner in part['asset_bounds']]
                centre = sum(points, Vector()) / len(points)
                distance = abs(centre.x - np.interp(centre.y, stations, centreline))
                entrances.append((distance, centre, min(point.z for point in points) - .025))
            if entrances:
                _, threshold, floor = min(entrances, key=lambda door: door[0])
                ground = self.height(threshold.x, threshold.y)
                on_lane = setback <= 14.5 and stations[0] <= position.y <= stations[-1]
                if not on_lane and abs(ground - self._sample(previous, threshold.x, threshold.y)) < .12:
                    continue
                position.z += ground + .14 - floor
            else:
                base = matrix @ Vector((0, 0, template['footprint'][0][2]))
                ground = self.height(base.x, base.y)
                if abs(ground - self._sample(previous, base.x, base.y)) < .12:
                    continue
                position.z += ground - base.z - .02
            matrix.translation = position
            frontages.add(record['id'])
        return frontages

    def _plot(self, record, bounds, *, terrace=False):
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
        if ground < 1.8 or (grade[core].min() < 0.75 and not terrace):
            return None
        if not terrace and (np.ptp(grade[core]) > 4.0 or abs(centre.z - ground) > 2.5):
            return None
        target = float(np.median(grade[core]))
        distance = np.hypot(np.maximum(0, u - half[0]) * scale_x, np.maximum(0, v - half[1]) * scale_y)
        rows, cols = np.nonzero(core)
        cells = (rows + top) * self.heights.shape[1] + cols + left
        return {'record': record, 'window': window, 'core': core, 'cells': cells,
                'distance': distance, 'target': target, 'base': centre.z}

    def _balance_neighbours(self, groups, retained):
        """Share the change of level across hillside neighbours, not one doorstep."""
        # A graded group is rigid. A skipped plot can touch two or more of
        # those groups, so solve all contacts together before feathering.
        targets = []
        samples = []
        for group in list(groups.values()) + [[plot] for plot in retained]:
            cells = np.unique(np.concatenate([p['cells'] for p in group]))
            samples.append(cells)
            levels = [p['target'] for p in group]
            targets.append(.5*(min(levels)+max(levels)))
        if not retained:
            return
        cells = np.concatenate(samples)
        nodes = np.repeat(np.arange(len(samples)), [len(s) for s in samples])
        counts = np.bincount(cells)
        shared = counts[cells] > 1
        nodes, cells = nodes[shared], cells[shared]
        start = np.asarray(targets)
        levels = start.copy()
        # Distribute a steep change over several small terraces. Avoid moving
        # a whole street just because one neighbouring cottage needs a cut.
        limit = np.array([1.35/np.sqrt(len(g)) for g in groups.values()] + [1.65]*len(retained))
        for _ in range(8):
            common = np.bincount(cells,weights=levels[nodes])[cells]/counts[cells]
            delta = np.bincount(nodes,weights=common-levels[nodes],minlength=len(levels))
            levels += delta/(np.bincount(nodes,minlength=len(levels))+1)
            levels = np.clip(levels,start-limit,start+limit)
        for group,level in zip(groups.values(),levels):
            for p in group:
                p['level'] = float(level)
        for plot,level in zip(retained,levels[len(groups):]):
            plot['level'] = float(level)

    def _terraces(self, records, templates, deck_sites, graded, retained):
        """Blend cut and fill at steep plots, keeping dry terraces out of the harbour."""
        levels = {p["record"]["id"]: p["level"] for p in retained}
        fixed = np.zeros_like(self.heights, dtype=bool)
        plots = []
        for r in records:
            key = r['template']
            template = templates.get(key)
            if not template or not is_building(key, template):
                continue
            plot = self._plot(r, template['footprint'], terrace=True)
            if plot is None:
                continue
            if (r['id'] in graded or r['id'] in deck_sites or key in WATERFRONT_STRUCTURES
                    or r['props'].get('editor_keep_foundation')):
                fixed[plot['window']] |= plot['core']
                continue
            plots.append(plot)

        # Overlapping aprons share samples. Average their requests before writing
        # so a late plot cannot raise the soil through an earlier floor.
        total = np.zeros_like(self.heights)
        weighted = np.zeros_like(total)
        influence = np.zeros_like(total)
        for plot in plots:
            window = plot['window']
            distance = plot['distance']
            near = distance < self.step*.65
            level = levels.get(plot["record"]["id"], float(np.median(self.heights[window][near])))
            blend = np.clip((14.-distance)/9.,0.,1.)
            weight = blend*blend*(3.-2.*blend)
            total[window] += weight
            weighted[window] += weight*level
            np.maximum(influence[window], weight, out=influence[window])
        change = np.divide(weighted,total,out=np.zeros_like(total),where=total>0) - self.heights
        influence[fixed] = 0.
        influence *= np.clip((self.original-1.)/1.5,0,1)
        self.heights += influence*np.clip(change,-4.,4.)
        return len(plots)

    def apply(self, records, templates, deck_sites):
        plots = []
        skipped = []
        for record in records:
            template = templates.get(record['template'])
            if not template:
                continue
            if not is_building(record['template'], template):
                continue
            if (record['props'].get('editor_keep_foundation') or record['id'] in deck_sites
                    or record['template'] in WATERFRONT_STRUCTURES):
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
            if max(targets) - min(targets) > 2.05 or any(abs(target - p['base']) > 2.30 for p in joined):
                skipped.append(plot['record']['name'])
                continue
            for token in touching:
                del groups[token]
            token = plot['record']['id']
            groups[token] = joined
            for member in joined:
                for cell in member['cells']:
                    owners[cell] = token

        retained = []
        skipped_names = set(skipped)
        for record in records:
            if (record['name'] in skipped_names and record['template'].startswith('House_')
                    and not record['props'].get('editor_keep_foundation') and record['id'] not in deck_sites):
                plot = self._plot(record, templates[record['template']]['footprint'], terrace=True)
                if plot and self.original[plot['window']][plot['core']].min() > 1.5:
                    retained.append(plot)
        self._balance_neighbours(groups, retained)
        weighted = np.zeros_like(self.heights)
        total = np.zeros_like(self.heights)
        influence = np.zeros_like(self.heights)
        dry = np.clip((self.original - 0.75) / 1.25, 0.0, 1.0)
        graded = set()
        for group in groups.values():
            target = group[0].get('level', (min(p['target'] for p in group) + max(p['target'] for p in group)) / 2)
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
            target = group[0].get('level', (min(p['target'] for p in group) + max(p['target'] for p in group)) / 2)
            for plot in group:
                self.heights[plot['window']][plot['core']] = target
                record = plot['record']
                position = record['matrix'].translation
                position.z += target - plot['base'] - 0.015
                record['matrix'].translation = position
                graded.add(record['id'])

        street_frontages = self._grade_yard_lane(records, templates)
        graded.update(street_frontages)
        terraces = self._terraces(records, templates, deck_sites, graded, retained)
        street_names = sorted(r['name'] for r in records if r['id'] in street_frontages)
        self.mesh.vertices.foreach_set('co', self.coords.reshape(-1))
        self.mesh.update()
        return graded, {'terraces': terraces, 'buildings': len(graded), 'shared_plots': len(groups),
                        'changed_vertices': int(np.count_nonzero(np.abs(self.heights - self.original) > 1e-4)),
                        'graded_sites': sorted(r['name'] for r in records if r['id'] in graded),
                        'retained_sites': sorted(set(skipped) - set(street_names)),
                        'yard_lane_frontages': street_names}
