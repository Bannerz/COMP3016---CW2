#define GLEW_STATIC

#include "MapPreview.h"
#include "TerrainData.h"
#include <filesystem>

namespace {
float mooringWave(float x, float z, float seconds)
{
    // Match the four broadest bands in oceanWaves in basic.frag. The hull
    // averages the short ripples instead of rocking with each one.
    constexpr float directions[][2] = {
        {0.0f, 1.0f}, {0.780611f, 0.625017f}, {0.975791f, -0.218707f}, {0.439161f, -0.898409f}
    };
    const float phaseOffset = std::hypot(x, z) * 0.034f;
    float frequency = 0.34f;
    float speed = 1.10f;
    float weight = 1.0f;
    float height = 0.0f;
    for (const auto& direction : directions) {
        const float angle = (direction[0] * x + direction[1] * z) * frequency - seconds * speed + phaseOffset;
        const float crest = std::exp(std::sin(angle) - 1.0f);
        const float drag = crest * std::cos(angle) * weight * (0.38f / 0.34f);
        height += weight * (crest - 0.466f);
        x -= direction[0] * drag;
        z -= direction[1] * drag;
        frequency *= 1.40f;
        speed *= 1.14f;
        weight *= 0.80f;
    }
    return height * (1.55f / 4.32891136f);
}
}

template<class Visible, class Draw>
void MapPreview::visitPlacements(Visible visible, Draw draw) const
{
    for (const auto i : loosePlacements) draw(placements[i]);
    for (const auto i : movingPlacements) draw(placements[i]);
    for (const auto& cell : mapCells) {
        if (visible(cell.bounds))
            for (const auto i : cell.indices) draw(placements[i]);
    }
    for (auto i = indexedPlacements; i < placements.size(); ++i) draw(placements[i]);
}

MapPreview::WoodlandMatrix MapPreview::instanceRows(const aiMatrix4x4& m)
{
    return {m.a1, m.a2, m.a3, m.a4, m.b1, m.b2, m.b3, m.b4, m.c1, m.c2, m.c3, m.c4};
}

void MapPreview::includePoint(aiVector3D& low, aiVector3D& high, const aiVector3D& point)
{
    low.x = std::min(low.x, point.x);
    low.y = std::min(low.y, point.y);
    low.z = std::min(low.z, point.z);
    high.x = std::max(high.x, point.x);
    high.y = std::max(high.y, point.y);
    high.z = std::max(high.z, point.z);
}

MapPreview::Bounds MapPreview::transformBounds(const Bounds& b, const aiMatrix4x4& m)
{
    return {m * b.centre, {
        std::abs(m.a1) * b.half.x + std::abs(m.a2) * b.half.y + std::abs(m.a3) * b.half.z,
        std::abs(m.b1) * b.half.x + std::abs(m.b2) * b.half.y + std::abs(m.b3) * b.half.z,
        std::abs(m.c1) * b.half.x + std::abs(m.c2) * b.half.y + std::abs(m.c3) * b.half.z
    }};
}

bool MapPreview::intersectsLightBox(const Bounds& b, const aiMatrix4x4& clip)
{
    // An orthographic clip volume can reject bounds one axis at a time.
    const auto outside = [&](float x, float y, float z, float offset) {
        const float centre = x * b.centre.x + y * b.centre.y + z * b.centre.z + offset;
        const float radius = std::abs(x) * b.half.x + std::abs(y) * b.half.y + std::abs(z) * b.half.z;
        return std::abs(centre) - radius > 1.0f;
    };
    return !outside(clip.a1, clip.a2, clip.a3, clip.a4) &&
           !outside(clip.b1, clip.b2, clip.b3, clip.b4) &&
           !outside(clip.c1, clip.c2, clip.c3, clip.c4);
}

void MapPreview::tileGround(const aiMesh& source, std::vector<unsigned>& indices, Mesh& mesh)
{
    struct Tile {
        aiVector3D low, high;
        std::vector<unsigned> indices;
    };
    constexpr float tileSize = 80.0f;
    std::map<std::pair<int, int>, Tile> tiles;
    for (std::size_t i = 0; i < indices.size(); i += 3) {
        const auto& a = source.mVertices[indices[i]];
        const auto& b = source.mVertices[indices[i + 1]];
        const auto& c = source.mVertices[indices[i + 2]];
        const auto middle = (a + b + c) / 3.0f;
        auto& tile = tiles[{static_cast<int>(std::floor(middle.x / tileSize)),
            static_cast<int>(std::floor(middle.z / tileSize))}];
        if (tile.indices.empty()) tile.low = tile.high = a;
        includePoint(tile.low, tile.high, a);
        includePoint(tile.low, tile.high, b);
        includePoint(tile.low, tile.high, c);
        tile.indices.insert(tile.indices.end(), {indices[i], indices[i + 1], indices[i + 2]});
    }
    indices.clear();
    for (const auto& entry : tiles) {
        const Tile& tile = entry.second;
        mesh.groundTiles.push_back({{(tile.low + tile.high) * 0.5f,
            (tile.high - tile.low) * 0.5f}, indices.size(), static_cast<GLsizei>(tile.indices.size())});
        indices.insert(indices.end(), tile.indices.begin(), tile.indices.end());
    }
}

void MapPreview::uploadModel(GLint location, const aiMatrix4x4& m)
{
    const float rows[] = {
        m.a1, m.a2, m.a3, m.a4,
        m.b1, m.b2, m.b3, m.b4,
        m.c1, m.c2, m.c3, m.c4,
        m.d1, m.d2, m.d3, m.d4
    };
    // GL_TRUE tells OpenGL that these values are laid out by row.
    glUniformMatrix4fv(location, 1, GL_TRUE, rows);
}

MapPreview::Surface MapPreview::fallbackSurface(const aiScene& scene, const aiMaterial& material, MapTextures& loader)
{
    aiString materialName;
    material.Get(AI_MATKEY_NAME, materialName);
    const std::string name = materialName.C_Str();
    const auto has = [&](const char* part) { return name.find(part) != std::string::npos; };

    if (has("Devon field bank |")) return {0, DevonBank};
    if (name.find("Stream bank | ") == 0) return {0, StreamBank};
    if (has("Detail foliage | supplied Grass patch shared ") ||
        has("Detail foliage | supplied Maritime grass | blades and seed heads")) return {0, GrassClump};
    if (has("Detail foliage | supplied Maritime grass |") ||
        has("Detail foliage | supplied Sea thrift |") ||
        has("Detail foliage | supplied Fern |")) {
        return {0, CoastalFoliage};
    }
    if (name.find("Detail foliage | supplied ") == 0 &&
        (has("hawthorn") || has("Hawthorn") || has("Blackthorn hedge") || has("Mixed Devon hedge") ||
         has("Gorse scrub") || has("Bramble bank"))) {
        return {0, ShrubFoliage};
    }

    const char* tile = nullptr;
    if (has("Masonry |") || has("masonry |") || has("soot-blackened stone") ||
        has("soot-darkened stone") || has("weathering collar") || has("mossy joints")) {
        tile = "Castle | blue-grey rubble | packed albedo";
    }
    else if (has("Timber |") || has("stacked charred logs")) {
        tile = "Packed | dark oak";
    }
    else if (has("Limewash |") || has("limewashed infill")) {
        tile = "Lime";
    }
    else if (has(" slate")) {
        tile = "Slate";
    }
    else if (has("Canvas") || has("Sewn canopy") || has(" wool")) {
        return {0, Canvas};
    }
    else if (has("Thatch") || has("weathered straw") || has("bound straw")) {
        return {0, Thatch};
    }
    if (!tile) return {};
    const auto texture = loader.projected(scene, tile, textures);
    return {texture, texture ? Projected : ColourOnly};
}

void MapPreview::collectNodes(const aiNode* node, const aiMatrix4x4& parent, unsigned meshOffset, double phase)
{
    // Assimp stores each node relative to its parent. Accumulate the world transform.
    aiMatrix4x4 world = parent * node->mTransformation;

    const std::string nodeName = node->mName.C_Str();
    // Both the legacy two-colour mesh and new empty anchors have this transform.
    if (nodeName.find("Torch flame") == 0 || nodeName.find("Candle flame") == 0) {
        const auto kind = nodeName.find("Candle flame") == 0 ? FlameSprite::Candle : FlameSprite::Torch;
        flames.add({kind, {}, .30f, .41f}, world);
    }
    const bool moored = nodeName.find(" | moored fishing boat ") != std::string::npos;
    for (unsigned i = 0; i < node->mNumMeshes; ++i) {
        const unsigned meshIndex = meshOffset + node->mMeshes[i];
        const Mesh& mesh = meshes[meshIndex];
        for (const auto& f : mesh.flames)
            flames.add(f, world);
        if (!mesh.indexCount && mesh.groundTiles.empty()) continue;
        Placement placement{meshIndex, world, world, transformBounds(mesh.bounds, world)};
        if (mesh.skin) {
            placement.bounds.half += aiVector3D(0.15f, 0.15f, 0.15f);
            animatedPlacements.push_back({placement, phase, {}});
            continue;
        }
        if (nodeName.compare(0, 7, "Door | ") == 0 && meshes[meshIndex].indexCount > 0) {
            doorPlacements[nodeName].push_back(placements.size());
            placement.doorLeaf = true;
        }
        const bool waterwheel = nodeName.find("Waterwheel_and_axle") != std::string::npos;
        if (waterwheel || nodeName.find("Wind_Sails_and_shaft") != std::string::npos) {
            millRotors.push_back({placements.size(), waterwheel});
            placement.rotating = true;
            meshes[meshIndex].castsShadow = false;
        }
        if (moored) {
            // The exporter flattens the boat hierarchy. Its hull and fittings
            // still share the same origin on the waterline.
            const aiVector3D anchor(world.a4, world.b4, world.c4);
            const auto boat = std::find_if(mooredBoats.begin(), mooredBoats.end(), [&](const MooredBoat& entry) {
                return (entry.anchor - anchor).SquareLength() < 1e-4f;
            });
            if (boat == mooredBoats.end()) mooredBoats.push_back({anchor, {placements.size()}});
            else boat->parts.push_back(placements.size());
            placement.moored = true;
        }
        if (mesh.legacyHaystack && nodeName.find(" farm haystack") != std::string::npos) {
            const auto variant = nodeName.find("farm haystack.") == std::string::npos ? 0 : 1;
            legacyHaystacks[variant].push_back(placements.size());
        }
        placements.push_back(placement);
    }

    for (unsigned i = 0; i < node->mNumChildren; ++i)
        collectNodes(node->mChildren[i], world, meshOffset, phase);
}

