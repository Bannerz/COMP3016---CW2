#include "NpcRagdoll.h"

#include <algorithm>
#include <PxPhysicsAPI.h>

using namespace physx;

namespace {
PxVec3 physicsVector(const aiVector3D& v) { return {v.x, v.y, v.z}; }
aiVector3D renderVector(const PxVec3& v) { return {v.x, v.y, v.z}; }

aiMatrix4x4 renderTransform(const PxTransform& t)
{
    const PxMat33 r(t.q);
    return {r.column0.x, r.column1.x, r.column2.x, t.p.x,
        r.column0.y, r.column1.y, r.column2.y, t.p.y,
        r.column0.z, r.column1.z, r.column2.z, t.p.z,
        0.0f, 0.0f, 0.0f, 1.0f};
}
}

NpcRagdoll::~NpcRagdoll()
{
    for (auto* joint : joints) if (joint) joint->release();
    for (auto* body : bodies) if (body) body->release();
}

bool NpcRagdoll::start(PxPhysics& physics, PxScene& scene, PxMaterial& material,
    const RagdollRig::Segments& segments, const aiVector3D& push)
{
    const PxVec3 direction = physicsVector(push).getNormalized();
    for (std::size_t i = 0; i < bodies.size(); ++i) {
        const auto& part = RagdollRig::parts[i];
        const PxVec3 begin = physicsVector(segments[i].start);
        const PxVec3 end = physicsVector(segments[i].end);
        const PxVec3 span = end - begin;
        const float length = span.magnitude();
        if (!begin.isFinite() || !end.isFinite() || length < 0.015f || length > 1.25f) return false;

        const PxTransform transform((begin + end) * 0.5f,
            PxShortestRotation(PxVec3(1, 0, 0), span / length));
        auto* body = physics.createRigidDynamic(transform);
        if (!body) return false;
        bodies[i] = body;
        inverseStart[i] = renderTransform(transform.getInverse());
        const PxCapsuleGeometry capsule(part.radius, std::max(0.02f, length * 0.5f - part.radius * 0.55f));
        auto* shape = PxRigidActorExt::createExclusiveShape(*body, capsule, material,
            PxShapeFlag::eSIMULATION_SHAPE | PxShapeFlag::eVISUALIZATION);
        if (!shape || !PxRigidBodyExt::setMassAndUpdateInertia(*body, part.mass)) return false;
        shape->setSimulationFilterData(PxFilterData(0, collisionGroup, 0, 0));
        body->setLinearDamping(0.22f);
        body->setAngularDamping(1.2f);
        body->setMaxDepenetrationVelocity(2.0f);
        body->setSolverIterationCounts(12, 4);
        body->setLinearVelocity(direction * 1.25f + PxVec3(0, 0.12f, 0));
        body->setAngularVelocity(PxVec3(direction.z, 0, -direction.x) * 1.1f);
        scene.addActor(*body);

        if (part.parent < 0) continue;
        auto* parent = bodies[part.parent];
        const PxTransform pivot(begin, transform.q);
        auto* joint = PxD6JointCreate(physics, parent, parent->getGlobalPose().transformInv(pivot),
            body, transform.transformInv(pivot));
        if (!joint) return false;
        joints[i - 1] = joint;
        joint->setMotion(PxD6Axis::eSWING1, PxD6Motion::eLIMITED);
        joint->setMotion(PxD6Axis::eSWING2, PxD6Motion::eLIMITED);
        joint->setMotion(PxD6Axis::eTWIST, PxD6Motion::eLIMITED);
        joint->setSwingLimit(PxJointLimitCone(part.swingY, part.swingZ));
        joint->setTwistLimit(PxJointAngularLimitPair(-0.55f, 0.55f));
    }
    return true;
}

bool NpcRagdoll::sample(float dt, RagdollRig::Deltas& deltas, aiVector3D& low, aiVector3D& high)
{
    auto bounds = PxBounds3::empty();
    bool moving = false;
    for (std::size_t i = 0; i < bodies.size(); ++i) {
        const auto& body = *bodies[i];
        deltas[i] = renderTransform(body.getGlobalPose()) * inverseStart[i];
        bounds.include(body.getWorldBounds(1.0f));
        moving = moving || body.getLinearVelocity().magnitudeSquared() > 0.012f ||
            body.getAngularVelocity().magnitudeSquared() > 0.12f;
    }
    low = renderVector(bounds.minimum);
    high = renderVector(bounds.maximum);
    elapsed += dt;
    stillTime = moving ? 0.0f : stillTime + dt;
    return (elapsed > 0.85f && stillTime > 0.45f) || elapsed > 6.0f;
}
