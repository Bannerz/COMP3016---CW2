#define GLEW_STATIC
#include "CampCombat.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <locale>
#include <sstream>
#include "PlayerLocomotion.h"
#include "Peasants.h"
#include "SmithQuest.h"

namespace {
struct Attack {
    float damage, reach, aimCosine, duration, contact;
};
constexpr Attack sword{30.0f, 2.45f, 0.78f, 0.57f, 0.22f};
constexpr Attack fist{14.0f, 1.62f, 0.86f, 0.42f, 0.14f};
constexpr float windupTime = 0.58f;
constexpr float campX = SmithQuest::campX;
constexpr float campZ = SmithQuest::campZ;
using Reaction = NpcCombatant::Reaction;

float distanceXZ(const aiVector3D& a, const aiVector3D& b)
{
    return std::hypot(a.x - b.x, a.z - b.z);
}

float smoothUnit(float value)
{
    const float t = std::max(0.0f, std::min(1.0f, value));
    return t * t * (3.0f - 2.0f * t);
}

void flinchAway(NpcCombatant& npc, const aiVector3D& push, float duration)
{
    npc.flinch = npc.flinchDuration = duration;
    npc.flinchDirection = push;
}
}

const std::array<CampCombat::GuardPost, 4> CampCombat::guardPosts{{
    {"assets/people/runtime/bandit_swordsman.glb", -2.8f, 1.7f, 0.0f, 150.0f},
    {"assets/people/runtime/bandit_clubman.glb", 3.2f, 2.8f, 0.6f, 150.0f},
    {"assets/people/runtime/bandit_swordsman.glb", 4.5f, -2.0f, 1.3f, 120.0f},
    // The lookout covers the trail on the far side of the clearing.
    {"assets/people/runtime/bandit_clubman.glb", -9.0f, 12.0f, 0.2f, 90.0f}
}};

void CampCombat::load(MapPreview& map, const PlayerPhysics& player)
{
    for (std::size_t i = 0; i < bandits.size(); ++i) {
        const auto& post = guardPosts[i];
        aiVector3D point{campX + post.offsetX, 0.0f, campZ + post.offsetZ};
        if (!player.sampleStandingGround(point.x, point.z, point.y)) continue;
        aiMatrix4x4 transform;
        aiMatrix4x4::Translation(point, transform);
        std::vector<MapPreview::AnimatedActor> actors;
        if (!map.loadInstances(post.model, {transform}, &actors) || actors.empty() || !actors.front().count)
            continue;
        auto& bandit = bandits[i];
        bandit.actor = actors.front();
        bandit.home = bandit.position = point;
        bandit.yaw = post.yaw;
        bandit.health = post.health;
        pose(map, bandit, true);
    }
    std::printf("Camp bandits: %d of %zu loaded\n", remaining(), bandits.size());
}

void CampCombat::loadTownGuards(MapPreview& map, const PlayerPhysics& player)
{
    std::ifstream posts("assets/people/TownGuardPosts.txt");
    if (!posts) {
        std::fprintf(stderr, "Cannot read the town guard posts.\n");
        return;
    }
    struct Post { aiVector3D position; float yaw; };
    std::vector<Post> valid;
    std::vector<aiMatrix4x4> placements;
    std::string line;
    for (unsigned number = 1; std::getline(posts, line); ++number) {
        std::istringstream row(line);
        row.imbue(std::locale::classic());
        row >> std::ws;
        if (row.eof() || row.peek() == '#') continue;
        Post post{};
        if (!(row >> post.position.x >> post.position.z >> post.yaw) ||
            !std::isfinite(post.position.x) || !std::isfinite(post.position.z) || !std::isfinite(post.yaw) ||
            !player.sampleStandingGround(post.position.x, post.position.z, post.position.y)) {
            std::fprintf(stderr, "Invalid town guard post on line %u.\n", number);
            continue;
        }
        post.yaw *= 0.01745329252f;
        aiMatrix4x4 translation;
        aiMatrix4x4::Translation(post.position, translation);
        placements.push_back(translation);
        valid.push_back(post);
    }
    std::vector<MapPreview::AnimatedActor> actors;
    if (placements.empty() || !map.loadInstances("assets/people/runtime/town_guard.glb", placements, &actors) ||
        actors.size() != valid.size()) return;
    for (std::size_t i = 0; i < actors.size(); ++i) {
        if (!actors[i].count) continue;
        townGuards.emplace_back();
        auto& post = townGuards.back();
        auto& guard = post.fighter;
        guard.actor = actors[i];
        guard.home = guard.position = valid[i].position;
        post.postYaw = guard.yaw = valid[i].yaw;
        guard.health = 180.0f;
        pose(map, guard, true);
    }
    std::printf("Town watch: %zu guards stationed\n", townGuards.size());
}

