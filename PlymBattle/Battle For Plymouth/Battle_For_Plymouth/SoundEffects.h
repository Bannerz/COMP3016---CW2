#pragma once

#include <algorithm>
#include <cmath>
#include <string>

enum class StepSurface { Dirt, Gravel, Stone, Wood, Indoor, Unknown };

inline StepSurface floorMaterial(std::string name)
{
    for (char& ch : name) if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
    const auto has = [&](const char* word) { return name.find(word) != std::string::npos; };
    if (has("gravel")) return StepSurface::Gravel;
    if (has("stone") || has("granite") || has("ashlar") || has("slate")) return StepSurface::Stone;
    if (has("board") || has("oak") || has("timber") || has("plank")) return StepSurface::Wood;
    if (has("floor") || has("rug") || has("carpet")) return StepSurface::Indoor;
    return StepSurface::Unknown;
}

struct Footfalls {
    float phase = .65f;
    bool advance(float speed, float dt, bool crouching)
    {
        if (speed < .15f || dt <= 0) {
            phase = .65f;
            return false;
        }
        // Actual horizontal travel, with longer strides when running.
        const float stride = crouching ? 1.05f : 1.68f + .16f * std::max(0.f, speed - 4.f);
        phase += speed * dt / stride;
        if (phase < 1.f) return false;
        phase -= 1.f;
        return true;
    }
};

inline float soundProximity(float distance, float radius)
{
    const float t = std::clamp(1.f - distance / radius, 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}
