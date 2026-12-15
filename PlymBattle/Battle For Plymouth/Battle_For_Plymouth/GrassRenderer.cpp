#define GLEW_STATIC

#include "GrassRenderer.h"
#include <filesystem>
#include "FieldCrops.h"
#include "SmithyTrail.h"
#include "Campaign.h"

namespace {
// Keep a narrow worn strip along the patrol route so the clues remain visible.
bool onWatchTrail(float x,float z) {
    if (x < -585 || x > -575 || z < -264 || z > -233) return false;
    const auto& route=story::watchTrail;
    for (std::size_t i=1;i<std::size(route);++i) {
        const auto a=route[i-1], b=route[i];
        const float dx=b.x-a.x, dz=b.z-a.z;
        const float t=std::clamp(((x-a.x)*dx+(z-a.z)*dz)/(dx*dx+dz*dz),0.f,1.f);
        const float sx=x-a.x-t*dx, sz=z-a.z-t*dz;
        if (sx*sx+sz*sz < .24f) return true;
    }
    return false;
}
}

void GrassRenderer::Mesh::create(const Profile& profile, int planes)
{
    std::vector<Vertex> points;
    std::vector<unsigned> triangles;
    // Double-sided vertical cards. The single distant card uses the camera yaw.
    for (int i = 0; i < planes; ++i) {
        const float angle = (tau * 0.5f * i) / planes;
        const float x = 0.5f * profile.width * std::cos(angle);
        const float z = 0.5f * profile.width * std::sin(angle);
        // Each crossed plane samples a different part of the continuous pasture strip.
        const float start = (1.0f - profile.uvSpan) * (i == 2 ? .5f : float(i));
        const float u = start + (i % 2 ? profile.uvSpan : 0.0f);
        const float opposite = start + (i % 2 ? 0.0f : profile.uvSpan);
        const unsigned base = static_cast<unsigned>(points.size());
        points.push_back({-x, 0, -z, u, 0});
        points.push_back({ x, 0,  z, opposite, 0});
        points.push_back({-x, profile.height, -z, u, 1});
        points.push_back({ x, profile.height,  z, opposite, 1});
        triangles.insert(triangles.end(), {base, base + 1, base + 2, base + 2, base + 1, base + 3});
    }
    indexCount = static_cast<GLsizei>(triangles.size());
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vertices);
    glGenBuffers(1, &indices);
    glGenBuffers(1, &instances);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vertices);
    glBufferData(GL_ARRAY_BUFFER, points.size() * sizeof(Vertex), points.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
        reinterpret_cast<const void*>(offsetof(Vertex, u)));

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indices);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, triangles.size() * sizeof(unsigned),
        triangles.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, instances);
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(Instance), nullptr);
    glVertexAttribDivisor(4, 1);
    glEnableVertexAttribArray(5);
    glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, sizeof(Instance),
        reinterpret_cast<const void*>(offsetof(Instance, cosYaw)));
    glVertexAttribDivisor(5, 1);
    glEnableVertexAttribArray(6);
    glVertexAttribPointer(6, 2, GL_FLOAT, GL_FALSE, sizeof(Instance),
        reinterpret_cast<const void*>(offsetof(Instance, slopeX)));
    glVertexAttribDivisor(6, 1);
    glBindVertexArray(0);
}

void GrassRenderer::Mesh::draw(const std::vector<Instance>& visible) const
{
    if (visible.empty()) return;
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, instances);
    glBufferData(GL_ARRAY_BUFFER, visible.size() * sizeof(Instance),
        visible.data(), GL_STREAM_DRAW);
    glDrawElementsInstanced(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT,
        nullptr, static_cast<GLsizei>(visible.size()));
}

void GrassRenderer::Mesh::release()
{
    glDeleteVertexArrays(1, &vao);
    glDeleteBuffers(1, &vertices);
    glDeleteBuffers(1, &indices);
    glDeleteBuffers(1, &instances);
    *this = {};
}

float GrassRenderer::randomUnit(std::uint32_t& state)
{
    state += 0x9e3779b9u;
    std::uint32_t bits = state;
    bits = (bits ^ (bits >> 16)) * 0x21f0aaadu;
    bits = (bits ^ (bits >> 15)) * 0x735a2d97u;
    return float((bits ^ (bits >> 15)) >> 8) / 16777216.0f;
}

float GrassRenderer::density(float x, float z, const MapTextures::DensityImage& image) const
{
    if (image.pixels.empty()) return 0.0f;
    const float u = (x - terrain.minimum.x) / (terrain.maximum.x - terrain.minimum.x);
    const float v = (z - terrain.minimum.z) / (terrain.maximum.z - terrain.minimum.z);
    if (u < 0.0f || u >= 1.0f || v < 0.0f || v >= 1.0f) return 0.0f;
    const auto column = static_cast<unsigned>(u * image.width);
    const auto row = static_cast<unsigned>(v * image.height);
    return image.pixels[std::size_t(row) * image.width + column] / 255.0f;
}

