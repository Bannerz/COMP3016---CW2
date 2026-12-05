"""Seed wildflower colonies and clumps of grass around exposed tree roots."""

from collections import Counter, defaultdict
import json
import math
import random

from mathutils import Vector

from landscape_polish import mask_sampler, plant, planting_exclusions


FLOWERS = (
    'Detail_Wildflower_patch_shared_0',
    'Detail_Wildflower_patch_shared_1',
    'Detail_Wildflower_patch_shared_2',
    'Detail_Wildflower_patch_shared_3',
    'Coast_Flower_Thrift',
)
ROOT_GRASSES = ('Detail_Grass_patch_shared_0', 'Detail_Grass_patch_shared_1',
                'Detail_Grass_patch_shared_3', 'Coast_Grass_Seedheads')


def plant_root_cover(records, templates, terrain, sites, suitable, cell, occupied):
    grasses = [key for key in ROOT_GRASSES if key in templates]
    flowers = [key for key in (FLOWERS[0],FLOWERS[1],FLOWERS[3]) if key in templates]
    counts = {'trees':0, 'grass_clumps':0, 'flower_patches':0}
    if not grasses:
        return counts
    rng = random.Random(134927)
    for tree, centre in sites:
        template = templates[tree['template']]
        scale = tree['matrix'].to_scale()
        trunk = float(template['root_props'].get('trunk_radius',.2))*max(scale.x,scale.y)
        # A larger trunk is more likely to have visible roots worth covering.
        if rng.random() > min(.40, .085 + .23*trunk):
            continue
        x,y = centre
        downhill = Vector((terrain.height(x-1,y)-terrain.height(x+1,y),
                           terrain.height(x,y-1)-terrain.height(x,y+1)))
        angle = (math.atan2(downhill.y,downhill.x) + rng.uniform(-.65,.65)
                 if downhill.length>.09 else rng.uniform(0,math.tau))
        radius = max(.58,min(1.55,trunk+.28))
        clumps = 0
        for offset in (-1.23,-.06,1.06):
            bearing = angle+offset+rng.uniform(-.18,.18)
            p = centre + Vector((math.cos(bearing),math.sin(bearing)))*radius*rng.uniform(.94,1.24)
            if not suitable(p,centre,.14):
                continue
            wide = rng.uniform(.55,.88)
            plant(records,terrain,rng.choice(grasses),'Tree-root grass',p,
                  (wide,wide,rng.uniform(.84,1.18)),rng.uniform(0,math.tau),sink=.075)
            occupied[cell(p)].append((p,.64))
            clumps+=1
        if not clumps:
            continue
        counts['trees']+=1
        counts['grass_clumps']+=clumps
        if flowers and rng.random()<.58:
            # Dot a flower patch at the end of the grass instead of circling every trunk.
            for side in (-1,1):
                bearing = angle + side*rng.uniform(1.27,1.72)
                p = centre + Vector((math.cos(bearing),math.sin(bearing)))*(radius+.70)
                if not suitable(p,centre,.17):
                    continue
                size = rng.uniform(.77,1.08)
                plant(records,terrain,rng.choice(flowers),'Tree-root wildflowers',p,
                      (size,size,size),rng.uniform(0,math.tau),sink=.045)
                occupied[cell(p)].append((p,.76))
                counts['flower_patches']+=1
                break
    return counts


