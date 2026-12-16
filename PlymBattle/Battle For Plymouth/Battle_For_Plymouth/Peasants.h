#pragma once

#include <fstream>
#include <locale>
#include <sstream>

#include "MapPreview.h"
#include "CampCombat.h"
#include "PaintedPaths.h"
#include "PeasantBrain.h"
#include "ResidentIdentity.h"
#include "PlayerPhysics.h"
#include "SmithQuest.h"

class Peasants {
    static constexpr std::size_t noSpawn = static_cast<std::size_t>(-1);
    static constexpr unsigned modelCount = residents::female.size(), slotsPerModel = 6;
    static constexpr float spawnDistance = 105.0f, despawnDistance = 135.0f;
    static constexpr float corpseDistance = 55.0f;

    struct SpawnPoint {
        aiVector3D location;
        std::string name;
        bool occupied = false;
        float health = 90.0f;
    };

    struct Townsperson {
        NpcCombatant fighter;
        unsigned model;
        PeasantBrain brain;
        std::size_t spawn = noSpawn;
    };

    // Ambient residents take staggered breaks. Story speakers have their own pool.
    double routineSeconds=0;
    bool night=false;
    bool resting(std::size_t id) const { return night && id%4!=0; }
    bool meal(std::size_t id) const {
        return !night && std::fmod(routineSeconds+37*(id%13),480.)<50.;
    }
    std::vector<SpawnPoint> spawnPoints;
    std::vector<Townsperson> townsfolk;
    struct Worshipper {
        MapPreview::AnimatedActor actor;
        aiVector3D seat;
        std::string name;
        bool visible = false;
    };
    std::vector<Worshipper> congregation;
    NpcCombatant smith;
    PaintedPaths paths;
    std::mt19937 random{1450};
    aiVector3D lastChecked;
    float refreshDelay = 0.0f;

    static aiMatrix4x4 transform(const PeasantBrain& brain)
    {
        aiMatrix4x4 translation, rotation;
        aiMatrix4x4::Translation(brain.position, translation);
        aiMatrix4x4::RotationY(brain.yaw, rotation);
        return translation * rotation;
    }

    static float distanceSquaredXZ(const aiVector3D& a, const aiVector3D& b)
    {
        const float x = a.x - b.x, z = a.z - b.z;
        return x * x + z * z;
    }

    void refresh(const aiVector3D& nearby, const PlayerPhysics& player, MapPreview& map, bool arriving);

public:
    std::array<MapPreview::AnimatedActor,2 * modelCount> speakers{};
    std::array<MapPreview::AnimatedActor,2> survivors{};
    void load(MapPreview& map, const PlayerPhysics& player, const aiMatrix4x4* toChurch = nullptr);
    void update(float dt, const aiVector3D& playerPosition, bool onFoot,
        const PlayerPhysics& player, MapPreview& map);

