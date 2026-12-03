#pragma once

#include <cmath>
#include <cstdint>
#include <fstream>
#include <vector>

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
