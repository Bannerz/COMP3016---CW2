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
#include "LoadingScreen.h"
#include "GameUi.h"
#include "GameAudio.h"

#include "SmithQuest.h"
#include "CampCombat.h"
#include "BloodSpray.h"
#include "FirstPersonHands.h"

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

//load the sword preview image from a separate BMP and upload it to the GPU.
GLuint loadTexture(const char* path)
{
    SDL_Surface* bmp = SDL_LoadBMP(path);
    if (!bmp) {
        std::fprintf(stderr, "Texture load failed: %s\n", SDL_GetError());
        return 0;
    }

    SDL_Surface* rgba = SDL_ConvertSurface(bmp, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(bmp);
    if (!rgba) {
        std::fprintf(stderr, "Texture conversion failed: %s\n", SDL_GetError());
        return 0;
    }

    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);

    //SDL gives the byte stride between rows. OpenGL wants the stride in RGBA pixels.
    glPixelStorei(GL_UNPACK_ROW_LENGTH, rgba->pitch / 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, rgba->w, rgba->h, 0,
        GL_RGBA, GL_UNSIGNED_BYTE, rgba->pixels);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);

    //smaller copies reduce shimmering when the sword is far from the camera.
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    SDL_DestroySurface(rgba);
    return texture;
}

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
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY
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
    ChurchAudioZone church;
    ui.startupSplash();
    if (!ui.wantsQuit()) {
        ui.create();
        audio.update(true);
        audio.start();
    }
    while (!ui.playing() && !ui.wantsQuit()) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) ui.handle(event);
        if (!ui.playing() && !ui.wantsQuit()) {
            ui.draw(0, false);
            SDL_GL_SwapWindow(window);
            SDL_Delay(15);
        }
    }
    SDL_GL_SetSwapInterval(0);
    LoadingScreen loading(uiCanvas, window);
    if (ui.wantsQuit() || !loading.update(0.025f, true)) {
        audio.stop();
        loading.release();
        ui.release();
        uiCanvas.release();
        SDL_GL_DestroyContext(context);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 0;
    }

    GLuint vertexShader = compileShader(GL_VERTEX_SHADER, "assets/shaders/basic.vert");
    GLuint fragmentShader = compileShader(GL_FRAGMENT_SHADER, "assets/shaders/basic.frag");

    //link the compiled stages into a single program that can be bound for drawing.
    GLuint shaderProgram = glCreateProgram();
    glAttachShader(shaderProgram, vertexShader);
    glAttachShader(shaderProgram, fragmentShader);
    glLinkProgram(shaderProgram);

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
    GLint swordSwingLocation = glGetUniformLocation(shaderProgram, "uSwordSwing");
    GLint swordGuardLocation = glGetUniformLocation(shaderProgram, "uSwordGuard");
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
                    swordTexture = loadTexture("assets/weapons/Sword_BaseColor.bmp");
                }
            }
        }
    }

    GLint baseColorLocation = glGetUniformLocation(shaderProgram, "uBaseColor");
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
                if (packedWorld) world.preload(map, startX, startZ, 145.0f, [&] {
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
            map.loadWaterDepth("assets/world/terrain.bin");
            map.loadForestCard(L"assets/terrain/Forest_Impostor.png");
            map.loadBushCard(L"assets/terrain/Bush_Impostors.png");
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
            peasants.load(map, player);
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

    if (loading.update(1.0f, true)) ui.worldReady(showMap, canWalk);
    loading.release();

    bool flying = true;

    constexpr float eyeHeight = 1.65f;
    constexpr float flySpeed = 60.0f;
    PlayerLocomotion locomotion;

    constexpr Uint64 jumpBufferMs = 150;
    Uint64 jumpQueuedUntil = 0;

    Uint64 previousCounter = SDL_GetPerformanceCounter();
    const double counterToSeconds = 1.0 / SDL_GetPerformanceFrequency();
    double worldSeconds = 0;


    SmithQuest smithQuest;
    using QuestInteraction = SmithQuest::Interaction;
    const bool smithQuestAvailable = peasants.smithLoaded() && campLoaded && swordModelLoaded;
    bool swordDrawn = false;
    const char* questMessage = nullptr;
    double questMessageUntil = 0.0;


    //each frame processes input, updates the camera, draws and presents the result.
    while (!loading.closed() && !ui.wantsQuit()) {
        SDL_Event event;

        bool jumpPressed = false;
        bool attackPressed = false;

        while (SDL_PollEvent(&event)) {
            if (ui.handle(event)) continue;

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
                    mapYaw += event.motion.xrel * sensitivity;
                    mapPitch += event.motion.yrel * sensitivity;

                    //keep the camera from pitching through vertical and flipping over.
                    if (mapPitch < -1.55f) mapPitch = -1.55f;
                    if (mapPitch > 1.55f) mapPitch = 1.55f;
                }



                if (canWalk && event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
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
                    if (event.key.scancode == SDL_SCANCODE_SPACE && !flying) {
                        jumpPressed = true;
                    }

                    if (event.key.scancode == SDL_SCANCODE_1 && smithQuest.hasSword()) {
                        swordDrawn = !swordDrawn;
                        combat.cancelSwing();
                        attackPressed = false;
                    }
                    if (event.key.scancode == SDL_SCANCODE_E && !flying) {
                        QuestInteraction interaction = QuestInteraction::None;
                        if (smithQuestAvailable) {
                            const auto feet = player.feet();
                            interaction = smithQuest.interactAt(feet.x, feet.y, feet.z, campY,
                                combat.remaining() > 0, peasants.smithAvailable());
                        }
                        switch (interaction) {
                        case QuestInteraction::BorrowSword:
                            swordDrawn = true;
                            combat.cancelSwing();
                            attackPressed = false;
                            questMessage = "Smith: Bring back my maker's stamp. Follow the red trail marks west.";
                            break;
                        case QuestInteraction::SearchChest:
                            questMessage = "You found the smith's maker's stamp.";
                            break;
                        case QuestInteraction::ChestGuarded:
                            questMessage = "Defeat the bandits before searching the chest.";
                            break;
                        case QuestInteraction::ReturnStamp:
                            questMessage = "The Smith's Debt complete. The sword is yours.";
                            break;
                        case QuestInteraction::None:
                            doors.toggleNearest(map, player);
                            break;
                        }
                        if (interaction != QuestInteraction::None) questMessageUntil = worldSeconds + 7.0;
                    }
                }

              
            }
        }
        if (ui.wantsQuit()) break;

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
            ui.finishTravel(arrived);
        }

        const Uint64 now = SDL_GetTicks();
        const Uint64 frameCounter = SDL_GetPerformanceCounter();
        const float frameTime = static_cast<float>((frameCounter - previousCounter) * counterToSeconds);
        previousCounter = frameCounter;
        const bool active = ui.playing();
        const bool canUseCombat = active && canWalk && !flying && !arrived &&
            SDL_GetWindowRelativeMouseMode(window);
        combat.setGuard(canUseCombat && (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_RMASK) != 0,
            swordDrawn);
        if (canUseCombat && attackPressed) combat.startSwing(locomotion, swordDrawn);
        const float deltaTime = active && !arrived ? frameTime : 0.0f;
        worldSeconds += deltaTime;
        ui.updateFps(frameTime);

        if (active) doors.update(deltaTime, map, player);
        const char* interactionPrompt = nullptr;
        if (active && canWalk && !flying) {
            const auto feet = player.feet();
            const auto interaction = smithQuestAvailable ?
                smithQuest.interactionAt(feet.x, feet.y, feet.z, campY, combat.remaining() > 0,
                    peasants.smithAvailable()) :
                QuestInteraction::None;
            switch (interaction) {
            case QuestInteraction::BorrowSword: interactionPrompt = "Talk to smith"; break;
            case QuestInteraction::SearchChest: interactionPrompt = "Search chest"; break;
            case QuestInteraction::ChestGuarded: interactionPrompt = "Chest guarded"; break;
            case QuestInteraction::ReturnStamp: interactionPrompt = "Return stamp"; break;
            case QuestInteraction::None:
                if (doors.inRange(player)) interactionPrompt = "Interact";
                break;
            }
        }
        ui.setInteractionPrompt(interactionPrompt);

        if (!active || flying) {
            jumpQueuedUntil = 0;
        }
        else if (jumpPressed) {
            jumpQueuedUntil = now + jumpBufferMs;
        }

        const bool* keys = SDL_GetKeyboardState(nullptr);
        const bool sprintHeld = keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT];
        const float movementDt = std::min(deltaTime, 0.1f);
        float groundSpeed = 0.0f;
        float sprintSeconds = 0.0f;
        bool jumped = false;

        if (active && showMap) {
            float turn = 0.0f;
            if (keys[SDL_SCANCODE_LEFT])  turn -= 1.0f;
            if (keys[SDL_SCANCODE_RIGHT]) turn += 1.0f;
            mapYaw += turn * 1.2f * deltaTime;

            float forward = 0.0f;
            float strafe = 0.0f;
            if (keys[SDL_SCANCODE_W]) forward += 1.0f;
            if (keys[SDL_SCANCODE_S]) forward -= 1.0f;
            if (keys[SDL_SCANCODE_D]) strafe += 1.0f;
            if (keys[SDL_SCANCODE_A]) strafe -= 1.0f;

            // Turn forward and strafe input into movement on the horizontal XZ plane.
            float moveX = std::sin(mapYaw) * forward + std::cos(mapYaw) * strafe;
            float moveZ = -std::cos(mapYaw) * forward + std::sin(mapYaw) * strafe;

            if (flying) {
                if (canWalk && (combat.hasMovingRagdolls() || peasants.hasMovingRagdolls()))
                    player.updateWhileFlying(movementDt);
                const float moveY = static_cast<float>(keys[SDL_SCANCODE_SPACE])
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

                const bool grounded = player.isGrounded();
                jumped = grounded && movementDt > 1e-6f && now < jumpQueuedUntil;
                const bool sprinting = grounded && !jumped && forward > 0.0f
                    && !combat.isGuarding() && locomotion.wantsSprint(sprintHeld);
                if (jumped) jumpQueuedUntil = 0;

                const float speed = sprinting ? PlayerLocomotion::sprintSpeed : PlayerLocomotion::walkSpeed;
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
            if (showMap && canWalk)
                peasants.update(movementDt, {mapX, mapY - eyeHeight, mapZ}, !flying, player, map);
        }

        blood.update(movementDt);
        if (canWalk) {
            combat.update(movementDt, !flying, {mapX, mapY - eyeHeight, mapZ},
                eyeHeight, mapYaw, mapPitch, player, map, peasants, locomotion);
            aiVector3D hitPoint, hitDirection;
            if (combat.takeHitEffect(hitPoint, hitDirection)) blood.burst(hitPoint, hitDirection);
            if (combat.defeated()) {
                const bool campFight = combat.nearCamp() && combat.remaining() > 0;
                const bool retreated = combat.recoverFromDefeat(player, map);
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
                questMessage = campFight ? "The bandits regroup at camp." : "You recover after the fight.";
                questMessageUntil = worldSeconds + 7.0;
            }
            if (active) syncNpcBodies();
        }
        if (smithQuestAvailable && !peasants.smithAlive() && smithQuest.fail()) {
            ui.setInteractionPrompt(nullptr);
            questMessage = "The Smith's Debt failed. The blacksmith is dead.";
            questMessageUntil = worldSeconds + 7.0;
        }
        const int banditsRemaining = combat.remaining();
        ui.setCombatStatus(combat.healthFraction(), combat.damageFeedback(),
            combat.nearCamp() && banditsRemaining > 0 ? banditsRemaining : 0,
            canWalk && !flying, swordDrawn, combat.landedHit(), combat.guardFeedback(), combat.crimeStatus());
        if (active && showMap && packedWorld)
            world.update(map, mapX, mapZ, ui.viewDistance() + 80.0f);
        audio.update(ui.titleVisible(), !flying && church.contains(mapX, mapY - eyeHeight, mapZ),
            combat.inBattle());
        float markerX = 0.0f, markerZ = 0.0f;
        const auto smithPosition = peasants.smithPosition();
        smithQuest.setSmithPosition(smithPosition.x, smithPosition.y, smithPosition.z);
        const bool hasMarker = smithQuestAvailable && smithQuest.markerPosition(markerX, markerZ);
        float degreesFromCentre = 0.0f;
        if (hasMarker) {
            const float bearing = std::atan2(markerX - mapX, mapZ - markerZ);
            degreesFromCentre = std::remainder((bearing - mapYaw) * 57.2957795f, 360.0f);
        }
        ui.setQuestMarker(hasMarker, degreesFromCentre, markerX, markerZ);
        ui.setQuestStatus(smithQuestAvailable ?
                smithQuest.objective(banditsRemaining > 0, combat.nearCamp()) : nullptr,
            worldSeconds < questMessageUntil ? questMessage : nullptr,
            smithQuest.hasSword(), smithQuest.hasStamp());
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

        if (keys[SDL_SCANCODE_W]) {
            cameraZ -= cameraSpeed * deltaTime;
        }

        if (keys[SDL_SCANCODE_S]) {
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
            

            const float verticalBob = locomotion.verticalBob();
            const float horizontalBob = locomotion.lateralBob();

            // Camera right vector for the current yaw.
            const float rightX = std::cos(mapYaw);
            const float rightZ = -std::sin(mapYaw);

            const float bobbedEyeX = mapX + rightX * horizontalBob;
            const float bobbedEyeY = mapY + verticalBob;
            const float bobbedEyeZ = mapZ + rightZ * horizontalBob;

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
            blood.draw({bobbedEyeX, bobbedEyeY, bobbedEyeZ}, mapYaw, mapPitch);
            if (!flying && swordDrawn) {
                glClear(GL_DEPTH_BUFFER_BIT);
                glBindVertexArray(vao);
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, swordTexture);
                glUniform1i(useTextureLocation, swordTexture != 0);
                glUniform1i(mapPreviewLocation, 0);
                glUniform1i(heldSwordLocation, 1);
                glUniform1f(swordSwingLocation, combat.swingAngle());
                glUniform1f(swordGuardLocation, combat.guardPose());
                glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT, nullptr);
                glUniform1i(heldSwordLocation, 0);
                glUniform1i(mapPreviewLocation, 1);
            } else if (canWalk && !flying) {
                glUniform1i(mapPreviewLocation, 0);
                hands.draw(combat.punchExtension(), combat.punchingLeft(), combat.guardPose(),
                    verticalBob, horizontalBob);
                glUniform1i(mapPreviewLocation, 1);
            }
        }
        else {
            glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT, nullptr);
        }

        ui.draw(mapYaw, showMap, mapX, mapZ, !flying ? locomotion.staminaFraction() : -1.0f);
        SDL_GL_SwapWindow(window);
        if (!active) SDL_Delay(10);
    }

    //release GPU buffers while the OpenGL context is still active.
    glDeleteVertexArrays(1, &vao);
    glDeleteBuffers(1, &vbo);
    glDeleteBuffers(1, &ebo);
    glDeleteTextures(1, &swordTexture);
    hands.release();
    groundDetail.release();
    cloudField.release();
    sunShadows.release();
    grass.release();
    smithyTrail.release();
    fieldCrops.release();
    blood.release();
    map.release();
    ui.release();
    uiCanvas.release();
    audio.stop();
    SDL_GL_DestroyContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