    void setRoutine(double seconds,bool afterDark) { routineSeconds=seconds; night=afterDark; }
    std::string chatter(const aiVector3D& eye,const PlayerPhysics& player,std::string& answer) const {
        const Townsperson* speaker=nullptr;
        float closest=36;
        for (const auto& p : townsfolk) {
            if (p.spawn==noSpawn || p.fighter.health<=0 || p.fighter.reaction!=NpcCombatant::Reaction::Peaceful) continue;
            const auto pos=p.fighter.position;
            const float d=(pos-eye).SquareLength();
            if (d<closest && player.clearMeleePath({eye.x,eye.y,eye.z},{pos.x,pos.y+1.4f,pos.z})) {
                closest=d;
                speaker=&p;
            }
        }
        if (!speaker) return {};
        const auto id=speaker->spawn;
        for (const auto& other : townsfolk) {
            if (&other==speaker || other.spawn==noSpawn || other.fighter.health<=0 ||
                other.fighter.reaction!=NpcCombatant::Reaction::Peaceful) continue;
            const auto pos=other.fighter.position;
            if ((pos-speaker->fighter.position).SquareLength()>10 ||
                !player.clearMeleePath({eye.x,eye.y,eye.z},{pos.x,pos.y+1.4f,pos.z})) continue;
            const bool market=(int(routineSeconds/28)+int(id))%2==0;
            const auto question=night ? "Did you hear the watch?" :
                market ? "Any flour left at market?" : "Have the boats come in?";
            const auto response=night ? "Aye. Keep the shutters barred." :
                market ? "Try Nell before the bells." : "Two at the quay already.";
            answer=spawnPoints[other.spawn].name+"   "+response;
            return spawnPoints[id].name+"   "+question;
        }
        const char* greeting=night ? "Best get indoors before the bells." : meal(id) ?
            "A bite of bread before I go back." : closest<10 ? "Good day to you." : "Fair wind for the fishermen.";
        return spawnPoints[id].name+"   "+greeting;
    }
    bool smithLoaded() const { return smith.actor.count > 0; }
    bool smithAlive() const { return smith.health > 0.0f; }
    float smithHealth() const { return smith.health; }
    void restoreSmithHealth(float health, MapPreview& map) {
        if (!smithLoaded()) return;
        smith.health = health;
        if (health <= 0.0f) {
            smith.fall = 1.0f;
            map.setActorActive(smith.actor, false);
        }
    }
    bool smithAvailable() const {
        return smithAlive() && smith.reaction == NpcCombatant::Reaction::Peaceful;
    }
    aiVector3D smithPosition() const { return smith.position; }
    bool hasMovingRagdolls() const {
        return smith.ragdoll || std::any_of(townsfolk.begin(), townsfolk.end(),
            [](const Townsperson& person) { return bool(person.fighter.ragdoll); });
    }

    template<class Visitor>
    void visitCombatants(const Visitor& visitor) {
        if (smithLoaded()) visitor(smith, true);
        for (auto& person : townsfolk)
            if (person.spawn != noSpawn) visitor(person.fighter, false);
    }

    template<class Visitor>
    void visitResidents(const Visitor& visit) const {
        if (smithLoaded() && smithAlive()) visit(smith.position,"Will");
        for (const auto& person : congregation)
            if (person.visible) visit(person.seat,person.name.c_str(),1.12f);
        for (const auto& person : townsfolk) {
            if (person.spawn == noSpawn || person.fighter.health <= 0 || !person.fighter.actor.count) continue;
            visit(person.fighter.position,spawnPoints[person.spawn].name.c_str());
        }
    }

    void provoke(NpcCombatant& npc) {
        if (npc.health <= 0.0f || npc.reaction != NpcCombatant::Reaction::Peaceful) return;
        npc.reaction = PeasantBrain::random(random, 0.0f, 1.0f) < 0.45f ?
            NpcCombatant::Reaction::Fight : NpcCombatant::Reaction::Flee;
        npc.reactionTime = npc.reaction == NpcCombatant::Reaction::Fight ? 32.0f : 7.0f;
    }

    void calm() {
        visitCombatants([](NpcCombatant& npc, bool) {
            npc.reaction = NpcCombatant::Reaction::Peaceful;
            npc.searchRemaining = 0.0f;
            npc.windup = npc.recovery = npc.flinch = 0.0f;
        });
    }
};

