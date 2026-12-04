#pragma once

#include "MapPreview.h"

class ShadowMap {
    static constexpr GLsizei resolution = 3072;
    static constexpr GLsizei farResolution = 1536;
    static constexpr GLsizei skyResolution = 1024;
    static constexpr GLint skyUnit = 6;
    static constexpr GLint farUnit = 7;
    struct DepthTarget {
        GLuint framebuffer = 0, texture = 0;

        bool create(GLsizei size)
        {
            glGenTextures(1, &texture);
            glBindTexture(GL_TEXTURE_2D, texture);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, size, size,
                0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);

            glGenFramebuffers(1, &framebuffer);
            glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, texture, 0);
            glDrawBuffer(GL_NONE);
            glReadBuffer(GL_NONE);
            const auto status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
            if (status == GL_FRAMEBUFFER_COMPLETE) return true;
            std::fprintf(stderr, "Lighting depth framebuffer incomplete: 0x%x\n", status);
            release();
            return false;
        }

        void release()
        {
            glDeleteFramebuffers(1, &framebuffer);
            glDeleteTextures(1, &texture);
            framebuffer = texture = 0;
        }
    } staticDepth, frameDepth, skyDepth, farDepth;
    GLint passLocation = -1, enabledLocation = -1;
    GLint lightClipLocation = -1, worldTexelLocation = -1;
    GLint skyClipLocation = -1, skyStrengthLocation = -1;
    GLint farClipLocation = -1, farTexelLocation = -1, farEnabledLocation = -1;
    // Low southwest sun. The same vector drives the sky and cloud shadows in GLSL.
    const aiVector3D toSun = aiVector3D(-0.76f, 0.38f, 0.62f).Normalize();
    aiMatrix4x4 previousClip;
    aiMatrix4x4 previousSkyClip;
    aiMatrix4x4 previousFarClip;
    std::size_t previousRevision = 0, previousSkyRevision = 0, previousFarRevision = 0;
    bool hasDepth = false, hasSkyDepth = false, hasFarDepth = false;