const char* CampCombat::crimeStatus() const
{
    switch (wanted) {
    case Crime::Assault: return "Wanted for assault";
    case Crime::Murder: return "Wanted for murder";
    default: return nullptr;
    }
}

void CampCombat::startSwing(PlayerLocomotion& locomotion, bool withSword)
{
    if (swinging || guarding || !locomotion.spendAttackStamina(withSword)) return;
    swingElapsed = 0.0f;
    swinging = true;
    swordSwing = withSword;
    if (!withSword) leftPunch = !leftPunch;
}

const char* CampCombat::guardFeedback() const
{
    if (guardBreak > 0.0f) return "Guard broken";
    if (blockedFlash > 0.0f) return partialBlock ? "Partial block" : "Blocked";
    return nullptr;
}

float CampCombat::swingAngle() const
{
    if (!swinging || !swordSwing) return 0.0f;
    const float windupEnd = 0.10f;
    const float followThrough = 0.34f;
    if (swingElapsed < windupEnd) return -0.72f * swingElapsed / windupEnd;
    if (swingElapsed < followThrough) {
        const float slash = (swingElapsed - windupEnd) / (followThrough - windupEnd);
        return -0.72f + slash * 2.15f;
    }
    return 1.43f * (sword.duration - swingElapsed) / (sword.duration - followThrough);
}

float CampCombat::punchExtension() const
{
    if (!punching()) return 0.0f;
    if (swingElapsed <= fist.contact) return smoothUnit(swingElapsed / fist.contact);
    return smoothUnit((fist.duration - swingElapsed) / (fist.duration - fist.contact));
}

void CampCombat::pose(MapPreview& map, const NpcCombatant& npc, bool armed)
{
    aiMatrix4x4 translation, facing, tilt;
    float pitch = 0.0f;
    NpcActionPose action;
    action.leftPunch = npc.leftPunch;
    if (npc.health <= 0.0f) pitch = -1.52f * npc.fall;
    else if (npc.flinch > 0.0f) {
        const float elapsed = npc.flinchDuration - npc.flinch;
        const float amount = smoothUnit(elapsed / 0.06f) *
            smoothUnit(npc.flinch / (npc.flinchDuration - 0.06f));
        const float sy = std::sin(npc.yaw), cy = std::cos(npc.yaw);
        const auto& push = npc.flinchDirection;
        action.recoil = {amount * (cy * push.x - sy * push.z), 0.0f,
            amount * (sy * push.x + cy * push.z)};
        action.recoilTime = elapsed / npc.flinchDuration;
    } else if (npc.windup > 0.0f) {
        const float charge = 1.0f - npc.windup / windupTime;
        if (armed) {
            pitch = -0.20f * charge;
            action.weaponSwing = -1.25f * charge;
        } else {
            action.punchBlend = smoothUnit(charge / 0.47f);
            action.punchReach = smoothUnit((charge - 0.59f) / 0.41f);
            action.punchTime = .60f * charge;
        }
    } else if (npc.recovery > 0.55f) {
        const float followThrough = (npc.recovery - 0.55f) / 0.45f;
        if (armed) {
            pitch = 0.28f * followThrough;
            action.weaponSwing = followThrough;
        } else {
            action.punchBlend = smoothUnit(followThrough / 0.6f);
            action.punchReach = smoothUnit((followThrough - 0.34f) / 0.66f);
            action.punchTime = 1.0f - .40f * followThrough;
        }
    }
    aiMatrix4x4::Translation(npc.position, translation);
    aiMatrix4x4::RotationY(npc.yaw, facing);
    aiMatrix4x4::RotationX(pitch, tilt);
    map.setActorPose(npc.actor, translation * facing * tilt, npc.walkTime, npc.walkBlend, action);
}

