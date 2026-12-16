#include "CollisionTriangles.h"
#include "PlayerPhysics.h"
#include "TerrainData.h"

namespace {
constexpr float npcRadius = 0.32f;
constexpr float npcHalfHeight = 0.52f;

float distanceToNpcSpineSquared(float x, float z, float low, float high, const physx::PxVec3& npcFeet)
{
    const float bottom = npcFeet.y + npcRadius;
    const float top = bottom + 2.0f * npcHalfHeight;
    const float gap = std::max({0.0f, bottom - high, low - top});
    const float dx = x - npcFeet.x, dz = z - npcFeet.z;
    return dx * dx + dz * dz + gap * gap;
}

class IgnoreController : public physx::PxQueryFilterCallback {
    const physx::PxRigidActor* controllerActor;

public:
    explicit IgnoreController(const physx::PxRigidActor* actor) : controllerActor(actor) {}

    physx::PxQueryHitType::Enum preFilter(const physx::PxFilterData&, const physx::PxShape*,
        const physx::PxRigidActor* actor, physx::PxHitFlags&) override
    {
        return actor == controllerActor ? physx::PxQueryHitType::eNONE : physx::PxQueryHitType::eBLOCK;
    }

    physx::PxQueryHitType::Enum postFilter(const physx::PxFilterData&, const physx::PxQueryHit&,
        const physx::PxShape*, const physx::PxRigidActor*) override
    {
        return physx::PxQueryHitType::eBLOCK;
    }
};
}

bool PlayerPhysics::loadTriangleCollider(std::ifstream& file)
{
    using namespace physx;

    std::vector<PxVec3> points;
    std::vector<PxU32> indices;
    if (!CollisionTriangles::read(file, points, indices)) {
        std::fprintf(stderr, "Invalid collision mesh\n");
        return false;
    }
    if (indices.empty()) return true;
    const auto pointCount = static_cast<PxU32>(points.size());
    const auto triangleCount = static_cast<PxU32>(indices.size() / 3);
    std::printf("Cooking %u collision triangles...\n", triangleCount);

    PxTriangleMeshDesc meshDesc;
    meshDesc.points.count = pointCount;
    meshDesc.points.stride = sizeof(PxVec3);
    meshDesc.points.data = points.data();
    meshDesc.triangles.count = triangleCount;
    meshDesc.triangles.stride = 3 * sizeof(PxU32);
    meshDesc.triangles.data = indices.data();

    PxCookingParams cooking(physics->getTolerancesScale());

    // Join collision vertices that are within 1 mm of each other.
    cooking.meshWeldTolerance = 0.001f;
    cooking.meshPreprocessParams |= PxMeshPreprocessingFlag::eWELD_VERTICES;

    PxTriangleMesh* mesh = PxCreateTriangleMesh(
        cooking, meshDesc, physics->getPhysicsInsertionCallback());
    if (!mesh) {
        std::fprintf(stderr, "PhysX could not cook the collision mesh\n");
        return false;
    }

    // The vertices are already in world space, so the actor needs no offset.
    triangleActor = PxCreateStatic(
        *physics,
        PxTransform(PxIdentity),
        PxTriangleMeshGeometry(
            mesh, PxMeshScale(), PxMeshGeometryFlag::eDOUBLE_SIDED),
        *material
    );
    mesh->release();

    if (!triangleActor) {
        std::fprintf(stderr, "Could not create the static triangle actor\n");
        return false;
    }

    scene->addActor(*triangleActor);
    std::printf("Loaded %u static collision triangles\n", triangleCount);
    return true;
}

bool PlayerPhysics::loadBoxColliders(const char* path)
{
    using namespace physx;

    std::ifstream file(path, std::ios::binary);

    PxU32 count = 0;
    if (!file.read(reinterpret_cast<char*>(&count), sizeof(count)) ||
        count > 100000) {
        std::fprintf(stderr, "Could not read collision boxes from %s\n", path);
        return false;
    }

    boxActors.reserve(count);

    for (PxU32 i = 0; i < count; ++i) {
        // The file stores centre X, Y, Z, then three half-extents.
        float box[6]{};
        if (!file.read(reinterpret_cast<char*>(box), sizeof(box))) {
            std::fprintf(stderr, "Collision file ended at box %u\n", i);
            return false;
        }

        if (!addStaticBox(PxVec3(box[0], box[1], box[2]), PxVec3(box[3], box[4], box[5]))) {
            std::fprintf(stderr, "Could not create collision box %u\n", i);
            return false;
        }
    }

    std::printf("Loaded %u static collision boxes\n", count);
    return loadTriangleCollider(file);
}

