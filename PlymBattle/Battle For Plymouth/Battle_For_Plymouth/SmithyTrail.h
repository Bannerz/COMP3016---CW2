#pragma once

#include <array>
#include <cstdint>
#include <vector>
#include <GL/glew.h>

class MapPreview;
class PlayerPhysics;

class SmithyTrail {
    struct Point { float x, z, halfWidth, distance; };
    struct Position { float x, z, dx, dz, halfWidth; };
    using Texel = std::array<std::uint8_t, 4>;

    std::vector<Point> points;
    std::vector<Texel> mask;
    float minX = 0, minZ = 0;
    int width = 0, height = 0;
    GLuint texture = 0;

    bool readRoute();
    void rasterize();
    Position sample(float distance, float offset = 0) const;
    void placeScenery(MapPreview& map, PlayerPhysics& player) const;

public:
    bool load(GLuint program, MapPreview& map, PlayerPhysics& player);
    float wear(float x, float z) const;
    void release();
};