bool CampCombat::move(NpcCombatant& npc, const aiVector3D& target, float speed, float dt,
    const PlayerPhysics& player, bool armed, bool playerOnFoot) const
{
    const float distance = distanceXZ(target, npc.position);
    if (distance < 0.12f) return false;
    const float heading = std::atan2(target.x - npc.position.x, target.z - npc.position.z);
    const float step = std::min(distance, speed * dt);
    for (float turn : {0.0f, 0.78f, -0.78f, 1.40f, -1.40f}) {
        const float direction = heading + turn;
        aiVector3D next = npc.position;
        next.x += std::sin(direction) * step;
        next.z += std::cos(direction) * step;
        const auto blocks = [&](const NpcCombatant& other) {
            return &other != &npc && other.health > 0.0f &&
                std::abs(npc.position.y - other.position.y) < 1.5f &&
                distanceXZ(next, other.position) < 0.85f &&
                distanceXZ(next, other.position) < distanceXZ(npc.position, other.position);
        };
        if (armed && (std::any_of(bandits.begin(), bandits.end(), blocks) ||
            std::any_of(townGuards.begin(), townGuards.end(), [&](const TownGuard& guard) {
                return blocks(guard.fighter);
            }))) continue;
        if (!player.sampleStandingGround(next.x, next.z, next.y, true) ||
            std::abs(next.y - npc.position.y) > 0.35f) continue;
        if (playerOnFoot && !player.npcMoveClear({npc.position.x, npc.position.y, npc.position.z},
            {next.x, next.y, next.z})) continue;
        if (armed && !player.clearMeleePath({npc.position.x, npc.position.y + 1.0f, npc.position.z},
            {next.x, next.y + 1.0f, next.z})) continue;
        npc.position = next;
        npc.yaw = direction;
        npc.walkTime += step / 1.05f;
        return true;
    }
    return false;
}

