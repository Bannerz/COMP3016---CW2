#pragma once

#include <cmath>
#include <cstdint>
#include <fstream>
#include <vector>

struct TerrainPatch {
    unsigned width = 0, depth = 0;
    float minX = 0, minZ = 0, step = 0;
    float maximum = 0;
    std::vector<float> heights, exposure;

    bool sample(float x, float z, float& height, float* rock) const {
        const float u = (x - minX) / step, v = (z - minZ) / step;
        if (u < 0 || v < 0 || u >= width - 1 || v >= depth - 1) return false;
        const auto col = static_cast<unsigned>(u), row = static_cast<unsigned>(v);
        const std::size_t a = std::size_t(row) * width + col;
        const float s = u - col, t = v - row;
        const auto interpolate = [&](const std::vector<float>& values) {
            const float east = values[a + 1], south = values[a + width];
            if (s + t <= 1.0f) return values[a] * (1.0f - s - t) + east * s + south * t;
            return values[a + width + 1] * (s + t - 1.0f) + east * (1.0f - t) + south * (1.0f - s);
        };
        height = interpolate(heights);
        if (rock) *rock = interpolate(exposure);
        return true;
    }
};

struct TerrainData {
    std::uint32_t width = 0, depth = 0;
    float minX = 0, minZ = 0, stepX = 0, stepZ = 0;
    std::vector<float> heights;

    bool load(const char* path)
    {
        std::ifstream file(path, std::ios::binary);
        const auto read = [&](auto& value) {
            return bool(file.read(reinterpret_cast<char*>(&value), sizeof(value)));
        };
        // Samples are stored by Z row, with X changing fastest.
        if (!read(width) || !read(depth) || !read(minX) || !read(minZ) ||
            !read(stepX) || !read(stepZ) || width < 2 || depth < 2 ||
            width > 4096 || depth > 4096 || !std::isfinite(minX) || !std::isfinite(minZ) ||
            !std::isfinite(stepX) || !std::isfinite(stepZ) || stepX <= 0 || stepZ <= 0) {
            return false;
        }
        heights.resize(static_cast<std::size_t>(width) * depth);
        return bool(file.read(reinterpret_cast<char*>(heights.data()), heights.size() * sizeof(float)));
    }
};
