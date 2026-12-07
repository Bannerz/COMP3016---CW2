#define GLEW_STATIC
#include "TerrainRelief.h"
#include "FieldCrops.h"
#include "MapPreview.h"
#include "PlayerPhysics.h"
#include "SmithyTrail.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <memory>
#include <sstream>

namespace {
constexpr float spacing = 0.625f;

struct Form {
    bool rock;
    float x, z, length, width, rise, angle;
};

float smooth(float low, float high, float value)
{
    const float t = std::max(0.0f, std::min(1.0f, (value - low) / (high - low)));
    return t * t * (3.0f - 2.0f * t);
}

std::vector<Form> authoredForms()
{
    std::ifstream file("assets/terrain/Terrain_Relief.txt");
    std::vector<Form> forms;
    std::string line;
    while (std::getline(file, line)) {
        std::istringstream row(line);
        char kind;
        Form form{};
        if (!(row >> kind) || kind == '#') continue;
        if (!(row >> form.x >> form.z >> form.length >> form.width >> form.rise >> form.angle) ||
            (kind != 'B' && kind != 'R') || !std::isfinite(form.angle) ||
            std::abs(form.angle) > 360 || !std::isfinite(form.x) || !std::isfinite(form.z) ||
            !(form.length >= 2 && form.length <= 28 && form.width >= 1.5f && form.width <= 18 &&
              form.rise > .03f && form.rise < 6.0f) || forms.size() == 48) return {};
        form.rock = kind == 'R';
        form.angle *= .01745329252f;
        forms.push_back(form);
    }
    return forms;
}

struct Protection {
    const PlayerPhysics& player;
    const FieldCrops& fields;
    const SmithyTrail& trail;
    physx::PxBounds3 bounds;
    MapTextures::DensityImage roads, approaches;

    float paint(const MapTextures::DensityImage& image, float x, float z) const {
        if (image.pixels.empty()) return 0;
        const float u = (x - bounds.minimum.x) / (bounds.maximum.x - bounds.minimum.x);
        const float v = (z - bounds.minimum.z) / (bounds.maximum.z - bounds.minimum.z);
        if (u < 0 || u >= 1 || v < 0 || v >= 1) return 0;
        return image.pixels[std::size_t(v * image.height) * image.width + std::size_t(u * image.width)] / 255.f;
    }

