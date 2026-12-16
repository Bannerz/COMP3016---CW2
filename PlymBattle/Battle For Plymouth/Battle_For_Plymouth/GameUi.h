#pragma once

#include "UiCanvas.h"
#include "Exploration.h"
#include "Conversation.h"

#include <SDL3/SDL.h>
#include <utility>

class GameAudio;
namespace story { struct Activity; }

class GameUi {
public:
    enum class StartRequest { None, NewGame, LoadGame };
    using TravelPoint = exploration::TravelPoint;

private:
    enum class Screen { Title, Play, Pause, Options, Map, Journal, Inventory, Dialogue };
    int page = 0;
    float completionTime = 0;
    std::string completion;
    std::string inventoryNotice, reward;
    story::Conversation dialogue;
    story::Reply pendingReply = story::Reply::Idle;
    bool talkPrompt = false;
    int requestedItem = -1;
    float rewardTime = 0;
    story::Campaign* campaign = nullptr;
    enum class MenuAction { Resume, NewGame, LoadGame, SaveGame, Map, Options, Title, Quit };
    struct Picture {
        GLuint texture = 0;
        float aspect = 1;
    };
    SDL_Window* window;
    SDL_Cursor* menuCursor = nullptr;
    UiCanvas& canvas;
    GameAudio& audio;
    Picture titleArtwork;
    GLuint menuButtonTexture = 0;
    GLuint menuPlateTexture = 0;
    Screen screen = Screen::Title;
    Screen optionsParent = Screen::Title;
    Screen mapParent = Screen::Play;
    bool ready = false;
    bool loadAvailable = false;
    bool saveRequested = false;
    StartRequest requestedStart = StartRequest::None;
    const char* menuNotice = nullptr;
    bool quit = false;
    bool verticalSync = true;
    bool fpsEnabled = false;
    int sensitivity = 100;
    int viewSetting = 2;
    int grassSetting = 2;
    bool shadowsEnabled = true;
    int musicVolume = 100, effectsVolume = 100;
    bool musicMuted = false;
    int selected = 0;
    float fps = 0;
    float seconds = 0;
    unsigned frames = 0;
    std::string settingsPath;
    std::string personName;
    const char* interactionPrompt = nullptr;
    const char* questObjective = nullptr;
    UiCanvas::TextBlock objectiveText, messageText, rewardText, completionText, speechText;
    std::vector<UiCanvas::TextBlock> replyText;
    float replyWidth = 403;
    std::array<GLuint,story::StackCount+3> itemIcons{};
    const char* inventoryBlockReason() const;
    bool canUseItems = false, canTrade = false;
    const char* questMessage = nullptr;
    bool swordCarried = false;
    float health = 1.0f;
    float armourCondition = -1.0f;
    float shieldCondition = -1.0f;
    float damageFlash = 0.0f;
    int campBandits = 0;
    bool swordReady = false;