bool PlayerPhysics::addStaticBox(const physx::PxVec3& centre, const physx::PxVec3& halfExtents)
{
    using namespace physx;
    const PxBoxGeometry shape(halfExtents);
    if (!scene || !centre.isFinite() || !shape.isValid()) return false;
    PxRigidStatic* actor = PxCreateStatic(*physics, PxTransform(centre), shape, *material);
    if (!actor) return false;
    boxActors.push_back(actor);
    scene->addActor(*actor);
    return true;
}

bool PlayerPhysics::clearMeleePath(const physx::PxVec3& from, const physx::PxVec3& to) const
{
    using namespace physx;
    const PxVec3 delta = to - from;
    const float distance = delta.magnitude();
    if (!scene || distance <= 0.001f) return false;
    PxRaycastBuffer hit;
    const PxQueryFilterData scenery(PxQueryFlag::eSTATIC | PxQueryFlag::eDYNAMIC | PxQueryFlag::ePREFILTER);
    IgnoreController filter(controller ? controller->getActor() : nullptr);
    return !scene->raycast(from, delta / distance, distance, hit, PxHitFlag::eDEFAULT, scenery, &filter);
}

std::unique_ptr<NpcRagdoll> PlayerPhysics::startRagdoll(const RagdollRig::Segments& segments,
    const aiVector3D& push)
{
    if (!scene) return {};
    auto ragdoll = std::make_unique<NpcRagdoll>();
    if (!ragdoll->start(*physics, *scene, *material, segments, push)) return {};
    return ragdoll;
}

bool PlayerPhysics::loadInteriorColliders(const char* path)
{
    using namespace physx;

    std::ifstream file(path, std::ios::binary);
    auto read = [&file](auto& value) {
        return bool(file.read(reinterpret_cast<char*>(&value), sizeof(value)));
        };

    char magic[4]{};
    PxU32 version = 0;
    PxU32 meshCount = 0;

    if (!read(magic) || std::memcmp(magic, "PLYI", 4) != 0 ||
        !read(version) || version != 1 ||
        !read(meshCount) || meshCount > 1000) {
        std::fprintf(stderr, "Invalid building collision file: %s\n", path);
        return false;
    }

    static_assert(sizeof(PxVec3) == 3 * sizeof(float),
        "Building vertices are packed XYZ floats");

    PxCookingParams cooking(physics->getTolerancesScale());
    cooking.meshWeldTolerance = 0.001f;
    cooking.meshPreprocessParams |= PxMeshPreprocessingFlag::eWELD_VERTICES;

    for (PxU32 i = 0; i < meshCount; ++i) {
        PxU32 vertexCount = 0;
        PxU32 triangleCount = 0;

        if (!read(vertexCount) || !read(triangleCount) ||
            vertexCount == 0 || vertexCount > 2000000 ||
            triangleCount == 0 || triangleCount > 2000000) {
            return false;
        }

        std::vector<PxVec3> vertices(vertexCount);
        std::vector<PxU32> indices(triangleCount * 3);

        if (!file.read(reinterpret_cast<char*>(vertices.data()),
            vertices.size() * sizeof(PxVec3)) ||
            !file.read(reinterpret_cast<char*>(indices.data()),
                indices.size() * sizeof(PxU32))) {
            return false;
        }

        PxTriangleMeshDesc desc;
        desc.points.count = vertexCount;
        desc.points.stride = sizeof(PxVec3);
        desc.points.data = vertices.data();
        desc.triangles.count = triangleCount;
        desc.triangles.stride = 3 * sizeof(PxU32);
        desc.triangles.data = indices.data();

        // Release our reference after creating the actors for this mesh.
        // Their collision shapes keep the mesh alive.
        auto releaseMesh = [](PxTriangleMesh* mesh) { mesh->release(); };
        std::unique_ptr<PxTriangleMesh, decltype(releaseMesh)> mesh(
            PxCreateTriangleMesh(cooking, desc,
                physics->getPhysicsInsertionCallback()),
            releaseMesh);
        if (!mesh) {
            std::fprintf(stderr, "Could not cook building mesh %u\n", i);
            return false;
        }

        PxU32 instanceCount = 0;
        if (!read(instanceCount) || instanceCount > 10000) return false;

        for (PxU32 j = 0; j < instanceCount; ++j) {
            // Position XYZ, quaternion XYZW, then scale XYZ.
            float t[10]{};
            if (!read(t)) return false;

            PxVec3 position(t[0], t[1], t[2]);
            PxQuat rotation(t[3], t[4], t[5], t[6]);
            PxVec3 scale(t[7], t[8], t[9]);

            if (!position.isFinite() || !rotation.isUnit() ||
                !scale.isFinite() || scale.x <= 0 ||
                scale.y <= 0 || scale.z <= 0) {
                return false;
            }

            PxTriangleMeshGeometry shape(
                mesh.get(), PxMeshScale(scale),
                PxMeshGeometryFlag::eDOUBLE_SIDED);

            PxRigidStatic* actor = PxCreateStatic(
                *physics, PxTransform(position, rotation), shape, *material);
            if (!actor) return false;

            interiorActors.push_back(actor);
            scene->addActor(*actor);
        }
    }

    std::printf("Loaded %zu building colliders from %u shared meshes\n",
        interiorActors.size(), meshCount);
    return true;
}