void GrassRenderer::populate(const PlayerPhysics& player, int chunkX, int chunkZ, std::vector<Tuft>& tufts) const
{
    const float originX = chunkX * chunkSize;
    const float originZ = chunkZ * chunkSize;
    if (originX > planted.maximum.x || originX + chunkSize < planted.minimum.x ||
        originZ > planted.maximum.z || originZ + chunkSize < planted.minimum.z) return;

    const float townDistance = std::hypot(originX + chunkSize * 0.5f + 77.0f,
        originZ + chunkSize * 0.5f - 141.0f);
    const int samples = townDistance < 230.0f ? 144 : cellsPerSide;
    const float spacing = chunkSize / samples;
    for (int row = 0; row < samples; ++row) {
        for (int column = 0; column < samples; ++column) {
            // Seed each cell independently so density edits keep the surviving tufts in place.
            std::uint32_t seed = std::uint32_t(chunkX) * 0x85ebca6bu ^
                std::uint32_t(chunkZ) * 0xc2b2ae35u ^ std::uint32_t(row * samples + column);
            const float x = originX + (column + randomUnit(seed)) * spacing;
            const float z = originZ + (row + randomUnit(seed)) * spacing;
            const float originalPath = density(x, z, pathMask);
            const float trailWear = trail ? trail->wear(x, z) : 0.0f;
            const float painted = density(x, z, mask) * (1.0f - std::max(originalPath, trailWear));
            if (painted <= 0.0f || onWatchTrail(x,z)) continue;
            if (fields && fields->covers(x, z)) continue;
            const float shaded = density(x, z, woodlandMask) * std::min(painted * 5.0f, 1.0f);
            // The grass mask still controls paths, yards and footprints in town.
            const float town = std::max(0.0f, std::min(1.0f,
                (350.0f - std::hypot(x + 77.0f, z - 141.0f)) / 220.0f));
            const float coverage = std::min(1.0f, std::max(painted * (1.0f + 0.52f * town), shaded * 0.96f));
            if (randomUnit(seed) >= coverage) continue;

            float y, heightX, heightZ, exposed;
            if (!player.sampleTerrain(x, z, y, &exposed) || exposed > .38f || y <= 0.55f ||
                !player.sampleTerrain(x + 1.0f, z, heightX) ||
                !player.sampleTerrain(x, z + 1.0f, heightZ)) continue;
            const float riseX = heightX - y;
            const float riseZ = heightZ - y;
            if (riseX * riseX + riseZ * riseZ > 0.65f * 0.65f) continue;

            const float yaw = tau * randomUnit(seed);
            const float size = randomUnit(seed);
            const float choice = randomUnit(seed);
            Growth growth = Pasture;

            if (choice < .27f) {
                // Share a species across a small irregular patch. World coordinates keep
                // the pattern continuous across chunk borders and stable on reload.
                const auto patchX = static_cast<int>(std::floor((x + .18f * std::sin(4.0f * z)) * 1.35f));
                const auto patchZ = static_cast<int>(std::floor((z + .16f * std::sin(3.0f * x)) * 1.35f));
                std::uint32_t patch = std::uint32_t(patchX) * 0x85ebca6bu ^ std::uint32_t(patchZ) * 0xc2b2ae35u;
                constexpr float edgeDistance = 1.6f;
                const float nearby = std::min({density(x - edgeDistance, z, mask), density(x + edgeDistance, z, mask),
                    density(x, z - edgeDistance, mask), density(x, z + edgeDistance, mask)});
                const float verge = std::clamp((painted - nearby) * 2.2f, 0.0f, 1.0f);
                if (randomUnit(patch) < .065f + .16f * verge + .23f * shaded) {
                    const float species = randomUnit(patch);
                    if (species < .85f * shaded) growth = WoodlandLeaves;
                    else if (species < .17f + .22f * verge) growth = SeedHeads;
                    else if (species < .51f) growth = BentGrasses;
                    else if (species < .83f) growth = Meadow;
                    else growth = Turf;
                }
            }
            // Avoid alternating towering tufts and short humps in the base layer.
            const float scale = growth == Pasture
                ? (.87f + .26f * size) * (.92f + .12f * coverage)
                : (.77f + .36f * size) * (.86f + .14f * coverage);
            // Blend neighbouring blade colours over several metres to break up repetition.
            const float tone = .5f + .25f * (std::sin(.81f * x + .53f * z) + std::sin(1.37f * z - .44f * x));
            const float shade = .58f * randomUnit(seed) + .42f * tone;
            tufts.push_back({{x, y - 0.025f, z, scale, std::cos(yaw), std::sin(yaw),
                shade, randomUnit(seed), riseX, riseZ},
                randomUnit(seed), 12.0f + 6.0f * randomUnit(seed), growth});
        }
    }
}

