"""Sculpt the export heightfield, in metres, before scenery is seated."""

import json
import numpy as np

from field_crops import polygon_interior
from landscape_polish import grass_pixels


def ramp(a, b, value):
    t = np.clip((value - a) / (b - a), 0., 1.)
    return t*t*(3. - 2.*t)


def noise(x, y, cell, seed):
    """Smooth value noise with an independent grid for each landscape scale."""
    u, v = x / cell, y / cell
    i, j = np.floor(u).astype(int), np.floor(v).astype(int)
    a, b = ramp(0, 1, u-i), ramp(0, 1, v-j)
    i -= i.min()
    j -= j.min()
    table = np.random.default_rng(seed).uniform(-1, 1, (j.max()+2, i.max()+2))
    return ((1-b)*((1-a)*table[j, i] + a*table[j, i+1])
            + b*((1-a)*table[j+1, i] + a*table[j+1, i+1]))


def spread(mask, steps):
    """Distance in grid cells to a protected feature, capped at steps."""
    d = np.where(mask, 0., float(steps))
    for _ in range(steps):
        pad = np.pad(d, 1, mode='edge')
        for i, j in ((0,1), (1,0), (0,-1), (-1,0), (1,1), (1,-1), (-1,1), (-1,-1)):
            np.minimum(d, pad[1+i:1+i+d.shape[0], 1+j:1+j+d.shape[1]] + np.hypot(i,j), out=d)
    return d


def routes(root, shape):
    # Pool all painted pixels into their nearest height samples, including narrow lanes.
    covered = np.zeros(shape, bool)
    for name in ('Boundary_Roads.png', 'Painted_Routes.png'):
        pixels = grass_pixels(root / name)[::-1]
        j, i = np.nonzero(pixels > .02)
        covered[np.rint(j*(shape[0]-1)/(pixels.shape[0]-1)).astype(int),
                np.rint(i*(shape[1]-1)/(pixels.shape[1]-1)).astype(int)] = True
    return spread(covered, 7)


def channel_distance(x, y, streams, step):
    """Measure to the actual water ribbon, retaining the nearest water elevation."""
    distance = np.full(x.shape, 135.)
    level = np.zeros_like(distance)
    for stream in streams:
        for px, py, pz in stream:
            i, j = round((px-x[0,0])/step), round((y[0,0]-py)/step)
            reach = int(135/step)+1
            area = np.s_[max(j-reach,0):max(j+reach+1,0), max(i-reach,0):max(i+reach+1,0)]
            d = np.hypot(x[area]-px, y[area]-py)
            closer = d < distance[area]
            level[area][closer] = pz
            distance[area][closer] = d[closer]
    return distance, level


def sculpt(grade, streams, records, templates, root):
    x, y, h = grade.coords.transpose(2, 0, 1)
    step = grade.step
    old = h.copy()
    roads = routes(root, h.shape)
    distance, level = channel_distance(x, y, streams, step)
    protected = (h < 2.5) | (h != grade.original)
    for record in records:
        template = templates.get(record['template'])
        if not template or template['entry']['kind'] not in ('house', 'trade', 'church'):
            continue
        matrix = record['matrix']
        px, py, _ = matrix.translation
        sx, sy, _ = matrix.to_scale()
        lo, hi = template['bounds']
        radius = 12 + np.hypot(max(abs(lo[0]),abs(hi[0]))*sx, max(abs(lo[1]),abs(hi[1]))*sy)
        i, j = round((px-x[0,0])/step), round((y[0,0]-py)/step)
        r = int(radius/step)+2
        area = np.s_[max(0,j-r):max(0,j+r+1), max(0,i-r):max(0,i+r+1)]
        protected[area] |= np.hypot(x[area]-px,y[area]-py) < radius

    # Leave worked fields and their walls intact. Rough meadows can still undulate.
    for plot in json.loads((root/'Planting_Exclusions.json').read_text()):
        if not plot['name'].startswith('Field ') or 'rough meadow' in plot['name']:
            continue
        polygon = np.array(plot['polygon'])
        area = np.s_[(y[:,0] > polygon[:,1].min()) & (y[:,0] < polygon[:,1].max()),
                     (x[0] > polygon[:,0].min()) & (x[0] < polygon[:,0].max())]
        index = np.ix_(*area)
        protected[index] |= polygon_interior(x[index], y[index], polygon, 0)
    clear = ramp(0, 5, spread(protected, 5))
    clear *= ramp(1.5, 5, roads) * ramp(7., 14., distance)
    clear *= ramp(0., 35., np.minimum.reduce([x-x.min(), x.max()-x, y-y.min(), y.max()-y]))

    # Fold the uplands at three scales. Lower pastures get much softer hummocks.
    wet = noise(x, y, 94, 71)
    warp = noise(x, y, 53, 42)
    ridge = noise(x+14*warp, y+18*wet, 43, 122)
    hummock = noise(x, y, 16, 308)
    grit = noise(x, y, 8, 93)
    upland = ramp(9, 61, h)
    relief = ((.48+2.6*upland)*wet + (.38+1.18*upland)*ridge
              + (.21+.42*upland)*hummock + (.07+.16*upland)*grit)
    # A broken lip alongside the protected road cells, not along the centreline.
    lip = ramp(1.45, 2.45, roads) * (1-ramp(2.45, 4.1, roads))
    bank = lip * (.16+.54*ramp(-.5,.55, ridge+.6*hummock)) * clear
    change = relief * clear + bank

    # Eastburn cut through the high eastern ridge. Pull the shoulders apart
    # asymmetrically, leaving short resistant bluffs, spurs and side gullies.
    east = ramp(1030, 1170, x) * ramp(470, 610, y) * (1-ramp(1020, 1150, y))
    west = (1-ramp(-540, -400, x)) * ramp(300, 560, y)
    wall = np.maximum(east, .42*west) * (1-ramp(88, 133, distance))
    outcrop = ramp(-.25,.64, ridge + .45*warp)
    run = np.maximum(0, distance-8)
    pitch = .74 + .68*outcrop + .23*wet
    shoulder = run*pitch + (1.8*hummock + .76*grit)*ramp(6, 31, run)
    # Broken limestone beds separated by sloping benches and a gentler foot.
    seam = distance + 6*warp + 2*hummock
    shoulder += (3.8*ramp(21, 28, seam) + 5.4*ramp(41, 49, seam)
                 + 4.7*ramp(66, 72, seam)) * (.55+.45*outcrop)
    cut = np.maximum(0., h - level - shoulder)
    change -= cut * wall * clear * ramp(4., 15., h-level)
    h[:] += change
    grade.mesh.vertices.foreach_set('co', grade.coords.reshape(-1))
    grade.mesh.update()
    return {'samples': int(np.count_nonzero(abs(h-old) > .01)),
            'eastburn_samples': int(np.count_nonzero((east > .5) & (distance < 100) & (abs(h-old) > .1))),
            'min_change': float(change.min()), 'max_change': float(change.max())}