    bool combatReady = false;
    bool meleeHit = false;
    bool targetLocked = false;
    bool crouched = false;
    bool lowCeiling = false;
    UiCanvas::Eye eye = UiCanvas::Eye::Closed;
    bool surpriseHit = false;
    const char* guardFeedback = nullptr;
    const char* crimeStatus = nullptr;
    GLuint compassMarkerTexture = 0;
    GLuint mapTexture = 0, fogTexture = 0;
    const exploration::Progress* explored = nullptr;
    void updateFog();
    void selectDestination(int index);
    UiRect mapPin(int index) const;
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
    MenuAction menuAction(int index) const;
    bool confirmRestart(const char* action) const;
    void drawTitleBackground(float width, float height);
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
    void showCompletion(const char* title) {
        completion = std::string("Completed    ") + title;
        completionTime = 5;
    }
    int takeItemRequest() {
        const int item = requestedItem;
        requestedItem = -1;
        return item;
    }
    void setInventoryAccess(bool onFoot, bool trading) {
        canUseItems=onFoot;
        canTrade=onFoot && trading;
    }
    void inventoryResult(const std::string& message) { inventoryNotice = message; }
    void showReward(const std::string& message) {
        reward = message;
        rewardTime = 4;
    }
    void updateStory(float dt) {
        rewardTime -= dt;
        completionTime -= dt;

    }
    void bindCampaign(story::Campaign& state, const exploration::Progress& progress) {
        explored = &progress;
        mapZoom = 1;
        mapCentreU = mapCentreV = .5f;
        campaign = &state;
        requestedItem = -1;
        rewardTime = 0;
    }
    bool playing() const { return screen == Screen::Play; }
    bool mapVisible() const { return screen == Screen::Map; }
    bool titleVisible() const { return screen == Screen::Title || (screen == Screen::Options && optionsParent == Screen::Title); }
    bool wantsQuit() const { return quit; }
    void requestQuit() { quit = true; }
    bool startRequested() const { return requestedStart != StartRequest::None; }
    StartRequest takeStartRequest();
    bool takeSaveRequest();
    void setLoadAvailable(bool available) { loadAvailable = available; }
    void showMenuNotice(const char* notice) { menuNotice = notice; }
    float lookMultiplier() const { return sensitivity / 100.0f; }
    float viewDistance() const;
    float grassDistance() const;
    bool shadows() const { return shadowsEnabled; }
    void worldReady(bool canShowMap = false, bool canTravel = false);
    void worldClosed();
    const TravelPoint* takeTravelRequest();
    void finishTravel(bool arrived);
    void updateFps(float elapsed);
    void setSneakStatus(bool low, bool blocked, bool detected, bool searching, bool bonus) {
        crouched = low;
        lowCeiling = blocked;
        eye = detected ? UiCanvas::Eye::Open : searching ? UiCanvas::Eye::Half : UiCanvas::Eye::Closed;
        surpriseHit = bonus;
    }
    void setPersonName(const char* name) { personName = name; }
    void setInteractionPrompt(const char* prompt, bool talk=false) {
        interactionPrompt = prompt;
        talkPrompt = talk;
    }
    bool talking() const { return screen==Screen::Dialogue; }
    void beginDialogue(story::Conversation menu) {
        dialogue = std::move(menu);
        pendingReply = story::Reply::Idle;
        change(Screen::Dialogue);
    }
    story::Service dialogueService() const { return dialogue.service; }
    story::Reply takeReply() {
        auto choice=pendingReply;
        pendingReply=story::Reply::Idle;
        return choice;
    }
    void respond(story::Reply reply,const std::string& line) {
        dialogue.answer(reply,line);
        selected=int(dialogue.topics.size())-1;
    }
    void answerLocal() { respond(story::Reply::Local,dialogue.local); }
    void endDialogue() { change(Screen::Play); }
    void setShieldStatus(float condition) { shieldCondition = condition; }
    void setArmourStatus(float condition) {

        armourCondition = condition;
    }

    void setQuestMarker(bool visible, float degreesFromCentre, float x, float z) {
        questMarkerVisible = visible;
        questMarkerDegrees = degreesFromCentre;
        questMarkerX = x;
        questMarkerZ = z;
    }

    void setQuestStatus(const char* objective, const char* message, bool hasSword) {
        questObjective = objective;
        questMessage = message;
        swordCarried = hasSword;
    }
    void setCombatStatus(float healthFraction, float damageFeedback, int remaining, bool onFoot, bool drawn,
        bool hit, bool locked, const char* guardMessage, const char* wantedMessage) {
        health = healthFraction;
        damageFlash = damageFeedback;
        campBandits = remaining;
        swordReady = drawn;
        combatReady = onFoot;
        meleeHit = hit;
        targetLocked = locked;
        guardFeedback = guardMessage;
        crimeStatus = wantedMessage;
    }

    void draw(float yaw, bool showCompass, float worldX = 0.0f, float worldZ = 0.0f,
        float staminaFraction = -1.0f, const story::Activity* activity = nullptr);
};