inline void Peasants::load(MapPreview& map, const PlayerPhysics& player, const aiMatrix4x4* toChurch)
{
    smith.home = smith.position = {SmithQuest::smithX, SmithQuest::smithY, SmithQuest::smithZ};
    aiMatrix4x4 smithTransform;
    aiMatrix4x4::Translation(smith.home, smithTransform);
    std::vector<MapPreview::AnimatedActor> smithActors;
    if (map.loadInstances("assets/people/runtime/blacksmith.glb", {smithTransform}, &smithActors) &&
        !smithActors.empty() && smithActors.front().count) {
        smith.actor = smithActors.front();
        smith.health = 150.0f;
    }
    std::ifstream config("assets/people/SettlementSpawns.txt");
    if (!config) {
        std::fprintf(stderr, "Cannot read the settlement spawn points\n");
        return;
    }
    std::string line;
    for (unsigned number = 1; std::getline(config, line); ++number) {
        std::istringstream row(line);
        row.imbue(std::locale::classic());
        row >> std::ws;
        if (row.eof() || row.peek() == '#') continue;
        float x = 0.0f, z = 0.0f;
        if (!(row >> x >> z) || !std::isfinite(x) || !std::isfinite(z)) {
            std::fprintf(stderr, "Invalid settlement spawn point on line %u\n", number);
            continue;
        }
        spawnPoints.push_back({{x, 0.0f, z}, residents::nameFor(spawnPoints.size())});
    }
    if (spawnPoints.empty()) return;

    const auto bounds = player.terrainBounds();
    if (!bounds.isEmpty()) {
        MapTextures loader;
        const auto roads = loader.loadDensityPng(L"assets/world/Boundary_Roads.png");
        const auto approaches = loader.loadDensityPng(L"assets/world/Access_Paths.png");
        const auto& layout = roads.pixels.empty() ? approaches : roads;
        if (!layout.pixels.empty()) {
            std::vector<bool> mask(layout.pixels.size());
            const auto sample = [&](const MapTextures::DensityImage& image, unsigned x, unsigned z) {
                if (image.pixels.empty()) return false;
                const unsigned column = x * image.width / layout.width;
                const unsigned row = z * image.height / layout.height;
                return image.pixels[static_cast<std::size_t>(row) * image.width + column] >= 100;
            };
            for (unsigned z = 0; z < layout.height; ++z) {
                for (unsigned x = 0; x < layout.width; ++x)
                    mask[static_cast<std::size_t>(z) * layout.width + x] =
                        sample(roads, x, z) || sample(approaches, x, z);
            }
            paths.setMask(layout.width, layout.height, bounds.minimum.x, bounds.minimum.z,
                bounds.maximum.x - bounds.minimum.x, bounds.maximum.z - bounds.minimum.z, std::move(mask));
        }
    }

    // Load six mesh/rig prototypes once. Their reusable slots have no visible
    // model, pose update, shadow or brain until a nearby spawn point claims one.

    // Measured on the Minster oak seats, in the floor node's glTF space.
    // Each pair shares one resident prototype. Keep the central aisle free.
    struct Seat { float x,z,bow; };
    static constexpr Seat seats[][2] = {
        {{-5.52f, 8.82f,.11f}, { .46f,-6.25f,.18f}},
        {{-4.68f, 8.82f,.19f}, {-10.3f,4.92f,.08f}},
        {{-.53f, 6.22f,.08f}, {-5.09f,-9.85f,.15f}},
        {{ .32f, 6.22f,.15f}, { 5.37f,-4.95f,.22f}},
        {{-4.39f, 3.62f,.20f}, {-.64f,-12.45f,.09f}},
        {{-5.22f,-3.55f,.09f}, { .23f,10.12f,.17f}}
    };
    static_assert(std::size(seats)==modelCount);
    const auto church = toChurch ? aiMatrix4x4(*toChurch).Inverse() : aiMatrix4x4{};
    for (unsigned model = 0; model < modelCount; ++model) {
        const std::string path = "assets/people/runtime/peasant_" + std::to_string(model + 1) + ".glb";
        std::vector<MapPreview::AnimatedActor> actors;
        const std::vector<aiMatrix4x4> vacant(slotsPerModel+2+(model<survivors.size())+(toChurch ? 2 : 0));
        if (!map.loadInstances(path.c_str(), vacant, &actors) || actors.size()!=vacant.size()) continue;
        if (toChurch) for (unsigned i=0; i<2; ++i) {
            const auto actor=actors.back();
            actors.pop_back();
            if (!actor.count) continue;
            const auto& seat=seats[model][i];
            aiMatrix4x4 offset;
            aiMatrix4x4::Translation({seat.x,.795f,seat.z},offset);
            const auto placement=church*offset;
            NpcActionPose pose;
            pose.seatedBow=seat.bow;
            map.setActorPose(actor,placement,0,0,pose);
            map.setActorActive(actor,false);
            congregation.push_back({actor,placement*aiVector3D{},residents::nameFor(192+i*modelCount+model)});
        }
        if (model<survivors.size()) {
            survivors[model]=actors.back();
            map.setActorActive(actors.back(),false);
            actors.pop_back();
        }
        // Two speakers can share a model when quests overlap nearby services.
        for (unsigned slot : {model, model + modelCount}) {
            speakers[slot] = actors.back();
            map.setActorActive(actors.back(),false);
            actors.pop_back();
        }
        for (const auto& actor : actors) {
            if (!actor.count) continue;
            map.setActorActive(actor, false);
            NpcCombatant fighter;
            fighter.actor = actor;
            townsfolk.push_back({std::move(fighter), model, {}});
        }
    }
    std::printf("Townsfolk: %zu settlement spots, %zu resident slots\n",
        spawnPoints.size(), townsfolk.size());
}

