#define GLEW_STATIC

#include "LoadingScreen.h"
#include "WebPTexture.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <limits>
#include <numeric>
#include <random>
#include <string>

namespace {
    constexpr char artworkDirectory[] = "assets/loading";

    std::mt19937& randomEngine()
    {
        static thread_local std::mt19937 engine = [] {
            std::random_device rd;
            std::seed_seq seed{ rd(), rd(), rd(), rd(), rd(), rd(), rd(), rd() };
            return std::mt19937(seed);
            }();
        return engine;
    }

    float ease(float t)
    {
        t = std::max(0.0f, std::min(1.0f, t));
        return t * t * (3.0f - 2.0f * t);
    }

    long slideNumber(const std::string& name)
    {
        const auto hyphen = name.rfind('-');
        const auto dot = name.rfind('.');
        if (hyphen == std::string::npos || dot == std::string::npos || hyphen + 1 >= dot ||
            name.find_first_not_of("0123456789", hyphen + 1) != dot)
            return std::numeric_limits<long>::max();
        return std::strtol(name.c_str() + hyphen + 1, nullptr, 10);
    }
}

void LoadingScreen::loadArtwork()
{
    int count = 0;
    char** matches = SDL_GlobDirectory(artworkDirectory, "*.webp", SDL_GLOB_CASEINSENSITIVE, &count);
    if (!matches) return;
    std::vector<std::string> names(matches, matches + count);
    SDL_free(matches);
    std::sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) {
        const long first = slideNumber(a), second = slideNumber(b);
        return first != second ? first < second : a < b;
        });
    for (const auto& name : names) {
        const std::string path = std::string(artworkDirectory) + '/' + name;
        int width = 0, height = 0;
        const GLuint texture = WebPTextures::load(path.c_str(), width, height);
        if (texture) slides.push_back({ texture, float(width) / height });
    }
    std::shuffle(slides.begin(), slides.end(), randomEngine());
    glBindTexture(GL_TEXTURE_2D, 0);
}

void LoadingScreen::drawArtwork(float width, float height, Uint64 elapsed)
{
    canvas.fill({ 0, 0, width, height }, { 0, 0, 0, 1 });
    if (slides.empty()) return;

    constexpr Uint64 slideMs = 6500;
    constexpr Uint64 fadeMs = 1400;
    const auto current = (elapsed / slideMs) % slides.size();
    const auto draw = [&](std::size_t index, float opacity) {
        const auto& image = slides[index];
        const float w = std::max(width, height * image.aspect);
        const float h = w / image.aspect;
        canvas.image({ (width - w) * 0.5f, (height - h) * 0.5f, w, h }, image.texture, opacity);
        };
    draw(current, ease(float(elapsed) / 500.0f));
    const Uint64 position = elapsed % slideMs;
    if (slides.size() > 1 && position >= slideMs - fadeMs) {
        const float blend = ease(float(position - (slideMs - fadeMs)) / fadeMs);
        draw((current + 1) % slides.size(), blend);
    }
    canvas.shadeBottom({ 0, height * 0.39f, width, height * 0.61f }, 0.93f);
}

