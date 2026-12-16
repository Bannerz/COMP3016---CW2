#define GLEW_STATIC

#include "GameUi.h"
#include "CampaignServices.h"
#include "GameAudio.h"
#include "MapTextures.h"
#include "WebPTexture.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <sstream>
#include <vector>

namespace {
constexpr UiColour gold{0.89f, 0.75f, 0.52f, 1};
constexpr UiColour muted{0.76f, 0.73f, 0.67f, 1};
constexpr UiColour panel{0.045f, 0.048f, 0.053f, 0.96f};
constexpr UiColour border{0.52f, 0.42f, 0.28f, 0.92f};
constexpr UiColour questMarkerColour{0.45f, 0.80f, 1.0f, 1.0f};
constexpr UiColour woundRed{0.85f, 0.24f, 0.18f, 1.0f};
constexpr UiRect mapView{36, 38, 464, 464};
constexpr UiRect closeMap{826, 47, 94, 32};
constexpr int displayRow = 6;
constexpr int musicVolumeRow = 7;
constexpr int musicMuteRow = 8;
constexpr int effectsVolumeRow = 9;
constexpr int controlsRow = 13;

using exploration::travelPoints;
using exploration::travelCount;
using exploration::mapPosition;

struct Layout {
    float scale, x, y;
    Layout(float width, float height) : scale(UiCanvas::scaleForViewport(width, height)),
        x((width - scale * UiCanvas::designWidth) * 0.5f),
        y((height - scale * UiCanvas::designHeight) * 0.5f) {}
    UiRect rect(UiRect r) const { return {x + r.x * scale, y + r.y * scale, r.w * scale, r.h * scale}; }
};

constexpr UiRect inventoryAction{369,342,192,39}, inventoryClose{760,460,136,39};
UiRect inventoryRow(int i) {
    return {50,119.f+(i%3)*38+(story::goods[i].price ? 150 : 0),248,36};
}
UiRect destinationRow(int i) { return {540,126.f+24*i,377,24}; }

UiRect replyRect(int index,int count,float width) {
    return {908-width,468.f-41.f*(count-index),width,38};
}
}

void GameUi::startupSplash()
{
    const wchar_t* files[] = {
        L"assets/ui/technology/opengl.webp", L"assets/ui/technology/physx.png",
        L"assets/ui/technology/sdl.webp", L"assets/ui/technology/cpp.webp"
    };
    const char* names[] = {"OpenGL", "PhysX", "SDL", "C++"};
    std::array<Picture, 4> logos{};
    MapTextures loader;
    glActiveTexture(GL_TEXTURE0);
    for (std::size_t i = 0; i < logos.size(); ++i) {
        logos[i].texture = loader.loadImage(files[i], false, true);
        if (!logos[i].texture) continue;
        GLint w = 0, h = 0;
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h);
        if (h > 0) logos[i].aspect = float(w) / h;
    }
    glBindTexture(GL_TEXTURE_2D, 0);

    constexpr Uint64 duration = 2400;
    const Uint64 start = SDL_GetTicks();
    bool skipped = false;
    while (!quit && !skipped) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                quit = true;
            if ((event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) ||
                event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) skipped = true;
        }
        const Uint64 elapsed = SDL_GetTicks() - start;
        if (quit || skipped || elapsed >= duration) break;
        int w = 0, h = 0;
        if (SDL_GetWindowSizeInPixels(window, &w, &h) && w > 0 && h > 0) {
            const Layout layout{float(w), float(h)};
            const float opacity = std::min({1.0f, float(elapsed) / 220, float(duration - elapsed) / 220});
            glViewport(0, 0, w, h);
            canvas.begin(float(w), float(h));
            canvas.backdrop();
            const auto line = [&](const char* value, float y, float size, UiColour colour) {
                canvas.text(value, w * 0.5f, layout.y + y * layout.scale, size * layout.scale, colour);
            };
            line("Built with", 171, 26, {gold[0], gold[1], gold[2], opacity});
            canvas.fillGlow(layout.rect({83, 208, 794, 116}), {0.91f, 0.86f, 0.75f, opacity * 0.18f});
            for (std::size_t i = 0; i < logos.size(); ++i) {
                const float x = 182.0f + 198.5f * i;
                const auto& logo = logos[i];
                const float w = std::min(142.0f, 66.0f * logo.aspect);
                const float h = w / logo.aspect;
                if (logo.texture)
                    canvas.premultipliedImage(layout.rect({x - w * 0.5f, 266 - h * 0.5f, w, h}), logo.texture, opacity);
                else
                    canvas.text(names[i], layout.x + x * layout.scale, layout.y + 266 * layout.scale,
                        26 * layout.scale, {0.11f, 0.12f, 0.13f, opacity});
            }
            line("Press any key to skip", 365, 17, {muted[0], muted[1], muted[2], opacity * 0.78f});
            canvas.end();
            SDL_GL_SwapWindow(window);
        }
        SDL_Delay(15);
    }
    for (auto& logo : logos) glDeleteTextures(1, &logo.texture);
}

void GameUi::create()
{
    // Relative mouse mode hides the cursor during first-person play.
    if (SDL_Surface* hand = SDL_LoadPNG("assets/ui/gauntlet_cursor.png")) {
        menuCursor = SDL_CreateColorCursor(hand, 2, 3); // Index fingertip at 48 x 48.
        SDL_DestroySurface(hand);
    }
    if (!menuCursor || !SDL_SetCursor(menuCursor))
        std::fprintf(stderr, "Using system cursor: %s\n", SDL_GetError());

    MapTextures loader;
    glActiveTexture(GL_TEXTURE0);
    int titleWidth = 0, titleHeight = 0;
    titleArtwork.texture = WebPTextures::load("assets/loading/Sutton Harbour in Late Light-4.webp",
        titleWidth, titleHeight);
    if (titleArtwork.texture && titleHeight > 0)
        titleArtwork.aspect = float(titleWidth) / titleHeight;
    menuButtonTexture = loader.loadPng(L"assets/ui/menu_button.webp");
    menuPlateTexture = loader.loadPng(L"assets/ui/menu_plate.webp");
    compassMarkerTexture = loader.loadPng(L"assets/ui/Compass_Marker.webp");
    // Inventory stacks follow story::Item order, then the three equipment slots.
    constexpr const char* icons[]={"bread","fish","meat","buckle","brooch","cup","sword","shield","armour"};
    static_assert(std::size(icons)==story::StackCount+3);
    for (std::size_t i=0;i<itemIcons.size();++i) {
        const auto path=std::string("assets/ui/inventory/")+icons[i]+".webp";
        int width=0,height=0;
        itemIcons[i]=WebPTextures::load(path.c_str(),width,height);
    }
    glBindTexture(GL_TEXTURE_2D, 0);

    applyAudio();
}

void GameUi::showWindow()
{
    if (char* directory = SDL_GetPrefPath("Battle for Plymouth", "Battle for Plymouth")) {
        settingsPath = std::string(directory) + "options.cfg";
        SDL_free(directory);
        if (void* data = SDL_LoadFile(settingsPath.c_str(), nullptr)) {
            std::istringstream options(static_cast<const char*>(data));
            int sync = 1, showFps = 0, look = 100;
            if (options >> sync >> showFps >> look) {
                verticalSync = sync != 0;
                fpsEnabled = showFps != 0;
                sensitivity = std::max(50, std::min(200, look));
                int view = 2, grass = 2, shadow = 1;
                if (options >> view >> grass >> shadow) {
                    viewSetting = std::max(0, std::min(3, view));
                    grassSetting = std::max(0, std::min(3, grass));
                    shadowsEnabled = shadow != 0;
                    int volume = 100, mute = 0;
                    if (options >> volume >> mute) {
                        musicVolume = std::max(0, std::min(100, volume));
                        musicMuted = mute != 0;
                        if (options >> volume) effectsVolume = std::clamp(volume, 0, 100);
                    }
                }
            }
            int degrees, amount, toggle;
            if (options>>degrees>>amount>>toggle) {
                fov=std::clamp(degrees,50,90);
                bob=std::clamp(amount,0,100);
                sprintToggle=toggle!=0;
                auto loaded=actions;
                bool valid=true;
                for (auto it=loaded.begin();it!=loaded.end();++it) {
                    int key;
                    if (!(options>>key) || key<0 || key>=SDL_SCANCODE_COUNT) { valid=false; break; }
                    *it=static_cast<SDL_Scancode>(key);
                    if (!bindable(*it) || std::find(loaded.begin(),it,*it)!=it) { valid=false; break; }
                }
                if (valid) bindings=loaded;
                int mode;
                if (valid && (options >> mode) && mode >= 0 && mode <= 2)
                    displayMode = static_cast<DisplayMode>(mode);
            }
            SDL_free(data);
        }
    }
    if (!setDisplayMode(displayMode) && !setDisplayMode(DisplayMode::Borderless))
        setDisplayMode(DisplayMode::Windowed);
}

bool GameUi::setDisplayMode(DisplayMode mode)
{
    // A null SDL fullscreen mode uses the desktop. A matching explicit
    // mode requests exclusive fullscreen without changing resolution.
    if (mode == DisplayMode::Fullscreen) {
        const auto id = SDL_GetDisplayForWindow(window);
        const auto* desktop = SDL_GetDesktopDisplayMode(id);
        SDL_DisplayMode native{};
        if (!desktop || !SDL_GetClosestFullscreenDisplayMode(id, desktop->w, desktop->h,
                desktop->refresh_rate, true, &native) ||
            !SDL_SetWindowFullscreenMode(window, &native)) return false;
    } else if (!SDL_SetWindowFullscreenMode(window, nullptr)) return false;

    const bool fullscreen = mode != DisplayMode::Windowed;
    if (!SDL_SetWindowFullscreen(window, fullscreen) || !SDL_ShowWindow(window) ||
        !SDL_SyncWindow(window)) return false;
    const bool active = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
    if (active != fullscreen) return false;
    displayMode = mode;
    return true;
}

