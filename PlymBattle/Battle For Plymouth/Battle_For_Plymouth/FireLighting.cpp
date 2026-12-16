#define GLEW_STATIC

#include "FireLighting.h"
#include "MapPreview.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

namespace {
// Measure the fuel or flame mesh in building-local space before placing a fire.
bool fireBounds(const aiScene& scene, const aiNode& node, bool flamesOnly,
    aiVector3D& low, aiVector3D& high)
{
    const float limit = std::numeric_limits<float>::max();
    low = {limit, limit, limit};
    high = {-limit, -limit, -limit};
    bool found = false;
    for (unsigned i = 0; i < node.mNumMeshes; ++i) {
        const auto& mesh = *scene.mMeshes[node.mMeshes[i]];
        if (flamesOnly) {
            aiString name;
            scene.mMaterials[mesh.mMaterialIndex]->Get(AI_MATKEY_NAME, name);
            if (std::strncmp(name.C_Str(), "Flame ", 6) != 0) continue;
        }
        for (unsigned j = 0; j < mesh.mNumVertices; ++j) {
            const auto& p = mesh.mVertices[j];
            for (unsigned axis = 0; axis < 3; ++axis) {
                low[axis] = std::min(low[axis], p[axis]);
                high[axis] = std::max(high[axis], p[axis]);
            }
            found = true;
        }
    }
    return found;
}
}

void FireLighting::collect(const aiNode& node, const aiMatrix4x4& parent)
{
    const auto transform = parent * node.mTransformation;
    const char* name = node.mName.C_Str();
    const aiVector3D position(transform.a4, transform.b4, transform.c4);
    if (std::strncmp(name, "Torch light", 11) == 0) {
        // The Blender fixture extends along local +Y, which glTF exports as -Z.
        auto inward = aiVector3D(-transform.a3, -transform.b3, -transform.c3);
        const float scaleSquared = inward.SquareLength();
        if (scaleSquared > 0.0f) {
            // Express the wall distance in local units, including the placement scale.
            lights.push_back({position, inward / scaleSquared, 4.8f, 1.0f});
        }
    }
    else if (std::strncmp(name, "Candle light", 12) == 0) {
        chandeliers.push_back({position, {}, 10.0f, 5.0f});
    }
    for (unsigned i = 0; i < node.mNumChildren; ++i)
        collect(*node.mChildren[i], transform);
}

void FireLighting::load(GLuint program, MapPreview& map, const char* path, const aiScene& world)
{
    countLocation = glGetUniformLocation(program, "uFireCount");
    positionsLocation = glGetUniformLocation(program, "uFirePositions[0]");
    directionsLocation = glGetUniformLocation(program, "uFireDirections[0]");
    strengthsLocation = glGetUniformLocation(program, "uFireStrengths[0]");
    lights.clear();
    chandeliers.clear();
    Assimp::Importer importer;
    const auto* scene = importer.ReadFile(path, aiProcess_Triangulate);
    if (!scene || !scene->mRootNode || !map.upload(scene)) {
        std::fprintf(stderr, "Could not load interior fire: %s\n", importer.GetErrorString());
    } else {
        collect(*scene->mRootNode, aiMatrix4x4{});
    }

    std::size_t houses = 0;
    std::size_t forges = 0, publicHearths = 0;
    const auto collectHearths = [&](auto&& visit, const aiNode& node, const aiMatrix4x4& parent) -> void {
        const auto transform = parent * node.mTransformation;
        const char* name = node.mName.C_Str();
        const bool house = std::strstr(name, "Hearth | stacked charred logs") != nullptr;
        const bool forge = std::strstr(name, " | Forge_Flame") != nullptr;
        const bool publicHearth = std::strstr(name, " | Hearth fuel and flame") != nullptr;
        aiVector3D low, high;
        if ((house || forge || publicHearth) && fireBounds(world, node, publicHearth, low, high)) {
            const auto centre = (low + high) * 0.5f;
            const auto span = high - low;
            map.flames.add({FlameSprite::Hearth,
                {centre.x, house ? high.y - .04f : low.y, centre.z},
                house ? span.z : span.x, house ? .52f : span.y, house}, transform);
            houses += house;
            // Domestic hearths open towards the centre along local X.
            // The workshops and public hearths open along local +Z.
            aiVector3D inward = house
                ? aiVector3D(transform.a1, transform.b1, transform.c1) * (centre.x > 0.0f ? -1.0f : 1.0f)
                : aiVector3D(transform.a3, transform.b3, transform.c3);
            inward.NormalizeSafe();
            const auto source = transform * aiVector3D(centre.x, house ? high.y + 0.26f : centre.y, centre.z);
            lights.push_back({source + inward * 0.18f, inward * 1.85f,
                forge ? 7.4f : 5.6f, forge ? 6.4f : 4.6f});
            forges += forge;
            publicHearths += publicHearth;
        }
        for (unsigned i = 0; i < node.mNumChildren; ++i)
            visit(visit, *node.mChildren[i], transform);
    };
    if (world.mRootNode) collectHearths(collectHearths, *world.mRootNode, aiMatrix4x4{});
    std::printf("Interior fire: %zu light sources, including %zu house hearths, %zu forges and %zu public hearths\n",
        lights.size() + chandeliers.size(), houses, forges, publicHearths);
}

