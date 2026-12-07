#pragma once

#include <array>
#include <random>
#include <vector>
#include "MapPreview.h"
#include "PlayerPhysics.h"

class PlayerLocomotion;
class Peasants;

struct NpcCombatant {
    enum class Reaction { Peaceful, Fight, Flee };
    MapPreview::AnimatedActor actor;
    std::unique_ptr<NpcRagdoll> ragdoll;
    aiVector3D home;
    aiVector3D position;
    float yaw = 0.0f;
    float health = 0.0f;
    float windup = 0.0f;
    float recovery = 0.0f;
    float flinch = 0.0f;
    float flinchDuration = 0.0f;
    aiVector3D flinchDirection;
    float fall = 0.0f;
    float reactionTime = 0.0f;
    double walkTime = 0.0;
    float walkBlend = 0.0f;
    bool leftPunch = false;
    Reaction reaction = Reaction::Peaceful;
};

class CampCombat {
    struct GuardPost {
        const char* model;
        float offsetX, offsetZ, yaw, health;
    };
    static const std::array<GuardPost, 4> guardPosts;

    struct Defender {
        const aiVector3D& feet;
        aiVector3D forward;
        PlayerLocomotion& locomotion;
        bool onFoot;
    };

    enum class Crime { None, Assault, Murder };
    struct TownGuard {
        NpcCombatant fighter;
        Crime crime = Crime::None;
        float postYaw = 0.0f;
    };

    std::array<NpcCombatant, guardPosts.size()> bandits;
    std::vector<TownGuard> townGuards;
    Crime wanted = Crime::None;
    std::mt19937 morale{1450};
    float health = 100.0f;
    float swingElapsed = 0.0f;
    float damageFlash = 0.0f;
    float hitFlash = 0.0f;
    float guardBlend = 0.0f;
    float blockedFlash = 0.0f;
    float guardBreak = 0.0f;
    bool swinging = false;
    bool swordSwing = false;
    bool leftPunch = false;
    bool guarding = false;
    bool swordGuard = false;
    bool partialBlock = false;
    bool inRangeOfCamp = false;
    bool townBattle = false;
    bool hitPending = false;
    aiVector3D hitPoint, hitDirection;

    static void pose(MapPreview& map, const NpcCombatant& npc, bool armed);
    bool move(NpcCombatant& npc, const aiVector3D& target, float speed, float dt,
        const PlayerPhysics& player, bool armed, bool playerOnFoot) const;
    void updateActor(NpcCombatant& npc, float dt, const Defender& defender, bool armed,
        const PlayerPhysics& player, MapPreview& map, float pursuitSpeed = 2.75f);
    void receiveStrike(NpcCombatant& npc, const Defender& defender, bool armed);
    void hit(const aiVector3D& eye, float yaw, float pitch, PlayerPhysics& player,
        MapPreview& map, Peasants& peasants);

public:
    void load(MapPreview& map, const PlayerPhysics& player);
    void loadTownGuards(MapPreview& map, const PlayerPhysics& player);
    template<class Visitor>
    void visitCombatants(const Visitor& visitor) const {
        for (const auto& bandit : bandits) visitor(bandit);
        for (const auto& post : townGuards) visitor(post.fighter);
    }
    const char* crimeStatus() const;
    void startSwing(PlayerLocomotion& locomotion, bool withSword);
    void cancelSwing() { swinging = false; }
    void setGuard(bool held, bool withSword) {
        guarding = held && !swinging && guardBreak <= 0.0f;
        swordGuard = withSword;
    }
    bool isGuarding() const { return guarding; }
    float guardPose() const { return guardBlend; }
    const char* guardFeedback() const;
    void update(float dt, bool onFoot, const aiVector3D& feet, float eyeHeight,
        float yaw, float pitch, PlayerPhysics& player, MapPreview& map, Peasants& peasants,
        PlayerLocomotion& locomotion);
    bool recoverFromDefeat(PlayerPhysics& player, MapPreview& map);
    int remaining() const;
    bool inBattle() const;
    bool hasMovingRagdolls() const;
    bool nearCamp() const { return inRangeOfCamp; }
    bool defeated() const { return health <= 0.0f; }
    float healthFraction() const { return health * 0.01f; }
    float damageFeedback() const { return damageFlash / 0.55f; }
    bool landedHit() const { return hitFlash > 0.0f; }
    bool takeHitEffect(aiVector3D& point, aiVector3D& direction);
    float swingAngle() const;
    bool punching() const { return swinging && !swordSwing; }
    bool punchingLeft() const { return leftPunch; }
    float punchExtension() const;
};