void MapPreview::configureShader(GLuint program)
{
    shaderProgram = program;
    MapTextures flameLoader;
    flames.init(program, flameLoader);
    mapInstanceLocation = glGetUniformLocation(program, "uMapInstances");
    highlightLocation=glGetUniformLocation(program,"uInteractable");
    queryPassLocation = glGetUniformLocation(program, "uOcclusionPass");
    cellCentreLocation = glGetUniformLocation(program, "uCellCentre");
    cellHalfLocation = glGetUniformLocation(program, "uCellHalf");
    mapModeLocation = glGetUniformLocation(program, "uMapTextureMode");
    windBendLocation = glGetUniformLocation(program, "uFoliageBend");
    glProgramUniform1i(program, glGetUniformLocation(program, "uBranchTexture"), 5);
    glProgramUniform1i(program, glGetUniformLocation(program, "uWaterTerrain"), waterDepthUnit);
    skinnedLocation = glGetUniformLocation(program, "uSkinned");
    jointLocation = glGetUniformLocation(program, "uJointPalette[0]");
    woodlandLocation = glGetUniformLocation(program, "uWoodlandInstances");
}

bool MapPreview::loadWaterDepth(const char* terrainPath)
{
    if (waterDepthTexture) return !needsHeightmap || terrainLod.ready();
    TerrainData terrain;
    if (!terrain.load(terrainPath)) {
        std::fprintf(stderr, "Water depth: could not read %s\n", terrainPath);
        return !needsHeightmap;
    }
    GLint previousUnit = 0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &previousUnit);
    glActiveTexture(GL_TEXTURE0 + waterDepthUnit);
    glGenTextures(1, &waterDepthTexture);
    glBindTexture(GL_TEXTURE_2D, waterDepthTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, terrain.width, terrain.depth, 0,
        GL_RED, GL_FLOAT, terrain.heights.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glActiveTexture(previousUnit);

    // Map the first and last height samples to texel centres.
    glProgramUniform4f(shaderProgram, glGetUniformLocation(shaderProgram, "uWaterTerrainRegion"),
        terrain.minX - 0.5f * terrain.stepX, terrain.minZ - 0.5f * terrain.stepZ,
        1.0f / (terrain.width * terrain.stepX), 1.0f / (terrain.depth * terrain.stepZ));
    glProgramUniform1i(shaderProgram, glGetUniformLocation(shaderProgram, "uWaterTerrainReady"), 1);

    // Only the edge of the ocean plane is audible. Use the water shader's tide level.
    constexpr float tide = .45f;
    for (unsigned row = 1; row < terrain.depth; ++row) {
        for (unsigned col = 1; col < terrain.width; ++col) {
            const auto i = row * terrain.width + col;
            const bool wet = terrain.heights[i] < tide;
            if (wet != (terrain.heights[i-1] < tide) || wet != (terrain.heights[i-terrain.width] < tide))
                shoreline.push_back({terrain.minX + col * terrain.stepX, tide, terrain.minZ + row * terrain.stepZ});
        }
    }
    const float spanX = (terrain.width - 1) * terrain.stepX, spanZ = (terrain.depth - 1) * terrain.stepZ;
    for (std::size_t i = 0; i < placements.size(); ++i) {
        const auto& placement = placements[i];
        if (meshes[placement.meshIndex].surface.mode != PaintedGround) continue;
        const auto& bounds = placement.bounds;
        constexpr float tolerance = .12f;
        if (std::abs(bounds.centre.x - bounds.half.x - terrain.minX) > tolerance ||
            std::abs(bounds.centre.z - bounds.half.z - terrain.minZ) > tolerance ||
            std::abs(2.0f * bounds.half.x - spanX) > tolerance ||
            std::abs(2.0f * bounds.half.z - spanZ) > tolerance) continue;
        const float paint[] = {terrain.minX, terrain.minZ, 1.0f / spanX, 1.0f / spanZ};
        if (terrainLod.create(shaderProgram, terrain, paint)) {
            terrainPlacement = i;
            const auto references = std::count_if(placements.begin(), placements.end(), [&](const Placement& other) {
                return other.meshIndex == placement.meshIndex;
            });
            if (references == 1) {
                auto& mesh = meshes[placement.meshIndex];
                glDeleteVertexArrays(1, &mesh.vao);
                glDeleteBuffers(1, &mesh.vbo);
                glDeleteBuffers(1, &mesh.ebo);
                mesh.vao = mesh.vbo = mesh.ebo = 0;
                mesh.groundTiles.clear();
            }
            ++staticShadowRevision;
        }
        break;
    }
    if (needsHeightmap && !terrainLod.ready()) {
        std::fprintf(stderr, "Heightmap does not match the packed terrain bounds\n");
        return false;
    }
    return true;
}

bool MapPreview::loadFoliageCard(Mesh& card, const wchar_t* path, TextureMode mode)
{
    glActiveTexture(GL_TEXTURE0);
    const GLuint texture = MapTextures{}.loadPng(path);
    if (!texture) return false;
    card.surface = {texture, mode};
    card.windBend = {0.0f, 1.0f, mode == BushCard ? 0.09f : 0.16f};
    textures.push_back(texture);
    constexpr float vertices[] = {
        -.5f, 0, 0, 0, 1, .5f, 0, 0, 1, 1,
        -.5f, 1, 0, 0, 0, .5f, 1, 0, 1, 0
    };
    constexpr unsigned indices[] = {0, 1, 2, 2, 1, 3};
    glGenVertexArrays(1, &card.vao);
    glBindVertexArray(card.vao);
    glGenBuffers(1, &card.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, card.vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float),
        reinterpret_cast<const void*>(3 * sizeof(float)));
    glGenBuffers(1, &card.ebo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, card.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);
    card.indexCount = 6;
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    return true;
}

void MapPreview::loadForestCard(const wchar_t* path)
{
    if (!loadFoliageCard(forestCard, path, ForestCard)) return;

    // One card per group of nearby trees rather than one quad per mesh part.
    constexpr float groupSize = 19.0f;
    std::map<std::pair<int, int>, std::pair<aiVector3D, aiVector3D>> groups;
    for (const auto& placement : placements) {
        if (!meshes[placement.meshIndex].tree) continue;
        const auto position = aiVector3D(placement.transform.a4, placement.transform.b4, placement.transform.c4);
        const auto key = std::make_pair(int(std::floor(position.x / groupSize)), int(std::floor(position.z / groupSize)));
        const auto low = placement.bounds.centre - placement.bounds.half;
        const auto high = placement.bounds.centre + placement.bounds.half;
        const auto item = groups.emplace(key, std::make_pair(low, high));
        includePoint(item.first->second.first, item.first->second.second, low);
        includePoint(item.first->second.first, item.first->second.second, high);
    }
    for (const auto& group : groups) {
        const auto& lower = group.second.first;
        const auto& upper = group.second.second;
        forestGroups.push_back({(lower + upper) * 0.5f, (upper - lower) * 0.5f});
    }
    std::printf("Forest impostors: %zu WebP cards\n", forestGroups.size());
}

void MapPreview::loadBushCard(const wchar_t* path)
{
    if (!bushBounds.empty() && loadFoliageCard(bushCard, path, BushCard))
        std::printf("Bush impostors: %zu WebP cards\n", bushBounds.size());
}

