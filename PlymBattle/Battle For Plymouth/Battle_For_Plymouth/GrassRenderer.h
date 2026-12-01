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

class GrassRenderer {
    static constexpr float chunkSize = 16.0f;
    static constexpr float drawDistance = 40.0f;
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

        Vertex point(float t, float across, float colour) const
        {
            const float offset = reach * t * t;
            return {x + dx * offset - dz * across, height * t,
                z + dz * offset + dx * across, colour, t};
        }
    };

    struct Mesh {
        GLuint vao = 0, vertices = 0, indices = 0, instances = 0;
        GLsizei indexCount = 0;

        static void addBlade(std::vector<Vertex>& points, std::vector<unsigned>& triangles,
            const Blade& blade, int segments)
        {
            const unsigned first = static_cast<unsigned>(points.size());
            for (int segment = 0; segment < segments; ++segment) {
                const float t = float(segment) / segments;
                const float width = blade.halfWidth * (1.0f - t) * (0.75f + 0.55f * t);
                points.push_back(blade.point(t, -width, blade.straw));
                points.push_back(blade.point(t, width, blade.straw));
                const unsigned left = first + 2 * segment;
                if (segment + 1 < segments) {
                    triangles.insert(triangles.end(),
                        {left, left + 1, left + 2, left + 1, left + 3, left + 2});
                } else {
                    triangles.insert(triangles.end(), {left, left + 1, left + 2});
                }
            }
            points.push_back(blade.point(1.0f, 0.0f, blade.straw));
        }

        static void addSeedHead(std::vector<Vertex>& points, std::vector<unsigned>& triangles,
            const Blade& stem)
        {
            // Two crossed tapered faces give the seed head a distinct silhouette from either side.
            for (int face = 0; face < 2; ++face) {
                const unsigned first = static_cast<unsigned>(points.size());
                Vertex left = stem.point(0.92f, 0.0f, 1.0f);
                Vertex right = left;
                const float width = stem.height * 0.022f;
                const float dx = face == 0 ? stem.dx : -stem.dz;
                const float dz = face == 0 ? stem.dz : stem.dx;
                left.x -= dx * width;
                left.z -= dz * width;
                right.x += dx * width;
                right.z += dz * width;
                points.insert(points.end(),
                    {stem.point(0.81f, 0.0f, 0.72f), left, right, stem.point(1.0f, 0.0f, 0.92f)});
                triangles.insert(triangles.end(), {first, first + 1, first + 2,
                    first + 1, first + 3, first + 2});
            }
        }

        void create(const Profile& profile, std::uint32_t seed, bool detailed)
        {
            std::vector<Vertex> points;
            std::vector<unsigned> triangles;
            const int bladeCount = detailed ? profile.blades : 2;
            const int segments = detailed ? profile.segments : 1;

            for (int blade = 0; blade < bladeCount; ++blade) {
                const float rootAngle = tau * randomUnit(seed);
                const float radius = profile.spread * std::sqrt(randomUnit(seed));
                const float turn = randomUnit(seed);
                const float heading = profile.swept ? 1.9f * (turn - 0.5f) : tau * turn;
                const float height = profile.minHeight + (profile.maxHeight - profile.minHeight) * randomUnit(seed);
                const float width = profile.halfWidth * (0.60f + 0.85f * randomUnit(seed));
                const float reach = profile.bend * height * (0.40f + 0.90f * randomUnit(seed));
                const float straw = randomUnit(seed) * (profile.swept ? 0.23f : 0.12f);
                addBlade(points, triangles, {std::cos(rootAngle) * radius, std::sin(rootAngle) * radius,
                    height, width * (detailed ? 1.0f : 1.5f), reach, straw,
                    std::cos(heading), std::sin(heading)}, segments);
            }
            // Use an independent seed so the simplified model keeps the same leading stem.
            seed = 0xae72b35du;
            const int stems = detailed ? profile.seedStems : std::min(1, profile.seedStems);
            for (int stem = 0; stem < stems; ++stem) {
                const float angle = tau * randomUnit(seed);
                const Blade blade{0.057f * std::cos(angle), 0.048f * std::sin(angle),
                    0.39f + 0.18f * randomUnit(seed), detailed ? 0.0027f : 0.006f,
                    0.045f + 0.07f * randomUnit(seed), 0.37f, std::cos(angle), std::sin(angle)};
                addBlade(points, triangles, blade, segments);
                if (detailed) addSeedHead(points, triangles, blade);
            }

            indexCount = static_cast<GLsizei>(triangles.size());
            glGenVertexArrays(1, &vao);
            glGenBuffers(1, &vertices);
            glGenBuffers(1, &indices);
            glGenBuffers(1, &instances);
            glBindVertexArray(vao);
            glBindBuffer(GL_ARRAY_BUFFER, vertices);
            glBufferData(GL_ARRAY_BUFFER, points.size() * sizeof(Vertex), points.data(), GL_STATIC_DRAW);
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
            glEnableVertexAttribArray(1);
            glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                reinterpret_cast<const void*>(offsetof(Vertex, straw)));

            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indices);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, triangles.size() * sizeof(unsigned),
                triangles.data(), GL_STATIC_DRAW);
            glBindBuffer(GL_ARRAY_BUFFER, instances);
            glEnableVertexAttribArray(4);
            glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(Instance), nullptr);
            glVertexAttribDivisor(4, 1);
            glEnableVertexAttribArray(5);
            glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, sizeof(Instance),
                reinterpret_cast<const void*>(offsetof(Instance, cosYaw)));
            glVertexAttribDivisor(5, 1);
            glEnableVertexAttribArray(6);
            glVertexAttribPointer(6, 2, GL_FLOAT, GL_FALSE, sizeof(Instance),
                reinterpret_cast<const void*>(offsetof(Instance, slopeX)));
            glVertexAttribDivisor(6, 1);
            glBindVertexArray(0);
        }

        void draw(const std::vector<Instance>& visible) const
        {
            if (visible.empty()) return;
            glBindVertexArray(vao);
            glBindBuffer(GL_ARRAY_BUFFER, instances);
            glBufferData(GL_ARRAY_BUFFER, visible.size() * sizeof(Instance),
                visible.data(), GL_STREAM_DRAW);
            glDrawElementsInstanced(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT,
                nullptr, static_cast<GLsizei>(visible.size()));
        }

        void release()
        {
            glDeleteVertexArrays(1, &vao);
            glDeleteBuffers(1, &vertices);
            glDeleteBuffers(1, &indices);
            glDeleteBuffers(1, &instances);
            *this = {};
        }
    };

    MapTextures::DensityImage mask, woodlandMask;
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

    static float randomUnit(std::uint32_t& state)
    {
        state += 0x9e3779b9u;
        std::uint32_t bits = state;
        bits = (bits ^ (bits >> 16)) * 0x21f0aaadu;
        bits = (bits ^ (bits >> 15)) * 0x735a2d97u;
        return float((bits ^ (bits >> 15)) >> 8) / 16777216.0f;
    }

    float density(float x, float z, const MapTextures::DensityImage& image) const
    {
        if (image.pixels.empty()) return 0.0f;
        const float u = (x - terrain.minimum.x) / (terrain.maximum.x - terrain.minimum.x);
        const float v = (z - terrain.minimum.z) / (terrain.maximum.z - terrain.minimum.z);
        if (u < 0.0f || u >= 1.0f || v < 0.0f || v >= 1.0f) return 0.0f;
        const auto column = static_cast<unsigned>(u * image.width);
        const auto row = static_cast<unsigned>(v * image.height);
        return image.pixels[std::size_t(row) * image.width + column] / 255.0f;
    }

    void populate(const PlayerPhysics& player, int chunkX, int chunkZ, std::vector<Tuft>& tufts) const
    {
        const float originX = chunkX * chunkSize;
        const float originZ = chunkZ * chunkSize;
        if (originX > planted.maximum.x || originX + chunkSize < planted.minimum.x ||
            originZ > planted.maximum.z || originZ + chunkSize < planted.minimum.z) return;

        constexpr float spacing = chunkSize / cellsPerSide;
        for (int row = 0; row < cellsPerSide; ++row) {
            for (int column = 0; column < cellsPerSide; ++column) {
                // Seed each cell independently so density edits keep the surviving tufts in place.
                std::uint32_t seed = std::uint32_t(chunkX) * 0x85ebca6bu ^
                    std::uint32_t(chunkZ) * 0xc2b2ae35u ^ std::uint32_t(row * cellsPerSide + column);
                const float x = originX + (column + randomUnit(seed)) * spacing;
                const float z = originZ + (row + randomUnit(seed)) * spacing;
                const float painted = density(x, z, mask);
                if (painted <= 0.0f) continue;
                const float shaded = density(x, z, woodlandMask) * std::min(painted * 5.0f, 1.0f);
                const float coverage = std::max(painted, shaded * 0.96f);
                if (randomUnit(seed) >= coverage) continue;

                float y, heightX, heightZ;
                if (!player.sampleTerrain(x, z, y) || y <= 0.55f ||
                    !player.sampleTerrain(x + 1.0f, z, heightX) ||
                    !player.sampleTerrain(x, z + 1.0f, heightZ)) continue;
                const float riseX = heightX - y;
                const float riseZ = heightZ - y;
                if (riseX * riseX + riseZ * riseZ > 0.65f * 0.65f) continue;

                const float yaw = tau * randomUnit(seed);
                const float scale = (0.64f + 0.64f * randomUnit(seed)) * (0.84f + 0.22f * coverage);
                constexpr float edgeDistance = 1.6f;
                const float nearby = std::min({density(x - edgeDistance, z, mask), density(x + edgeDistance, z, mask),
                    density(x, z - edgeDistance, mask), density(x, z + edgeDistance, mask)});
                const float verge = std::min(1.0f, std::max(0.0f, painted - nearby) * 2.2f);
                const float choice = randomUnit(seed);
                Growth growth = Turf;
                const float broadLeaves = shaded * 0.82f;
                const float remaining = (choice - broadLeaves) / (1.0f - broadLeaves);
                if (choice < broadLeaves) growth = WoodlandLeaves;
                else if (remaining < 0.035f + verge * 0.10f) growth = SeedHeads;
                else if (remaining < 0.15f + verge * 0.23f) growth = BentGrasses;
                else if (remaining < 0.44f + verge * 0.20f) growth = Meadow;
                tufts.push_back({{x, y - 0.025f, z, scale, std::cos(yaw), std::sin(yaw),
                    randomUnit(seed), randomUnit(seed), riseX, riseZ},
                    randomUnit(seed), 12.0f + 6.0f * randomUnit(seed), growth});
            }
        }
    }

    static int chunkAt(float coordinate)
    {
        return static_cast<int>(std::floor(coordinate / chunkSize));
    }

