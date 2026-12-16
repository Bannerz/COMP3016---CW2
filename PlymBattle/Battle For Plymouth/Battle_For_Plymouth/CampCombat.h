#pragma once

#include <array>
#include <random>
#include <vector>
#include "MapPreview.h"
#include "PlayerPhysics.h"

class PlayerLocomotion;
class Peasants;

struct NpcCombatant {
    enum class Reaction { Peaceful, Fight, Search, Flee };
    MapPreview::AnimatedActor actor;
    std::unique_ptr<NpcRagdoll> ragdoll;
    aiVector3D home;
    aiVector3D position;
    float yaw = 0.0f;
    float health = 0.0f;
    float fullHealth = 0;
    enum class Loot { None, Pennies, Buckle, Taken };
    Loot loot = Loot::None;
    bool takeLoot(int& pennies, int& buckles) {
        if (loot != Loot::Pennies && loot != Loot::Buckle) return false;
        int& stack = loot == Loot::Buckle ? buckles : pennies;
        if (stack >= 1000000) return false;
        ++stack;
        loot = Loot::Taken;
        return true;
    }
    float weaponDraw = 0.0f;
    void updateDraw(bool ready, float dt) {
        weaponDraw = ready ? std::min(1.f, weaponDraw + dt / .42f)
                           : std::max(0.f, weaponDraw - dt / .62f);
    }
    float windup = 0.0f;
    float recovery = 0.0f;
    float flinch = 0.0f;
    float flinchDuration = 0.0f;
    aiVector3D flinchDirection;
    float fall = 0.0f;
    float reactionTime = 0.0f;
    aiVector3D lastSeen;
    float searchRemaining = 0.0f;
    float searchLegTime = 0.0f;
    unsigned searchPoint = 0;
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
        const aiVector3D& eye;
        aiVector3D forward;
        PlayerLocomotion& locomotion;
        bool onFoot;
    };
    struct Pursuit {
        float noticeRange, sightRange, leash, searchTime;
    };

    enum class Crime { None, Assault, Murder };
    struct TownGuard {
        NpcCombatant fighter;
        Crime crime = Crime::None;
        float postYaw = 0.0f;
    };

    std::array<NpcCombatant, guardPosts.size()> bandits;
    // Three spare placements per opponent share the original mesh and skin.
    std::array<std::array<NpcCombatant,3>,guardPosts.size()> fallen;
    std::array<std::size_t,guardPosts.size()> nextFallen{};
    std::vector<TownGuard> townGuards;
    Crime wanted = Crime::None;
    std::mt19937 morale{1450};
    float health = 100.0f;
    std::array<NpcCombatant,2> reserve;
    bool lined = false;
    MapPreview::AnimatedActor instructor{};
    bool practice = false;
    bool wave = false;
    bool pursuingKit = false;
    float armourCondition = 0.0f;
    float shieldCondition = 0.0f;
    float swingElapsed = 0.0f;
    float lastHitTime=0, lastHitHealth=0, strikeBearing=0;
    float damageFlash = 0.0f;
    float hitFlash = 0.0f;
    float sneakHitTime = 0.0f;
    bool undetectedAtStart = false;
    bool detected = false;
    float guardBlend = 0.0f;
    float blockedFlash = 0.0f;
    static constexpr float shieldRecoilDuration = 0.24f;
    float shieldRecoilTime = 0.0f;
    float guardBreak = 0.0f;
    bool swinging = false;
    bool swordSwing = false;
    bool leftPunch = false;
    bool guarding = false;
    bool swordGuard = false;
    bool shieldGuard = false;
    bool partialBlock = false;
    bool inRangeOfCamp = false;
    bool townBattle = false;
    bool hitPending = false;
    aiVector3D hitPoint, hitDirection;
    static constexpr std::size_t noFocusedActor = static_cast<std::size_t>(-1);
    std::size_t focusedActor = noFocusedActor;
    bool focusEnabled = true;
    float freeLookTime = 0.0f;

    static void pose(MapPreview& map, const NpcCombatant& npc, bool armed);
    bool move(NpcCombatant& npc, const aiVector3D& target, float speed, float dt,
        const PlayerPhysics& player, bool armed, bool playerOnFoot) const;
    static void updatePursuit(NpcCombatant& npc, float dt, const Defender& defender,
        const PlayerPhysics& player, const Pursuit& pursuit);
    bool searchArea(NpcCombatant& npc, float dt, const PlayerPhysics& player, bool armed) const;
    void updateActor(NpcCombatant& npc, float dt, const Defender& defender, bool armed,
        const PlayerPhysics& player, MapPreview& map, float pursuitSpeed = 2.75f);
    void receiveStrike(NpcCombatant& npc, const Defender& defender, bool armed);
    void applyPlayerDamage(float incoming, float flashTime);
    void hit(const aiVector3D& eye, float yaw, float pitch, PlayerPhysics& player,
        MapPreview& map, Peasants& peasants);