void CampCombat::hit(const aiVector3D& eye, float yaw, float pitch, PlayerPhysics& player,
    MapPreview& map, Peasants& peasants)
{
    const aiVector3D forward(std::sin(yaw) * std::cos(pitch), -std::sin(pitch),
        -std::cos(yaw) * std::cos(pitch));
    NpcCombatant* target = nullptr;
    enum class Target { Bandit, Civilian, Guard };
    Target role = Target::Bandit;
    const auto& attack = swordSwing ? sword : fist;
    float nearest = attack.reach;
    const auto consider = [&](NpcCombatant& npc, Target kind) {
        if (npc.health <= 0.0f) return;
        const auto torso = npc.position + aiVector3D(0.0f, 1.25f, 0.0f);
        const auto delta = torso - eye;
        const float length = delta.Length();
        if (length <= 0.01f || length >= nearest || forward * delta < attack.aimCosine * length) return;
        if (!player.clearMeleePath({eye.x, eye.y, eye.z}, {torso.x, torso.y, torso.z})) return;
        nearest = length;
        target = &npc;
        role = kind;
    };
    for (auto& bandit : bandits) consider(bandit, Target::Bandit);
    for (auto& guard : townGuards) consider(guard.fighter, Target::Guard);
    peasants.visitCombatants([&](NpcCombatant& npc, bool) { consider(npc, Target::Civilian); });
    if (!target) return;
    const float previousHealth = target->health;
    const aiVector3D push(std::sin(yaw), 0.0f, -std::cos(yaw));
    target->health = std::max(0.0f, previousHealth - attack.damage);
    target->windup = 0.0f;
    flinchAway(*target, push, 0.38f);
    target->recovery = 0.55f;
    hitFlash = 0.20f;
    const auto torso = target->position + aiVector3D(0.0f, 1.25f, 0.0f);
    const auto towardTarget = aiVector3D(torso - eye).Normalize();
    hitPoint = torso - towardTarget * 0.24f;
    const aiVector3D cameraRight(std::cos(yaw), 0.0f, std::sin(yaw));
    hitDirection = (forward * 0.45f - cameraRight * 0.85f).Normalize();
    hitPending = swordSwing;
    if (target->health <= 0.0f) {
        RagdollRig::Segments segments;
        if (map.ragdollSegments(target->actor, segments)) {
            target->ragdoll = player.startRagdoll(segments, push);
        }
        if (target->ragdoll) map.beginRagdoll(target->actor);
        else map.setActorFrozen(target->actor, true);
    }
    if (role == Target::Bandit && previousHealth > attack.damage && target->health > 0.0f &&
        target->health <= attack.damage && std::bernoulli_distribution(0.30)(morale)) {
        target->reaction = Reaction::Flee;
        target->reactionTime = 0.85f;
    }
    if (role == Target::Civilian) peasants.provoke(*target);
    const auto sawAttack = [&](const NpcCombatant& npc, float sightRange) {
        constexpr float sightCosine = 0.34f; // About 70 degrees either side of where the NPC is facing.
        if (&npc == target || npc.health <= 0.0f ||
            (npc.position - target->position).SquareLength() > sightRange * sightRange) return false;
        const aiVector3D towardHit(hitPoint.x - npc.position.x, 0.0f, hitPoint.z - npc.position.z);
        const aiVector3D facing(std::sin(npc.yaw), 0.0f, std::cos(npc.yaw));
        if (facing * towardHit < sightCosine * towardHit.Length()) return false;
        const physx::PxVec3 witnessEye(npc.position.x, npc.position.y + 1.55f, npc.position.z);
        return player.clearMeleePath(witnessEye, {hitPoint.x, hitPoint.y, hitPoint.z}) &&
            player.clearMeleePath(witnessEye, {eye.x, eye.y, eye.z});
    };
    const auto rallyWitness = [](NpcCombatant& npc) {
        npc.reaction = Reaction::Fight;
        npc.reactionTime = 14.0f;
    };
    for (auto& bandit : bandits)
        if (sawAttack(bandit, 10.0f)) rallyWitness(bandit);
    // A surviving victim or a civilian who sees the blow can call for help.
    std::vector<aiVector3D> reports;
    if (role != Target::Bandit && target->health > 0.0f) reports.push_back(target->position);
    peasants.visitCombatants([&](NpcCombatant& npc, bool) {
        if (!sawAttack(npc, 10.0f)) return;
        rallyWitness(npc);
        if (role != Target::Bandit) reports.push_back(npc.position);
    });
    if (role == Target::Bandit) return;

    const Crime crime = target->health > 0.0f ? Crime::Assault : Crime::Murder;
    for (auto& post : townGuards) {
        const auto& guard = post.fighter;
        if (guard.health > 0.0f && sawAttack(guard, 20.0f)) reports.push_back(guard.position);
    }
    const float callRange = crime == Crime::Murder ? 48.0f : 34.0f;
    for (auto& post : townGuards) {
        auto& guard = post.fighter;
        if (guard.health <= 0.0f) continue;
        if (!std::any_of(reports.begin(), reports.end(), [&](const aiVector3D& reporter) {
            return (guard.position - reporter).SquareLength() <= callRange * callRange;
        })) continue;
        post.crime = std::max(post.crime, crime);
        guard.reaction = Reaction::Fight;
        guard.reactionTime = post.crime == Crime::Murder ? 48.0f : 24.0f;
    }
}