def plant_wildflowers(records, templates, terrain, layout, streams, grass, roads, approaches,
                      hedge_report, exclusions_path):
    available = set(FLOWERS) & templates.keys()
    if not available and not any(key in templates for key in ROOT_GRASSES):
        return {},{}
    definitions = json.loads(exclusions_path.read_text(encoding='utf-8'))
    buildings = [r['matrix'].translation.xy for r in records
                 if templates[r['template']]['entry']['kind'] in ('house','church','trade')]
    excluded = planting_exclusions(definitions, buildings, streams, layout,
                                   field_margin=0, building_margin=7, stream_margin=2)
    density = mask_sampler(terrain, grass)
    original_road = mask_sampler(terrain, roads)
    approach = mask_sampler(terrain, approaches)
    rng = random.Random(52130)
    grid = 8
    occupied = defaultdict(list)
    trees = defaultdict(list)
    tree_sites = []

    def cell(p):
        return math.floor(p.x/grid), math.floor(p.y/grid)

    def neighbours(bins, p, reach=1):
        x,y=cell(p)
        for i in range(x-reach,x+reach+1):
            for j in range(y-reach,y+reach+1):
                yield from bins[i,j]

    for record in records:
        key=record['template']
        p=record['matrix'].translation.xy
        if templates[key]['entry']['kind']=='tree':
            trees[cell(p)].append(p)
            tree_sites.append((record,p))
            occupied[cell(p)].append((p,1.30))
        elif key in available or key.startswith('Shrub_'):
            occupied[cell(p)].append((p,1.45 if key in available else 1.70))
    for section in hedge_report['placements']:
        lo,hi=section['bounds']
        p=Vector(((lo[0]+hi[0])*.5,(lo[1]+hi[1])*.5))
        occupied[cell(p)].append((p,1.36))

    def suitable(p,host_tree=None,minimum_density=.23):
        if max(abs(p.x),abs(p.y))>=1420 or excluded(p):
            return False
        if density(p)<minimum_density or max(original_road(p,1.1),approach(p,1.1))>.08:
            return False
        if any(other is not host_tree and (other-p).length_squared<radius*radius
               for other,radius in neighbours(occupied,p)):
            return False
        z=terrain.height(*p)
        return z>=1.8 and all(abs(terrain.height(p.x+dx,p.y+dy)-z)<.43
                             for dx,dy in ((1.3,0),(-1.3,0),(0,1.3),(0,-1.3)))

    def species(p):
        if terrain.height(*p)<8.0 and any(terrain.height(p.x+dx,p.y+dy)<.6
                                         for dx,dy in ((22,0),(-22,0),(0,22),(0,-22))):
            return (FLOWERS[4],FLOWERS[4],FLOWERS[0])
        wooded=any((tree-p).length_squared<16**2 for tree in neighbours(trees,p,2))
        if wooded:
            return (FLOWERS[3],FLOWERS[0],FLOWERS[1])
        sunny=math.sin(p.x/101)+math.cos(p.y/83)
        return (FLOWERS[0],FLOWERS[1],FLOWERS[2] if sunny>.3 else FLOWERS[0])

    counts=Counter()
    def colony(centre, tries, radius, label):
        choices = [key for key in species(centre) if key in available]
        if not choices:
            return
        dominant = rng.choice(choices)
        for _ in range(tries):
            p=centre+Vector((rng.uniform(-radius,radius),rng.uniform(-radius,radius)))
            if not suitable(p):
                continue
            key=dominant if rng.random()<.78 else rng.choice(choices)
            size=rng.uniform(.82,1.34)
            plant(records,terrain,key,label,p,(size,size,size),rng.uniform(0,math.tau),sink=.04)
            occupied[cell(p)].append((p,1.18))
            counts[key]+=1

    for y in range(-1400,1400,36):
        for x in range(-1400,1400,36):
            patch=math.sin(x/62+math.cos(y/93))+.75*math.sin(y/75)
            if rng.random()>.51+.17*patch:
                continue
            centre=Vector((x+rng.uniform(3,33),y+rng.uniform(3,33)))
            colony(centre,7 if patch<.5 else 12,6.,'Countryside wildflowers')

    for lane in sorted(layout.objects,key=lambda ob:ob.name):
        if not lane.get('editor_field_lane') or not lane.get('editor_enabled',True):
            continue
        spline,=lane.data.splines
        points=[(lane.matrix_world@Vector(point.co[:3])).xy for point in spline.points]
        station=rng.uniform(8,22)
        for a,b in zip(points,points[1:]):
            length=(b-a).length
            if length<.01:
                continue
            tangent=(b-a)/length
            offset=Vector((-tangent.y,tangent.x))
            while station<length:
                side=rng.choice((-1,1))
                colony(a+tangent*station+offset*side*rng.uniform(2.8,4.5),5,1.65,'Field lane wildflowers')
                station+=rng.uniform(23,44)
            station-=length
    cover = plant_root_cover(records,templates,terrain,tree_sites,suitable,cell,occupied)
    return dict(counts),cover