public:
    void create(GLuint program)
    {
        passLocation = glGetUniformLocation(program, "uShadowPass");
        enabledLocation = glGetUniformLocation(program, "uSunShadows");
        lightClipLocation = glGetUniformLocation(program, "uLightViewProjection");
        worldTexelLocation = glGetUniformLocation(program, "uShadowWorldTexel");
        glProgramUniform1i(program, glGetUniformLocation(program, "uShadowDepth"), 1);
        skyClipLocation = glGetUniformLocation(program, "uSkyOcclusionClip");
        skyStrengthLocation = glGetUniformLocation(program, "uSkyOcclusionStrength");
        glProgramUniform1i(program, glGetUniformLocation(program, "uSkyOcclusionDepth"), skyUnit);
        farClipLocation = glGetUniformLocation(program, "uFarLightViewProjection");
        farTexelLocation = glGetUniformLocation(program, "uFarShadowWorldTexel");
        farEnabledLocation = glGetUniformLocation(program, "uFarSunShadows");
        glProgramUniform1i(program, glGetUniformLocation(program, "uFarShadowDepth"), farUnit);
        glProgramUniform3f(program, glGetUniformLocation(program, "uSunDirection"), toSun.x, toSun.y, toSun.z);

        GLint oldDraw = 0, oldRead = 0;
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &oldDraw);
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &oldRead);
        glActiveTexture(GL_TEXTURE1);
        if (staticDepth.create(resolution)) frameDepth.create(resolution);
        glActiveTexture(GL_TEXTURE0 + farUnit);
        farDepth.create(farResolution);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0 + skyUnit);
        if (skyDepth.create(skyResolution)) {
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        }
        glBindTexture(GL_TEXTURE_2D, 0);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, oldDraw);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, oldRead);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0);
    }

    void render(const MapPreview& map, GLint modelLocation, const aiVector3D& focus, float altitude,
        bool shadows = true)
    {
        if (!shadows || !staticDepth.framebuffer) {
            glUniform1i(enabledLocation, 0);
            glUniform1i(farEnabledLocation, 0);
            glUniform1f(skyStrengthLocation, 0.0f);
            return;
        }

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
        // Cache the surrounding town separately so walking or moving characters
        // only refresh the detailed map. Snap in the same light-space axes.
        constexpr float farHalfWidth = 360.0f;
        constexpr float farHalfDepth = 520.0f;
        constexpr float farTexel = 2.0f * farHalfWidth / farResolution;
        constexpr float farStep = farTexel * 192.0f;
        const float farX = std::round((right * focus) / farStep) * farStep;
        const float farY = std::round((up * focus) / farStep) * farStep;
        const float farZ = std::round((toSun * focus) / farStep) * farStep;
        const aiMatrix4x4 farClip(
            right.x / farHalfWidth, right.y / farHalfWidth, right.z / farHalfWidth, -farX / farHalfWidth,
            up.x / farHalfWidth, up.y / farHalfWidth, up.z / farHalfWidth, -farY / farHalfWidth,
            -toSun.x / farHalfDepth, -toSun.y / farHalfDepth, -toSun.z / farHalfDepth, farZ / farHalfDepth,
            0.0f, 0.0f, 0.0f, 1.0f);
        constexpr float skyRadius = 64.0f;
        constexpr float skyHeight = 192.0f;
        const aiVector3D skyCentre(std::round(focus.x / 8.0f) * 8.0f,
            std::round(focus.y / 64.0f) * 64.0f, std::round(focus.z / 8.0f) * 8.0f);
        const aiMatrix4x4 skyClip(
            1.0f / skyRadius, 0, 0, -skyCentre.x / skyRadius,
            0, 0, 1.0f / skyRadius, -skyCentre.z / skyRadius,
            0, -1.0f / skyHeight, 0, skyCentre.y / skyHeight,
            0, 0, 0, 1);
        const float skyStrength = skyDepth.framebuffer
            ? std::min(1.0f, std::max(0.0f, (60.0f - altitude) / 30.0f)) : 0.0f;
        glUniform1f(skyStrengthLocation, skyStrength);
        const auto revision = map.shadowRevision();
        const auto farRevision = map.shadowRevision(false);
        glUniform1i(enabledLocation, 1);
        glUniform1i(farEnabledLocation, farDepth.framebuffer != 0);
        const bool rebuildStatic = !hasDepth || previousClip != clip || previousRevision != revision;
        const bool rebuildFar = farDepth.framebuffer &&
            (!hasFarDepth || previousFarClip != farClip || previousFarRevision != farRevision);
        const bool rebuildSky = skyStrength > 0.0f &&
            (!hasSkyDepth || previousSkyClip != skyClip || previousSkyRevision != revision);
        const bool animated = frameDepth.framebuffer && map.hasAnimatedShadows(clip);
        glActiveTexture(GL_TEXTURE1);
        if (rebuildStatic || rebuildSky || rebuildFar || animated) {
            GLint oldDraw = 0, oldRead = 0;
            GLint viewport[4]{};
            glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &oldDraw);
            glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &oldRead);
            glGetIntegerv(GL_VIEWPORT, viewport);
            glBindTexture(GL_TEXTURE_2D, 0);
            glViewport(0, 0, resolution, resolution);
            glUniform1i(passLocation, 1);

            if (rebuildFar) {
                glActiveTexture(GL_TEXTURE0 + farUnit);
                glBindTexture(GL_TEXTURE_2D, 0);
                glActiveTexture(GL_TEXTURE1);
                glUniformMatrix4fv(farClipLocation, 1, GL_TRUE, &farClip.a1);
                glUniform1f(farTexelLocation, farTexel);
                glUniformMatrix4fv(lightClipLocation, 1, GL_TRUE, &farClip.a1);
                glViewport(0, 0, farResolution, farResolution);
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER, farDepth.framebuffer);
                glClear(GL_DEPTH_BUFFER_BIT);
                // Animated doors keep their near shadows without invalidating the town cache.
                map.drawShadows(modelLocation, farClip, false);
                glUniformMatrix4fv(lightClipLocation, 1, GL_TRUE, &clip.a1);
                glViewport(0, 0, resolution, resolution);
                previousFarClip = farClip;
                previousFarRevision = farRevision;
                hasFarDepth = true;
            }
            if (rebuildSky) {
                glActiveTexture(GL_TEXTURE0 + skyUnit);
                glBindTexture(GL_TEXTURE_2D, 0);
                glActiveTexture(GL_TEXTURE1);
                glUniformMatrix4fv(skyClipLocation, 1, GL_TRUE, &skyClip.a1);
                glUniformMatrix4fv(lightClipLocation, 1, GL_TRUE, &skyClip.a1);
                glViewport(0, 0, skyResolution, skyResolution);
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER, skyDepth.framebuffer);
                glClear(GL_DEPTH_BUFFER_BIT);
                map.drawShadows(modelLocation, skyClip);
                glUniformMatrix4fv(lightClipLocation, 1, GL_TRUE, &clip.a1);
                glViewport(0, 0, resolution, resolution);
                previousSkyClip = skyClip;
                previousSkyRevision = revision;
                hasSkyDepth = true;
            }
            if (rebuildStatic) {
                glUniformMatrix4fv(lightClipLocation, 1, GL_TRUE, &clip.a1);
                glUniform1f(worldTexelLocation, texel);
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER, staticDepth.framebuffer);
                glClear(GL_DEPTH_BUFFER_BIT);
                map.drawShadows(modelLocation, clip);
                previousClip = clip;
                previousRevision = revision;
                hasDepth = true;
            }
            if (animated) {
                // Keep the cached world depth and add this frame's characters to a copy.
                glBindFramebuffer(GL_READ_FRAMEBUFFER, staticDepth.framebuffer);
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER, frameDepth.framebuffer);
                glBlitFramebuffer(0, 0, resolution, resolution, 0, 0, resolution, resolution,
                    GL_DEPTH_BUFFER_BIT, GL_NEAREST);
                map.drawAnimatedShadows(modelLocation, clip);
            }

            glUniform1i(passLocation, 0);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, oldRead);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, oldDraw);
            glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
        }
        glBindTexture(GL_TEXTURE_2D, animated ? frameDepth.texture : staticDepth.texture);
        glActiveTexture(GL_TEXTURE0 + skyUnit);
        glBindTexture(GL_TEXTURE_2D, skyDepth.texture);
        glActiveTexture(GL_TEXTURE0 + farUnit);
        glBindTexture(GL_TEXTURE_2D, farDepth.texture);
        glActiveTexture(GL_TEXTURE0);
    }

    void release()
    {
        frameDepth.release();
        staticDepth.release();
        skyDepth.release();
        farDepth.release();
        hasDepth = hasSkyDepth = hasFarDepth = false;
    }
};
