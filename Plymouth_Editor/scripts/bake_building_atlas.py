"""Bake one building's authored surfaces into a 4096 px albedo atlas.

Run with Blender in the background using the template .blend, followed by
--python this script -- --key TEMPLATE_KEY. Editable source meshes stay intact.
"""
import argparse
import hashlib
import math
from pathlib import Path
import sys

import bpy
import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from editor_common import template_objects

SIZE = 4096
DIRECTORY = HERE.parent / 'Templates/Building_Textures'
UV_NAME = 'Building atlas'


def apply_building_atlas(key, source_hash, parts, directory=DIRECTORY):
    """Attach the baked UVs and shared image to in-memory export meshes."""
    image_path = directory/(key + '.webp')
    uv_path = directory/(key + '.npz')
    if not image_path.is_file() or not uv_path.is_file():
        return False
    with np.load(uv_path) as data:
        counts = [len(part['mesh'].loops) for part in parts]
        if str(data['source_hash']) != source_hash or data['counts'].tolist() != counts:
            print('ATLAS_STALE', key, 'using the template materials until the atlas is rebaked', flush=True)
            return False
        coords = data['uv']
    if coords.shape != (sum(counts), 2):
        raise ValueError('Invalid building UV atlas for ' + key)
    image = bpy.data.images.load(str(image_path), check_existing=True)
    image.pack()
    materials = {}
    offset = 0
    for part, count in zip(parts, counts):
        mesh = part['mesh'].copy()
        part['mesh'] = mesh
        for old_uv in list(mesh.uv_layers):
            mesh.uv_layers.remove(old_uv)
        uv = mesh.uv_layers.new(name=UV_NAME)
        uv.data.foreach_set('uv', coords[offset:offset+count].ravel())
        uv.active_render = True
        offset += count
        for i, base in enumerate(mesh.materials or [None]):
            if base not in materials:
                old_name = base.name if base else 'Unpainted surface'
                material = bpy.data.materials.new(old_name + ' | atlas ' + key)
                material.use_nodes = True
                nodes, links = material.node_tree.nodes, material.node_tree.links
                surface = nodes.get('Principled BSDF')
                original = base.node_tree.nodes.get('Principled BSDF') if base and base.use_nodes else None
                surface.inputs['Roughness'].default_value = original.inputs['Roughness'].default_value if original else 0.78
                texture = nodes.new('ShaderNodeTexImage')
                texture.image = image
                texture.extension = 'EXTEND'
                links.new(texture.outputs['Color'], surface.inputs['Base Color'])
                materials[base] = material
            if i < len(mesh.materials):
                mesh.materials[i] = materials[base]
            else:
                mesh.materials.append(materials[base])
    print('ATLAS_APPLIED', key, len(parts), flush=True)
    return True


