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

void rememberPlayer(NpcCombatant& npc, const aiVector3D& position, float seconds)
{
    npc.lastSeen = position;
    npc.searchRemaining = seconds;
    npc.searchLegTime = 0.0f;
    npc.searchPoint = 0;
}

void stopPursuit(NpcCombatant& npc)
{
    npc.reaction = Reaction::Peaceful;
    npc.searchRemaining = npc.windup = 0.0f;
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
        const std::vector<aiMatrix4x4> placements(1 + fallen[i].size(), transform);
        if (!map.loadInstances(post.model, placements, &actors) ||
            actors.size() != placements.size() || !actors.front().count)
            continue;
        auto& bandit = bandits[i];
        bandit.actor = actors.front();
        for (std::size_t j=0; j<fallen[i].size(); ++j) {
            fallen[i][j].actor = actors[j+1];
            map.setActorActive(actors[j+1],false);
        }
        bandit.home = bandit.position = point;
        bandit.yaw = post.yaw;
        bandit.fullHealth=bandit.health=post.health;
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
    placements.resize(valid.size()+reserve.size()+1+speakers.size());
    if (!map.loadInstances("assets/people/runtime/town_guard.glb", placements, &actors) ||
        actors.size() != placements.size()) return;
    instructor = actors[valid.size()+reserve.size()];
    map.setActorActive(instructor,false);
    for (std::size_t i=0; i<speakers.size(); ++i) {
        speakers[i] = actors[valid.size()+reserve.size()+1+i];
        map.setActorActive(speakers[i],false);
    }
    for (std::size_t i=0;i<reserve.size();++i) {
        reserve[i].actor = actors[valid.size()+i];
        map.setActorActive(reserve[i].actor,false);
    }
    for (std::size_t i = 0; i < valid.size(); ++i) {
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
    undetectedAtStart = !inBattle() && !practice;
    swinging = true;
    swordSwing = withSword;
    if (!withSword) leftPunch = !shieldGuard && !leftPunch;
}

const char* CampCombat::guardFeedback() const
{
    if (guardBreak > 0.0f) return "Guard broken";
    if (blockedFlash > 0.0f) return partialBlock ? "Partial block" : "Blocked";
    return nullptr;
}

float CampCombat::shieldRecoil() const
{
    return smoothUnit(shieldRecoilTime / shieldRecoilDuration);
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
    action.weaponDraw = npc.weaponDraw;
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
    if (!wave) for (auto& guard : townGuards) consider(guard.fighter, Target::Guard);
    if (!wave) peasants.visitCombatants([&](NpcCombatant& npc, bool smith) {
        if (!smith) consider(npc, Target::Civilian);
    });
    if (!target) return;
    const float previousHealth = target->health;
    target->fullHealth=std::max(target->fullHealth,previousHealth);
    const aiVector3D push(std::sin(yaw), 0.0f, -std::cos(yaw));
    // Require an unaware target throughout the opening swing. An enemy still
    // searching for the player remains on alert until the search expires.
    const bool surprise = undetectedAtStart && !inBattle() && !practice &&
        target->reaction == Reaction::Peaceful;
    const float damage = attack.damage * (surprise ? 2.0f : 1.0f);
    if (surprise) sneakHitTime = 1.1f;
    target->health = std::max(0.0f, previousHealth - damage);
    if (focusEnabled && target->health > 0.0f) focusedActor = target->actor.first;
    target->windup = 0.0f;
    flinchAway(*target, push, 0.38f);
    target->recovery = 0.55f;
    hitFlash = 0.20f;
    if (role!=Target::Civilian) {
        lastHitTime=target->health>0 ? 2.4f : 0.f;
        lastHitHealth=target->health/target->fullHealth;
        if (!practice && target->health<=0 && role==Target::Bandit) ++enemiesDefeated;
    }
    const auto torso = target->position + aiVector3D(0.0f, 1.25f, 0.0f);
    const auto towardTarget = aiVector3D(torso - eye).Normalize();
    hitPoint = torso - towardTarget * 0.24f;
    const aiVector3D cameraRight(std::cos(yaw), 0.0f, std::sin(yaw));
    hitDirection = (forward * 0.45f - cameraRight * 0.85f).Normalize();
    hitPending = swordSwing && !practice;
    if (target->health <= 0.0f && !practice) {
        if (role == Target::Guard) target->loot = NpcCombatant::Loot::Buckle;
        if (role == Target::Bandit) target->loot = NpcCombatant::Loot::Pennies;
        RagdollRig::Segments segments;
        if (map.ragdollSegments(target->actor, segments)) {
            target->ragdoll = player.startRagdoll(segments, push);
        }
        if (target->ragdoll) map.beginRagdoll(target->actor);
        else map.setActorFrozen(target->actor, true);
    }
    if (role == Target::Bandit && previousHealth > damage && target->health > 0.0f &&
        target->health <= attack.damage && std::bernoulli_distribution(0.30)(morale)) {
        target->reaction = Reaction::Flee;
        target->reactionTime = 0.85f;
    }
    if (role == Target::Civilian) peasants.provoke(*target);
    if (target->health > 0.0f && target->reaction != Reaction::Flee) {
        target->reaction = Reaction::Fight;
        rememberPlayer(*target, eye, 14.0f);
    }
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
    const auto rallyWitness = [&](NpcCombatant& npc) {
        npc.reaction = Reaction::Fight;
        npc.reactionTime = 32.0f;
        rememberPlayer(npc, eye, 14.0f);
    };
    for (auto& bandit : bandits)
        if (sawAttack(bandit, 10.0f) || (&bandit!=target && bandit.health>0 &&
            (bandit.position-target->position).SquareLength() < 36.f &&
            player.clearMeleePath({bandit.position.x,bandit.position.y+1.5f,bandit.position.z},
                {hitPoint.x,hitPoint.y,hitPoint.z}))) rallyWitness(bandit);
    if (wave) return;
    // A surviving victim or a civilian who sees the blow can call for help.
    std::vector<aiVector3D> reports;
    if (role != Target::Bandit && target->health > 0.0f) reports.push_back(target->position);
    peasants.visitCombatants([&](NpcCombatant& npc, bool smith) {
        if (smith || !sawAttack(npc, 10.0f)) return;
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
        const auto report = std::find_if(reports.begin(), reports.end(), [&](const aiVector3D& reporter) {
            return (guard.position - reporter).SquareLength() <= callRange * callRange;
        });
        if (report == reports.end()) continue;
        post.crime = std::max(post.crime, crime);
        if (guard.reaction != Reaction::Fight) {
            guard.reaction = Reaction::Search;
            rememberPlayer(guard, *report, 18.0f);
        }
        guard.reactionTime = post.crime == Crime::Murder ? 72.0f : 48.0f;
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
        const bool withShield = shieldGuard && shieldCondition > 0.0f;
        if (defender.locomotion.spendBlockStamina(armed, withShield)) {
            blockedFlash = feedbackTime;
            if (withShield) {
                shieldRecoilTime = shieldRecoilDuration;
                if (!practice) shieldCondition = std::max(0.0f, shieldCondition - (armed ? 10.0f : 5.0f));
            }
            partialBlock = armed && !swordGuard && !withShield;
            if (partialBlock) {
                strikeBearing=std::atan2(towardAttacker.x,-towardAttacker.z);
                applyPlayerDamage(10.0f, 0.32f);
            } else {
                flinchAway(npc, towardAttacker / distance, 0.22f);
            }
            return;
        }
        guarding = false;
        guardBreak = 0.85f;
    }
    strikeBearing=std::atan2(towardAttacker.x,-towardAttacker.z);
    applyPlayerDamage(armed ? 20.0f : 12.0f, 0.55f);
}

void CampCombat::applyPlayerDamage(float incoming, float flashTime)
{
    const float mitigation = lined ? 0.50f : 0.40f;
    // A hit can only use the remaining condition. Excess damage gets through.
    const float protectedDamage = std::min(incoming, armourCondition);
    if (!practice) armourCondition -= protectedDamage;
    health = std::max(0.0f, health - (incoming - mitigation * protectedDamage));
    damageFlash = flashTime;
}

void CampCombat::updatePursuit(NpcCombatant& npc, float dt, const Defender& defender,
    const PlayerPhysics& player, const Pursuit& pursuit)
{
    if (npc.health <= 0.0f) return;
    if (!defender.onFoot || distanceXZ(npc.position, npc.home) > pursuit.leash + 3.0f) {
        stopPursuit(npc);
        return;
    }

    const auto& feet = defender.feet;
    const auto delta = feet - npc.position;
    const float distance = std::hypot(delta.x, delta.z);
    const bool alerted = npc.reaction == Reaction::Fight || npc.reaction == Reaction::Search;
    const bool quiet = player.sneaking();
    const bool moving = defender.locomotion.isMoving();
    const float facing = std::sin(npc.yaw) * delta.x + std::cos(npc.yaw) * delta.z;
    // Facing matters until pursuit starts. Quiet movement reduces both the
    // close detection radius and the distance at which a silhouette is noticed.
    const float closeRange = quiet ? (moving ? 1.1f : 0.8f) : (moving ? 4.f : 1.35f);
    const bool pursuing = npc.reaction == Reaction::Fight;
    const float range = alerted ? pursuit.sightRange :
        pursuit.noticeRange * (quiet ? (moving ? 0.60f : 0.45f) : 1.f);
    const bool visible = pursuing || distance <= closeRange ||
        facing >= distance * (quiet ? 0.40f : -0.1f);
    const bool seesPlayer = visible && distance <= range && std::abs(delta.y) < 2.7f &&
        distanceXZ(feet, npc.home) <= pursuit.leash &&
        player.clearMeleePath({npc.position.x, npc.position.y + 1.55f, npc.position.z},
            {defender.eye.x, defender.eye.y, defender.eye.z});
    if (seesPlayer) {
        npc.reaction = Reaction::Fight;
        rememberPlayer(npc, feet, pursuit.searchTime);
    } else if (alerted) {
        npc.searchRemaining = std::max(0.0f, npc.searchRemaining - dt);
        if (npc.searchRemaining > 0.0f) {
            npc.reaction = Reaction::Search;
            npc.windup = 0.0f;
        } else {
            stopPursuit(npc);
        }
    }
}

bool CampCombat::searchArea(NpcCombatant& npc, float dt, const PlayerPhysics& player, bool armed) const
{
    // Go to the last sighting first, then check nearby spots. Each attempt has
    // a time limit so a wall or inaccessible spot cannot stall the search.
    const aiVector3D offsets[] = {
        {2.7f, 0.0f, 0.0f}, {0.0f, 0.0f, 2.7f}, {-2.7f, 0.0f, 0.0f}, {0.0f, 0.0f, -2.7f}
    };
    const auto destination = npc.searchPoint == 0 ? npc.lastSeen :
        npc.lastSeen + offsets[(npc.actor.first + npc.searchPoint - 1) % 4];
    npc.searchLegTime += dt;
    const float timeLimit = npc.searchPoint == 0 ? 6.0f : 2.0f;
    if (distanceXZ(npc.position, destination) <= 0.55f || npc.searchLegTime >= timeLimit) {
        ++npc.searchPoint;
        npc.searchLegTime = 0.0f;
    } else if (move(npc, destination, 2.65f, dt, player, armed, true)) {
        return true;
    }
    npc.yaw += 1.8f * dt;
    return false;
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

    if (armed) npc.updateDraw(npc.reaction != Reaction::Peaceful, dt);
    npc.flinch = std::max(0.0f, npc.flinch - dt);
    npc.recovery = std::max(0.0f, npc.recovery - dt);
    bool walking = false;
    if (npc.reaction == Reaction::Peaceful) {
        npc.windup = 0.0f;
        walking = move(npc, npc.home, 1.45f, dt, player, armed, defender.onFoot);
    } else if (npc.flinch <= 0.0f && !defeated()) {
        if (npc.reaction == Reaction::Search) {
            walking = searchArea(npc, dt, player, armed);
        } else if (npc.reaction == Reaction::Flee) {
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
                            {feet.x, std::min(feet.y+1.25f,defender.eye.y), feet.z})) {
                        receiveStrike(npc, defender, armed);
                    }
                }
            } else if (distance > (armed ? 1.47f : 1.23f)) {
                walking = move(npc, feet, pursuitSpeed, dt, player, armed, defender.onFoot);
            } else if (npc.recovery <= 0.0f && (!armed || npc.weaponDraw >= 1.f)) {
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
    inRangeOfCamp = !wave && onFoot && campDistance < 20.0f;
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
    lastHitTime=std::max(0.f,lastHitTime-dt);
    damageFlash = std::max(0.0f, damageFlash - dt);
    hitFlash = std::max(0.0f, hitFlash - dt);
    sneakHitTime = std::max(0.f,sneakHitTime-dt);
    if (inBattle()) undetectedAtStart = false;
    blockedFlash = std::max(0.0f, blockedFlash - dt);
    shieldRecoilTime = std::max(0.0f, shieldRecoilTime - dt);
    guardBreak = std::max(0.0f, guardBreak - dt);
    const Defender defender{feet, eye, {std::sin(yaw), 0.0f, -std::cos(yaw)}, locomotion, onFoot};
    if (swinging) {
        const auto& attack = swordSwing ? sword : fist;
        const float previous = swingElapsed;
        swingElapsed += dt;
        if (previous < attack.contact && swingElapsed >= attack.contact) hit(eye, yaw, pitch, player, map, peasants);
        if (swingElapsed >= attack.duration) swinging = false;
    }

    for (auto& bandit : bandits) {
        if (!bandit.actor.count) continue;
        if (bandit.reaction == Reaction::Flee) {
            bandit.reactionTime -= dt;
            if (!onFoot) stopPursuit(bandit);
            else if (bandit.reactionTime <= 0.0f || distanceXZ(bandit.home, bandit.position) > 9.0f)
                bandit.reaction = Reaction::Fight;
        }
        if (bandit.reaction != Reaction::Flee)
            updatePursuit(bandit, dt, defender, player, {10.5f, 28.0f, 44.0f, 16.0f});
        updateActor(bandit, dt, defender, true, player, map, 4.65f);
    }

    for (auto& row : fallen)
        for (auto& body : row)
            if (body.loot != NpcCombatant::Loot::None && body.fall < 1.f)
                updateActor(body, dt, defender, true, player, map);

    detected = std::any_of(bandits.begin(),bandits.end(),[](const NpcCombatant& npc) {
        return npc.health > 0 && npc.reaction == Reaction::Fight;
    });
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
            if (guard.reactionTime <= 0.0f)
                post.crime = Crime::None;
        }
        const float leash = post.crime == Crime::Murder ? 100.0f : 70.0f;
        if (post.crime != Crime::None)
            updatePursuit(guard, dt, defender, player, {14.0f, 35.0f, leash, 18.0f});
        else
            stopPursuit(guard);
        wanted = std::max(wanted, post.crime);
        if (guard.reaction==Reaction::Fight) detected=true;
        if (guard.reaction == Reaction::Fight || guard.reaction == Reaction::Search) {
            townBattle = true;
        } else if (distanceXZ(guard.position, guard.home) < 0.12f && guard.walkBlend <= 0.0f) {
            if (guard.yaw == post.postYaw && guard.flinch <= 0.0f && guard.weaponDraw == 0.f) continue;
            guard.yaw = post.postYaw;
        }
        updateActor(guard, dt, defender, true, player, map, 5.2f);
    }
    peasants.visitCombatants([&](NpcCombatant& npc, bool isSmith) {
        if (npc.health > 0.0f && npc.reaction != Reaction::Peaceful) {
            npc.reactionTime -= dt;
            if (!onFoot || npc.reactionTime <= 0.0f ||
                (npc.reaction == Reaction::Flee && distanceXZ(npc.home, npc.position) > 25.0f)) {
                stopPursuit(npc);
                npc.recovery = npc.flinch = 0.0f;
            } else if (npc.reaction != Reaction::Flee) {
                updatePursuit(npc, dt, defender, player, {0.0f, 23.0f, 32.0f, 12.0f});
            }
        }
        if (npc.health <= 0.0f || isSmith || npc.reaction != Reaction::Peaceful)
            updateActor(npc, dt, defender, false, player, map, 4.1f);
        if (npc.health>0 && npc.reaction==Reaction::Fight) detected=true;
        townBattle = townBattle || (npc.health > 0.0f &&
            (npc.reaction == Reaction::Fight || npc.reaction == Reaction::Search));
    });
    guardBlend += ((guarding ? 1.0f : 0.0f) - guardBlend) * (1.0f - std::exp(-18.0f * dt));
}