bool CampCombat::takeHitEffect(aiVector3D& point, aiVector3D& direction)
{
    if (!hitPending) return false;
    point = hitPoint;
    direction = hitDirection;
    hitPending = false;
    return true;
}

void CampCombat::receiveStrike(NpcCombatant& npc, const Defender& defender, bool armed)
{
    const aiVector3D towardAttacker(npc.position.x - defender.feet.x, 0.0f, npc.position.z - defender.feet.z);
    const float distance = towardAttacker.Length();
    if (guarding && distance > 0.01f && defender.forward * towardAttacker >= 0.5f * distance) {
        static constexpr float feedbackTime = 0.55f;
        if (defender.locomotion.spendBlockStamina(armed)) {
            blockedFlash = feedbackTime;
            partialBlock = armed && !swordGuard;
            if (partialBlock) {
                health = std::max(0.0f, health - 10.0f);
                damageFlash = 0.32f;
            } else {
                flinchAway(npc, towardAttacker / distance, 0.22f);
            }
            return;
        }
        guarding = false;
        guardBreak = 0.85f;
    }
    health = std::max(0.0f, health - (armed ? 20.0f : 12.0f));
    damageFlash = 0.55f;
}

void CampCombat::updateActor(NpcCombatant& npc, float dt, const Defender& defender, bool armed,
    const PlayerPhysics& player, MapPreview& map, float pursuitSpeed)
{
    const auto& feet = defender.feet;
    if (npc.health <= 0.0f) {
        if (npc.ragdoll) {
            RagdollRig::Deltas deltas;
            aiVector3D low, high;
            const bool settled = npc.ragdoll->sample(dt, deltas, low, high);
            map.applyRagdoll(npc.actor, deltas, low, high, settled);
            npc.position = {(low.x + high.x) * 0.5f, low.y, (low.z + high.z) * 0.5f};
            if (settled) {
                npc.ragdoll.reset();
                npc.fall = 1.0f;
            }
        } else if (npc.fall < 1.0f) {
            npc.fall = std::min(1.0f, npc.fall + dt * 3.3f);
            pose(map, npc, armed);
        }
        return;
    }

    npc.flinch = std::max(0.0f, npc.flinch - dt);
    npc.recovery = std::max(0.0f, npc.recovery - dt);
    bool walking = false;
    if (npc.reaction == Reaction::Peaceful) {
        npc.windup = 0.0f;
        walking = move(npc, npc.home, 1.45f, dt, player, armed, defender.onFoot);
    } else if (npc.flinch <= 0.0f && !defeated()) {
        if (npc.reaction == Reaction::Flee) {
            const auto away = npc.position - feet;
            const aiVector3D target = away.SquareLength() > 0.01f ?
                npc.position + away : npc.position + aiVector3D(0.0f, 0.0f, 1.0f);
            walking = move(npc, target, 4.2f, dt, player, armed, defender.onFoot);
        } else {
            const float distance = distanceXZ(feet, npc.position);
            npc.yaw = std::atan2(feet.x - npc.position.x, feet.z - npc.position.z);
            if (npc.windup > 0.0f) {
                npc.windup -= dt;
                if (npc.windup <= 0.0f) {
                    npc.recovery = 1.0f;
                    const float reach = armed ? 1.85f : 1.55f;
                    if (distance < reach && std::abs(feet.y - npc.position.y) < 1.1f &&
                        damageFlash <= 0.0f &&
                        player.clearMeleePath({npc.position.x, npc.position.y + 1.25f, npc.position.z},
                            {feet.x, feet.y + 1.25f, feet.z})) {
                        receiveStrike(npc, defender, armed);
                    }
                }
            } else if (distance > (armed ? 1.47f : 1.23f)) {
                walking = move(npc, feet, pursuitSpeed, dt, player, armed, defender.onFoot);
            } else if (npc.recovery <= 0.0f) {
                npc.leftPunch = !npc.leftPunch;
                npc.windup = windupTime;
            }
        }
    }
    npc.walkBlend = walking ? std::min(1.0f, npc.walkBlend + dt / 0.18f) :
        std::max(0.0f, npc.walkBlend - dt / 0.28f);
    pose(map, npc, armed);
}

