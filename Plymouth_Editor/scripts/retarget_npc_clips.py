"""Bake the included Quaternius combat clips onto Plymouth's existing GLB rigs."""

import argparse
from bisect import bisect_right
import json
from pathlib import Path
import sys

from mathutils import Matrix, Quaternion, Vector

if __name__ == "__main__":
    sys.path.insert(0, str(Path(__file__).resolve().parent))
from refine_npc_models import Glb


CLIP_DIR = Path(__file__).resolve().parents[1] / "Animation_Clips"
CLIPS = (
    ("Punch_jab_left_2.glb", "Combat Jab Left", "hand_l"),
    ("Punch_cross_right_2.glb", "Combat Cross Right", "hand_r"),
    ("Hit_to_the_chest.glb", "Combat Chest Hit", None),
)
TORSO = {"spine_01", "spine_02", "spine_03", "neck_01", "head"}
LIMBS = ("clavicle_", "upperarm_", "lowerarm_", "hand_", "index_", "ring_", "thumb_")


def rotation(node):
    x, y, z, w = node.get("rotation", (0, 0, 0, 1))
    return Quaternion((w, x, y, z)).normalized()


def local_transform(node, orientation):
    scale = Matrix.Diagonal((*node.get("scale", (1, 1, 1)), 1))
    return Matrix.Translation(Vector(node.get("translation", (0, 0, 0)))) @ orientation.to_matrix().to_4x4() @ scale


def parents_of(nodes):
    return {child: index for index, node in enumerate(nodes) for child in node.get("children", ())}


def bind_matrices(model):
    """Recover the original bind pose independently of whichever action was exported first."""
    nodes = model.doc["nodes"]
    parents = parents_of(nodes)
    mesh = next(index for index, node in enumerate(nodes) if "mesh" in node and "skin" in node)
    indices = []
    cursor = mesh
    while cursor is not None:
        indices.append(cursor)
        cursor = parents.get(cursor)
    mesh_transform = Matrix.Identity(4)
    for index in reversed(indices):
        mesh_transform @= local_transform(nodes[index], rotation(nodes[index]))
    skin = model.doc["skins"][nodes[mesh]["skin"]]
    return {
        nodes[index]["name"].lower():
            mesh_transform @ Matrix([values[row::4] for row in range(4)]).inverted()
        for index, values in zip(skin["joints"], model.read(skin["inverseBindMatrices"]))
    }


def character_basis(bind):
    up = (bind["head"].translation - bind["pelvis"].translation).normalized()
    across = bind["upperarm_r"].translation - bind["upperarm_l"].translation
    right = (across - up * across.dot(up)).normalized()
    return Matrix((right, up, right.cross(up))).transposed()


class Clip:
    def __init__(self, path, hand, bind):
        model = Glb(path)
        self.nodes = model.doc["nodes"]
        self.parents = parents_of(self.nodes)
        self.names = {node["name"].lower(): i for i, node in enumerate(self.nodes)}
        self.tracks = {}
        self.duration = 0.0
        animation = model.doc["animations"][0]
        for channel in animation["channels"]:
            if channel["target"]["path"] != "rotation":
                continue
            sampler = animation["samplers"][channel["sampler"]]
            if sampler.get("interpolation", "LINEAR") != "LINEAR":
                raise ValueError(f"Unsupported rotation interpolation in {path.name}")
            times = model.read(sampler["input"]).reshape(-1).tolist()
            quaternions = [Quaternion((w, x, y, z)).normalized()
                           for x, y, z, w in model.read(sampler["output"])]
            self.duration = max(self.duration, times[-1])
            self.tracks[channel["target"]["node"]] = (times, quaternions)
        self.contact = self.contact_time(hand, bind) if hand else None

    def sample(self, index, seconds):
        if index not in self.tracks:
            return rotation(self.nodes[index])
        times, poses = self.tracks[index]
        next_key = bisect_right(times, seconds)
        if next_key == 0:
            return poses[0]
        if next_key == len(times):
            return poses[-1]
        previous = next_key - 1
        fraction = (seconds - times[previous]) / (times[next_key] - times[previous])
        return poses[previous].slerp(poses[next_key], fraction)

    def contact_time(self, hand, bind):
        # Use the most extended fist relative to the hips as the contact frame.
        toe = bind["ball_l"].translation - bind["foot_l"].translation
        up = character_basis(bind).col[1]
        forward = (toe - up * toe.dot(up)).normalized()

        def global_pose(index, seconds):
            chain = []
            while index is not None:
                chain.append(index)
                index = self.parents.get(index)
            transform = Matrix.Identity(4)
            for index in reversed(chain):
                transform @= local_transform(self.nodes[index], self.sample(index, seconds))
            return transform

        def reach(seconds):
            hand_pose = global_pose(self.names[hand], seconds)
            pelvis = global_pose(self.names["pelvis"], seconds)
            return (hand_pose.translation - pelvis.translation).dot(forward)

        frames = self.tracks[self.names[hand]][0]
        return max((frame for frame in frames if 0 < frame < self.duration), key=reach)

    def source_time(self, fraction):
        if self.contact is None:
            return self.duration * fraction
        # The game samples 0.6 exactly when damage is resolved.
        if fraction <= .6:
            return self.contact * (fraction / .6)
        return self.contact + (self.duration - self.contact) * ((fraction - .6) / .4)