def atlas_material(material, detail, atlas):
    copy = material.copy() if material else bpy.data.materials.new('Unpainted surface')
    copy.use_nodes = True
    nodes, links = copy.node_tree.nodes, copy.node_tree.links
    bsdf = next((node for node in nodes if node.type == 'BSDF_PRINCIPLED'), None)
    output = next((node for node in nodes if node.type == 'OUTPUT_MATERIAL' and node.is_active_output), None)
    if not output:
        output = nodes.new('ShaderNodeOutputMaterial')
    emission = nodes.new('ShaderNodeEmission')
    base = bsdf.inputs['Base Color'] if bsdf else None
    if base and base.is_linked:
        links.new(base.links[0].from_socket, emission.inputs['Color'])
    else:
        emission.inputs['Color'].default_value = tuple(base.default_value if base else copy.diffuse_color)
    if material and any(term in material.name.lower() for term in ('plaster', 'lime', 'mortar')):
        texture = nodes.new('ShaderNodeTexImage')
        texture.image = detail
        coordinates = nodes.new('ShaderNodeTexCoord')
        texture.projection = 'BOX'
        texture.projection_blend = 0.22
        links.new(coordinates.outputs['Object'], texture.inputs['Vector'])
        mix = nodes.new('ShaderNodeMixRGB')
        mix.blend_type = 'MULTIPLY'
        mix.inputs[0].default_value = 0.17
        if emission.inputs['Color'].is_linked:
            links.new(emission.inputs['Color'].links[0].from_socket, mix.inputs[1])
        else:
            mix.inputs[1].default_value = emission.inputs['Color'].default_value
        links.new(texture.outputs['Color'], mix.inputs[2])
        links.new(mix.outputs['Color'], emission.inputs['Color'])
    for node in nodes:
        if node.type == 'UVMAP':
            node.uv_map = 'Authored'
    links.new(emission.outputs['Emission'], output.inputs['Surface'])
    target = nodes.new('ShaderNodeTexImage')
    target.image = atlas
    nodes.active = target
    return copy


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--key', required=True)
    parser.add_argument('--threads', default=4, type=int)
    args = parser.parse_args(sys.argv[sys.argv.index('--')+1:])
    DIRECTORY.mkdir(parents=True, exist_ok=True)
    root = next(obj for obj in bpy.context.scene.objects if obj.get('editor_asset_key') == args.key)
    collection = root.users_collection[0]
    bpy.context.view_layer.update()
    graph = bpy.context.evaluated_depsgraph_get()
    vertices, faces, material_indices, source_uvs = [], [], [], []
    material_slots, materials, part_loops = {}, [], []
    detail = bpy.data.images.load(str(DIRECTORY/'Lime_Plaster_Detail.webp'), check_existing=True)
    atlas = bpy.data.images.new(args.key + ' | Albedo', width=SIZE, height=SIZE, alpha=False)
    for source in template_objects(collection):
        if source.hide_render or source.get('editor_exclude'):
            continue
        obj = source.evaluated_get(graph)
        mesh = bpy.data.meshes.new_from_object(obj, preserve_all_data_layers=True, depsgraph=graph)
        offset = len(vertices)
        vertices.extend(obj.matrix_world @ vertex.co for vertex in mesh.vertices)
        uv = mesh.uv_layers.active
        face_materials = list(mesh.materials)
        for polygon in mesh.polygons:
            faces.append(tuple(offset + i for i in polygon.vertices))
            material = face_materials[polygon.material_index] if face_materials else None
            if material not in material_slots:
                material_slots[material] = len(materials)
                materials.append(atlas_material(material, detail, atlas))
            material_indices.append(material_slots[material])
            source_uvs.extend(tuple(uv.data[i].uv) if uv else (0.0, 0.0) for i in polygon.loop_indices)
        part_loops.append(len(mesh.loops))
        bpy.data.meshes.remove(mesh)

    mesh = bpy.data.meshes.new('Bake mesh')
    mesh.from_pydata(vertices, [], faces)
    mesh.update()
    for material in materials:
        mesh.materials.append(material)
    mesh.polygons.foreach_set('material_index', np.array(material_indices, dtype=np.int32))
    mesh.uv_layers.new(name='Authored').data.foreach_set('uv', np.asarray(source_uvs, np.float32).ravel())
    mesh.uv_layers.new(name=UV_NAME)
    mesh.uv_layers.active_index = 1
    mesh.uv_layers[0].active_render = True
    scene = bpy.data.scenes.new('Albedo bake')
    bpy.context.window.scene = scene
    proxy = bpy.data.objects.new('Bake building', mesh)
    scene.collection.objects.link(proxy)
    bpy.context.view_layer.objects.active = proxy
    proxy.select_set(True)
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.smart_project(angle_limit=math.radians(67), island_margin=0.0011,
                             margin_method='FRACTION', area_weight=0.25)
    bpy.ops.object.mode_set(mode='OBJECT')
    print('ATLAS_UV_READY', args.key, len(faces), flush=True)
    scene.render.engine = 'CYCLES'
    scene.render.threads_mode = 'FIXED'
    scene.render.threads = args.threads
    scene.cycles.samples = 1
    bpy.ops.object.bake(type='EMIT', uv_layer=UV_NAME, margin=5, margin_type='EXTEND')
    scene.render.image_settings.file_format = 'WEBP'
    scene.render.image_settings.quality = 80
    scene.view_settings.view_transform = 'Standard'
    atlas.save_render(str(DIRECTORY/(args.key + '.webp')), scene=scene)
    coords = np.empty(len(mesh.loops)*2, dtype=np.float32)
    mesh.uv_layers[UV_NAME].data.foreach_get('uv', coords)
    assert np.all(np.isfinite(coords)) and coords.min() >= 0 and coords.max() <= 1
    digest = hashlib.sha256(Path(bpy.data.filepath).read_bytes()).hexdigest()
    np.savez_compressed(DIRECTORY/(args.key + '.npz'), uv=coords.reshape(-1, 2),
                        counts=np.asarray(part_loops), source_hash=digest)
    print('ATLAS_DONE', args.key, SIZE, SIZE, flush=True)


if __name__ == '__main__':
    main()
