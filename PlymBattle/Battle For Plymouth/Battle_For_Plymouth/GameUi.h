#pragma once

#include "UiCanvas.h"
#include "LookTarget.h"
#include "Exploration.h"
#include "Conversation.h"

#include <SDL3/SDL.h>
#include <utility>

class GameAudio;
namespace story { struct Activity; }

class GameUi {
public:
    enum class StartRequest { None, NewGame, LoadGame, Checkpoint };
    using TravelPoint = exploration::TravelPoint;

private:
    enum class Screen { Title, Play, Pause, Options, Map, Journal, Inventory, Dialogue, Summary };
    int page = 0, section=0;
    int journalStart(const std::vector<int>& entries) const;
    std::vector<int> journalEntries() const;
    bool hideTracking=false;
    int hiddenQuest=-1;
    Uint64 skipStart=0;
    bool answered=false, confirmBattle=false;
    bool checkpointAvailable=false, hideHud=false, summary=false;
    int kills=0, earnings=0, minutes=0;
    float enemyHealth=-1, attackAngle=0;
    float questDistance=0;
    bool waypoint=false;
    float pinU=0,pinV=0,pinX=0,pinZ=0,pinAngle=0,pinDistance=0,dragX=0,dragY=0;
    float dragTravel=0;
    std::vector<LookTarget::Marker> offers;
    LookTarget::Marker clue;
    LookTarget::Marker sign;
    std::string signText,ambient,ambientReply;
    int offerId=-1;
    float offerRange=3.5f;
    float ambientTime=0;
    float completionTime = 0;
    std::string completion;
    std::string inventoryNotice, reward;
    story::Conversation dialogue;
    story::Reply pendingReply = story::Reply::Idle;
    bool talkPrompt = false;
    int requestedItem = -1;
    float rewardTime = 0;
    story::Campaign* campaign = nullptr;
    enum class MenuAction { Resume, NewGame, LoadGame, SaveGame, Map, Options, Title, Quit, Checkpoint };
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
    int fov=60, bob=100;
    bool sprintToggle=false, editingKeys=false, listening=false;
    inline static constexpr std::array<SDL_Scancode,12> actions{
        SDL_SCANCODE_W, SDL_SCANCODE_S, SDL_SCANCODE_A, SDL_SCANCODE_D, SDL_SCANCODE_SPACE,
        SDL_SCANCODE_C, SDL_SCANCODE_H, SDL_SCANCODE_Q, SDL_SCANCODE_1, SDL_SCANCODE_E,
        SDL_SCANCODE_F, SDL_SCANCODE_R};
    std::array<SDL_Scancode,actions.size()> bindings=actions;
    static bool bindable(SDL_Scancode code);
    const char* keyLabel(SDL_Scancode code) const { return SDL_GetScancodeName(binding(code)); }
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
    LookTarget::Marker speakerMarker;
    std::string promptText;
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
    enum class DisplayMode { Fullscreen, Windowed, Borderless };
    DisplayMode displayMode = DisplayMode::Fullscreen;
    bool setDisplayMode(DisplayMode mode);
    int optionsBackRow() const { return editingKeys ? 13 : 14; }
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
    void showWindow();
    void startupSplash();
    void create();
    void release();
    bool handle(const SDL_Event& event);
    void showCompletion(int id) {
        const auto title=story::book[id].title;
        completion = std::string("Completed    ") + title;
        completionTime = 5;
        if (id==story::Ashes) summary=true;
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
        if (summary && playing()) { summary=false; change(Screen::Summary); }
        if (talking() && skipStart && SDL_GetTicks()-skipStart>=650) {
            skipStart=0;
            if (answered) endDialogue();
        }
        ambientTime-=dt;
        if (ambientTime<=0 && !ambientReply.empty()) {
            ambient=std::move(ambientReply);
            ambientReply.clear();
            ambientTime=3;
        }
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
    void setCheckpoint(bool available) { checkpointAvailable=available; }
    void stats(int defeated,int earned,double played) {
        kills=defeated; earnings=earned; minutes=int(played/60);
    }
    void feedback(float hp,float direction) { enemyHealth=hp; attackAngle=direction; }
    void subtitle(const std::string& line,const std::string& reply) {
        ambient=line; ambientReply=reply; ambientTime=3;
    }
    void addOffer(LookTarget::Marker marker,int id,float range) {
        if (marker.opacity<=0) return;
        offers.push_back(marker);
        if (range<offerRange) { offerId=id; offerRange=range; }
    }
    void roadSign(LookTarget::Marker marker,const std::string& label) { sign=marker; signText=label; }
    void highlight(LookTarget::Marker marker) { clue=marker; }
    void setLoadAvailable(bool available) { loadAvailable = available; }
    void showMenuNotice(const char* notice) { menuNotice = notice; }
    float verticalSlope() const { return std::tan(fov*.00872664626f); }
    float bobScale() const { return bob*.01f; }
    bool hudVisible() const { return !hideHud; }
    bool toggleSprint() const { return sprintToggle; }
    SDL_Scancode binding(SDL_Scancode action) const;
    SDL_Scancode gameplayAction(SDL_Scancode key) const;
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
    void setSpeakerMarker(LookTarget::Marker marker) { speakerMarker=marker; }
    void setPersonName(const char* name) { personName = name; }
    void setInteractionPrompt(const char* prompt, bool talk=false) {
        interactionPrompt = prompt;
        if (prompt && talk && std::string(prompt)=="Door") {
            promptText=std::string("Door      ")+keyLabel(SDL_SCANCODE_F)+"  Talk";
            interactionPrompt=promptText.c_str();
        }
        talkPrompt = talk;
    }
    bool talking() const { return screen==Screen::Dialogue; }
    void beginDialogue(story::Conversation menu) {
        answered=false; skipStart=0; confirmBattle=false;
        dialogue = std::move(menu);
        pendingReply = story::Reply::Idle;
        change(Screen::Dialogue);
    }
    bool battleConfirmed() {
        if (confirmBattle) return true;
        confirmBattle=true;
        dialogue.speech="Sound the alarm? Unfinished preparations will be lost.";
        dialogue.topics={{story::Reply::Leave,"Wait. I need more time."},
                         {story::Reply::Quest,"Sound the alarm."}};
        selected=0;
        answered=false;
        skipStart=0;
        return false;
    }
    story::Service dialogueService() const { return dialogue.service; }
    story::Reply takeReply() {
        auto choice=pendingReply;
        pendingReply=story::Reply::Idle;
        return choice;
    }
    void respond(story::Reply reply,const std::string& line) {
        answered=true;
        dialogue.answer(reply,line);
        selected=int(dialogue.topics.size())-1;
    }
    void answerLocal() { respond(story::Reply::Local,dialogue.local); }
    void endDialogue() { change(Screen::Play); }
    void setShieldStatus(float condition) { shieldCondition = condition; }
    void setArmourStatus(float condition) {

        armourCondition = condition;
    }

    void navigation(float x,float z,float yaw);
    void setQuestMarker(bool visible, float degreesFromCentre, float x, float z) {
        offers.clear(); clue={}; sign={}; offerId=-1; offerRange=3.5f;
        if (campaign && campaign->target()!=hiddenQuest) hideTracking=false;
        questMarkerVisible = visible && !hideTracking;
        questMarkerDegrees = degreesFromCentre;
        questMarkerX = x;
        questMarkerZ = z;
    }

    void setQuestStatus(const char* objective, const char* message, bool hasSword) {
        questObjective = hideTracking ? nullptr : objective;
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
