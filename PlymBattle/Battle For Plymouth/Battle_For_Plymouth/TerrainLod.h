#pragma once

#include <array>
#include <functional>
#include <vector>
#include <GL/glew.h>
#include <assimp/vector3.h>

struct TerrainData;

class TerrainLod {
    struct Tile {
        aiVector3D centre, half;
        int x, z;
        float roughness;
        bool shore;
    };
    struct Topology { GLint offset = 0; GLsizei count = 0; };

    GLuint vao = 0, indices = 0;
    GLint pass = -1, origin = -1;
    std::vector<Tile> tiles;
    std::array<Topology, 4> levels;

public:
    using Visibility = std::function<bool(const aiVector3D&, const aiVector3D&)>;
    bool create(GLuint program, const TerrainData& data, const float (&paint)[4]);
    bool ready() const { return vao != 0; }
    void draw(const Visibility& visible, const aiVector3D& eye, int shadowLevel = -1) const;
    void release();
};
