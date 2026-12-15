#pragma once

#include "UiCanvas.h"

#include <SDL3/SDL.h>
#include <vector>
#include <cstddef>

class LoadingScreen {
    struct Slide {
        GLuint texture;
        float aspect;
    };

    UiCanvas& canvas;
    SDL_Window* window;

    std::vector<Slide> slides;
    std::vector<std::size_t> tipOrder;

    Uint64 startedAt = 0;
    Uint64 lastFrame = 0;

    float shownProgress = 0.0f;
    bool cancelled = false;

    void loadArtwork();
    void drawArtwork(float width, float height, Uint64 elapsed);

public:
    LoadingScreen(UiCanvas& canvas, SDL_Window* window)
        : canvas(canvas), window(window) {
    }

    bool update(float progress, bool force = false);
    bool closed() const { return cancelled; }
    void release();
};