inline void Peasants::refresh(const aiVector3D& nearby, const PlayerPhysics& player, MapPreview& map, bool arriving)
{
    for (auto& person : townsfolk) {
        if (person.spawn == noSpawn) continue;
        const bool dead = person.fighter.health <= 0.0f;
        const auto& anchor = dead ? person.fighter.position : person.fighter.home;
        const bool retiring=resting(person.spawn) && person.fighter.reaction==NpcCombatant::Reaction::Peaceful;
        const float range = dead ? corpseDistance : retiring ? 80.f : despawnDistance;
        if (distanceSquaredXZ(anchor, nearby) <= range * range &&
            std::abs(anchor.y - nearby.y) <= 62.0f) continue;
        auto& point = spawnPoints[person.spawn];
        point.occupied = false;
        point.health = person.fighter.health;
        person.spawn = noSpawn;
        person.fighter.ragdoll.reset();
        map.setActorActive(person.fighter.actor, false);
    }

    std::vector<std::pair<float, std::size_t>> candidates;
    for (std::size_t i = 0; i < spawnPoints.size(); ++i) {
        if (resting(i) || spawnPoints[i].occupied || spawnPoints[i].health <= 0.0f) continue;
        const float distance = distanceSquaredXZ(spawnPoints[i].location, nearby);
        // A slot becoming free in a crowded district must not materialise a
        // resident beside the player. Populate the full district on arrival.
        if (!arriving && distance < 28.f*28.f) continue;
        if (distance <= spawnDistance * spawnDistance) candidates.emplace_back(distance, i);
    }
    std::sort(candidates.begin(), candidates.end());
    for (const auto& candidate : candidates) {
        const std::size_t point = candidate.second;
        const unsigned preferred = residents::modelFor(point);
        auto slot = std::find_if(townsfolk.begin(), townsfolk.end(), [&](const Townsperson& person) {
            return person.spawn == noSpawn && person.model == preferred;
        });
        if (slot == townsfolk.end()) {
            slot = std::find_if(townsfolk.begin(), townsfolk.end(),
                [point](const Townsperson& person) {
                    return person.spawn == noSpawn && residents::compatible(point, person.model);
                });
            if (slot == townsfolk.end()) continue;
        }
        auto p = spawnPoints[point].location;
        if (!player.sampleStandingGround(p.x, p.z, p.y, true) ||
            std::abs(p.y - nearby.y) > 50.0f ||
            (candidate.first < 4.0f && std::abs(p.y - nearby.y) < 2.0f)) continue;

        bool clear = true;
        for (const auto& person : townsfolk) {
            if (person.spawn == noSpawn || person.fighter.health <= 0.0f) continue;
            if (distanceSquaredXZ(p, person.fighter.position) < 1.44f &&
                std::abs(p.y - person.fighter.position.y) < 1.5f) {
                clear = false;
                break;
            }
        }
        if (!clear) continue;
        slot->spawn = point;
        spawnPoints[point].occupied = true;
        slot->brain = {};
        slot->brain.position = slot->brain.home = p;
        slot->brain.yaw = PeasantBrain::random(random, -3.14159f, 3.14159f);
        slot->brain.wait = PeasantBrain::random(random, 0.8f, 4.0f);
        const auto actor = slot->fighter.actor;
        slot->fighter = {};
        slot->fighter.actor = actor;
        slot->fighter.home = slot->fighter.position = p;
        slot->fighter.yaw = slot->brain.yaw;
        slot->fighter.health = spawnPoints[point].health;
        map.setActorFrozen(actor, false);
        map.setActorPose(actor, transform(slot->brain), 0.0, 0.0f);
        map.setActorActive(actor, true);
    }
}

