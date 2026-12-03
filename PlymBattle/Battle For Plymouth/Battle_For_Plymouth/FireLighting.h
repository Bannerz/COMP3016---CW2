#pragma once

#include <vector>
#include <GL/glew.h>
#include <assimp/vector3.h>
#include <assimp/matrix4x4.h>

class MapPreview;
struct aiNode;

class FireLighting {
    struct Light {
        aiVector3D position;
        aiVector3D inward;
        float radius;
    };

    std::vector<Light> lights;
    GLint countLocation = -1;
    GLint positionsLocation = -1;
    GLint directionsLocation = -1;

    void collect(const aiNode& node, const aiMatrix4x4& parent);

public:
    bool load(GLuint program, MapPreview& map, const char* path);
    void apply(const aiVector3D& eye) const;
};