bool MapPreview::loadWoodland(const char* path)
{
    if (woodlandBuffer) return true;
    const auto first = placements.size();
    Assimp::Importer importer;
    const auto* scene = importer.ReadFile(path, aiProcess_Triangulate);
    if (!scene || !scene->mRootNode) return false;
    std::vector<PackedPlacement> plants;
    if (scene->mRootNode->FindNode("Prototype 0")) {
        const auto table = std::filesystem::path(path).replace_extension(".bin").string();
        if (!readPlacements(table, 0, plants)) {
            std::fprintf(stderr, "Invalid woodland placements: %s\n", table.c_str());
            return false;
        }
    }
    if (!upload(scene, {}, {aiMatrix4x4{}}, nullptr, nullptr, plants.empty() ? nullptr : &plants))
        return false;

    // Keep chunks together so both camera and light passes can cull groups of plants.
    std::map<std::tuple<unsigned, int, int>, std::vector<std::size_t>> cells;
    for (std::size_t i = first; i < placements.size(); ++i) {
        const auto& plant = placements[i];
        const auto& centre = plant.bounds.centre;
        const float cellSize = meshes[plant.meshIndex].bushVariant >= 0 ? 24.0f : 48.0f;
        cells[{plant.meshIndex, static_cast<int>(std::floor(centre.x / cellSize)),
            static_cast<int>(std::floor(centre.z / cellSize))}].push_back(i);
    }

    std::vector<WoodlandMatrix> matrices;
    matrices.reserve(placements.size() - first);
    for (const auto& cell : cells) {
        const auto& indices = cell.second;
        const auto& firstPlant = placements[indices.front()];
        auto low = firstPlant.bounds.centre - firstPlant.bounds.half;
        auto high = firstPlant.bounds.centre + firstPlant.bounds.half;
        const auto firstMatrix = matrices.size();
        const auto firstBush = bushBounds.size();
        const bool bush = meshes[firstPlant.meshIndex].bushVariant >= 0;
        for (const auto index : indices) {
            const auto& plant = placements[index];
            matrices.push_back(instanceRows(plant.transform));
            if (bush) bushBounds.push_back(plant.bounds);
            includePoint(low, high, plant.bounds.centre - plant.bounds.half);
            includePoint(low, high, plant.bounds.centre + plant.bounds.half);
        }
        woodlandBatches.push_back({firstPlant.meshIndex, firstMatrix, static_cast<GLsizei>(indices.size()),
            {(low + high) * 0.5f, (high - low) * 0.5f}, firstBush});
    }
    placements.resize(first);
    if (matrices.empty()) return false;

    // All woodland meshes share the branch atlas in both colour and depth passes.
    const GLuint branchTexture = meshes[woodlandBatches.front().meshIndex].surface.texture;
    glActiveTexture(GL_TEXTURE5);
    glBindTexture(GL_TEXTURE_2D, branchTexture);
    glActiveTexture(GL_TEXTURE0);
    glProgramUniform1i(shaderProgram, glGetUniformLocation(shaderProgram, "uBranchCutout"), branchTexture != 0);

    glGenBuffers(1, &woodlandBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, woodlandBuffer);
    glBufferData(GL_ARRAY_BUFFER, matrices.size() * sizeof(WoodlandMatrix), matrices.data(), GL_STATIC_DRAW);
    std::printf("Woodland cover: %zu plants in %zu batches\n", matrices.size(), woodlandBatches.size());
    ++staticShadowRevision;
    return true;
}

bool MapPreview::loadInstances(const char* path, const std::vector<aiMatrix4x4>& transforms,
    std::vector<AnimatedActor>* actors)
{
    if (transforms.empty()) return false;
    auto importer = std::make_unique<Assimp::Importer>();
    std::fprintf(stderr, "Assimp: loading %s (woodland)\n", path);
    const aiScene* scene = nullptr;
    try {
        scene = importer->ReadFile(path, aiProcess_Triangulate);
    }
    catch (const std::exception& error) {
        std::fprintf(stderr, "Assimp: exception while loading %s (woodland): %s\n",
            path, error.what());
    }
    if (!scene || !scene->HasMeshes() || !scene->mRootNode) {
        std::fprintf(stderr, "Model import failed for %s: %s\n",
            path, importer->GetErrorString());
        return false;
    }
    std::fprintf(stderr, "Assimp: loaded %s (woodland), %u meshes\n",
        path, scene->mNumMeshes);
    const auto firstAnimated = animatedPlacements.size();
    const bool loaded = upload(scene, {}, transforms, actors);
    if (animatedPlacements.size() > firstAnimated) modelImporters.push_back(std::move(importer));
    return loaded;
}

