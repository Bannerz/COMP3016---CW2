#pragma once

#include <PxPhysicsAPI.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <vector>
#include <cstdio>

#include <cstring>
#include <memory>
#include <functional>
#include "NpcRagdoll.h"
#include "TerrainData.h"

class PlayerPhysics {
    physx::PxDefaultAllocator allocator;
    physx::PxDefaultErrorCallback errors;

    physx::PxFoundation* foundation = nullptr;
    physx::PxPhysics* physics = nullptr;
    physx::PxDefaultCpuDispatcher* dispatcher = nullptr;
    physx::PxScene* scene = nullptr;
    physx::PxMaterial* material = nullptr;
    physx::PxRigidStatic* ground = nullptr;
    // The static ground actor owns the heightfield for the lifetime of this view.
    physx::PxHeightFieldGeometry groundGeometry;
    physx::PxVec3 groundOrigin{0.0f};
    physx::PxBounds3 walkBounds = physx::PxBounds3::empty();
    int lastRow = 0, lastColumn = 0;
    physx::PxRigidStatic* triangleActor = nullptr;
    std::vector<physx::PxRigidStatic*> boxActors;
    std::vector<physx::PxRigidStatic*> interiorActors;
    physx::PxControllerManager* manager = nullptr;
    physx::PxController* controller = nullptr;
    physx::PxObstacleContext* npcObstacles = nullptr;
    struct NpcObstacle {
        physx::PxObstacleHandle handle = PX_INVALID_OBSTACLE_HANDLE;
        physx::PxVec3 feet{0.0f};
        bool seen = false;
    };
    std::vector<NpcObstacle> npcBodies;
    std::vector<TerrainPatch> relief;

    bool extensionsReady = false;
    static constexpr float standingHeight = 1.13f, lowHeight = 0.50f;
    float capsuleHeight = standingHeight;
    bool blockedAbove = false;
    bool grounded = false;
    float verticalSpeed = 0.0f;

    bool loadTriangleCollider(std::ifstream& file);

    bool loadBoxColliders(const char* path);


    bool loadInteriorColliders(const char* path);
    bool createWorldBoundary();
    void stepScene(float dt);

public:
    struct NpcBody {
        std::size_t actor;
        physx::PxVec3 feet;
    };
    void syncNpcBodies(const std::vector<NpcBody>& bodies);
    bool npcMoveClear(const physx::PxVec3& from, const physx::PxVec3& to) const;

    physx::PxBounds3 terrainBounds() const;

    bool sampleTerrain(float x, float z, float& height, float* rockExposure = nullptr) const;
    bool installTerrainRelief(const std::vector<physx::PxVec3>& points, const std::vector<physx::PxU32>& indices,
        std::vector<TerrainPatch> patches, const std::function<bool()>& uploadSurface);

    // A heightfield triangle stays between the heights of its three vertices.
    void terrainHeightRange(float x, float z, float span, float& low, float& high) const;

    bool sampleStandingGround(float x, float z, float& height, bool movingObstacles = false) const;
    bool addStaticBox(const physx::PxVec3& centre, const physx::PxVec3& halfExtents);
    bool clearMeleePath(const physx::PxVec3& from, const physx::PxVec3& to) const;
    std::unique_ptr<NpcRagdoll> startRagdoll(const RagdollRig::Segments& segments, const aiVector3D& push);
    void updateWhileFlying(float dt);

    // The door system owns the returned actor and releases it before this scene.
    physx::PxRigidDynamic* createDoorCollider(
        const physx::PxTransform& closedPose, const physx::PxVec3& half);

    bool doorPoseClear(const physx::PxTransform& pose, const physx::PxVec3& half) const;

    void moveDoorCollider(physx::PxRigidDynamic& actor, const physx::PxTransform& pose);

    PlayerPhysics() = default;
    PlayerPhysics(const PlayerPhysics&) = delete;
    PlayerPhysics& operator=(const PlayerPhysics&) = delete;

    bool start(const char* terrainPath, const char* collidersPath,
        const char* interiorsPath);

    bool trySetFeet(const physx::PxVec3& position, float maximumDrop = PX_MAX_F32);

    void updateStance(bool crouch, float dt);
    bool crouched() const { return capsuleHeight < standingHeight; }
    bool sneaking() const { return grounded && capsuleHeight == lowHeight; }
    bool needsHeadroom() const { return blockedAbove; }
    float eyeHeight() const { return 1.65f - (standingHeight - capsuleHeight); }

    void update(float vx, float vz, bool jump, float dt);

    physx::PxExtendedVec3 feet() const;

    bool isGrounded() const;

    ~PlayerPhysics();
};
