#define GLEW_STATIC
#include "FieldCrops.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include "MapTextures.h"
#include "PlayerPhysics.h"

namespace {
constexpr float origin = -1499.5f, span = 2995.0f, patchSize = 24.0f;
constexpr int maskUnit = 9, plotsUnit = 10;
}

FieldCrops::FieldCrops(GLuint shaderProgram) : program(shaderProgram)
{
    ready = glGetUniformLocation(program, "uFieldPlotsReady");
    pass = glGetUniformLocation(program, "uCropPass");
    size = glGetUniformLocation(program, "uCropSize");
    distance = glGetUniformLocation(program, "uCropDistance");
    glProgramUniform1i(program, glGetUniformLocation(program, "uFieldMask"), maskUnit);
    glProgramUniform1i(program, glGetUniformLocation(program, "uFieldPlots"), plotsUnit);
}

bool FieldCrops::load(const PlayerPhysics& player)
{
    std::ifstream file("assets/world/Field_Plots.bin", std::ios::binary);
    if (!file) file.open("assets/terrain/Field_Plots.bin", std::ios::binary);
    const auto read = [&](auto& value) {
        return static_cast<bool>(file.read(reinterpret_cast<char*>(&value), sizeof(value)));
    };
    char magic[4];
    std::uint32_t width, plotCount, runs;
    if (!read(magic) || std::memcmp(magic, "FLD1", 4) != 0 || !read(width) || !read(plotCount) ||
        !read(runs) || width == 0 || width > 2048 || plotCount == 0 || plotCount > 255 ||
        runs > width * width) return false;
    std::vector<std::array<float, 4>> plots(plotCount + 1);
    for (unsigned i = 1; i <= plotCount; ++i)
        if (!read(plots[i])) return false;
    std::vector<std::uint8_t> mask;
    mask.reserve(width * width);
    for (unsigned i = 0; i < runs; ++i) {
        std::uint16_t length;
        std::uint8_t plot;
        if (!read(length) || !read(plot) || !length || plot > plotCount ||
            mask.size() + length > width * width) return false;
        mask.insert(mask.end(), length, plot);
    }
    if (mask.size() != width * width) return false;

    std::size_t planted = 0;
    std::array<std::vector<Patch>, 4> loaded;
    for (auto& species : loaded) {
        std::uint32_t count;
        if (!read(count) || count > 500000) return false;
        std::map<std::pair<int, int>, std::vector<Instance>> patches;
        for (unsigned i = 0; i < count; ++i) {
            std::int16_t gridX, gridZ;
            if (!read(gridX) || !read(gridZ)) return false;
            const float x = gridX / 16.0f, z = gridZ / 16.0f;
            float y;
            if (!player.sampleTerrain(x, z, y) || y < 0.7f) continue;
            std::uint32_t hash = std::uint32_t(gridX) * 0x85ebca6bu ^ std::uint32_t(gridZ) * 0xc2b2ae35u;
            hash ^= hash >> 16;
            const float angle = (hash & 255) * (6.2831853f / 256.0f);
            const float scale = .81f + float((hash >> 8) & 255) * (.34f / 255.0f);
            const auto key = std::make_pair(int(std::floor(x / patchSize)), int(std::floor(z / patchSize)));
            patches[key].push_back({x, y - .035f, z, scale, std::cos(angle), std::sin(angle)});
            ++planted;
        }
        for (auto& item : patches) {
            auto& plants = item.second;
            float low = plants.front().y, high = low;
            for (const auto& plant : plants) {
                low = std::min(low, plant.y);
                high = std::max(high, plant.y);
            }
            const aiVector3D centre{(item.first.first + .5f) * patchSize, (low + high) * .5f,
                (item.first.second + .5f) * patchSize};
            const float radius = std::sqrt(.5f * patchSize * patchSize + .25f * (high - low) * (high - low)) + 2.0f;
            species.push_back({centre, radius, std::move(plants)});
        }
    }
    fieldMask = std::move(mask);
    maskSize = width;
    glActiveTexture(GL_TEXTURE0 + maskUnit);
    glGenTextures(1, &maskTexture);
    glBindTexture(GL_TEXTURE_2D, maskTexture);
    GLint alignment;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, width, width, 0, GL_RED, GL_UNSIGNED_BYTE, fieldMask.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glActiveTexture(GL_TEXTURE0 + plotsUnit);
    glGenTextures(1, &plotsTexture);
    glBindTexture(GL_TEXTURE_1D, plotsTexture);
    glTexImage1D(GL_TEXTURE_1D, 0, GL_RGBA32F, plotCount + 1, 0, GL_RGBA, GL_FLOAT, plots.data());
    glTexParameteri(GL_TEXTURE_1D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_1D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glProgramUniform1i(program, ready, 1);
    glActiveTexture(GL_TEXTURE0);

    const wchar_t* images[] = {L"assets/terrain/crops/Wheat.webp", L"assets/terrain/crops/Barley.webp",
        L"assets/terrain/crops/Oats.webp", L"assets/terrain/crops/Beans.webp"};
    for (std::size_t i = 0; i < crops.size(); ++i) {
        crops[i].texture = MapTextures{}.loadPng(images[i]);
        crops[i].patches = std::move(loaded[i]);
    }
    constexpr float vertices[] = {
        -.5f,0,0,0,1, .5f,0,0,1,1, .5f,1,0,1,0, -.5f,1,0,0,0,
        0,0,-.5f,0,1, 0,0,.5f,1,1, 0,1,.5f,1,0, 0,1,-.5f,0,0
    };
    constexpr unsigned indices[]{0,1,2,0,2,3,4,5,6,4,6,7};
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenBuffers(1, &vbo);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), nullptr);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), reinterpret_cast<void*>(3 * sizeof(float)));
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glGenBuffers(1, &ebo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);
    glGenBuffers(1, &instanceBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, instanceBuffer);
    glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(Instance), nullptr);
    glVertexAttribPointer(5, 2, GL_FLOAT, GL_FALSE, sizeof(Instance),
        reinterpret_cast<void*>(offsetof(Instance, cosine)));
    glEnableVertexAttribArray(4);
    glEnableVertexAttribArray(5);
    glVertexAttribDivisor(4, 1);
    glVertexAttribDivisor(5, 1);
    glBindVertexArray(0);
    std::printf("Field crops: %u plots, %zu terrain-grounded crop clumps\n", plotCount, planted);
    return true;
}

