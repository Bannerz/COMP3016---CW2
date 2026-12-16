#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>
#include <assimp/scene.h>
#include "NpcRagdoll.h"

struct NpcActionPose {
    float weaponSwing = 0.0f;
    float weaponDraw = 0.0f;
    float punchBlend = 0.0f;
    float punchReach = 0.0f;
    float punchTime = 0.0f;
    float recoilTime = 0.0f;
    bool leftPunch = false;
    aiVector3D recoil;
    bool injured = false;
    float seatedBow = 0.f; // Nonzero for people seated on pews.
};

class SkeletalAnimation {
public:
    static constexpr unsigned maxJoints = 48; // Matches the palette in basic.vert.
    using Palette = std::array<aiMatrix4x4, maxJoints>;

    struct VertexWeights {
        std::array<unsigned, 4> joints{};
        std::array<float, 4> weights{};
    };

private:
    struct Node {
        unsigned parent;
        unsigned subtreeEnd;
        aiMatrix4x4 rest;
        aiVector3D scale, position;
        aiQuaternion rotation;
        float fistCurl = 0.0f;
    };

    struct Clip {
        std::vector<const aiNodeAnim*> tracks;
        double ticksPerSecond = 1.0;
        double duration = 0.0;

        double time(double seconds) const { return std::fmod(seconds * ticksPerSecond, duration); }
    };

    struct Joint {
        unsigned node;
        aiMatrix4x4 inverseBind;
        aiMatrix4x4 bind;
        unsigned ragdollPart;
    };

    std::vector<Node> nodes;
    std::vector<Joint> joints;
    std::vector<aiMatrix4x4> globals;
    aiMatrix4x4 inverseMesh;
    Clip idle, walk, leftJab, rightCross, chestHit;
    static constexpr unsigned missingJoint = static_cast<unsigned>(-1);
    struct Arm {
        unsigned shoulder = missingJoint;
        unsigned elbow = missingJoint;
        unsigned hand = missingJoint;
    };
    std::array<Arm, 2> arms;
    struct Leg { unsigned hip, knee, ankle, toe; };
    std::array<Leg, 2> legs{};
    unsigned pelvis = missingJoint;
    unsigned beltJoint = missingJoint, handJoint = missingJoint;
    bool carriedItem = false;
    aiMatrix4x4 stowed, outward, gripFit;
    std::array<unsigned,9> fingers{};
    aiVector3D curlAxis;
    aiVector3D grip, belt;
    unsigned chest = missingJoint;
    unsigned head = missingJoint;
    std::array<unsigned, RagdollRig::partCount> ragdollStart{};
    std::array<unsigned, RagdollRig::partCount> ragdollEnd{};

    template <typename Key, typename Value, typename Interpolate>
    static Value sample(const Key* keys, unsigned count, double time, const Value& rest, Interpolate interpolate)
    {
        if (!count) return rest;
        if (time <= keys[0].mTime) return keys[0].mValue;
        const Key* next = std::upper_bound(keys, keys + count, time,
            [](double t, const Key& key) { return t < key.mTime; });
        if (next == keys + count) return keys[count - 1].mValue;
        const Key* previous = next - 1;
        const auto fraction = static_cast<float>((time - previous->mTime) / (next->mTime - previous->mTime));
        return interpolate(previous->mValue, next->mValue, fraction);
    }

    void addNodes(const aiNode& source, unsigned parent, const aiMatrix4x4& parentGlobal,
        unsigned meshIndex, std::unordered_map<std::string, unsigned>& names)
    {
        const auto index = static_cast<unsigned>(nodes.size());
        names.emplace(source.mName.C_Str(), index);
        Node node{};
        node.parent = parent;
        node.rest = source.mTransformation;
        node.rest.Decompose(node.scale, node.rotation, node.position);
        nodes.push_back(node);

        const aiMatrix4x4 global = parentGlobal * node.rest;
        for (unsigned i = 0; i < source.mNumMeshes; ++i) {
            if (source.mMeshes[i] == meshIndex) inverseMesh = aiMatrix4x4(global).Inverse();
        }
        for (unsigned i = 0; i < source.mNumChildren; ++i) {
            addNodes(*source.mChildren[i], index, global, meshIndex, names);
        }
        nodes[index].subtreeEnd = static_cast<unsigned>(nodes.size());
    }

