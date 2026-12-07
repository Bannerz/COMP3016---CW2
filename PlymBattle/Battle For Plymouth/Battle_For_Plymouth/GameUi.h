#pragma once

#include "UiCanvas.h"

#include <SDL3/SDL.h>

class GameAudio;

class GameUi {
public:
    struct TravelPoint {
        const char* name;
        const char* description;
        float x, feetY, z, yaw;
        float u, v;
        bool terrainArrival = false;
    };

private:
    enum class Screen { Title, Play, Pause, Options, Map };
    struct Picture {
        GLuint texture = 0;
        float aspect = 1;
        int pixelWidth = 0;
    };
    SDL_Window* window;
    UiCanvas& canvas;
    GameAudio& audio;
    Picture titleLogo;
    GLuint menuButtonTexture = 0;
    GLuint menuPlateTexture = 0;
    Screen screen = Screen::Title;
    Screen optionsParent = Screen::Title;
    Screen mapParent = Screen::Play;
    bool ready = false;
    bool quit = false;
    bool verticalSync = true;
    bool fpsEnabled = false;
    int sensitivity = 100;
    int viewSetting = 2;
    int grassSetting = 2;
    bool shadowsEnabled = true;
    int musicVolume = 100;
    bool musicMuted = false;
    int selected = 0;
    float fps = 0;
    float seconds = 0;
    unsigned frames = 0;
    std::string settingsPath;
    const char* interactionPrompt = nullptr;
    const char* questObjective = nullptr;
    const char* questMessage = nullptr;
    bool swordCarried = false;
    bool stampCarried = false;
    float health = 1.0f;
    float damageFlash = 0.0f;
    int campBandits = 0;
    bool swordReady = false;
    bool combatReady = false;
    bool meleeHit = false;
    const char* guardFeedback = nullptr;
    const char* crimeStatus = nullptr;
    GLuint compassMarkerTexture = 0;
    GLuint mapTexture = 0;
    GLuint mapFrameTexture = 0;
    bool mapLoadAttempted = false;
    bool mapAvailable = false;
    bool travelAvailable = false;
    bool travelFailed = false;
    bool mapDragging = false;
    int mapSelection = -1;
    float mapZoom = 1.0f;
    float mapCentreU = 0.5f, mapCentreV = 0.5f;
    const TravelPoint* travelRequest = nullptr;

    void change(Screen next);
    void activate(int direction = 1);
    void applySync();
    void applyAudio();
    void save() const;
    int rowCount() const;
    UiRect itemRect(int index) const;
    void compass(float width, float scale, float yaw);
    void openMap();
    void handleMap(const SDL_Event& event);
    void requestTravel();
    void drawMap(float width, float height, float worldX, float worldZ, float yaw);
    void drawMenuPlate(UiRect rect, float scale, float borderSize = 30.0f);
    UiRect mapImageRect() const;

	bool questMarkerVisible = false;
	float questMarkerDegrees = 0.0f;
    float questMarkerX = 0.0f;
    float questMarkerZ = 0.0f;

public:
    GameUi(SDL_Window* window, UiCanvas& canvas, GameAudio& audio)
        : window(window), canvas(canvas), audio(audio) {}
    void startupSplash();
    void create();
    void release();
    bool handle(const SDL_Event& event);
    bool playing() const { return screen == Screen::Play; }
    bool mapVisible() const { return screen == Screen::Map; }
    bool titleVisible() const { return screen == Screen::Title || (screen == Screen::Options && optionsParent == Screen::Title); }
    bool wantsQuit() const { return quit; }
    float lookMultiplier() const { return sensitivity / 100.0f; }
    float viewDistance() const;
    float grassDistance() const;
    bool shadows() const { return shadowsEnabled; }
    void worldReady(bool canShowMap = false, bool canTravel = false);
    const TravelPoint* takeTravelRequest();
    void finishTravel(bool arrived);
    void updateFps(float elapsed);
    void setInteractionPrompt(const char* prompt) { interactionPrompt = prompt; }

    void setQuestMarker(bool visible, float degreesFromCentre, float x, float z) {
        questMarkerVisible = visible;
        questMarkerDegrees = degreesFromCentre;
        questMarkerX = x;
        questMarkerZ = z;
    }

    void setQuestStatus(const char* objective, const char* message, bool hasSword, bool hasStamp) {
        questObjective = objective;
        questMessage = message;
        swordCarried = hasSword;
        stampCarried = hasStamp;
    }
    void setCombatStatus(float healthFraction, float damageFeedback, int remaining, bool onFoot, bool drawn,
        bool hit, const char* guardMessage, const char* wantedMessage) {
        health = healthFraction;
        damageFlash = damageFeedback;
        campBandits = remaining;
        swordReady = drawn;
        combatReady = onFoot;
        meleeHit = hit;
        guardFeedback = guardMessage;
        crimeStatus = wantedMessage;
    }

    void draw(float yaw, bool showCompass, float worldX = 0.0f, float worldZ = 0.0f,
        float staminaFraction = -1.0f);
};
