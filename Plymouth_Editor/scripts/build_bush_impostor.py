"""Bake the three exported understorey meshes into one transparent shrub atlas."""

import math
from pathlib import Path

import bpy
from mathutils import Vector


terrain_assets = Path(__file__).resolve().parents[2] / "assets" / "terrain"
bpy.ops.import_scene.gltf(filepath=str(terrain_assets / "Woodland_Cover.glb"))
source_meshes = [bpy.data.meshes.get(f"Understorey leaves {variant}") for variant in range(1, 4)]
if any(mesh is None for mesh in source_meshes):
    raise RuntimeError("Woodland_Cover.glb must contain all three understorey variants")

scene = bpy.data.scenes.new("Bush impostor atlas")
bpy.context.window.scene = scene
for column, mesh in enumerate(source_meshes):
    shrub = bpy.data.objects.new(mesh.name, mesh)
    scene.collection.objects.link(shrub)
    points = [vertex.co for vertex in mesh.vertices]
    left, right = min(p.x for p in points), max(p.x for p in points)
    bottom, top = min(p.z for p in points), max(p.z for p in points)
    shrub.scale = (.88 / (right - left), .88 / (right - left), .88 / (top - bottom))
    shrub.location = (column - 1 - (left + right) * .5 * shrub.scale.x, 0,
                      .06 - bottom * shrub.scale.z)

camera = bpy.data.objects.new("Shrub atlas camera", bpy.data.cameras.new("Shrub atlas camera"))
scene.collection.objects.link(camera)
camera.location = (0, -6, .5)
camera.rotation_euler = Vector((0, 1, 0)).to_track_quat("-Z", "Y").to_euler()
camera.data.type = "ORTHO"
camera.data.ortho_scale = 3
scene.camera = camera

sun = bpy.data.objects.new("Shrub daylight", bpy.data.lights.new("Shrub daylight", "SUN"))
scene.collection.objects.link(sun)
sun.data.energy = 2.1
sun.rotation_euler = (math.radians(28), math.radians(-24), math.radians(-18))
scene.world = bpy.data.worlds.new("Shrub ambient")
scene.world.use_nodes = True
background = scene.world.node_tree.nodes.get("Background")
background.inputs[0].default_value = (.40, .44, .49, 1)
background.inputs[1].default_value = .8

scene.render.engine = "CYCLES"
scene.cycles.samples = 16
scene.cycles.use_denoising = True
scene.render.film_transparent = True
scene.render.resolution_x = 768
scene.render.resolution_y = 256
scene.render.resolution_percentage = 100
scene.render.image_settings.file_format = "WEBP"
scene.render.image_settings.color_mode = "RGBA"
scene.render.image_settings.quality = 85
scene.view_settings.view_transform = "Standard"
scene.render.filepath = str(terrain_assets / "Bush_Impostors.webp")
bpy.ops.render.render(write_still=True)