int GrassRenderer::chunkAt(float coordinate)
{
    return static_cast<int>(std::floor(coordinate / chunkSize));
}

void GrassRenderer::load(const wchar_t* path, const PlayerPhysics& player, const wchar_t* woodlandPath,
    const wchar_t* paths, const FieldCrops* fieldCrops, const SmithyTrail* smithyTrail)
{
    fields = fieldCrops;
    trail = smithyTrail;
    terrain = player.terrainBounds();
    if (terrain.isEmpty()) return;
    mask = MapTextures{}.loadDensityPng(path);
    if (mask.pixels.empty()) return;
    if (woodlandPath) woodlandMask = MapTextures{}.loadDensityPng(woodlandPath);
    if (paths && std::ifstream(std::filesystem::path(paths)).good()) pathMask = MapTextures{}.loadDensityPng(paths);
    const float pixelWidth = (terrain.maximum.x - terrain.minimum.x) / mask.width;
    const float pixelDepth = (terrain.maximum.z - terrain.minimum.z) / mask.height;
    for (unsigned row = 0; row < mask.height; ++row) {
        for (unsigned column = 0; column < mask.width; ++column) {
            if (!mask.pixels[std::size_t(row) * mask.width + column]) continue;
            const float x = terrain.minimum.x + column * pixelWidth;
            const float z = terrain.minimum.z + row * pixelDepth;
            planted.include(physx::PxVec3(x, terrain.minimum.y, z));
            planted.include(physx::PxVec3(x + pixelWidth, terrain.maximum.y, z + pixelDepth));
        }
    }
    if (planted.isEmpty()) return;

    const std::array<Profile, GrowthCount> profiles{{
        {L"assets/terrain/grass/Pasture.webp",   0.330f, 0.205f, .56f},
        {L"assets/terrain/grass/Turf.webp",      0.235f, 0.190f},
        {L"assets/terrain/grass/Meadow.webp",    0.320f, 0.285f},
        {L"assets/terrain/grass/Swept.webp",     0.370f, 0.340f},
        {L"assets/terrain/grass/Seedheads.webp", 0.330f, 0.420f},
        {L"assets/terrain/grass/Woodland.webp",  0.380f, 0.305f}
    }};
    MapTextures textures;
    for (std::size_t i = 0; i < models.size(); ++i) {
        auto& model = models[i];
        model.texture = textures.loadPng(profiles[i].image);
        if (!model.texture) continue;
        model.nearMesh.create(profiles[i], 3);
        model.midMesh.create(profiles[i], 2);
        model.farMesh.create(profiles[i], 1);
    }
}