    float space(float x, float z) const {
        if (fields.covers(x, z)) return 0;
        const float protectedGround = std::max({paint(roads, x, z), paint(approaches, x, z), trail.wear(x, z)});
        return 1.0f - smooth(0.09f, 0.55f, protectedGround);
    }
};

bool sculpt(const Form& form, const Protection& protection, TerrainPatch& patch, std::vector<float>& rise)
{
    float centre;
    if (!protection.player.sampleTerrain(form.x, form.z, centre) || centre < 3.0f ||
        protection.space(form.x, form.z) < .5f) return false;
    const float co = std::cos(form.angle), si = std::sin(form.angle);
    const float halfX = std::abs(co) * form.length + std::abs(si) * form.width + spacing;
    const float halfZ = std::abs(si) * form.length + std::abs(co) * form.width + spacing;
    const auto align = [](float origin, float low) { return origin + std::floor((low - origin) / spacing) * spacing; };
    patch.step = spacing;
    patch.minX = align(protection.bounds.minimum.x, form.x - halfX);
    patch.minZ = align(protection.bounds.minimum.z, form.z - halfZ);
    patch.width = static_cast<unsigned>(std::ceil((form.x + halfX - patch.minX) / spacing)) + 1;
    patch.depth = static_cast<unsigned>(std::ceil((form.z + halfZ - patch.minZ) / spacing)) + 1;
    const auto count = std::size_t(patch.width) * patch.depth;
    patch.heights.resize(count);
    patch.exposure.resize(count);
    rise.resize(count);
    patch.maximum = centre;
    float largest = 0;
    for (unsigned z = 0; z < patch.depth; ++z) {
        for (unsigned x = 0; x < patch.width; ++x) {
            const std::size_t i = std::size_t(z) * patch.width + x;
            const float wx = patch.minX + x * spacing, wz = patch.minZ + z * spacing;
            float base;
            if (!protection.player.sampleTerrain(wx, wz, base)) return false;
            const float dx = wx - form.x, dz = wz - form.z;
            const float u = (co * dx + si * dz) / form.length;
            const float v = (-si * dx + co * dz) / form.width;
            const float uneven = .07f * std::sin(u * 14 + v * 7) + .04f * std::sin(u * 23 - v * 17);
            const float cross = v + .09f * std::sin(u * 9.0f);
            float edge = 1.0f - smooth(.35f, 1.0f, std::hypot(u, cross));
            float profile = 1.0f - smooth(.12f, .95f, std::abs(cross));
            if (form.rock) {
                // Stagger the exposed beds along the face, with a gentler slope on the uphill side.
                const float breakLine = .07f * std::sin(u * 18) + .045f * std::sin(u * 35);
                edge = (1.0f - smooth(.52f, 1.0f, std::abs(u + .07f * std::sin(cross * 12)))) *
                    (1.0f - smooth(.87f, 1.0f, std::abs(cross)));
                const float ledges = .25f * smooth(-.79f + breakLine, -.63f + breakLine, cross) +
                    .35f * smooth(-.57f + breakLine, -.43f + breakLine, cross) +
                    .40f * smooth(-.36f + breakLine, -.20f + breakLine, cross);
                profile = ledges * (1.0f - smooth(.14f, .91f, cross));
            }
            const float protect = std::min({protection.space(wx, wz), protection.space(wx + spacing, wz),
                protection.space(wx - spacing, wz), protection.space(wx, wz + spacing), protection.space(wx, wz - spacing)});
            rise[i] = form.rise * edge * profile * protect * (1.0f + uneven * 1.4f);
            // Do not cover existing paved steps, buildings, cliffs or water near the new crest.
            if (rise[i] > .075f && (x % 2 == 0) && (z % 2 == 0)) {
                float walkable;
                if (!protection.player.sampleStandingGround(wx, wz, walkable) || std::abs(walkable - base) > .12f)
                    return false;
            }
            rise[i] = rise[i] > .006f ? rise[i] : 0;
            patch.heights[i] = base + rise[i];
            patch.exposure[i] = form.rock ? smooth(.10f, .59f, rise[i] / form.rise) * (.87f + uneven) : 0;
            patch.maximum = std::max(patch.maximum, patch.heights[i]);
            largest = std::max(largest, rise[i]);
        }
    }
    return largest > form.rise * .25f;
}

std::unique_ptr<aiMesh> buildMesh(const TerrainPatch& patch, const std::vector<float>& rise, const float (&paint)[4],
    std::vector<physx::PxVec3>& collisionPoints, std::vector<physx::PxU32>& collisionIndices)
{
    auto mesh = std::make_unique<aiMesh>();
    mesh->mPrimitiveTypes = aiPrimitiveType_TRIANGLE;
    mesh->mNumVertices = static_cast<unsigned>(patch.heights.size());
    mesh->mVertices = new aiVector3D[mesh->mNumVertices];
    mesh->mNormals = new aiVector3D[mesh->mNumVertices];
    mesh->mColors[0] = new aiColor4D[mesh->mNumVertices];
    mesh->mTextureCoords[0] = new aiVector3D[mesh->mNumVertices];
    mesh->mNumUVComponents[0] = 2;
    const auto offset = static_cast<physx::PxU32>(collisionPoints.size());
    for (unsigned z = 0; z < patch.depth; ++z) {
        for (unsigned x = 0; x < patch.width; ++x) {
            const unsigned i = z * patch.width + x;
            const float wx = patch.minX + x * spacing, wz = patch.minZ + z * spacing;
            const float y = patch.heights[i];
            mesh->mVertices[i] = {wx, y, wz};
            const float left = patch.heights[x == 0 ? i : i - 1];
            const float right = patch.heights[x + 1 == patch.width ? i : i + 1];
            const float back = patch.heights[z == 0 ? i : i - patch.width];
            const float front = patch.heights[z + 1 == patch.depth ? i : i + patch.width];
            mesh->mNormals[i] = aiVector3D((left - right) / (2 * spacing), 1, (back - front) / (2 * spacing)).Normalize();
            mesh->mColors[0][i] = aiColor4D(patch.exposure[i], 0, 0, 1);
            mesh->mTextureCoords[0][i] = {(wx - paint[0]) * paint[2], 1.0f - (wz - paint[1]) * paint[3], 0};
            collisionPoints.emplace_back(wx, y, wz);
        }
    }
    mesh->mFaces = new aiFace[2 * (patch.width - 1) * (patch.depth - 1)];
    const auto triangle = [&](unsigned a, unsigned b, unsigned c) {
        if (rise[a] == 0 && rise[b] == 0 && rise[c] == 0) return;
        auto& face = mesh->mFaces[mesh->mNumFaces++];
        face.mNumIndices = 3;
        face.mIndices = new unsigned[3]{a, b, c};
        collisionIndices.insert(collisionIndices.end(), {offset + a, offset + b, offset + c});
    };
    for (unsigned z = 0; z + 1 < patch.depth; ++z) {
        for (unsigned x = 0; x + 1 < patch.width; ++x) {
            const unsigned i = z * patch.width + x;
            triangle(i, i + patch.width, i + 1);
            triangle(i + 1, i + patch.width, i + patch.width + 1);
        }
    }
    return mesh;
}
}

