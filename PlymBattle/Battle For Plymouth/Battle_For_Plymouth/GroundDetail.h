#pragma once

#include "MapTextures.h"
#include <array>
#include <cmath>
#include <cstdio>
#include <limits>

class GroundDetail {
    static constexpr GLint materialUnit = 3, tileUnit = 4;
    static constexpr GLsizei materialPixels = 768, tilePixels = 2056;
    static constexpr float tileMetres = 256.0f, apronMetres = 0.5f;
    static constexpr float detailReach = 92.0f;

    struct Tile {
        int x = 0, z = 0;
        bool ready = false;
    };

    GLuint program = 0, vao = 0, paint = 0;
    GLuint framebuffer = 0, materials = 0, tiles = 0;
    GLint passLocation = -1, materialLocation = -1, originLocation = -1, maskLocation = -1;
    std::array<Tile, 4> cached{};

    static int tileAt(float coordinate)
    {
        return static_cast<int>(std::floor(coordinate / tileMetres));
    }

    static int layerAt(int x, int z)
    {
        return (x & 1) + 2 * (z & 1);
    }

    static void allocateArray(GLuint& texture, GLint unit, GLenum format, GLsizei pixels, GLsizei layers, bool repeat)
    {
        glActiveTexture(GL_TEXTURE0 + unit);
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, format, pixels, pixels, layers, 0,
            GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, repeat ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
        if (repeat && GLEW_EXT_texture_filter_anisotropic) {
            GLfloat limit = 1.0f;
            glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &limit);
            glTexParameterf(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_ANISOTROPY_EXT, limit < 4.0f ? limit : 4.0f);
        }
    }

    bool renderLayer(GLuint target, GLint unit, GLint layer, GLsizei pixels, GLint pass)
    {
        GLint oldDraw = 0, oldProgram = 0, oldVao = 0, oldUnit = 0;
        GLint viewport[4]{};
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &oldDraw);
        glGetIntegerv(GL_CURRENT_PROGRAM, &oldProgram);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldVao);
        glGetIntegerv(GL_ACTIVE_TEXTURE, &oldUnit);
        glGetIntegerv(GL_VIEWPORT, viewport);
        const bool oldSrgb = glIsEnabled(GL_FRAMEBUFFER_SRGB);

        glActiveTexture(GL_TEXTURE0 + unit);
        // Keep both samplers complete without sampling the current render target.
        glBindTexture(GL_TEXTURE_2D_ARRAY, target == materials ? tiles : materials);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer);
        glFramebufferTextureLayer(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, target, 0, layer);
        const auto status = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER);
        if (status == GL_FRAMEBUFFER_COMPLETE) {
            if (pass == 2) glEnable(GL_FRAMEBUFFER_SRGB);
            glViewport(0, 0, pixels, pixels);
            glUseProgram(program);
            glBindVertexArray(vao);
            glUniform1i(passLocation, pass);
            glDrawArrays(GL_TRIANGLES, 0, 3);
            glUniform1i(passLocation, 0);
            glBindVertexArray(oldVao);
            glUseProgram(oldProgram);
            glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
            if (!oldSrgb) glDisable(GL_FRAMEBUFFER_SRGB);
        } else {
            std::fprintf(stderr, "Ground texture framebuffer incomplete: 0x%x\n", status);
        }
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, oldDraw);
        glBindTexture(GL_TEXTURE_2D_ARRAY, target);
        glActiveTexture(oldUnit);
        return status == GL_FRAMEBUFFER_COMPLETE;
    }

