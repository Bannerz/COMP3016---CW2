#define GLEW_STATIC
#include "TerrainLod.h"
#include "TerrainData.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <assimp/vector3.inl>

namespace {
constexpr int baseCells = 16;
constexpr int subdivisions = 2;
constexpr int cells = baseCells * subdivisions;
constexpr int points = cells + 1;

using Index = std::uint16_t;
Index index(int x, int z) { return static_cast<Index>(z * points + x); }

void buildTopology(std::vector<Index>& indices, int stride)
{
    for (int z = 0; z < cells; z += stride) {
        for (int x = 0; x < cells; x += stride) {
            const int right = x + stride, front = z + stride;
            if (stride == 1 || (x != 0 && z != 0 && right != cells && front != cells)) {
                indices.insert(indices.end(), {index(x, z), index(x, front), index(right, z),
                    index(right, z), index(x, front), index(right, front)});
                continue;
            }
            // Every LOD keeps the same edge points. Split outside faces into a fan
            // so the coarser tiles meet finer neighbours without T-junctions.
            std::vector<Index> edge{index(x, z)};
            for (int i = x == 0 ? 1 : stride; i <= stride; i += x == 0 ? 1 : stride)
                edge.push_back(index(x, z + i));
            for (int i = front == cells ? 1 : stride; i <= stride; i += front == cells ? 1 : stride)
                edge.push_back(index(x + i, front));
            for (int i = right == cells ? 1 : stride; i <= stride; i += right == cells ? 1 : stride)
                edge.push_back(index(right, front - i));
            for (int i = z == 0 ? 1 : stride; i <= stride; i += z == 0 ? 1 : stride)
                edge.push_back(index(right - i, z));
            const Index centre = index(x + stride / 2, z + stride / 2);
            for (std::size_t i = 1; i < edge.size(); ++i)
                indices.insert(indices.end(), {centre, edge[i - 1], edge[i]});
        }
    }
}
}

bool TerrainLod::create(GLuint program, const TerrainData& data, const float (&paint)[4])
{
    if (ready() || paint[2] <= 0.0f || paint[3] <= 0.0f) return false;
    const int lastX = static_cast<int>(data.width) - 1, lastZ = static_cast<int>(data.depth) - 1;
    const auto height = [&](int x, int z) { return data.heights[std::size_t(z) * data.width + x]; };
    for (int z = 0; z < lastZ; z += baseCells) {
        for (int x = 0; x < lastX; x += baseCells) {
            const int right = std::min(lastX, x + baseCells), front = std::min(lastZ, z + baseCells);
            float low = height(x, z), high = low, roughness = 0;
            for (int row = z; row <= front; ++row) {
                for (int col = x; col <= right; ++col) {
                    const float y = height(col, row);
                    low = std::min(low, y);
                    high = std::max(high, y);
                    if (col > x && col < right)
                        roughness = std::max(roughness, std::abs(y - .5f * (height(col - 1, row) + height(col + 1, row))));
                    if (row > z && row < front)
                        roughness = std::max(roughness, std::abs(y - .5f * (height(col, row - 1) + height(col, row + 1))));
                }
            }
            const aiVector3D half((right - x) * data.stepX * .5f, (high - low) * .5f + .05f,
                (front - z) * data.stepZ * .5f);
            tiles.push_back({{data.minX + x * data.stepX + half.x, .5f * (low + high),
                data.minZ + z * data.stepZ + half.z}, half, x * subdivisions, z * subdivisions,
                roughness, low < 1.75f && high > -1.75f});
        }
    }

    std::vector<Index> topology;
    for (unsigned lod = 0; lod < levels.size(); ++lod) {
        auto& level = levels[lod];
        level.offset = static_cast<GLint>(topology.size());
        buildTopology(topology, 1 << lod);
        level.count = static_cast<GLsizei>(topology.size() - level.offset);
    }
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenBuffers(1, &indices);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indices);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, topology.size() * sizeof(Index), topology.data(), GL_STATIC_DRAW);
    glBindVertexArray(0);
    pass = glGetUniformLocation(program, "uTerrainGridPass");
    origin = glGetUniformLocation(program, "uTerrainChunkOrigin");
    glProgramUniform4f(program, glGetUniformLocation(program, "uTerrainGrid"),
        data.minX, data.minZ, data.stepX, data.stepZ);
    glProgramUniform4fv(program, glGetUniformLocation(program, "uTerrainPaintRegion"), 1, paint);
    std::printf("Terrain LOD: %zu tiles, %.2f m near to %.2f m far\n", tiles.size(), data.stepX * .5f, data.stepX * 4.f);
    return ready();
}

void TerrainLod::draw(const Visibility& visible, const aiVector3D& eye, int shadowLevel) const
{
    glUniform1i(pass, 1);
    glBindVertexArray(vao);
    for (const auto& tile : tiles) {
        if (!visible(tile.centre, tile.half)) continue;
        int lod = shadowLevel;
        if (lod < 0) {
            const aiVector3D delta = tile.centre - eye;
            const float x = std::max(0.0f, std::abs(delta.x) - tile.half.x);
            const float y = std::max(0.0f, std::abs(delta.y) - tile.half.y);
            const float z = std::max(0.0f, std::abs(delta.z) - tile.half.z);
            const float distance = x * x + y * y + z * z;
            lod = distance < 38.f * 38.f ? 0 : distance < 150.f * 150.f ? 1 : distance < 440.f * 440.f ? 2 : 3;
            if (tile.roughness > 2.5f && distance < 900.f * 900.f) lod = std::min(lod, 2);
        }
        if (tile.shore || tile.roughness > 5.0f) lod = std::min(lod, 1);
        const auto& level = levels[lod];
        glUniform2i(origin, tile.x, tile.z);
        glDrawElements(GL_TRIANGLES, level.count, GL_UNSIGNED_SHORT,
            reinterpret_cast<const void*>(static_cast<std::size_t>(level.offset) * sizeof(Index)));
    }
    glUniform1i(pass, 0);
}

void TerrainLod::release()
{
    if (indices) glDeleteBuffers(1, &indices);
    if (vao) glDeleteVertexArrays(1, &vao);
    indices = vao = 0;
    tiles.clear();
}
