#define GLEW_STATIC

#include "LoadingScreen.h"
#include "MapTextures.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <string>

namespace {
constexpr char artworkDirectory[] = "assets/loading";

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
    char** matches = SDL_GlobDirectory(artworkDirectory, "*.png", SDL_GLOB_CASEINSENSITIVE, &count);
    if (!matches) return;
    std::vector<std::string> names(matches, matches + count);
    SDL_free(matches);
    std::sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) {
        const long first = slideNumber(a), second = slideNumber(b);
        return first != second ? first < second : a < b;
    });
    MapTextures loader;
    for (const auto& name : names) {
        const std::string path = std::string(artworkDirectory) + '/' + name;
        const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path.c_str(), -1, nullptr, 0);
        if (size <= 0) continue;
        std::wstring widePath(size, L'\0');
        if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path.c_str(), -1, &widePath[0], size))
            continue;
        const GLuint texture = loader.loadPng(widePath.c_str());
        if (!texture) continue;
        GLint width = 0, height = 0;
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &width);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &height);
        if (width > 0 && height > 0) slides.push_back({texture, float(width) / height});
        else glDeleteTextures(1, &texture);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
}

void LoadingScreen::drawArtwork(float width, float height, Uint64 elapsed)
{
    canvas.fill({0, 0, width, height}, {0, 0, 0, 1});
    if (slides.empty()) return;

    constexpr Uint64 slideMs = 6500;
    constexpr Uint64 fadeMs = 1400;
    const auto current = (elapsed / slideMs) % slides.size();
    const auto draw = [&](std::size_t index, float opacity) {
        const auto& image = slides[index];
        const float w = std::max(width, height * image.aspect);
        const float h = w / image.aspect;
        canvas.image({(width - w) * 0.5f, (height - h) * 0.5f, w, h}, image.texture, opacity);
    };
    draw(current, ease(float(elapsed) / 500.0f));
    const Uint64 position = elapsed % slideMs;
    if (slides.size() > 1 && position >= slideMs - fadeMs) {
        const float blend = ease(float(position - (slideMs - fadeMs)) / fadeMs);
        draw((current + 1) % slides.size(), blend);
    }
    canvas.shadeBottom({0, height * 0.39f, width, height * 0.61f}, 0.93f);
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
    canvas.progressRing({width - margin - diameter, height - margin - diameter, diameter, diameter},
        shownProgress, float(elapsed % 1250) / 1250, {0.89f, 0.77f, 0.57f, 1});

    static constexpr const char* tips[][2] = {
        {"Press F2 to switch between walking and flying.", "The council is still working on the flight permit."},
        {"Press E near a door while walking.", "A surprisingly effective alternative to headbutting it."},
        {"Let your stamina recover before sprinting again.", "The cobbles aren't going anywhere. The cobbles are very patient."},
        {"Use the compass to find your bearings.", "Getting lost is only sightseeing if you look confident."},
        {"Hold Shift to sprint. Space is jump.", "Both are considered showing off in the Minster."},
        {"Press Escape to pause.", "Even medieval Plymouth can wait while you make a cup of tea."}
    };
    constexpr Uint64 tipDuration = 3800;
    const auto& tip = tips[(elapsed / tipDuration) % (sizeof(tips) / sizeof(tips[0]))];
    const Uint64 timeInTip = elapsed % tipDuration;
    const float opacity = std::min({1.0f, timeInTip / 210.0f, (tipDuration - timeInTip) / 280.0f});
    canvas.text(tip[0], width * 0.5f, height * 0.80f, 27 * scale, {0.97f, 0.94f, 0.88f, opacity});
    canvas.text(tip[1], width * 0.5f, height * 0.80f + 31 * scale, 23 * scale,
        {0.84f, 0.81f, 0.75f, opacity});
    canvas.end();
    SDL_GL_SwapWindow(window);
    return true;
}

void LoadingScreen::release()
{
    for (const auto& slide : slides) glDeleteTextures(1, &slide.texture);
    slides.clear();
}
