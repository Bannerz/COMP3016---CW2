#pragma once

#include <array>
#include <bitset>
#include <cmath>
#include <istream>
#include <ostream>
#include <string>

namespace exploration {
struct TravelPoint {
    const char* name;
    const char* description;
    float x, feetY, z, yaw;
    float u, v;
    bool terrainArrival = false;
};

// Indices are persistent save IDs. Append new stops without reordering.
inline constexpr int brookfield = 3, northwood = 4;
// X/Z are game metres; U/V are hand-placed on the supplied, illustrated map.
inline constexpr std::array<TravelPoint, 12> travelPoints{{
    {"St Andrew's Minster", "The town centre outside the Minster", -80, 0, 73, 3.14f, 0.513f, 0.522f, true},
    {"Sutton Western Quay", "The stone quay at the harbour", 268.9f, 2.9f, 134, 1.57f, 0.587f, 0.544f},
    {"Hoe Coastal Overlook", "The grassy headland above the cliffs", -195, 23.45f, 736, 3.14f, 0.385f, 0.716f},
    {"Brookfield Farm", "The lane beside the farm", -560, 0, -212, 0, 0.309f, 0.416f, true},
    {"Northwood Farm", "The fields by the northern farm", -420, 0, -992, 0, 0.360f, 0.154f, true},
    {"Eastmeadow Market", "The eastern market road", 1150, 0, -150, 0, 0.852f, 0.433f, true},
    {"Harbour Smithy", "The road outside Will's forge", -285, 0, 131, 2.35f, .412f, .538f, true},
    {"Westbrook Mill", "On the bank beside the mill", -660, 0, -702, -.78f, .254f, .251f, true},
    {"North Ridge Windmill", "The track below the windmill", 203, 0, -1100, -.78f, .594f, .113f, true},
    {"Eastburn Mill", "The approach from the eastern fields", 1275, 0, -410, 1.57f, .925f, .344f, true},
    {"Plymouth Castle", "The approach to the castle yard", 219, 0, 546, 2.35f, .578f, .674f, true},
    {"Harbour Inn", "The lane outside Agnes's inn", 207, 0, 427, 2.21f, .576f, .638f, true},
}};
inline constexpr int travelCount = static_cast<int>(travelPoints.size());

inline std::array<float, 2> mapPosition(float x, float z)
{
    // Start with a north-up scale, then interpolate offsets from the nearest
    // landmarks. The artwork varies in scale, especially around the harbour.
    constexpr float xScale = 1.0f / 2400;
    constexpr float zScale = 1.0f / 2900;
    float sum = 0.0f, u = 0.0f, v = 0.0f;
    for (const auto& point : travelPoints) {
        const float dx = x - point.x, dz = z - point.z;
        const float distanceSquared = dx * dx + dz * dz;
        if (distanceSquared < 1.0f) return {point.u, point.v};
        const float weight = 1.0f / distanceSquared;
        u += (point.u + dx * xScale) * weight;
        v += (point.v + dz * zScale) * weight;
        sum += weight;
    }
    return {u / sum, v / sum};
}

// Invert the illustrated map once per click. A fixed X/Z target keeps the
// bearing stable as the player crosses between landmark correction regions.
inline std::array<float,2> pinPosition(float u,float v)
{
    float x=(u-.5f)*2400, z=(v-.5f)*2900;
    for (int i=0;i<12;++i) {
        const auto projected=mapPosition(x,z);
        const float dx=(u-projected[0])*2400, dz=(v-projected[1])*2900;
        if (dx*dx+dz*dz<1) break;
        x+=dx*.8f;
        z+=dz*.8f;
    }
    return {x,z};
}

struct Progress {
    static constexpr int size = 128;
    static constexpr float radius = 40.f;
    std::bitset<travelCount> destinations;
    std::bitset<size*size> visited;

    bool known(int i) const {
        return i >= 0 && i < travelCount && destinations[i];
    }

    int next(int from, int direction) const {
        if (from < 0) from = direction > 0 ? travelCount-1 : 0;
        for (int i=0; i<travelCount; ++i) {
            from = (from + direction + travelCount) % travelCount;
            if (known(from)) return from;
        }
        return -1;
    }

    // Store the route on the same illustrated grid used by the compass.
    const char* visit(float x, float z) {
        const auto uv = mapPosition(x,z);
        if (uv[0]>=0 && uv[0]<1 && uv[1]>=0 && uv[1]<1)
            visited.set(int(uv[1]*size)*size + int(uv[0]*size));
        for (int i=0; i<travelCount; ++i) {
            const auto& p = travelPoints[i];
            const float dx=x-p.x, dz=z-p.z;
            if (!known(i) && dx*dx+dz*dz <= radius*radius) {
                destinations.set(i);
                return p.name;
            }
        }
        return nullptr;
    }

    void write(std::ostream& out) const {
        out << destinations << ' ';
        for (int i=0; i<size*size; i+=4) {
            int nibble=0;
            for (int j=0; j<4; ++j) if (visited[i+j]) nibble |= 1<<j;
            out << "0123456789abcdef"[nibble];
        }
        out << '\n';
    }

    bool read(std::istream& in) {
        std::string stops, cells;
        if (!(in >> stops >> cells) || stops.size()!=travelCount ||
            stops.find_first_not_of("01")!=std::string::npos || cells.size()!=size*size/4) return false;
        destinations = std::bitset<travelCount>(stops);
        for (int i=0; i<size*size/4; ++i) {
            const char c=cells[i];
            if (!(c>='0' && c<='9') && !(c>='a' && c<='f')) return false;
            const int nibble=c<='9' ? c-'0' : c-'a'+10;
            for (int j=0; j<4; ++j) visited[4*i+j]=(nibble & (1<<j))!=0;
        }
        return true;
    }
};
} // namespace exploration