void CampCombat::update(float dt, bool onFoot, const aiVector3D& feet, float eyeHeight,
    float yaw, float pitch, PlayerPhysics& player, MapPreview& map, Peasants& peasants,
    PlayerLocomotion& locomotion)
{
    const float campDistance = std::hypot(feet.x - campX, feet.z - campZ);
    inRangeOfCamp = onFoot && campDistance < 20.0f;
    if (onFoot && !inRangeOfCamp) {
        inRangeOfCamp = std::any_of(bandits.begin(), bandits.end(), [&](const NpcCombatant& bandit) {
            return bandit.actor.count && bandit.health > 0.0f && distanceXZ(feet, bandit.home) < 18.0f;
        });
    }
    if (!onFoot) {
        cancelSwing();
        setGuard(false, false);
        guardBlend = 0.0f;
    }
    if (dt <= 0.0f) return;
    const aiVector3D eye = feet + aiVector3D(0.0f, eyeHeight, 0.0f);
    damageFlash = std::max(0.0f, damageFlash - dt);
    hitFlash = std::max(0.0f, hitFlash - dt);
    blockedFlash = std::max(0.0f, blockedFlash - dt);
    guardBreak = std::max(0.0f, guardBreak - dt);
    const Defender defender{feet, {std::sin(yaw), 0.0f, -std::cos(yaw)}, locomotion, onFoot};
    if (swinging) {
        const auto& attack = swordSwing ? sword : fist;
        const float previous = swingElapsed;
        swingElapsed += dt;
        if (previous < attack.contact && swingElapsed >= attack.contact) hit(eye, yaw, pitch, player, map, peasants);
        if (swingElapsed >= attack.duration) swinging = false;
    }

    for (auto& bandit : bandits) {
        if (!bandit.actor.count) continue;
        const float distance = distanceXZ(feet, bandit.position);
        const bool sameLevel = std::abs(feet.y - bandit.position.y) < 2.5f;
        const bool engaged = onFoot && sameLevel && distanceXZ(feet, bandit.home) < 18.0f &&
            (bandit.reaction != Reaction::Peaceful || (distance < 8.5f &&
                player.clearMeleePath({bandit.position.x, bandit.position.y + 1.55f, bandit.position.z},
                    {eye.x, eye.y, eye.z})));
        if (bandit.reaction == Reaction::Flee) bandit.reactionTime -= dt;
        if (!engaged) bandit.reaction = Reaction::Peaceful;
        else if (bandit.reaction != Reaction::Flee || bandit.reactionTime <= 0.0f ||
            distanceXZ(bandit.home, bandit.position) > 9.0f)
            bandit.reaction = Reaction::Fight;
        updateActor(bandit, dt, defender, true, player, map);
    }

    townBattle = false;
    wanted = Crime::None;
    for (auto& post : townGuards) {
        auto& guard = post.fighter;
        if (guard.health <= 0.0f) {
            if (guard.ragdoll || guard.fall < 1.0f) updateActor(guard, dt, defender, true, player, map);
            continue;
        }
        if (post.crime != Crime::None) {
            guard.reactionTime -= dt;
            const float leash = post.crime == Crime::Murder ? 78.0f : 52.0f;
            if (guard.reactionTime <= 0.0f || distanceXZ(feet, guard.home) > leash)
                post.crime = Crime::None;
        }
        // Keep the alert alive briefly in fly mode while the guard returns to their post.
        guard.reaction = onFoot && post.crime != Crime::None && std::abs(feet.y - guard.position.y) < 4.0f
            ? Reaction::Fight : Reaction::Peaceful;
        wanted = std::max(wanted, post.crime);
        if (guard.reaction == Reaction::Fight) {
            townBattle = true;
        } else if (distanceXZ(guard.position, guard.home) < 0.12f && guard.walkBlend <= 0.0f) {
            if (guard.yaw == post.postYaw && guard.flinch <= 0.0f) continue;
            guard.yaw = post.postYaw;
        }
        updateActor(guard, dt, defender, true, player, map, 4.35f);
    }
    peasants.visitCombatants([&](NpcCombatant& npc, bool isSmith) {
        if (npc.health > 0.0f && npc.reaction != Reaction::Peaceful) {
            npc.reactionTime -= dt;
            const float leash = npc.reaction == Reaction::Flee ? 25.0f : 16.0f;
            if (!onFoot || npc.reactionTime <= 0.0f || distanceXZ(npc.home, npc.position) > leash ||
                (npc.reaction == Reaction::Fight && distanceXZ(feet, npc.position) > 18.0f)) {
                npc.reaction = Reaction::Peaceful;
                npc.windup = npc.recovery = npc.flinch = 0.0f;
            }
        }
        if (npc.health <= 0.0f || isSmith || npc.reaction != Reaction::Peaceful)
            updateActor(npc, dt, defender, false, player, map);
        townBattle = townBattle || (npc.health > 0.0f && npc.reaction == Reaction::Fight);
    });
    guardBlend += ((guarding ? 1.0f : 0.0f) - guardBlend) * (1.0f - std::exp(-18.0f * dt));
}