bool MapPreview::upload(const aiScene* scene,
    const std::function<bool(unsigned, unsigned)>& progress,
    const std::vector<aiMatrix4x4>& transforms, std::vector<AnimatedActor>* actors,
    MapTextures::SharedImages* sharedImages, const std::vector<PackedPlacement>* packed)
{
    if (!scene || !scene->mRootNode) return false;
    std::vector<const aiNode*> prototypes;
    if (packed) {
        for (const auto& placement : *packed) {
            if (placement.prototype >= scene->mNumMeshes) return false;
            if (placement.prototype >= prototypes.size()) prototypes.resize(placement.prototype + 1);
            auto& node = prototypes[placement.prototype];
            if (!node) {
                const auto name = "Prototype " + std::to_string(placement.prototype);
                node = scene->mRootNode->FindNode(name.c_str());
                if (!node || !node->mNumMeshes) return false;
            }
        }
    }
    MapTextures textureLoader(sharedImages ? sharedImages : &modelImages);
    std::size_t authoredMeshes = 0;
    std::size_t fallbackMeshes = 0;
    const auto meshOffset = static_cast<unsigned>(meshes.size());
    const auto firstPlacement = placements.size();
    const auto firstAnimated = animatedPlacements.size();
    GLuint reliefPaint = 0;
    meshes.resize(meshOffset + scene->mNumMeshes);
    for (unsigned i = 0; i < scene->mNumMeshes; ++i) {
        if (progress && i % 12 == 0 && !progress(i, scene->mNumMeshes)) return false;
        const aiMesh* source = scene->mMeshes[i];
        Mesh& mesh = meshes[meshOffset + i];
        if (!source->mNumVertices) continue;

        const auto& material = *scene->mMaterials[source->mMaterialIndex];
        material.Get(AI_MATKEY_BASE_COLOR, mesh.tint);
        aiString materialName;
        material.Get(AI_MATKEY_NAME, materialName);
        const std::string name = materialName.C_Str();
        const std::string meshName = source->mName.C_Str();
        if (meshName == "Plymouth heightmap proxy") needsHeightmap = true;
        mesh.legacyHaystack = name == "Hay and straw" && meshName.find(" farm haystack") != std::string::npos;
        constexpr char bushPrefix[] = "Understorey leaves ";
        constexpr std::size_t variantOffset = sizeof(bushPrefix) - 1;
        if (meshName.size() > variantOffset && meshName.find(bushPrefix) == 0 &&
            meshName[variantOffset] >= '1' && meshName[variantOffset] <= '3')
            mesh.bushVariant = meshName[variantOffset] - '1';
        const bool wildflower = name.find("Wildflower cutout |") == 0;
        const bool fieldSapling = name.find("Tree leaves | Field boundary sapling") == 0;
        mesh.tree = (!fieldSapling && name.find("Tree leaves |") == 0) || name.find("Tree bark |") == 0 ||
            name.find("Woodland | supplied ") == 0;
        if (wildflower) mesh.detailDrawDistance = 118.0f;
        else if (name.find("Detail foliage | supplied ") == 0) mesh.detailDrawDistance = 245.0f;
        if (meshName.find("Canopy leaves") == 0) mesh.woodlandDrawDistance = 560.0f;
        if (meshName.find("Woodland ground leaves") == 0) mesh.woodlandDrawDistance = 100.0f;
        const bool ocean = name.find("Muted estuarine water") == 0;
        const bool stream = name.find("Freshwater stream") == 0;
        // Blender adds numeric suffixes to duplicated materials. Keep lanterns
        // and the Minster's painted glass on their authored lighting paths.
        const auto baseName = name.substr(0, name.find('.'));
        const bool pane = baseName == "Crown glass" || baseName == "Glass" ||
            baseName == "Fishery | horn panes";
        const bool stillWater = baseName == "Water" || baseName == "Sutton craft | spring water" ||
            baseName == "Pigsty | water" || baseName == "Stable | water" ||
            baseName == "Smith | quench water" || baseName == "Castle | well water";
        const bool relief = name == "Plymouth ground | relief";
        mesh.castsShadow = !ocean && !stream && !wildflower && !pane && !stillWater;
        unsigned uvChannel = 0;
        if (relief && !reliefPaint) {
            float region[4];
            reliefPaint = groundPaint(region);
        }
        const auto texture = relief ? reliefPaint : ocean || stream || pane || stillWater ? 0 :
            textureLoader.authored(*scene, *source, uvChannel, textures);
        if (pane || stillWater) {
            mesh.surface = {0, pane ? WindowGlass : StillWater};
        } else if (ocean || stream) {
            mesh.surface = {0, ocean ? Ocean : Stream};
        } else if (texture) {
            auto mode = AuthoredUV;
            if (wildflower || name.find("Tree leaves |") == 0) mode = TreeLeaves;
            if (name.find("Tree bark |") == 0) mode = TreeBark;
            if (name.find("Plymouth terrain | painted ground") == 0) mode = PaintedGround;
            if (relief) mode = TerrainReliefGround;
            // The outer glazing and tower tracery share the same texture atlases.
            if (meshName.find("Leaded stained glass | interior faces") == 0) mode = MinsterGlass;
            if (name.find("Hoe limestone |") == 0) mode = Limestone;
            mesh.surface = {texture, mode};
            ++authoredMeshes;
        }
        else {
            mesh.surface = fallbackSurface(*scene, material, textureLoader);
            if (mesh.surface.mode != ColourOnly) ++fallbackMeshes;
        }
        if (name.find("Ember ") == 0 || meshName.find("Forge_Sparks") == 0) {
            mesh.surface = {0, FireAuthored};
            mesh.castsShadow = false;
        }

        // Preserve the normals on terrain, natural rock and standalone models.
        const bool useSurfaceNormals = source->HasNormals() &&
            (!transforms.empty() || relief || mesh.surface.mode == PaintedGround || mesh.surface.mode == Limestone ||
                mesh.surface.mode == TreeBark || mesh.surface.mode == StreamBank ||
                name.find("Hayrick | layered straw") == 0);
        const int components = useSurfaceNormals ? 11 : 8;
        std::vector<float> vertices;
        vertices.reserve(source->mNumVertices * components);
        aiVector3D low = source->mVertices[0], high = low;
        const bool hasUV = texture || (stream && source->HasTextureCoords(0));
        for (unsigned j = 0; j < source->mNumVertices; ++j) {
            const auto& p = source->mVertices[j];
            includePoint(low, high, p);
            aiColor4D c = source->HasVertexColors(0)
                ? source->mColors[0][j] : aiColor4D(1, 1, 1, 1);
            const aiVector3D uv = hasUV
                ? source->mTextureCoords[uvChannel][j] : aiVector3D{};
            // Assimp flips glTF V. Undo it because WIC returns the top row first.
            vertices.insert(vertices.end(),
                { p.x, p.y, p.z, uv.x, hasUV ? 1.0f - uv.y : (stream ? -1.0f : 0.0f), c.r, c.g, c.b });
            if (useSurfaceNormals) {
                const auto& n = source->mNormals[j];
                vertices.insert(vertices.end(), { n.x, n.y, n.z });
            }
        }
        mesh.bounds = {(low + high) * 0.5f, (high - low) * 0.5f};
        // Use a common height response for bark and leaves authored on the same tree.
        if (mesh.tree) {
            mesh.windBend = {0.0f, 0.10f, 0.23f};
        } else if (wildflower || fieldSapling || name.find("Woodland | ") == 0 ||
            name.find("Detail foliage | supplied ") == 0) {
            mesh.windBend = {low.y, 1.0f / std::max(0.25f, high.y - low.y), wildflower ? 0.055f : 0.12f};
        }

        std::vector<unsigned int> indices;
        indices.reserve(source->mNumFaces * 3);
        for (unsigned j = 0; j < source->mNumFaces; ++j) {
            const aiFace& face = source->mFaces[j];
            if (face.mNumIndices == 3) {
                indices.insert(indices.end(),
                    face.mIndices, face.mIndices + 3);
            }
        }

        if (stream) mesh.waterPoints.assign(source->mVertices, source->mVertices + source->mNumVertices);
        if (transforms.empty() && !mesh.tree && !source->HasBones()) {
            mesh.floorType = floorMaterial(name);
            if (mesh.floorType != StepSurface::Unknown) {
                for (std::size_t j = 0; j < indices.size(); j += 3) {
                    const auto& a = source->mVertices[indices[j]];
                    const auto& b = source->mVertices[indices[j+1]];
                    const auto& c = source->mVertices[indices[j+2]];
                    // Skip vertical walls and tiny trim in the upright building prototypes.
                    if (std::abs((b.x-a.x)*(c.z-a.z) - (c.x-a.x)*(b.z-a.z)) > .025f)
                        mesh.floorFaces.push_back({a,b,c});
                }
            }
        }
        mesh.flames = FlameSprite::extract(*source, name, low, high, indices);
        if (indices.empty()) continue;
        if (mesh.surface.mode == PaintedGround) tileGround(*source, indices, mesh);
        if (!transforms.empty() && source->HasBones() && scene->HasAnimations()) {
            auto skin = std::make_unique<SkeletalAnimation>();
            if (skin->load(*scene, i)) mesh.skin = std::move(skin);
            else std::fprintf(stderr, "Unsupported skeleton on %s\n", source->mName.C_Str());
        }

        glGenVertexArrays(1, &mesh.vao);
        glBindVertexArray(mesh.vao);
        glGenBuffers(1, &mesh.vbo);
        glBindBuffer(GL_ARRAY_BUFFER, mesh.vbo);
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(float),
            vertices.data(), GL_STATIC_DRAW);

        const GLsizei stride = components * sizeof(float);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, nullptr);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride,
            reinterpret_cast<const void*>(3 * sizeof(float)));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, stride,
            reinterpret_cast<const void*>(5 * sizeof(float)));
        glEnableVertexAttribArray(2);
        if (useSurfaceNormals) {
            glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, stride,
                reinterpret_cast<const void*>(8 * sizeof(float)));
            glEnableVertexAttribArray(3);
        }
        if (mesh.skin) {
            const auto weights = SkeletalAnimation::vertexWeights(*source);
            using Binding = SkeletalAnimation::VertexWeights;
            glGenBuffers(1, &mesh.skinBuffer);
            glBindBuffer(GL_ARRAY_BUFFER, mesh.skinBuffer);
            glBufferData(GL_ARRAY_BUFFER, weights.size() * sizeof(Binding), weights.data(), GL_STATIC_DRAW);
            glVertexAttribIPointer(7, 4, GL_UNSIGNED_INT, sizeof(Binding), nullptr);
            glEnableVertexAttribArray(7);
            glVertexAttribPointer(8, 4, GL_FLOAT, GL_FALSE, sizeof(Binding),
                reinterpret_cast<const void*>(offsetof(Binding, weights)));
            glEnableVertexAttribArray(8);
        }

        mesh.indexCount = static_cast<GLsizei>(indices.size());
        // Each canopy spray has three curved quads. Join the root to the tip
        // for distant batches, reusing the same vertices, UVs and instance buffer.
        if (meshName.find("Canopy leaves") == 0 && indices.size() % 18 == 0 &&
            source->HasTextureCoords(0)) {
            const auto full = indices.size();
            for (std::size_t j = 0; j < full; j += 18) {
                const unsigned a = indices[j], b = indices[j+1], c = indices[j+14], d = indices[j+17];
                const auto* uv = source->mTextureCoords[0];
                if (std::abs(uv[a].y - uv[d].y) < 0.99f || std::abs(uv[b].y - uv[c].y) < 0.99f ||
                    std::abs(uv[a].x - uv[d].x) > .01f || std::abs(uv[b].x - uv[c].x) > .01f) {
                    indices.resize(full);
                    break;
                }
                indices.insert(indices.end(), {a, b, c, a, c, d});
            }
            mesh.distantCount = static_cast<GLsizei>(indices.size() - full);
        }
        glGenBuffers(1, &mesh.ebo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh.ebo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,
            indices.size() * sizeof(unsigned int),
            indices.data(), GL_STATIC_DRAW);
    }

    // Copy the placement data before the local importer releases its scene.
    if (packed) {
        for (const auto& placement : *packed) {
            const auto& node = *prototypes[placement.prototype];
            for (unsigned i = 0; i < node.mNumMeshes; ++i) {
                const unsigned meshIndex = meshOffset + node.mMeshes[i];
                const auto& model = placement.transform;
                for (const auto& f : meshes[meshIndex].flames) flames.add(f, model);
                if (!meshes[meshIndex].indexCount && meshes[meshIndex].groundTiles.empty()) continue;
                placements.push_back({meshIndex, model, model, transformBounds(meshes[meshIndex].bounds, model)});
            }
        }
        // Woodland placements are consumed immediately and removed by loadWoodland.
        if (transforms.empty()) indexMap();
        ++staticShadowRevision;
        return placements.size() > firstPlacement;
    }
    if (!transforms.empty()) {
        for (const auto& transform : transforms) {
            const auto first = animatedPlacements.size();
            // Assimp splits the body, uniform and equipment by material. All parts
            // of this actor must sample the same instant on the skeleton.
            const double phase = std::fmod(first * 1.618, 8.0);
            collectNodes(scene->mRootNode, transform, meshOffset, phase);
            if (actors) actors->push_back({first, animatedPlacements.size() - first,
                aiMatrix4x4(transform).Inverse()});
        }
        return placements.size() > firstPlacement || animatedPlacements.size() > firstAnimated;
    }
    collectNodes(scene->mRootNode, aiMatrix4x4{}, meshOffset, 0.0);
    replaceLegacyHaystacks();
    if (shaderProgram) {
        std::array<float, 8> anchors{};
        GLsizei count = 0;
        for (const auto& rotor : millRotors) {
            if (!rotor.water || count == static_cast<GLsizei>(anchors.size() / 2)) continue;
            const auto& axle = placements[rotor.placement].closedTransform;
            // Assimp splits a wheel into one mesh per material.
            bool alreadyAdded = false;
            for (GLsizei i = 0; i < count; ++i) {
                if (anchors[2 * i] == axle.a4 && anchors[2 * i + 1] == axle.c4) {
                    alreadyAdded = true;
                    break;
                }
            }
            if (alreadyAdded) continue;
            anchors[2 * count] = axle.a4;
            anchors[2 * count + 1] = axle.c4;
            ++count;
        }
        glProgramUniform1i(shaderProgram, glGetUniformLocation(shaderProgram, "uStreamWheelCount"), count);
        glProgramUniform2fv(shaderProgram, glGetUniformLocation(shaderProgram, "uStreamWheels[0]"), count, anchors.data());
    }
    indexMap();
    if (progress && !progress(scene->mNumMeshes, scene->mNumMeshes)) return false;
    std::printf("Map loaded: %zu meshes, %zu placements\n",
        meshes.size(), placements.size());
    std::printf("Map textures: %zu GPU textures, %zu UV-textured meshes, %zu fallback meshes\n",
        textures.size(), authoredMeshes, fallbackMeshes);
    return placements.size() > firstPlacement;
}

