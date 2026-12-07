#pragma once

#include <GL/glew.h>
#include <assimp/types.h>
#include <random>
#include <vector>

class BloodSpray {
    static constexpr std::size_t maxDrops = 144;

    struct Drop {
        aiVector3D position;
        aiVector3D velocity;
        float age, lifetime, radius, shade;
    };
    struct Vertex {
        float x, y, z, u, v;
        float red, green, blue, alpha;
    };

    std::vector<Drop> drops;
    std::vector<Vertex> vertices;
    std::mt19937 random{2593};
    GLuint vao = 0, vbo = 0;
    GLint passLocation = -1;

public:
    void create(GLuint program);
    void burst(const aiVector3D& point, const aiVector3D& direction);
    void update(float dt);
    void draw(const aiVector3D& eye, float yaw, float pitch);
    void release();
};