    aiVector3D jointPosition(unsigned node) const
    {
        const auto& joint = globals[node];
        return {joint.a4, joint.b4, joint.c4};
    }

    void rotateBranch(unsigned node, const aiQuaternion& rotation)
    {
        if (node == missingJoint) return;
        const auto pivot = jointPosition(node);
        aiMatrix4x4 toPivot, fromPivot;
        aiMatrix4x4::Translation(pivot, toPivot);
        aiMatrix4x4::Translation(-pivot, fromPivot);
        const auto transform = toPivot * aiMatrix4x4(rotation.GetMatrix()) * fromPivot;
        for (unsigned i = node; i < nodes[node].subtreeEnd; ++i)
            globals[i] = transform * globals[i];
    }

    static aiQuaternion aimRotation(aiVector3D from, aiVector3D to)
    {
        from.Normalize();
        to.Normalize();
        const float w = 1.0f + from * to;
        if (w < 0.0001f) {
            const auto axis = (from ^ (std::abs(from.x) < 0.9f ?
                aiVector3D(1.0f, 0.0f, 0.0f) : aiVector3D(0.0f, 1.0f, 0.0f))).Normalize();
            return {0.0f, axis.x, axis.y, axis.z};
        }
        const auto axis = from ^ to;
        return aiQuaternion(w, axis.x, axis.y, axis.z).Normalize();
    }

    // Work in the imported skeleton's world axes, before the actor's yaw.
    // Keep the idle breathing, but seat the pelvis and brace the injured leg.
    void poseInjured() {
        if (pelvis == missingJoint) return;
        const auto aim = [&](unsigned a, unsigned b, aiVector3D direction) {
            if (a != missingJoint && b != missingJoint)
                rotateBranch(a,aimRotation(jointPosition(b)-jointPosition(a),direction));
        };
        rotateBranch(chest, aiQuaternion(aiVector3D(1,0,0),-.225f));
        rotateBranch(head, aiQuaternion(aiVector3D(1,0,0),.40f));
        for (int i=0;i<2;++i) {
            const auto& leg=legs[i];
            const float side=i ? 1.f : -1.f;
            aim(leg.hip,leg.knee,{side*.18f,i ? .64f : -.01f,1});
            aim(leg.knee,leg.ankle,{side*.10f,i ? -.65f : -.085f,1});
            aim(leg.ankle,leg.toe,{side*.18f,i ? -.4f : .92f,i ? 1.f : .36f});
            const auto& arm=arms[i];
            aim(arm.shoulder,arm.elbow,{side*.42f,-1,i ? .52f : .85f});
            aim(arm.elbow,arm.hand,{i ? -.20f : .22f,i ? -.13f : -.94f,1});
        }
        anchorPelvis(.21f);
    }

    // Actor origin is the bench surface. Pin the pelvis while the idle
    // animation continues above it. Both feet face the sanctuary.
    void poseSeated(float bow) {
        if (pelvis == missingJoint) return;
        const auto aim = [&](unsigned a, unsigned b, aiVector3D direction) {
            if (a != missingJoint && b != missingJoint)
                rotateBranch(a,aimRotation(jointPosition(b)-jointPosition(a),direction));
        };
        rotateBranch(chest,aiQuaternion(aiVector3D(1,0,0),bow));
        rotateBranch(head,aiQuaternion(aiVector3D(1,0,0),bow*1.4f));
        for (int i=0; i<2; ++i) {
            const auto& leg=legs[i];
            const float side=i ? 1.f : -1.f;
            aim(leg.hip,leg.knee,{-side*.045f,-.12f,1});
            aim(leg.knee,leg.ankle,{side*.04f,-1,.12f});
            aim(leg.ankle,leg.toe,{side*.12f,-.47f,1});
            const auto& arm=arms[i];
            aim(arm.shoulder,arm.elbow,{side*.05f,-1,.28f});
            aim(arm.elbow,arm.hand,{-side*.48f,-.97f,1});
        }
        anchorPelvis(.105f);
    }

    void anchorPelvis(float height) {
        const auto shift=aiVector3D(0,height,0)-jointPosition(pelvis);
        for (auto& joint:globals) {
            joint.a4+=shift.x;
            joint.b4+=shift.y;
            joint.c4+=shift.z;
        }
    }