bool MapPreview::hasDoor(const std::string& nodeName) const
{
    return doorPlacements.find(nodeName) != doorPlacements.end();
}

std::size_t MapPreview::shadowRevision(bool includeDoors) const
{ return staticShadowRevision + (includeDoors ? doorShadowRevision : 0); }

void MapPreview::animate(double elapsedSeconds)
{
    for (auto& instance : animatedPlacements) {
        if (!instance.active || instance.frozen) continue;
        meshes[instance.model.meshIndex].skin->pose(elapsedSeconds + instance.phase, instance.palette,
            instance.walkSeconds, instance.walkBlend, instance.action);
    }
    for (const auto& rotor : millRotors) {
        auto& placement = placements[rotor.placement];
        const float angle = static_cast<float>(std::fmod(elapsedSeconds * (rotor.water ? 0.78 : 0.49), 6.2831853));
        // The exported rotor objects already have their origins on their axles.
        aiMatrix4x4 turn;
        if (rotor.water) aiMatrix4x4::RotationX(-angle, turn);
        else aiMatrix4x4::RotationZ(angle, turn);
        placement.transform = placement.closedTransform * turn;
        placement.bounds = transformBounds(meshes[placement.meshIndex].bounds, placement.transform);
    }
    const float seconds = static_cast<float>(elapsedSeconds);
    for (const auto& boat : mooredBoats) {
        const auto& p = boat.anchor;
        const float heave = std::max(-0.18f, std::min(0.18f, mooringWave(p.x, p.z, seconds) * 0.56f));
        const float slopeX = (mooringWave(p.x + 2.0f, p.z, seconds) - mooringWave(p.x - 2.0f, p.z, seconds)) / 4.0f;
        const float slopeZ = (mooringWave(p.x, p.z + 2.0f, seconds) - mooringWave(p.x, p.z - 2.0f, seconds)) / 4.0f;
        aiMatrix4x4 toWaterline, fromAnchor, tiltX, tiltZ;
        aiMatrix4x4::Translation(p + aiVector3D(0.0f, heave, 0.0f), toWaterline);
        aiMatrix4x4::Translation(-p, fromAnchor);
        aiMatrix4x4::RotationX(std::max(-0.04f, std::min(0.04f, -slopeZ * 0.55f)), tiltX);
        aiMatrix4x4::RotationZ(std::max(-0.04f, std::min(0.04f, slopeX * 0.55f)), tiltZ);
        const auto motion = toWaterline * tiltZ * tiltX * fromAnchor;
        for (const auto index : boat.parts) {
            auto& part = placements[index];
            part.transform = motion * part.closedTransform;
            part.bounds = transformBounds(meshes[part.meshIndex].bounds, part.transform);
        }
    }
}

void MapPreview::setActorActive(const AnimatedActor& actor, bool active)
{
    if (actor.first > animatedPlacements.size() || actor.count > animatedPlacements.size() - actor.first) return;
    for (std::size_t i = actor.first; i < actor.first + actor.count; ++i) {
        auto& instance = animatedPlacements[i];
        instance.active = active;
        if (!active) instance.ragdollSource.reset();
    }
}

void MapPreview::setActorPose(const AnimatedActor& actor, const aiMatrix4x4& transform,
    double walkSeconds, float walkBlend, const NpcActionPose& action)
{
    if (actor.first > animatedPlacements.size() || actor.count > animatedPlacements.size() - actor.first) return;
    const auto movement = transform * actor.inverseSpawn;
    for (std::size_t i = actor.first; i < actor.first + actor.count; ++i) {
        auto& instance = animatedPlacements[i];
        auto& model = instance.model;
        model.transform = movement * model.closedTransform;
        model.bounds = transformBounds(meshes[model.meshIndex].bounds, model.transform);
        model.bounds.half += aiVector3D(0.25f, 0.15f, 0.25f);
        instance.walkSeconds = walkSeconds;
        instance.walkBlend = walkBlend;
        instance.action = action;
    }
}

void MapPreview::setActorFrozen(const AnimatedActor& actor, bool frozen)
{
    if (actor.first > animatedPlacements.size() || actor.count > animatedPlacements.size() - actor.first) return;
    for (std::size_t i = actor.first; i < actor.first + actor.count; ++i) {
        auto& instance = animatedPlacements[i];
        instance.frozen = frozen;
        if (!frozen) instance.ragdollSource.reset();
    }
}

bool MapPreview::ragdollSegments(const AnimatedActor& actor, RagdollRig::Segments& segments) const
{
    if (actor.first > animatedPlacements.size() || actor.count > animatedPlacements.size() - actor.first)
        return false;
    for (std::size_t i = actor.first; i < actor.first + actor.count; ++i) {
        const auto& instance = animatedPlacements[i];
        const auto& model = instance.model;
        if (meshes[model.meshIndex].skin->ragdollSegments(instance.palette, model.transform, segments))
            return true;
    }
    return false;
}

void MapPreview::beginRagdoll(const AnimatedActor& actor)
{
    if (actor.first > animatedPlacements.size() || actor.count > animatedPlacements.size() - actor.first) return;
    for (std::size_t i = actor.first; i < actor.first + actor.count; ++i) {
        auto& instance = animatedPlacements[i];
        instance.frozen = true;
        instance.ragdollSource = std::make_unique<SkeletalAnimation::Palette>(instance.palette);
    }
}

void MapPreview::applyRagdoll(const AnimatedActor& actor, const RagdollRig::Deltas& deltas,
    const aiVector3D& low, const aiVector3D& high, bool settled)
{
    if (actor.first > animatedPlacements.size() || actor.count > animatedPlacements.size() - actor.first) return;
    for (std::size_t i = actor.first; i < actor.first + actor.count; ++i) {
        auto& instance = animatedPlacements[i];
        if (!instance.ragdollSource) continue;
        auto& model = instance.model;
        meshes[model.meshIndex].skin->applyRagdoll(*instance.ragdollSource, instance.palette, model.transform, deltas, instance.action.weaponDraw);
        model.bounds = {(low + high) * 0.5f, (high - low) * 0.5f + aiVector3D(0.6f, 0.35f, 0.6f)};
        if (settled) instance.ragdollSource.reset();
    }
}

std::size_t MapPreview::animatedCount() const
{
    return std::count_if(animatedPlacements.begin(), animatedPlacements.end(),
        [](const auto& instance) { return instance.active; });
}

void MapPreview::setDoorAngle(const std::string& nodeName, const aiVector3D& hinge, float angle)
{
    aiMatrix4x4 toHinge, rotation, fromHinge;

    aiMatrix4x4::Translation(hinge, toHinge);
    aiMatrix4x4::RotationY(angle, rotation);
    aiMatrix4x4::Translation(
        aiVector3D(-hinge.x, -hinge.y, -hinge.z), fromHinge
    );

    const aiMatrix4x4 swing = toHinge * rotation * fromHinge;

    const auto door = doorPlacements.find(nodeName);
    if (door == doorPlacements.end()) return;
    ++doorShadowRevision;
    for (std::size_t index : door->second) {
        auto& placement = placements[index];
        placement.transform = swing * placement.closedTransform;
        placement.bounds = transformBounds(meshes[placement.meshIndex].bounds, placement.transform);
    }
}

GLuint MapPreview::groundPaint(float (&region)[4]) const
{
    const Placement* terrain = nullptr;
    float area = 0.0f;
    for (const Placement& placement : placements) {
        const Mesh& mesh = meshes[placement.meshIndex];
        if (mesh.surface.mode != PaintedGround || !mesh.indexCount) continue;
        const auto& b = placement.bounds;
        if (b.half.x * b.half.z <= area) continue;
        area = b.half.x * b.half.z;
        terrain = &placement;
    }
    if (!terrain) return 0;
    const auto& b = terrain->bounds;
    region[0] = b.centre.x - b.half.x;
    region[1] = b.centre.z - b.half.z;
    region[2] = 1.0f / (2.0f * b.half.x);
    region[3] = 1.0f / (2.0f * b.half.z);
    return meshes[terrain->meshIndex].surface.texture;
}

