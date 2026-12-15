"""Export the textured peasant rigs with in-place idle and walking loops."""

from math import cos, radians, sin, tau
from pathlib import Path
from shutil import copyfile
import sys
from tempfile import TemporaryDirectory

import bpy
from mathutils import Quaternion, Vector


PEOPLE = Path(__file__).resolve().parents[2] / "assets" / "people"


LEG_BONES = tuple(part + side for side in ('L', 'R') for part in ('Thigh_', 'Calf_', 'Foot_'))


def aim_bone(rig, name, direction, child=None):
    bone = rig.pose.bones[name]
    direction = rig.matrix_world.inverted().to_3x3() @ Vector(direction)
    end = rig.pose.bones[child].head if child else bone.tail
    rotation = (end - bone.head).rotation_difference(direction)
    posed = rotation.to_matrix().to_4x4() @ bone.matrix
    posed.translation = bone.head
    bone.matrix = posed
    bpy.context.view_layer.update()


def pose_standing_legs(rig):
    # The supplied bind poses have one foot extended forward as if mid-stride.
    for side, sign in (('L', 1), ('R', -1)):
        aim_bone(rig, 'Thigh_' + side, (sign*.028, -.075, -1), 'Calf_' + side)
        aim_bone(rig, 'Calf_' + side, (sign*.012, .075, -1), 'Foot_' + side)
        aim_bone(rig, 'Foot_' + side, (sign*.055, -1, -.23), 'Ball_' + side)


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
    for name in LEG_BONES:
        bone = rig.pose.bones[name]
        resting = bone.matrix_basis.to_quaternion()
        bone.rotation_mode = 'QUATERNION'
        bone.rotation_quaternion = resting
        bone.keyframe_insert('rotation_quaternion', frame=scene.frame_start, group=name)
        bone.keyframe_insert('rotation_quaternion', frame=scene.frame_end, group=name)
    pelvis = rig.pose.bones['Pelvis']
    # The idle must own hip height so switching actions clears the walk's drop.
    pelvis.keyframe_insert('location', frame=scene.frame_start, group='Pelvis')
    pelvis.keyframe_insert('location', frame=scene.frame_end, group='Pelvis')
    rig.animation_data.action.name = "Standing Idle"
    scene.frame_set(scene.frame_start)


