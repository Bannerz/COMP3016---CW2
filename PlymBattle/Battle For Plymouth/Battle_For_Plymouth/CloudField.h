#pragma once

#include <cstdio>
#include <GL/glew.h>

class CloudField {
    GLuint texture = 0;

public:
    void create(GLuint program, GLuint vao)
    {
        constexpr GLsizei resolution = 1024;
        const GLint bakeLocation = glGetUniformLocation(program, "uCloudBakePass");
        glProgramUniform1i(program, glGetUniformLocation(program, "uCloudField"), 2);

        GLint previousDraw = 0, previousProgram = 0, previousVao = 0, previousUnit = 0;
        GLint viewport[4]{};
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &previousDraw);
        glGetIntegerv(GL_CURRENT_PROGRAM, &previousProgram);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &previousVao);
        glGetIntegerv(GL_ACTIVE_TEXTURE, &previousUnit);
        glGetIntegerv(GL_VIEWPORT, viewport);

        // Red stores cloud coverage and green stores the body used for the sky highlights.
        glActiveTexture(GL_TEXTURE2);
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RG8, resolution, resolution, 0,
            GL_RG, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);

        GLuint framebuffer = 0;
        glGenFramebuffers(1, &framebuffer);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
        glBindTexture(GL_TEXTURE_2D, 0);
        const auto status = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER);
        if (status == GL_FRAMEBUFFER_COMPLETE) {
            glViewport(0, 0, resolution, resolution);
            glUseProgram(program);
            glBindVertexArray(vao);
            glUniform1i(bakeLocation, 1);
            glDrawArrays(GL_TRIANGLES, 0, 3);
            glUniform1i(bakeLocation, 0);
            glBindVertexArray(previousVao);
            glUseProgram(previousProgram);
            glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
        } else {
            std::fprintf(stderr, "Cloud field framebuffer incomplete: 0x%x\n", status);
            release();
        }

        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, previousDraw);
        glDeleteFramebuffers(1, &framebuffer);
        if (texture) {
            glBindTexture(GL_TEXTURE_2D, texture);
            glGenerateMipmap(GL_TEXTURE_2D);
        }
        glActiveTexture(previousUnit);
    }

    void release()
    {
        glDeleteTextures(1, &texture);
        texture = 0;
    }
};