float CampCombat::assistYaw(float dt, bool enabled, bool manualTurn, const aiVector3D& eye, float yaw,
    const PlayerPhysics& player, Peasants& peasants)
{
    if (!enabled || !focusEnabled) {
        focusedActor = noFocusedActor;
        freeLookTime = 0.0f;
        return yaw;
    }
    freeLookTime = manualTurn ? 0.14f : std::max(0.0f, freeLookTime - dt);
    if (freeLookTime > 0.0f || dt <= 0.0f) return yaw;

    constexpr float fullTurn = 6.2831853f;
    constexpr float acquireAngle = 0.90f;
    constexpr float retainAngle = 1.12f;
    constexpr float acquireDistance = 6.0f;
    constexpr float retainDistance = 8.0f;
    const NpcCombatant* nearest = nullptr;
    float nearestDistance = acquireDistance;
    float offset = 0.0f;
    bool retained = false;
    const auto consider = [&](const NpcCombatant& npc) {
        if (retained || !npc.actor.count || npc.health <= 0.0f || npc.reaction != Reaction::Fight) return;
        const auto torso = npc.position + aiVector3D(0.0f, 1.25f, 0.0f);
        const auto delta = torso - eye;
        if (std::abs(delta.y) > 1.8f) return;
        const float distance = std::hypot(delta.x, delta.z);
        const bool current = focusedActor == npc.actor.first;
        if (distance < 0.05f || distance > (current ? retainDistance : nearestDistance)) return;
        const float angle = std::remainder(std::atan2(delta.x, -delta.z) - yaw, fullTurn);
        if (std::abs(angle) > (current ? retainAngle : acquireAngle)) return;
        if (!player.clearMeleePath({eye.x, eye.y, eye.z}, {torso.x, torso.y, torso.z})) return;
        nearest = &npc;
        nearestDistance = distance;
        offset = angle;
        retained = current;
    };
    visitCombatants(consider);
    peasants.visitCombatants([&](const NpcCombatant& npc, bool) { consider(npc); });
    if (!nearest) {
        focusedActor = noFocusedActor;
        return yaw;
    }
    focusedActor = nearest->actor.first;
    // Leave room for manual aim and turn gradually when the player stops steering.
    constexpr float deadZone = 0.04f;
    const float correction = std::copysign(std::max(0.0f, std::abs(offset) - deadZone), offset);
    const float maxStep = 2.10f * dt;
    const float step = correction * (1.0f - std::exp(-6.5f * dt));
    return yaw + std::max(-maxStep, std::min(maxStep, step));
}