    void posePunch(const Arm& arm, float side, float blend, float reach)
    {
        if (arm.shoulder == missingJoint || arm.elbow == missingJoint || arm.hand == missingJoint) return;
        const auto shoulder = jointPosition(arm.shoulder);
        const auto hand = jointPosition(arm.hand);

        // Solve the two-bone arm towards a chest-high fist with its elbow down and out.
        const auto fist = shoulder + aiVector3D(-side * (0.09f + 0.025f * reach),
            -0.10f + 0.09f * reach, 0.17f + 0.40f * reach);
        reachArm(arm, hand + (fist - hand) * blend, {side * 0.75f, -1.0f, 0.0f});
    }

    void reachArm(const Arm& arm, const aiVector3D& target, const aiVector3D& pole, bool keepWrist = false)
    {
        const auto shoulder = jointPosition(arm.shoulder);
        const auto elbow = jointPosition(arm.elbow);
        const auto hand = jointPosition(arm.hand);
        const float upper = (elbow - shoulder).Length(), lower = (hand - elbow).Length();
        const auto offset = target - shoulder;
        if (std::min(upper, lower) < .01f || offset.SquareLength() < .0001f) return;
        const float distance = std::max(std::abs(upper - lower) + .005f,
            std::min(upper + lower - .005f, offset.Length()));
        const auto direction = aiVector3D(offset).Normalize();
        auto bend = pole - direction * (pole * direction);
        if (bend.SquareLength() < 0.0025f) {
            const aiVector3D forward(0.0f, 0.0f, 1.0f);
            bend = forward - direction * (forward * direction);
        }
        bend.Normalize();
        const float along = (upper * upper - lower * lower + distance * distance) / (2.0f * distance);
        const auto nextElbow = shoulder + direction * along +
            bend * std::sqrt(std::max(0.0f, upper * upper - along * along));
        const auto lift = aimRotation(elbow - shoulder, nextElbow - shoulder);
        rotateBranch(arm.shoulder, lift);
        const auto posedElbow = jointPosition(arm.elbow);
        const auto fold = aimRotation(jointPosition(arm.hand) - posedElbow,
            shoulder + direction * distance - posedElbow);
        rotateBranch(arm.elbow, fold);
        if (keepWrist)
            rotateBranch(arm.hand, aiQuaternion(fold * lift).Conjugate());
    }

    static constexpr float pickup = .34f;

    // The rig groups the three outer fingers under Ring. Bend both chains
    // around the handle, then bring the thumb across the index finger.
    void closeHand(float draw)
    {
        if (!draw || carriedItem || curlAxis.SquareLength() < .5f) return;
        const float t = std::clamp((draw-.20f)/.17f,0.f,1.f);
        const float amount = t*t*(3-2*t);
        if (!amount) return;
        const auto& wrist = globals[arms[0].hand];
        const auto axis = (aiMatrix3x3(wrist)*curlAxis).Normalize();
        const auto across = (aiMatrix3x3(wrist)*aiVector3D(.85f,0,-.52f)).Normalize();
        constexpr float angles[] = {.90f,1.26f,1.26f, .96f,1.30f,1.31f, .38f,.55f,.55f};
        for (unsigned i=0; i<fingers.size(); ++i)
            rotateBranch(fingers[i],aiQuaternion(i<6 ? axis : across,amount*angles[i]));
    }