void GameUi::save() const
{
    if (settingsPath.empty()) return;
    std::ostringstream out;
    out<<verticalSync<<' '<<fpsEnabled<<' '<<sensitivity<<' '<<viewSetting<<' '<<grassSetting
       <<' '<<shadowsEnabled<<' '<<musicVolume<<' '<<musicMuted<<' '<<effectsVolume
       <<' '<<fov<<' '<<bob<<' '<<sprintToggle;
    for (auto key : bindings) out<<' '<<int(key);
    out<<' '<<int(displayMode);
    const auto bytes=out.str();
    if (!SDL_SaveFile(settingsPath.c_str(),bytes.data(),bytes.size()))
        std::fprintf(stderr, "Could not save game options: %s\n", SDL_GetError());
}

bool GameUi::bindable(SDL_Scancode key)
{
    if (key==SDL_SCANCODE_M || key==SDL_SCANCODE_I || key==SDL_SCANCODE_J || key==SDL_SCANCODE_G)
        return false;
    return (key>=SDL_SCANCODE_A && key<=SDL_SCANCODE_0) || key==SDL_SCANCODE_SPACE;
}
SDL_Scancode GameUi::binding(SDL_Scancode action) const
{
    for (std::size_t i=0;i<actions.size();++i) if (actions[i]==action) return bindings[i];
    return action;
}
SDL_Scancode GameUi::gameplayAction(SDL_Scancode key) const
{
    for (std::size_t i=0;i<bindings.size();++i) if (bindings[i]==key) return actions[i];
    return bindable(key) ? SDL_SCANCODE_UNKNOWN : key;
}

void GameUi::applyAudio()
{
    audio.setEffectsGain(effectsVolume / 100.f);
    audio.setMusicGain(musicMuted ? 0.0f : musicVolume / 100.0f);
}

void GameUi::applySync()
{
    if (!SDL_GL_SetSwapInterval(verticalSync ? 1 : 0)) {
        int current = 0;
        if (SDL_GL_GetSwapInterval(&current)) verticalSync = current != 0;
        std::fprintf(stderr, "Could not change vertical sync: %s\n", SDL_GetError());
    }
}

void GameUi::worldReady(bool canShowMap, bool canTravel)
{
    ready = true;
    mapAvailable = canShowMap;
    travelAvailable = canTravel;
    applySync();
    change(Screen::Play);
}

void GameUi::worldClosed()
{
    waypoint=hideHud=summary=hideTracking=false;
    ambientTime=0; ambientReply.clear();
    campaign = nullptr;
    explored = nullptr;
    completionTime = 0;
    ready = mapAvailable = travelAvailable = saveRequested = false;
    travelRequest = nullptr;
    SDL_SetWindowRelativeMouseMode(window, false);
    change(Screen::Title);
}

GameUi::StartRequest GameUi::takeStartRequest()
{
    const auto request = requestedStart;
    requestedStart = StartRequest::None;
    return request;
}

bool GameUi::takeSaveRequest()
{
    const bool requested = saveRequested;
    saveRequested = false;
    return requested;
}

void GameUi::change(Screen next)
{
    screen = next;
    selected = 0;
    menuNotice = nullptr;
    mapDragging = false;
    if (ready) SDL_SetWindowRelativeMouseMode(window, playing());
}

float GameUi::viewDistance() const
{
    constexpr float levels[]{600, 900, 1400, 2100};
    return levels[viewSetting];
}

float GameUi::grassDistance() const
{
    constexpr float levels[]{22, 31, 40, 54};
    return levels[grassSetting];
}

int GameUi::rowCount() const
{
    if (screen == Screen::Options) return optionsBackRow() + 1;
    return screen == Screen::Pause ? (mapAvailable ? 6 : 5) : (ready ? 6 : 5);
}

UiRect GameUi::itemRect(int index) const
{
    if (screen == Screen::Options)
        return index == optionsBackRow() ? UiRect{370, 443, 220, 39} : UiRect{267, 150.0f + 20.5f * index, 426, 20};
    if (screen == Screen::Title) return {50, 212.0f + 45 * index, 239, 42};
    return {337, 158.0f + 50 * index, 286, 44};
}

GameUi::MenuAction GameUi::menuAction(int index) const
{
    static constexpr MenuAction title[] = {
        MenuAction::Resume, MenuAction::NewGame, MenuAction::LoadGame, MenuAction::Checkpoint, MenuAction::Options, MenuAction::Quit};
    static constexpr MenuAction pause[] = {MenuAction::Resume, MenuAction::Map, MenuAction::SaveGame,
        MenuAction::Options, MenuAction::Title, MenuAction::Quit};
    if (screen == Screen::Title) return title[index + (ready ? 0 : 1)];
    return pause[index + (!mapAvailable && index > 0 ? 1 : 0)];
}

bool GameUi::confirmRestart(const char* action) const
{
    if (!ready) return true;
    const SDL_MessageBoxButtonData buttons[] = {
        {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 0, "Cancel"},
        {0, 1, action}
    };
    const SDL_MessageBoxData dialog{SDL_MESSAGEBOX_WARNING, window, action,
        "Unsaved progress in the current game will be lost.", 2, buttons, nullptr};
    int choice = -1;
    return SDL_ShowMessageBox(&dialog, &choice) && choice == 1;
}

void GameUi::activate(int direction)
{
    if (screen == Screen::Options) {
        if (selected == optionsBackRow()) {
            if (editingKeys) { editingKeys=false; selected=controlsRow; }
            else change(optionsParent);
            return;
        }
        if (editingKeys) {
            if (selected==12) { bindings=actions; save(); }
            else listening=true;
            return;
        }
        if (selected==10) fov=std::clamp(fov+direction*5,50,90);
        if (selected==11) bob=std::clamp(bob+direction*25,0,100);
        if (selected==12) sprintToggle=!sprintToggle;
        if (selected==controlsRow) { editingKeys=true; selected=0; return; }
        if (selected == 0) sensitivity = std::max(50, std::min(200, sensitivity + 25 * direction));
        if (selected == 1) {
            verticalSync = !verticalSync;
            applySync();
        }
        if (selected == 2) fpsEnabled = !fpsEnabled;
        if (selected == 3) viewSetting = (viewSetting + direction + 4) % 4;
        if (selected == 4) grassSetting = (grassSetting + direction + 4) % 4;
        if (selected == 5) shadowsEnabled = !shadowsEnabled;
        if (selected == displayRow) {
            const auto next = static_cast<DisplayMode>((int(displayMode) + direction + 3) % 3);
            menuNotice = nullptr;
            if (!setDisplayMode(next)) {
                menuNotice = "Display mode unavailable";
                if (!setDisplayMode(displayMode)) setDisplayMode(DisplayMode::Windowed);
            }
            applySync();
        }
        if (selected == musicVolumeRow)
            musicVolume = std::max(0, std::min(100, musicVolume + 10 * direction));
        if (selected == effectsVolumeRow) effectsVolume = std::clamp(effectsVolume + 10 * direction, 0, 100);
        if (selected == musicMuteRow) musicMuted = !musicMuted;
        applyAudio();
        save();
        return;
    }
    switch (menuAction(selected)) {
    case MenuAction::Resume: change(Screen::Play); break;
    case MenuAction::NewGame:
        if (confirmRestart("New Game")) requestedStart = StartRequest::NewGame;
        break;
    case MenuAction::LoadGame:
        if (!loadAvailable) menuNotice = "No saved game";
        else if (confirmRestart("Load Game")) requestedStart = StartRequest::LoadGame;
        break;
    case MenuAction::Checkpoint:
        if (!checkpointAvailable) menuNotice="No autosave";
        else if (confirmRestart("Load autosave")) requestedStart=StartRequest::Checkpoint;
        break;
    case MenuAction::SaveGame:
        if (travelAvailable) saveRequested = true;
        else menuNotice = "Saving requires a loaded world";
        break;
    case MenuAction::Map: openMap(); break;
    case MenuAction::Options:
        optionsParent = screen;
        change(Screen::Options);
        break;
    case MenuAction::Title: change(Screen::Title); break;
    case MenuAction::Quit: quit = true; break;
    }
}

const char* GameUi::inventoryBlockReason() const
{
    if (!campaign->bag.items[selected]) return "None carried";
    if (!canUseItems) return "Return to walking mode first";
    if (story::goods[selected].healing) return health>=1 ? "Health is full" : nullptr;
    return canTrade ? nullptr : "Visit Nell at the market outside combat";
}

