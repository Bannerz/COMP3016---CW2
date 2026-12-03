"""Compact, repeatable colour tiles for the cottage and construction material trial."""
import math

import bpy
import numpy as np


# sRGB swatches. Mortar and stone share the same fine texture pattern at different values.
SWATCHES = {
    'Weathered oak': ((103, 76, 58), 'grain'),
    'Fresh oak': ((178, 137, 89), 'grain'),
    'Limewash': ((206, 188, 150), 'mineral'),
    'Lime joints': ((159, 151, 127), 'mineral'),
    'Cool rubble': ((132, 134, 125), 'mineral'),
    'Blue slate': ((84, 96, 103), 'mineral'),
}


def tile(kind, size):
    """Band-limited tile with matching edges. Grain runs along the authored V axis."""
    u = np.arange(size, dtype=np.float32)[None, :] / size * math.tau
    v = np.arange(size, dtype=np.float32)[:, None] / size * math.tau
    if kind == 'grain':
        wave = 0.48 * np.sin(v) + 0.23 * np.sin(3 * v + 1.4)
        return (0.047 * np.sin(9 * u + wave)
                + 0.030 * np.sin(27 * u + 0.9 * np.sin(2 * v))
                + 0.022 * np.sin(56 * u + np.sin(3 * v + u))
                + 0.022 * np.sin(2 * u - v))
    return (0.035 * np.sin(2 * u + 3 * v)
            + 0.024 * np.sin(5 * u - 4 * v + 1.2)
            + 0.015 * np.sin(11 * u + 8 * v)
            + 0.009 * np.sin(29 * u - 23 * v))


def material_for(swatch):
    name = 'Plymouth palette | ' + swatch
    existing = bpy.data.materials.get(name)
    if existing:
        return existing
    colour, kind = SWATCHES[swatch]
    size = 512 if kind == 'grain' else 256
    variation = (1 + tile(kind, size))[:, :, None]
    pixels = np.ones((size, size, 4), dtype=np.float32)
    pixels[:, :, :3] = np.clip(np.array(colour, dtype=np.float32) / 255 * variation, 0, 1)
    image = bpy.data.images.new(name, width=size, height=size, alpha=False)
    image.pixels.foreach_set(pixels.ravel())
    image.pack()
    material = bpy.data.materials.new(name)
    material.use_nodes = True
    nodes = material.node_tree.nodes
    surface = nodes.get('Principled BSDF')
    surface.inputs['Roughness'].default_value = 0.84
    texture = nodes.new('ShaderNodeTexImage')
    texture.image = image
    material.node_tree.links.new(texture.outputs['Color'], surface.inputs['Base Color'])
    return material


def swatch_for(name, palette):
    name = name.lower()
    if any(term in name for term in ('charred', 'soot', 'iron', 'glass', 'candle')):
        return None
    if name.startswith(('oak', 'boards')):
        return 'Fresh oak' if palette == 'construction' else 'Weathered oak'
    if name.startswith('lime'):
        return 'Limewash'
    if name.startswith('mortar'):
        return 'Lime joints'
    if name.startswith('stone'):
        return 'Cool rubble'
    if name.startswith('slate'):
        return 'Blue slate'
    return None


def apply_building_palette(parts, palette):
    if not palette:
        return
    for part in parts:
        source = part['mesh']
        if not source.uv_layers.active:
            continue
        swatches = [swatch_for(material.name, palette) if material else None for material in source.materials]
        if not any(swatches):
            continue
        mesh = source.copy()
        part['mesh'] = mesh
        for i, swatch in enumerate(swatches):
            if swatch:
                mesh.materials[i] = material_for(swatch)