int CampCombat::remaining() const
{
    return static_cast<int>(std::count_if(bandits.begin(), bandits.end(),
        [](const NpcCombatant& bandit) { return bandit.health > 0.0f; }));
}

std::array<float, CampCombat::guardPosts.size()> CampCombat::savedBanditHealth() const
{
    std::array<float, guardPosts.size()> saved{};
    for (std::size_t i = 0; i < saved.size(); ++i) saved[i] = bandits[i].health;
    return saved;
}

void CampCombat::restoreProgress(float healthFraction, const std::array<float, guardPosts.size()>& banditHealth,
    MapPreview& map)
{
    health = healthFraction * 100.0f;
    for (std::size_t i = 0; i < bandits.size(); ++i) {
        auto& bandit = bandits[i];
        if (!bandit.actor.count) continue;
        bandit.health = std::min(banditHealth[i], guardPosts[i].health);
        if (bandit.health <= 0.0f) {
            bandit.fall = 1.0f;
            pose(map, bandit, true);
            map.setActorFrozen(bandit.actor, true);
        }
    }
}

bool CampCombat::inBattle() const
{
    return townBattle || std::any_of(bandits.begin(), bandits.end(),
        [](const NpcCombatant& bandit) { return bandit.health > 0.0f && bandit.reaction != Reaction::Peaceful; });
}

