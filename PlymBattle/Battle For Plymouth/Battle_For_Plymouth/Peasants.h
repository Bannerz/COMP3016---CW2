#pragma once

#include <fstream>
#include <locale>
#include <sstream>

#include "MapPreview.h"
#include "PaintedPaths.h"
#include "PeasantBrain.h"
#include "PlayerPhysics.h"

class Peasants {
    static constexpr std::size_t noSpawn = static_cast<std::size_t>(-1);
    static constexpr unsigned modelCount = 6, slotsPerModel = 6;
    static constexpr float spawnDistance = 105.0f, despawnDistance = 135.0f;

    struct SpawnPoint {
        aiVector3D location;
        bool occupied = false;
    };

    struct Townsperson {
        MapPreview::AnimatedActor actor;
        unsigned model;
        PeasantBrain brain;
        std::size_t spawn = noSpawn;
    };

    std::vector<SpawnPoint> spawnPoints;
    std::vector<Townsperson> townsfolk;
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

    void refresh(const aiVector3D& nearby, const PlayerPhysics& player, MapPreview& map);

public:
    void load(MapPreview& map, const PlayerPhysics& player);
    void update(float dt, const aiVector3D& playerPosition, bool onFoot,
        const PlayerPhysics& player, MapPreview& map);
};

inline void Peasants::load(MapPreview& map, const PlayerPhysics& player)
{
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
        spawnPoints.push_back({{x, 0.0f, z}});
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
    const std::vector<aiMatrix4x4> vacant(slotsPerModel);
    for (unsigned model = 0; model < modelCount; ++model) {
        const std::string path = "assets/people/runtime/peasant_" + std::to_string(model + 1) + ".glb";
        std::vector<MapPreview::AnimatedActor> actors;
        if (!map.loadInstances(path.c_str(), vacant, &actors)) continue;
        for (const auto& actor : actors) {
            if (!actor.count) continue;
            map.setActorActive(actor, false);
            townsfolk.push_back({actor, model, {}});
        }
    }
    std::printf("Townsfolk: %zu settlement spots, %zu resident slots\n",
        spawnPoints.size(), townsfolk.size());
}

inline void Peasants::refresh(const aiVector3D& nearby, const PlayerPhysics& player, MapPreview& map)
{
    for (auto& person : townsfolk) {
        if (person.spawn == noSpawn) continue;
        if (distanceSquaredXZ(person.brain.home, nearby) <= despawnDistance * despawnDistance &&
            std::abs(person.brain.home.y - nearby.y) <= 62.0f) continue;
        spawnPoints[person.spawn].occupied = false;
        person.spawn = noSpawn;
        map.setActorActive(person.actor, false);
    }

    std::vector<std::pair<float, std::size_t>> candidates;
    for (std::size_t i = 0; i < spawnPoints.size(); ++i) {
        if (spawnPoints[i].occupied) continue;
        const float distance = distanceSquaredXZ(spawnPoints[i].location, nearby);
        if (distance <= spawnDistance * spawnDistance) candidates.emplace_back(distance, i);
    }
    std::sort(candidates.begin(), candidates.end());
    for (const auto& candidate : candidates) {
        const std::size_t point = candidate.second;
        const unsigned preferred = static_cast<unsigned>(point % modelCount);
        auto slot = std::find_if(townsfolk.begin(), townsfolk.end(), [&](const Townsperson& person) {
            return person.spawn == noSpawn && person.model == preferred;
        });
        if (slot == townsfolk.end()) {
            slot = std::find_if(townsfolk.begin(), townsfolk.end(),
                [](const Townsperson& person) { return person.spawn == noSpawn; });
            if (slot == townsfolk.end()) break;
        }
        auto p = spawnPoints[point].location;
        if (!player.sampleStandingGround(p.x, p.z, p.y, true) ||
            std::abs(p.y - nearby.y) > 50.0f ||
            (candidate.first < 4.0f && std::abs(p.y - nearby.y) < 2.0f)) continue;

        bool clear = true;
        for (const auto& person : townsfolk) {
            if (person.spawn == noSpawn) continue;
            if (distanceSquaredXZ(p, person.brain.position) < 1.44f &&
                std::abs(p.y - person.brain.position.y) < 1.5f) {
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
        map.setActorPose(slot->actor, transform(slot->brain), 0.0, 0.0f);
        map.setActorActive(slot->actor, true);
    }
}

inline void Peasants::update(float dt, const aiVector3D& playerPosition, bool onFoot,
    const PlayerPhysics& player, MapPreview& map)
{
    if (dt <= 0.0f || townsfolk.empty()) return;
    refreshDelay -= dt;
    // A large change of viewpoint, including fast travel, refreshes at once.
    if (refreshDelay <= 0.0f || (lastChecked - playerPosition).SquareLength() > 22.0f * 22.0f) {
        lastChecked = playerPosition;
        refreshDelay = 0.25f;
        refresh(playerPosition, player, map);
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
        const auto occupied = [&](const aiVector3D& position) {
            for (const auto& other : townsfolk) {
                if (&other == &person || other.spawn == noSpawn) continue;
                const auto delta = other.brain.position - position;
                if (std::abs(delta.y) < 1.5f && delta.x * delta.x + delta.z * delta.z < 1.0f)
                    return true;
            }
            return false;
        };
        person.brain.update(dt, playerPosition, onFoot, random, ground, occupied, plan);
        map.setActorPose(person.actor, transform(person.brain),
            person.brain.walkSeconds, person.brain.walkBlend);
    }
}