physx::PxBounds3 PlayerPhysics::terrainBounds() const
{
    return ground ? ground->getWorldBounds(1.0f) : physx::PxBounds3::empty();
}

bool PlayerPhysics::createWorldBoundary()
{
    using namespace physx;
    const auto bounds = terrainBounds();
    constexpr float thickness = 0.7f;
    const auto extent = bounds.getExtents();
    const PxVec3 inset(std::min(65.0f, extent.x * 0.08f), 0,
        std::min(65.0f, extent.z * 0.08f));
    walkBounds = PxBounds3(bounds.minimum + inset, bounds.maximum - inset);
    const auto centre = walkBounds.getCenter();
    const auto size = walkBounds.getExtents();
    const float height = size.y + 45.0f;
    const auto wall = [&](const PxVec3& position, const PxBoxGeometry& shape) {
        auto* actor = PxCreateStatic(*physics, PxTransform(position), shape, *material);
        if (!actor) return false;
        scene->addActor(*actor);
        boxActors.push_back(actor);
        return true;
    };
    return wall(centre + PxVec3(size.x + thickness, 0, 0), PxBoxGeometry(thickness, height, size.z + thickness))
        && wall(centre - PxVec3(size.x + thickness, 0, 0), PxBoxGeometry(thickness, height, size.z + thickness))
        && wall(centre + PxVec3(0, 0, size.z + thickness), PxBoxGeometry(size.x + thickness, height, thickness))
        && wall(centre - PxVec3(0, 0, size.z + thickness), PxBoxGeometry(size.x + thickness, height, thickness));
}

bool PlayerPhysics::sampleTerrain(float x, float z, float& height, float* rockExposure) const
{
    if (!ground) return false;
    const float row = (x - groundOrigin.x) / groundGeometry.rowScale;
    const float column = (z - groundOrigin.z) / groundGeometry.columnScale;
    if (row < 0.0f || row >= lastRow || column < 0.0f || column >= lastColumn) {
        return false;
    }
    height = groundOrigin.y + groundGeometry.heightField->getHeight(row, column) * groundGeometry.heightScale;
    if (rockExposure) *rockExposure = 0;
    for (const auto& patch : relief) {
        float raised, rock = 0;
        if (patch.sample(x, z, raised, rockExposure ? &rock : nullptr) && raised > height) {
            height = raised;
            if (rockExposure) *rockExposure = rock;
        }
    }
    return true;
}