void MapPreview::drawShadows(GLint modelLocation, const aiMatrix4x4& lightClip, bool includeDoors) const
{
    glActiveTexture(GL_TEXTURE0);
    GLuint leafTexture = 0;
    glUniform1i(mapModeLocation, ColourOnly);
    const auto drawCaster = [&](const Placement& placement) {
        if (placement.hidden) return;
        if (terrainLod.ready() && &placement == &placements[terrainPlacement]) return;
        if (placement.moored) return;
        if (!includeDoors && placement.doorLeaf) return;
        const Mesh& mesh = meshes[placement.meshIndex];
        if (!mesh.indexCount || !mesh.castsShadow || !intersectsLightBox(placement.bounds, lightClip)) return;

        const GLuint cutout = mesh.surface.mode == TreeLeaves ? mesh.surface.texture : 0;
        if (cutout != leafTexture) {
            glUniform1i(mapModeLocation, cutout ? TreeLeaves : ColourOnly);
            if (cutout) glBindTexture(GL_TEXTURE_2D, cutout);
            leafTexture = cutout;
        }
        uploadModel(modelLocation, placement.transform);
        glBindVertexArray(mesh.vao);
        if (mesh.groundTiles.empty()) {
            glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, nullptr);
        } else {
            const auto localClip = lightClip * placement.transform;
            for (const GroundTile& tile : mesh.groundTiles) {
                if (!intersectsLightBox(tile.bounds, localClip)) continue;
                glDrawElements(GL_TRIANGLES, tile.indexCount, GL_UNSIGNED_INT,
                    reinterpret_cast<const void*>(tile.firstIndex * sizeof(unsigned)));
            }
        }
    };
    if (terrainLod.ready()) {
        const float width = std::sqrt(lightClip.a1 * lightClip.a1 + lightClip.a2 * lightClip.a2 + lightClip.a3 * lightClip.a3);
        terrainLod.draw([&](const aiVector3D& centre, const aiVector3D& half) {
            return intersectsLightBox({centre, half}, lightClip);
        }, {}, width < 1.0f / 200.0f ? 2 : 1);
    }
    visitPlacements([&](const Bounds& b) { return intersectsLightBox(b, lightClip); }, drawCaster);
    glUniform1i(mapModeLocation, ColourOnly);
    glActiveTexture(GL_TEXTURE1); // ShadowMap binds the finished depth image here.
    if (!woodlandBatches.empty()) {
        glUniform1i(woodlandLocation, 1);
        for (const auto& batch : woodlandBatches) {
            if (intersectsLightBox(batch.bounds, lightClip)) drawWoodlandBatch(batch);
        }
        glUniform1i(woodlandLocation, 0);
    }
}

bool MapPreview::hasAnimatedShadows(const aiMatrix4x4& lightClip) const
{
    for (const auto& boat : mooredBoats) {
        for (const auto index : boat.parts) {
            const auto& part = placements[index];
            if (meshes[part.meshIndex].castsShadow && intersectsLightBox(part.bounds, lightClip)) return true;
        }
    }
    return std::any_of(animatedPlacements.begin(), animatedPlacements.end(), [&](const auto& instance) {
        const auto& model = instance.model;
        return instance.active && meshes[model.meshIndex].castsShadow && intersectsLightBox(model.bounds, lightClip);
    });
}

void MapPreview::drawAnimatedShadows(GLint modelLocation, const aiMatrix4x4& lightClip) const
{
    for (const auto& boat : mooredBoats) {
        for (const auto index : boat.parts) {
            const auto& part = placements[index];
            const auto& mesh = meshes[part.meshIndex];
            if (!mesh.indexCount || !mesh.castsShadow || !intersectsLightBox(part.bounds, lightClip)) continue;
            uploadModel(modelLocation, part.transform);
            glBindVertexArray(mesh.vao);
            glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, nullptr);
        }
    }
    glUniform1i(skinnedLocation, 1);
    for (const auto& instance : animatedPlacements) {
        if (!instance.active) continue;
        const auto& model = instance.model;
        const Mesh& mesh = meshes[model.meshIndex];
        if (!mesh.castsShadow || !intersectsLightBox(model.bounds, lightClip)) continue;
        uploadPose(instance, mesh);
        uploadModel(modelLocation, model.transform);
        glBindVertexArray(mesh.vao);
        glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, nullptr);
    }
    glUniform1i(skinnedLocation, 0);
}