public:
    void load(const wchar_t* path, const PlayerPhysics& player, const wchar_t* woodlandPath = nullptr)
    {
        terrain = player.terrainBounds();
        if (terrain.isEmpty()) return;
        mask = MapTextures{}.loadDensityPng(path);
        if (mask.pixels.empty()) return;
        if (woodlandPath) woodlandMask = MapTextures{}.loadDensityPng(woodlandPath);
        const float pixelWidth = (terrain.maximum.x - terrain.minimum.x) / mask.width;
        const float pixelDepth = (terrain.maximum.z - terrain.minimum.z) / mask.height;
        for (unsigned row = 0; row < mask.height; ++row) {
            for (unsigned column = 0; column < mask.width; ++column) {
                if (!mask.pixels[std::size_t(row) * mask.width + column]) continue;
                const float x = terrain.minimum.x + column * pixelWidth;
                const float z = terrain.minimum.z + row * pixelDepth;
                planted.include(physx::PxVec3(x, terrain.minimum.y, z));
                planted.include(physx::PxVec3(x + pixelWidth, terrain.maximum.y, z + pixelDepth));
            }
        }
        if (planted.isEmpty()) return;

        const std::array<Profile, GrowthCount> profiles{{
            {12, 2, 0.075f, 0.175f, 0.0055f, 0.105f, 0.80f, false, 0}, // short turf
            { 8, 3, 0.130f, 0.285f, 0.0085f, 0.087f, 0.57f, false, 0}, // meadow blades
            { 7, 3, 0.145f, 0.340f, 0.0070f, 0.090f, 1.03f, true, 0},  // swept grass
            { 7, 3, 0.105f, 0.260f, 0.0070f, 0.079f, 0.61f, false, 2}, // seed stems
            {10, 2, 0.145f, 0.305f, 0.0280f, 0.135f, 1.22f, false, 0} // broad woodland leaves
        }};
        for (std::size_t i = 0; i < models.size(); ++i) {
            const std::uint32_t seed = 0x351f724bu * static_cast<std::uint32_t>(i + 1);
            models[i].nearMesh.create(profiles[i], seed, true);
            models[i].farMesh.create(profiles[i], seed, false);
        }
    }

    void draw(const PlayerPhysics& player, const physx::PxVec3& eye,
        float yaw, float pitch, float aspect, GLint passLocation, GLint timeLocation, float time)
    {
        const physx::PxVec3 range(drawDistance);
        const physx::PxBounds3 view(eye - range, eye + range);
        if (planted.isEmpty() || !planted.intersects(view)) {
            chunks.clear();
            return;
        }

        const int left = chunkAt(std::max(view.minimum.x, planted.minimum.x));
        const int right = chunkAt(std::min(view.maximum.x, planted.maximum.x));
        const int back = chunkAt(std::max(view.minimum.z, planted.minimum.z));
        const int front = chunkAt(std::min(view.maximum.z, planted.maximum.z));
        for (auto it = chunks.begin(); it != chunks.end();) {
            const int x = it->first.first;
            const int z = it->first.second;
            if (x < left - 1 || x > right + 1 || z < back - 1 || z > front + 1) {
                it = chunks.erase(it);
            } else {
                ++it;
            }
        }

        const float sinYaw = std::sin(yaw), cosYaw = std::cos(yaw);
        const float sinPitch = std::sin(pitch), cosPitch = std::cos(pitch);
        const physx::PxVec3 rightAxis(cosYaw, 0.0f, sinYaw);
        const physx::PxVec3 upAxis(sinYaw * sinPitch, cosPitch, -cosYaw * sinPitch);
        const physx::PxVec3 forward(sinYaw * cosPitch, -sinPitch, -cosYaw * cosPitch);
        const float verticalSlope = std::tan(tau / 12.0f); // Half of the map's 60-degree vertical FOV.
        const float horizontalSlope = verticalSlope * aspect;
        // Allow for the tallest seed heads and wind movement at the edge of the viewport.
        constexpr float tuftRadius = 0.86f;
        const float horizontalPadding = tuftRadius * std::sqrt(1.0f + horizontalSlope * horizontalSlope);
        const float verticalPadding = tuftRadius * std::sqrt(1.0f + verticalSlope * verticalSlope);
        for (auto& model : models) {
            model.nearInstances.clear();
            model.farInstances.clear();
        }
        for (int z = back; z <= front; ++z) {
            for (int x = left; x <= right; ++x) {
                const float minX = x * chunkSize, minZ = z * chunkSize;
                const float dx = std::max(0.0f, std::max(minX - eye.x, eye.x - (minX + chunkSize)));
                const float dz = std::max(0.0f, std::max(minZ - eye.z, eye.z - (minZ + chunkSize)));
                if (dx * dx + dz * dz > drawDistance * drawDistance) continue;
                auto& chunk = chunks[{x, z}];
                if (chunk.low > chunk.high) player.terrainHeightRange(minX, minZ, chunkSize, chunk.low, chunk.high);
                const float dy = std::max(0.0f, std::max(chunk.low - 0.03f - eye.y, eye.y - chunk.high));
                if (dx * dx + dy * dy + dz * dz > drawDistance * drawDistance) continue;
                const physx::PxVec3 centre(minX + chunkSize * 0.5f, (chunk.low + chunk.high) * 0.5f,
                    minZ + chunkSize * 0.5f);
                const auto offset = centre - eye;
                const float radius = std::sqrt(0.5f * chunkSize * chunkSize +
                    0.25f * (chunk.high - chunk.low) * (chunk.high - chunk.low)) + tuftRadius + 0.03f;
                const float centreDepth = offset.dot(forward);
                if (centreDepth < -radius ||
                    std::abs(offset.dot(rightAxis)) > centreDepth * horizontalSlope + radius * (1.0f + horizontalSlope) ||
                    std::abs(offset.dot(upAxis)) > centreDepth * verticalSlope + radius * (1.0f + verticalSlope)) continue;
                if (!chunk.populated) {
                    populate(player, x, z, chunk.tufts);
                    chunk.populated = true;
                }
                for (const auto& tuft : chunk.tufts) {
                    const auto& root = tuft.instance;
                    const auto offset = physx::PxVec3(root.x, root.y, root.z) - eye;
                    const float distanceSquared = offset.magnitudeSquared();
                    if (distanceSquared >= drawDistance * drawDistance) continue;
                    const float depth = offset.dot(forward);
                    if (depth < -tuftRadius ||
                        std::abs(offset.dot(rightAxis)) > depth * horizontalSlope + horizontalPadding ||
                        std::abs(offset.dot(upAxis)) > depth * verticalSlope + verticalPadding) continue;

                    auto& model = models[tuft.growth];
                    if (distanceSquared < tuft.switchDistance * tuft.switchDistance) {
                        model.nearInstances.push_back(root);
                    } else {
                        const float distance = std::sqrt(distanceSquared);
                        // Thin by a stable per-tuft threshold to spread the transition over distance.
                        const float nearFade = 1.0f - 0.82f *
                            std::min((distance - tuft.switchDistance) / 8.0f, 1.0f);
                        const float farFade = std::min((drawDistance - distance) / 8.0f, 1.0f);
                        if (tuft.keep < nearFade * farFade) {
                            model.farInstances.push_back(root);
                        }
                    }
                }
            }
        }

        if (std::all_of(models.begin(), models.end(), [](const GrowthMeshes& model) {
            return model.nearInstances.empty() && model.farInstances.empty();
        })) return;
        glUniform1i(passLocation, 1);
        glUniform1f(timeLocation, time);
        for (const auto& model : models) {
            model.nearMesh.draw(model.nearInstances);
            model.farMesh.draw(model.farInstances);
        }
        glBindVertexArray(0);
        glUniform1i(passLocation, 0);
    }

    void release()
    {
        for (auto& model : models) {
            model.nearMesh.release();
            model.farMesh.release();
        }
    }
};