bool CampCombat::hasMovingRagdolls() const
{
    for (const auto& row : fallen)
        for (const auto& body : row)
            if (body.ragdoll) return true;
    return std::any_of(bandits.begin(), bandits.end(),
        [](const NpcCombatant& bandit) { return bool(bandit.ragdoll); }) ||
        std::any_of(townGuards.begin(), townGuards.end(),
            [](const TownGuard& guard) { return bool(guard.fighter.ragdoll); });
}

bool CampCombat::recoverFromDefeat(PlayerPhysics& player, MapPreview& map, bool training)
{
    const bool resetCamp = !wave && inRangeOfCamp && remaining() > 0;
    health = 100.0f;
    lastHitTime = damageFlash = hitFlash = sneakHitTime = 0.0f;
    detected = false;
    guardBlend = blockedFlash = guardBreak = 0.0f;
    shieldRecoilTime = 0.0f;
    guarding = false;
    focusedActor = noFocusedActor;
    freeLookTime = 0.0f;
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
        stopPursuit(bandit);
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
    if (training) return false;
    const aiVector3D respawnPoints[] = {{campX + 24.0f, 0.0f, campZ + 18.0f}, {-560.0f, 0.0f, -212.0f}};
    for (int i = resetCamp ? 0 : 1; i < 2; ++i) {
        auto point = respawnPoints[i];
        if (player.sampleStandingGround(point.x, point.z, point.y) &&
            player.trySetFeet({point.x, point.y + 0.12f, point.z}, 0.55f)) return true;
    }
    return false;
}

