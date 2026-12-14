"""Terrain-seated limestone beds and Westbrook shingle, in Blender metres."""
import math
import random


def block(vertices, faces, colours, rng, ground, x, y, bearing, length, width, rise, waterline=None):
    """Split bedding planes with chipped corners, a recessed foot and a bevelled crown."""
    base = len(vertices)
    c, s = math.cos(bearing), math.sin(bearing)
    level = ground(x, y)
    if waterline is not None:
        level = max(level, waterline)
    tint = rng.uniform(.15, .95)
    tilt = rng.uniform(-.23, .23)
    # Each ring shares the fracture lines of the rings above and below it.
    outline = [(-1, -.52), (-.63, -1), (.43, -1), (1, -.62),
               (1, .36), (.59, 1), (-.52, 1), (-1, .55)]
    outline = [(u*rng.uniform(.79, 1.08), v*rng.uniform(.79, 1.08),
                rng.uniform(-.07, .07)) for u, v in outline]
    for ring, (scale, z) in enumerate(((.92, 0), (1., .69), (rng.uniform(.62, .86), 1.))):
        for u, v, chip in outline:
            a = (u*scale + z*.08)*length
            b = (v*scale - z*.10)*width
            px, py = x + c*a - s*b, y + s*a + c*b
            bed = ground(px, py)
            if ring:
                pz = level + rise*(z + tilt*u + chip) + .32*(bed-level)
            else:
                pz = min(bed, level + .32*(bed-level)) - .26*rise - .14
            vertices.append((px, py, pz))
            # The existing bank profile is greyscale. Blue above green marks rock.
            wet = 0 if waterline is None else .42*min(1., max(0., (waterline+.41-pz)/.44))
            colours.append((tint, wet, 1., 1.))
    for i in range(8):
        j = (i+1) % 8
        for k in (base, base+8):
            faces.extend(((k+i, k+j, k+j+8), (k+i, k+j+8, k+i+8)))
    for i in range(1, 7):
        faces.extend(((base, base+i+1, base+i), (base+16, base+16+i, base+17+i)))


def cleft(x, y, ground):
    """Run outcrops along contours. Drop fragments towards the foot of each scarp."""
    rng = random.Random(round(x*10)*7919 + round(y*10))
    vertices, faces, colours = [], [], []
    gx = ground(x+3, y)-ground(x-3, y)
    gy = ground(x, y+3)-ground(x, y-3)
    angle = math.atan2(gy, gx) - math.pi/2 + rng.uniform(-.18, .18)
    c, s = math.cos(angle), math.sin(angle)
    steep = min(1., math.hypot(gx, gy)/5.)
    length = rng.uniform(1.5, 3.8) + 1.8*steep
    rise = rng.uniform(.62, 1.55) + steep*1.1
    width = rng.uniform(.95, 1.65) + steep*.56
    def bed(a, b, l, w, h, twist):
        block(vertices, faces, colours, rng, ground, x+c*a-s*b, y+s*a+c*b,
              angle+twist, l, w, h)

    bed(0, 0, length, width, rise, 0)
    bed(length*rng.uniform(-.7, .7), -.94*width,
        .78*length, .66*width, .57*rise, rng.uniform(-.21, .21))
    if steep > .48:
        bed(rng.choice((-1, 1))*length, .54*width, .57*length,
            .84*width, .83*rise, rng.uniform(-.29, .29))
    for _ in range(rng.randint(3, 7)):
        size = rng.uniform(.19, .73)
        bed(rng.uniform(-1.42, 1.42)*length, -rng.uniform(1.38, 2.45)*width,
            size, size*rng.uniform(.48, .89), size*rng.uniform(.45, .97), rng.uniform(-1, 1))
    return vertices, faces, colours


def westbrook(vertices, faces, colours, side, start, ground):
    """Build out intermittent gravel bars from the fitted bank, retaining the ford."""
    rng = random.Random(2517 + start*11 + side)
    for row in range(rng.randrange(2, 7), len(vertices)//5-1, rng.randint(6, 11)):
        x, y, z = vertices[row*5+2]
        if not (365 < y < 616) or 458 < y < 493 or rng.random() < .25:
            continue
        ox, oy, _ = vertices[row*5+4]
        angle = math.atan2(oy-y, ox-x) - math.pi/2
        c, s = math.cos(angle), math.sin(angle)
        for j in range(rng.randint(5, 10)):
            a = rng.uniform(-2.65, 2.65)
            b = rng.uniform(.56, 1.28) if j == 0 else rng.uniform(-.18, 1.55)
            size = rng.uniform(.63, 1.25) if j == 0 else rng.uniform(.12, .48)
            block(vertices, faces, colours, rng, ground, x+c*a-s*b, y+s*a+c*b,
                  angle+rng.uniform(-.65, .65), size, size*.63, size*rng.uniform(.46, .81), z-.13)