bool PlayerPhysics::installTerrainRelief(const std::vector<physx::PxVec3>& points,
    const std::vector<physx::PxU32>& indices, std::vector<TerrainPatch> patches,
    const std::function<bool()>& uploadSurface)
{
    using namespace physx;
    if (!scene || !relief.empty() || indices.empty()) return false;
    PxTriangleMeshDesc desc;
    desc.points.count = static_cast<PxU32>(points.size());
    desc.points.stride = sizeof(PxVec3);
    desc.points.data = points.data();
    desc.triangles.count = static_cast<PxU32>(indices.size() / 3);
    desc.triangles.stride = 3 * sizeof(PxU32);
    desc.triangles.data = indices.data();
    PxTriangleMesh* mesh = PxCreateTriangleMesh(PxCookingParams(physics->getTolerancesScale()), desc,
        physics->getPhysicsInsertionCallback());
    if (!mesh) return false;
    auto* surface = PxCreateStatic(*physics, PxTransform(PxIdentity), PxTriangleMeshGeometry(mesh), *material);
    mesh->release();
    if (!surface) return false;
    if (!uploadSurface()) {
        surface->release();
        return false;
    }
    scene->addActor(*surface);
    boxActors.push_back(surface);
    relief = std::move(patches);
    return true;
}

void PlayerPhysics::terrainHeightRange(float x, float z, float span, float& low, float& high) const
{
    if (!ground) {
        low = high = 0.0f;
        return;
    }
    const auto gridIndex = [](float value, int limit) {
        return std::max(0, std::min(static_cast<int>(value), limit));
    };
    const int left = gridIndex(std::floor((x - groundOrigin.x) / groundGeometry.rowScale), lastRow);
    const int right = gridIndex(std::ceil((x + span - groundOrigin.x) / groundGeometry.rowScale), lastRow);
    const int back = gridIndex(std::floor((z - groundOrigin.z) / groundGeometry.columnScale), lastColumn);
    const int front = gridIndex(std::ceil((z + span - groundOrigin.z) / groundGeometry.columnScale), lastColumn);
    low = PX_MAX_F32;
    high = -PX_MAX_F32;
    for (int row = left; row <= right; ++row) {
        for (int column = back; column <= front; ++column) {
            const auto& sample = groundGeometry.heightField->getSample(row, column);
            const float y = groundOrigin.y + sample.height * groundGeometry.heightScale;
            low = std::min(low, y);
            high = std::max(high, y);
        }
    }
    for (const auto& patch : relief) {
        if (x + span >= patch.minX && x <= patch.minX + (patch.width - 1) * patch.step &&
            z + span >= patch.minZ && z <= patch.minZ + (patch.depth - 1) * patch.step)
            high = std::max(high, patch.maximum);
    }
}

bool PlayerPhysics::sampleStandingGround(float x, float z, float& height, bool movingObstacles) const
{
    using namespace physx;
    float terrainHeight = 0.0f;
    if (!scene || !sampleTerrain(x, z, terrainHeight)) return false;

    // Sutton's raised deck crosses the shoreline. A terrain-height ray starts
    // below its paving. Probe the deck first, including over the water, but
    // keep the normal short probe elsewhere so we never select an upper storey.
    const PxQueryFilterData scenery(PxQueryFlag::eSTATIC);
    PxRaycastBuffer floor;
    const PxVec3 down(0,-1,0);
    const bool quay = (x>=218 && x<=289 && z>=46 && z<=216) ||
        (x>=211 && x<=242 && z>=187 && z<=195);
    const bool jetty = (x>=279 && x<=302 && z>=80.97f && z<=85.03f) ||
        (x>=269 && x<=297 && z>=159.75f && z<=164.25f);
    const bool deck = (quay || jetty) && terrainHeight<=3.2f &&
        scene->raycast({x,3.3f,z},down,1.9f,floor,PxHitFlag::eDEFAULT,scenery);
    if (!deck && (terrainHeight<.45f || !scene->raycast({x,terrainHeight+.65f,z},down,
            .9f,floor,PxHitFlag::eDEFAULT,scenery))) return false;
    if (floor.block.normal.y < .85f) return false;

    PxOverlapBuffer obstacle;
    const PxTransform body(PxVec3(x, floor.block.position.y + 0.99f, z));
    auto obstacleFlags = PxQueryFlag::eSTATIC | PxQueryFlag::eANY_HIT;
    if (movingObstacles) obstacleFlags |= PxQueryFlag::eDYNAMIC;
    const PxQueryFilterData anyObstacle(obstacleFlags);
    if (scene->overlap(PxBoxGeometry(0.52f, 0.86f, 0.42f), body, obstacle, anyObstacle)) return false;

    height = floor.block.position.y;
    return true;
}