// Reuse the four woodland opponents once Blood and Iron has released them.
NpcCombatant* CampCombat::lootTarget(const aiVector3D& eye, float yaw, float pitch,
    const PlayerPhysics& player)
{
    if (pitch < .15f) return nullptr;
    const aiVector3D forward(std::sin(yaw)*std::cos(pitch), -std::sin(pitch),
                            -std::cos(yaw)*std::cos(pitch));
    NpcCombatant* best = nullptr;
    float bestScore = 1.f;
    const auto consider = [&](NpcCombatant& npc) {
        using Loot = NpcCombatant::Loot;
        if (npc.fall < 1.f || (npc.loot != Loot::Pennies && npc.loot != Loot::Buckle)) return;
        const auto point = npc.position + aiVector3D(0,.32f,0);
        const auto delta = point-eye;
        const float depth = delta*forward;
        if (depth <= 0 || delta.SquareLength() > 8.f || distanceXZ(point,eye)>2.15f) return;
        const float score = (delta-forward*depth).SquareLength() + .025f*depth;
        if (score < bestScore && player.clearMeleePath({eye.x,eye.y,eye.z},{point.x,point.y,point.z})) {
            bestScore = score;
            best = &npc;
        }
    };
    for (auto& npc : bandits) consider(npc);
    for (auto& row : fallen) for (auto& body : row) consider(body);
    for (auto& guard : townGuards) consider(guard.fighter);
    return best;
}