    // The authored equipment shares one grip in Hand_R space. Keep the entire
    // assembly rigid, rotating around that grip rather than blending vertices.
    aiMatrix4x4 poseDraw(float draw)
    {
        const auto& arm = arms[0];
        const auto hip = globals[pelvis] * joints[beltJoint].inverseBind;
        const auto held = globals[arm.hand] * joints[handJoint].inverseBind;
        const auto anchor = hip * belt;
        const auto palm = held * gripFit * grip;
        const auto smooth = [](float t) { return t*t*(3.f-2.f*t); };
        const float lift = smooth(std::max(0.f, (draw-pickup)/(1.f-pickup)));
        const auto parked = hip * stowed;
        if (draw <= 0) return inverseMesh * parked;
        const auto drawn = held * gripFit;
        const float reach = draw < pickup ? smooth(draw/pickup) : 1.f-lift;
        // Turn the wrist with the prop throughout the lift. Before pickup
        // the fingers approach the stationary grip at the belt.
        aiQuaternion orientation;
        const aiQuaternion start(aiMatrix3x3{parked}), end(aiMatrix3x3{drawn});
        const aiQuaternion middle(aiMatrix3x3(hip * outward));
        if (draw < pickup)
            aiQuaternion::Interpolate(orientation,end,start,reach);
        else if (lift < .5f)
            aiQuaternion::Interpolate(orientation,start,middle,lift*2.f);
        else
            aiQuaternion::Interpolate(orientation,middle,end,lift*2.f-1.f);
        rotateBranch(arm.hand,orientation.Normalize()*aiQuaternion(end).Conjugate());
        const auto arc = aiVector3D(-.13f,.19f,.23f)*(4.f*lift*(1.f-lift));
        const auto elbow = jointPosition(arm.elbow);
        const auto pole = (elbow-jointPosition(arm.shoulder))*(1.f-reach) +
            aiVector3D(-.32f,-.12f,-.35f)*reach;
        const auto rotatedPalm = globals[arm.hand]*joints[handJoint].inverseBind*gripFit*grip;
        const auto target = palm + (anchor-palm)*reach + arc;
        reachArm(arm,jointPosition(arm.hand)+target-rotatedPalm,pole,true);
        if (draw <= pickup) return inverseMesh*parked;
        return inverseMesh*globals[arm.hand]*joints[handJoint].inverseBind*gripFit;
    }

public:
    // Channel pointers belong to the Assimp importer kept alive by MapPreview.
    bool load(const aiScene& scene, unsigned meshIndex)
    {
        const aiMesh& mesh = *scene.mMeshes[meshIndex];
        if (!mesh.HasBones() || !scene.HasAnimations() || mesh.mNumBones > maxJoints) return false;
        std::unordered_map<std::string, unsigned> names;
        addNodes(*scene.mRootNode, 0, aiMatrix4x4{}, meshIndex, names);
        const auto nodeIndex = [&](const char* name) {
            const auto found = names.find(name);
            return found == names.end() ? missingJoint : found->second;
        };
        arms[0] = {nodeIndex("Upperarm_R"), nodeIndex("Lowerarm_R"), nodeIndex("Hand_R")};
        arms[1] = {nodeIndex("Upperarm_L"), nodeIndex("Lowerarm_L"), nodeIndex("Hand_L")};
        pelvis = nodeIndex("Pelvis");
        legs[0] = {nodeIndex("Thigh_R"),nodeIndex("Calf_R"),nodeIndex("Foot_R"),nodeIndex("Ball_R")};
        legs[1] = {nodeIndex("Thigh_L"),nodeIndex("Calf_L"),nodeIndex("Foot_L"),nodeIndex("Ball_L")};
        chest = nodeIndex("Spine_01");
        head = nodeIndex("Head");
        for (const auto& named : names) {
            const auto& name = named.first;
            if (name.find("Index_") == 0 || name.find("Ring_") == 0) {
                nodes[named.second].fistCurl = name.find("_01_") != std::string::npos ? 0.70f : 0.88f;
            } else if (name.find("Thumb_") == 0) {
                nodes[named.second].fistCurl = 0.22f;
            }
        }
        const auto read = [&](const aiAnimation& source, Clip& clip) {
            if (source.mDuration <= 0.0 || !source.mNumChannels) return;
            clip.duration = source.mDuration;
            clip.ticksPerSecond = source.mTicksPerSecond > 0.0 ? source.mTicksPerSecond : 1.0;
            clip.tracks.assign(nodes.size(), nullptr);
            for (unsigned i = 0; i < source.mNumChannels; ++i) {
                const auto* track = source.mChannels[i];
                const auto node = names.find(track->mNodeName.C_Str());
                if (node != names.end()) clip.tracks[node->second] = track;
            }
        };
        read(*scene.mAnimations[0], idle);
        for (unsigned i = 0; i < scene.mNumAnimations; ++i) {
            const auto& source = *scene.mAnimations[i];
            const std::string name = source.mName.C_Str();
            if (name == "Walk") read(source, walk);
            if (name == "Standing Idle") read(source, idle);
            if (name == "Combat Jab Left") read(source, leftJab);
            if (name == "Combat Cross Right") read(source, rightCross);
            if (name == "Combat Chest Hit") read(source, chestHit);
        }
        if (idle.duration <= 0.0) return false;
        std::vector<unsigned> partByNode(nodes.size(), missingJoint);
        for (unsigned i = 0; i < RagdollRig::partCount; ++i) {
            const auto found = names.find(RagdollRig::parts[i].bone);
            if (found != names.end()) partByNode[found->second] = i;
        }
        for (unsigned i = 0; i < nodes.size(); ++i) {
            if (partByNode[i] == missingJoint) partByNode[i] = i == 0 ? 0 : partByNode[nodes[i].parent];
        }
        std::unordered_map<std::string, unsigned> jointNames;
        for (unsigned i = 0; i < mesh.mNumBones; ++i) {
            const aiBone& bone = *mesh.mBones[i];
            const auto node = names.find(bone.mName.C_Str());
            if (node == names.end()) return false;
            joints.push_back({node->second, bone.mOffsetMatrix, aiMatrix4x4(bone.mOffsetMatrix).Inverse(),
                partByNode[node->second]});
            jointNames.emplace(bone.mName.C_Str(), i);
        }
        const auto jointIndex = [&](const char* name) {
            if (!name) return missingJoint;
            const auto entry = jointNames.find(name);
            return entry == jointNames.end() ? missingJoint : entry->second;
        };
        for (unsigned i = 0; i < RagdollRig::partCount; ++i) {
            ragdollStart[i] = jointIndex(RagdollRig::parts[i].bone);
            ragdollEnd[i] = jointIndex(RagdollRig::parts[i].tip);
        }
        beltJoint = jointIndex("Pelvis");
        handJoint = jointIndex("Hand_R");
        if (beltJoint != missingJoint && handJoint != missingJoint) {
            aiString material;
            scene.mMaterials[mesh.mMaterialIndex]->Get(AI_MATKEY_NAME, material);
            const std::string label = material.C_Str();
            carriedItem = label.find("Sword ") == 0 || label.find("Cudgel ") == 0 ||
                label == "Hewn ash cudgel";
            // Local Z is up and positive Y points behind these exported characters.
            const auto& hand = joints[handJoint].bind;
            grip = hand * aiVector3D(-3.f,5.4f,3.5f);
            belt = joints[beltJoint].bind * aiVector3D{} + aiVector3D(-.20f,.045f,.095f);
            const auto axis = hand * aiVector3D(19.f,5.4f,-29.9f) - grip;
            // Fit the shared prop to each model's knuckles in Hand_R space.
            const auto index = jointIndex("Index_01_R"), ring = jointIndex("Ring_01_R");
            if (index != missingJoint && ring != missingJoint) {
                fingers = {nodeIndex("Index_01_R"),nodeIndex("Index_02_R"),nodeIndex("Index_03_R"),
                           nodeIndex("Ring_01_R"),nodeIndex("Ring_02_R"),nodeIndex("Ring_03_R"),
                           nodeIndex("Thumb_01_R"),nodeIndex("Thumb_02_R"),nodeIndex("Thumb_03_R")};
                const auto& local = joints[handJoint].inverseBind;
                const auto a = local * joints[index].bind * aiVector3D{};
                const auto b = local * joints[ring].bind * aiVector3D{};
                curlAxis = aiVector3D(0,a.y-b.y,a.z-b.z).Normalize();
                const auto centre = hand * ((a+b)*.5f + aiVector3D(2.32f,.2f,.2f));
                gripFit = aiMatrix4x4(aimRotation(axis,aiMatrix3x3(hand)*curlAxis).GetMatrix());
                const auto offset = centre - gripFit*grip;
                gripFit.a4=offset.x;
                gripFit.b4=offset.y;
                gripFit.c4=offset.z;
            }
            stowed = aiMatrix4x4(aimRotation(axis, {-.09f,.68f,-.74f}).GetMatrix());
            outward = aiMatrix4x4(aimRotation(axis, {-.85f,-.5f,-.2f}).GetMatrix());
            const auto shift = belt - stowed * grip;
            stowed.a4 = shift.x;
            stowed.b4 = shift.y;
            stowed.c4 = shift.z;
        }
        globals.resize(nodes.size());
        return true;
    }