void MapPreview::draw(GLint modelLocation, GLint tintLocation, GLint textureModeLocation,
    const aiVector3D& eye, float yaw, float pitch, float aspect, int width, int height, float sceneryDistance)
{
    glActiveTexture(GL_TEXTURE0 + waterDepthUnit);
    glBindTexture(GL_TEXTURE_2D, waterDepthTexture);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUniform1i(textureModeLocation, ColourOnly);
    glUniform3f(windBendLocation, 0.0f, 0.0f, 0.0f);
    Surface boundSurface;
    aiVector3D boundWind;
    const bool forestLod = forestCard.indexCount != 0 && !forestGroups.empty();
    const float treeDistance = std::max(175.0f, std::min(330.0f, sceneryDistance * 0.25f));
    const auto meshDistance = [&](const Mesh& mesh) {
        if (mesh.detailDrawDistance > 0.0f) return std::min(mesh.detailDrawDistance, sceneryDistance);
        return forestLod && mesh.tree ? treeDistance : sceneryDistance;
    };

    const aiVector3D heading(std::sin(yaw), 0, -std::cos(yaw));
    const aiVector3D right(std::cos(yaw), 0, std::sin(yaw));
    const aiVector3D up = heading * std::sin(pitch) + aiVector3D(0, std::cos(pitch), 0);
    const aiVector3D forward = heading * std::cos(pitch) - aiVector3D(0, std::sin(pitch), 0);
    const float vertical = viewSlope;
    const float horizontal = vertical * aspect;
    const auto visible = [&](const Bounds& bounds, float distance = 0.0f) {
        const auto delta = bounds.centre - eye;
        const float radius = bounds.half.Length();
        const float depth = delta * forward;
        const float reach = distance + radius;
        return (distance == 0.0f || delta.SquareLength() <= reach * reach) && depth + radius >= 0.5f &&
            std::abs(delta * right) <= depth * horizontal + radius * (1.0f + horizontal) &&
            std::abs(delta * up) <= depth * vertical + radius * (1.0f + vertical);
    };
    const auto bindWind = [&](const Mesh& mesh) {
        if (mesh.windBend == boundWind) return;
        boundWind = mesh.windBend;
        glUniform3f(windBendLocation, boundWind.x, boundWind.y, boundWind.z);
    };
    const auto bindMaterial = [&](const Mesh& mesh) {
        if (boundSurface.texture != mesh.surface.texture) {
            glBindTexture(GL_TEXTURE_2D, mesh.surface.texture);
        }
        if (boundSurface.mode != mesh.surface.mode) {
            glUniform1i(textureModeLocation, mesh.surface.mode);
        }
        boundSurface = mesh.surface;
        glUniform3f(tintLocation, mesh.tint.r, mesh.tint.g, mesh.tint.b);
        bindWind(mesh);
    };
    const auto drawPlacement = [&](const Placement& placement, const Mesh& mesh) {
        bindMaterial(mesh);
        uploadModel(modelLocation, placement.transform);
        glBindVertexArray(mesh.vao);
        if (mesh.groundTiles.empty()) {
            if (placement.highlighted) glUniform1i(highlightLocation,1);
            glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, nullptr);
            if (placement.highlighted) glUniform1i(highlightLocation,0);
            return;
        }
        for (const auto& tile : mesh.groundTiles) {
            if (!visible(transformBounds(tile.bounds, placement.transform))) continue;
            glDrawElements(GL_TRIANGLES, tile.indexCount, GL_UNSIGNED_INT,
                reinterpret_cast<const void*>(tile.firstIndex * sizeof(unsigned)));
        }
    };
    visibleWindows.clear();
    const auto deferWindow = [&](const Placement& placement, const Mesh& mesh) {
        if (mesh.surface.mode != WindowGlass) return false;
        visibleWindows.push_back(&placement - placements.data());
        return true;
    };
    const auto drawVisible = [&](const Placement& placement) {
        if (placement.hidden) return;
        if (terrainLod.ready() && &placement == &placements[terrainPlacement]) return;
        const Mesh& mesh = meshes[placement.meshIndex];
        const auto mode = mesh.surface.mode;
        const bool landscape = mode == PaintedGround || mode == Ocean || mode == Stream;
        if (mesh.indexCount && visible(placement.bounds, landscape ? 0.0f : meshDistance(mesh))
            && !deferWindow(placement, mesh))
            drawPlacement(placement, mesh);
    };
    const auto batchVisible = [&](const Placement& placement) {
        if (placement.hidden) return;
        const auto& mesh = meshes[placement.meshIndex];
        if (!mesh.indexCount || !visible(placement.bounds, meshDistance(mesh))) return;
        if (deferWindow(placement, mesh)) return;
        if (placement.highlighted) { drawPlacement(placement,mesh); return; }
        auto& batch = visibleByMesh[placement.meshIndex];
        if (batch.empty()) activeMeshes.push_back(placement.meshIndex);
        batch.push_back(instanceRows(placement.transform));
    };
    const auto flushBatches = [&] {
        if (activeMeshes.empty()) return;
        frameMatrices.clear();
        for (const auto m : activeMeshes) {
            const auto& batch = visibleByMesh[m];
            frameMatrices.insert(frameMatrices.end(), batch.begin(), batch.end());
        }
        glBindBuffer(GL_ARRAY_BUFFER, mapInstanceBuffer);
        glBufferData(GL_ARRAY_BUFFER, frameMatrices.size() * sizeof(WoodlandMatrix),
            frameMatrices.data(), GL_STREAM_DRAW);
        glUniform1i(mapInstanceLocation, 1);
        std::size_t first = 0;
        for (const auto m : activeMeshes) {
            auto& batch = visibleByMesh[m];
            bindMaterial(meshes[m]);
            drawInstances(meshes[m], mapInstanceBuffer, first, static_cast<GLsizei>(batch.size()));
            for (GLuint attribute = 9; attribute < 12; ++attribute) glDisableVertexAttribArray(attribute);
            first += batch.size();
            batch.clear();
        }
        glUniform1i(mapInstanceLocation, 0);
        activeMeshes.clear();
    };

    // Occlusion is valid only for the same pixel projection and static depth.
    // Skip the query pass while moving and keep using frustum culling.
    const bool sameView = eye == queryView.eye && yaw == queryView.yaw && pitch == queryView.pitch &&
        viewSlope==queryView.slope && sceneryDistance == queryView.distance && width == queryView.width && height == queryView.height;
    if (!sameView) {
        queryView = {eye, yaw, pitch, sceneryDistance, width, height,viewSlope};
        ++viewRevision;
    }
    const bool queryEnabled = sameView && viewRevision != 0 && width > 0 && height > 0 &&
        queryPassLocation >= 0 && queryVao;
    if (terrainLod.ready()) {
        bindMaterial(meshes[placements[terrainPlacement].meshIndex]);
        terrainLod.draw([&](const aiVector3D& centre, const aiVector3D& half) {
            return visible({centre, half});
        }, eye);
    }
    for (const auto i : loosePlacements) drawVisible(placements[i]);
    std::vector<std::size_t> cellsToQuery;
    std::vector<std::size_t> distantCells;
    for (std::size_t i = 0; i < mapCells.size(); ++i) {
        auto& cell = mapCells[i];
        if (!visible(cell.bounds, sceneryDistance)) continue;
        const auto delta = cell.bounds.centre - eye;
        // Nearby cells supply occluders and may intersect the near clip plane.
        if (!queryEnabled || delta * forward < 100.0f + cell.bounds.half.Length()) {
            for (const auto index : cell.indices) batchVisible(placements[index]);
            continue;
        }
        if (cell.pendingView) {
            GLuint available = GL_FALSE;
            glGetQueryObjectuiv(cellQueries[i], GL_QUERY_RESULT_AVAILABLE, &available);
            if (available) {
                if (cell.pendingView == viewRevision) {
                    GLuint samples = GL_FALSE;
                    glGetQueryObjectuiv(cellQueries[i], GL_QUERY_RESULT, &samples);
                    cell.resultView = viewRevision;
                    cell.occluded = samples == GL_FALSE;
                }
                cell.pendingView = 0;
            }
        }
        if (!cell.pendingView && cell.resultView != viewRevision) cellsToQuery.push_back(i);
        if (cell.resultView != viewRevision || !cell.occluded) distantCells.push_back(i);
    }
    if (!cellsToQuery.empty()) {
        flushBatches(); // Build opaque near depth before testing distant cells.
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glDepthMask(GL_FALSE);
        glUniform1i(queryPassLocation, 1);
        glBindVertexArray(queryVao);
        for (const auto i : cellsToQuery) {
            const auto& b = mapCells[i].bounds;
            glUniform3fv(cellCentreLocation, 1, &b.centre.x);
            // Pad to absorb rounding differences between bounds and vertex transforms.
            glUniform3f(cellHalfLocation, b.half.x + 0.1f, b.half.y + 0.1f, b.half.z + 0.1f);
            glBeginQuery(GL_ANY_SAMPLES_PASSED, cellQueries[i]);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 14);
            glEndQuery(GL_ANY_SAMPLES_PASSED);
            mapCells[i].pendingView = viewRevision;
        }
        glUniform1i(queryPassLocation, 0);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(GL_TRUE);
    }
    for (const auto i : distantCells)
        for (const auto index : mapCells[i].indices) batchVisible(placements[index]);
    // Moving geometry cannot contribute depth to a cached occlusion result.
    for (const auto i : movingPlacements) batchVisible(placements[i]);
    flushBatches();
    for (auto i = indexedPlacements; i < placements.size(); ++i) drawVisible(placements[i]);
    if (!animatedPlacements.empty()) {
        glUniform1i(skinnedLocation, 1);
        for (const auto& instance : animatedPlacements) {
            if (!instance.active) continue;
            const auto& bounds = instance.model.bounds;
            // Poses can extend beyond the rest mesh bounds. Let the GPU clip close actors.
            const float closeRange = bounds.half.Length() + 2.0f;
            if ((bounds.centre - eye).SquareLength() > closeRange * closeRange &&
                !visible(bounds, sceneryDistance)) continue;
            const Mesh& mesh = meshes[instance.model.meshIndex];
            uploadPose(instance, mesh);
            drawPlacement(instance.model, mesh);
        }
        glUniform1i(skinnedLocation, 0);
    }
    if (!woodlandBatches.empty()) {
        glUniform1i(woodlandLocation, 1);
        glUniform1i(textureModeLocation, ColourOnly);
        boundSurface.mode = ColourOnly;
        glUniform3f(tintLocation, 1.0f, 1.0f, 1.0f);
        frameMatrices.clear();
        for (const auto& batch : woodlandBatches) {
            const auto& mesh = meshes[batch.meshIndex];
            const float limit = mesh.woodlandDrawDistance;
            const float canopyDistance = forestLod ? treeDistance : sceneryDistance;
            const float drawDistance = limit > 0.0f ? std::min(limit, canopyDistance) : canopyDistance;
            if (!visible(batch.bounds, drawDistance)) continue;
            const auto delta = eye - batch.bounds.centre;
            const float switchDistance = 80.0f + 6.0f * float((batch.firstMatrix / 7) % 3);
            const float horizontalSquared = delta.x * delta.x + delta.z * delta.z;
            if (bushCard.indexCount && mesh.bushVariant >= 0 &&
                horizontalSquared > switchDistance * switchDistance &&
                delta.y * delta.y < horizontalSquared) {
                for (std::size_t i = batch.firstBush; i < batch.firstBush + batch.count; ++i) {
                    const auto& b = bushBounds[i];
                    if (!visible(b, drawDistance)) continue;
                    aiMatrix4x4 card;
                    card.a1 = 2.0f * std::max(b.half.x, b.half.z) / 0.88f;
                    card.b2 = 2.0f * b.half.y / 0.88f;
                    card.c3 = static_cast<float>(mesh.bushVariant);
                    card.a4 = b.centre.x;
                    card.b4 = b.centre.y - b.half.y - 0.06f * card.b2;
                    card.c4 = b.centre.z;
                    frameMatrices.push_back(instanceRows(card));
                }
                continue;
            }
            bindWind(mesh);
            const float farStart = 160.0f + 8.0f * float(batch.firstMatrix % 4);
            drawInstances(mesh, woodlandBuffer, batch.firstMatrix, batch.count,
                mesh.distantCount && horizontalSquared > farStart * farStart);
        }
        glUniform1i(woodlandLocation, 0);
        if (!frameMatrices.empty()) {
            glBindBuffer(GL_ARRAY_BUFFER, mapInstanceBuffer);
            glBufferData(GL_ARRAY_BUFFER, frameMatrices.size() * sizeof(WoodlandMatrix),
                frameMatrices.data(), GL_STREAM_DRAW);
            bindMaterial(bushCard);
            glUniform1i(mapInstanceLocation, 1);
            drawInstances(bushCard, mapInstanceBuffer, 0, static_cast<GLsizei>(frameMatrices.size()));
            glUniform1i(mapInstanceLocation, 0);
        }
    }
    if (forestLod) {
        frameMatrices.clear();
        for (const auto& group : forestGroups) {
            if ((group.centre - eye).SquareLength() < treeDistance * treeDistance
                || !visible(group, sceneryDistance)) continue;
            auto card = aiMatrix4x4();
            card.a1 = std::max(12.0f, 2.4f * std::max(group.half.x, group.half.z));
            card.b2 = std::max(8.0f, group.half.y * 2.15f);
            card.a4 = group.centre.x;
            card.b4 = group.centre.y - group.half.y;
            card.c4 = group.centre.z;
            frameMatrices.push_back(instanceRows(card));
        }
        if (!frameMatrices.empty()) {
            glBindBuffer(GL_ARRAY_BUFFER, mapInstanceBuffer);
            glBufferData(GL_ARRAY_BUFFER, frameMatrices.size() * sizeof(WoodlandMatrix),
                frameMatrices.data(), GL_STREAM_DRAW);
            bindMaterial(forestCard);
            glUniform1i(mapInstanceLocation, 1);
            drawInstances(forestCard, mapInstanceBuffer, 0, static_cast<GLsizei>(frameMatrices.size()));
            glUniform1i(mapInstanceLocation, 0);
        }
    }
    // Most of the ocean quad is buried under land. Let opaque scenery fill
    // the depth buffer first so those pixels do not need the water shader.
    for (auto i : waterPlacements) drawVisible(placements[i]);
    glUniform1i(textureModeLocation, ColourOnly);
    glUniform3f(windBendLocation, 0.0f, 0.0f, 0.0f);
}

