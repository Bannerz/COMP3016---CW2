#pragma once

#include <GL/glew.h>

class FirstPersonHands {
    GLuint vao = 0, vertices = 0, indices = 0;
    GLsizei indexCount = 0;
    GLint heldLocation = -1, modelLocation = -1;

public:
    bool load(GLuint program, const char* path);
    void draw(float extension, bool leftPunch, float guard, float verticalBob, float lateralBob) const;
    void release();
};
