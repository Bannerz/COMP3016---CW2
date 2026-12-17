#define GLEW_STATIC

#include <cstdio>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <GL/glew.h>

#include <fstream>
#include <chrono>
#include <future>
#include <memory>
#include <sstream>
#include <string>

#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>

#include <vector>

#include <cmath>

#include <algorithm>

#include <PxPhysicsAPI.h>

#include "MapPreview.h"
#include "WorldStream.h"
#include "PlayerPhysics.h"
#include "PlayerLocomotion.h"
#include "MapDoors.h"
#include "Peasants.h"
#include "GrassRenderer.h"
#include "FieldCrops.h"
#include "SmithyTrail.h"
#include "TerrainRelief.h"
#include "ShadowMap.h"
#include "CloudField.h"
#include "GroundDetail.h"
#include "FireLighting.h"
#include "WebPTexture.h"
#include "LoadingScreen.h"
#include "GameUi.h"
#include "GameAudio.h"
#include "GameSave.h"
#include "CampaignServices.h"
#include "CampaignScene.h"
#include "LookTarget.h"

#include "SmithQuest.h"
#include "CampCombat.h"
#include "BloodSpray.h"
#include "FirstPersonHands.h"
#include "FirstPersonShield.h"
#include "EquipmentQuest.h"

#pragma comment(lib, "opengl32.lib")

// Resolve relative asset paths from the executable, including when launched by another app.
bool useExecutableDirectory()
{
    const char* path = SDL_GetBasePath();
    if (!path) return false;
    const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, nullptr, 0);
    if (length <= 0) return false;
    std::wstring directory(static_cast<std::size_t>(length), L'\0');
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, &directory[0], length) != 0 &&
        SetCurrentDirectoryW(directory.c_str());
}


//read a GLSL file and let the driver compile it. A zero handle signals failure.
GLuint compileShader(GLenum type, const char* path) {
    std::ifstream file(path);
    if (!file) {
        std::fprintf(stderr, "Could not open %s\n", path);
        return 0;
    }

    std::ostringstream buffer;
    buffer << file.rdbuf();
    std::string source = buffer.str();
    const char* text = source.c_str();

    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &text, nullptr);
    glCompileShader(shader);

    GLint compiled = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled == GL_FALSE) {
        char log[2048]{};
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        std::fprintf(stderr, "%s failed to compile: \n%s\n", path, log);
        glDeleteShader(shader);
        return 0;
    }

    std::printf("Cmpiled %s\n", path);
    return shader;
}

// Load the sword preview image from WebP and upload it to the GPU.
GLuint loadTexture(const char* path)
{
    int width = 0, height = 0;
    return WebPTextures::load(path, width, height);
}

static const char* runWorld(SDL_Window* window, UiCanvas& uiCanvas, GameUi& ui, GameAudio& audio,
    const std::string& savePath, const GameSave* saved);

