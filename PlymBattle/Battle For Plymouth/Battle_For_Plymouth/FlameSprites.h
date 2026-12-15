#pragma once
#include <assimp/scene.h>
#include <cstddef>
#include "MapTextures.h"
#include <algorithm>
#include <array>
#include <map>
#include <numeric>
#include <string>
#include <vector>

// Local anchors survive Assimp's scene lifetime and can be instanced by streamed chunks.
struct FlameSprite {
    enum Kind { Candle, Torch, Hearth };
    Kind kind;
    aiVector3D base;
    float width, height;
    bool alongZ = false;

    static std::vector<FlameSprite> extract(const aiMesh& mesh, const std::string& material,
        aiVector3D low, aiVector3D high, std::vector<unsigned>& indices)
    {
        const std::string name = mesh.mName.C_Str();
        const auto size = high - low;
        const auto centre = (high + low) * .5f;
        // FireLighting measures these across all material sections of their node.
        if (material.find("Fire | ") == 0 || material.find("Flame ") == 0 ||
            name.find("Forge_Flame") != std::string::npos ||
            material.find(" | Forge_Flame") != std::string::npos) {
            indices.clear();
            return {};
        }
        const bool flame = material.find(" | flame") != std::string::npos;
        if (name.find(" | Hearth") != std::string::npos) {
            if (material.find(" | embers") != std::string::npos) indices.clear();
            if (flame) {
                indices.clear();
                return {{Hearth, {centre.x, low.y, centre.z}, size.x, size.y}};
            }
        }
        const bool brass = material.find("Castle | ochre embroidery") == 0 &&
            name.find("Great Hall tables") != std::string::npos;
        if (!flame && !brass && material.find("Horn lantern") != 0 &&
            material.find("Sanctuary | candlelight") != 0) return {};

        // Some furniture has candles, lantern panes and a whole fireplace in a
        // single primitive. Join triangles across UV and hard normal seams by position.
        std::vector<unsigned> parent(mesh.mNumVertices);
        std::iota(parent.begin(), parent.end(), 0u);
        auto root = [&](unsigned i) {
            while (parent[i] != i) i = parent[i] = parent[parent[i]];
            return i;
        };
        std::map<std::array<float, 3>, unsigned> points;
        for (unsigned i = 0; i < mesh.mNumVertices; ++i) {
            const auto& p = mesh.mVertices[i];
            parent[i] = points.emplace(std::array<float,3>{p.x,p.y,p.z}, i).first->second;
        }
        for (size_t i = 0; i < indices.size(); i += 3) {
            const unsigned a = root(indices[i]);
            parent[root(indices[i+1])] = a;
            parent[root(indices[i+2])] = a;
        }
        struct Box {
            aiVector3D lo, hi;
            void include(const aiVector3D& p) {
                for (int j = 0; j < 3; ++j) {
                    lo[j] = std::min(lo[j], p[j]);
                    hi[j] = std::max(hi[j], p[j]);
                }
            }
        };
        std::map<unsigned, Box> parts;
        for (unsigned i : indices) {
            const auto& p = mesh.mVertices[i];
            parts.emplace(root(i), Box{p,p}).first->second.include(p);
        }
        std::vector<FlameSprite> result;
        std::vector<bool> remove(mesh.mNumVertices);
        Box hearth{high,low};
        for (const auto& item : parts) {
            const auto& b = item.second;
            const auto d = b.hi - b.lo;
            const float w = std::max(d.x,d.z);
            const auto mid = (b.hi + b.lo) * .5f;
            if (w > .01f && w < .10f && d.y > .039f && d.y < .21f && d.y > w &&
                (!brass || (w < .07f && d.y < .13f))) {
                result.push_back({Candle, {mid.x,b.lo.y,mid.z}, d.y * .69f, d.y});
            } else if (flame && name.find("supper and hearth") != std::string::npos &&
                d.y > .21f && w < .22f) {
                hearth.include(b.lo);
                hearth.include(b.hi);
            } else continue;
            remove[item.first] = true;
        }
        if (hearth.hi.x > hearth.lo.x) {
            auto mid = (hearth.lo + hearth.hi) * .5f;
            mid.y = hearth.lo.y;
            result.push_back({Hearth, mid, hearth.hi.x-hearth.lo.x, hearth.hi.y-mid.y});
        }
        indices.erase(std::remove_if(indices.begin(), indices.end(),
            [&](unsigned i) { return remove[root(i)]; }), indices.end());
        return result;
    }
};

// One instanced strip per visible flame, batched by texture. Keep the hearth
// aligned with its logs while narrow flames turn towards the viewer.
class FlameBatch {
    struct Instance { aiVector3D base, across; float height; };
    std::array<std::vector<Instance>, 3> instances;
    std::vector<Instance> visible;
    GLuint vao = 0, buffer = 0, textures[3]{};
    GLint pass = -1;

public:
    void init(GLuint program, MapTextures& loader)
    {
        pass = glGetUniformLocation(program, "uFlamePass");
        glActiveTexture(GL_TEXTURE0);
        textures[0] = loader.loadPng(L"assets/textures/fire/candle.webp");
        textures[1] = loader.loadPng(L"assets/textures/fire/torch.webp");
        textures[2] = loader.loadPng(L"assets/textures/fire/fireplace.webp");
        glGenVertexArrays(1, &vao);
        glBindVertexArray(vao);
        glGenBuffers(1, &buffer);
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Instance), nullptr);
        glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(Instance),
            reinterpret_cast<void*>(offsetof(Instance, across)));
        for (GLuint slot : {0u, 2u}) {
            glEnableVertexAttribArray(slot);
            glVertexAttribDivisor(slot, 1);
        }
        glBindVertexArray(0);
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    void add(FlameSprite s, const aiMatrix4x4& m)
    {
        const aiVector3D x(m.a1,m.b1,m.c1), y(m.a2,m.b2,m.c2), z(m.a3,m.b3,m.c3);
        instances[s.kind].push_back({m * s.base, (s.alongZ ? z : x) * s.width, y.Length() * s.height});
    }

    void draw(const aiVector3D& eye, const std::vector<FlameSprite>& streetFires)
    {
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
        glActiveTexture(GL_TEXTURE0);
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        for (int i = 0; i < 3; ++i) {
            visible.clear();
            for (const auto& f : instances[i])
                if ((eye - f.base).SquareLength() < 10000.f) visible.push_back(f);
            if (i == FlameSprite::Hearth) {
                for (const auto& f : streetFires)
                    if ((eye-f.base).SquareLength()<10000.f)
                        visible.push_back({f.base, f.alongZ ? aiVector3D(0,0,f.width) : aiVector3D(f.width,0,0), f.height});
            }
            if (visible.empty() || !textures[i]) continue;
            glUniform1i(pass, i+1);
            glBindTexture(GL_TEXTURE_2D, textures[i]);
            glBufferData(GL_ARRAY_BUFFER, visible.size()*sizeof(Instance), visible.data(), GL_STREAM_DRAW);
            glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(visible.size()));
        }
        glUniform1i(pass, 0);
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
        glBindTexture(GL_TEXTURE_2D, 0);
        glBindVertexArray(0);
    }

    void release()
    {
        glDeleteTextures(3, textures);
        glDeleteBuffers(1, &buffer);
        glDeleteVertexArrays(1, &vao);
        instances = {};
    }
};
