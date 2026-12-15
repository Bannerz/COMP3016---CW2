"""Bake a transparent distant forest card from the project's authored English oak."""

import math
import sys
from pathlib import Path

import bpy
from mathutils import Matrix, Vector


scene = bpy.context.scene
sources = [(obj, obj.matrix_world.copy()) for obj in scene.objects
           if obj.type == "MESH" and not obj.hide_render]
if not sources:
    raise RuntimeError("Open the English oak template before baking the forest card")

def bounds(objects):
    return [obj.matrix_world @ Vector(corner) for obj in objects for corner in obj.bound_box]

corners = bounds(obj for obj, _ in sources)
base = min(p.z for p in corners)
height = max(p.z for p in corners) - base
width = max(p.x for p in corners) - min(p.x for p in corners)
trees = [obj for obj, _ in sources]
for shift, scale, rotation in [(-0.62, 0.77, 1.26), (0.62, 0.86, 2.66), (0.27, 0.67, -1.18)]:
    transform = (Matrix.Translation((width * shift, width * 0.22, base))
                 @ Matrix.Rotation(rotation, 4, 'Z') @ Matrix.Scale(scale, 4)
                 @ Matrix.Translation((0, 0, -base)))
    for source, matrix in sources:
        obj = source.copy()
        scene.collection.objects.link(obj)
        obj.parent = None
        obj.matrix_world = transform @ matrix
        trees.append(obj)
bpy.context.view_layer.update()

corners = bounds(trees)
left, right = min(p.x for p in corners), max(p.x for p in corners)
centre = (left + right) * 0.5
camera = bpy.data.objects.new("Forest camera", bpy.data.cameras.new("Forest camera"))
scene.collection.objects.link(camera)
camera.location = (centre, -height * 6.0, base + height * 0.50)
camera.rotation_euler = Vector((0, 1, 0)).to_track_quat('-Z', 'Y').to_euler()
camera.data.type = 'ORTHO'
camera.data.ortho_scale = max((right - left) * 1.07, height * 1.12 * 512 / 384)
scene.camera = camera
sun = bpy.data.objects.new("Forest daylight", bpy.data.lights.new("Forest daylight", 'SUN'))
scene.collection.objects.link(sun)
sun.data.energy = 2.3
sun.rotation_euler = (math.radians(29), math.radians(-26), math.radians(-30))

scene.world = bpy.data.worlds.new("Forest ambient")
scene.world.use_nodes = True
background = scene.world.node_tree.nodes.get("Background")
background.inputs[0].default_value = (0.32, 0.40, 0.49, 1.0)
background.inputs[1].default_value = 0.7
scene.render.engine = 'CYCLES'
scene.cycles.samples = 12
scene.cycles.use_denoising = True
scene.render.film_transparent = True
scene.render.resolution_x = 512
scene.render.resolution_y = math.ceil(512 * height * 1.08 / camera.data.ortho_scale)
scene.render.resolution_percentage = 100
scene.render.image_settings.file_format = 'WEBP'
scene.render.image_settings.color_mode = 'RGBA'
scene.render.image_settings.quality = 85
scene.view_settings.view_transform = 'Standard'
default = Path(__file__).resolve().parents[2] / 'assets/terrain/Forest_Impostor.webp'
args = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
scene.render.filepath = str(Path(args[0]).resolve() if args else default)
bpy.ops.render.render(write_still=True)