bool GameUi::handle(const SDL_Event& event)
{
    if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
        quit = true;
        return true;
    }
    const bool key = event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat;
    if (screen==Screen::Options && listening) {
        if (key && event.key.scancode==SDL_SCANCODE_ESCAPE) listening=false;
        else if (key && bindable(event.key.scancode)) {
            auto old=std::find(bindings.begin(),bindings.end(),event.key.scancode);
            if (old!=bindings.end()) std::swap(*old,bindings[selected]);
            else bindings[selected]=event.key.scancode;
            save();
            listening=false;
        }
        return true;
    }
    if (screen==Screen::Summary) {
        if (key || event.type==SDL_EVENT_MOUSE_BUTTON_DOWN) change(Screen::Play);
        return true;
    }
    if (mapVisible()) {
        handleMap(event);
        return true;
    }
    if (talking()) {
        if ((event.type==SDL_EVENT_KEY_UP && event.key.scancode==SDL_SCANCODE_SPACE) || event.type==SDL_EVENT_WINDOW_FOCUS_LOST) skipStart=0;
        if (key && event.key.scancode==SDL_SCANCODE_SPACE && answered) skipStart=SDL_GetTicks();
        const int count=int(dialogue.topics.size());
        const auto choose = [&](int i) {
            if (i>=0 && i<count && dialogue.topics[i].enabled)
                pendingReply=dialogue.topics[i].reply;
        };
        if (key) {
            const auto code=event.key.scancode;
            if (code==SDL_SCANCODE_ESCAPE) pendingReply=story::Reply::Leave;
            else if (code==SDL_SCANCODE_UP || code==SDL_SCANCODE_W) selected=(selected+count-1)%count;
            else if (code==SDL_SCANCODE_DOWN || code==SDL_SCANCODE_S) selected=(selected+1)%count;
            else if (code==SDL_SCANCODE_RETURN || code==SDL_SCANCODE_E) choose(selected);
            else if (code>=SDL_SCANCODE_1 && code<=SDL_SCANCODE_9) choose(code-SDL_SCANCODE_1);
        } else if (event.type==SDL_EVENT_MOUSE_MOTION ||
                   (event.type==SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button==SDL_BUTTON_LEFT)) {
            int w,h;
            if (!SDL_GetWindowSize(window,&w,&h) || w<1 || h<1) return true;
            const Layout layout{float(w),float(h)};
            const bool click=event.type==SDL_EVENT_MOUSE_BUTTON_DOWN;
            const float x=click ? event.button.x : event.motion.x;
            const float y=click ? event.button.y : event.motion.y;
            for (int i=0;i<count;++i) if (layout.rect(replyRect(i,count,replyWidth)).contains(x,y)) {
                selected=i;
                if (click) choose(i);
                break;
            }
        }
        return true;
    }
    if (screen == Screen::Inventory) {
        if (event.type==SDL_EVENT_MOUSE_WHEEL) {
            const float amount=event.wheel.y*(event.wheel.direction==SDL_MOUSEWHEEL_FLIPPED ? -1 : 1);
            if (amount!=0) {
                selected=(selected+story::StackCount+(amount>0 ? -1 : 1))%story::StackCount;
                inventoryNotice.clear();
            }
        } else if (event.type==SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button==SDL_BUTTON_LEFT) {
            int w,h;
            if (!SDL_GetWindowSize(window,&w,&h) || w<1 || h<1) return true;
            const Layout layout{float(w),float(h)};
            const auto clicked=[&](UiRect r) { return layout.rect(r).contains(event.button.x,event.button.y); };
            if (clicked(inventoryClose)) change(Screen::Play);
            else if (clicked(inventoryAction)) { if (!inventoryBlockReason()) requestedItem=selected; }
            else for (int i=0;i<story::StackCount;++i) {
                if (!clicked(inventoryRow(i))) continue;
                if (event.button.clicks==2 && selected==i && !inventoryBlockReason()) requestedItem=i;
                selected=i;
                inventoryNotice.clear();
                break;
            }
        }
        if (!key) return true;
        switch (event.key.scancode) {
        case SDL_SCANCODE_UP:
        case SDL_SCANCODE_DOWN:
            selected = (selected + (event.key.scancode==SDL_SCANCODE_UP ? story::StackCount-1 : 1)) % story::StackCount;
            inventoryNotice.clear();
            break;
        case SDL_SCANCODE_E:
        case SDL_SCANCODE_RETURN: if (!inventoryBlockReason()) requestedItem = selected; break;
        case SDL_SCANCODE_I:
        case SDL_SCANCODE_ESCAPE: change(Screen::Play); break;
        default: break;
        }
        return true;
    }
    if (key && playing() && campaign && event.key.scancode==SDL_SCANCODE_I) {
        inventoryNotice.clear();
        change(Screen::Inventory);
        for (int i=0;i<story::StackCount;++i) {
            if (campaign->bag.items[i]>0) { selected=i; break; }
        }
        return true;
    }
    if (screen==Screen::Journal) {
        auto entries=journalEntries();
        auto move=[&](int direction) {
            if (entries.empty()) return;
            const int n=int(entries.size());
            const int i=int(std::find(entries.begin(),entries.end(),page)-entries.begin());
            page=entries[(i+direction+n)%n];
        };
        auto tab=[&](int index) {
            section=(index+4)%4;
            entries=journalEntries();
            page=entries.empty() ? -1 : entries.front();
        };
        auto track=[&] {
            if (page<0 || campaign->fighting) return;
            if (page==campaign->tracked && !hideTracking) {
                if (page>story::Ashes && campaign->current<=story::Ashes) campaign->track(campaign->current);
                else { hiddenQuest=campaign->target(); hideTracking=true; }
            } else if (campaign->track(page)) hideTracking=false;
            else return;
            change(Screen::Play);
        };
        if (event.type==SDL_EVENT_MOUSE_WHEEL) move(event.wheel.y>0 ? -1 : 1);
        if (event.type==SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button==SDL_BUTTON_LEFT) {
            int w,h;
            if (!SDL_GetWindowSize(window,&w,&h) || w<=0 || h<=0) return true;
            const Layout l{float(w),float(h)};
            auto hit=[&](UiRect r){return l.rect(r).contains(event.button.x,event.button.y);};
            for (int i=0;i<4;++i) if (hit({51.f+74*i,52,73,34})) { tab(i); return true; }
            const int start=journalStart(entries);
            for (int i=start;i<int(entries.size()) && i<start+12;++i)
                if (hit({53,96.f+(i-start)*28,286,26})) {
                    page=entries[i];
                    if (event.button.clicks>=2) track();
                    return true;
                }
            if (hit({785,474,120,32})) change(Screen::Play);
            else if (hit({52,474,175,32})) track();
        }
        if (key) switch (event.key.scancode) {
        case SDL_SCANCODE_UP: move(-1); break;
        case SDL_SCANCODE_DOWN: move(1); break;
        case SDL_SCANCODE_LEFT: tab(section-1); break;
        case SDL_SCANCODE_RIGHT: tab(section+1); break;
        case SDL_SCANCODE_E:
        case SDL_SCANCODE_RETURN: track(); break;
        case SDL_SCANCODE_ESCAPE:
        case SDL_SCANCODE_J: change(Screen::Play); break;
        default: break;
        }
        return true;
    }
    if (key && playing() && campaign) {
        switch (event.key.scancode) {
        case SDL_SCANCODE_G:
            if (offerId>=0 && campaign->open(offerId)) {
                page=offerId;
                section=int(campaign->status(page))-1;
                change(Screen::Journal);
            }
            return true;
        case SDL_SCANCODE_F5:
            if (travelAvailable) saveRequested=true;
            return true;
        case SDL_SCANCODE_F9:
            if (!loadAvailable) showReward("No manual save yet");
            else if (confirmRestart("Load manual save")) requestedStart=StartRequest::LoadGame;
            return true;
        case SDL_SCANCODE_F10: hideHud=!hideHud; return true;
        case SDL_SCANCODE_J:
            page=campaign->tracked<0 ? story::Ashes : campaign->tracked;
            section=int(campaign->status(page))-1;
            change(Screen::Journal);
            return true;
        default: break;
        }
    }
    if (key && event.key.scancode == SDL_SCANCODE_M && mapAvailable && (playing() || screen == Screen::Pause)) {
        openMap();
        return true;
    }
    if (playing()) {
        if ((key && event.key.scancode == SDL_SCANCODE_ESCAPE) || event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
            change(Screen::Pause);
            return true;
        }
        return false;
    }
    if (key) {
        switch (event.key.scancode) {
        case SDL_SCANCODE_UP: selected = (selected + rowCount() - 1) % rowCount(); break;
        case SDL_SCANCODE_DOWN: selected = (selected + 1) % rowCount(); break;
        case SDL_SCANCODE_LEFT:
        case SDL_SCANCODE_RIGHT:
            if (screen == Screen::Options && !editingKeys && selected < optionsBackRow())
                activate(event.key.scancode == SDL_SCANCODE_LEFT ? -1 : 1);
            break;
        case SDL_SCANCODE_RETURN:
        case SDL_SCANCODE_KP_ENTER:
        case SDL_SCANCODE_SPACE: activate(); break;
        case SDL_SCANCODE_ESCAPE:
            if (editingKeys) { editingKeys=false; selected=controlsRow; }
            else if (screen == Screen::Options) change(optionsParent);
            else if (screen == Screen::Pause) change(Screen::Play);
            break;
        default: break;
        }
    }
    const bool click = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT;
    if (click || event.type == SDL_EVENT_MOUSE_MOTION) {
        int dw = 0, dh = 0;
        if (SDL_GetWindowSize(window, &dw, &dh) && dw > 0 && dh > 0) {
            const Layout layout{float(dw), float(dh)};
            const float x = ((click ? event.button.x : event.motion.x) - layout.x) / layout.scale;
            const float y = ((click ? event.button.y : event.motion.y) - layout.y) / layout.scale;
            for (int i = 0; i < rowCount(); ++i) {
                if (!itemRect(i).contains(x, y)) continue;
                selected = i;
                if (click) activate(x < 602 ? -1 : 1);
                break;
            }
        }
    }
    return true;
}

