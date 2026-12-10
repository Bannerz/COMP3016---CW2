#define GLEW_STATIC
#include "FirstPersonShield.h"
#include "FirstPersonHands.h"
#include "MapTextures.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <initializer_list>

namespace {
struct ShieldVertex { aiVector3D position; float u, v; aiVector3D colour, normal; };

constexpr float gripX = -0.24f;
constexpr float gripY = 0.11f;

void addFace(std::vector<ShieldVertex>& vertices, std::vector<unsigned>& indices,
    std::initializer_list<aiVector3D> points, const aiVector3D& colour)
{
    const auto p = points.begin();
    auto normal = (p[1] - p[0]) ^ (p[2] - p[0]);
    normal.Normalize();
    const auto start = static_cast<unsigned>(vertices.size());
    for (const auto& point : points) vertices.push_back({point, 0.0f, 0.0f, colour, normal});
    for (unsigned i = 1; i + 1 < points.size(); ++i)
        indices.insert(indices.end(), {start, start + i, start + i + 1});
}

void addStrap(std::vector<ShieldVertex>& vertices, std::vector<unsigned>& indices,
    float x, float y, float halfWidth, float halfHeight, float depth)
{
    // The shield curves across its width. Seat the riveted ends on the wood.
    const float back = 0.118f - 0.57f * x * x;
    const float positions[] = {-1.0f, -0.78f, -0.51f, -0.27f, 0.27f, 0.51f, 0.78f, 1.0f};
    const float lift[] = {0.0f, 0.14f, 0.65f, 1.0f, 1.0f, 0.65f, 0.14f, 0.0f};
    const auto edge = [&](unsigned i, float side) {
        return aiVector3D(x + side * halfWidth, y + positions[i] * halfHeight, back - 0.012f - depth * lift[i]);
    };
    const aiVector3D thickness(0.0f, 0.0f, 0.012f);
    const aiVector3D leather(0.13f, 0.062f, 0.032f);
    const aiVector3D cutEdge(0.079f, 0.035f, 0.019f);
    for (unsigned i = 0; i + 1 < sizeof(positions) / sizeof(*positions); ++i) {
        const auto a = edge(i, -1.0f), b = edge(i + 1, -1.0f);
        const auto c = edge(i + 1, 1.0f), d = edge(i, 1.0f);
        addFace(vertices, indices, {a, b, c, d}, leather);
        addFace(vertices, indices, {a, a + thickness, b + thickness, b}, cutEdge);
        addFace(vertices, indices, {d, c, c + thickness, d + thickness}, cutEdge);
        addFace(vertices, indices, {d + thickness, c + thickness, b + thickness, a + thickness}, cutEdge);
    }
    for (const float side : {-1.0f, 1.0f}) {
        const aiVector3D head(x, y + side * 0.94f * halfHeight, back - 0.049f);
        const auto rim = [&](unsigned i, float radius, float z) {
            const float angle = -0.78539816f * i;
            return head + aiVector3D(radius * std::cos(angle), radius * std::sin(angle), z);
        };
        for (unsigned i = 0; i < 8; ++i) {
            const auto a = rim(i, 0.016f, 0.0f), b = rim(i + 1, 0.016f, 0.0f);
            addFace(vertices, indices, {head, a, b}, {0.31f, 0.23f, 0.13f});
            addFace(vertices, indices, {a, rim(i, 0.026f, 0.014f),
                rim(i + 1, 0.026f, 0.014f), b}, {0.19f, 0.13f, 0.066f});
        }
    }
}
}

bool FirstPersonShield::load(GLuint program, const aiScene* scene)
{
    // The existing GLB contains both weapons. Use the shield mesh in local space
    // so the presentation pose in the combined Blender scene stays independent.
    const auto* node = scene ? scene->mRootNode->FindNode(aiString("Sheilf.001")) : nullptr;
    if (!node || !node->mNumMeshes) return false;
    const auto& mesh = *scene->mMeshes[node->mMeshes[0]];
    if (!mesh.mNumVertices || !mesh.HasNormals()) return false;

    aiVector3D low = mesh.mVertices[0], high = low;
    for (unsigned i = 1; i < mesh.mNumVertices; ++i) {
        for (unsigned axis = 0; axis < 3; ++axis) {
            low[axis] = std::min(low[axis], mesh.mVertices[i][axis]);
            high[axis] = std::max(high[axis], mesh.mVertices[i][axis]);
        }
    }
    const auto centre = (low + high) * 0.5f;
    std::vector<unsigned> elements;
    for (unsigned i = 0; i < mesh.mNumFaces; ++i) {
        const auto& face = mesh.mFaces[i];
        if (face.mNumIndices == 3)
            elements.insert(elements.end(), face.mIndices, face.mIndices + 3);
    }
    if (elements.empty()) return false;

    unsigned uvChannel = 0;
    std::vector<GLuint> ownedTextures;
    glActiveTexture(GL_TEXTURE0);
    texture = MapTextures{}.authored(*scene, mesh, uvChannel, ownedTextures);
    const bool hasUV = mesh.HasTextureCoords(uvChannel);
    std::vector<ShieldVertex> geometry;
    geometry.reserve(mesh.mNumVertices);
    for (unsigned i = 0; i < mesh.mNumVertices; ++i) {
        const auto uv = hasUV ? mesh.mTextureCoords[uvChannel][i] : aiVector3D{};
        geometry.push_back({mesh.mVertices[i] - centre, uv.x, 1.0f - uv.y,
            {1.0f, 1.0f, 1.0f}, mesh.mNormals[i]});
    }
    indexCount = static_cast<GLsizei>(elements.size());
    addStrap(geometry, elements, gripX, gripY, 0.045f, 0.19f, 0.13f);
    addStrap(geometry, elements, 0.19f, -0.10f, 0.065f, 0.235f, 0.34f);
    strapIndexCount = static_cast<GLsizei>(elements.size() - indexCount);

    heldLocation = glGetUniformLocation(program, "uHeldShield");
    modelLocation = glGetUniformLocation(program, "uModel");
    texturedLocation = glGetUniformLocation(program, "uUseTexture");
    tintLocation = glGetUniformLocation(program, "uMapTint");
    modeLocation = glGetUniformLocation(program, "uMapTextureMode");
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenBuffers(1, &vertices);
    glBindBuffer(GL_ARRAY_BUFFER, vertices);
    glBufferData(GL_ARRAY_BUFFER, geometry.size() * sizeof(ShieldVertex), geometry.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(ShieldVertex),
        reinterpret_cast<const void*>(offsetof(ShieldVertex, position)));
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(ShieldVertex),
        reinterpret_cast<const void*>(offsetof(ShieldVertex, u)));
    glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(ShieldVertex),
        reinterpret_cast<const void*>(offsetof(ShieldVertex, normal)));
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(ShieldVertex),
        reinterpret_cast<const void*>(offsetof(ShieldVertex, colour)));
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glEnableVertexAttribArray(2);
    glEnableVertexAttribArray(3);
    glGenBuffers(1, &indices);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indices);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, elements.size() * sizeof(unsigned), elements.data(), GL_STATIC_DRAW);
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    return texture != 0;
}

