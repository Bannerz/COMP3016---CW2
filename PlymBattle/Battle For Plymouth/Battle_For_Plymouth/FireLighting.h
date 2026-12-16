#pragma once

#include <vector>
#include <GL/glew.h>
#include <assimp/vector3.h>
#include <assimp/matrix4x4.h>

class MapPreview;
struct aiNode;
struct aiScene;

class FireLighting {
    struct Light {
        aiVector3D position;
        aiVector3D inward;
        float radius;
        float strength;
    };

    std::vector<Light> lights, chandeliers;
    GLint countLocation = -1;
    GLint positionsLocation = -1;
    GLint directionsLocation = -1;
    GLint strengthsLocation = -1;

    void collect(const aiNode& node, const aiMatrix4x4& parent);

public:
    void load(GLuint program, MapPreview& map, const char* path, const aiScene& world);
    float soundLevel(const aiVector3D& eye) const;
    void apply(const aiVector3D& eye) const;
};