std::vector<int> GameUi::journalEntries() const
{
    std::vector<int> entries;
    for (int i=0;i<story::Count;++i)
        if (int(campaign->status(i))==section+1) entries.push_back(i);
    return entries;
}

int GameUi::journalStart(const std::vector<int>& entries) const
{
    const int index=int(std::find(entries.begin(),entries.end(),page)-entries.begin());
    return std::clamp(index-6,0,std::max(0,int(entries.size())-12));
}

void GameUi::navigation(float x,float z,float yaw)
{
    questDistance=std::hypot(questMarkerX-x,questMarkerZ-z);
    if (!waypoint) return;
    const float dx=pinX-x, dz=pinZ-z;
    pinAngle=std::remainder((std::atan2(dx,-dz)-yaw)*57.2957795f,360.f);
    pinDistance=std::hypot(dx,dz);
    if (pinDistance<5) waypoint=false;
}

void GameUi::openMap()
{
    if (!mapLoadAttempted) {
        mapLoadAttempted = true;
        GLint oldUnit = 0, oldTexture = 0;
        glGetIntegerv(GL_ACTIVE_TEXTURE, &oldUnit);
        glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &oldTexture);
        MapTextures loader;
        mapTexture = loader.loadPng(L"assets/ui/Medieval_Plymouth_Map_4K.webp", true);
        mapFrameTexture = loader.loadPng(L"assets/ui/Illuminated Ivy Border Frame.webp");
        glBindTexture(GL_TEXTURE_2D, oldTexture);
        glActiveTexture(oldUnit);
    }
    if (mapTexture && explored) updateFog();
    mapSelection = -1;
    travelFailed = false;
    mapParent = screen;
    change(Screen::Map);
}

UiRect GameUi::mapImageRect() const
{
    const float size = mapView.w * mapZoom;
    return {mapView.x + mapView.w * 0.5f - mapCentreU * size,
        mapView.y + mapView.h * 0.5f - mapCentreV * size, size, size};
}

// Build the overlay only when opening the map. Map and fog share one UV
// space and scissor, so zooming or dragging never moves them apart.
void GameUi::updateFog()
{
    constexpr int grid = exploration::Progress::size, size = 2*grid;
    std::vector<unsigned char> opacity(size*size, 255);
    for (int cell=0; cell<grid*grid; ++cell) {
        if (!explored->visited[cell]) continue;
        const int cx=2*(cell%grid), cy=2*(cell/grid);
        for (int y=std::max(0,cy-12); y<std::min(size,cy+14); ++y) {
            for (int x=std::max(0,cx-12); x<std::min(size,cx+14); ++x) {
                const float dx=x-cx-.5f, dy=y-cy-.5f;
                const float t=std::clamp((dx*dx+dy*dy-36.f)/108.f,0.f,1.f);
                auto& alpha=opacity[y*size+x];
                alpha=std::min(alpha,static_cast<unsigned char>(255*t*t*(3-2*t)));
            }
        }
    }
    // Warm ink with a faint paper grain and a sepia edge along explored routes.
    std::vector<unsigned char> rgba(size*size*4);
    // Layer three scales of smooth noise so unexplored country looks clouded.
    std::array<float,64*64> noise{};
    unsigned seed=1529;
    for (float& value : noise) {
        seed=seed*1664525u+1013904223u;
        value=float(seed>>24)/255.f;
    }
    const auto cloud=[&](float x,float y) {
        const int col=int(x), row=int(y);
        const float u=x-col, v=y-row;
        const float a=u*u*(3-2*u), b=v*v*(3-2*v);
        const auto sample=[&](int i,int j) {return noise[(i%64)+(j%64)*64];};
        return (1-b)*((1-a)*sample(col,row)+a*sample(col+1,row))
                 + b*((1-a)*sample(col,row+1)+a*sample(col+1,row+1));
    };
    for (int i=0; i<size*size; ++i) {
        seed=seed*1664525u+1013904223u;
        const float x=float(i%size), y=float(i/size);
        const float veil=.52f*cloud(x/23,y/23)+.31f*cloud(x/9,y/9)+.17f*cloud(x/4,y/4);
        const int grain=int(seed>>29) + int(44*veil) + (255-opacity[i])/5;
        rgba[4*i]=36+grain;
        rgba[4*i+1]=29+grain*3/4;
        rgba[4*i+2]=24+grain/2;
        rgba[4*i+3]=opacity[i];
    }
    GLint previous=0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&previous);
    if (!fogTexture) glGenTextures(1,&fogTexture);
    glBindTexture(GL_TEXTURE_2D,fogTexture);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D,0,GL_SRGB8_ALPHA8,size,size,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba.data());
    glBindTexture(GL_TEXTURE_2D,previous);
}

UiRect GameUi::mapPin(int index) const
{
    const auto image=mapImageRect();
    const auto& point=travelPoints[index];
    return {image.x+point.u*image.w-11, image.y+point.v*image.h-26, 22, 16};
}

void GameUi::selectDestination(int index)
{
    if (!explored || !explored->known(index)) return;
    mapSelection=index;
    travelFailed=false;
    const auto pin=mapPin(index);
    if (!mapView.contains(pin.x,pin.y) || !mapView.contains(pin.x+pin.w,pin.y+pin.h)) {
        const float margin=.5f/mapZoom;
        mapCentreU=std::clamp(travelPoints[index].u,margin,1-margin);
        mapCentreV=std::clamp(travelPoints[index].v,margin,1-margin);
    }
}

void GameUi::requestTravel()
{
    if (travelAvailable && explored && explored->known(mapSelection))
        travelRequest = &travelPoints[mapSelection];
}

const GameUi::TravelPoint* GameUi::takeTravelRequest()
{
    const auto* point = travelRequest;
    travelRequest = nullptr;
    return mapVisible() ? point : nullptr;
}

void GameUi::finishTravel(bool arrived)
{
    if (arrived) change(Screen::Play);
    else travelFailed = true;
}

void GameUi::handleMap(const SDL_Event& event)
{
    if (travelRequest) return;
    if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
        switch (event.key.scancode) {
        case SDL_SCANCODE_ESCAPE:
        case SDL_SCANCODE_M: change(mapParent); return;
        case SDL_SCANCODE_UP:
        case SDL_SCANCODE_DOWN: {
            const bool up=event.key.scancode==SDL_SCANCODE_UP;
            if (explored) selectDestination(explored->next(mapSelection, up ? -1 : 1));
            return;
        }
        case SDL_SCANCODE_E:
        case SDL_SCANCODE_RETURN:
            requestTravel();
            return;
        default: return;
        }
    }
    if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST ||
        (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_RIGHT)) {
        if (mapDragging && event.type==SDL_EVENT_MOUSE_BUTTON_UP && dragTravel<4) {
            const auto image=mapImageRect();
            const float u=(dragX-image.x)/image.w,v=(dragY-image.y)/image.h;
            waypoint=!waypoint || std::hypot(u-pinU,v-pinV)*image.w>12;
            pinU=u; pinV=v;
            const auto world=exploration::pinPosition(u,v);
            pinX=world[0]; pinZ=world[1];
        }
        mapDragging = false;
        return;
    }
    int width = 0, height = 0;
    if (!SDL_GetWindowSize(window, &width, &height) || width < 1 || height < 1) return;
    const Layout layout{float(width), float(height)};
    if (event.type == SDL_EVENT_MOUSE_WHEEL && mapTexture) {
        const float x = (event.wheel.mouse_x - layout.x) / layout.scale;
        const float y = (event.wheel.mouse_y - layout.y) / layout.scale;
        if (!mapView.contains(x, y)) return;
        const auto image = mapImageRect();
        const float amount = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -event.wheel.y : event.wheel.y;
        mapZoom = std::max(1.0f, std::min(3.0f, mapZoom * std::pow(1.2f, amount)));
        mapCentreU = (x - image.x) / image.w - (x - mapView.x - mapView.w * 0.5f) / (mapView.w * mapZoom);
        mapCentreV = (y - image.y) / image.h - (y - mapView.y - mapView.h * 0.5f) / (mapView.h * mapZoom);
    } else if (event.type == SDL_EVENT_MOUSE_MOTION && mapDragging) {
        dragTravel+=std::hypot(event.motion.xrel,event.motion.yrel)/layout.scale;
        if (dragTravel<4) return;
        mapCentreU -= event.motion.xrel / (layout.scale * mapView.w * mapZoom);
        mapCentreV -= event.motion.yrel / (layout.scale * mapView.h * mapZoom);
    } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        const float x = (event.button.x - layout.x) / layout.scale;
        const float y = (event.button.y - layout.y) / layout.scale;
        const bool onMap = mapTexture && mapView.contains(x, y);
        if (event.button.button == SDL_BUTTON_RIGHT) {
            dragX=x; dragY=y; dragTravel=0;
            mapDragging = onMap;
        } else if (event.button.button == SDL_BUTTON_LEFT) {
            if (closeMap.contains(x, y)) {
                change(mapParent);
            } else if (explored) {
                int row=0;
                for (int i=0; i<travelCount; ++i) {
                    if (!explored->known(i)) continue;
                    const auto area=onMap ? mapPin(i) : destinationRow(row++);
                    if (!area.contains(x,y)) continue;
                    selectDestination(i);
                    if (event.button.clicks>=2) requestTravel();
                    break;
                }
            }
        }
    }
    const float margin = 0.5f / mapZoom;
    mapCentreU = std::max(margin, std::min(1.0f - margin, mapCentreU));
    mapCentreV = std::max(margin, std::min(1.0f - margin, mapCentreV));
}