void FirstPersonShield::draw(float guard, float recoil, float aspect, float verticalBob, float lateralBob,
    const FirstPersonHands& hands, float deployment) const
{
    if (!indexCount) return;
    guard = guard * guard * (3.0f - 2.0f * guard);
    const float stow = 1.0f - deployment;
    aiMatrix4x4 translation, yaw, pitch, roll, faceOut, scale;
    aiMatrix4x4::Translation({
        (-0.38f + 0.12f * guard - 0.28f * stow) * aspect + lateralBob - 0.025f * recoil,
        -0.57f + 0.38f * guard + verticalBob - 0.035f * recoil - 1.30f * stow,
        -1.16f + 0.10f * guard + 0.115f * recoil - 0.12f * stow
    }, translation);
    aiMatrix4x4::RotationY(-0.33f + 0.16f * guard - 0.22f * stow, yaw);
    aiMatrix4x4::RotationX(0.18f - 0.13f * guard + 0.15f * recoil + 0.45f * stow, pitch);
    aiMatrix4x4::RotationZ(-0.16f + 0.11f * guard - 0.42f * stow, roll);
    aiMatrix4x4::RotationY(3.14159265f, faceOut);
    aiMatrix4x4::Scaling({0.65f, 0.65f, 0.65f}, scale);
    // Apply the half-turn in model space so the existing held pose stays intact.
    const auto model = translation * yaw * pitch * roll * faceOut * scale;
    glUniformMatrix4fv(modelLocation, 1, GL_TRUE, &model.a1);
    glUniform1i(heldLocation, 1);
    glUniform1i(texturedLocation, texture != 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    glBindVertexArray(vao);
    glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT, nullptr);
    glUniform1i(texturedLocation, 0);
    drawStraps();
    glUniform1i(heldLocation, 0);

    aiMatrix4x4 grip, turnHand, mirrorHand;
    aiMatrix4x4::Translation({gripX, gripY, -0.070f}, grip);
    aiMatrix4x4::RotationY(1.98f, turnHand);
    aiMatrix4x4::Scaling({-1.12f, 1.12f, 1.12f}, mirrorHand);
    hands.drawGrip(model * grip * turnHand * mirrorHand, true);
}

void FirstPersonShield::drawPickup(const aiVector3t<float>& feet) const
{
    aiMatrix4x4 translation, tilt, scale;
    aiMatrix4x4::Translation(feet + aiVector3D(0.0f, 0.46f, 0.0f), translation);
    aiMatrix4x4::RotationX(-0.36f, tilt);
    aiMatrix4x4::Scaling({0.60f, 0.60f, 0.60f}, scale);
    const auto model = translation * tilt * scale;
    glUniformMatrix4fv(modelLocation, 1, GL_TRUE, &model.a1);
    glUniform3f(tintLocation, 1.0f, 1.0f, 1.0f);
    glUniform1i(modeLocation, 1); // Authored UV material mode.
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    glBindVertexArray(vao);
    glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT, nullptr);
    glUniform1i(modeLocation, 0);
    drawStraps();
}

void FirstPersonShield::drawStraps() const
{
    const auto first = static_cast<std::size_t>(indexCount) * sizeof(unsigned);
    glDrawElements(GL_TRIANGLES, strapIndexCount, GL_UNSIGNED_INT, reinterpret_cast<const void*>(first));
}

void FirstPersonShield::release()
{
    glDeleteVertexArrays(1, &vao);
    glDeleteBuffers(1, &vertices);
    glDeleteBuffers(1, &indices);
    glDeleteTextures(1, &texture);
}