physx::PxRigidDynamic* PlayerPhysics::createDoorCollider(
    const physx::PxTransform& closedPose, const physx::PxVec3& half)
{
    using namespace physx;
    if (!scene || !closedPose.isValid() || !PxBoxGeometry(half).isValid()) {
        return nullptr;
    }

    auto* actor = physics->createRigidDynamic(closedPose);
    if (!actor) return nullptr;

    actor->setRigidBodyFlag(PxRigidBodyFlag::eKINEMATIC, true);
    actor->setActorFlag(PxActorFlag::eDISABLE_GRAVITY, true);
    if (!PxRigidActorExt::createExclusiveShape(*actor, PxBoxGeometry(half), *material)) {
        actor->release();
        return nullptr;
    }
    scene->addActor(*actor);
    return actor;
}

bool PlayerPhysics::doorPoseClear(const physx::PxTransform& pose, const physx::PxVec3& half) const
{
    using namespace physx;
    const auto* capsule = static_cast<const PxCapsuleController*>(controller);
    const auto centre = capsule->getPosition();

    // A standalone PhysX capsule points along X. Rotate it upright.
    const PxTransform playerPose(
        PxVec3(static_cast<float>(centre.x), static_cast<float>(centre.y),
            static_cast<float>(centre.z)),
        PxQuat(PxHalfPi, PxVec3(0, 0, 1))
    );
    return !PxGeometryQuery::overlap(PxBoxGeometry(half), pose,
        PxCapsuleGeometry(capsule->getRadius(), capsule->getHeight() * 0.5f),
        playerPose);
}

void PlayerPhysics::moveDoorCollider(physx::PxRigidDynamic& actor, const physx::PxTransform& pose)
{
    actor.setGlobalPose(pose);
    controller->invalidateCache();
}

