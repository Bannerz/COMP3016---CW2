#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <vector>
#include <GL/glew.h>
#include <assimp/Importer.hpp>
#include <assimp/material.h>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

#include <string>
#include <unordered_map>

#include "MapTextures.h"

class MapPreview {
    // Values match the map material modes in basic.frag.
    enum TextureMode {
        ColourOnly, AuthoredUV, Projected, Canvas, Thatch, PaintedGround, Limestone, CoastalFoliage
    };

    struct Surface {
        GLuint texture = 0;
        TextureMode mode = ColourOnly;
    };
    struct Bounds {
        aiVector3D centre, half;
    };
    struct GroundTile {
        Bounds bounds;
        std::size_t firstIndex;
        GLsizei indexCount;
    };
    struct Mesh {
        GLuint vao = 0, vbo = 0, ebo = 0;
        GLsizei indexCount = 0;
        aiColor4D tint{ 1, 1, 1, 1 };
        Surface surface;
        Bounds bounds;
        bool castsShadow = true;
        std::vector<GroundTile> groundTiles;
    };

    // Many placements can point at the same uploaded mesh.
    struct Placement {
        unsigned meshIndex;
        aiMatrix4x4 transform;
        aiMatrix4x4 closedTransform;
        Bounds bounds;
    };

    std::vector<Mesh> meshes;
    std::vector<GLuint> textures;
    std::vector<Placement> placements;
    std::unordered_map<std::string, std::vector<std::size_t>> doorPlacements;
    std::size_t doorTransformRevision = 0;

    static void includePoint(aiVector3D& low, aiVector3D& high, const aiVector3D& point)
    {
        low.x = std::min(low.x, point.x);
        low.y = std::min(low.y, point.y);
        low.z = std::min(low.z, point.z);
        high.x = std::max(high.x, point.x);
        high.y = std::max(high.y, point.y);
        high.z = std::max(high.z, point.z);
    }

    static Bounds transformBounds(const Bounds& b, const aiMatrix4x4& m)
    {
        return {m * b.centre, {
            std::abs(m.a1) * b.half.x + std::abs(m.a2) * b.half.y + std::abs(m.a3) * b.half.z,
            std::abs(m.b1) * b.half.x + std::abs(m.b2) * b.half.y + std::abs(m.b3) * b.half.z,
            std::abs(m.c1) * b.half.x + std::abs(m.c2) * b.half.y + std::abs(m.c3) * b.half.z
        }};
    }

    static bool intersectsLightBox(const Bounds& b, const aiMatrix4x4& clip)
    {
        // An orthographic clip volume can reject bounds one axis at a time.
        const auto outside = [&](float x, float y, float z, float offset) {
            const float centre = x * b.centre.x + y * b.centre.y + z * b.centre.z + offset;
            const float radius = std::abs(x) * b.half.x + std::abs(y) * b.half.y + std::abs(z) * b.half.z;
            return std::abs(centre) - radius > 1.0f;
        };
        return !outside(clip.a1, clip.a2, clip.a3, clip.a4) &&
               !outside(clip.b1, clip.b2, clip.b3, clip.b4) &&
               !outside(clip.c1, clip.c2, clip.c3, clip.c4);
    }

    static void tileGround(const aiMesh& source, std::vector<unsigned>& indices, Mesh& mesh)
    {
        struct Tile {
            aiVector3D low, high;
            std::vector<unsigned> indices;
        };
        constexpr float tileSize = 80.0f;
        std::map<std::pair<int, int>, Tile> tiles;
        for (std::size_t i = 0; i < indices.size(); i += 3) {
            const auto& a = source.mVertices[indices[i]];
            const auto& b = source.mVertices[indices[i + 1]];
            const auto& c = source.mVertices[indices[i + 2]];
            const auto middle = (a + b + c) / 3.0f;
            auto& tile = tiles[{static_cast<int>(std::floor(middle.x / tileSize)),
                static_cast<int>(std::floor(middle.z / tileSize))}];
            if (tile.indices.empty()) tile.low = tile.high = a;
            includePoint(tile.low, tile.high, a);
            includePoint(tile.low, tile.high, b);
            includePoint(tile.low, tile.high, c);
            tile.indices.insert(tile.indices.end(), {indices[i], indices[i + 1], indices[i + 2]});
        }
        indices.clear();
        for (const auto& entry : tiles) {
            const Tile& tile = entry.second;
            mesh.groundTiles.push_back({{(tile.low + tile.high) * 0.5f,
                (tile.high - tile.low) * 0.5f}, indices.size(), static_cast<GLsizei>(tile.indices.size())});
            indices.insert(indices.end(), tile.indices.begin(), tile.indices.end());
        }
    }

