#define GLEW_STATIC
#include "SmithyTrail.h"
#include "MapPreview.h"
#include "PlayerPhysics.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

namespace {
constexpr float texelsPerMetre = 4.0f;
constexpr GLint textureUnit = 11;

float smooth(float from, float to, float value)
{
    const float t = std::max(0.0f, std::min(1.0f, (value - from) / (to - from)));
    return t * t * (3.0f - 2.0f * t);
}

std::uint8_t channel(float value)
{
    return static_cast<std::uint8_t>(std::lround(std::max(0.0f, std::min(1.0f, value)) * 255.0f));
}
}

bool SmithyTrail::readRoute()
{
    std::ifstream file("assets/terrain/Smithy_Trail.txt");
    std::string line;
    std::vector<Point> route;
    while (std::getline(file, line)) {
        const auto first = line.find_first_not_of(" \t\r");
        if (first == std::string::npos || line[first] == '#') continue;
        Point point{};
        std::istringstream values(line);
        if (!(values >> point.x >> point.z >> point.halfWidth) || !std::isfinite(point.x) ||
            !std::isfinite(point.z) || !(point.halfWidth >= 0.5f && point.halfWidth <= 3.5f) ||
            std::abs(point.x) > 1500.0f || std::abs(point.z) > 1500.0f || route.size() == 64) return false;
        if (!route.empty()) {
            const auto& last = route.back();
            const float step = std::hypot(point.x - last.x, point.z - last.z);
            if (step < 0.25f || step > 100.0f) return false;
            point.distance = last.distance + step;
        }
        route.push_back(point);
    }
    if (route.size() < 2) return false;
    points = std::move(route);
    return true;
}

SmithyTrail::Position SmithyTrail::sample(float distance, float offset) const
{
    distance = std::max(0.0f, std::min(points.back().distance, distance));
    const auto upper = std::lower_bound(points.begin() + 1, points.end(), distance,
        [](const Point& point, float along) { return point.distance < along; });
    const auto& a = *(upper - 1);
    const auto& b = *upper;
    const float length = b.distance - a.distance;
    const float t = (distance - a.distance) / length;
    const float dx = (b.x - a.x) / length, dz = (b.z - a.z) / length;
    return {a.x + (b.x - a.x) * t - dz * offset, a.z + (b.z - a.z) * t + dx * offset,
        dx, dz, a.halfWidth + (b.halfWidth - a.halfWidth) * t};
}