void GrassRenderer::draw(const PlayerPhysics& player, const physx::PxVec3& eye,
    float yaw, float pitch, float aspect, GLint passLocation, GLint timeLocation, float time, float drawDistance)
{
    const physx::PxVec3 range(drawDistance);
    const physx::PxBounds3 view(eye - range, eye + range);
    if (planted.isEmpty() || !planted.intersects(view)) {
        chunks.clear();
        return;
    }

    const int left = chunkAt(std::max(view.minimum.x, planted.minimum.x));
    const int right = chunkAt(std::min(view.maximum.x, planted.maximum.x));
    const int back = chunkAt(std::max(view.minimum.z, planted.minimum.z));
    const int front = chunkAt(std::min(view.maximum.z, planted.maximum.z));
    for (auto it = chunks.begin(); it != chunks.end();) {
        const int x = it->first.first;
        const int z = it->first.second;
        if (x < left - 1 || x > right + 1 || z < back - 1 || z > front + 1) {
            it = chunks.erase(it);
        } else {
            ++it;
        }
    }

    const float sinYaw = std::sin(yaw), cosYaw = std::cos(yaw);
    const float sinPitch = std::sin(pitch), cosPitch = std::cos(pitch);
    const physx::PxVec3 rightAxis(cosYaw, 0.0f, sinYaw);
    const physx::PxVec3 upAxis(sinYaw * sinPitch, cosPitch, -cosYaw * sinPitch);
    const physx::PxVec3 forward(sinYaw * cosPitch, -sinPitch, -cosYaw * cosPitch);
    const float verticalSlope = std::tan(tau / 12.0f); // Half of the map's 60-degree vertical FOV.
    const float horizontalSlope = verticalSlope * aspect;
    // Allow for the tallest seed heads and wind movement at the edge of the viewport.
    constexpr float tuftRadius = 1.14f;
    const float horizontalPadding = tuftRadius * std::sqrt(1.0f + horizontalSlope * horizontalSlope);
    const float verticalPadding = tuftRadius * std::sqrt(1.0f + verticalSlope * verticalSlope);
    for (auto& model : models) {
        model.nearInstances.clear();
        model.midInstances.clear();
        model.farInstances.clear();
    }
    for (int z = back; z <= front; ++z) {
        for (int x = left; x <= right; ++x) {
            const float minX = x * chunkSize, minZ = z * chunkSize;
            const float dx = std::max(0.0f, std::max(minX - eye.x, eye.x - (minX + chunkSize)));
            const float dz = std::max(0.0f, std::max(minZ - eye.z, eye.z - (minZ + chunkSize)));
            if (dx * dx + dz * dz > drawDistance * drawDistance) continue;
            auto& chunk = chunks[{x, z}];
            if (chunk.low > chunk.high) player.terrainHeightRange(minX, minZ, chunkSize, chunk.low, chunk.high);
            const float dy = std::max(0.0f, std::max(chunk.low - 0.03f - eye.y, eye.y - chunk.high));
            if (dx * dx + dy * dy + dz * dz > drawDistance * drawDistance) continue;
            const physx::PxVec3 centre(minX + chunkSize * 0.5f, (chunk.low + chunk.high) * 0.5f,
                minZ + chunkSize * 0.5f);
            const auto offset = centre - eye;
            const float radius = std::sqrt(0.5f * chunkSize * chunkSize +
                0.25f * (chunk.high - chunk.low) * (chunk.high - chunk.low)) + tuftRadius + 0.03f;
            const float centreDepth = offset.dot(forward);
            if (centreDepth < -radius ||
                std::abs(offset.dot(rightAxis)) > centreDepth * horizontalSlope + radius * (1.0f + horizontalSlope) ||
                std::abs(offset.dot(upAxis)) > centreDepth * verticalSlope + radius * (1.0f + verticalSlope)) continue;
            if (!chunk.populated) {
                populate(player, x, z, chunk.tufts);
                chunk.populated = true;
            }
            for (const auto& tuft : chunk.tufts) {
                const auto& root = tuft.instance;
                const auto offset = physx::PxVec3(root.x, root.y, root.z) - eye;
                const float distanceSquared = offset.magnitudeSquared();
                if (distanceSquared >= drawDistance * drawDistance) continue;
                const float depth = offset.dot(forward);
                if (depth < -tuftRadius ||
                    std::abs(offset.dot(rightAxis)) > depth * horizontalSlope + horizontalPadding ||
                    std::abs(offset.dot(upAxis)) > depth * verticalSlope + verticalPadding) continue;

                auto& model = models[tuft.growth];
                if (!model.texture) continue;
                // Keep the original staggered thinning distance, dropping one plane halfway there.
                if (distanceSquared < 0.25f * tuft.switchDistance * tuft.switchDistance) {
                    model.nearInstances.push_back(root);
                } else if (distanceSquared < tuft.switchDistance * tuft.switchDistance) {
                    model.midInstances.push_back(root);
                } else {
                    const float distance = std::sqrt(distanceSquared);
                    // Thin by a stable per-tuft threshold to spread the transition over distance.
                    const float nearFade = 1.0f - 0.82f *
                        std::min((distance - tuft.switchDistance) / 8.0f, 1.0f);
                    const float farFade = std::min((drawDistance - distance) / 8.0f, 1.0f);
                    if (tuft.keep < nearFade * farFade) {
                        auto billboard = root;
                        billboard.cosYaw = cosYaw;
                        billboard.sinYaw = sinYaw;
                        model.farInstances.push_back(billboard);
                    }
                }
            }
        }
    }

    if (std::all_of(models.begin(), models.end(), [](const GrowthMeshes& model) {
        return model.nearInstances.empty() && model.midInstances.empty() && model.farInstances.empty();
    })) return;
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(passLocation, 1);
    glUniform1f(timeLocation, time);
    for (const auto& model : models) {
        glBindTexture(GL_TEXTURE_2D, model.texture);
        model.nearMesh.draw(model.nearInstances);
        model.midMesh.draw(model.midInstances);
        model.farMesh.draw(model.farInstances);
    }
    glBindVertexArray(0);
    glUniform1i(passLocation, 0);
}

void GrassRenderer::release()
{
    for (auto& model : models) {
        glDeleteTextures(1, &model.texture);
        model.texture = 0;
        model.nearMesh.release();
        model.midMesh.release();
        model.farMesh.release();
    }
}