void GameUi::updateFps(float elapsed)
{
    if (!playing() || !fpsEnabled) {
        seconds = 0;
        frames = 0;
        return;
    }
    seconds += elapsed;
    ++frames;
    if (seconds >= 0.35f) {
        fps = frames / seconds;
        frames = 0;
        seconds = 0;
    }
}

void GameUi::compass(float width, float scale, float yaw)
{
    constexpr float toDegrees = 57.2957795f;
    const float centre = width * 0.5f;
    const float heading = std::fmod(yaw * toDegrees, 360.0f);
    drawMenuPlate({centre - 172 * scale, 15 * scale, 344 * scale, 51 * scale}, scale, 22);
    canvas.fill({centre - 146 * scale, 54 * scale, 292 * scale, scale}, border);
    const char* directions[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    const int nearest = static_cast<int>(std::floor(heading / 15.0f));
    for (int tick = nearest - 4; tick <= nearest + 4; ++tick) {
        const float offset = (tick * 15.0f - heading) * 2.6f;
        const float distance = std::abs(offset);
        if (distance >= 146) continue;
        const float x = centre + offset * scale;
        const int wrapped = (tick % 24 + 24) % 24;
        const bool labelled = wrapped % 3 == 0;
        const float opacity = std::min(1.0f, (146.0f - distance) / 24.0f);
        const UiColour colour = distance < 26 ? gold : muted;
        const UiColour mark{colour[0], colour[1], colour[2], opacity};
        if (labelled)
            canvas.text(directions[wrapped / 3], x, 40 * scale, 21 * scale, mark);
        canvas.fill({x - 0.5f * scale, (labelled ? 49 : 51) * scale, scale,
            (labelled ? 5 : 3) * scale}, mark);
    }
    canvas.diamond({centre - 5 * scale, 19 * scale, 10 * scale, 11 * scale}, gold);

    if (waypoint) {
        const float x=centre+std::clamp(pinAngle*2.6f,-140.f,140.f)*scale;
        canvas.diamond({x-4*scale,45*scale,8*scale,8*scale},gold);
    }
    if (questMarkerVisible || waypoint) {
        std::string distance;
        if (questMarkerVisible) distance=std::to_string(int(std::round(questDistance)))+" m";
        if (waypoint) distance+=(distance.empty() ? "Pin ~" : "     Pin ~")+std::to_string(int(pinDistance))+" m";
        canvas.text(distance,centre,75*scale,16*scale,panel,UiCanvas::TextSlot::Service);
        canvas.text(distance,centre,74*scale,16*scale,questMarkerVisible ? questMarkerColour : gold,UiCanvas::TextSlot::Service);
    }
    if (questMarkerVisible) {
        const float offset = std::max(-140.0f,
            std::min(140.0f, questMarkerDegrees * 2.6f));
        const float x = centre + offset * scale;
        canvas.diamond({x - 4 * scale, 29 * scale, 8 * scale, 8 * scale}, questMarkerColour);
    }
}

void GameUi::drawMenuPlate(UiRect rect, float scale, float borderSize)
{
    if (menuPlateTexture) {
        canvas.nineSlice(rect, menuPlateTexture, {0.19f, 0.19f}, borderSize * scale);
    } else {
        canvas.fill(rect, border);
        canvas.fill({rect.x + scale, rect.y + scale, rect.w - 2 * scale, rect.h - 2 * scale}, panel);
    }
}

void GameUi::drawMap(float width, float height, float worldX, float worldZ, float yaw)
{
    const Layout layout(width, height);
    const auto fill = [&](UiRect r, UiColour colour) { canvas.fill(layout.rect(r), colour); };
    const auto text = [&](const std::string& label, float x, float y, float size, UiColour colour) {
        canvas.text(label, layout.x + x * layout.scale, layout.y + y * layout.scale,
            size * layout.scale, colour);
    };
    constexpr UiColour ink{0.11f, 0.085f, 0.06f, 1.0f};
    canvas.backdrop();
    drawMenuPlate(layout.rect({516, 25, 424, 506}), layout.scale);
    fill({34, 36, 468, 468}, border);
    fill(mapView, panel);
    if (mapTexture) {
        const auto viewport = layout.rect(mapView);
        GLint oldScissor[4]{};
        glGetIntegerv(GL_SCISSOR_BOX, oldScissor);
        const bool clipped = glIsEnabled(GL_SCISSOR_TEST);
        glEnable(GL_SCISSOR_TEST);
        glScissor(GLint(viewport.x), GLint(height - viewport.y - viewport.h),
            GLsizei(viewport.w), GLsizei(viewport.h));

        const UiRect image = mapImageRect();
        canvas.image(layout.rect(image), mapTexture);
        canvas.image(layout.rect(image), fogTexture);
        for (int i=0; i<travelCount; ++i) {
            if (!explored || !explored->known(i)) continue;
            const auto pin=mapPin(i);
            fill({pin.x+10,pin.y+16,2,10},ink);
            fill(pin,ink);
            fill({pin.x+1,pin.y+1,20,14},i==mapSelection ? gold : border);
            text(std::to_string(i+1),pin.x+11,pin.y+8,13,i==mapSelection ? ink : UiColour{1,1,1,1});
        }
        const auto position = mapPosition(worldX, worldZ);
        if (position[0] >= 0 && position[0] <= 1 && position[1] >= 0 && position[1] <= 1) {
            const float x = image.x + position[0] * image.w;
            const float y = image.y + position[1] * image.h;
            if (compassMarkerTexture)
                canvas.imageRotated(layout.rect({x - 13, y - 13, 26, 26}), compassMarkerTexture, 1, -yaw);
        }
        if (questMarkerVisible) {
            const auto target = mapPosition(questMarkerX, questMarkerZ);
            const float x = image.x + target[0] * image.w;
            const float y = image.y + target[1] * image.h;
            canvas.diamond(layout.rect({x - 7, y - 7, 14, 14}), ink);
            canvas.diamond(layout.rect({x - 5, y - 5, 10, 10}), questMarkerColour);
        }
        if (waypoint) {
            const float x=image.x+pinU*image.w,y=image.y+pinV*image.h;
            canvas.diamond(layout.rect({x-8,y-8,16,16}),ink);
            canvas.diamond(layout.rect({x-6,y-6,12,12}),gold);
        }
        glScissor(oldScissor[0], oldScissor[1], oldScissor[2], oldScissor[3]);
        if (!clipped) glDisable(GL_SCISSOR_TEST);
    } else {
        text("Map artwork unavailable", 268, 270, 25, muted);
    }
    if (mapFrameTexture) {
        const float frameSize = mapView.w * 1.03f;
        const float inset = (mapView.w - frameSize) * 0.5f;
        canvas.image(layout.rect({mapView.x + inset, mapView.y + inset, frameSize, frameSize}), mapFrameTexture);
    }

    text("Map of Plymouth", 658, 64, 34, gold);
    if (menuButtonTexture) canvas.image(layout.rect(closeMap), menuButtonTexture);
    else fill(closeMap, panel);
    text("Close  M", 873, 63, 19, gold);
    fill({537, 92, 383, 1}, border);
    const int known=explored ? int(explored->destinations.count()) : 0;
    text("Discovered   " + std::to_string(known) + " / " + std::to_string(travelCount),728,109,20,gold);
    int rowIndex=0;
    for (int i=0; i<travelCount; ++i) {
        if (!explored || !explored->known(i)) continue;
        const auto row=destinationRow(rowIndex++);
        if (mapSelection==i) fill(row,{.33f,.24f,.14f,.92f});
        text(std::to_string(i+1),566,row.y+12,16,gold);
        text(travelPoints[i].name,738,row.y+12,17,mapSelection==i ? gold : muted);
    }
    if (known<=10) text("Visit places on foot to unlock travel.",728,395,16,muted);
    if (questObjective) text(questObjective, 268, 523, 15, gold);
    fill({537,420,383,1},border);
    if (mapSelection>=0) {
        text(travelPoints[mapSelection].description,728,442,16,gold);
        text(travelFailed ? "Arrival blocked. Choose another marker." :
            !travelAvailable ? "Fast travel unavailable" : "Press E or double-click to travel",728,466,16,muted);
    } else {
        text("Select a destination or a numbered pin",728,452,16,muted);
    }
    if (compassMarkerTexture)
        canvas.imageRotated(layout.rect({546,481,16,16}),compassMarkerTexture,1,-yaw);
    text("Your position (approx.)",684,489,15,muted);
    if (mapTexture) text("Scroll zoom    Right-drag pan    Right-click set / clear pin",728,511,15,muted);
}

void GameUi::drawTitleBackground(float width, float height)
{
    if (!titleArtwork.texture) {
        canvas.backdrop();
        return;
    }
    const float artWidth = std::max(width, height * titleArtwork.aspect);
    const float artHeight = artWidth / titleArtwork.aspect;
    canvas.image({(width - artWidth) * 0.58f, (height - artHeight) * 0.5f, artWidth, artHeight},
        titleArtwork.texture);
    canvas.shadeBottom({0, height * 0.72f, width, height * 0.28f}, 0.45f);
}

void GameUi::draw(float yaw, bool showCompass, float worldX, float worldZ, float staminaFraction,
    const story::Activity* activity)
{
    int iw = 0, ih = 0;
    if (!SDL_GetWindowSizeInPixels(window, &iw, &ih) || iw <= 0 || ih <= 0) return;
    const float w = float(iw), h = float(ih);
    const Layout layout(w, h);
    glViewport(0, 0, iw, ih);
    canvas.begin(w, h);
    if (mapVisible()) {
        drawMap(w, h, worldX, worldZ, yaw);
        canvas.end();
        return;
    }
    if (talking()) {
        // The upper part of the scene stays clear for the speaker's face.
        canvas.shadeBottom({0,0,w,h},.86f);
        const auto label = [&](const std::string& value,float x,float y,float size,UiColour colour) {
            canvas.text(value,layout.x+x*layout.scale,layout.y+y*layout.scale,size*layout.scale,colour);
        };
        const int count=int(dialogue.topics.size());
        const float scale=layout.scale;
        canvas.fitText(speechText,dialogue.speech,19*scale,392*scale);
        const float width=std::max(float(speechText.width)/scale,
            canvas.textWidth(dialogue.name,23*scale)/scale)+36;
        const float cx=46+width/2;
        const float top=398.f-23.f*float(speechText.lines.size());
        drawMenuPlate(layout.rect({46,top,width,468-top}),scale,16);
        label(dialogue.name,cx,top+24,23,gold);
        canvas.fill(layout.rect({60,top+43,width-28,1}),border);
        canvas.diamond(layout.rect({cx-4,top+39,8,8}),gold);
        for (std::size_t i=0;i<speechText.lines.size();++i)
            label(speechText.lines[i],cx,top+61+23*float(i),19,{.96f,.92f,.82f,1});

        // Keep all choices the same width and use the painted bounds for clicks.
        replyText.resize(count);
        replyWidth=0;
        for (int i=0;i<count;++i) {
            canvas.fitText(replyText[i],dialogue.topics[i].text,16*scale,350*scale);
            replyWidth=std::max(replyWidth,replyText[i].width/scale+52);
        }
        const auto first=replyRect(0,count,replyWidth);
        drawMenuPlate(layout.rect({first.x-9,first.y-8,replyWidth+18,481-first.y}),scale,16);
        for (int i=0;i<count;++i) {
            const auto r=replyRect(i,count,replyWidth);
            const auto& topic=dialogue.topics[i];
            const bool focus=selected==i;
            if (focus) {
                canvas.fill(layout.rect(r),{.38f,.25f,.12f,.80f});
                canvas.fill(layout.rect({r.x,r.y,3,r.h}),gold);
            }
            label(std::to_string(i+1),r.x+18,r.y+19,16,topic.enabled ? gold : muted);
            const auto& rows=replyText[i].lines;
            for (std::size_t j=0;j<rows.size();++j)
                label(rows[j],r.x+(r.w+23)/2,r.y+19+(float(j)-.5f*float(rows.size()-1))*16,
                    16,!topic.enabled ? muted : focus ? UiColour{1,.94f,.8f,1} : gold);
        }
        label(answered ? "Hold Space to leave    Esc   Leave" : "Up / Down   Select       E   Reply       Esc   Leave",706,497,15,muted);
        canvas.end();
        return;
    }
    if (playing()) {
        const float scale = layout.scale;
        if (campaign && campaign->current==story::Night)
            canvas.fill({0,0,w,h},{0.025f,0.055f,0.14f,0.36f});
        if (campaign && campaign->current==story::Battle)
            canvas.fill({0,0,w,h},{0.28f,0.085f,0.018f,0.13f});
        if (damageFlash > 0.0f) canvas.fill({0, 0, w, h}, {0.62f, 0.06f, 0.04f, 0.28f * damageFlash});
        if (hideHud && !(activity && activity->message)) { canvas.end(); return; }
        if (showCompass) {
            if (sign.opacity>0) {
                const float width=canvas.textWidth(signText,17*scale)+28*scale;
                const float x=std::clamp(w*sign.u,width/2,w-width/2),y=h*sign.v-18*scale;
                drawMenuPlate({x-width/2,y-15*scale,width,30*scale},scale,12);
                canvas.text(signText,x,y,17*scale,gold);
            }
            for (const auto& mark : offers) {
                const float x=w*mark.u,y=h*mark.v-16*scale;
                canvas.diamond({x-10*scale,y-12*scale,20*scale,24*scale},panel);
                canvas.text("!",x,y,21*scale,gold);
            }
            if (questMarkerVisible && clue.opacity>0) {
                const float x=w*clue.u,y=h*clue.v;
                canvas.diamond({x-6*scale,y-6*scale,12*scale,12*scale},questMarkerColour);
                canvas.diamond({x-4*scale,y-4*scale,8*scale,8*scale},panel);
            }
            if (enemyHealth>0) {
                canvas.fill({w/2-41*scale,h/2+41*scale,82*scale,6*scale},panel);
                canvas.fill({w/2-40*scale,h/2+42*scale,80*scale*enemyHealth,4*scale},woundRed);
            }
            if (damageFlash>0) {
                for (int i=-4;i<=4;++i) {
                    float angle=attackAngle+i*.07f;
                    canvas.diamond({w/2+(64*std::sin(angle)-4)*scale,h/2-(64*std::cos(angle)+4)*scale,
                        8*scale,8*scale},{.95f,.15f,.07f,std::min(1.f,damageFlash*2)});
                }
            }
            if (offerId>=0) {
                const auto label=std::string("G   ")+story::book[offerId].title;
                const float width=canvas.textWidth(label,16*scale)+26*scale;
                drawMenuPlate({w-width-16*scale,h-87*scale,width,30*scale},scale,12);
                canvas.text(label,w-width/2-16*scale,h-72*scale,16*scale,gold);
            }
            if (ambientTime>0 && !interactionPrompt) {
                const float width=canvas.textWidth(ambient,16*scale)+24*scale;
                drawMenuPlate({(w-width)/2,h-50*scale,width,30*scale},scale,12);
                canvas.text(ambient,w/2,h-35*scale,16*scale,muted);
            }
        }
        if (showCompass && questMarkerVisible && speakerMarker.opacity>0) {
            const float x=w*speakerMarker.u, y=h*speakerMarker.v-14*scale;
            const float alpha=speakerMarker.opacity;
            if (x>=8*scale && x<=w-8*scale && y>=8*scale) {
                canvas.diamond({x-8*scale,y-8*scale,16*scale,16*scale},{.04f,.05f,.06f,.92f*alpha});
                auto tint=questMarkerColour;
                tint[3]=alpha;
                canvas.diamond({x-5.5f*scale,y-5.5f*scale,11*scale,11*scale},tint);
            }
        }
        if (showCompass) compass(w, scale, yaw);

        // At the narrowest design width this leaves 18 units beside the compass.
        const float right=w-16*scale;
        float top=15*scale;
        const auto single=[&](const std::string& value,float size,UiColour tint,
                              UiCanvas::TextSlot slot=UiCanvas::TextSlot::Cached) {
            const float width=canvas.textWidth(value,size*scale,slot)+26*scale;
            drawMenuPlate({right-width,top,width,28*scale},scale,12);
            canvas.text(value,right-width/2,top+14*scale,size*scale,tint,slot);
            top+=32*scale;
        };
        const auto notice=[&](UiCanvas::TextBlock& block,const std::string& value,float size,UiColour tint) {
            canvas.fitText(block,value,size*scale,248*scale);
            if (block.lines.empty()) return;
            const float width=block.width+26*scale;
            const float line=(size+2)*scale;
            const float height=10*scale+line*float(block.lines.size());
            drawMenuPlate({right-width,top,width,height},scale,12);
            for (std::size_t i=0;i<block.lines.size();++i)
                canvas.text(block.lines[i],right-width/2,top+5*scale+(float(i)+.5f)*line,size*scale,tint);
            top+=height+4*scale;
        };
        if (fpsEnabled && fps>0)
            single(std::to_string(int(fps+.5f))+" FPS",16,muted,UiCanvas::TextSlot::Fps);
        if (questObjective && !talkPrompt) notice(objectiveText,questObjective,16,gold);
        if (campBandits>0)
            single(std::to_string(campBandits)+(campBandits==1 ? " foe left" : " foes left"),16,woundRed);
        if (health<=.25f && combatReady) single("Low health",16,woundRed);
        if (armourCondition>0 && armourCondition<.2f) single("Armour nearly broken",16,gold);
        if (shieldCondition>0 && shieldCondition<.2f) single("Shield nearly broken",16,gold);
        if (crimeStatus) single(crimeStatus,16,woundRed);
        if (completionTime>0) notice(completionText,completion,17,gold);
        if (rewardTime>0) notice(rewardText,reward,16,gold);
        if (questMessage) notice(messageText,questMessage,16,{.96f,.89f,.76f,1});
        if (staminaFraction >= 0.0f) {
            const float x = 16 * scale;
            const float y = h - 49 * scale;
            drawMenuPlate({x, y, 205 * scale, 33 * scale}, scale, 15);
            canvas.text("Stamina", x + 45 * scale, y + 16.5f * scale, 16 * scale, gold);
            canvas.fill({x + 84 * scale, y + 11 * scale, 110 * scale, 11 * scale}, border);
            canvas.fill({x + 85 * scale, y + 12 * scale, 108 * scale, 9 * scale}, panel);
            const float fillWidth = 108 * std::min(1.0f, staminaFraction) * scale;
            if (fillWidth > 0)
                canvas.fill({x + 85 * scale, y + 12 * scale, fillWidth, 9 * scale}, gold);
            if (combatReady || health < 1.0f) {
                const float healthY = y - 38 * scale;
                drawMenuPlate({x, healthY, 205 * scale, 33 * scale}, scale, 15);
                canvas.text("Health", x + 45 * scale, healthY + 16.5f * scale, 16 * scale, gold);
                canvas.fill({x + 84 * scale, healthY + 11 * scale, 110 * scale, 11 * scale}, border);
                canvas.fill({x + 85 * scale, healthY + 12 * scale, 108 * scale, 9 * scale}, panel);
                if (health > 0.0f)
                    canvas.fill({x + 85 * scale, healthY + 12 * scale, 108 * health * scale, 9 * scale}, woundRed);
            }
            if (armourCondition >= 0.0f) {
                const float armourY = y - 76 * scale;
                drawMenuPlate({x, armourY, 205 * scale, 33 * scale}, scale, 15);
                if (armourCondition > 0.0f) {
                    canvas.text("Armour", x + 45 * scale, armourY + 16.5f * scale, 16 * scale, gold);
                    canvas.fill({x + 84 * scale, armourY + 11 * scale, 110 * scale, 11 * scale}, border);
                    canvas.fill({x + 85 * scale, armourY + 12 * scale, 108 * scale, 9 * scale}, panel);
                    canvas.fill({x + 85 * scale, armourY + 12 * scale, 108 * armourCondition * scale, 9 * scale},
                        {0.56f, 0.69f, 0.77f, 1.0f});
                } else {
                    canvas.text("Armour broken", x + 102.5f * scale, armourY + 16.5f * scale, 16 * scale, woundRed);
                }
            }
        }
        if (combatReady) {
            const float centreX = w * 0.5f, centreY = h * 0.5f;
            const float size = (meleeHit ? 12.0f : 6.0f) * scale;
            canvas.diamond({centreX - size * 0.5f, centreY - size * 0.5f, size, size}, panel);
            const float inner = size - 2 * scale;
            canvas.diamond({centreX - inner * 0.5f, centreY - inner * 0.5f, inner, inner},
                meleeHit ? woundRed : gold);
            if (targetLocked) {
                for (const float side : {-1.0f, 1.0f}) {
                    const float x = centreX + (side * 13.0f - 1.0f) * scale;
                    canvas.fill({x, centreY - 5 * scale, 2 * scale, 10 * scale}, gold);
                }
            }
            if (crouched) {
                const UiColour tint = eye == UiCanvas::Eye::Closed ? UiColour{.91f,.86f,.73f,.86f} :
                    eye == UiCanvas::Eye::Half ? gold : UiColour{1,.42f,.29f,1};
                canvas.eyeIcon({centreX-14*scale,centreY-38*scale,28*scale,16*scale},eye,tint);
            }
            if (surpriseHit || lowCeiling) {
                const float y = centreY - (crouched ? 48 : 30) * scale;
                const char* note = surpriseHit ? "2x" : "Low ceiling";
                canvas.text(note,centreX+scale,y+scale,14*scale,panel);
                canvas.text(note,centreX,y,14*scale,gold);
            }
            if (guardFeedback)
                canvas.text(guardFeedback, centreX, centreY + 25 * scale, 17 * scale, gold);
            else if (!personName.empty()) {
                const float y = centreY + 24 * scale;
                canvas.text(personName, centreX, y + scale, 17 * scale, panel);
                canvas.text(personName, centreX, y, 17 * scale, {1,.88f,.66f,1});
            }
        }
        if (interactionPrompt) {
            const float labelWidth=canvas.textWidth(interactionPrompt,18*scale);
            const float width=labelWidth+51*scale;
            const float x=right-width, y=h-50*scale;
            drawMenuPlate({x,y,width,34*scale},scale,15);
            canvas.fill({x+11*scale,y+7*scale,20*scale,20*scale},border);
            canvas.fill({x+12*scale,y+8*scale,18*scale,18*scale},panel);
            const char* use=keyLabel(SDL_SCANCODE_E);
            canvas.text(use,x+21*scale,y+17*scale,(std::strlen(use)>1 ? 9 : 17)*scale,gold);
            canvas.text(interactionPrompt,x+38*scale+labelWidth/2,y+17*scale,18*scale,gold);
        }
        if (activity && activity->message) {
            const float opacity = activity->opacity();
            canvas.fill({0,0,w,h}, {0,0,0,opacity});
            canvas.text(activity->message, w*.5f, h*.5f, 26*scale,
                {gold[0], gold[1], gold[2], opacity*opacity});
        }
        canvas.end();
        return;
    }

    if (titleVisible()) drawTitleBackground(w, h);
    else canvas.fill({0, 0, w, h}, {0.015f, 0.017f, 0.023f, 0.66f});
    const auto fill = [&](UiRect r, UiColour colour) { canvas.fill(layout.rect(r), colour); };
    const auto text = [&](const std::string& label, float x, float y, float size, UiColour colour) {
        canvas.text(label, layout.x + x * layout.scale, layout.y + y * layout.scale,
            size * layout.scale, colour);
    };
    if (screen == Screen::Inventory) {
        const auto& state=*campaign;
        const auto& bag=state.bag;
        const auto icon=[&](int i,float x,float y,float size,bool owned) {
            if (itemIcons[i]) canvas.image(layout.rect({x-size/2,y-size/2,size,size}),
                itemIcons[i],owned ? 1.f : .38f);
        };
        const auto button=[&](UiRect r,const char* caption,bool available) {
            drawMenuPlate(layout.rect(r),layout.scale,15);
            if (!available) fill(r,{0,0,0,.42f});
            text(caption,r.x+r.w/2,r.y+r.h/2,18,available ? gold : muted);
        };
        drawMenuPlate(layout.rect({22,20,916,504}),layout.scale,20);
        text("Inventory",139,56,30,gold);
        text("Health   "+std::to_string(int(std::round(health*100)))+" / 100",418,56,18,muted);
        fill({493,51,110,10},panel);
        if (health>0) fill({494,52,108*health,8},woundRed);
        text("Purse    "+story::money(state.pennies),770,46,20,gold);
        text("12 pennies (d) = 1 shilling (s)",770,67,15,muted);
        fill({48,82,864,1},border);
        fill({310,94,1,313},border);
        fill({620,94,1,313},border);

        text("Provisions",174,101,21,gold);
        text("Valuables",174,251,21,gold);
        for (int i=0;i<story::StackCount;++i) {
            const auto row=inventoryRow(i);
            const float y=row.y+row.h/2;
            if (i==selected) {
                fill(row,{.33f,.24f,.14f,.92f});
                fill({row.x,row.y,3,row.h},gold);
            }
            const auto colour=i==selected || bag.items[i] ? gold : muted;
            icon(i,76,y,34,bag.items[i]>0);
            const auto name=story::goods[i].name;
            text(name,102+canvas.textWidth(name,18*layout.scale)/(2*layout.scale),y,18,colour);
            text("x"+std::to_string(bag.items[i]),269,y,17,colour);
        }
        text("Select with click, wheel or arrows",174,399,15,muted);

        const auto& item=story::goods[selected];
        const bool food=item.healing>0;
        const int count=bag.items[selected];
        text(item.name,465,109,25,gold);
        icon(selected,465,182,104,true);
        text(std::to_string(count)+" carried",465,250,18,muted);
        text(food ? "Restores "+std::to_string(item.healing)+" health" :
            "Sells for "+std::to_string(item.price)+" pennies each",465,277,20,gold);
        const char* reason=inventoryBlockReason();
        if (reason) text(reason,465,315,16,muted);
        else text(food ? "Eat to recover health" : "Sell to Nell at the market",465,315,16,muted);
        button(inventoryAction,food ? "Eat one    E" : "Sell one    E",!reason);
        if (!inventoryNotice.empty()) text(inventoryNotice,465,399,15,muted);
        else if (!reason) text(food ? std::string("Quick eat in play    ")+keyLabel(SDL_SCANCODE_H) :
            "Double-click a stack to sell one",465,399,15,muted);

        text("Equipment",770,101,21,gold);
        const auto condition=[](float n) -> std::string {
            if (n<0) return "Not owned";
            if (n==0) return "Broken";
            return std::to_string(int(std::round(n*100)))+"%";
        };
        const auto gear=[&](int slot,const char* name,const std::string& value,bool owned) {
            const float y=134.f+slot*36;
            icon(story::StackCount+slot,662,y,35,owned);
            text(name,731,y,17,muted);
            text(value,848,y,17,owned ? gold : muted);
        };
        gear(0,"Sword",!swordCarried ? "Not owned" : swordReady ? "Drawn" : "Sheathed",swordCarried);
        gear(1,"Shield",condition(shieldCondition),shieldCondition>=0);
        gear(2,"Armour",condition(armourCondition),armourCondition>=0);
        if (armourCondition>0) text(state.lined ? "Lined  50% protection" : "40% protection",702,237,15,gold);
        if (state.blessed) text("Blessing active",843,237,15,gold);
        fill({637,254,267,1},border);
        text("Quest items",770,274,20,gold);
        const auto held=state.questItems();
        if (held.empty()) text("No quest items carried",770,309,16,muted);
        const bool split=held.size()>5;
        for (std::size_t i=0;i<held.size();++i)
            text(held[i],split ? 701.f+139*(i%2) : 770.f,299.f+(split ? 17*(i/2) : 22*i),split ? 14 : 17,muted);

        fill({48,420,864,1},border);
        text("Recent gains",116,462,18,gold);
        if (!bag.recent.front().amount) text("No rewards yet",273,462,16,muted);
        for (std::size_t i=0;i<bag.recent.size();++i)
            if (bag.recent[i].amount)
                text(story::Inventory::describe(bag.recent[i]),273.f+181*(i%3),447.f+30*(i/3),16,i==0 ? gold : muted);
        button(inventoryClose,"Close   I",true);
        canvas.end();
        return;
    }
    if (screen==Screen::Summary) {
        drawMenuPlate(layout.rect({237,85,486,370}),layout.scale,25);
        text("For Hearth and Harbour",480,137,30,gold);
        text("Quests completed     "+std::to_string(campaign->reputation()),480,195,21,muted);
        text("Enemies defeated     "+std::to_string(kills),480,232,21,muted);
        text("Pennies earned     "+std::to_string(earnings),480,269,21,muted);
        text("Places discovered     "+std::to_string(explored->destinations.count()),480,306,21,muted);
        text("Minutes played     "+std::to_string(minutes),480,343,21,muted);
        text("Press any key to continue exploring",480,409,17,gold);
        canvas.end();
        return;
    }
    if (screen == Screen::Journal) {
        const auto& state=*campaign;
        const auto entries=journalEntries();
        drawMenuPlate(layout.rect({28,28,904,494}),layout.scale,20);
        const char* tabs[]={"Available","Active","Done","Missed"};
        for (int i=0;i<4;++i) {
            if (section==i) fill({51.f+74*i,52,73,34},border);
            text(tabs[i],87+74*i,69,16,i==section ? gold : muted);
        }
        fill({352,55,1,387},border);
        const int start=journalStart(entries);
        for (int row=0;row<12 && start+row<int(entries.size());++row) {
            int i=entries[start+row];
            const float y=109+row*28;
            if (i==page) fill({53,y-13,286,26},border);
            const char* mark=i==state.tracked && !hideTracking ? "> " : "";
            text(std::string(mark)+story::book[i].title,196,y,17,i==page ? gold : muted);
        }
        text("Close   J",845,490,17,gold);
        text("Left / Right   Sections     Wheel or arrows   Quests",495,490,16,muted);
        if (page<0) {
            text("No quests in this section",636,237,22,muted);
            canvas.end();
            return;
        }
        const auto& quest=story::book[page];
        if (state.open(page) && !state.fighting)
            text(page==state.tracked && !hideTracking ? (page>story::Ashes && state.current<=story::Ashes ? "Return to story   E" : "Hide marker   E") : "Track   E",136,490,17,gold);
        const char* labels[] = {"Locked","Available","In progress","Completed","Missed"};
        text(quest.title,636,78,27,gold);
        text((quest.act ? "Act " + std::to_string(quest.act) + "    " : "") +
            quest.giver + "    " + labels[int(state.status(page))],636,116,18,muted);
        text(page==story::Town && !state.requiredReady() && state.current==story::Town ?
            "Complete the refuge and muster quests before reporting in." :
            quest.description,636,163,17,gold);
        for (int i=0;i<state.size(page) && i<=state.progress[page];++i) {
            const bool past = i<state.progress[page];
            if (!past && (!state.open(page) || (page==story::Town && !state.requiredReady()))) break;
            text(std::string(past ? "+ " : "> ")+quest.steps[i].task,636,203+i*23,16,past ? muted : gold);
        }
        text(std::to_string(state.progress[page])+" / "+std::to_string(state.size(page))+
            (quest.pay ? "     Reward  "+std::to_string(quest.pay)+"d" : ""),636,426,17,muted);
        text("Purse  "+std::to_string(state.pennies)+"d     Provisions  "+std::to_string(state.bag.food())+
            "     Reputation  "+std::to_string(state.reputation()),480,460,17,gold);
        canvas.end();
        return;
    }
    static const char* labels[] = {
        "Resume", "New Game", "Load Game", "Save Game", "Map", "Options", "Quit to Menu", "Quit", "Load autosave"
    };
    if (screen == Screen::Title) {
        const float edge = layout.x + 338 * layout.scale;
        canvas.fill({0, 0, edge, h}, {0.045f, 0.047f, 0.057f, 0.94f});
        canvas.fill({edge, 0, layout.scale, h}, {0.54f, 0.44f, 0.29f, 0.75f});
        constexpr UiColour ivory{0.96f, 0.90f, 0.78f, 1};
        text("BATTLE FOR", 169.5f, 94, 33, gold);
        text("Plymouth", 169.5f, 148, 72, ivory);
        fill({91, 201, 157, 1}, border);
        for (int i = 0; i < rowCount(); ++i) {
            const auto action = menuAction(i);
            const auto r = itemRect(i);
            const bool available = action==MenuAction::Checkpoint ? checkpointAvailable : action!=MenuAction::LoadGame || loadAvailable;
            const bool highlighted = i == selected;
            if (highlighted) {
                fill(r, available ? UiColour{0.24f, 0.15f, 0.12f, 0.94f} : panel);
                fill({r.x, r.y, 2, r.h}, available ? gold : border);
            }
            fill({r.x, r.y + r.h - 1, r.w, 1}, {0.54f, 0.44f, 0.29f, 0.30f});
            const UiColour colour = available ? (highlighted ? ivory : muted) : UiColour{0.52f, 0.51f, 0.50f, 1};
            text(labels[static_cast<int>(action)], 169.5f, r.y + r.h * 0.5f, 25, colour);
        }
        if (menuNotice || (!loadAvailable && !checkpointAvailable))
            text(menuNotice ? menuNotice : "No saved game", 169.5f, 496, 17, muted);
        canvas.end();
        return;
    }

    const float panelHeight = screen == Screen::Options ? 428.0f : 399.0f;
    drawMenuPlate(layout.rect({232, 70, 496, panelHeight}), layout.scale);
    text(screen == Screen::Pause ? "Paused" : editingKeys ? "Controls" : "Options", 480, 119, 39, gold);
    fill({267, 146, 426, 1}, border);

    const float hover = 0.87f + 0.08f * std::sin(SDL_GetTicks() * 0.005f);
    for (int i = 0; i < rowCount(); ++i) {
        const UiRect r = itemRect(i);
        const bool highlighted = i == selected;
        if (screen == Screen::Options && i < optionsBackRow()) {
            fill(r, highlighted ? UiColour{0.18f, 0.145f, 0.095f, 1} : UiColour{0.09f, 0.095f, 0.10f, 1});
            if (editingKeys) {
                const char* names[]={"Forward","Back","Left","Right","Jump","Toggle crouch","Eat food",
                    "Focus","Draw / sheathe","Interact","Talk","Withdraw","Restore defaults"};
                text(names[i],392,r.y+r.h/2,18,highlighted ? gold : muted);
                if (i<12) text(listening && highlighted ? "Press a key" : SDL_GetScancodeName(bindings[i]),
                    602,r.y+r.h/2,18,gold);
                continue;
            }
            const char* labels[] = {"Mouse sensitivity", "Vertical sync", "FPS counter",
                "Scenery distance", "Grass distance", "Shadows", "Display mode", "Music volume", "Mute music", "Effects volume",
                "Vertical FOV", "Head bob", "Sprint", "Controls"};
            constexpr const char* modes[] = {"< Fullscreen >", "< Windowed >", "< Borderless window >"};
            const std::string values[] = {"< " + std::to_string(sensitivity) + "% >",
                verticalSync ? "On" : "Off", fpsEnabled ? "On" : "Off",
                "< " + std::to_string(int(viewDistance())) + " m >",
                "< " + std::to_string(int(grassDistance())) + " m >", shadowsEnabled ? "On" : "Off", modes[int(displayMode)],
                "< " + std::to_string(musicVolume) + "% >", musicMuted ? "On" : "Off",
                "< " + std::to_string(effectsVolume) + "% >", "< "+std::to_string(fov)+" degrees >",
                "< "+std::to_string(bob)+"% >",sprintToggle ? "Toggle" : "Hold","Edit keys"};
            text(labels[i], 392, r.y + r.h * 0.5f, 18, highlighted ? gold : muted);
            text(values[i], 602, r.y + r.h * 0.5f, 18, gold);
            continue;
        }
        const char* label = screen == Screen::Pause ? labels[static_cast<int>(menuAction(i))] : "Back";
        if (highlighted) {
            fill({r.x - 15, r.y + r.h * 0.5f - 1, 22, 2}, {gold[0], gold[1], gold[2], hover});
            fill({r.x + r.w - 7, r.y + r.h * 0.5f - 1, 22, 2}, {gold[0], gold[1], gold[2], hover});
        }
        if (menuButtonTexture) canvas.image(layout.rect(r), menuButtonTexture, highlighted ? 1.0f : 0.82f);
        else fill(r, panel);
        text(label, r.x + r.w * 0.5f, r.y + r.h * 0.5f, 26, highlighted ? gold : muted);
    }
    if (screen == Screen::Options) {
        if (menuNotice && !editingKeys) text(menuNotice,480,512,17,gold);
        else text(editingKeys ? "Letters, digits or Space    I, J, M and G reserved    Esc cancels    Duplicate keys swap" :
             "F5   Save     F9   Load     F10   Hide HUD     Ctrl   Hold crouch     Shift   Sprint",480,512,17,muted);
    }
    if (screen == Screen::Pause && menuNotice) text(menuNotice, 480, 492, 19, gold);
    canvas.end();
}

void GameUi::release()
{
    if (menuCursor) {
        SDL_SetCursor(SDL_GetDefaultCursor());
        SDL_DestroyCursor(menuCursor);
        menuCursor = nullptr;
    }
    glDeleteTextures(1, &titleArtwork.texture);
    glDeleteTextures(1, &menuButtonTexture);
    glDeleteTextures(1, &menuPlateTexture);
    glDeleteTextures(static_cast<GLsizei>(itemIcons.size()),itemIcons.data());
    itemIcons.fill(0);
    glDeleteTextures(1, &compassMarkerTexture);
    glDeleteTextures(1, &mapTexture);
    glDeleteTextures(1, &fogTexture);
    glDeleteTextures(1, &mapFrameTexture);
}
