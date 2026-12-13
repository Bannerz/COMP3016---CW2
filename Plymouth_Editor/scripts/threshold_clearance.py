"""Keep the game heightfield clear of the outer edge of each door landing."""


def clear_thresholds(heights, doors, west, north, step):
    # Blender can triangulate a non-planar quad on either diagonal. PhysX
    # and basic.vert always join the east and south corners of the cell.
    cuts = {}
    rows, cols = heights.shape
    for door in doors:
        x, _, z = door['outside']
        dx, _, dz = door['outward']
        floor = door['floor']
        for side in (0., -.27, .27):
            u = (x - west + side*dz) / step
            v = (z - north - side*dx) / step
            if not (0 <= u < cols-1 and 0 <= v < rows-1):
                continue
            i, j = int(u), int(v)
            a, b = u-i, v-j
            if a+b <= 1:
                samples = [(j,i,1-a-b), (j,i+1,a), (j+1,i,b)]
            else:
                samples = [(j+1,i+1,a+b-1), (j,i+1,1-b), (j+1,i,1-a)]
            error = sum(float(heights[r,c])*w for r,c,w in samples) - floor
            if error <= .06:
                continue
            # Cut the uphill corner only. Combine requests before changing
            # the grid so paired doors and neighbouring landings agree.
            r,c,w = max(samples, key=lambda s: (float(heights[s[0],s[1]])-floor)*s[2])
            cut = min(float(heights[r,c])-floor+.02, (error+.02)/w)
            cuts[r,c] = max(cuts.get((r,c), 0.), cut)
    for (r,c),cut in cuts.items():
        heights[r,c] -= cut
    return len(cuts)


def fit_landings(terrain, owners, deck):
    from door_metadata import build_door_manifest
    doors = build_door_manifest([o for o,_,_,_ in owners])
    h = terrain.heights
    count = clear_thresholds(h, doors, terrain.min_x, -terrain.max_y, terrain.step)
    if count:
        terrain.mesh.vertices.foreach_set('co', terrain.coords.reshape(-1))
        terrain.mesh.update()
    print('THRESHOLD_CLEARANCE', count, flush=True)

    def surface(x, y):
        u = (x-terrain.min_x)/terrain.step
        v = (terrain.max_y-y)/terrain.step
        if not (0 <= u < h.shape[1]-1 and 0 <= v < h.shape[0]-1):
            return terrain.height(x,y)
        i,j = int(u),int(v)
        a,b = u-i,v-j
        if a+b <= 1:
            z = (1-a-b)*h[j,i] + a*h[j,i+1] + b*h[j+1,i]
        else:
            z = (a+b-1)*h[j+1,i+1] + (1-b)*h[j,i+1] + (1-a)*h[j+1,i]
        quay = deck(x,y)
        return float(z) if quay is None else max(quay,float(z))
    return surface