bool FieldCrops::covers(float x, float z) const
{
    if (!maskSize || x < origin || z < origin || x >= origin + span || z >= origin + span) return false;
    const auto column = std::min(maskSize - 1, unsigned((x - origin) * maskSize / span));
    const auto row = std::min(maskSize - 1, unsigned((z - origin) * maskSize / span));
    return fieldMask[std::size_t(row) * maskSize + column] != 0;
}

void FieldCrops::draw(const aiVector3D& eye, float yaw, float pitch, float aspect, float grassDistance)
{
    if (!vao) return;
    const aiVector3D heading{std::sin(yaw), 0.0f, -std::cos(yaw)};
    const aiVector3D forward = heading * std::cos(pitch) - aiVector3D(0.0f, std::sin(pitch), 0.0f);
    const aiVector3D right{std::cos(yaw), 0.0f, std::sin(yaw)};
    const aiVector3D up = heading * std::sin(pitch) + aiVector3D(0.0f, std::cos(pitch), 0.0f);
    const float horizontal = .57735027f * aspect;
    const float drawDistance = std::min(86.0f, grassDistance * 2.15f);
    constexpr float sizes[][2] = {{1.08f, 1.12f}, {1.16f, .94f}, {1.13f, 1.13f}, {1.30f, .68f}};
    glUniform1i(pass, 1);
    glUniform1f(distance, drawDistance);
    glBindVertexArray(vao);
    glActiveTexture(GL_TEXTURE0);
    for (std::size_t i = 0; i < crops.size(); ++i) {
        if (!crops[i].texture) continue;
        visible.clear();
        for (const auto& patch : crops[i].patches) {
            const auto offset = patch.centre - eye;
            const float depth = offset * forward;
            const float reach = drawDistance + patch.radius;
            if (offset.SquareLength() > reach * reach || depth < -patch.radius ||
                std::abs(offset * right) > depth * horizontal + patch.radius * (1.0f + horizontal) ||
                std::abs(offset * up) > depth * .57735027f + patch.radius * 1.57735027f) continue;
            visible.insert(visible.end(), patch.plants.begin(), patch.plants.end());
        }
        if (visible.empty()) continue;
        glBindTexture(GL_TEXTURE_2D, crops[i].texture);
        glUniform2fv(size, 1, sizes[i]);
        glBindBuffer(GL_ARRAY_BUFFER, instanceBuffer);
        glBufferData(GL_ARRAY_BUFFER, visible.size() * sizeof(Instance), visible.data(), GL_STREAM_DRAW);
        glDrawElementsInstanced(GL_TRIANGLES, 12, GL_UNSIGNED_INT, nullptr, static_cast<GLsizei>(visible.size()));
    }
    glBindVertexArray(0);
    glUniform1i(pass, 0);
}

void FieldCrops::release()
{
    for (const auto& crop : crops) glDeleteTextures(1, &crop.texture);
    glDeleteTextures(1, &maskTexture);
    glDeleteTextures(1, &plotsTexture);
    glDeleteBuffers(1, &instanceBuffer);
    glDeleteBuffers(1, &vbo);
    glDeleteBuffers(1, &ebo);
    glDeleteVertexArrays(1, &vao);
}
