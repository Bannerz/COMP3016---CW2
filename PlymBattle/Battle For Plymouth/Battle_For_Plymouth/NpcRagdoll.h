#pragma once

#include <array>
#include <cstdint>
#include <assimp/types.h>

namespace physx {
class PxPhysics;
class PxScene;
class PxMaterial;
class PxRigidDynamic;
class PxJoint;
}

namespace RagdollRig {
struct Part {
    const char* bone;
    const char* tip;
    int parent;
    float radius;
    float mass;
    float swingY;
    float swingZ;
};

// Parts are ordered so a parent body exists before its child joint is created.
constexpr std::size_t partCount = 11;
constexpr Part parts[partCount] = {
    {"Pelvis", "Spine_01", -1, 0.145f, 12.0f, 0.0f, 0.0f},
    {"Spine_01", "Neck_01", 0, 0.155f, 20.0f, 0.55f, 0.55f},
    {"Head", nullptr, 1, 0.105f, 4.5f, 0.65f, 0.65f},
    {"Upperarm_R", "Lowerarm_R", 1, 0.066f, 2.5f, 1.3f, 1.3f},
    {"Lowerarm_R", "Hand_R", 3, 0.051f, 1.8f, 0.58f, 1.25f},
    {"Upperarm_L", "Lowerarm_L", 1, 0.066f, 2.5f, 1.3f, 1.3f},
    {"Lowerarm_L", "Hand_L", 5, 0.051f, 1.8f, 0.58f, 1.25f},
    {"Thigh_R", "Calf_R", 0, 0.083f, 6.0f, 0.9f, 0.9f},
    {"Calf_R", "Foot_R", 7, 0.062f, 3.5f, 0.55f, 1.15f},
    {"Thigh_L", "Calf_L", 0, 0.083f, 6.0f, 0.9f, 0.9f},
    {"Calf_L", "Foot_L", 9, 0.062f, 3.5f, 0.55f, 1.15f},
};

struct Segment {
    aiVector3D start;
    aiVector3D end;
};
using Segments = std::array<Segment, partCount>;
using Deltas = std::array<aiMatrix4x4, partCount>;
}

class NpcRagdoll {
    std::array<physx::PxRigidDynamic*, RagdollRig::partCount> bodies{};
    std::array<physx::PxJoint*, RagdollRig::partCount - 1> joints{};
    RagdollRig::Deltas inverseStart;
    float elapsed = 0.0f;
    float stillTime = 0.0f;

public:
    static constexpr std::uint32_t collisionGroup = 0x52414744;

    NpcRagdoll() = default;
    NpcRagdoll(const NpcRagdoll&) = delete;
    NpcRagdoll& operator=(const NpcRagdoll&) = delete;
    ~NpcRagdoll();

    bool start(physx::PxPhysics& physics, physx::PxScene& scene, physx::PxMaterial& material,
        const RagdollRig::Segments& segments, const aiVector3D& push);
    // The final sampled pose is available even when the body is ready to retire.
    bool sample(float dt, RagdollRig::Deltas& deltas, aiVector3D& low, aiVector3D& high);
};