void CampCombat::endWave(MapPreview& map)
{
    // Leave the actual animated placement in place, including any moving
    // ragdoll. Reuse the oldest placement of the same model for the next wave.
    const bool completed = !practice && remaining() == 0;
    for (std::size_t i=0; i<bandits.size(); ++i) {
        auto& npc = bandits[i];
        if (completed && npc.loot != NpcCombatant::Loot::None) {
            std::swap(npc, fallen[i][nextFallen[i]]);
            nextFallen[i] = (nextFallen[i]+1) % fallen[i].size();
        }
        const auto actor = npc.actor;
        npc = {};
        npc.actor = actor;
        npc.fall = 1;
        map.setActorActive(actor, false);
        map.setActorFrozen(actor, false);
    }
    for (auto& ally : reserve) {
        ally.health=0;
        map.setActorActive(ally.actor,false);
    }
    if (practice && instructor.count) std::swap(instructor,bandits.front().actor);
    lastHitTime=0;
    practice = wave = pursuingKit = false;
    detected = false;
    cancelSwing();
    focusedActor = noFocusedActor;
}

// Use the authored encounter site even when the player is standing on a
// raised quay, doorstep or narrow stretch of pavement beside it.
bool CampCombat::startEncounter(float x, float z, const std::array<float,4>& strength,
    bool training, const PlayerPhysics& player, MapPreview& map, bool ambush)
{
    for (const auto& offset : {aiVector3D{}, aiVector3D{-2,0,0}, aiVector3D{2,0,0},
                               aiVector3D{0,0,-2}, aiVector3D{0,0,2}}) {
        aiVector3D site{x+offset.x,0,z+offset.z};
        if (player.sampleStandingGround(site.x,site.z,site.y) &&
            startWave(site,strength,training,player,map,ambush)) return true;
    }
    return false;
}

