"""Reuse the woodland hazel sapling for field boundary modules."""

from pathlib import Path
from random import Random
from zlib import crc32

import bpy

from build_woodland_cover import make_young_hazel
from boundary_height import WallCrests, target_top


ATLAS = Path(__file__).resolve().parents[1] / 'Templates' / 'Shrubs' / 'Hazel_Branch.png'
MATERIAL = 'Tree leaves | Field boundary sapling'


def mesh_bounds(mesh):
    return tuple(tuple(extreme(v.co[axis] for v in mesh.vertices) for axis in range(3))
                 for extreme in (min, max))


def planning_matrix(marker):
    matrix = marker.matrix_world.copy()
    if 'editor_sapling_plan_scale' in marker:
        matrix[2][2] = marker['editor_sapling_plan_scale']
        matrix[2][3] = marker['editor_sapling_plan_z']
    return matrix


def raise_boundary_saplings(objects, remember_plan=False):
    walls = WallCrests((obj.matrix_world @ vertex.co for obj in objects
                       if obj.type == 'MESH' and obj.get('editor_boundary_spans') and not obj.hide_render
                       for vertex in obj.data.vertices))
    minimum = float('inf')
    maximum = 0.0
    count = 0
    for obj in objects:
        if obj.type != 'MESH' or not obj.data.get('field_boundary_sapling'):
            continue
        name = obj.get('editor_field_hedge_name', obj.name)
        matrix = planning_matrix(obj) if remember_plan else obj.matrix_world.copy()
        low, high = min(v[2] for v in obj.bound_box), max(v[2] for v in obj.bound_box)
        if not low < high or matrix[2][2] <= 0:
            continue
        if remember_plan:
            obj['editor_sapling_plan_scale'] = matrix[2][2]
            obj['editor_sapling_plan_z'] = matrix[2][3]
        base = matrix[2][3] + low * matrix[2][2]
        top = max(base + (high - low) * matrix[2][2],
                  target_top(name, base, walls.near(matrix[0][3], matrix[1][3])))
        matrix[2][2] = (top - base) / (high - low)
        matrix[2][3] = base - low * matrix[2][2]
        obj.matrix_world = matrix
        height = top - base
        minimum = min(minimum, height)
        maximum = max(maximum, height)
        count += 1
    if count:
        print(f'BOUNDARY_SAPLING_HEIGHT {count} sections, {minimum:.2f}–{maximum:.2f} m', flush=True)


def sapling_material():
    material = bpy.data.materials.get(MATERIAL)
    if material is not None:
        return material
    atlas = bpy.data.images.load(str(ATLAS), check_existing=True)
    if not atlas.packed_file:
        atlas.pack()
    material = bpy.data.materials.new(MATERIAL)
    material.use_nodes = True
    material.use_backface_culling = False
    tree = material.node_tree
    texture = tree.nodes.new('ShaderNodeTexImage')
    texture.image = atlas
    texture.extension = 'EXTEND'
    cutout = tree.nodes.new('ShaderNodeMath')
    cutout.operation = 'GREATER_THAN'
    cutout.inputs[1].default_value = .32
    bsdf = tree.nodes.get('Principled BSDF')
    tree.links.new(texture.outputs['Color'], bsdf.inputs['Base Color'])
    tree.links.new(texture.outputs['Alpha'], cutout.inputs[0])
    tree.links.new(cutout.outputs[0], bsdf.inputs['Alpha'])
    return material


class BoundarySaplings:
    def __init__(self):
        self.fitted = {}
        self.bounds = {}

    def fit(self, source):
        if source.get('field_boundary_sapling'):
            return source
        if source not in self.bounds:
            self.bounds[source] = mesh_bounds(source)
        return self.fit_bounds(source.name, *self.bounds[source])

    def fit_bounds(self, source_name, low, high):
        variant = source_name.partition('.')[0]
        key = variant, low, high
        if key not in self.fitted:
            seed = crc32(variant.encode('utf-8'))
            mesh = make_young_hazel(f'Field boundary sapling | {source_name}', sapling_material(), Random(seed))
            source_low, source_high = mesh_bounds(mesh)
            for vertex in mesh.vertices:
                for axis in range(3):
                    fraction = (vertex.co[axis] - source_low[axis]) / (source_high[axis] - source_low[axis])
                    vertex.co[axis] = low[axis] + (high[axis] - low[axis]) * fraction
            mesh['field_boundary_sapling'] = True
            mesh['field_boundary_source'] = source_name
            mesh.update()
            self.fitted[key] = mesh
        return self.fitted[key]