    static std::vector<VertexWeights> vertexWeights(const aiMesh& mesh)
    {
        std::vector<VertexWeights> vertices(mesh.mNumVertices);
        for (unsigned joint = 0; joint < mesh.mNumBones; ++joint) {
            const aiBone& bone = *mesh.mBones[joint];
            for (unsigned i = 0; i < bone.mNumWeights; ++i) {
                const auto& weight = bone.mWeights[i];
                auto& vertex = vertices[weight.mVertexId];
                const auto weakest = std::min_element(vertex.weights.begin(), vertex.weights.end());
                if (weight.mWeight > *weakest) {
                    vertex.joints[weakest - vertex.weights.begin()] = joint;
                    *weakest = weight.mWeight;
                }
            }
        }
        for (auto& vertex : vertices) {
            const auto& w = vertex.weights;
            const float total = w[0] + w[1] + w[2] + w[3];
            if (total > 0.0f) for (float& weight : vertex.weights) weight /= total;
        }
        return vertices;
    }

    unsigned jointCount() const { return static_cast<unsigned>(joints.size()); }

    bool ragdollSegments(const Palette& palette, const aiMatrix4x4& model,
        RagdollRig::Segments& segments) const
    {
        const auto boneTransform = [&](unsigned joint) {
            return model * palette[joint] * joints[joint].bind;
        };
        for (unsigned i = 0; i < RagdollRig::partCount; ++i) {
            if (ragdollStart[i] == missingJoint) return false;
            const auto start = boneTransform(ragdollStart[i]);
            auto& segment = segments[i];
            segment.start = {start.a4, start.b4, start.c4};
            if (!RagdollRig::parts[i].tip) {
                const aiVector3D up(start.a2, start.b2, start.c2);
                segment.end = segment.start + aiVector3D(up).Normalize() * 0.15f;
            } else {
                if (ragdollEnd[i] == missingJoint) return false;
                const auto end = boneTransform(ragdollEnd[i]);
                segment.end = {end.a4, end.b4, end.c4};
            }
        }
        return true;
    }