void SmithyTrail::rasterize()
{
    const auto eastWest = std::minmax_element(points.begin(), points.end(),
        [](const Point& a, const Point& b) { return a.x < b.x; });
    const auto northSouth = std::minmax_element(points.begin(), points.end(),
        [](const Point& a, const Point& b) { return a.z < b.z; });
    minX = std::floor(eastWest.first->x) - 5.0f;
    minZ = std::floor(northSouth.first->z) - 5.0f;
    width = static_cast<int>(std::ceil((eastWest.second->x - minX + 5.0f) * texelsPerMetre));
    height = static_cast<int>(std::ceil((northSouth.second->z - minZ + 5.0f) * texelsPerMetre));
    if (width > 1024 || height > 1024) return;
    mask.assign(static_cast<std::size_t>(width) * height, {});

    for (std::size_t i = 1; i < points.size(); ++i) {
        const auto& a = points[i - 1];
        const auto& b = points[i];
        const float length = b.distance - a.distance;
        const float dx = (b.x - a.x) / length, dz = (b.z - a.z) / length;
        const int x0 = static_cast<int>((std::min(a.x, b.x) - minX - 4.5f) * texelsPerMetre);
        const int z0 = static_cast<int>((std::min(a.z, b.z) - minZ - 4.5f) * texelsPerMetre);
        const int x1 = static_cast<int>(std::ceil((std::max(a.x, b.x) - minX + 4.5f) * texelsPerMetre));
        const int z1 = static_cast<int>(std::ceil((std::max(a.z, b.z) - minZ + 4.5f) * texelsPerMetre));
        for (int z = z0; z < z1; ++z) {
            for (int x = x0; x < x1; ++x) {
                const float localX = minX + (x + 0.5f) / texelsPerMetre - a.x;
                const float localZ = minZ + (z + 0.5f) / texelsPerMetre - a.z;
                const float nearest = std::max(0.0f, std::min(length, localX * dx + localZ * dz));
                const float along = a.distance + nearest;
                const float progress = along / points.back().distance;
                const float half = a.halfWidth + (b.halfWidth - a.halfWidth) * nearest / length;
                const float edge = std::hypot(localX - dx * nearest, localZ - dz * nearest);
                const float lateral = std::abs(localZ * dx - localX * dz + 0.10f * std::sin(along * 0.48f));
                const float fringe = half + 0.19f * std::sin(along * 0.57f) + 0.13f * std::sin(along * 1.37f);
                const float ends = smooth(0.0f, 2.8f, along) * smooth(0.0f, 2.8f, points.back().distance - along);
                const auto wear = channel((1.0f - smooth(fringe * 0.67f, fringe + 0.4f, edge)) * ends);
                auto& pixel = mask[static_cast<std::size_t>(z) * width + x];
                if (wear <= pixel[0]) continue;
                const float cobble = 1.0f - smooth(0.025f, 0.14f, progress);
                const float forest = smooth(0.71f, 0.92f, progress);
                const float rut = (1.0f - smooth(0.10f, 0.36f, std::abs(lateral - half * 0.53f))) *
                    (1.0f - cobble) * (1.0f - forest) * (0.65f + 0.29f * std::sin(along * 0.29f));
                pixel = {wear, channel(cobble), channel(rut), channel(forest)};
            }
        }
    }
}

float SmithyTrail::wear(float x, float z) const
{
    const float column = (x - minX) * texelsPerMetre, row = (z - minZ) * texelsPerMetre;
    if (mask.empty() || column < 0 || row < 0 || column >= width || row >= height) return 0.0f;
    return mask[static_cast<std::size_t>(row) * width + static_cast<std::size_t>(column)][0] / 255.0f;
}

