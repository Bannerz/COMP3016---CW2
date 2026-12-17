#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <tuple>
#include <vector>
#include <GL/glew.h>
#include <assimp/Importer.hpp>
#include <assimp/material.h>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

#include <string>
#include <unordered_map>

#include "MapTextures.h"
#include "FlameSprites.h"
#include "SkeletalAnimation.h"
#include "TerrainLod.h"
#include "SoundEffects.h"

class MapPreview {
public:
    struct AnimatedActor {
        std::size_t first = 0, count = 0;
        aiMatrix4x4 inverseSpawn;
    };
    struct PackedPlacement {
        unsigned prototype;
        aiMatrix4x4 transform;
    };

private:
    // Values match the map material modes in basic.frag.
    enum TextureMode {
        ColourOnly, AuthoredUV, Projected, Canvas, Thatch, PaintedGround, Limestone, CoastalFoliage,
        TreeLeaves, TreeBark, Ocean = 12, Stream, ForestCard, DevonBank, GrassClump,
        ShrubFoliage, StreamBank, FireAuthored, BushCard, TerrainReliefGround, MinsterGlass,
        WindowGlass, StillWater
    };

    struct Surface {
        GLuint texture = 0;
        TextureMode mode = ColourOnly;
    };
    struct Bounds {
        aiVector3D centre, half;
    };
    struct GroundTile {
        Bounds bounds;
        std::size_t firstIndex;
        GLsizei indexCount;
    };
    struct Mesh {
        std::vector<FlameSprite> flames;
        StepSurface floorType = StepSurface::Unknown;
        std::vector<std::array<aiVector3D, 3>> floorFaces;
        std::vector<aiVector3D> waterPoints;
        GLuint vao = 0, vbo = 0, ebo = 0, skinBuffer = 0;
        GLsizei indexCount = 0, distantCount = 0;
        aiColor4D tint{ 1, 1, 1, 1 };
        Surface surface;
        Bounds bounds;
        aiVector3D windBend;
        bool castsShadow = true;
        bool tree = false;
        bool legacyHaystack = false;
        int bushVariant = -1;
        float detailDrawDistance = 0.0f;
        float woodlandDrawDistance = 190.0f;
        std::vector<GroundTile> groundTiles;
        std::unique_ptr<SkeletalAnimation> skin;
    };

    // Many placements can point at the same uploaded mesh.
    struct Placement {
        unsigned meshIndex;
        aiMatrix4x4 transform;
        aiMatrix4x4 closedTransform;
        Bounds bounds;
        bool doorLeaf = false;
        bool moored = false;
        bool rotating = false;
        bool replaced = false;
        bool hidden = false;
        bool highlighted = false;
    };
    std::vector<aiVector3D> shoreline, streamPoints;
    TerrainLod terrainLod;
    std::size_t terrainPlacement = static_cast<std::size_t>(-1);
    struct AnimatedPlacement {
        Placement model;
        double phase;
        SkeletalAnimation::Palette palette;
        double walkSeconds = 0.0;
        float walkBlend = 0.0f;
        NpcActionPose action;
        bool frozen = false;
        bool active = true;
        std::unique_ptr<SkeletalAnimation::Palette> ragdollSource;
    };
    struct MapCell {
        Bounds bounds;
        std::vector<std::size_t> indices;
        std::size_t pendingView = 0, resultView = 0;
        bool occluded = false;
    };
    struct OcclusionView {
        aiVector3D eye;
        float yaw = 0.0f, pitch = 0.0f, distance = 0.0f;
        int width = 0, height = 0;
        float slope=0;
    };
    std::vector<MapCell> mapCells;
    std::map<std::pair<int, int>, std::size_t> mapCellIndices;
    std::vector<GLuint> cellQueries;
    OcclusionView queryView;
    std::size_t viewRevision = 0;
    GLuint queryVao = 0;
    GLint highlightLocation=-1;
    std::vector<std::size_t> highlights;
    GLint queryPassLocation = -1, cellCentreLocation = -1, cellHalfLocation = -1;
    std::vector<std::size_t> loosePlacements;
    std::vector<std::size_t> movingPlacements;
    std::vector<std::size_t> waterPlacements;
    std::vector<std::size_t> visibleWindows;
    std::size_t indexedPlacements = 0;
    struct WoodlandBatch {
        unsigned meshIndex;
        std::size_t firstMatrix;
        GLsizei count;
        Bounds bounds;
        std::size_t firstBush;
    };
    using WoodlandMatrix = std::array<float, 12>;
    std::vector<std::vector<WoodlandMatrix>> visibleByMesh;
    std::vector<unsigned> activeMeshes;
    std::vector<WoodlandMatrix> frameMatrices;
    GLuint mapInstanceBuffer = 0;
    GLint mapInstanceLocation = -1;

    static WoodlandMatrix instanceRows(const aiMatrix4x4& m);