bool CampCombat::startWave(const aiVector3D& centre, const std::array<float,4>& strength,
    bool training, const PlayerPhysics& player, MapPreview& map, bool ambush)
{
    endWave(map);
    pursuingKit = ambush;
    if (training) {
        if (!instructor.count || !bandits.front().actor.count) return false;
        std::swap(instructor,bandits.front().actor);
        practice = true;
    }
    const auto feet=player.feet();
    int slot = 0;
    for (float hp : strength) {
        if (hp <= 0) continue;
        while (slot < int(bandits.size()) && !bandits[slot].actor.count) ++slot;
        if (slot == int(bandits.size())) { endWave(map); return false; }
        auto& npc = bandits[slot];
        bool placed = false;
        for (int attempt=0; attempt<(ambush ? 48 : 80); ++attempt) {
            // Kit faces east. Approach along the open lane beyond the player,
            // keeping both men out of the house behind him.
            const float angle = ambush ? 1.57f + (slot%2 ? .37f : -.37f) + ((attempt%16)-7)*.052f :
                slot*1.5707963f + attempt*0.3926991f;
            const float radius = ambush ? 10.f + slot - (attempt/16)*1.5f : 3.f + (attempt/16)*1.25f;
            aiVector3D at(centre.x+radius*std::sin(angle),0,centre.z+radius*std::cos(angle));
            if (!player.sampleStandingGround(at.x,at.z,at.y) || std::abs(at.y-centre.y)>2 ||
                !player.clearMeleePath({centre.x,centre.y+1.3f,centre.z},{at.x,at.y+1.3f,at.z})) continue;
            if (std::hypot(at.x-feet.x,at.z-feet.z)<1.15) continue;
            // Eye-level visibility alone can put a raider across a gap or railing.
            bool free = true;
            float previous=centre.y;
            for (int k=1;k<=int(radius*2);++k) {
                const float t=float(k)/int(radius*2);
                float h;
                if (!player.sampleStandingGround(centre.x+(at.x-centre.x)*t,centre.z+(at.z-centre.z)*t,h)
                    || std::abs(h-previous)>.35f) { free=false; break; }
                previous=h;
            }
            for (int j=0;j<slot;++j)
                if (bandits[j].health>0 && distanceXZ(at,bandits[j].home)<1.3f) free = false;
            if (!free) continue;
            npc.home = npc.position = at;
            npc.yaw = angle + 3.14159f;
            npc.fullHealth=npc.health=hp;
            if (ambush) {
                npc.reaction = Reaction::Fight;
                npc.lastSeen = centre;
                npc.searchRemaining = 16.f;
            }
            npc.fall = 0;
            map.setActorActive(npc.actor,true);
            pose(map,npc,true);
            placed = true;
            ++slot;
            break;
        }
        if (!placed) { endWave(map); return false; }
    }
    wave = remaining()>0;
    if (!wave) endWave(map);
    return wave;
}

// The reserve can wear down raiders, but the player lands the deciding blow.
void CampCombat::support(float dt, int count, bool equipped, const PlayerPhysics& player, MapPreview& map)
{
    if (!wave || dt<=0 || !inRangeOfCamp) return;
    for (int i=0;i<count && i<int(reserve.size());++i) {
        auto& ally = reserve[i];
        if (!ally.actor.count) continue;
        NpcCombatant* foe = nullptr;
        for (auto& npc : bandits) {
            if (npc.health<=0) continue;
            if (!foe || distanceXZ(ally.position,npc.position)<distanceXZ(ally.position,foe->position)) foe=&npc;
        }
        if (!foe) return;
        if (!ally.health) {
            const auto actor = ally.actor;
            ally = {};
            ally.actor=actor;
            for (int j=0;j<8;++j) {
                const float a=(j+4*i)*0.785398f;
                aiVector3D at=foe->home+aiVector3D(2*std::sin(a),0,2*std::cos(a));
                if (!player.sampleStandingGround(at.x,at.z,at.y,true) || std::abs(at.y-foe->home.y)>1) continue;
                ally.position=at;
                ally.health=100;
                map.setActorActive(actor,true);
                break;
            }
            if (!ally.health) continue;
        }
        ally.yaw=std::atan2(foe->position.x-ally.position.x,foe->position.z-ally.position.z);
        ally.recovery=std::max(0.f,ally.recovery-dt);
        ally.updateDraw(true,dt);
        ally.walkBlend=0;
        if (distanceXZ(ally.position,foe->position)>1.55f) {
            ally.windup=0;
            if (move(ally,foe->position,3.1f,dt,player,true,true)) ally.walkBlend=1;
        } else if (!ally.recovery && ally.weaponDraw >= 1.f) {
            if (ally.windup<=0) ally.windup=windupTime;
            ally.windup-=dt;
            if (ally.windup<=0) {
                ally.recovery=1;
                if (player.clearMeleePath({ally.position.x,ally.position.y+1,ally.position.z},
                        {foe->position.x,foe->position.y+1,foe->position.z}))
                    foe->health=std::max(1.f,foe->health-(equipped ? 20.f : 10.f));
            }
        }
        pose(map,ally,true);
    }
}
