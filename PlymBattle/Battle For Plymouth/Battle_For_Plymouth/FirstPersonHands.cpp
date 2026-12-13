#define GLEW_STATIC
#include "FirstPersonHands.h"

#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

bool FirstPersonHands::load(GLuint program, const char* path)
{
    Assimp::Importer importer;
    const auto* scene = importer.ReadFile(path, aiProcess_Triangulate | aiProcess_GenSmoothNormals);
    if (!scene || !scene->HasMeshes()) {
        std::fprintf(stderr, "Could not load the player's hands: %s\n", importer.GetErrorString());
        return false;
    }
    struct Vertex { aiVector3D position, normal; aiColor4D color; };
    std::vector<Vertex> geometry;
    std::vector<unsigned> elements;
    for (unsigned i = 0; i < scene->mNumMeshes; ++i) {
        const auto& mesh = *scene->mMeshes[i];
        const auto first = static_cast<unsigned>(geometry.size());
        aiColor4D color(0.40f, 0.22f, 0.14f, 1.0f);
        const auto& material = *scene->mMaterials[mesh.mMaterialIndex];
        material.Get(AI_MATKEY_BASE_COLOR, color);
        aiString name;
        material.Get(AI_MATKEY_NAME, name);
        const std::string label = name.C_Str();
        // The view model is opaque. Pack its finish into the unused alpha channel
        // to keep both the baked pigment and the single indexed draw per arm.
        float finish = 0.0f; // skin
        if (label.find("hide") != std::string::npos || label.find("leather") != std::string::npos)
            finish = 1.0f;
        else if (label.find("brass") != std::string::npos) finish = 2.0f;
        else if (label.find("wool") != std::string::npos || label.find("linen") != std::string::npos ||
                 label.find("Linen") != std::string::npos || label.find("stitching") != std::string::npos)
            finish = 3.0f;
        for (unsigned j = 0; j < mesh.mNumVertices; ++j) {
            auto pigment = mesh.HasVertexColors(0) ? mesh.mColors[0][j] : color;
            pigment.a = finish;
            geometry.push_back({mesh.mVertices[j], mesh.mNormals[j], pigment});
        }
        for (unsigned j = 0; j < mesh.mNumFaces; ++j) {
            const auto& face = mesh.mFaces[j];
            if (face.mNumIndices != 3) continue;
            for (unsigned k = 0; k < 3; ++k) elements.push_back(first + face.mIndices[k]);
        }
    }
    if (elements.empty()) return false;

    heldLocation = glGetUniformLocation(program, "uHeldFist");
    modelLocation = glGetUniformLocation(program, "uModel");
    shieldGripLocation = glGetUniformLocation(program, "uShieldGrip");
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenBuffers(1, &vertices);
    glBindBuffer(GL_ARRAY_BUFFER, vertices);
    glBufferData(GL_ARRAY_BUFFER, geometry.size() * sizeof(Vertex), geometry.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
        reinterpret_cast<const void*>(offsetof(Vertex, position)));
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex),
        reinterpret_cast<const void*>(offsetof(Vertex, color)));
    glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
        reinterpret_cast<const void*>(offsetof(Vertex, normal)));
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(2);
    glEnableVertexAttribArray(3);
    glGenBuffers(1, &indices);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indices);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, elements.size() * sizeof(unsigned), elements.data(), GL_STATIC_DRAW);
    glBindVertexArray(0);
    indexCount = static_cast<GLsizei>(elements.size());
    return true;
}

void FirstPersonHands::draw(float extension, bool leftPunch, float guard,
    float verticalBob, float lateralBob, bool offHandOccupied) const
{
    if (!indexCount || std::max(extension, guard) <= 0.01f) return;
    glUniform1i(heldLocation, 1);
    glBindVertexArray(vao);
    for (const float side : {-1.0f, 1.0f}) {
        if (offHandOccupied && side < 0.0f) continue;
        const bool striking = (side < 0.0f) == leftPunch;
        const float reach = striking ? extension : 0.0f;
        // Blend the presentation independently of the gameplay reach. Keep the
        // supporting hand up and roll the raised fists inward as they come into view.
        const float raised = std::max(guard, extension * (striking ? .65f : .84f));
        const float tuck = raised * (1.0f - reach);
        aiMatrix4x4 translation, yaw, pitch, roll, mirror;
        aiMatrix4x4::Translation({
            side * (0.27f - 0.21f * reach - 0.085f * tuck) + lateralBob,
            -0.37f + 0.26f * reach + 0.215f * tuck + verticalBob,
            -0.50f - 0.235f * reach + 0.055f * tuck
        }, translation);
        aiMatrix4x4::RotationY(side * (0.26f + 0.31f * tuck + 0.09f * reach), yaw);
        aiMatrix4x4::RotationX(0.47f + 0.25f * tuck - 0.24f * reach, pitch);
        aiMatrix4x4::RotationZ(side * (0.29f * tuck - 0.08f * reach), roll);
        aiMatrix4x4::Scaling({side, 1.0f, 1.0f}, mirror);
        const auto model = translation * yaw * pitch * roll * mirror;
        glUniformMatrix4fv(modelLocation, 1, GL_TRUE, &model.a1);
        glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT, nullptr);
    }
    glUniform1i(heldLocation, 0);
}

void FirstPersonHands::release()
{
    glDeleteVertexArrays(1, &vao);
    glDeleteBuffers(1, &vertices);
    glDeleteBuffers(1, &indices);
}

void FirstPersonHands::drawGrip(const aiMatrix4x4t<float>& transform, bool bendShieldSleeve) const
{
    if (!indexCount) return;
    glUniform1i(heldLocation, 1);
    glUniform1i(shieldGripLocation, bendShieldSleeve);
    glBindVertexArray(vao);
    glUniformMatrix4fv(modelLocation, 1, GL_TRUE, &transform.a1);
    glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT, nullptr);
    glUniform1i(shieldGripLocation, 0);
    glUniform1i(heldLocation, 0);
}