    std::vector<Mesh> meshes;
    std::vector<GLuint> textures;
    MapTextures::SharedImages modelImages{"assets"};
    bool needsHeightmap = false;
    std::vector<Placement> placements;
    std::array<std::vector<std::size_t>, 2> legacyHaystacks;
    std::vector<AnimatedPlacement> animatedPlacements;
    struct MillRotor {
        std::size_t placement;
        bool water;
    };
    std::vector<MillRotor> millRotors;
    struct MooredBoat {
        aiVector3D anchor;
        std::vector<std::size_t> parts;
    };
    std::vector<MooredBoat> mooredBoats;
    std::vector<std::unique_ptr<Assimp::Importer>> modelImporters;
    std::vector<WoodlandBatch> woodlandBatches;
    GLuint woodlandBuffer = 0;
    GLuint shaderProgram = 0;
    GLuint waterDepthTexture = 0;
    Mesh forestCard;
    std::vector<Bounds> forestGroups;
    Mesh bushCard;
    std::vector<Bounds> bushBounds;
    static constexpr GLint waterDepthUnit = 8;
    GLint mapModeLocation = -1;
    GLint windBendLocation = -1;
    GLint skinnedLocation = -1, jointLocation = -1, woodlandLocation = -1;
    std::unordered_map<std::string, std::vector<std::size_t>> doorPlacements;
    std::size_t staticShadowRevision = 0;
    std::size_t doorShadowRevision = 0;

    static void includePoint(aiVector3D& low, aiVector3D& high, const aiVector3D& point);

    static Bounds transformBounds(const Bounds& b, const aiMatrix4x4& m);

    static bool intersectsLightBox(const Bounds& b, const aiMatrix4x4& clip);

    static void tileGround(const aiMesh& source, std::vector<unsigned>& indices, Mesh& mesh);

    static void uploadModel(GLint location, const aiMatrix4x4& m);

    Surface fallbackSurface(const aiScene& scene, const aiMaterial& material, MapTextures& loader);

    void collectNodes(const aiNode* node, const aiMatrix4x4& parent, unsigned meshOffset, double phase);

public:
    float viewSlope=.57735027f;
    FlameBatch flames;
    void configureShader(GLuint program);
    static bool readPlacements(const std::string& path, unsigned expected,
        std::vector<PackedPlacement>& placements);
    bool loadWaterDepth(const char* terrainPath);
    void loadForestCard(const wchar_t* path);

    StepSurface floorAt(const aiVector3D& feet) const;
    float waterSound(const aiVector3D& feet, bool sea) const;
    bool loadWoodland(const char* path);
    void loadBushCard(const wchar_t* path);

    struct PropGroup { std::size_t first=0, end=0; };
    std::size_t placementCount() const { return placements.size(); }
    void clearHighlights() {
        for (auto i : highlights) if (i<placements.size()) placements[i].highlighted=false;
        highlights.clear();
    }
    void highlight(PropGroup group) {
        for (auto i=group.first;i<group.end && i<placements.size();++i) {
            placements[i].highlighted=true;
            highlights.push_back(i);
        }
    }
    void highlightDoor(const std::string& node) {
        auto door=doorPlacements.find(node);
        if (door!=doorPlacements.end()) for (auto i : door->second) highlight({i,i+1});
    }
    void setGroupVisible(PropGroup group, bool visible) {
        if (group.end>placements.size()) return;
        for (auto i=group.first;i<group.end;++i) placements[i].hidden=!visible;
        ++staticShadowRevision;
    }

    bool loadInstances(const char* path, const std::vector<aiMatrix4x4>& transforms,
        std::vector<AnimatedActor>* actors = nullptr);

    bool upload(const aiScene* scene,
        const std::function<bool(unsigned, unsigned)>& progress = {},
        const std::vector<aiMatrix4x4>& transforms = {},
        std::vector<AnimatedActor>* actors = nullptr,
        MapTextures::SharedImages* sharedImages = nullptr,
        const std::vector<PackedPlacement>* packed = nullptr);

    bool hasDoor(const std::string& nodeName) const;

    std::size_t shadowRevision(bool includeDoors = true) const;

    void animate(double elapsedSeconds);
    void setActorActive(const AnimatedActor& actor, bool active);
    void setActorFrozen(const AnimatedActor& actor, bool frozen);
    bool ragdollSegments(const AnimatedActor& actor, RagdollRig::Segments& segments) const;
    void beginRagdoll(const AnimatedActor& actor);
    void applyRagdoll(const AnimatedActor& actor, const RagdollRig::Deltas& deltas,
        const aiVector3D& low, const aiVector3D& high, bool settled);
    void setActorPose(const AnimatedActor& actor, const aiMatrix4x4& transform,
        double walkSeconds, float walkBlend, const NpcActionPose& action = {});

    std::size_t animatedCount() const;

    void setDoorAngle(const std::string& nodeName, const aiVector3D& hinge, float angle);

    GLuint groundPaint(float (&region)[4]) const;

    void drawShadows(GLint modelLocation, const aiMatrix4x4& lightClip, bool includeDoors = true) const;

    bool hasAnimatedShadows(const aiMatrix4x4& lightClip) const;

    void drawAnimatedShadows(GLint modelLocation, const aiMatrix4x4& lightClip) const;

    void drawWindows(GLint modelLocation, GLint textureModeLocation, const aiVector3D& eye);
    void draw(GLint modelLocation, GLint tintLocation, GLint textureModeLocation,
        const aiVector3D& eye, float yaw, float pitch, float aspect, int width, int height,
        float sceneryDistance);

    void release();

private:
    void indexMap();
    void replaceLegacyHaystacks();
    bool loadFoliageCard(Mesh& card, const wchar_t* path, TextureMode mode);

    template<class Visible, class Draw>
    void visitPlacements(Visible visible, Draw draw) const;

    void drawWoodlandBatch(const WoodlandBatch& batch) const;

    static void drawInstances(const Mesh& mesh, GLuint buffer, std::size_t first, GLsizei count, bool distant = false);

    void uploadPose(const AnimatedPlacement& instance, const Mesh& mesh) const;
};