void MapPreview::drawWindows(GLint modelLocation, GLint textureModeLocation, const aiVector3D& eye)
{
    if (visibleWindows.empty()) return;
    std::sort(visibleWindows.begin(), visibleWindows.end(), [&](std::size_t a, std::size_t b) {
        return (placements[a].bounds.centre - eye).SquareLength() >
               (placements[b].bounds.centre - eye).SquareLength();
    });
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glUniform1i(textureModeLocation, WindowGlass);
    for (auto i : visibleWindows) {
        const auto& placement = placements[i];
        const auto& mesh = meshes[placement.meshIndex];
        uploadModel(modelLocation, placement.transform);
        glBindVertexArray(mesh.vao);
        glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, nullptr);
    }
    glUniform1i(textureModeLocation, ColourOnly);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void MapPreview::release()
{
    flames.release();
    terrainLod.release();
    terrainPlacement = static_cast<std::size_t>(-1);
    glDeleteVertexArrays(1, &forestCard.vao);
    glDeleteBuffers(1, &forestCard.vbo);
    glDeleteBuffers(1, &forestCard.ebo);
    glDeleteVertexArrays(1, &bushCard.vao);
    glDeleteBuffers(1, &bushCard.vbo);
    glDeleteBuffers(1, &bushCard.ebo);
    glDeleteTextures(1, &waterDepthTexture);
    waterDepthTexture = 0;
    for (const Mesh& mesh : meshes) {
        glDeleteVertexArrays(1, &mesh.vao);
        glDeleteBuffers(1, &mesh.vbo);
        glDeleteBuffers(1, &mesh.ebo);
        if (mesh.skinBuffer) glDeleteBuffers(1, &mesh.skinBuffer);
    }
    glDeleteTextures(static_cast<GLsizei>(textures.size()), textures.data());
    if (woodlandBuffer) glDeleteBuffers(1, &woodlandBuffer);
    glDeleteBuffers(1, &mapInstanceBuffer);
    glDeleteQueries(static_cast<GLsizei>(cellQueries.size()), cellQueries.data());
    glDeleteVertexArrays(1, &queryVao);
    textures.clear();
    modelImages.uploaded.clear();
    needsHeightmap = false;
}

// Reuse the renderer's spatial index. Only test surfaces near the feet, and only
// on a footfall. The same prototype triangles serve all instances of a house.
StepSurface MapPreview::floorAt(const aiVector3D& feet) const
{
    float closest = .23f;
    StepSurface surface = StepSurface::Unknown;
    bool covered = false;
    const auto inspect = [&](std::size_t index) {
        const auto& part = placements[index];
        const auto& mesh = meshes[part.meshIndex];
        if (mesh.floorFaces.empty() || part.hidden || part.replaced) return;
        const auto delta = feet - part.bounds.centre;
        const auto half = part.bounds.half;
        if (std::abs(delta.x) > half.x || std::abs(delta.z) > half.z ||
            delta.y > half.y + closest || delta.y < -half.y - 6.f) return;
        for (const auto& face : mesh.floorFaces) {
            const auto a = part.transform * face[0];
            const auto b = part.transform * face[1] - a;
            const auto c = part.transform * face[2] - a;
            const auto offset = feet - a;
            const float det = b.x * c.z - b.z * c.x;
            if (std::abs(det) < .001f) continue;
            const float u = (offset.x * c.z - offset.z * c.x) / det;
            const float v = (offset.z * b.x - offset.x * b.z) / det;
            if (u < 0.f || v < 0.f || u + v > 1.f) continue;
            const float height = u * b.y + v * c.y - offset.y;
            if (height > 1.8f && height < 6.f) covered = true;
            if (std::abs(height) < closest) {
                closest = std::abs(height);
                surface = mesh.floorType;
            }
        }
    };
    const int x = int(std::floor(feet.x / 64.f)), z = int(std::floor(feet.z / 64.f));
    for (int i = x - 1; i <= x + 1; ++i)
        for (int j = z - 1; j <= z + 1; ++j) {
            const auto cell = mapCellIndices.find({i,j});
            if (cell != mapCellIndices.end())
                for (auto index : mapCells[cell->second].indices) inspect(index);
        }
    for (auto index : loosePlacements) inspect(index);
    if (covered && surface != StepSurface::Wood) return StepSurface::Indoor;
    return surface;
}

float MapPreview::waterSound(const aiVector3D& feet, bool sea) const
{
    const float radius = sea ? 48.f : 17.f;
    float best = radius * radius;
    for (const auto& point : sea ? shoreline : streamPoints)
        best = std::min(best, (feet - point).SquareLength());
    return soundProximity(std::sqrt(best), radius);
}

void MapPreview::indexMap()
{
    // Streaming adds placements to existing cells without rebuilding their indices.
    constexpr float cellSize = 64.0f;
    for (std::size_t i = indexedPlacements; i < placements.size(); ++i) {
        if (placements[i].replaced) continue;
        const auto mode = meshes[placements[i].meshIndex].surface.mode;
        if (mode == Ocean || mode == Stream) {
            if (mode == Stream)
                for (const auto& point : meshes[placements[i].meshIndex].waterPoints)
                    streamPoints.push_back(placements[i].transform * point);
            waterPlacements.push_back(i);
            continue;
        }
        const auto& b = placements[i].bounds;
        if (placements[i].doorLeaf || placements[i].rotating || placements[i].moored) {
            movingPlacements.push_back(i);
            continue;
        }
        if (std::max(b.half.x, b.half.z) > cellSize) {
            loosePlacements.push_back(i);
            continue;
        }
        const auto key = std::make_pair(int(std::floor(b.centre.x / cellSize)),
            int(std::floor(b.centre.z / cellSize)));
        const auto item = mapCellIndices.emplace(key, mapCells.size());
        if (item.second) {
            mapCells.push_back({b, {i}});
        } else {
            auto& cell = mapCells[item.first->second];
            auto low = cell.bounds.centre - cell.bounds.half;
            auto high = cell.bounds.centre + cell.bounds.half;
            includePoint(low, high, b.centre - b.half);
            includePoint(low, high, b.centre + b.half);
            cell.bounds = {(low + high) * .5f, (high - low) * .5f};
            cell.indices.push_back(i);
        }
    }
    if (indexedPlacements != placements.size()) ++viewRevision;
    indexedPlacements = placements.size();
    visibleByMesh.resize(meshes.size());
    if (!mapInstanceBuffer) glGenBuffers(1, &mapInstanceBuffer);
    const auto oldQueries = cellQueries.size();
    cellQueries.resize(mapCells.size());
    if (cellQueries.size() > oldQueries)
        glGenQueries(static_cast<GLsizei>(cellQueries.size() - oldQueries), cellQueries.data() + oldQueries);
    if (!queryVao) glGenVertexArrays(1, &queryVao);
}

void MapPreview::replaceLegacyHaystacks()
{
    // Keep existing exports usable. New exports already contain the detailed meshes.
    const char* models[] = {"assets/objects/Hayrick_Long.glb", "assets/objects/Hayrick_Round.glb"};
    for (std::size_t i = 0; i < legacyHaystacks.size(); ++i) {
        auto& old = legacyHaystacks[i];
        if (old.empty()) continue;
        std::vector<aiMatrix4x4> transforms;
        transforms.reserve(old.size());
        for (const auto index : old) transforms.push_back(placements[index].transform);
        if (loadInstances(models[i], transforms)) {
            for (const auto index : old) placements[index].replaced = true;
            std::printf("Updated %zu farm haystacks from the existing map export\n", old.size());
        }
        old.clear();
    }
}

void MapPreview::drawWoodlandBatch(const WoodlandBatch& batch) const
{
    drawInstances(meshes[batch.meshIndex], woodlandBuffer, batch.firstMatrix, batch.count);
}

void MapPreview::drawInstances(const Mesh& mesh, GLuint buffer, std::size_t first, GLsizei count, bool distant)
{
    glBindVertexArray(mesh.vao);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    for (unsigned row = 0; row < 3; ++row) {
        const auto location = 9 + row;
        const auto offset = first * sizeof(WoodlandMatrix) + row * 4 * sizeof(float);
        glVertexAttribPointer(location, 4, GL_FLOAT, GL_FALSE, sizeof(WoodlandMatrix),
            reinterpret_cast<const void*>(offset));
        glEnableVertexAttribArray(location);
        glVertexAttribDivisor(location, 1);
    }
    const auto offset = distant ? mesh.indexCount * sizeof(unsigned) : 0;
    glDrawElementsInstanced(GL_TRIANGLES, distant ? mesh.distantCount : mesh.indexCount,
        GL_UNSIGNED_INT, reinterpret_cast<const void*>(offset), count);
}

void MapPreview::uploadPose(const AnimatedPlacement& instance, const Mesh& mesh) const
{
    static_assert(sizeof(aiMatrix4x4) == 16 * sizeof(float));
    glUniformMatrix4fv(jointLocation, mesh.skin->jointCount(), GL_TRUE, &instance.palette.front().a1);
}