def animate_walk(rig):
    animation = rig.animation_data
    idle = animation.action
    idle_slot = animation.action_slot
    root = rig.pose.bones['Root']
    root_rotation = root.matrix_basis.to_quaternion()
    pelvis = rig.pose.bones['Pelvis']
    pelvis_rest = pelvis.location.copy()
    def lowest_toe():
        return min((rig.matrix_world @ rig.pose.bones['Ball_' + side].head).z for side in ('L', 'R'))
    standing_toe = lowest_toe()
    animation.action = None
    inverse = rig.matrix_world.inverted().to_3x3()
    names = [part + side for side in ('L', 'R')
             for part in ('Thigh_', 'Calf_', 'Foot_', 'Upperarm_', 'Lowerarm_')]
    neutral = {}
    for name in names:
        bone = rig.pose.bones[name]
        axis = bone.matrix.to_quaternion().inverted() @ (inverse @ Vector((1, 0, 0)))
        neutral[name] = bone.matrix_basis.to_quaternion(), axis.normalized()
        bone.rotation_mode = 'QUATERNION'

    for frame in range(0, 25, 2):
        pelvis.location = pelvis_rest
        # Keep the FBX rig's upright correction when the exporter samples this action.
        root.rotation_mode = 'QUATERNION'
        root.rotation_quaternion = root_rotation
        root.keyframe_insert('rotation_quaternion', frame=frame, group='Root')
        for side, phase in (('L', 0), ('R', .5)):
            t = frame / 24 + phase
            stride = cos(tau * t)
            lift = max(0, -sin(tau * t))
            angles = {'Thigh_': -27 * stride, 'Calf_': 49 * lift + 5,
                      'Foot_': -25 * lift + 10 * stride,
                      'Upperarm_': 16 * stride, 'Lowerarm_': 8 * max(0, stride)}
            for part, angle in angles.items():
                name = part + side
                basis, axis = neutral[name]
                bone = rig.pose.bones[name]
                bone.rotation_quaternion = basis @ Quaternion(axis, radians(angle))
                bone.keyframe_insert('rotation_quaternion', frame=frame, group=name)
        bpy.context.view_layer.update()
        # Keep the lower foot near the standing contact height during the gait.
        lower = max(-.12, min(.05, standing_toe - lowest_toe()))
        posed = pelvis.matrix.copy()
        posed.translation += inverse @ Vector((0, 0, lower))
        pelvis.matrix = posed
        pelvis.keyframe_insert('location', frame=frame, group='Pelvis')
    walk = animation.action
    walk_slot = animation.action_slot
    walk.name = 'Walk'
    animation.action = None
    for action, slot in ((idle, idle_slot), (walk, walk_slot)):
        track = animation.nla_tracks.new()
        track.name = action.name
        strip = track.strips.new(action.name, 0, action)
        strip.action_slot = slot
        track.mute = True
    animation.action = idle
    animation.action_slot = idle_slot
    bpy.context.scene.frame_set(0)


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

    pose_standing_legs(rig)
    posed = mesh.evaluated_get(bpy.context.evaluated_depsgraph_get())
    sole = min((posed.matrix_world @ vertex.co).z for vertex in posed.data.vertices)
    # Shift the imported top-level objects together, preserving the mesh bind pose.
    for obj in bpy.context.scene.objects:
        if not obj.parent:
            obj.location.z -= sole
    bpy.context.view_layer.update()
    animate_idle(rig, number)
    animate_walk(rig)
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    mesh.select_set(True)
    bpy.context.view_layer.objects.active = rig
    # The refiner reads exact PNG swatches before painting the final atlas.
    bpy.ops.export_scene.gltf(filepath=str(output / f"{name}.glb"), export_format="GLB",
                              use_selection=True, export_animations=True, export_skins=True,
                              export_frame_step=2, export_animation_mode='ACTIONS',
                              export_image_format='AUTO')


def encode_atlas(png):
    """Compress only the painted cloth and leather, after swatch matching."""
    with TemporaryDirectory(prefix="plymouth-atlas-") as folder:
        source = Path(folder) / "atlas.png"
        target = source.with_suffix(".webp")
        source.write_bytes(png)
        image = bpy.data.images.load(str(source), check_existing=False)
        scene = bpy.data.scenes.new("NPC atlas encoding")
        try:
            scene.view_settings.view_transform = 'Standard'
            scene.render.image_settings.file_format = 'WEBP'
            scene.render.image_settings.quality = 90
            image.save_render(str(target), scene=scene)
            data = target.read_bytes()
            if data[:4] != b'RIFF' or data[8:12] != b'WEBP':
                raise ValueError("Blender did not encode the NPC atlas as WebP")
            return data
        finally:
            bpy.data.scenes.remove(scene)
            bpy.data.images.remove(image)


if __name__ == "__main__":
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from refine_npc_models import refine_model
    from retarget_npc_clips import CombatClips

    output = Path(sys.argv[sys.argv.index("--") + 1]) if "--" in sys.argv else PEOPLE / "runtime"
    output.mkdir(parents=True, exist_ok=True)
    clips = CombatClips()
    with TemporaryDirectory(prefix="plymouth-npcs-") as staging:
        unrefined = Path(staging)
        finished = unrefined / "runtime"
        finished.mkdir()
        for number in range(1, 7):
            export_peasant(number, unrefined)
            name = f"peasant_{number}"
            refine_model(unrefined / f"{name}.glb", finished / f"{name}.glb", name, encode_atlas)
            clips.bake(finished / f"{name}.glb")
        refine_model(unrefined / "peasant_1.glb", finished / "blacksmith.glb", "blacksmith", encode_atlas)
        clips.bake(finished / "blacksmith.glb")
        for model in finished.glob("*.glb"):
            copyfile(model, output / model.name)