    static void uploadModel(GLint location, const aiMatrix4x4& m)
    {
        const float rows[] = {
            m.a1, m.a2, m.a3, m.a4,
            m.b1, m.b2, m.b3, m.b4,
            m.c1, m.c2, m.c3, m.c4,
            m.d1, m.d2, m.d3, m.d4
        };
        // GL_TRUE tells OpenGL that these values are laid out by row.
        glUniformMatrix4fv(location, 1, GL_TRUE, rows);
    }

    Surface fallbackSurface(const aiScene& scene, const aiMaterial& material, MapTextures& loader)
    {
        aiString materialName;
        material.Get(AI_MATKEY_NAME, materialName);
        const std::string name = materialName.C_Str();
        const auto has = [&](const char* part) { return name.find(part) != std::string::npos; };

        if (has("Detail foliage | supplied Maritime grass |") ||
            has("Detail foliage | supplied Sea thrift |") ||
            has("Detail foliage | supplied Fern |")) {
            return {0, CoastalFoliage};
        }

        const char* tile = nullptr;
        if (has("Masonry |") || has("masonry |") || has("soot-blackened stone") ||
            has("soot-darkened stone") || has("weathering collar") || has("mossy joints")) {
            tile = "Castle | blue-grey rubble | packed albedo";
        }
        else if (has("Timber |") || has("stacked charred logs")) {
            tile = "Packed | dark oak";
        }
        else if (has("Limewash |") || has("limewashed infill")) {
            tile = "Lime";
        }
        else if (has(" slate")) {
            tile = "Slate";
        }
        else if (has("Canvas") || has("Sewn canopy") || has(" wool")) {
            return {0, Canvas};
        }
        else if (has("Thatch") || has("weathered straw") || has("bound straw")) {
            return {0, Thatch};
        }
        if (!tile) return {};
        const auto texture = loader.projected(scene, tile, textures);
        return {texture, texture ? Projected : ColourOnly};
    }

    void collectNodes(const aiNode* node, const aiMatrix4x4& parent)
    {
        // Assimp stores each node relative to its parent. Accumulate the world transform.
        aiMatrix4x4 world = parent * node->mTransformation;

        const std::string nodeName = node->mName.C_Str();
        for (unsigned i = 0; i < node->mNumMeshes; ++i) {
            const unsigned meshIndex = node->mMeshes[i];
            if (nodeName.compare(0, 7, "Door | ") == 0 && meshes[meshIndex].indexCount > 0) {
                doorPlacements[nodeName].push_back(placements.size());
            }
            placements.push_back({ meshIndex, world, world, transformBounds(meshes[meshIndex].bounds, world) });
        }

        for (unsigned i = 0; i < node->mNumChildren; ++i)
            collectNodes(node->mChildren[i], world);
    }

public:
    bool load(const char* path)
    {
        Assimp::Importer importer;
        const aiScene* scene = importer.ReadFile(path, aiProcess_Triangulate);
        if (!scene || !scene->mRootNode) {
            std::fprintf(stderr, "Map import failed: %s\n",
                importer.GetErrorString());
            return false;
        }
        return upload(scene);
    }

