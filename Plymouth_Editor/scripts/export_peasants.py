"""Export the textured peasant rigs with a looping standing idle."""

from math import radians, sin, tau
from pathlib import Path
import sys

import bpy
from mathutils import Quaternion, Vector


PEOPLE = Path(__file__).resolve().parents[2] / "assets" / "people"


def aim_bone(rig, name, direction):
    bone = rig.pose.bones[name]
    direction = rig.matrix_world.inverted().to_3x3() @ Vector(direction)
    rotation = (bone.tail - bone.head).rotation_difference(direction)
    posed = rotation.to_matrix().to_4x4() @ bone.matrix
    posed.translation = bone.head
    bone.matrix = posed
    bpy.context.view_layer.update()


def animate_idle(rig, number):
    scene = bpy.context.scene
    scene.render.fps = 24
    scene.frame_start = 0
    scene.frame_end = 192
    # Turn the head briefly, then settle again. The endpoints share the same pose.
    look = (0, 0, 0, 15, 17, 4, -9, -3, 0)
    nodes = {
        "Spine_01": ((0, 1, 0), 1.1),
        "Spine_02": ((1, 0, 0), 1.8),
        "Spine_03": ((0, 1, 0), 1.5),
        "Neck_01": ((1, 0, 0), 0.8),
        "Head": ((0, 0, 1), 0),
        "Upperarm_L": ((0, 1, 0), 1.3),
        "Upperarm_R": ((0, 1, 0), -1.2),
        "Lowerarm_L": ((1, 0, 0), 2.2),
        "Lowerarm_R": ((1, 0, 0), 1.7),
    }
    neutral = {}
    inverse_rig = rig.matrix_world.inverted().to_3x3()
    for name, (axis, _) in nodes.items():
        bone = rig.pose.bones[name]
        basis = bone.matrix_basis.to_quaternion()
        local_axis = (bone.matrix.to_quaternion().inverted() @ (inverse_rig @ Vector(axis))).normalized()
        neutral[name] = basis, local_axis
        bone.rotation_mode = "QUATERNION"

    for beat, head_turn in enumerate(look):
        breath = sin(tau * (beat % 4) / 4)
        sway = sin(tau * (beat % 8) / 8)
        for name, (_, amplitude) in nodes.items():
            basis, axis = neutral[name]
            signal = sway if name in {"Spine_01", "Spine_03"} else breath
            angle = head_turn * (1 if number % 2 else -1) if name == "Head" else signal * amplitude
            bone = rig.pose.bones[name]
            bone.rotation_quaternion = basis @ Quaternion(axis, radians(angle))
            bone.keyframe_insert("rotation_quaternion", frame=scene.frame_start + beat * 24, group=name)
    rig.animation_data.action.name = "Standing Idle"
    scene.frame_set(scene.frame_start)


def export_peasant(number, output):
    name = f"peasant_{number}"
    source = PEOPLE / "fbx" / "unral_better_export" / f"{name}.fbx"
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=str(source))
    mesh = next(obj for obj in bpy.context.scene.objects if obj.type == "MESH")
    rig = next(obj for obj in bpy.context.scene.objects if obj.type == "ARMATURE")

    for side, sign in (("L", 1), ("R", -1)):
        # The models face -Y in Blender. Angle the forearms slightly forward.
        aim_bone(rig, f"Upperarm_{side}", (0.19 * sign, 0.04, -1.0))
        forward = -0.42 if (number % 2 == 0 and side == "L") else -0.15
        aim_bone(rig, f"Lowerarm_{side}", (0.03 * sign, forward, -1.0))

    posed = mesh.evaluated_get(bpy.context.evaluated_depsgraph_get())
    sole = min((posed.matrix_world @ vertex.co).z for vertex in posed.data.vertices)
    # Shift the imported top-level objects together, preserving the mesh bind pose.
    for obj in bpy.context.scene.objects:
        if not obj.parent:
            obj.location.z -= sole
    bpy.context.view_layer.update()
    animate_idle(rig, number)
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    mesh.select_set(True)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.export_scene.gltf(filepath=str(output / f"{name}.glb"), export_format="GLB",
                              use_selection=True, export_animations=True, export_skins=True,
                              export_frame_step=2)


if __name__ == "__main__":
    output = Path(sys.argv[sys.argv.index("--") + 1]) if "--" in sys.argv else PEOPLE / "runtime"
    output.mkdir(parents=True, exist_ok=True)
    for number in range(1, 7):
        export_peasant(number, output)