bool LoadingScreen::update(float progress, bool force)
{
    if (cancelled) return false;
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED ||
            (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == SDL_SCANCODE_ESCAPE)) {
            cancelled = true;
            SDL_HideWindow(window);
            return false;
        }
        if (event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED || event.type == SDL_EVENT_WINDOW_EXPOSED)
            force = true;
    }
    if (!startedAt) {
        loadArtwork();
        startedAt = SDL_GetTicks();
    }
    const Uint64 now = SDL_GetTicks();
    if (!force && now - lastFrame < 33) return true;
    const float dt = static_cast<float>(std::min(now - lastFrame, Uint64(160))) / 1000.0f;
    lastFrame = now;

    int width = 0, height = 0;
    if (!SDL_GetWindowSizeInPixels(window, &width, &height) || width <= 0 || height <= 0) return true;
    glViewport(0, 0, width, height);
    canvas.begin(float(width), float(height));
    const Uint64 elapsed = now - startedAt;
    drawArtwork(float(width), float(height), elapsed);

    const float scale = UiCanvas::scaleForViewport(float(width), float(height));
    const float diameter = 40 * scale;
    const float margin = 22 * scale;
    const float target = std::max(shownProgress, std::min(1.0f, progress));
    shownProgress = target >= 1.0f ? 1.0f
        : shownProgress + (target - shownProgress) * (1.0f - std::exp(-12.0f * dt));
    canvas.progressRing({ width - margin - diameter, height - margin - diameter, diameter, diameter },
        shownProgress, float(elapsed % 1250) / 1250, { 0.89f, 0.77f, 0.57f, 1 });

    static constexpr const char* tips[][2] = {
        {
            "Press F2 to switch between walking and flying.",
            "The council is still reviewing your flight permit."
        },
        {
            "Press E near a door while walking to interact with it.",
            "A surprisingly effective alternative to headbutting it."
        },
        {
            "Allow your stamina to recover before sprinting again.",
            "The cobbles aren't going anywhere. They've been here for centuries."
        },
        {
            "Use the compass to find your bearings.",
            "Getting lost is only sightseeing if you look confident."
        },
        {
            "Hold Shift to sprint and press Space to jump.",
            "Both are considered showing off in the Minster."
        },
        {
            "Press Escape to pause the game.",
            "Even medieval Plymouth can wait while you make a cup of tea."
        },
        {
            "Press C or Left Ctrl to crouch.",
            "For once, keeping a low profile is literally the solution."
        },
        {
            "Sneak attacks deal twice the normal damage.",
            "Chivalry is admirable. A tactical advantage is considerably more useful."
        },
        {
            "Explore the world to reveal undiscovered areas of your map.",
            "The cartographer isn't lazy. You're simply doing his job."
        },
        {
            "Approach enemies carefully to perform sneak attacks.",
            "Announcing your arrival somewhat defeats the purpose."
        },
        {
            "Manage your stamina carefully during combat.",
            "Being exhausted is a poor defence against a sword."
        },
        {
            "Explore beyond the main streets of Plymouth.",
            "Not everything worth finding has a signpost."
        },
        {
            "Speak to the inhabitants of Plymouth to discover quests.",
            "Everyone has a problem. Apparently, they're all yours."
        },
        {
            "Visit the blacksmith to acquire a sword.",
            "Pointed arguments tend to be more persuasive."
        },
        {
            "Find a shield and armour before facing greater dangers.",
            "Medieval healthcare leaves much to be desired."
        },
        {
            "Take time to explore Plymouth's landmarks.",
            "They took considerably longer to build than they do to visit."
        },
        {
            "Keep an eye on your surroundings when travelling.",
            "Bandits rarely introduce themselves beforehand."
        },
        {
            "Prepare yourself before undertaking dangerous quests.",
            "Optimism is not a recognised form of armour."
        },
        {
            "Consider a stealthy approach when facing multiple enemies.",
            "Being outnumbered is rarely a sign of good planning."
        },
        {
            "Explore unfamiliar paths and alleyways.",
            "The scenic route occasionally involves mortal peril."
        },
        {
            "Choose your battles carefully.",
            "There is a fine distinction between bravery and poor judgement."
        },
        {
            "Familiarise yourself with the layout of Plymouth.",
            "The town predates sensible urban planning."
        },
        {
            "Complete quests to prepare for the challenges ahead.",
            "A hero's work is never done. Neither is his paperwork."
        },
        {
            "Do not underestimate an ordinary bandit.",
            "He may be poorly dressed, but his sword is perfectly functional."
        },
        {
            "Remember to look around while exploring.",
            "The ground is historically accurate, but there are other things to see."
        },
        {
            "Take your time when exploring the countryside.",
            "The fifteenth century had remarkably little concern for efficiency."
        },
        {
            "Use stealth to your advantage.",
            "The best fight is sometimes the one nobody notices."
        },
        {
            "Plymouth's harbour is an important part of the town.",
            "Ships bring trade, prosperity and occasionally considerable inconvenience."
        },
        {
            "Ensure you are properly equipped before entering combat.",
            "A tunic is a fashion statement, not a defensive strategy."
        },
        {
            "Explore Plymouth at your own pace.",
            "You've already travelled back six centuries. There's no particular rush."
        },
        {
            "Use the Right Mouse Button to block incoming attacks.",
            "Ideally, the sword should hit something other than you."
        },
        {
            "Press 1 to equip or unequip your equipment.",
            "Walking around armed to the teeth is not always socially appropriate."
        },
        {
            "Remember to equip your equipment before entering combat.",
            "An unequipped sword is merely an expensive possession."
        },
        {
            "Remember to block as well as attack during combat.",
            "Your opponent is unlikely to respect your turn."
        },
        {
            "Use blocking to defend yourself against enemy attacks.",
            "There is no shame in being difficult to kill."
        },
        {
            "Crouch and approach enemies undetected to perform sneak attacks.",
            "The element of surprise remains remarkably affordable."
        },
        {
            "Equip your weapons before approaching hostile enemies.",
            "Negotiations have a tendency to deteriorate rather quickly."
        },
        {
            "Combine blocking, attacking and movement during combat.",
            "Standing perfectly still is a strategy best reserved for statues."
        },
        {
            "Press 1 to put away your equipment when exploring.",
            "Not every trip to the market requires a declaration of war."
        },
        {
            "Remember that blocking can help you survive difficult encounters.",
            "Plymouth's graveyards are quite sufficiently occupied."
        }
    };
    constexpr Uint64 tipDuration = 3800;
    constexpr std::size_t tipCount = sizeof(tips) / sizeof(tips[0]);

    if (tipOrder.empty()) {
        tipOrder.resize(tipCount);
        std::iota(tipOrder.begin(), tipOrder.end(), std::size_t{ 0 });
        std::shuffle(tipOrder.begin(), tipOrder.end(), randomEngine());
    }

    const auto tipIndex = tipOrder[(elapsed / tipDuration) % tipOrder.size()];
    const auto& tip = tips[tipIndex];
    const Uint64 timeInTip = elapsed % tipDuration;
    const float opacity = std::min({ 1.0f, timeInTip / 210.0f, (tipDuration - timeInTip) / 280.0f });
    canvas.text(tip[0], width * 0.5f, height * 0.80f, 27 * scale, { 0.97f, 0.94f, 0.88f, opacity });
    canvas.text(tip[1], width * 0.5f, height * 0.80f + 31 * scale, 23 * scale,
        { 0.84f, 0.81f, 0.75f, opacity });
    canvas.end();
    SDL_GL_SwapWindow(window);
    return true;
}

void LoadingScreen::release()
{
    for (const auto& slide : slides) glDeleteTextures(1, &slide.texture);
    slides.clear();
}