bool PlayerPhysics::start(const char* terrainPath, const char* collidersPath,
    const char* interiorsPath)
{
    using namespace physx;

    TerrainData terrain;
    if (!terrain.load(terrainPath)) return false;
    const auto width = terrain.width, depth = terrain.depth;
    const float minX = terrain.minX, minZ = terrain.minZ, stepX = terrain.stepX, stepZ = terrain.stepZ;
    const auto& heights = terrain.heights;

    foundation = PxCreateFoundation(PX_PHYSICS_VERSION, allocator, errors);
    if (!foundation) return false;

    PxTolerancesScale scale;
    physics = PxCreatePhysics(PX_PHYSICS_VERSION, *foundation, scale);
    if (!physics) return false;

    extensionsReady = PxInitExtensions(*physics, nullptr);
    if (!extensionsReady) return false;

    dispatcher = PxDefaultCpuDispatcherCreate(2);
    if (!dispatcher) return false;

    PxSceneDesc sceneDesc(scale);
    sceneDesc.cpuDispatcher = dispatcher;
    sceneDesc.gravity = PxVec3(0.0f, -9.81f, 0.0f);
    sceneDesc.filterShader = [](PxFilterObjectAttributes a, PxFilterData aData,
        PxFilterObjectAttributes b, PxFilterData bData, PxPairFlags& flags,
        const void* block, PxU32 size) -> PxFilterFlags {
        // Suppress limb collisions within and between ragdolls. Keep scenery contacts.
        if (aData.word1 == NpcRagdoll::collisionGroup && bData.word1 == NpcRagdoll::collisionGroup)
            return PxFilterFlag::eSUPPRESS;
        return PxDefaultSimulationFilterShader(a, aData, b, bData, flags, block, size);
    };
    scene = physics->createScene(sceneDesc);
    material = physics->createMaterial(0.6f, 0.6f, 0.0f);
    if (!scene || !material) return false;

    // The file is ordered by Z then X. PhysX expects X then Z here.
    // Store height in centimetres, then scale it back to metres.
    std::vector<PxHeightFieldSample> samples(heights.size());
    for (PxU32 x = 0; x < width; ++x) {
        for (PxU32 z = 0; z < depth; ++z) {
            auto& sample = samples[x * depth + z];
            sample.height = static_cast<PxI16>(
                std::lround(heights[z * width + x] * 100.0f));
            sample.materialIndex0 = 0;
            sample.materialIndex1 = 0;
            sample.clearTessFlag();
        }
    }

    PxHeightFieldDesc fieldDesc;
    fieldDesc.nbRows = width;
    fieldDesc.nbColumns = depth;
    fieldDesc.samples.data = samples.data();
    fieldDesc.samples.stride = sizeof(PxHeightFieldSample);

    PxHeightField* field = PxCreateHeightField(
        fieldDesc, physics->getPhysicsInsertionCallback());
    if (!field) return false;

    groundGeometry = PxHeightFieldGeometry(field, PxMeshGeometryFlags(), 0.01f, stepX, stepZ);
    groundOrigin = PxVec3(minX, 0, minZ);
    lastRow = width - 1;
    lastColumn = depth - 1;
    ground = PxCreateStatic(*physics, PxTransform(groundOrigin), groundGeometry, *material);
    field->release();
    if (!ground) return false;
    scene->addActor(*ground);

    if (!loadBoxColliders(collidersPath)) return false;

    manager = PxCreateControllerManager(*scene);
    if (!manager) return false;

    if (!loadInteriorColliders(interiorsPath)) return false;
    if (!createWorldBoundary()) return false;

    PxCapsuleControllerDesc capsule;
    capsule.radius = 0.28f;
    capsule.height = standingHeight;
    capsule.contactOffset = 0.025f;
    capsule.stepOffset = 0.3f;
    capsule.slopeLimit = 0.67f;
    capsule.material = material;
    controller = manager->createController(capsule);
    if (!controller) return false;
    npcObstacles = manager->createObstacleContext();
    if (!npcObstacles) return false;

    // Start above the exported farm spawn and let the capsule settle.
    controller->setFootPosition(PxExtendedVec3(-560.0, 10.5, -190.0));
    return true;
}

bool PlayerPhysics::trySetFeet(const physx::PxVec3& position, float maximumDrop)
{
    using namespace physx;

    if (!controller || !position.isFinite()) return false;
    constexpr float clearance = 0.4f;
    if (position.x < walkBounds.minimum.x + clearance || position.x > walkBounds.maximum.x - clearance ||
        position.z < walkBounds.minimum.z + clearance || position.z > walkBounds.maximum.z - clearance)
        return false;

    const auto* capsule = static_cast<const PxCapsuleController*>(controller);
    const PxCapsuleGeometry geometry(capsule->getRadius(), capsule->getHeight() * 0.5f);
    const float footToCentre = geometry.radius + geometry.halfHeight + capsule->getContactOffset();
    const PxTransform pose(position + PxVec3(0.0f, footToCentre, 0.0f),
        PxQuat(PxHalfPi, PxVec3(0, 0, 1)));
    const float distance = std::min(maximumDrop, pose.p.y - ground->getWorldBounds(1.0f).minimum.y);
    if (distance <= 0.0f) return false;

    IgnoreController filter(controller->getActor());

    // Check that the capsule fits at the camera and has a surface below it.
    // Start at the camera's height and let gravity handle any descent.
    const PxQueryFilterData query(PxQueryFlag::eSTATIC | PxQueryFlag::eDYNAMIC |
        PxQueryFlag::ePREFILTER);
    PxSweepBuffer below;
    if (!scene->sweep(geometry, pose, PxVec3(0, -1, 0), distance,
        below, PxHitFlag::eDEFAULT, query, &filter) || below.block.hadInitialOverlap()) {
        return false;
    }
    const float separation = geometry.radius + capsule->getContactOffset() + npcRadius;
    for (const auto& npc : npcBodies) {
        if (npc.handle != PX_INVALID_OBSTACLE_HANDLE && distanceToNpcSpineSquared(position.x, position.z,
            pose.p.y - geometry.halfHeight - below.block.distance, pose.p.y + geometry.halfHeight,
            npc.feet) < separation * separation) return false;
    }

    if (!controller->setFootPosition(PxExtendedVec3(position.x, position.y, position.z))) {
        return false;
    }
    controller->invalidateCache();
    grounded = false;
    verticalSpeed = 0.0f;
    return true;
}

