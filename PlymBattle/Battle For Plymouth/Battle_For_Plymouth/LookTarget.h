#pragma once
#include <algorithm>
#include <cmath>

// Test the centre of the rendered view against standing actors before doing
// a single scenery raycast. Labels are borrowed until the end of this frame.
class LookTarget {
    float x, y, z, right, forward, slope, nearest = 12.f;
    const char* name = nullptr;
public:
    LookTarget(float x, float y, float z, float yaw, float pitch)
        : x(x), y(y), z(z), right(std::cos(yaw)), forward(std::sin(yaw)), slope(-std::tan(pitch)) {
        nearest *= std::cos(pitch);
    }

    void consider(float px, float py, float pz, const char* label, float top = 1.89f) {
        const float dx = px-x, dz = pz-z;
        const float depth = dx*forward - dz*right;
        if (depth <= 0 || depth >= nearest) return;
        const float side = std::abs(dx*right + dz*forward);
        const float height = y + depth*slope - py;
        if (height < 0 || height > top) return;
        const float radius = height > top-.34f ? .21f : .32f;
        if (side > radius + .006f*depth) return;
        nearest = depth;
        name = label;
    }

    template<class Clear>
    const char* visible(const Clear& clear) const {
        if (!name || !clear(x+nearest*forward, y+nearest*slope, z-nearest*right)) return "";
        return name;
    }
};