void SmithyTrail::placeScenery(MapPreview& map, PlayerPhysics& player) const
{
    enum Plant { Hawthorn, Bramble, Gorse, Fern, Hazel, PlantCount };
    const char* models[] = {"Hawthorn", "Bramble", "Gorse", "Fern", "Hazel"};
    std::array<std::vector<aiMatrix4x4>, PlantCount> plants;
    const auto add = [&](Plant plant, float along, float side, float setback, float size,
                         float yaw, float stretch = 1.0f) {
        const auto centre = sample(along);
        const auto site = sample(along, side * (centre.halfWidth + setback));
        const float reach = plant == Fern ? 0.86f : plant == Hazel ? 3.9f : 1.85f * stretch;
        if (wear(site.x, site.z) > 0.08f ||
            wear(site.x + site.dz * size * reach * side, site.z - site.dx * size * reach * side) > 0.15f)
            return;
        float y;
        if (!player.sampleStandingGround(site.x, site.z, y)) return;
        aiMatrix4x4 translation, rotation, scale;
        aiMatrix4x4::Translation({site.x, y - 0.04f, site.z}, translation);
        aiMatrix4x4::RotationY(yaw, rotation);
        aiMatrix4x4::Scaling({size * stretch, size, size}, scale);
        plants[plant].push_back(translation * rotation * scale);
    };

    // Broken stretches of low hawthorn on the meadow side of the country lane.
    for (const float start : {105.0f, 142.0f}) {
        for (int i = 0; i < 6; ++i) {
            const float along = start + i * 1.85f;
            const auto point = sample(along);
            add(Hawthorn, along, 1.0f, 2.7f, 0.70f + 0.04f * (i % 3),
                std::atan2(-point.dz, point.dx) + 0.09f * (i % 2), 1.22f);
        }
    }
    // Open verges alternate with clusters. The last turn has the thickest undergrowth.
    struct Clump { float along, side; Plant larger; };
    const Clump clumps[] = {{55, 1, Gorse}, {75, -1, Gorse}, {126, -1, Hawthorn},
        {169, 1, Gorse}, {199, -1, Bramble}, {207, 1, Bramble}, {216, -1, Gorse},
        {223, 1, Bramble}, {233, -1, Bramble}, {241, 1, Hawthorn}};
    for (const auto& clump : clumps) {
        add(clump.larger, clump.along, clump.side, 2.6f, 0.90f, clump.along * 0.47f);
        add(clump.larger, clump.along + 2.0f, clump.side, 3.45f, 0.73f, clump.along * 0.62f);
        add(Fern, clump.along - 1.35f, clump.side, 1.28f, 0.94f, clump.along * 0.19f);
        add(Fern, clump.along + 1.0f, clump.side, 1.60f, 0.79f, clump.along * 0.17f);
        if (clump.along > 190.0f)
            add(Hawthorn, clump.along + 0.5f, clump.side, 5.3f, 1.16f, clump.along * 0.28f);
    }
    // Young coppiced trees frame the woodland turn and the approach to the clearing.
    for (const auto& stand : {Clump{198, 1, Hazel}, {211, -1, Hazel}, {224, 1, Hazel}, {239, -1, Hazel}}) {
        add(Hazel, stand.along, stand.side, 3.9f, 0.80f, stand.along * .26f);
        add(Hazel, stand.along + 3.7f, stand.side, 5.0f, 0.71f, stand.along * .14f);
        add(Hazel, stand.along + 1.0f, -stand.side, 4.65f, 0.74f, stand.along * .31f);
    }
    std::size_t planted = 0;
    for (int i = 0; i < PlantCount; ++i) {
        const std::string path = std::string("assets/objects/Smithy_Trail/") + models[i] + ".glb";
        if (plants[i].empty() || !map.loadInstances(path.c_str(), plants[i])) continue;
        planted += plants[i].size();
        if (i == Hazel) {
            for (const auto& trunk : plants[i])
                player.addStaticBox({trunk.a4, trunk.b4 + 0.80f, trunk.c4}, {0.23f, 0.83f, 0.23f});
        }
    }

    std::vector<aiMatrix4x4> markers;
    for (const float progress : {0.02f, 0.14f, 0.36f, 0.66f, 0.76f, 0.90f, 0.97f}) {
        const float along = progress * points.back().distance;
        auto point = sample(along);
        point = sample(along, point.halfWidth + 0.9f);
        float y;
        if (!player.sampleStandingGround(point.x, point.z, y)) continue;
        aiMatrix4x4 translation, rotation;
        aiMatrix4x4::Translation({point.x, y, point.z}, translation);
        aiMatrix4x4::RotationY(std::atan2(point.dx, point.dz), rotation);
        markers.push_back(translation * rotation);
    }
    const bool marked = map.loadInstances("assets/objects/Bandit_Trail_Marker.glb", markers);
    std::printf("Smithy trail: %.0f m, %zu verge plants, %zu trail markers\n",
        points.back().distance, planted, marked ? markers.size() : std::size_t{0});
}

bool SmithyTrail::load(GLuint program, MapPreview& map, PlayerPhysics& player)
{
    glProgramUniform1i(program, glGetUniformLocation(program, "uSmithyTrail"), textureUnit);
    if (!readRoute()) return false;
    rasterize();
    if (mask.empty()) return false;
    glGenTextures(1, &texture);
    glActiveTexture(GL_TEXTURE0 + textureUnit);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, mask.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glActiveTexture(GL_TEXTURE0);
    glProgramUniform4f(program, glGetUniformLocation(program, "uSmithyTrailRegion"),
        minX, minZ, texelsPerMetre / width, texelsPerMetre / height);
    glProgramUniform1i(program, glGetUniformLocation(program, "uSmithyTrailReady"), 1);
    placeScenery(map, player);
    return true;
}

void SmithyTrail::release()
{
    if (texture) glDeleteTextures(1, &texture);
    texture = 0;
}