void PlayerPhysics::syncNpcBodies(const std::vector<NpcBody>& bodies)
{
    using namespace physx;
    if (!npcObstacles) return;
    // Controller obstacles block movement without entering scene raycasts or ragdoll simulation.
    for (const auto& body : bodies) {
        if (body.actor >= npcBodies.size()) npcBodies.resize(body.actor + 1);
        auto& entry = npcBodies[body.actor];
        entry.seen = true;
        if (entry.handle != PX_INVALID_OBSTACLE_HANDLE && entry.feet == body.feet) continue;
        entry.feet = body.feet;
        PxCapsuleObstacle capsule;
        capsule.mPos = PxExtendedVec3(body.feet.x, body.feet.y + npcRadius + npcHalfHeight, body.feet.z);
        capsule.mRot = PxQuat(PxHalfPi, PxVec3(0, 0, 1));
        capsule.mRadius = npcRadius;
        capsule.mHalfHeight = npcHalfHeight;
        if (entry.handle == PX_INVALID_OBSTACLE_HANDLE) entry.handle = npcObstacles->addObstacle(capsule);
        else npcObstacles->updateObstacle(entry.handle, capsule);
    }
    for (auto& body : npcBodies) {
        if (!body.seen && body.handle != PX_INVALID_OBSTACLE_HANDLE) {
            npcObstacles->removeObstacle(body.handle);
            body.handle = PX_INVALID_OBSTACLE_HANDLE;
        }
        body.seen = false;
    }
}

bool PlayerPhysics::npcMoveClear(const physx::PxVec3& from, const physx::PxVec3& to) const
{
    const auto* capsule = static_cast<const physx::PxCapsuleController*>(controller);
    const auto centre = capsule->getPosition();
    const float half = capsule->getHeight() * 0.5f;
    const float low = static_cast<float>(centre.y) - half, high = static_cast<float>(centre.y) + half;
    const float x = static_cast<float>(centre.x), z = static_cast<float>(centre.z);
    const float separation = capsule->getRadius() + capsule->getContactOffset() + npcRadius;
    const float next = distanceToNpcSpineSquared(x, z, low, high, to);
    return next >= separation * separation || next >= distanceToNpcSpineSquared(x, z, low, high, from);
}

void PlayerPhysics::updateStance(bool crouch, float dt)
{
    using namespace physx;
    if (!controller || dt <= 0) return;
    blockedAbove = false;
    const float target = crouch ? lowHeight : standingHeight;
    if (target == capsuleHeight) return;
    if (!crouch) {
        // Sweep only the extra head space. A full-body overlap would catch the floor.
        const auto* capsule = static_cast<const PxCapsuleController*>(controller);
        const auto foot = feet();
        const float radius = capsule->getRadius() + capsule->getContactOffset();
        const PxVec3 head(float(foot.x), float(foot.y)+radius+capsuleHeight, float(foot.z));
        const float rise = standingHeight - capsuleHeight;
        IgnoreController filter(controller->getActor());
        const PxQueryFilterData query(PxQueryFlag::eSTATIC | PxQueryFlag::eDYNAMIC |
            PxQueryFlag::ePREFILTER | PxQueryFlag::eANY_HIT);
        PxSweepBuffer hit;
        blockedAbove = scene->sweep(PxSphereGeometry(radius), PxTransform(head),
            PxVec3(0,1,0), rise, hit, PxHitFlag::eDEFAULT, query, &filter);
        for (const auto& npc : npcBodies) {
            if (npc.handle != PX_INVALID_OBSTACLE_HANDLE &&
                distanceToNpcSpineSquared(head.x,head.z,head.y,head.y+rise,npc.feet) <
                    (radius+npcRadius)*(radius+npcRadius)) {
                blockedAbove = true;
                break;
            }
        }
        if (blockedAbove) return;
    }
    const float change = 3.5f * dt;
    capsuleHeight = crouch ? std::max(target,capsuleHeight-change) : std::min(target,capsuleHeight+change);
    controller->resize(capsuleHeight); // PhysX preserves the foot position.
    controller->invalidateCache();
}

