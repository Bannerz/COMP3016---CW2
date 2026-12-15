#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>
#include <istream>
#include <vector>

namespace CollisionTriangles {
// Each plane contains one byte of every word, least significant byte first.
inline bool readPlaneWords(std::istream& file, std::vector<std::uint32_t>& words)
{
    std::vector<unsigned char> plane(words.size());
    for (unsigned shift = 0; shift < 32; shift += 8) {
        if (!file.read(reinterpret_cast<char*>(plane.data()), plane.size())) return false;
        for (std::size_t i = 0; i < words.size(); ++i)
            words[i] |= std::uint32_t(plane[i]) << shift;
    }
    return true;
}

template<class Point>
bool read(std::istream& file, std::vector<Point>& points, std::vector<std::uint32_t>& indices)
{
    static_assert(sizeof(Point) == 12 && sizeof(float) == 4, "Expected packed float XYZ");
    std::uint32_t header = 0;
    if (!file.read(reinterpret_cast<char*>(&header), 4)) return false;
    const auto triangles = header & 0x7fffffffu;
    if (triangles > 5000000) return false;
    const auto count = triangles * 3;
    indices.assign(count, 0);
    if (!(header & 0x80000000u)) {
        points.resize(count);
        for (unsigned i = 0; i < count; ++i) indices[i] = i;
        return !count || bool(file.read(reinterpret_cast<char*>(points.data()), count * sizeof(Point)));
    }
    std::uint32_t unique = 0;
    if (!file.read(reinterpret_cast<char*>(&unique), 4) || !unique || unique > count) return false;
    points.resize(unique);
    for (unsigned axis = 0; axis < 3; ++axis) {
        std::vector<std::uint32_t> words(unique);
        if (!readPlaneWords(file, words)) return false;
        std::uint32_t bits = 0;
        for (unsigned i = 0; i < unique; ++i) {
            bits ^= words[i];
            float value;
            std::memcpy(&value, &bits, 4);
            if (!std::isfinite(value)) return false;
            points[i][axis] = value;
        }
    }
    if (!readPlaneWords(file, indices)) return false;
    std::uint32_t previous = 0;
    for (auto& index : indices) {
        previous += index; // Signed deltas encoded modulo 2^32.
        if (previous >= unique) return false;
        index = previous;
    }
    return true;
}
}
