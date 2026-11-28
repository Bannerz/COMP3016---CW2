#pragma once

#include "MapPreview.h"

class ShadowMap {
    static constexpr GLsizei resolution = 2048;
    GLuint framebuffer = 0, depth = 0;
    GLint passLocation = -1, enabledLocation = -1;
    GLint lightClipLocation = -1, worldTexelLocation = -1;
    const aiVector3D toSun = aiVector3D(-0.50f, 0.88f, 0.85f).Normalize();
    aiMatrix4x4 previousClip;
    std::size_t previousRevision = 0;
    bool hasDepth = false;

public:
    void create(GLuint program)
    {
        passLocation = glGetUniformLocation(program, "uShadowPass");
        enabledLocation = glGetUniformLocation(program, "uSunShadows");
        lightClipLocation = glGetUniformLocation(program, "uLightViewProjection");
        worldTexelLocation = glGetUniformLocation(program, "uShadowWorldTexel");
        glProgramUniform1i(program, glGetUniformLocation(program, "uShadowDepth"), 1);
        glProgramUniform3f(program, glGetUniformLocation(program, "uSunDirection"), toSun.x, toSun.y, toSun.z);

        GLint oldDraw = 0, oldRead = 0;
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &oldDraw);
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &oldRead);
        glActiveTexture(GL_TEXTURE1);
        glGenTextures(1, &depth);
        glBindTexture(GL_TEXTURE_2D, depth);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, resolution, resolution,
            0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);

        glGenFramebuffers(1, &framebuffer);
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth, 0);
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);
        const auto status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, oldDraw);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, oldRead);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0);
        if (status != GL_FRAMEBUFFER_COMPLETE) {
            std::fprintf(stderr, "Sun shadow framebuffer incomplete: 0x%x\n", status);
            release();
        }
    }

    void render(const MapPreview& map, GLint modelLocation, const aiVector3D& focus, float altitude)
    {
        if (!framebuffer) return;

        // Open up coverage at flight height while preserving ground-level shadow detail.
        const float halfWidth = altitude < 35.0f ? 72.0f : (altitude < 95.0f ? 128.0f : 230.0f);
        constexpr float halfDepth = 256.0f;
        const float texel = 2.0f * halfWidth / resolution;
        const auto right = (aiVector3D(0.0f, 1.0f, 0.0f) ^ toSun).Normalize();
        const auto up = toSun ^ right;
        // Step in whole texels so the shadow grid stays fixed in world space.
        // Larger steps during flight let more frames reuse the same depth texture.
        const float step = texel * (altitude < 35.0f ? 8.0f : 32.0f);
        const float x = std::round((right * focus) / step) * step;
        const float y = std::round((up * focus) / step) * step;
        const float z = std::round((toSun * focus) / 8.0f) * 8.0f;
        const aiMatrix4x4 clip(
            right.x / halfWidth, right.y / halfWidth, right.z / halfWidth, -x / halfWidth,
            up.x / halfWidth, up.y / halfWidth, up.z / halfWidth, -y / halfWidth,
            -toSun.x / halfDepth, -toSun.y / halfDepth, -toSun.z / halfDepth, z / halfDepth,
            0.0f, 0.0f, 0.0f, 1.0f);
        glUniform1i(enabledLocation, 1);
        if (hasDepth && previousClip == clip && previousRevision == map.shadowRevision()) return;
        const float rows[] = {
            clip.a1, clip.a2, clip.a3, clip.a4,
            clip.b1, clip.b2, clip.b3, clip.b4,
            clip.c1, clip.c2, clip.c3, clip.c4,
            clip.d1, clip.d2, clip.d3, clip.d4
        };
        glUniformMatrix4fv(lightClipLocation, 1, GL_TRUE, rows);
        glUniform1f(worldTexelLocation, texel);

        GLint oldDraw = 0;
        GLint viewport[4]{};
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &oldDraw);
        glGetIntegerv(GL_VIEWPORT, viewport);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, 0);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer);
        glViewport(0, 0, resolution, resolution);
        glClear(GL_DEPTH_BUFFER_BIT);
        glUniform1i(passLocation, 1);
        map.drawShadows(modelLocation, clip);
        glUniform1i(passLocation, 0);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, oldDraw);
        glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
        glBindTexture(GL_TEXTURE_2D, depth);
        glActiveTexture(GL_TEXTURE0);
        previousClip = clip;
        previousRevision = map.shadowRevision();
        hasDepth = true;
    }

    void release()
    {
        glDeleteFramebuffers(1, &framebuffer);
        glDeleteTextures(1, &depth);
        framebuffer = depth = 0;
        hasDepth = false;
    }
};