void PlayerPhysics::update(float vx, float vz, bool jump, float dt)
{
    using namespace physx;

    if (dt <= 0.0f) return;
    if (jump && grounded && !crouched()) verticalSpeed = 5.0f;

    // Split long frames into smaller moves for steadier collision.
    for (float remaining = std::min(dt, 0.1f); remaining > 1e-6f;) {
        const float step = std::min(remaining, 1.0f / 60.0f);
        remaining -= step;
        verticalSpeed = std::max(verticalSpeed - 9.81f * step, -40.0f);

        constexpr float minimumMove = 0.0005f;
        float verticalMove = verticalSpeed * step;
        // At high frame rates gravity alone can produce a move below PhysX's
        // minimum distance. Keep testing the ground while we have support.
        if (grounded && verticalSpeed <= 0.0f)
            verticalMove = std::min(verticalMove, -2.0f * minimumMove);
        const PxVec3 travel(vx * step, verticalMove, vz * step);
        const bool followingGround = grounded && verticalSpeed <= 0.0f && !jump;
        PxControllerCollisionFlags hit = controller->move(
            travel,
            minimumMove, step, PxControllerFilters(), npcObstacles);

        // Gravity alone drops less than a sprinting capsule travels down a slope.
        const float horizontal = std::sqrt(travel.x * travel.x + travel.z * travel.z);
        if (followingGround && horizontal > minimumMove &&
            !hit.isSet(PxControllerCollisionFlag::eCOLLISION_DOWN)) {
            const float snap = std::min(0.16f, horizontal * 0.85f + 0.015f);
            hit |= controller->move(PxVec3(0, -snap, 0), minimumMove, step, PxControllerFilters(), npcObstacles);
        }
        grounded = hit.isSet(PxControllerCollisionFlag::eCOLLISION_DOWN);
        if (grounded && verticalSpeed < 0.0f) verticalSpeed = 0.0f;
        if (hit.isSet(PxControllerCollisionFlag::eCOLLISION_UP) &&
            verticalSpeed > 0.0f) {
            verticalSpeed = 0.0f;
        }

        stepScene(step);
    }
}

void PlayerPhysics::stepScene(float dt)
{
    scene->simulate(dt);
    scene->fetchResults(true);
}

void PlayerPhysics::updateWhileFlying(float dt)
{
    for (float remaining = std::min(dt, 0.1f); remaining > 1e-6f;) {
        const float step = std::min(remaining, 1.0f / 60.0f);
        remaining -= step;
        stepScene(step);
    }
}

physx::PxExtendedVec3 PlayerPhysics::feet() const
{
    return controller->getFootPosition();
}

bool PlayerPhysics::isGrounded() const
{
    return grounded;
}

PlayerPhysics::~PlayerPhysics()
{
    if (npcObstacles) npcObstacles->release();
    if (manager) manager->release();
    if (ground) ground->release();

    if (triangleActor) triangleActor->release();

    if (material) material->release();
    for (auto* actor : boxActors) {
        actor->release();
    }

    for (auto* actor : interiorActors) {
        actor->release();
    }

    if (scene) scene->release();
    if (dispatcher) dispatcher->release();
    if (extensionsReady) PxCloseExtensions();
    if (physics) physics->release();
    if (foundation) foundation->release();
}