inline void Peasants::update(float dt, const aiVector3D& playerPosition, bool onFoot,
    const PlayerPhysics& player, MapPreview& map)
{
    if (dt <= 0.0f) return;
    for (auto& person : congregation) {
        const float range = person.visible ? 65.f : 55.f;
        const bool nearby = distanceSquaredXZ(playerPosition,person.seat) < range*range;
        if (person.visible == nearby) continue;
        person.visible = nearby;
        map.setActorActive(person.actor,nearby);
    }
    if (townsfolk.empty()) return;
    refreshDelay -= dt;
    // A large change of viewpoint, including fast travel, refreshes at once.
    const bool arriving = (lastChecked - playerPosition).SquareLength() > 22.0f * 22.0f;
    if (refreshDelay <= 0.0f || arriving) {
        lastChecked = playerPosition;
        refreshDelay = 0.25f;
        refresh(playerPosition, player, map, arriving);
    }

    const auto ground = [&](aiVector3D& p) {
        return player.sampleStandingGround(p.x, p.z, p.y, true);
    };
    const auto staticGround = [&](aiVector3D& p) {
        return player.sampleStandingGround(p.x, p.z, p.y);
    };
    const auto plan = [&](const aiVector3D& position, const aiVector3D& home,
        std::mt19937& generator, std::vector<aiVector3D>& route) {
        return paths.plan(position, home, generator, staticGround, route);
    };
    for (auto& person : townsfolk) {
        if (person.spawn == noSpawn) continue;
        auto& fighter = person.fighter;
        if (fighter.health <= 0.0f) continue;
        if (fighter.reaction != NpcCombatant::Reaction::Peaceful) {
            person.brain.state = PeasantBrain::State::Idle;
            person.brain.wait = 0.8f;
            continue;
        }
        person.brain.position = fighter.position;
        person.brain.yaw = fighter.yaw;
        person.brain.walkSeconds = fighter.walkTime;
        person.brain.walkBlend = fighter.walkBlend;
        const auto occupied = [&](const aiVector3D& position) {
            if (onFoot && !player.npcMoveClear({fighter.position.x, fighter.position.y, fighter.position.z},
                {position.x, position.y, position.z})) return true;
            for (const auto& other : townsfolk) {
                if (&other == &person || other.spawn == noSpawn || other.fighter.health <= 0.0f) continue;
                const auto delta = other.fighter.position - position;
                if (std::abs(delta.y) < 1.5f && delta.x * delta.x + delta.z * delta.z < 1.0f)
                    return true;
            }
            return false;
        };
        if (meal(person.spawn) && person.brain.state==PeasantBrain::State::Idle)
            person.brain.wait=std::max(person.brain.wait,1.f);
        person.brain.update(dt, playerPosition, onFoot, random, ground, occupied, plan);
        fighter.position = person.brain.position;
        fighter.yaw = person.brain.yaw;
        fighter.walkTime = person.brain.walkSeconds;
        fighter.walkBlend = person.brain.walkBlend;
        map.setActorPose(fighter.actor, transform(person.brain),
            person.brain.walkSeconds, person.brain.walkBlend);
    }
}