int CampCombat::remaining() const
{
    return static_cast<int>(std::count_if(bandits.begin(), bandits.end(),
        [](const NpcCombatant& bandit) { return bandit.health > 0.0f; }));
}

bool CampCombat::inBattle() const
{
    return townBattle || std::any_of(bandits.begin(), bandits.end(),
        [](const NpcCombatant& bandit) { return bandit.health > 0.0f && bandit.reaction != Reaction::Peaceful; });
}

bool CampCombat::hasMovingRagdolls() const
{
    return std::any_of(bandits.begin(), bandits.end(),
        [](const NpcCombatant& bandit) { return bool(bandit.ragdoll); }) ||
        std::any_of(townGuards.begin(), townGuards.end(),
            [](const TownGuard& guard) { return bool(guard.fighter.ragdoll); });
}

bool CampCombat::recoverFromDefeat(PlayerPhysics& player, MapPreview& map)
{
    const bool resetCamp = inRangeOfCamp && remaining() > 0;
    health = 100.0f;
    damageFlash = hitFlash = 0.0f;
    guardBlend = blockedFlash = guardBreak = 0.0f;
    guarding = false;
    inRangeOfCamp = false;
    townBattle = false;
    wanted = Crime::None;
    for (auto& post : townGuards) {
        post.crime = Crime::None;
        auto& guard = post.fighter;
        guard.reaction = Reaction::Peaceful;
        guard.reactionTime = guard.windup = guard.recovery = 0.0f;
    }
    cancelSwing();
    for (std::size_t i = 0; i < bandits.size(); ++i) {
        auto& bandit = bandits[i];
        if (!resetCamp || !bandit.actor.count) continue;
        const auto actor = bandit.actor;
        const auto home = bandit.home;
        bandit = {};
        bandit.actor = actor;
        bandit.home = bandit.position = home;
        bandit.yaw = guardPosts[i].yaw;
        bandit.health = guardPosts[i].health;
        map.setActorFrozen(actor, false);
        pose(map, bandit, true);
    }
    const aiVector3D respawnPoints[] = {{campX + 24.0f, 0.0f, campZ + 18.0f}, {-560.0f, 0.0f, -212.0f}};
    for (int i = resetCamp ? 0 : 1; i < 2; ++i) {
        auto point = respawnPoints[i];
        if (player.sampleStandingGround(point.x, point.z, point.y) &&
            player.trySetFeet({point.x, point.y + 0.12f, point.z}, 0.55f)) return true;
    }
    return false;
}