    bool upload(const aiScene* scene,
        const std::function<bool(unsigned, unsigned)>& progress = {})
    {
        if (!scene || !scene->mRootNode) return false;
        MapTextures textureLoader;
        std::size_t authoredMeshes = 0;
        std::size_t fallbackMeshes = 0;
        meshes.resize(scene->mNumMeshes);
        for (unsigned i = 0; i < scene->mNumMeshes; ++i) {
            if (progress && i % 12 == 0 && !progress(i, scene->mNumMeshes)) return false;
            const aiMesh* source = scene->mMeshes[i];
            Mesh& mesh = meshes[i];
            if (!source->mNumVertices) continue;

            const auto& material = *scene->mMaterials[source->mMaterialIndex];
            material.Get(AI_MATKEY_BASE_COLOR, mesh.tint);
            aiString materialName;
            material.Get(AI_MATKEY_NAME, materialName);
            const std::string name = materialName.C_Str();
            mesh.castsShadow = name.find("Muted estuarine water") != 0 &&
                name.find("Freshwater stream") != 0;
            unsigned uvChannel = 0;
            const auto texture = textureLoader.authored(*scene, *source, uvChannel, textures);
            if (texture) {
                auto mode = AuthoredUV;
                if (name.find("Plymouth terrain | painted ground") == 0) mode = PaintedGround;
                if (name.find("Hoe limestone |") == 0) mode = Limestone;
                mesh.surface = {texture, mode};
                ++authoredMeshes;
            }
            else {
                mesh.surface = fallbackSurface(*scene, material, textureLoader);
                if (mesh.surface.mode != ColourOnly) ++fallbackMeshes;
            }

            // Keep authored normals on natural rock and terrain without expanding the other buffers.
            const bool useSurfaceNormals = source->HasNormals() &&
                (mesh.surface.mode == PaintedGround || mesh.surface.mode == Limestone);
            const int components = useSurfaceNormals ? 11 : 8;
            std::vector<float> vertices;
            vertices.reserve(source->mNumVertices * components);
            aiVector3D low = source->mVertices[0], high = low;
            for (unsigned j = 0; j < source->mNumVertices; ++j) {
                const auto& p = source->mVertices[j];
                includePoint(low, high, p);
                aiColor4D c = source->HasVertexColors(0)
                    ? source->mColors[0][j] : aiColor4D(1, 1, 1, 1);
                const aiVector3D uv = texture
                    ? source->mTextureCoords[uvChannel][j] : aiVector3D{};
                // Assimp flips glTF V. Undo it because WIC returns the top row first.
                vertices.insert(vertices.end(),
                    { p.x, p.y, p.z, uv.x, texture ? 1.0f - uv.y : 0.0f, c.r, c.g, c.b });
                if (useSurfaceNormals) {
                    const auto& n = source->mNormals[j];
                    vertices.insert(vertices.end(), { n.x, n.y, n.z });
                }
            }
            mesh.bounds = {(low + high) * 0.5f, (high - low) * 0.5f};

            std::vector<unsigned int> indices;
            indices.reserve(source->mNumFaces * 3);
            for (unsigned j = 0; j < source->mNumFaces; ++j) {
                const aiFace& face = source->mFaces[j];
                if (face.mNumIndices == 3) {
                    indices.insert(indices.end(),
                        face.mIndices, face.mIndices + 3);
                }
            }

            if (indices.empty()) continue;
            if (mesh.surface.mode == PaintedGround) tileGround(*source, indices, mesh);

            glGenVertexArrays(1, &mesh.vao);
            glBindVertexArray(mesh.vao);
            glGenBuffers(1, &mesh.vbo);
            glBindBuffer(GL_ARRAY_BUFFER, mesh.vbo);
            glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(float),
                vertices.data(), GL_STATIC_DRAW);

            const GLsizei stride = components * sizeof(float);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, nullptr);
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride,
                reinterpret_cast<const void*>(3 * sizeof(float)));
            glEnableVertexAttribArray(1);
            glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, stride,
                reinterpret_cast<const void*>(5 * sizeof(float)));
            glEnableVertexAttribArray(2);
            if (useSurfaceNormals) {
                glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, stride,
                    reinterpret_cast<const void*>(8 * sizeof(float)));
                glEnableVertexAttribArray(3);
            }

            glGenBuffers(1, &mesh.ebo);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh.ebo);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                indices.size() * sizeof(unsigned int),
                indices.data(), GL_STATIC_DRAW);
            mesh.indexCount = static_cast<GLsizei>(indices.size());
        }

        // Copy the placement data before the local importer releases its scene.
        collectNodes(scene->mRootNode, aiMatrix4x4{});
        if (progress && !progress(scene->mNumMeshes, scene->mNumMeshes)) return false;
        std::printf("Map loaded: %zu meshes, %zu placements\n",
            meshes.size(), placements.size());
        std::printf("Map textures: %zu GPU textures, %zu UV-textured meshes, %zu fallback meshes\n",
            textures.size(), authoredMeshes, fallbackMeshes);
        return !placements.empty();
    }

    bool hasDoor(const std::string& nodeName) const
    {
        return doorPlacements.find(nodeName) != doorPlacements.end();
    }

    std::size_t shadowRevision() const { return doorTransformRevision; }

    void setDoorAngle(const std::string& nodeName, const aiVector3D& hinge, float angle)
    {
        aiMatrix4x4 toHinge, rotation, fromHinge;

        aiMatrix4x4::Translation(hinge, toHinge);
        aiMatrix4x4::RotationY(angle, rotation);
        aiMatrix4x4::Translation(
            aiVector3D(-hinge.x, -hinge.y, -hinge.z), fromHinge
        );

        const aiMatrix4x4 swing = toHinge * rotation * fromHinge;

        const auto door = doorPlacements.find(nodeName);
        if (door == doorPlacements.end()) return;
        ++doorTransformRevision;
        for (std::size_t index : door->second) {
            auto& placement = placements[index];
            placement.transform = swing * placement.closedTransform;
            placement.bounds = transformBounds(meshes[placement.meshIndex].bounds, placement.transform);
        }
    }

    GLuint groundPaint(float (&region)[4]) const
    {
        for (const Placement& placement : placements) {
            const Mesh& mesh = meshes[placement.meshIndex];
            if (mesh.surface.mode != PaintedGround || !mesh.indexCount) continue;
            const auto& b = placement.bounds;
            if (b.half.x <= 0.0f || b.half.z <= 0.0f) return 0;
            region[0] = b.centre.x - b.half.x;
            region[1] = b.centre.z - b.half.z;
            region[2] = 1.0f / (2.0f * b.half.x);
            region[3] = 1.0f / (2.0f * b.half.z);
            return mesh.surface.texture;
        }
        return 0;
    }

    void drawShadows(GLint modelLocation, const aiMatrix4x4& lightClip) const
    {
        for (const Placement& placement : placements) {
            const Mesh& mesh = meshes[placement.meshIndex];
            if (!mesh.indexCount || !mesh.castsShadow || !intersectsLightBox(placement.bounds, lightClip)) continue;

            uploadModel(modelLocation, placement.transform);
            glBindVertexArray(mesh.vao);
            if (mesh.groundTiles.empty()) {
                glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, nullptr);
            } else {
                const auto localClip = lightClip * placement.transform;
                for (const GroundTile& tile : mesh.groundTiles) {
                    if (!intersectsLightBox(tile.bounds, localClip)) continue;
                    glDrawElements(GL_TRIANGLES, tile.indexCount, GL_UNSIGNED_INT,
                        reinterpret_cast<const void*>(tile.firstIndex * sizeof(unsigned)));
                }
            }
        }
    }

    void draw(GLint modelLocation, GLint tintLocation, GLint textureModeLocation) const
    {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, 0);
        glUniform1i(textureModeLocation, ColourOnly);
        Surface boundSurface;

        // Draw each placement with its own transform and the referenced mesh buffers.
        for (const Placement& placement : placements) {
            const Mesh& mesh = meshes[placement.meshIndex];
            if (mesh.indexCount == 0) continue;

            if (boundSurface.texture != mesh.surface.texture) {
                glBindTexture(GL_TEXTURE_2D, mesh.surface.texture);
            }
            if (boundSurface.mode != mesh.surface.mode) {
                glUniform1i(textureModeLocation, mesh.surface.mode);
            }
            boundSurface = mesh.surface;

            uploadModel(modelLocation, placement.transform);
            glUniform3f(tintLocation, mesh.tint.r, mesh.tint.g, mesh.tint.b);
            glBindVertexArray(mesh.vao);
            glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, nullptr);
        }
    }

    void release()
    {
        for (const Mesh& mesh : meshes) {
            glDeleteVertexArrays(1, &mesh.vao);
            glDeleteBuffers(1, &mesh.vbo);
            glDeleteBuffers(1, &mesh.ebo);
        }
        glDeleteTextures(static_cast<GLsizei>(textures.size()), textures.data());
        textures.clear();
    }
};