class CombatClips:
    def __init__(self, directory=CLIP_DIR):
        data = json.loads((directory / "source_bind.json").read_text(encoding="utf-8"))
        self.bind = {name: Matrix(rows) for name, rows in data.items()}
        self.clips = [(name, Clip(directory / file, hand, self.bind)) for file, name, hand in CLIPS]

    def bake(self, path):
        model = Glb(path)
        nodes = model.doc["nodes"]
        parents = parents_of(nodes)
        target_bind = bind_matrices(model)
        alignment = (character_basis(target_bind) @ character_basis(self.bind).inverted()).to_quaternion()
        selected = {name for name in target_bind if name in TORSO or name.startswith(LIMBS)}
        model.doc["animations"] = [clip for clip in model.doc["animations"]
                                   if clip["name"] not in {name for name, _ in self.clips}]
        for name, motion in self.clips:
            times = sorted({i / 30.0 for i in range(31)} | {.6})
            time_stream = model.stream([(t,) for t in times], bounds=True)
            model.doc["bufferViews"][-1].pop("target")
            animation = {"name": name, "channels": [], "samplers": []}
            for target_index, node in enumerate(nodes):
                joint = node["name"].lower()
                if joint not in selected or joint not in motion.names or joint not in self.bind:
                    continue
                source_index = motion.names[joint]
                source_parent = motion.nodes[motion.parents[source_index]]["name"].lower()
                target_parent = nodes[parents[target_index]]["name"].lower()
                source_global = self.bind[joint].to_quaternion().normalized()
                target_global = target_bind[joint].to_quaternion().normalized()
                source_local = self.bind[source_parent].to_quaternion().inverted() @ source_global
                target_local = target_bind[target_parent].to_quaternion().inverted() @ target_global
                # Conjugate the rotation delta so it is expressed in the destination bone's axes.
                basis = target_global.inverted() @ alignment @ source_global
                source_to_target = target_local @ basis @ source_local.inverted()
                track = []
                preceding = None
                for fraction in times:
                    raw = motion.sample(source_index, motion.source_time(fraction))
                    posed = (source_to_target @ raw @ basis.inverted()).normalized()
                    if preceding is not None and preceding.dot(posed) < 0:
                        posed.negate()
                    preceding = posed
                    track.append((posed.x, posed.y, posed.z, posed.w))
                output = model.stream(track)
                model.doc["bufferViews"][-1].pop("target")
                animation["channels"].append(dict(sampler=len(animation["samplers"]),
                    target=dict(node=target_index, path="rotation")))
                animation["samplers"].append(dict(input=time_stream, output=output, interpolation="LINEAR"))
            if len(animation["channels"]) < 12:
                raise ValueError(f"Too few matching skeleton joints in {path.name}")
            model.doc["animations"].append(animation)
        model.save(path)


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("files", type=Path, nargs="+")
    motions = CombatClips()
    for target in parser.parse_args(args).files:
        motions.bake(target)
        print(f"Baked three combat clips into {target}")
