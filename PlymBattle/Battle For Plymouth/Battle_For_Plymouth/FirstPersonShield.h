#pragma once

#include <GL/glew.h>

struct aiScene;
template<typename TReal> class aiVector3t;
class FirstPersonHands;

class FirstPersonShield {
    GLuint vao = 0, vertices = 0, indices = 0, texture = 0;
    GLsizei indexCount = 0, strapIndexCount = 0;
    GLint heldLocation = -1, modelLocation = -1, texturedLocation = -1;
    GLint tintLocation = -1, modeLocation = -1;
    void drawStraps() const;

public:
    bool load(GLuint program, const aiScene* scene);
    void draw(float guard, float recoil, float aspect, float verticalBob, float lateralBob,
        const FirstPersonHands& hands, float deployment) const;
    void drawPickup(const aiVector3t<float>& feet) const;
    void release();
};