public:
    void create(GLuint shader, GLuint fullscreenVao, GLuint groundPaint, const float (&region)[4])
    {
        program = shader;
        vao = fullscreenVao;
        paint = groundPaint;
        passLocation = glGetUniformLocation(program, "uGroundBakePass");
        materialLocation = glGetUniformLocation(program, "uGroundMaterial");
        originLocation = glGetUniformLocation(program, "uGroundBakeOrigin");
        maskLocation = glGetUniformLocation(program, "uGroundTileMask");
        glProgramUniform1i(program, glGetUniformLocation(program, "uGroundMaterials"), materialUnit);
        glProgramUniform1i(program, glGetUniformLocation(program, "uGroundTiles"), tileUnit);
        if (!paint) return;

        glProgramUniform4fv(program, glGetUniformLocation(program, "uGroundPaintRegion"), 1, region);
        glProgramUniform2f(program, glGetUniformLocation(program, "uGroundTileSize"), tileMetres, apronMetres);
        glGenFramebuffers(1, &framebuffer);
        GLint oldUnit = 0;
        glGetIntegerv(GL_ACTIVE_TEXTURE, &oldUnit);
        // The first four follow groundMaterialWeights. Cliffs use layer 4 of the
        // existing array once, keeping terrain draws on the same texture units.
        constexpr const wchar_t* paths[] = {
            L"assets/terrain/ground/Grass.webp", L"assets/terrain/ground/Earth.webp",
            L"assets/terrain/ground/Gravel.webp", L"assets/terrain/ground/Cobbles.webp",
            L"assets/terrain/ground/Limestone.webp"
        };
        constexpr int layerCount = sizeof(paths) / sizeof(paths[0]);
        allocateArray(materials, materialUnit, GL_RGBA8, materialPixels, layerCount, true);
        allocateArray(tiles, tileUnit, GL_SRGB8_ALPHA8, tilePixels, 4, false);
        MapTextures loader;
        glActiveTexture(GL_TEXTURE0);
        GLint oldBase = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &oldBase);
        for (int material = 0; material < layerCount; ++material) {
            const GLuint source = loader.loadImage(paths[material], true);
            glBindTexture(GL_TEXTURE_2D, source ? source : paint);
            glProgramUniform1i(program, materialLocation, material);
            const bool ready = renderLayer(materials, materialUnit, material, materialPixels, source ? 3 : 1);
            glBindTexture(GL_TEXTURE_2D, oldBase);
            if (source) glDeleteTextures(1, &source);
            if (!ready) {
                release();
                glActiveTexture(oldUnit);
                return;
            }
        }
        glActiveTexture(GL_TEXTURE0 + materialUnit);
        glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
        glActiveTexture(oldUnit);
        glProgramUniform1i(program, glGetUniformLocation(program, "uGroundDetailReady"), 1);
    }

    void update(float x, float z)
    {
        if (!tiles) return;
        const int minX = tileAt(x - detailReach), maxX = tileAt(x + detailReach);
        const int minZ = tileAt(z - detailReach), maxZ = tileAt(z + detailReach);
        int mask = 0;
        int nextX = 0, nextZ = 0;
        float nearest = std::numeric_limits<float>::max();
        // The range fits in two tiles per axis, so these four slots never collide within it.
        for (int tz = minZ; tz <= maxZ; ++tz) {
            for (int tx = minX; tx <= maxX; ++tx) {
                const int layer = layerAt(tx, tz);
                const auto& tile = cached[layer];
                if (tile.ready && tile.x == tx && tile.z == tz) {
                    mask |= 1 << layer;
                    continue;
                }
                const float dx = x - (tx + 0.5f) * tileMetres;
                const float dz = z - (tz + 0.5f) * tileMetres;
                const float distance = dx * dx + dz * dz;
                if (distance < nearest) {
                    nearest = distance;
                    nextX = tx;
                    nextZ = tz;
                }
            }
        }
        // Fill at most one slot per frame. Unbaked areas use the base paint and close materials.
        if (nearest < std::numeric_limits<float>::max()) {
            const int layer = layerAt(nextX, nextZ);
            glProgramUniform2f(program, originLocation, nextX * tileMetres, nextZ * tileMetres);
            GLint oldUnit = 0, oldBase = 0;
            glGetIntegerv(GL_ACTIVE_TEXTURE, &oldUnit);
            glActiveTexture(GL_TEXTURE0);
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &oldBase);
            glBindTexture(GL_TEXTURE_2D, paint);
            const bool ready = renderLayer(tiles, tileUnit, layer, tilePixels, 2);
            glBindTexture(GL_TEXTURE_2D, oldBase);
            glActiveTexture(oldUnit);
            cached[layer] = {nextX, nextZ, ready};
            if (ready) {
                mask |= 1 << layer;
            } else {
                glDeleteTextures(1, &tiles);
                tiles = 0;
                mask = 0;
            }
        }
        glProgramUniform1i(program, maskLocation, mask);
    }

    void release()
    {
        glDeleteFramebuffers(1, &framebuffer);
        glDeleteTextures(1, &materials);
        glDeleteTextures(1, &tiles);
        framebuffer = materials = tiles = 0;
    }
};