bool installTerrainRelief(MapPreview& map, PlayerPhysics& player, const FieldCrops& fields, const SmithyTrail& trail)
{
    float paint[4];
    if (!map.groundPaint(paint)) return false;
    MapTextures images;
    const Protection protection{player, fields, trail, player.terrainBounds(),
        images.loadDensityPng(L"assets/world/Boundary_Roads.png"),
        images.loadDensityPng(L"assets/world/Access_Paths.png")};
    if (protection.roads.pixels.empty() || protection.approaches.pixels.empty()) return false;
    std::vector<std::unique_ptr<aiMesh>> meshes;
    std::vector<TerrainPatch> patches;
    std::vector<physx::PxVec3> points;
    std::vector<physx::PxU32> indices;
    unsigned rocks = 0, verges = 0;
    for (const auto& form : authoredForms()) {
        TerrainPatch patch;
        std::vector<float> rise;
        if (!sculpt(form, protection, patch, rise)) continue;
        meshes.push_back(buildMesh(patch, rise, paint, points, indices));
        patches.push_back(std::move(patch));
        if (form.rock) ++rocks;
        else ++verges;
    }
    if (meshes.empty()) return false;
    aiScene scene;
    scene.mNumMaterials = 1;
    scene.mMaterials = new aiMaterial*[1]{new aiMaterial};
    const aiString name("Plymouth ground | relief");
    scene.mMaterials[0]->AddProperty(&name, AI_MATKEY_NAME);
    scene.mNumMeshes = static_cast<unsigned>(meshes.size());
    scene.mMeshes = new aiMesh*[scene.mNumMeshes]{};
    scene.mRootNode = new aiNode;
    scene.mRootNode->mNumMeshes = scene.mNumMeshes;
    scene.mRootNode->mMeshes = new unsigned[scene.mNumMeshes];
    for (unsigned i = 0; i < scene.mNumMeshes; ++i) {
        scene.mMeshes[i] = meshes[i].release();
        scene.mRootNode->mMeshes[i] = i;
    }
    if (!player.installTerrainRelief(points, indices, std::move(patches), [&] { return map.upload(&scene); })) return false;
    std::printf("Terrain relief: %u verges, %u limestone shelves, %zu collision faces\n", verges, rocks, indices.size() / 3);
    return true;
}
