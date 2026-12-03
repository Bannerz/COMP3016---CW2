#pragma once

#include "MapPreview.h"
#include "PlayerPhysics.h"

inline void loadPeasants(MapPreview& map, const PlayerPhysics& player)
{
    struct PeasantPlacement {
        unsigned model;
        float x, z, yaw;
    };
    // World X and Z in metres, with yaw in degrees. Height comes from PhysX.
    constexpr PeasantPlacement placements[] = {
        // St Andrew's
        {1, -84.5f, 151.5f, 150.0f},
        {4, -84.5f, 153.0f, -55.0f},
        {6, -70.5f, 137.0f, 45.0f},
        // Brookfield Farm
        {2, -554.0f, -229.0f, 20.0f},
        {5, -549.0f, -233.0f, 80.0f},
        // Brookside Market
        {3, -633.0f, -371.0f, -30.0f},
        {6, -634.5f, -372.0f, 130.0f},
        {1, -647.0f, -376.0f, 70.0f},
        // Harbour Smithy
        {4, -274.0f, 141.0f, 70.0f},
        {2, -272.5f, 140.0f, -120.0f},
        // North Road Market
        {5, -252.0f, -891.0f, 15.0f},
        {3, -250.5f, -893.0f, -95.0f},
        // Eastmeadow Market
        {6, 1157.0f, -173.0f, -100.0f},
        {2, 1159.0f, -171.0f, 70.0f},
        {4, 1144.0f, -175.0f, 130.0f},
    };

    std::vector<aiMatrix4x4> instances[6];
    for (const auto& placement : placements) {
        float ground = 0.0f;
        if (!player.sampleStandingGround(placement.x, placement.z, ground)) {
            std::fprintf(stderr, "No clear ground for peasant at (%.1f, %.1f)\n", placement.x, placement.z);
            continue;
        }
        aiMatrix4x4 translation, rotation;
        aiMatrix4x4::Translation({placement.x, ground, placement.z}, translation);
        aiMatrix4x4::RotationY(placement.yaw * 0.01745329252f, rotation);
        instances[placement.model - 1].push_back(translation * rotation);
    }

    std::size_t loaded = 0;
    for (unsigned i = 0; i < 6; ++i) {
        const std::string path = "assets/people/runtime/peasant_" + std::to_string(i + 1) + ".glb";
        if (map.loadInstances(path.c_str(), instances[i])) loaded += instances[i].size();
    }
    std::printf("Placed %zu peasants\n", loaded);
}