float FireLighting::soundLevel(const aiVector3D& eye) const
{
    float gain = 0.f;
    for (const auto& light : lights) {
        const auto offset = eye - light.position;
        const bool torch = light.strength <= 1.f;
        const float level = soundProximity(offset.Length(), torch ? 3.5f : light.radius * 1.4f);
        const float wall = (offset * light.inward < -.4f) ? .22f : 1.f;
        gain = std::max(gain, level * wall * (torch ? .32f : 1.f));
    }
    return gain;
}

void FireLighting::apply(const aiVector3D& eye) const
{
    // The shader uses a fixed upper bound regardless of the size of the town.
    // Reserve a full set for the twelve Minster chandeliers so street torches
    // cannot evict them. The combined size matches the arrays in basic.frag.
    constexpr std::size_t capacity = 12, total = capacity + 12;
    constexpr float distanceLimit = 28.0f;
    struct Nearby {
        const Light* light = nullptr;
        float distanceSquared = 0.0f;
    };
    // Keep one unrendered neighbour. Its distance gives a continuous fade boundary
    // even when the nearest two candidates exchange places at the shader limit.
    std::array<Nearby, capacity + 1> closest{};
    std::size_t count = 0;
    for (const auto& light : lights) {
        const float d2 = (light.position - eye).SquareLength();
        if (d2 >= distanceLimit * distanceLimit ||
            (count == closest.size() && d2 >= closest.back().distanceSquared)) continue;
        auto end = closest.begin() + count;
        auto position = std::lower_bound(closest.begin(), end, d2,
            [](const Nearby& item, float distance) { return item.distanceSquared < distance; });
        if (count == closest.size()) --end;
        else ++count;
        std::move_backward(position, end, end + 1);
        *position = {&light, d2};
    }

    std::array<std::array<float, 4>, total> positions{}, directions{};
    std::array<float, total> strengths{};
    const float cutoff = count > capacity ? std::sqrt(closest.back().distanceSquared) : distanceLimit;
    count = std::min(count, capacity);
    for (std::size_t i = 0; i < count; ++i) {
        const auto& light = *closest[i].light;
        const float t = std::clamp((cutoff - std::sqrt(closest[i].distanceSquared)) / 8.0f, 0.0f, 1.0f);
        const float fade = t * t * (3.0f - 2.0f * t);
        positions[i] = {light.position.x, light.position.y, light.position.z, light.radius};
        directions[i] = {light.inward.x, light.inward.y, light.inward.z, fade};
        strengths[i] = light.strength;
    }
    // The nave is over 40 m long. Keep even the far end lit while walking inside.
    for (const auto& light : chandeliers) {
        if (count == total) break;
        const float distance = (light.position - eye).Length();
        if (distance >= 68.0f) continue;
        const float t = std::min(1.0f, (68.0f - distance) / 16.0f);
        positions[count] = {light.position.x, light.position.y, light.position.z, light.radius};
        directions[count] = {0, 0, 0, t * t * (3.0f - 2.0f * t)};
        strengths[count++] = light.strength;
    }
    glUniform1i(countLocation, static_cast<GLint>(count));
    if (count) {
        glUniform4fv(positionsLocation, static_cast<GLsizei>(count), positions.front().data());
        glUniform4fv(directionsLocation, static_cast<GLsizei>(count), directions.front().data());
        glUniform1fv(strengthsLocation, static_cast<GLsizei>(count), strengths.data());
    }
}