    void applyRagdoll(const Palette& source, Palette& palette, const aiMatrix4x4& model,
        const RagdollRig::Deltas& deltas, float draw) const
    {
        const auto inverseModel = aiMatrix4x4(model).Inverse();
        RagdollRig::Deltas meshDeltas;
        for (unsigned i = 0; i < RagdollRig::partCount; ++i)
            meshDeltas[i] = inverseModel * deltas[i] * model;
        for (unsigned i = 0; i < joints.size(); ++i)
            palette[i] = meshDeltas[carriedItem && draw <= pickup ? 0 : joints[i].ragdollPart] * source[i];
    }

    void pose(double seconds, Palette& palette, double walkSeconds = 0.0, float walkBlend = 0.0f,
        const NpcActionPose& action = {})
    {
        walkBlend = walkBlend * walkBlend * (3.0f - 2.0f * walkBlend);
        const double idleTime = idle.time(seconds);
        const bool walking = walkBlend > 0.0f && walk.duration > 0.0;
        const double walkTime = walking ? walk.time(walkSeconds) : 0.0;
        const auto& punch = action.leftPunch ? leftJab : rightCross;
        const bool usePunch = action.punchBlend > 0.0f && punch.duration > 0.0;
        const float recoilAmount = action.recoil.Length();
        const bool useHit = recoilAmount > 0.01f && chestHit.duration > 0.0;
        const auto& actionClip = usePunch ? punch : chestHit;
        const double actionTime = actionClip.duration * (usePunch ? action.punchTime : action.recoilTime);
        const float actionBlend = usePunch ? action.punchBlend :
            std::min(1.0f, recoilAmount) * (.45f + .45f * std::max(0.0f, -action.recoil.z));
        const auto lerp = [](const aiVector3D& a, const aiVector3D& b, float t) { return a + (b - a) * t; };
        const auto slerp = [](const aiQuaternion& a, const aiQuaternion& b, float t) {
            aiQuaternion q;
            aiQuaternion::Interpolate(q, a, b, t);
            return q.Normalize();
        };

        for (unsigned i = 0; i < nodes.size(); ++i) {
            const Node& node = nodes[i];
            aiMatrix4x4 local = node.rest;
            const auto* standing = idle.tracks[i];
            const auto* moving = walking ? walk.tracks[i] : nullptr;
            // Keep the main chest bend directional while the hit clip supplies the follow-through.
            const auto* acting = usePunch || (useHit && i != chest) ? actionClip.tracks[i] : nullptr;
            if (standing || moving || acting) {
                const auto scaleAt = [&](const aiNodeAnim* track, double t) {
                    return track ? sample(track->mScalingKeys, track->mNumScalingKeys, t, node.scale, lerp) : node.scale;
                };
                const auto rotationAt = [&](const aiNodeAnim* track, double t) {
                    return track ? sample(track->mRotationKeys, track->mNumRotationKeys, t, node.rotation, slerp) : node.rotation;
                };
                const auto positionAt = [&](const aiNodeAnim* track, double t) {
                    return track ? sample(track->mPositionKeys, track->mNumPositionKeys, t, node.position, lerp) : node.position;
                };
                auto scale = scaleAt(standing, idleTime);
                auto rotation = rotationAt(standing, idleTime);
                auto position = positionAt(standing, idleTime);
                if (walking) {
                    scale = lerp(scale, scaleAt(moving, walkTime), walkBlend);
                    rotation = slerp(rotation, rotationAt(moving, walkTime), walkBlend);
                    position = lerp(position, positionAt(moving, walkTime), walkBlend);
                }
                if (acting) rotation = slerp(rotation, rotationAt(acting, actionTime), actionBlend);
                // Build T * R * S so the imported scale stays in the node's axes.
                aiMatrix4x4 scaling, translation;
                aiMatrix4x4::Scaling(scale, scaling);
                aiMatrix4x4::Translation(position, translation);
                local = translation * aiMatrix4x4(rotation.GetMatrix()) * scaling;
            }
            if (action.weaponSwing != 0.0f && (i == arms[0].shoulder || i == arms[0].elbow)) {
                aiMatrix4x4 swing;
                aiMatrix4x4::RotationX(i == arms[0].shoulder ? action.weaponSwing :
                    -0.5f * std::abs(action.weaponSwing), swing);
                local *= swing;
            }
            if (!usePunch && action.punchBlend > 0.0f && node.fistCurl > 0.0f) {
                aiMatrix4x4 curl;
                aiMatrix4x4::RotationX(action.punchBlend * node.fistCurl, curl);
                local *= curl;
            }
            globals[i] = i == 0 ? local : globals[node.parent] * local;
        }
        if (!usePunch && action.punchBlend > 0.0f &&
            arms[0].shoulder != missingJoint && arms[1].shoulder != missingJoint) {
            const float rightSide = jointPosition(arms[0].shoulder).x > jointPosition(arms[1].shoulder).x
                ? 1.0f : -1.0f;
            const auto turn = aiQuaternion(aiVector3D(0, 1, 0),
                (action.leftPunch ? -rightSide : rightSide) * action.punchBlend *
                (0.25f - 0.56f * action.punchReach));
            rotateBranch(chest, turn);
            posePunch(arms[0], rightSide, action.punchBlend, action.leftPunch ? 0.0f : action.punchReach);
            posePunch(arms[1], -rightSide, action.punchBlend, action.leftPunch ? action.punchReach : 0.0f);
        }
        if (recoilAmount > 0.01f) {
            const auto pitch = aiQuaternion(aiVector3D(1, 0, 0), 0.35f * action.recoil.z);
            const auto roll = aiQuaternion(aiVector3D(0, 0, 1), -0.29f * action.recoil.x);
            rotateBranch(chest, roll * pitch);
            rotateBranch(head, aiQuaternion(aiVector3D(0, 1, 0), 0.36f * action.recoil.x) * pitch);
        }
        if (action.injured) poseInjured();
        else if (action.seatedBow > 0) poseSeated(action.seatedBow);
        closeHand(action.weaponDraw);
        const bool drawing = action.weaponDraw < 1.f && handJoint != missingJoint && beltJoint != missingJoint
            && arms[0].shoulder != missingJoint && arms[0].elbow != missingJoint
            && (carriedItem || action.weaponDraw > 0.f);
        const auto item = drawing ? poseDraw(action.weaponDraw) : aiMatrix4x4{};
        for (unsigned i = 0; i < joints.size(); ++i) {
            const Joint& joint = joints[i];
            palette[i] = inverseMesh * globals[joint.node] * joint.inverseBind;
        }
        if (carriedItem && handJoint != missingJoint) {
            palette[handJoint] = drawing ? item : palette[handJoint]*gripFit;
        }
    }
};
