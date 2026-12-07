#pragma once

#include "MapTextures.h"
#include "PlayerPhysics.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <utility>
#include <vector>

class FieldCrops;
class SmithyTrail;

class GrassRenderer {
    static constexpr float chunkSize = 16.0f;
    static constexpr int cellsPerSide = 128;
    static constexpr float tau = 6.2831853f;

    enum Growth { Turf, Meadow, BentGrasses, SeedHeads, WoodlandLeaves, GrowthCount };

    struct Vertex {
        float x, y, z;
        float straw, height;
    };

    struct Instance {
        float x, y, z, scale;
        float cosYaw, sinYaw, shade, dry;
        float slopeX, slopeZ;
    };

    struct Tuft {
        Instance instance;
        float keep, switchDistance;
        Growth growth;
    };

    struct Profile {
        int blades, segments;
        float minHeight, maxHeight, halfWidth, spread, bend;
        bool swept;
        int seedStems;
    };

    struct Blade {
        float x, z, height, halfWidth, reach, straw;
        float dx, dz;

        Vertex point(float t, float across, float colour) const;
    };

    struct Mesh {
        GLuint vao = 0, vertices = 0, indices = 0, instances = 0;
        GLsizei indexCount = 0;

        static void addBlade(std::vector<Vertex>& points, std::vector<unsigned>& triangles,
            const Blade& blade, int segments);

        static void addSeedHead(std::vector<Vertex>& points, std::vector<unsigned>& triangles,
            const Blade& stem);

        void create(const Profile& profile, std::uint32_t seed, bool detailed);

        void draw(const std::vector<Instance>& visible) const;

        void release();
    };

    MapTextures::DensityImage mask, woodlandMask, pathMask;
    const FieldCrops* fields = nullptr;
    const SmithyTrail* trail = nullptr;
    physx::PxBounds3 terrain = physx::PxBounds3::empty();
    physx::PxBounds3 planted = physx::PxBounds3::empty();
    struct Chunk {
        float low = 1.0f, high = -1.0f;
        bool populated = false;
        std::vector<Tuft> tufts;
    };
    std::map<std::pair<int, int>, Chunk> chunks;
    struct GrowthMeshes {
        Mesh nearMesh, farMesh;
        std::vector<Instance> nearInstances, farInstances;
    };
    std::array<GrowthMeshes, GrowthCount> models;

    static float randomUnit(std::uint32_t& state);

    float density(float x, float z, const MapTextures::DensityImage& image) const;

    void populate(const PlayerPhysics& player, int chunkX, int chunkZ, std::vector<Tuft>& tufts) const;

    static int chunkAt(float coordinate);

public:
    void load(const wchar_t* path, const PlayerPhysics& player, const wchar_t* woodlandPath = nullptr,
        const wchar_t* paths = nullptr, const FieldCrops* fieldCrops = nullptr, const SmithyTrail* smithyTrail = nullptr);

    void draw(const PlayerPhysics& player, const physx::PxVec3& eye,
        float yaw, float pitch, float aspect, GLint passLocation, GLint timeLocation, float time,
        float drawDistance = 40.0f);

    void release();
};
