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
        lights.push_back({position, {}, 10.0f, 5.0f});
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
    Assimp::Importer importer;
    const auto* scene = importer.ReadFile(path, aiProcess_Triangulate);
    if (!scene || !scene->mRootNode || !map.upload(scene)) {
        std::fprintf(stderr, "Could not load interior fire: %s\n", importer.GetErrorString());
    } else {
        collect(*scene->mRootNode, aiMatrix4x4{});
    }

    std::vector<aiMatrix4x4> houseFlames;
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
            if (house) {
                aiMatrix4x4 translation, scale;
                aiMatrix4x4::Translation({centre.x, high.y - 0.04f, centre.z}, translation);
                aiMatrix4x4::Scaling({high.x - low.x, 0.52f, high.z - low.z}, scale);
                houseFlames.push_back(transform * translation * scale);
            }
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
    if (!houseFlames.empty() && !map.loadInstances("assets/objects/Hearth_Flame.glb", houseFlames))
        std::fprintf(stderr, "Could not load the house fireplace flames.\n");
    std::printf("Interior fire: %zu light sources, including %zu house hearths, %zu forges and %zu public hearths\n",
        lights.size(), houseFlames.size(), forges, publicHearths);
}

void FireLighting::apply(const aiVector3D& eye) const
{
    // The shader uses a fixed upper bound regardless of the size of the town.
    constexpr std::size_t capacity = 12;
    constexpr float distanceLimit = 28.0f;
    struct Nearby {
        const Light* light = nullptr;
        float distanceSquared = 0.0f;
    };
    std::array<Nearby, capacity> closest{};
    std::size_t count = 0;
    for (const auto& light : lights) {
        const float d2 = (light.position - eye).SquareLength();
        if (d2 >= distanceLimit * distanceLimit ||
            (count == capacity && d2 >= closest.back().distanceSquared)) continue;
        auto end = closest.begin() + count;
        auto position = std::lower_bound(closest.begin(), end, d2,
            [](const Nearby& item, float distance) { return item.distanceSquared < distance; });
        if (count == capacity) --end;
        else ++count;
        std::move_backward(position, end, end + 1);
        *position = {&light, d2};
    }

    std::array<std::array<float, 4>, capacity> positions{}, directions{};
    std::array<float, capacity> strengths{};
    for (std::size_t i = 0; i < count; ++i) {
        const auto& light = *closest[i].light;
        const float fade = std::min(1.0f, (distanceLimit - std::sqrt(closest[i].distanceSquared)) / 8.0f);
        positions[i] = {light.position.x, light.position.y, light.position.z, light.radius};
        directions[i] = {light.inward.x, light.inward.y, light.inward.z, fade};
        strengths[i] = light.strength;
    }
    glUniform1i(countLocation, static_cast<GLint>(count));
    if (count) {
        glUniform4fv(positionsLocation, static_cast<GLsizei>(count), positions.front().data());
        glUniform4fv(directionsLocation, static_cast<GLsizei>(count), directions.front().data());
        glUniform1fv(strengthsLocation, static_cast<GLsizei>(count), strengths.data());
    }
}
