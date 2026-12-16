#pragma once

#include <array>
#include <cstdint>
#include <vector>
#include <GL/glew.h>
#include <assimp/vector3.h>

class PlayerPhysics;

class FieldCrops {
    struct Instance {
        float x, y, z, scale, cosine, sine;
    };
    struct Patch {
        aiVector3D centre;
        float radius = 0.0f;
        std::vector<Instance> plants;
    };
    struct Crop {
        std::vector<Patch> patches;
        GLuint texture = 0;
    };
    std::array<Crop, 4> crops;
    std::vector<Instance> visible;
    std::vector<std::uint8_t> fieldMask;
    unsigned maskSize = 0;
    GLuint program = 0;
    GLuint vao = 0, vbo = 0, ebo = 0, instanceBuffer = 0, maskTexture = 0, plotsTexture = 0;
    GLint ready = -1, pass = -1, size = -1, distance = -1;

public:
    float viewSlope=.57735027f;
    explicit FieldCrops(GLuint shaderProgram);
    bool load(const PlayerPhysics& player);
    bool covers(float x, float z) const;
    void draw(const aiVector3D& eye, float yaw, float pitch, float aspect, float grassDistance);
    void release();
};