public:
    // The captain and the yard watchman can be in view together.
    std::array<MapPreview::AnimatedActor, 2> speakers{};
    void support(float dt, int count, bool equipped, const PlayerPhysics& player, MapPreview& map);
    void setLining(bool enabled) { lined=enabled; }
    void heal(float points) { health = std::min(100.f, health + points); }
    bool startEncounter(float x, float z, const std::array<float,4>& strength,
        bool training, const PlayerPhysics& player, MapPreview& map, bool ambush=false);
    bool startWave(const aiVector3D& centre, const std::array<float,4>& strength,
        bool training, const PlayerPhysics& player, MapPreview& map, bool ambush=false);
    void endWave(MapPreview& map);
    NpcCombatant* lootTarget(const aiVector3D& eye, float yaw, float pitch,
        const PlayerPhysics& player);
    void load(MapPreview& map, const PlayerPhysics& player);
    void loadTownGuards(MapPreview& map, const PlayerPhysics& player);
    template<class Visitor>
    void visitCombatants(const Visitor& visitor) const {
        for (const auto& bandit : bandits) visitor(bandit);
        for (const auto& post : townGuards) visitor(post.fighter);
    }
    template<class Visitor>
    void visitFighters(const Visitor& visit) const {
        const auto living = [&](const NpcCombatant& npc, const char* name) {
            if (npc.actor.count && npc.health > 0) visit(npc.position,name);
        };
        for (const auto& npc : bandits)
            living(npc, practice ? "Sparring partner" : wave && !pursuingKit ? "Raider" : "Bandit");
        for (const auto& post : townGuards) living(post.fighter,"Town guard");
        for (const auto& ally : reserve) living(ally,"Watchman");
    }
    const char* crimeStatus() const;
    void startSwing(PlayerLocomotion& locomotion, bool withSword);
    void cancelSwing() { swinging = false; }
    void setGuard(bool held, bool withSword, bool withShield = false) {
        guarding = held && !swinging && guardBreak <= 0.0f;
        swordGuard = withSword;
        shieldGuard = withShield;
        if (!shieldGuard) shieldRecoilTime = 0.0f;
    }
    bool isGuarding() const { return guarding; }
    float guardPose() const { return guardBlend; }
    float shieldRecoil() const;
    const char* guardFeedback() const;
    void toggleFocus() {
        focusEnabled = !focusEnabled;
        focusedActor = noFocusedActor;
        freeLookTime = 0.0f;
    }
    bool hasFocus() const { return focusEnabled && focusedActor != noFocusedActor; }
    float assistYaw(float dt, bool enabled, bool manualTurn, const aiVector3D& eye, float yaw,
        const PlayerPhysics& player, Peasants& peasants);
    void update(float dt, bool onFoot, const aiVector3D& feet, float eyeHeight,
        float yaw, float pitch, PlayerPhysics& player, MapPreview& map, Peasants& peasants,
        PlayerLocomotion& locomotion);
    bool recoverFromDefeat(PlayerPhysics& player, MapPreview& map, bool training = false);
    int remaining() const;
    bool nearestOpponent(float x, float z, float& markerX, float& markerZ) const {
        const NpcCombatant* closest=nullptr;
        float best=0;
        for (const auto& npc : bandits) {
            if (!npc.actor.count || npc.health<=0) continue;
            const float dx=npc.position.x-x, dz=npc.position.z-z;
            const float distance=dx*dx+dz*dz;
            if (closest && distance>=best) continue;
            closest=&npc;
            best=distance;
        }
        if (!closest) return false;
        markerX=closest->position.x;
        markerZ=closest->position.z;
        return true;
    }
    bool inBattle() const;
    bool sneakHit() const { return sneakHitTime > 0; }
    bool playerDetected() const { return detected; }
    bool hasMovingRagdolls() const;
    bool nearCamp() const { return inRangeOfCamp; }
    bool defeated() const { return health <= 0.0f; }
    float healthFraction() const { return health * 0.01f; }
    float armourFraction() const { return armourCondition * 0.01f; }
    void restoreArmour(float fraction) { armourCondition = fraction * 100.0f; }
    float shieldFraction() const { return shieldCondition * 0.01f; }
    void restoreShield(float fraction) { shieldCondition = fraction * 100.0f; }
    std::array<float, guardPosts.size()> savedBanditHealth() const;
    void restoreProgress(float healthFraction, const std::array<float, guardPosts.size()>& banditHealth,
        MapPreview& map);
    int enemiesDefeated=0;
    float enemyHealth() const { return lastHitTime>0 ? lastHitHealth : -1.f; }
    float hitBearing() const { return strikeBearing; }
    float damageFeedback() const { return damageFlash / 0.55f; }
    bool landedHit() const { return hitFlash > 0.0f; }
    bool takeHitEffect(aiVector3D& point, aiVector3D& direction);
    float swingAngle() const;
    bool punching() const { return swinging && !swordSwing; }
    bool punchingLeft() const { return leftPunch; }
    float punchExtension() const;
};