int main(int argc, char* argv[])
{
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    if (!useExecutableDirectory()) {
        std::fprintf(stderr, "Could not open the executable folder to find game assets.\n");
        SDL_Quit();
        return 1;
    }

    //SDL uses these attributes when it creates the context and its depth buffer.
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);

    SDL_Window* window = SDL_CreateWindow(
        "Battle for Plymouth", 960, 540,
        SDL_WINDOW_HIDDEN | SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY
    );
    if (!window) {
        std::fprintf(stderr, "Window creation failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    SDL_GLContext context = SDL_GL_CreateContext(window);

    //load OpenGL entry points after SDL has made the context current.
    glewExperimental = GL_TRUE;
    GLenum status = glewInit();

    if (status != GLEW_OK) {
        std::fprintf(stderr, "GLEW failed: %s\n",
            reinterpret_cast<const char*>(glewGetErrorString(status)));
        SDL_GL_DestroyContext(context);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    std::puts("GLEW ready");

    UiCanvas uiCanvas;
    if (!uiCanvas.create()) {
        SDL_GL_DestroyContext(context);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    GameAudio audio;
    GameUi ui(window, uiCanvas, audio);
    ui.showWindow();
    ui.startupSplash();
    if (!ui.wantsQuit()) {
        ui.create();
        audio.update(true);
        audio.start();
    }
    const auto savePath = GameSave::slotPath();
    GameSave saved;
    ui.setLoadAvailable(GameSave::read(savePath, saved));
    ui.setCheckpoint(GameSave::read(GameSave::checkpoint(savePath),saved));
    while (!ui.wantsQuit()) {
        if (!ui.startRequested()) {
            SDL_Event event;
            while (!ui.startRequested() && SDL_PollEvent(&event)) ui.handle(event);
            if (ui.wantsQuit()) break;
            if (!ui.startRequested()) {
                ui.draw(0, false);
                SDL_GL_SwapWindow(window);
                SDL_Delay(15);
                continue;
            }
        }
        const auto request=ui.takeStartRequest();
        const bool checkpoint=request==GameUi::StartRequest::Checkpoint;
        const bool resumeFromDisk=checkpoint || request==GameUi::StartRequest::LoadGame;
        if (resumeFromDisk && !GameSave::read(checkpoint ? GameSave::checkpoint(savePath) : savePath,saved)) {
            if (checkpoint) ui.setCheckpoint(false); else ui.setLoadAvailable(false);
            ui.showMenuNotice("Could not read the saved game");
            continue;
        }
        const char* notice = runWorld(window, uiCanvas, ui, audio, savePath, resumeFromDisk ? &saved : nullptr);
        ui.worldClosed();
        ui.showMenuNotice(notice);
        audio.update(true);
    }
    audio.stop();
    ui.release();
    uiCanvas.release();
    SDL_GL_DestroyContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}

static const char* runWorld(SDL_Window* window, UiCanvas& uiCanvas, GameUi& ui, GameAudio& audio,
    const std::string& savePath, const GameSave* saved)
{
    ChurchAudioZone church;
    Footfalls footfalls;
    float soundTimer = 0.f;
    SDL_GL_SetSwapInterval(0);
    LoadingScreen loading(uiCanvas, window);
    if (!loading.update(0.025f, true)) {
        loading.release();
        ui.requestQuit();
        return nullptr;
    }

    GLuint vertexShader = compileShader(GL_VERTEX_SHADER, "assets/shaders/basic.vert");
    GLuint fragmentShader = compileShader(GL_FRAGMENT_SHADER, "assets/shaders/basic.frag");

    //link the compiled stages into a single program that can be bound for drawing.
    GLuint shaderProgram = glCreateProgram();
    glAttachShader(shaderProgram, vertexShader);
    glAttachShader(shaderProgram, fragmentShader);
    glLinkProgram(shaderProgram);
    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);

    GLint linked = GL_FALSE;
    glGetProgramiv(shaderProgram, GL_LINK_STATUS, &linked);

    if (linked == GL_TRUE) {
        std::puts("Shader program linked");
    } else {
        char log[2048]{};
        glGetProgramInfoLog(shaderProgram, sizeof(log), nullptr, log);
        std::fprintf(stderr, "Shader link failed:\n%s\n", log);
    }

    std::printf("OpenGL version: %s\n",
        reinterpret_cast<const char*>(glGetString(GL_VERSION)));

    //look up uniform locations once. Each frame supplies the current values.
    GLint yawLocation = glGetUniformLocation(shaderProgram, "uYaw");
    GLint aspectLocation = glGetUniformLocation(shaderProgram, "uAspect");

    GLint cameraZLocation = glGetUniformLocation(shaderProgram, "uCameraZ");
    GLint heldSwordLocation = glGetUniformLocation(shaderProgram, "uHeldSword");
    float cameraZ = 3.0f;

    //upload the original box geometry before attempting to load the sword.
    const float vertices[] = {
        //rectangle at Z = +0.35
        -0.6f, -0.5f,  0.35f,  // 0: bottom left
         0.6f, -0.5f,  0.35f,  // 1: bottom right
         0.6f,  0.5f,  0.35f,  // 2: top right
        -0.6f,  0.5f,  0.35f,  // 3: top left

        //matching corners at Z = -0.35
        -0.6f, -0.5f, -0.35f,  // 4: bottom left
         0.6f, -0.5f, -0.35f,  // 5: bottom right
         0.6f,  0.5f, -0.35f,  // 6: top right
        -0.6f,  0.5f, -0.35f   // 7: top left
    };

    const unsigned int indices[] = {
        0, 1, 2,   0, 2, 3,  // +Z face, the original rectangle
        5, 4, 7,   5, 7, 6,  // -Z face
        1, 5, 6,   1, 6, 2,  // Right
        4, 0, 3,   4, 3, 7,  // Left
        3, 2, 6,   3, 6, 7,  // Top
        4, 5, 1,   4, 1, 0   // Bottom
    };

    GLuint vao = 0;
    GLuint vbo = 0;

    //the VAO records the vertex layout and the index-buffer binding.
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);

    glGenBuffers(1, &vbo);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);

    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), nullptr);
    glEnableVertexAttribArray(0);

    GLuint ebo = 0;
    glGenBuffers(1, &ebo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);

    glEnable(GL_DEPTH_TEST);

    GLsizei indexCount = 36;  //six box faces, two triangles per face.
    GLuint swordTexture = 0;
    bool swordModelLoaded = false;


    //load the sword once. Assimp owns the scene data during this import.
    Assimp::Importer importer;
    const aiScene* scene = importer.ReadFile(
        "assets/weapons/sword_test_model.glb",
        aiProcess_Triangulate
    );

    //describe the sword vertex layout: three position floats followed by two UV floats.
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), nullptr);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float),
        reinterpret_cast<const void*>(3 * sizeof(float)));
    glEnableVertexAttribArray(1);

    if (scene == nullptr) {
        std::fprintf(stderr, "Assimp import failed: %s\n",
            importer.GetErrorString());
    }
    else {
        std::printf("Loaded %u meshes\n", scene->mNumMeshes);

        for (unsigned i = 0; i < scene->mNumMeshes; ++i) {
            const aiMesh* mesh = scene->mMeshes[i];
            std::printf("Mesh %u: %u vertices, %u faces\n",
                i, mesh->mNumVertices, mesh->mNumFaces);
        }

        const auto* blade = scene->mRootNode->FindNode(aiString("Preview | Blade.001"));
        if (blade && blade->mNumMeshes > 0) {
            const aiMesh* mesh = scene->mMeshes[blade->mMeshes[0]];

            std::vector<float> swordVertices;
            for (unsigned i = 0; i < mesh->mNumVertices; ++i) {
                const aiVector3D& position = mesh->mVertices[i];
                swordVertices.push_back(position.x);
                swordVertices.push_back(position.y);
                swordVertices.push_back(position.z);

                if (mesh->HasTextureCoords(0)) {
                    const aiVector3D& uv = mesh->mTextureCoords[0][i];
                    swordVertices.push_back(uv.x);
                    //match the top-first pixel rows loaded by SDL from the BMP.
                    swordVertices.push_back(1.0f - uv.y);
                }
                else {
                    swordVertices.push_back(0.0f);
                    swordVertices.push_back(0.0f);
                }
            }

            std::vector<unsigned int> swordIndices;
            for (unsigned i = 0; i < mesh->mNumFaces; ++i) {
                const aiFace& face = mesh->mFaces[i];
                if (face.mNumIndices != 3) {
                    continue;
                }

                swordIndices.push_back(face.mIndices[0]);
                swordIndices.push_back(face.mIndices[1]);
                swordIndices.push_back(face.mIndices[2]);
            }

            //replace the box data in the existing buffers after a successful import.
            if (!swordVertices.empty() && !swordIndices.empty()) {
                glBindVertexArray(vao);

                glBindBuffer(GL_ARRAY_BUFFER, vbo);
                glBufferData(GL_ARRAY_BUFFER,
                    swordVertices.size() * sizeof(float),
                    swordVertices.data(), GL_STATIC_DRAW);

                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
                glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                    swordIndices.size() * sizeof(unsigned int),
                    swordIndices.data(), GL_STATIC_DRAW);

                indexCount = static_cast<GLsizei>(swordIndices.size());
                swordModelLoaded = true;
                std::printf("Uploaded %d sword indices\n", indexCount);

                if (mesh->HasTextureCoords(0)) {
                    swordTexture = loadTexture("assets/weapons/Sword_BaseColor.webp");
                }
            }
        }
    }

    GLint baseColorLocation = glGetUniformLocation(shaderProgram, "uBaseColor");
    FirstPersonShield shield;
    const bool shieldLoaded = shield.load(shaderProgram, scene);
    GLint useTextureLocation = glGetUniformLocation(shaderProgram, "uUseTexture");
    GLint mapTextureModeLocation = glGetUniformLocation(shaderProgram, "uMapTextureMode");

    // Assimp and PhysX prepare data on workers. OpenGL uploads and SDL events stay here.
    MapPreview map;
    WorldStream world;
    FieldCrops fieldCrops(shaderProgram);
    FireLighting fire;
    map.configureShader(shaderProgram);
    PlayerPhysics player;
    std::future<bool> collisionJob;
    bool showMap = false;
    constexpr float startX = -80.0f, startZ = 235.0f;
    const bool packedWorld = world.open("assets/world/chunks");
    if (loading.update(0.08f, true)) {
        const auto mapPath = packedWorld ? world.corePath() : "assets/world/world.glb";
        auto mapJob = std::async(std::launch::async, [mapPath] {
            auto importer = std::make_unique<Assimp::Importer>();
            if (!importer->ReadFile(mapPath, aiProcess_Triangulate)) {
                std::fprintf(stderr, "Map import failed: %s\n", importer->GetErrorString());
                importer.reset();
            }
            return importer;
        });
        while (!loading.closed() &&
            mapJob.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready) {
            loading.update(0.08f);
            SDL_Delay(8);
        }
        auto imported = mapJob.get();
        if (imported && loading.update(0.37f, true)) {
            church.locate(*imported->GetScene());
            if (const auto* local = church.worldToLocal()) {
                glProgramUniformMatrix4fv(shaderProgram, glGetUniformLocation(shaderProgram, "uToMinster"),
                    1, GL_TRUE, &local->a1);
            }
            collisionJob = std::async(std::launch::async, [&player] {
                return player.start("assets/world/terrain.bin",
                    "assets/world/colliders.bin",
                    "assets/world/interiors.bin");
            });
            showMap = map.upload(imported->GetScene(), [&](unsigned done, unsigned total) {
                const float fraction = total ? static_cast<float>(done) / total : 1.0f;
                return loading.update(0.37f + 0.39f * fraction);
            }, {}, nullptr, packedWorld ? &world.sharedImages() : nullptr);
            if (showMap && !loading.closed()) {
                fire.load(shaderProgram, map, "assets/world/Interior_Fire.glb", *imported->GetScene());
                if (packedWorld) world.preload(map, saved ? saved->x : -560.0f,
                    saved ? saved->z : -212.0f, 145.0f, [&] {
                    return loading.update(0.76f, true);
                });
            }
        }
    }

    loading.update(0.78f, true);
    ShadowMap sunShadows;
    GroundDetail groundDetail;
    CloudField cloudField;
    if (!loading.closed()) {
        if (showMap) {
            map.loadWoodland("assets/terrain/Woodland_Cover.glb");
            showMap = map.loadWaterDepth("assets/world/terrain.bin");
            map.loadForestCard(L"assets/terrain/Forest_Impostor.webp");
            map.loadBushCard(L"assets/terrain/Bush_Impostors.webp");
        }
        sunShadows.create(shaderProgram);
        float groundRegion[4]{};
        const GLuint groundPaint = map.groundPaint(groundRegion);
        groundDetail.create(shaderProgram, vao, groundPaint, groundRegion);
        if (showMap) cloudField.create(shaderProgram, vao);
    }

    GLint mapPreviewLocation = glGetUniformLocation(shaderProgram, "uMapPreview");
    GLint modelLocation = glGetUniformLocation(shaderProgram, "uModel");
    GLint mapTintLocation = glGetUniformLocation(shaderProgram, "uMapTint");
    const GLint grassPassLocation = glGetUniformLocation(shaderProgram, "uGrassPass");
    const GLint grassTimeLocation = glGetUniformLocation(shaderProgram, "uGrassTime");
    const GLint skyPassLocation = glGetUniformLocation(shaderProgram, "uSkyPass");
    const GLint skyTimeLocation = glGetUniformLocation(shaderProgram, "uSkyTime");

    GLint mapEyeLocation = glGetUniformLocation(shaderProgram, "uMapEye");
    GLint mapYawLocation = glGetUniformLocation(shaderProgram, "uMapYaw");

    //start above the town. The map uses Y for height and looks towards -Z at zero yaw.
    float mapX = startX;
    float mapY = 75.0f;
    float mapZ = startZ;
    float mapYaw = 0.0f;

    const GLint slopeLocation=glGetUniformLocation(shaderProgram,"uViewSlope");
    GLint mapPitchLocation = glGetUniformLocation(shaderProgram, "uMapPitch");
    float mapPitch = 0.4363f;  //start at the same 25-degree downward angle.
    const float mouseSensitivity = 0.0025f;

    /*physx::PxDefaultAllocator allocator;
    physx::PxDefaultErrorCallback errors;

    physx::PxFoundation* foundation =
        PxCreateFoundation(PX_PHYSICS_VERSION, allocator, errors);

    if (foundation) {
        std::puts("PhysX foundation ready");
        foundation->release();
    } */

    bool canWalk = false;
    if (collisionJob.valid()) {
        loading.update(0.84f, true);
        while (!loading.closed() &&
            collisionJob.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready) {
            loading.update(0.84f);
            SDL_Delay(8);
        }
        canWalk = collisionJob.get() && showMap && !loading.closed();
    }

    // Declare doors after player so their colliders are released before the PhysX scene.
    MapDoors doors;
    std::vector<story::QuestScenery::RoadSign> signs;
    double nextChatter=10;
    SmithyTrail smithyTrail;
    GrassRenderer grass;
    Peasants peasants;
    CampCombat combat;
    FirstPersonHands hands;
    BloodSpray blood;
    blood.create(shaderProgram);
    hands.load(shaderProgram, "assets/weapons/Clenched_Hand.glb");
    bool campLoaded = false;
    float campY = 0.0f;
    if (canWalk && loading.update(0.92f, true)) {
        doors.load("assets/world/world.json", map, player);
        if (loading.update(0.96f, true)) {
            if (!fieldCrops.load(player)) std::fprintf(stderr, "Could not load the field plot data.\n");
            grass.load(L"assets/terrain/Grass_Density.png", player, L"assets/terrain/Woodland_Cover.png",
                L"assets/world/Access_Paths.png", &fieldCrops, &smithyTrail);
        }
        if (loading.update(0.98f, true)) {
            story::QuestScenery::loadChurchyard(map,player);
            signs=story::QuestScenery::loadSigns(map,player);
            peasants.load(map, player, church.worldToLocal());
            combat.loadTownGuards(map, player);
            if (player.sampleStandingGround(SmithQuest::campX, SmithQuest::campZ, campY)) {
                aiMatrix4x4 campTransform;
                aiMatrix4x4::Translation(aiVector3D(SmithQuest::campX, campY, SmithQuest::campZ),
                    campTransform);
                campLoaded = map.loadInstances("assets/objects/Bandit_Camp.glb", {campTransform});
                if (campLoaded && !player.addStaticBox(
                    {SmithQuest::campX, campY + 0.28f, SmithQuest::campZ},
                    {0.485f, 0.39f, 0.33f})) {
                    std::fprintf(stderr, "Could not create the bandit chest collider.\n");
                }
            }
            if (!campLoaded) std::fprintf(stderr, "Could not place the bandit camp.\n");
            if (campLoaded && !smithyTrail.load(shaderProgram, map, player)) {
                std::vector<aiMatrix4x4> trailMarkers;
                for (aiVector3D point : {aiVector3D(-489.0f, 0.0f, 107.0f),
                    aiVector3D(-488.0f, 0.0f, 96.5f)}) {
                    if (!player.sampleStandingGround(point.x, point.z, point.y)) continue;
                    aiMatrix4x4 transform;
                    aiMatrix4x4::Translation(point, transform);
                    trailMarkers.push_back(transform);
                }
                if (trailMarkers.size() != 2 ||
                    !map.loadInstances("assets/objects/Bandit_Trail_Marker.glb", trailMarkers)) {
                    std::fprintf(stderr, "Could not place the bandit trail markers.\n");
                }
            }
            if (campLoaded) combat.load(map, player);
            if (!installTerrainRelief(map, player, fieldCrops, smithyTrail))
                std::fprintf(stderr, "Could not install local terrain relief.\n");
        }
    }

    std::vector<PlayerPhysics::NpcBody> npcBodies;
    const auto syncNpcBodies = [&] {
        npcBodies.clear();
        const auto append = [&](const NpcCombatant& npc) {
            if (npc.actor.count && npc.health > 0.0f)
                npcBodies.push_back({npc.actor.first, {npc.position.x, npc.position.y, npc.position.z}});
        };
        peasants.visitCombatants([&](const NpcCombatant& npc, bool) { append(npc); });
        combat.visitCombatants(append);
        player.syncNpcBodies(npcBodies);
    };
    if (canWalk) syncNpcBodies();

    if (showMap && !canWalk && !loading.closed()) {
        std::fprintf(stderr, "Player physics failed to start. Fly mode is available.\n");
    }

    bool flying = true;

    bool sprintLatched=false;
    bool crouchToggle = saved && saved->crouched;
    if (canWalk && crouchToggle) player.updateStance(true, 1.0f);
    float eyeHeight = player.eyeHeight();
    constexpr float flySpeed = 60.0f;
    PlayerLocomotion locomotion;

    constexpr Uint64 jumpBufferMs = 150;
    Uint64 jumpQueuedUntil = 0;

    Uint64 previousCounter = SDL_GetPerformanceCounter();
    const double counterToSeconds = 1.0 / SDL_GetPerformanceFrequency();
    double worldSeconds = 0;
    const double priorTime=saved ? saved->played : 0;
    int earned=saved ? saved->earned : 0;
    combat.enemiesDefeated=saved ? saved->defeated : 0;
    bool checkpointDue=false;


    story::Campaign campaign = saved ? saved->campaign : story::Campaign{};
    exploration::Progress explored = saved ? saved->explored : exploration::Progress{};
    ui.bindCampaign(campaign, explored);
    story::Scene campaignScene;
    SmithQuest smithQuest;
    using QuestInteraction = SmithQuest::Interaction;
    const bool smithQuestAvailable = peasants.smithLoaded() && campLoaded && swordModelLoaded;
    bool swordDrawn = false;
    bool shieldDrawn = false;
    EquipmentQuest shieldQuest;
    EquipmentQuest armourQuest;
    const char* questMessage = nullptr;
    double questMessageUntil = 0.0;
    const auto armourNeedsRepair = [&] { return armourQuest.collectedItem() && combat.armourFraction() < 1.0f; };
    const auto shieldNeedsRepair = [&] { return shieldQuest.collectedItem() && combat.shieldFraction() < 1.0f; };
    const auto repairPrompt = [&](const aiVector3D& feet) -> const char* {
        const bool armour = armourNeedsRepair();
        const bool shield = shieldNeedsRepair();
        if ((!armour && !shield) || !peasants.smithAvailable()) return nullptr;
        const auto smith = peasants.smithPosition();
        if ((feet - smith).SquareLength() > 4.0f ||
            !player.clearMeleePath({feet.x, feet.y + 1.25f, feet.z},
                {smith.x, smith.y + 1.25f, smith.z})) return nullptr;
        if (armour && shield) return "Repair gear";
        return armour ? "Repair armour" : "Repair shield";
    };

    if (!loading.closed() && canWalk) {
        if (shieldLoaded) {
            for (auto spot : {aiVector3D(-577.60f, 0.0f, -235.0f),
                              aiVector3D(-577.45f, 0.0f, -233.0f),
                              aiVector3D(-576.50f, 0.0f, -234.0f)}) {
                if (!player.sampleStandingGround(spot.x, spot.z, spot.y)) continue;
                shieldQuest.place(spot);
                break;
            }
        }
        const auto moveToGround = [&](float x, float y, float z) {
            if (!player.trySetFeet({x, y, z}, 1.5f)) return false;
            const auto feet = player.feet();
            mapX = static_cast<float>(feet.x);
            mapY = static_cast<float>(feet.y) + eyeHeight;
            mapZ = static_cast<float>(feet.z);
            flying = false;
            return true;
        };
        if (saved) {
            smithQuest.restoreProgress(saved->questStage, saved->swordBorrowed);
            swordDrawn = saved->swordDrawn;
            shieldQuest.restore(saved->shieldOwned);
            combat.restoreShield(saved->shieldCondition);
            armourQuest.restore(saved->armourOwned);
            combat.restoreArmour(saved->armourCondition);
            shieldDrawn = shieldLoaded && saved->shieldDrawn;
            locomotion.restoreStamina(saved->stamina);
            if (campaign.fighting) {
                combat.restoreProgress(saved->health, {}, map);
                const auto& site = *campaign.objective();
                campaign.fighting = combat.startEncounter(site.place.x,site.place.z,
                    saved->banditHealth,site.action==story::Duel,player,map,campaign.watchAmbush());
            } else {
                combat.restoreProgress(saved->health, saved->banditHealth, map);
                if (campaign.done(story::Iron)) combat.endWave(map);
            }
            peasants.restoreSmithHealth(saved->smithHealth, map);
            syncNpcBodies();
            mapYaw = saved->yaw;
            mapPitch = saved->pitch;
            if (saved->flying) {
                mapX = saved->x;
                mapY = saved->y;
                mapZ = saved->z;
            } else if (!moveToGround(saved->x, saved->y, saved->z)) {
                questMessage = "Saved position blocked. Returned to the farm.";
                questMessageUntil = 6.0;
            }
        }
        if ((!saved || !saved->flying) && flying) {
            float ground = 0.0f;
            if (player.sampleStandingGround(-560.0f, -212.0f, ground))
                moveToGround(-560.0f, ground + 0.1f, -212.0f);
            mapYaw = mapPitch = 0.0f;
        }
    }
    // Every campaign starts at Brookfield. Old saves have no route history.
    const auto& startFarm = exploration::travelPoints[exploration::brookfield];
    explored.visit(startFarm.x, startFarm.z);
    if (canWalk && !flying) explored.visit(mapX, mapZ);
    const bool saveWorldUnavailable = saved && !canWalk;
    float swordDeployment = swordDrawn ? 1.0f : 0.0f;
    float shieldDeployment = shieldDrawn ? 1.0f : 0.0f;
    const auto advanceDeployment = [](float progress, bool equipped, float dt, float duration) {
        const float step = dt / duration;
        return equipped ? std::min(progress + step, 1.0f) : std::max(progress - step, 0.0f);
    };
    const auto easeDeployment = [](float progress) {
        return progress * progress * (3.0f - 2.0f * progress);
    };
    if (loading.update(1.0f, true) && !saveWorldUnavailable) ui.worldReady(showMap, canWalk);
    loading.release();
    if (loading.closed()) ui.requestQuit();


    const auto tell = [&](const char* line) {
        questMessage = line;
        questMessageUntil = worldSeconds + 7;
    };
    story::Activity activity;
    std::string pickup;
    const auto notify = [&](const std::string& label) {
        if (!pickup.empty()) pickup += "     ";
        pickup += label;
    };
    const auto completeService = [&](story::Service service) {
        const auto benefit = story::serve(campaign,service);
        combat.heal(benefit.healing);
        return benefit.line;
    };
    const auto finishStep = [&](bool alternate = false) {
        const int id = campaign.target();
        const auto action = campaign.objective()->action;
        const auto* line = campaign.dialogue(alternate);
        if (action == story::Shield) {
            shieldQuest.restore(true);
            shieldDrawn = shieldLoaded;
            combat.restoreShield(1);
        } else if (action == story::Armour) {
            armourQuest.restore(true);
            combat.restoreArmour(1);
        } else if (action == story::Duel) combat.heal(100);
        const auto previous = campaign.questItems();
        campaign.advance(alternate);
        checkpointDue=true;
        for (auto item : campaign.questItems())
            if (std::find(previous.begin(),previous.end(),item)==previous.end()) notify(item);
        if (id==story::Iron && campaign.progress[id]==1) notify("Sword");
        if (action==story::Shield) notify("Shield");
        if (action==story::Armour) notify("Armour");
        if (campaign.done(id)) {
            ui.showCompletion(id);
            if (id==story::Iron) combat.endWave(map);
        }
        if (!ui.talking()) tell(line);
        return line;
    };
    bool awaitingLaneExit = false;
    double nextEncounterAttempt = 0;
    const auto canSpeak = [&](story::Point p) {
        const auto* npc=campaignScene.speakerAt(p);
        if (!npc || std::hypot(mapX-npc->x,mapZ-npc->z)>3.5f ||
            std::abs(mapY-eyeHeight-npc->y)>1.8f) return false;
        const bool seated=story::shield.within(p.x,p.z,.1f);
        return (!seated || mapX>=npc->x) && player.clearMeleePath({mapX,mapY,mapZ},
            {npc->x,npc->y+(seated ? .8f : 1.38f),npc->z});
    };
    const auto inReach = [&]() {
        const auto* step = campaign.objective();
        if (!step || campaign.fighting || campaign.watchAmbush() || campaign.target()==story::Iron) return false;
        const auto p = step->place;
        if (step->action==story::Shield && shieldQuest.available())
            return shieldQuest.inReach({mapX,mapY-eyeHeight,mapZ}) &&
                player.clearMeleePath({mapX,mapY,mapZ},{shieldQuest.location().x,
                    shieldQuest.location().y+.46f,shieldQuest.location().z});
        if (story::conversationStep(*step)) {
            if (story::smith.within(p.x,p.z,.1f)) {
                const auto will=peasants.smithPosition();
                return peasants.smithAvailable() && std::hypot(mapX-will.x,mapZ-will.z)<3.5f &&
                    player.clearMeleePath({mapX,mapY,mapZ},{will.x,will.y+1.4f,will.z});
            }
            return canSpeak(p);
        }
        if (!p.within(mapX,mapZ,step->enemies ? 7.f : step->action==story::Reach ? 3.5f : 2.15f)) return false;
        float floor=0;
        if (!player.sampleStandingGround(p.x,p.z,floor) || std::abs(mapY-eyeHeight-floor)>2.f) return false;
        if (step->action==story::Duel)
            return p.within(mapX,mapZ,3.5f) && player.clearMeleePath({mapX,mapY,mapZ},{p.x,floor+1.3f,p.z});
        return step->enemies || step->action==story::Reach ||
            player.clearMeleePath({mapX,mapY,mapZ},{p.x,floor+.25f,p.z});
    };
    const story::Objective* withdrawn = nullptr;
    const auto beginEncounter = [&]() {
        const auto& step=*campaign.objective();
        const bool training=step.action==story::Duel;
        combat.cancelSwing();
        campaign.fighting=combat.startEncounter(step.place.x,step.place.z,campaign.opponents(),
            training,player,map,campaign.watchAmbush());
        if (!campaign.fighting) {
            tell("Could not place the opponents. Interact at the marker to retry.");
            return;
        }
        withdrawn=nullptr;
        if (campaign.blessed) combat.heal(100);
        campaign.blessed=false;
        tell(training ? "Practice bout. You can yield and try again." :
            campaign.watchAmbush() ? "Two bandits are coming up the lane!" :
            "Defeat the attackers or withdraw to retry.");
    };
    const auto interact = [&]() {
        if (!inReach()) return false;
        const auto& step = *campaign.objective();
        if (story::conversationStep(step)) return false;
        if (step.enemies) {
            beginEncounter();
        } else if (step.activity) {
            activity = {step.activity};
        } else finishStep();
        return true;
    };

    // The same proximity check controls both the single HUD prompt and its action.
    struct Interaction {
        QuestInteraction smith = QuestInteraction::None;
        story::Service service = story::None;
        const char* repair = nullptr;
        const char* prompt = nullptr;
        NpcCombatant* body = nullptr;
        bool quest = false, talk = false, door = false;
    };
    const auto interactionHere = [&]() {
        Interaction here;
        here.body = combat.lootTarget({mapX,mapY,mapZ},mapYaw,mapPitch,player);
        if (here.body) {
            here.prompt = here.body->loot == NpcCombatant::Loot::Buckle ? "Loot all from guard" : "Loot all from enemy";
            return here;
        }
        const auto feet=player.feet();
        if (smithQuestAvailable && campaign.target()==story::Iron)
            here.smith=smithQuest.interactionAt(feet.x,feet.y,feet.z,campY,
                combat.remaining()>0,peasants.smithAvailable());
        if (inReach()) {
            const auto& step=*campaign.objective();
            if (!story::conversationStep(step)) {
                here.prompt=step.action==story::Duel ? "Start practice bout" : step.enemies ? "Engage" : step.action==story::Shield ? "Take shield" : "Continue";
                if (const auto* prompt=story::QuestScenery::prompt(campaign)) here.prompt=prompt;
                if (campaign.target()==story::Watch && step.action==story::Inspect)
                    here.prompt=story::stable.within(step.place.x,step.place.z) ? "Inspect strap" : "Inspect lantern";
                return here;
            }
            here.quest=true;
        }
        if (here.smith==QuestInteraction::SearchChest || here.smith==QuestInteraction::ChestGuarded) {
            here.prompt=here.smith==QuestInteraction::SearchChest ? "Search chest" : "Chest guarded";
            return here;
        }
        here.quest |= here.smith==QuestInteraction::BorrowSword || here.smith==QuestInteraction::ReturnIron;
        if (!combat.inBattle()) {
            here.service=story::nearby(campaign,mapX,mapZ);
            if (here.service==story::Smith && !peasants.smithAvailable()) here.service=story::None;
            if (here.service!=story::None && here.service!=story::Smith &&
                !canSpeak(story::servicePlace(here.service,mapX,mapZ))) here.service=story::None;
            here.repair=repairPrompt({mapX,mapY-eyeHeight,mapZ});
            if (here.repair) here.service=story::Smith;
        }
        if (here.quest && here.service!=story::None) {
            const auto place=story::servicePlace(here.service,mapX,mapZ);
            const auto target=campaign.objective()->place;
            if (!target.within(place.x,place.z,.1f)) here.service=story::None;
        }
        here.talk=here.quest || here.service!=story::None || here.repair;
        here.door=!here.quest && !here.repair && doors.inRange(player);
        if (here.door) here.prompt=here.talk ? "Door" : "Interact";
        else if (here.talk) here.prompt="Talk";
        return here;
    };

    const auto beginTalk = [&](const Interaction& here) {
        auto menu=story::conversation(campaign,here.quest,here.service,here.repair,
            explored.known(exploration::northwood));
        const auto p=here.quest ? campaign.objective()->place : story::servicePlace(here.service,mapX,mapZ);
        const auto smithPosition=peasants.smithPosition();
        const auto* speaker=story::smith.within(p.x,p.z) ? &smithPosition : campaignScene.speakerAt(p);
        if (const auto* name=campaignScene.nameAt(p)) menu.name=name;
        if (speaker) {
            const float dx=speaker->x-mapX, dz=speaker->z-mapZ;
            const float distance=std::hypot(dx,dz);
            if (distance>.35f) {
                mapYaw=std::atan2(dx,-dz);
                const float face=story::shield.within(p.x,p.z,.1f) ? .84f : 1.48f;
                mapPitch=std::atan2(mapY-speaker->y-face,distance);
            }
        }
        combat.cancelSwing();
        jumpQueuedUntil=0;
        questMessageUntil=0;
        ui.beginDialogue(std::move(menu));
    };

    const auto reply = [&](story::Reply choice) {
        using R=story::Reply;
        const auto service=ui.dialogueService();
        switch (choice) {
        case R::Idle: return;
        case R::Leave: ui.endDialogue(); return;
        case R::Local: ui.answerLocal(); return;
        case R::Quest:
        case R::Alternative: {
            if (campaign.objective() && campaign.objective()->action==story::Report && !ui.battleConfirmed()) return;
            if (campaign.target()==story::Iron) {
                const auto feet=player.feet();
                const auto smith=smithQuest.interactAt(feet.x,feet.y,feet.z,campY,
                    combat.remaining()>0,peasants.smithAvailable());
                if (smith==QuestInteraction::BorrowSword) swordDrawn=true;
                else if (smith!=QuestInteraction::ReturnIron) { ui.endDialogue(); return; }
            }
            ui.respond(choice,finishStep(choice==R::Alternative));
            return;
        }
        case R::Repair:
            if (armourNeedsRepair()) combat.restoreArmour(1);
            if (shieldNeedsRepair()) combat.restoreShield(1);
            ui.respond(choice,"Will: There. Your gear is sound again.");
            return;
        case R::Work:
            if (const auto* message=story::workMessage(service)) {
                ui.endDialogue();
                activity={message,service};
            } else ui.respond(choice,completeService(service));
            return;
        case R::Extra:
            if (service==story::Stable) {
                float height=0;
                if (!explored.known(exploration::northwood))
                    ui.respond(choice,"Groom: Visit Northwood Farm first.");
                else if (campaign.pennies<2) ui.respond(choice,"Groom: Two pennies to Northwood.");
                else if (player.sampleStandingGround(-420,-992,height) &&
                    player.trySetFeet({-420,height+0.15f,-992},0.65f)) {
                    campaign.pennies-=2;
                    mapX=-420;
                    mapY=height+0.15f+eyeHeight;
                    mapZ=-992;
                    locomotion.resetBob();
                    ui.endDialogue();
                    checkpointDue=true;
                    tell("You dismount at Northwood Farm.");
                } else ui.respond(choice,"The lane is blocked. Keep your fare.");
            } else if (const auto* result=story::extra(campaign,service,SDL_rand(6)+1)) {
                if (service==story::Catch && campaign.fishOrder) notify("Basket for Agnes");
                ui.respond(choice,result);
            }
            return;
        }
    };

    //each frame processes input, updates the camera, draws and presents the result.
    while (!saveWorldUnavailable && !ui.wantsQuit() && !ui.startRequested()) {
        SDL_Event event;

        const auto previousItems = campaign.bag.items;
        const int previousPurse = campaign.pennies;
        pickup.clear();
        bool jumpPressed = false;
        bool attackPressed = false;
        bool manualTurn = false;

        while (!ui.startRequested() && SDL_PollEvent(&event)) {
            // Keep quit and pause available. Cancelling before completion
            // leaves both the player's inventory and quest progress untouched.
            if (activity.message) {
                if (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode != SDL_SCANCODE_ESCAPE)
                    continue;
                ui.handle(event);
                if (!ui.playing()) activity = {};
                continue;
            }
            if (ui.handle(event)) {
                if (ui.talking()) reply(ui.takeReply());
                continue;
            }

            if (showMap) {
                if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                    event.button.button == SDL_BUTTON_LEFT) {
                    attackPressed = attackPressed ||
                        (canWalk && !flying && SDL_GetWindowRelativeMouseMode(window));
                    SDL_SetWindowRelativeMouseMode(window, true);
                }

                if (event.type == SDL_EVENT_MOUSE_MOTION &&
                    SDL_GetWindowRelativeMouseMode(window)) {
                    //relative motion is already a delta. Only held-key movement uses frame time.
                    const float sensitivity = mouseSensitivity * ui.lookMultiplier();
                    const float yawDelta = event.motion.xrel * sensitivity;
                    mapYaw += yawDelta;
                    manualTurn = manualTurn || std::abs(yawDelta) > 0.006f;
                    mapPitch += event.motion.yrel * sensitivity;

                    //keep the camera from pitching through vertical and flipping over.
                    if (mapPitch < -1.55f) mapPitch = -1.55f;
                    if (mapPitch > 1.55f) mapPitch = 1.55f;
                }



                if (canWalk && event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                    event.key.scancode=ui.gameplayAction(event.key.scancode);
                    if (ui.toggleSprint() && (event.key.scancode==SDL_SCANCODE_LSHIFT ||
                        event.key.scancode==SDL_SCANCODE_RSHIFT)) sprintLatched=!sprintLatched;
                    if (event.key.scancode == SDL_SCANCODE_F2) {
                        if (!flying || player.trySetFeet({ mapX, mapY - eyeHeight, mapZ })) {
                            flying = !flying;
                            jumpPressed = false;
                            jumpQueuedUntil = 0;
                            std::puts(flying ? "Fly mode" : "Walk mode");
                        }
                        else {
                            std::puts("Walk mode needs a clear space above the map.");
                        }
                    }
                    if (event.key.scancode == SDL_SCANCODE_C && !flying) {
                        crouchToggle = !crouchToggle;
                        jumpQueuedUntil = 0;
                    }
                    if (event.key.scancode == SDL_SCANCODE_SPACE && !flying) {
                        jumpPressed = true;
                    }
                    if (event.key.scancode == SDL_SCANCODE_Q && !flying &&
                        SDL_GetWindowRelativeMouseMode(window)) {
                        combat.toggleFocus();
                    }

                    if (event.key.scancode == SDL_SCANCODE_1) {
                        const bool hasSword = smithQuest.hasSword();
                        const bool hasShield = shieldLoaded && shieldQuest.collectedItem() &&
                            combat.shieldFraction() > 0.0f;
                        if (hasSword || hasShield) {
                            const bool draw = (hasSword && !swordDrawn) || (hasShield && !shieldDrawn);
                            swordDrawn = hasSword && draw;
                            shieldDrawn = hasShield && draw;
                            combat.cancelSwing();
                            attackPressed = false;
                        }
                    }
                    const auto key = event.key.scancode;
                    if (key == SDL_SCANCODE_R && !flying) {
                        if (campaign.fighting) {
                            combat.endWave(map);
                            campaign.fighting = false;
                            withdrawn=campaign.objective();
                            awaitingLaneExit=campaign.watchAmbush();
                            tell(awaitingLaneExit ? "Leave the lane, then return to Kit to retry." :
                                "You withdraw. Return to the marker to try again.");
                        }
                    }
                    if (key==SDL_SCANCODE_H && !flying && combat.healthFraction()>=1) tell("Health is full.");
                    else if (key==SDL_SCANCODE_H && !flying && !campaign.bag.food()) tell("No provisions left.");
                    else if (key==SDL_SCANCODE_H && !flying) {
                        for (int i=0;i<story::StackCount;++i) {
                            if (const int healing=campaign.eat(i)) {
                                combat.heal(float(healing));
                                tell(i==story::Bread ? "You eat some bread." :
                                    i==story::SmokedFish ? "You eat some smoked fish." : "You eat some roast meat.");
                                break;
                            }
                        }
                    }
                    if (!flying && (key==SDL_SCANCODE_E || key==SDL_SCANCODE_F)) {
                        const auto here=interactionHere();
                        if (here.body && key==SDL_SCANCODE_E) {
                            if (!here.body->takeLoot(campaign.pennies,campaign.bag.items[story::Buckle]))
                                tell("No room for more.");
                        } else if (here.talk && (!here.door || key!=SDL_SCANCODE_E)) {
                            jumpPressed=attackPressed=false;
                            beginTalk(here);
                        } else if (key==SDL_SCANCODE_E && !interact()) {
                            if (here.smith==QuestInteraction::SearchChest) {
                                const auto feet=player.feet();
                                smithQuest.interactAt(feet.x,feet.y,feet.z,campY,false);
                                finishStep();
                            } else if (here.smith==QuestInteraction::ChestGuarded)
                                tell("Defeat the bandits before searching the chest.");
                            else if (here.door) doors.toggleNearest(map,player);
                        }
                    }
                }

              
            }
        }
        if (ui.wantsQuit() || ui.startRequested()) break;
        const auto canSell=[&] {
            return !combat.inBattle() && story::nearby(campaign,mapX,mapZ)==story::Trade;
        };
        const int item = ui.takeItemRequest();
        if (item>=0 && item<story::StackCount) {
            const auto& info = story::goods[item];
            if (flying || !canWalk) ui.inventoryResult("Return to walking mode first.");
            else if (!campaign.bag.items[item]) ui.inventoryResult("None carried.");
            else if (info.healing) {
                if (combat.healthFraction()>=1) ui.inventoryResult("Health is full.");
                else {
                    combat.heal(float(campaign.eat(item)));
                    ui.inventoryResult(std::string("Consumed one     ")+info.name);
                }
            } else if (campaign.sell(item,canSell())) {
                ui.inventoryResult(std::string("Sold    ")+info.name+"     +"+story::money(info.price));
            } else ui.inventoryResult("Visit Nell at the market outside combat.");
        }
        const bool manual=ui.takeSaveRequest();
        const bool autoSave=checkpointDue && ui.playing() && !activity.message && !flying &&
            canWalk && !campaign.fighting && !combat.inBattle();
        if (manual || autoSave) {
            GameSave snapshot;
            snapshot.x = mapX;
            snapshot.y = flying ? mapY : static_cast<float>(player.feet().y);
            snapshot.z = mapZ;
            snapshot.yaw = std::remainder(mapYaw, 6.2831853f);
            snapshot.pitch = mapPitch;
            snapshot.flying = flying;
            snapshot.crouched = player.crouched() || crouchToggle;
            snapshot.health = combat.healthFraction();
            snapshot.stamina = locomotion.staminaFraction();
            snapshot.campaign = campaign;
            snapshot.explored = explored;
            snapshot.questStage = smithQuest.savedStage();
            snapshot.swordBorrowed = smithQuest.hasSword();
            snapshot.swordDrawn = swordDrawn;
            snapshot.shieldOwned = shieldQuest.collectedItem();
            snapshot.shieldDrawn = shieldDrawn;
            snapshot.shieldCondition = combat.shieldFraction();
            snapshot.armourOwned = armourQuest.collectedItem();
            snapshot.armourCondition = combat.armourFraction();
            snapshot.banditHealth = combat.savedBanditHealth();
            snapshot.smithHealth = peasants.smithLoaded() ? peasants.smithHealth() : 150.0f;
            snapshot.defeated=combat.enemiesDefeated;
            snapshot.played=priorTime+worldSeconds;
            snapshot.earned=earned+std::max(0,campaign.pennies-previousPurse);
            if (manual) {
                const bool ok=snapshot.write(savePath);
                if (ok) ui.setLoadAvailable(true);
                const char* result=ok ? "Game saved" : "Could not save the game";
                if (ui.playing()) ui.showReward(result); else ui.showMenuNotice(result);
            }
            if (autoSave) {
                checkpointDue=false;
                if (snapshot.write(GameSave::checkpoint(savePath))) ui.setCheckpoint(true);
                else tell("Autosave failed. Try saving manually.");
            }
        }

        bool arrived = false;
        if (const auto* destination = ui.takeTravelRequest()) {
            constexpr float arrivalDropLimit = 0.65f;
            float feetY = destination->feetY;
            bool validLanding = canWalk;
            if (validLanding && destination->terrainArrival) {
                validLanding = player.sampleTerrain(destination->x, destination->z, feetY) && feetY > 0.75f;
                feetY += 0.15f;
            }
            arrived = validLanding && player.trySetFeet({destination->x, feetY, destination->z}, arrivalDropLimit);
            if (arrived) {
                if (packedWorld) world.preload(map, destination->x, destination->z, 110.0f);
                const auto feet = player.feet();
                mapX = static_cast<float>(feet.x);
                mapY = static_cast<float>(feet.y) + eyeHeight;
                mapZ = static_cast<float>(feet.z);
                mapYaw = destination->yaw;
                mapPitch = 0.0f;
                flying = false;
                jumpPressed = false;
                jumpQueuedUntil = 0;
                locomotion.resetBob();
                combat.cancelSwing();
            }
            if (arrived) checkpointDue=true;
            ui.finishTravel(arrived);
        }

        const Uint64 now = SDL_GetTicks();
        const Uint64 frameCounter = SDL_GetPerformanceCounter();
        const float frameTime = static_cast<float>((frameCounter - previousCounter) * counterToSeconds);
        previousCounter = frameCounter;
        const bool active = ui.playing() && !activity.message;
        if (activity.advance(std::min(frameTime, .1f))) {
            if (activity.service == story::None) finishStep();
            else tell(completeService(activity.service));
            activity = {};
        }
        const float deltaTime = active && !arrived ? frameTime : 0.0f;
        const float animationDt = std::min(deltaTime, 0.1f);
        swordDeployment = advanceDeployment(swordDeployment, swordDrawn, animationDt,
            swordDrawn ? 0.46f : 0.38f);
        shieldDeployment = advanceDeployment(shieldDeployment, shieldDrawn, animationDt,
            shieldDrawn ? 0.30f : 0.26f);
        const bool swordReady = swordDrawn && swordDeployment == 1.0f;
        const bool shieldReady = shieldDrawn && shieldDeployment == 1.0f;
        const bool swordInMotion = swordDrawn ? !swordReady : swordDeployment > 0.0f;
        const bool canUseCombat = active && canWalk && !flying && !arrived &&
            SDL_GetWindowRelativeMouseMode(window);
        combat.setGuard(canUseCombat && (!swordInMotion || shieldReady) &&
            (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_RMASK) != 0, swordReady, shieldReady);
        if (canUseCombat && attackPressed && !swordInMotion)
            combat.startSwing(locomotion, swordReady);
        worldSeconds += deltaTime;
        campaign.bag.tick(deltaTime);
        ui.updateStory(deltaTime);
        ui.updateFps(frameTime);

        // Stage hostile encounters on approach. Practice bouts still require consent.
        const auto* encounter=campaign.objective();
        if (active && canWalk && !flying && !ui.talking() && !campaign.fighting &&
            encounter && encounter->enemies && encounter->action!=story::Duel) {
            const auto site=encounter->place;
            const bool lane=campaign.watchAmbush();
            if (!site.within(mapX,mapZ,lane ? 9.f : 28.f)) {
                awaitingLaneExit=false;
                withdrawn=nullptr;
            }
            if (withdrawn!=encounter && site.within(mapX,mapZ,lane ? 5.5f : 22.f) &&
                worldSeconds>=nextEncounterAttempt) {
                float y=0;
                nextEncounterAttempt=worldSeconds+2;
                if (player.sampleStandingGround(site.x,site.z,y) && std::abs(mapY-eyeHeight-y)<6)
                    beginEncounter();
            }
        }
        if (active) doors.update(deltaTime, map, player);
        const auto focus=active && canWalk && !flying ? interactionHere() : Interaction{};
        ui.setInteractionPrompt(focus.prompt,focus.talk);

        if (!active || flying) {
            jumpQueuedUntil = 0;
        }
        else if (jumpPressed) {
            jumpQueuedUntil = now + jumpBufferMs;
        }

        const bool* keys = SDL_GetKeyboardState(nullptr);
        const bool low = crouchToggle || keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_RCTRL];
        if (!active || flying || low || !ui.toggleSprint()) sprintLatched=false;
        const bool sprintHeld = !low && !player.crouched() && (ui.toggleSprint() ?
            sprintLatched : (keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT]));
        const float movementDt = std::min(deltaTime, 0.1f);
        float groundSpeed = 0.0f;
        float sprintSeconds = 0.0f;
        bool jumped = false;

        if (active && showMap) {
            float turn = 0.0f;
            if (keys[SDL_SCANCODE_LEFT])  turn -= 1.0f;
            if (keys[SDL_SCANCODE_RIGHT]) turn += 1.0f;
            mapYaw += turn * 1.2f * deltaTime;
            manualTurn = manualTurn || turn != 0.0f;

            float forward = 0.0f;
            float strafe = 0.0f;
            if (keys[ui.binding(SDL_SCANCODE_W)]) forward += 1.0f;
            if (keys[ui.binding(SDL_SCANCODE_S)]) forward -= 1.0f;
            if (keys[ui.binding(SDL_SCANCODE_D)]) strafe += 1.0f;
            if (keys[ui.binding(SDL_SCANCODE_A)]) strafe -= 1.0f;

            // Turn forward and strafe input into movement on the horizontal XZ plane.
            float moveX = std::sin(mapYaw) * forward + std::cos(mapYaw) * strafe;
            float moveZ = -std::cos(mapYaw) * forward + std::sin(mapYaw) * strafe;

            if (flying) {
                if (canWalk && (combat.hasMovingRagdolls() || peasants.hasMovingRagdolls()))
                    player.updateWhileFlying(movementDt);
                const float moveY = static_cast<float>(keys[ui.binding(SDL_SCANCODE_SPACE)])
                    - static_cast<float>(keys[SDL_SCANCODE_LCTRL]);
                const float inputLength = std::sqrt(moveX * moveX + moveY * moveY + moveZ * moveZ);
                const float step = flySpeed * movementDt / std::max(1.0f, inputLength);
                mapX += moveX * step;
                mapY += moveY * step;
                mapZ += moveZ * step;
            }
            else {
                const float inputLength = std::sqrt(moveX * moveX + moveZ * moveZ);
                if (inputLength > 1.0f) {
                    moveX /= inputLength;
                    moveZ /= inputLength;
                }

                player.updateStance(low,movementDt);
                eyeHeight = player.eyeHeight();
                if (low || player.crouched()) jumpQueuedUntil = 0;
                const bool grounded = player.isGrounded();
                jumped = grounded && movementDt > 1e-6f && now < jumpQueuedUntil;
                const bool sprinting = grounded && !jumped && forward > 0.0f
                    && !combat.isGuarding() && locomotion.wantsSprint(sprintHeld);
                if (jumped) jumpQueuedUntil = 0;

                const float speed = player.crouched() ? PlayerLocomotion::sneakSpeed :
                    sprinting ? PlayerLocomotion::sprintSpeed : PlayerLocomotion::walkSpeed;
                const auto previousFeet = player.feet();
                player.update(moveX * speed, moveZ * speed, jumped, movementDt);
                const auto feet = player.feet();
                if (movementDt > 0.0f && !jumped) {
                    const float dx = static_cast<float>(feet.x - previousFeet.x);
                    const float dz = static_cast<float>(feet.z - previousFeet.z);
                    if (player.isGrounded() && inputLength > 0.0f)
                        groundSpeed = std::min(speed, std::sqrt(dx * dx + dz * dz) / movementDt);
                    // Only spend stamina if the capsule actually makes progress.
                    if (sprinting && dx * moveX + dz * moveZ > 0.5f * movementDt)
                        sprintSeconds = movementDt;
                }
                mapX = static_cast<float>(feet.x);
                mapY = static_cast<float>(feet.y) + eyeHeight;
                mapZ = static_cast<float>(feet.z);
            }
        }

        if (active) {
            locomotion.updateStamina(sprintHeld, sprintSeconds, jumped, deltaTime);
            locomotion.updateBob(groundSpeed, movementDt);
            peasants.setRoutine(priorTime+worldSeconds,campaign.current==story::Night);
            if (showMap && canWalk)
                peasants.update(movementDt, {mapX, mapY - eyeHeight, mapZ}, !flying, player, map);
        }

        blood.update(movementDt);
        if (canWalk) {
            const bool assistLook = canUseCombat && !sprintHeld && std::abs(mapPitch) < 0.95f;
            mapYaw = combat.assistYaw(movementDt, assistLook, manualTurn, {mapX, mapY, mapZ},
                mapYaw, player, peasants);
            combat.setLining(campaign.lined);
            combat.update(movementDt, !flying, {mapX, mapY - eyeHeight, mapZ},
                eyeHeight, mapYaw, mapPitch, player, map, peasants, locomotion);
            if (campaign.fighting && campaign.current==story::Battle) {
                const bool castleReserve = campaign.progress[story::Battle]>=7 && campaign.done(story::Muster);
                const int allies = 1 + int(campaign.done(story::Militia) || castleReserve);
                combat.support(movementDt,allies,campaign.done(story::Forge),player,map);
            }
            if (shieldDrawn && combat.shieldFraction() == 0.0f) {
                shieldDrawn = false;
                questMessage = "Shield broken. The blacksmith can repair it.";
                questMessageUntil = worldSeconds + 6.0;
            }
            aiVector3D hitPoint, hitDirection;
            if (combat.takeHitEffect(hitPoint, hitDirection)) blood.burst(hitPoint, hitDirection);
            if (combat.defeated()) {
                const bool lostWave = campaign.fighting;
                const bool training = lostWave && campaign.objective()->action==story::Duel;
                if (lostWave) {
                    withdrawn=training || campaign.watchAmbush() ? nullptr : campaign.objective();
                    combat.endWave(map);
                    campaign.fighting = false;
                }
                const bool campFight = combat.nearCamp() && combat.remaining() > 0;
                const bool retreated = combat.recoverFromDefeat(player, map,training);
                peasants.calm();
                const auto feet = player.feet();
                mapX = static_cast<float>(feet.x);
                mapY = static_cast<float>(feet.y) + eyeHeight;
                mapZ = static_cast<float>(feet.z);
                if (retreated) {
                    mapYaw = campFight ? std::atan2(SmithQuest::campX - mapX, mapZ - SmithQuest::campZ) : 0.0f;
                    mapPitch = 0.0f;
                }
                jumpQueuedUntil = 0;
                locomotion = PlayerLocomotion{};
                ui.setInteractionPrompt(nullptr);
                questMessage = training ? "Kit: A fair bout. Catch your breath and try again." :
                    lostWave ? "Regroup and return to the marker to retry." : campFight ? "The bandits regroup at camp." : "You recover after the fight.";
                questMessageUntil = worldSeconds + 7.0;
            }
            if (active) syncNpcBodies();
        }
        if (campaign.fighting && !combat.remaining()) {
            combat.endWave(map);
            finishStep();
        }
        if (canWalk && !ui.talking()) campaignScene.update(campaign,{mapX,mapY,mapZ},map,player,peasants,combat,audio.effectsVolume());
        const int banditsRemaining = combat.remaining();
        ui.setSneakStatus(canWalk && !flying && player.crouched(), !flying && player.needsHeadroom(),
            combat.playerDetected(), combat.inBattle(), combat.sneakHit());
        ui.setCombatStatus(combat.healthFraction(), combat.damageFeedback(),
            combat.nearCamp() && banditsRemaining > 0 ? banditsRemaining : 0,
            canWalk && !flying, swordDrawn, combat.landedHit(), combat.hasFocus(),
            combat.guardFeedback(), combat.crimeStatus());
        ui.setShieldStatus(shieldQuest.collectedItem() ? combat.shieldFraction() : -1.0f);
        ui.setArmourStatus(armourQuest.collectedItem() ? combat.armourFraction() : -1.0f);
        if (active && showMap && packedWorld)
            world.update(map, mapX, mapZ, ui.viewDistance() + 80.0f);
        const bool inChurch = !flying && church.contains(mapX, mapY - eyeHeight, mapZ);
        const aiVector3D listener(mapX, mapY - eyeHeight, mapZ);
        if (!active || !canWalk || flying || arrived) {
            audio.surroundings(0, 0, 0);
            soundTimer = 0.f;
            footfalls = {};
        } else {
            soundTimer -= movementDt;
            if (soundTimer <= 0.f) {
                const float outside = inChurch ? .15f : 1.f;
                audio.surroundings(outside * map.waterSound(listener, false),
                    fire.soundLevel({mapX, mapY, mapZ}), outside * map.waterSound(listener, true));
                soundTimer = .15f;
            }
            if (footfalls.advance(groundSpeed, movementDt, player.crouched())) {
                auto surface = inChurch ? StepSurface::Indoor : map.floorAt(listener);
                if (surface == StepSurface::Unknown) {
                    float height = 0.f, rock = 0.f;
                    player.sampleTerrain(mapX, mapZ, height, &rock);
                    if (rock > .45f) surface = StepSurface::Stone;
                    else if (grass.onPath(mapX, mapZ) || smithyTrail.wear(mapX, mapZ) > .2f)
                        surface = StepSurface::Gravel;
                    else surface = StepSurface::Dirt;
                }
                audio.step(surface, player.crouched(), sprintSeconds > 0.f);
            }
        }
        if (active && !flying && !combat.inBattle() && worldSeconds>=nextChatter) {
            std::string response;
            const auto line=peasants.chatter({mapX,mapY,mapZ},player,response);
            if (!line.empty()) ui.subtitle(line,response);
            nextChatter=worldSeconds+(line.empty() ? 3 : 28);
        }
        audio.update(ui.titleVisible(), inChurch,
            combat.inBattle() || campaign.current==story::Battle);
        float markerX = 0.0f, markerZ = 0.0f;
        const auto smithPosition = peasants.smithPosition();
        smithQuest.setSmithPosition(smithPosition.x, smithPosition.y, smithPosition.z);
        const auto* step = campaign.objective();
        bool hasMarker = step != nullptr;
        const aiVector3D* questSpeaker=nullptr;
        if (campaign.target()==story::Iron)
            hasMarker = smithQuestAvailable && smithQuest.markerPosition(markerX,markerZ);
        else if (step) {
            markerX = step->place.x;
            markerZ = step->place.z;
            if (step->action==story::Shield && shieldQuest.available()) {
                markerX = shieldQuest.location().x;
                markerZ = shieldQuest.location().z;
            }
        }
        if (campaign.fighting)
            hasMarker=combat.nearestOpponent(mapX,mapZ,markerX,markerZ);
        else if (hasMarker && step && story::conversationStep(*step)) {
            if (story::smith.within(step->place.x,step->place.z,.1f)) {
                if (peasants.smithAvailable()) questSpeaker=&smithPosition;
            } else questSpeaker=campaignScene.speakerAt(step->place);
            if (questSpeaker) {
                markerX=questSpeaker->x;
                markerZ=questSpeaker->z;
            }
        }
        ui.setSpeakerMarker({});
        float degreesFromCentre = 0.0f;
        if (hasMarker) {
            const float bearing = std::atan2(markerX - mapX, mapZ - markerZ);
            degreesFromCentre = std::remainder((bearing - mapYaw) * 57.2957795f, 360.0f);
        }
        const auto recordGain = [&](int type,int amount) {
            if (amount<=0) return;
            campaign.bag.remember(type,amount);
            notify(story::Inventory::describe(campaign.bag.recent.front()));
        };
        earned+=std::max(0,campaign.pennies-previousPurse);
        ui.stats(combat.enemiesDefeated,earned,priorTime+worldSeconds);
        ui.feedback(combat.enemyHealth(),combat.hitBearing()-mapYaw);
        recordGain(story::StackCount,campaign.pennies-previousPurse);
        for (int i=0;i<story::StackCount;++i)
            recordGain(i,campaign.bag.items[i]-previousItems[i]);
        if (active && canWalk && !flying) {
            if (const char* name = explored.visit(mapX, mapZ))
                notify(std::string("Discovered  -  ") + name);
        }
        if (!pickup.empty()) ui.showReward(pickup);
        ui.setQuestMarker(hasMarker, degreesFromCentre, markerX, markerZ);
        ui.navigation(mapX,mapZ,mapYaw);
        const char* objective = step ? step->task : nullptr;
        if (campaign.target()==story::Iron && smithQuestAvailable)
            objective = smithQuest.objective(banditsRemaining>0,combat.nearCamp());
        if (awaitingLaneExit && campaign.watchAmbush()) objective="Leave the lane, then return to Kit";
        std::string combatObjective;
        if (campaign.fighting) {
            combatObjective=std::string("Defeat your opponents     ")+SDL_GetScancodeName(ui.binding(SDL_SCANCODE_R))+"  Withdraw";
            objective=combatObjective.c_str();
        }
        ui.setInventoryAccess(canWalk && !flying,canSell());
        ui.setQuestStatus(objective,
            worldSeconds < questMessageUntil ? questMessage : nullptr,
            smithQuest.hasSword());
        if (ui.titleVisible()) {
            ui.draw(0, false);
            SDL_GL_SwapWindow(window);
            SDL_Delay(15);
            continue;
        }
        if (ui.mapVisible()) {
            ui.draw(mapYaw, false, mapX, mapZ);
            SDL_GL_SwapWindow(window);
            SDL_Delay(15);
            continue;
        }

        //W and S also update the sword preview distance for the fallback draw.
        const float cameraSpeed = 1.5f;

        if (keys[ui.binding(SDL_SCANCODE_W)]) {
            cameraZ -= cameraSpeed * deltaTime;
        }

        if (keys[ui.binding(SDL_SCANCODE_S)]) {
            cameraZ += cameraSpeed * deltaTime;
        }

        if (cameraZ < 1.2f) cameraZ = 1.2f;
        if (cameraZ > 8.0f) cameraZ = 8.0f;

        glClearColor(0.08f, 0.18f, 0.32f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); 

        glUseProgram(shaderProgram);

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, swordTexture);
        glUniform1i(baseColorLocation, 0);  //the sampler reads texture unit 0.
        glUniform1i(useTextureLocation, swordTexture != 0);

        glUniform1f(cameraZLocation, cameraZ);

        glBindVertexArray(vao);

        int pixelWidth = 0;
        int pixelHeight = 0;
        float aspect = 960.0f / 540.0f;

        //use the framebuffer size so projection and viewport agree after resizing.
        if (SDL_GetWindowSizeInPixels(window, &pixelWidth, &pixelHeight)
            && pixelWidth > 0 && pixelHeight > 0) {
            glViewport(0, 0, pixelWidth, pixelHeight);
            aspect = static_cast<float>(pixelWidth) / pixelHeight;
            glUniform1f(aspectLocation, aspect);

        }

        const float seconds = static_cast<float>(worldSeconds);
        glUniform1f(yawLocation, seconds * 0.8f);

        //both previews share the shader program. This uniform selects the map path.

        glUniform1i(mapPreviewLocation, showMap);

        if (showMap) {
            glUniform1i(useTextureLocation, 0);
            glUniform1f(skyTimeLocation, seconds);
            

            const float slope=ui.verticalSlope();
            glUniform1f(slopeLocation,slope);
            map.viewSlope=grass.viewSlope=fieldCrops.viewSlope=slope;
            const float verticalBob = locomotion.verticalBob()*ui.bobScale();
            const float horizontalBob = locomotion.lateralBob()*ui.bobScale();

            // Camera right vector for the current yaw.
            const float rightX = std::cos(mapYaw);
            const float rightZ = -std::sin(mapYaw);

            const float bobbedEyeX = mapX + rightX * horizontalBob;
            const float bobbedEyeY = mapY + verticalBob;
            const float bobbedEyeZ = mapZ + rightZ * horizontalBob;

            map.clearHighlights();
            if (active && canWalk && !flying && ui.hudVisible()) {
                if (focus.door) doors.highlightNearest(map,player);
                LookTarget target(bobbedEyeX,bobbedEyeY,bobbedEyeZ,mapYaw,mapPitch,slope);
                const auto consider = [&](const aiVector3D& pos,const char* name,float top=1.89f) {
                    target.consider(pos.x,pos.y,pos.z,name,top);
                };
                campaignScene.visitSpeakers(consider);
                peasants.visitResidents(consider);
                combat.visitFighters(consider);
                const auto clearSight=[&](float x,float y,float z) {
                    return player.clearMeleePath({bobbedEyeX,bobbedEyeY,bobbedEyeZ},{x,y,z});
                };
                ui.setPersonName(target.visible(clearSight));
                for (const auto& sign : signs) {
                    const auto& p=sign.position;
                    if (std::hypot(p.x-mapX,p.z-mapZ)>9) continue;
                    auto marker=target.speakerMarker(p.x,p.y,p.z,2.15f,aspect,clearSight);
                    const auto& dest=exploration::travelPoints[sign.stop];
                    if (marker.opacity>0) ui.roadSign(marker,std::string(dest.name)+"    "+
                        std::to_string(int(std::hypot(dest.x-p.x,dest.z-p.z)))+" m");
                }
                if (!campaign.fighting) {
                    std::vector<story::Point> marked;
                    for (int id=story::Forge;id<story::Count;++id) {
                        if (id==campaign.target() || campaign.status(id)!=story::Status::Available) continue;
                        const auto& first=story::book[id].steps.front();
                        const auto p=first.place;
                        if (!story::conversationStep(first) || !p.within(mapX,mapZ,30)) continue;
                        const auto* pos=story::smith.within(p.x,p.z,.1f) ?
                            (peasants.smithAvailable() ? &smithPosition : nullptr) : campaignScene.speakerAt(p);
                        if (!pos || pos==questSpeaker || std::any_of(marked.begin(),marked.end(),
                            [&](story::Point other){ return p.within(other.x,other.z,.2f); })) continue;
                        marked.push_back(p);
                        ui.addOffer(target.speakerMarker(pos->x,pos->y,pos->z,story::Scene::speakerHeight(p),aspect,clearSight),id,
                            std::hypot(pos->x-mapX,pos->z-mapZ));
                    }
                    if (step && !questSpeaker && hasMarker && !step->enemies &&
                        !story::conversationStep(*step) && step->action!=story::Reach &&
                        std::hypot(markerX-mapX,markerZ-mapZ)<12) {
                        float floor;
                        if (player.sampleStandingGround(markerX,markerZ,floor)) {
                            const auto mark=target.speakerMarker(markerX,floor,markerZ,.7f,aspect,clearSight);
                            ui.highlight(mark);
                            if (mark.opacity>0) campaignScene.highlightClue(campaign,map);
                        }
                    }
                }
                if (questSpeaker) {
                    ui.setSpeakerMarker(target.speakerMarker(markerX,questSpeaker->y,markerZ,
                        story::Scene::speakerHeight(step->place),aspect,clearSight));
                }
            } else ui.setPersonName("");

            glUniform3f(mapEyeLocation, bobbedEyeX, bobbedEyeY, bobbedEyeZ);
            glUniform1f(mapYawLocation, mapYaw);
            glUniform1f(mapPitchLocation, mapPitch);


            groundDetail.update(mapX, mapZ);

            float groundHeight = 0.45f;
            player.sampleTerrain(mapX, mapZ, groundHeight);
            groundHeight = std::max(groundHeight, 0.45f);
            const float altitude = std::max(0.0f, mapY - groundHeight);
            const float lead = std::min(std::max(altitude - 12.0f, 0.0f), 230.0f) * std::cos(mapPitch);
            aiVector3D shadowFocus(mapX + std::sin(mapYaw) * lead, groundHeight,
                mapZ - std::cos(mapYaw) * lead);
            if (lead > 0.0f) player.sampleTerrain(shadowFocus.x, shadowFocus.z, shadowFocus.y);
            map.animate(worldSeconds);
            sunShadows.render(map, modelLocation, shadowFocus, altitude, ui.shadows());

            fire.apply(aiVector3D(bobbedEyeX, bobbedEyeY, bobbedEyeZ));
            map.draw(modelLocation, mapTintLocation, mapTextureModeLocation,
                aiVector3D(bobbedEyeX, bobbedEyeY, bobbedEyeZ), mapYaw, mapPitch,
                aspect, pixelWidth, pixelHeight, ui.viewDistance());
            if (shieldQuest.available() && campaign.current==story::Watch && campaign.progress[story::Watch]>=1) shield.drawPickup(shieldQuest.location());
            fieldCrops.draw({bobbedEyeX, bobbedEyeY, bobbedEyeZ}, mapYaw, mapPitch, aspect, ui.grassDistance());
            grass.draw(player, physx::PxVec3(mapX, mapY, mapZ),
                mapYaw, mapPitch, aspect, grassPassLocation, grassTimeLocation, seconds, ui.grassDistance());

            // Draw at the far plane so the depth test keeps the sky behind the world.
            glBindVertexArray(vao);
            glDepthMask(GL_FALSE);
            glDepthFunc(GL_LEQUAL);
            glUniform1i(skyPassLocation, 1);
            glDrawArrays(GL_TRIANGLES, 0, 3);
            glUniform1i(skyPassLocation, 0);
            glDepthFunc(GL_LESS);
            glDepthMask(GL_TRUE);
            map.drawWindows(modelLocation, mapTextureModeLocation, {bobbedEyeX, bobbedEyeY, bobbedEyeZ});
            map.flames.draw({bobbedEyeX, bobbedEyeY, bobbedEyeZ},campaignScene.fires);
            blood.draw({bobbedEyeX, bobbedEyeY, bobbedEyeZ}, mapYaw, mapPitch);
            if (canWalk && !flying && !ui.talking()) {
                glClear(GL_DEPTH_BUFFER_BIT);
                glUniform1i(mapPreviewLocation, 0);
                if (swordDeployment > 0.0f) {
                    const float swing = combat.swingAngle();
                    const float stow = 1.0f - easeDeployment(swordDeployment);
                    const float guard = combat.guardPose() * (1.0f - easeDeployment(shieldDeployment));
                    const float bobScale = 1.0f - 0.55f * guard;
                    const aiVector3D ready(0.24f * aspect - 0.36f * swing, 0.015f, -1.11f);
                    const aiVector3D guarding(0.13f * aspect, -0.025f, -1.01f);
                    const aiVector3D atHip(0.48f * aspect, -1.65f, -1.11f);
                    const auto held = ready + (guarding - ready) * guard;
                    aiMatrix4x4 translation, roll, yaw, pitch, bladeScale;
                    aiMatrix4x4::Translation(held + (atHip - held) * stow +
                        aiVector3D(1.5f * horizontalBob, verticalBob, 0.0f) * (bobScale * (1.0f - stow)),
                        translation);
                    aiMatrix4x4::RotationZ((0.349066f + swing) * (1.0f - guard) +
                        1.169371f * guard + 3.0f * horizontalBob * bobScale - 1.05f * stow, roll);
                    aiMatrix4x4::RotationY(-0.314159f + 0.35f * stow, yaw);
                    aiMatrix4x4::RotationX(-0.331613f + 0.50f * stow, pitch);
                    aiMatrix4x4::Scaling({0.49f, 0.49f, 0.49f}, bladeScale);
                    const auto pose = translation * roll * yaw * pitch;
                    const auto swordModel = pose * bladeScale;
                    glUniformMatrix4fv(modelLocation, 1, GL_TRUE, &swordModel.a1);
                    glBindVertexArray(vao);
                    glActiveTexture(GL_TEXTURE0);
                    glBindTexture(GL_TEXTURE_2D, swordTexture);
                    glUniform1i(useTextureLocation, swordTexture != 0);
                    glUniform1i(heldSwordLocation, 1);
                    glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT, nullptr);
                    glUniform1i(heldSwordLocation, 0);

                    // Seat the fist at the centre of the leather grip in the sword mesh.
                    aiMatrix4x4 grip, handScale;
                    aiMatrix4x4::Translation(bladeScale * aiVector3D(0.0f, -0.737f, 0.0f) +
                        aiVector3D(0.010f, 0.0f, 0.019f), grip);
                    aiMatrix4x4::Scaling({0.76f, 0.76f, 0.76f}, handScale);
                    hands.drawGrip(pose * grip * handScale, false);
                } else {
                    hands.draw(combat.punchExtension(), combat.punchingLeft(),
                        combat.guardPose() * (1.0f - easeDeployment(shieldDeployment)),
                        verticalBob, horizontalBob, shieldDeployment > 0.0f);
                }
                if (shieldDeployment > 0.0f) shield.draw(combat.guardPose(), combat.shieldRecoil(),
                    aspect, verticalBob, horizontalBob, hands, easeDeployment(shieldDeployment));
                glUniform1i(mapPreviewLocation, 1);
            }
        }
        else {
            glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT, nullptr);
        }

        ui.draw(mapYaw, showMap, mapX, mapZ, !flying ? locomotion.staminaFraction() : -1.0f, &activity);
        SDL_GL_SwapWindow(window);
        if (!active) SDL_Delay(10);
    }

    //release GPU buffers while the OpenGL context is still active.
    glDeleteVertexArrays(1, &vao);
    glDeleteBuffers(1, &vbo);
    glDeleteBuffers(1, &ebo);
    glDeleteTextures(1, &swordTexture);
    hands.release();
    shield.release();
    groundDetail.release();
    cloudField.release();
    sunShadows.release();
    grass.release();
    smithyTrail.release();
    fieldCrops.release();
    blood.release();
    map.release();
    glUseProgram(0);
    glDeleteProgram(shaderProgram);
    return saveWorldUnavailable ? "Could not load the saved world" : nullptr;
}
