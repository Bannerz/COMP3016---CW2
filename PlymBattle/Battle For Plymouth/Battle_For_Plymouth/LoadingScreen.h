#pragma once

#include "MapTextures.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cstring>
#include <string>

#pragma comment(lib, "gdi32.lib")

class LoadingScreen {
    static constexpr int labelWidth = 480, labelHeight = 36;
    SDL_Window* window = nullptr;
    GLuint program = 0, vao = 0, logo = 0, label = 0;
    GLint rectLocation = -1, styleLocation = -1, colorLocation = -1;
    float logoAspect = 3.0f;
    Uint64 lastFrame = 0;
    bool cancelled = false;
    std::string currentLabel;

    static GLuint compile(GLenum kind, const char* source)
    {
        const GLuint shader = glCreateShader(kind);
        glShaderSource(shader, 1, &source, nullptr);
        glCompileShader(shader);
        GLint compiled = GL_FALSE;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
        if (compiled) return shader;
        char log[1024]{};
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        std::fprintf(stderr, "Loading screen shader failed: %s\n", log);
        glDeleteShader(shader);
        return 0;
    }

    void setLabel(const char* text)
    {
        if (currentLabel == text) return;
        HDC dc = CreateCompatibleDC(nullptr);
        if (!dc) return;
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = labelWidth;
        info.bmiHeader.biHeight = -labelHeight; // top row first, like the logo texture
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        void* pixels = nullptr;
        HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
        if (bitmap) {
            const auto oldBitmap = SelectObject(dc, bitmap);
            HFONT font = CreateFontW(-23, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                DEFAULT_PITCH, L"Segoe UI");
            const auto oldFont = font ? SelectObject(dc, font) : nullptr;
            std::memset(pixels, 0, labelWidth * labelHeight * 4);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, RGB(255, 255, 255));
            RECT rect{0, 0, labelWidth, labelHeight};
            DrawTextA(dc, text, -1, &rect, DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_NOPREFIX);
            GdiFlush();
            const auto* bgra = static_cast<const unsigned char*>(pixels);
            unsigned char coverage[labelWidth * labelHeight];
            for (int i = 0; i < labelWidth * labelHeight; ++i) coverage[i] = bgra[4 * i + 1];

            glBindTexture(GL_TEXTURE_2D, label);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, labelWidth, labelHeight,
                GL_RED, GL_UNSIGNED_BYTE, coverage);
            currentLabel = text;
            if (font) {
                SelectObject(dc, oldFont);
                DeleteObject(font);
            }
            SelectObject(dc, oldBitmap);
            DeleteObject(bitmap);
        }
        DeleteDC(dc);
    }

public:
    void create(SDL_Window* target)
    {
        window = target;
        const GLuint vertex = compile(GL_VERTEX_SHADER, R"GLSL(
            #version 410 core
            uniform vec4 uRect;
            out vec2 uv;
            void main() {
                uv = vec2(float(gl_VertexID / 2), float(gl_VertexID % 2));
                gl_Position = vec4(uRect.xy + vec2(uv.x, -uv.y) * uRect.zw, 0.0, 1.0);
            }
        )GLSL");
        const GLuint fragment = compile(GL_FRAGMENT_SHADER, R"GLSL(
            #version 410 core
            uniform int uStyle;
            uniform vec4 uColor;
            uniform sampler2D uImage;
            in vec2 uv;
            out vec4 pixel;
            void main() {
                if (uStyle == 1) {
                    vec4 logo = texture(uImage, uv);
                    vec3 srgb = mix(1.055 * pow(logo.rgb, vec3(1.0 / 2.4)) - 0.055,
                        12.92 * logo.rgb, lessThanEqual(logo.rgb, vec3(0.0031308)));
                    pixel = vec4(srgb, logo.a);
                } else if (uStyle == 2) {
                    pixel = vec4(uColor.rgb, texture(uImage, uv).r * uColor.a);
                } else if (uStyle == 3) {
                    float glow = 1.0 - smoothstep(0.0, 0.63, length((uv - vec2(0.5, 0.43))
                        * vec2(1.0, 1.13)));
                    pixel = vec4(mix(vec3(0.035, 0.045, 0.060), vec3(0.090, 0.114, 0.142), glow), 1.0);
                } else {
                    pixel = uColor;
                }
            }
        )GLSL");
        if (vertex && fragment) {
            program = glCreateProgram();
            glAttachShader(program, vertex);
            glAttachShader(program, fragment);
            glLinkProgram(program);
            GLint linked = GL_FALSE;
            glGetProgramiv(program, GL_LINK_STATUS, &linked);
            if (!linked) {
                char log[1024]{};
                glGetProgramInfoLog(program, sizeof(log), nullptr, log);
                std::fprintf(stderr, "Loading screen link failed: %s\n", log);
                glDeleteProgram(program);
                program = 0;
            }
        }
        glDeleteShader(vertex);
        glDeleteShader(fragment);
        if (!program) return;

        rectLocation = glGetUniformLocation(program, "uRect");
        styleLocation = glGetUniformLocation(program, "uStyle");
        colorLocation = glGetUniformLocation(program, "uColor");
        glProgramUniform1i(program, glGetUniformLocation(program, "uImage"), 0);
        glGenVertexArrays(1, &vao);
        glActiveTexture(GL_TEXTURE0);
        logo = MapTextures{}.loadPng(L"assets/ui/battle_for_plymouth_loading_logo.png");
        if (logo) {
            GLint width = 0, height = 0;
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &width);
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &height);
            if (height) logoAspect = static_cast<float>(width) / height;
        }
        glGenTextures(1, &label);
        glBindTexture(GL_TEXTURE_2D, label);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, labelWidth, labelHeight, 0, GL_RED, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    bool update(float progress, const char* status, bool force = false)
    {
        if (cancelled) return false;
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT ||
                (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
                    event.window.windowID == SDL_GetWindowID(window)) ||
                (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == SDL_SCANCODE_ESCAPE)) {
                cancelled = true;
                SDL_HideWindow(window);
                return false;
            }
            if (event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED ||
                event.type == SDL_EVENT_WINDOW_EXPOSED) force = true;
        }
        const Uint64 now = SDL_GetTicks();
        if (!program || (!force && now - lastFrame < 33)) return true;
        lastFrame = now;

        int width = 0, height = 0;
        if (!SDL_GetWindowSizeInPixels(window, &width, &height) || width <= 0 || height <= 0) return true;

        GLint oldProgram = 0, oldVao = 0, oldUnit = 0, oldTexture = 0;
        glGetIntegerv(GL_CURRENT_PROGRAM, &oldProgram);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldVao);
        glGetIntegerv(GL_ACTIVE_TEXTURE, &oldUnit);
        glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &oldTexture);
        const bool depth = glIsEnabled(GL_DEPTH_TEST);
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glViewport(0, 0, width, height);
        glUseProgram(program);
        glBindVertexArray(vao);
        setLabel(status);

        const auto rectangle = [&](int style, float x, float y, float w, float h) {
            glUniform1i(styleLocation, style);
            glUniform4f(rectLocation, 2.0f * x / width - 1.0f, 1.0f - 2.0f * y / height,
                2.0f * w / width, 2.0f * h / height);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        };
        rectangle(3, 0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height));
        if (logo) {
            const float w = std::min({0.84f * width, 0.43f * height * logoAspect, 1080.0f});
            const float h = w / logoAspect;
            glBindTexture(GL_TEXTURE_2D, logo);
            rectangle(1, (width - w) * 0.5f, 0.412f * height - h * 0.5f, w, h);
        }

        const float barWidth = std::min(width * 0.64f, 490.0f);
        const float barHeight = std::min(14.0f, std::max(7.0f, height * 0.018f));
        const float left = (width - barWidth) * 0.5f;
        const float top = height * 0.65f;
        glUniform4f(colorLocation, 0.43f, 0.36f, 0.26f, 1.0f);
        rectangle(0, left, top, barWidth, barHeight);
        glUniform4f(colorLocation, 0.082f, 0.093f, 0.108f, 1.0f);
        rectangle(0, left + 1.0f, top + 1.0f, barWidth - 2.0f, barHeight - 2.0f);
        glUniform4f(colorLocation, 0.88f, 0.72f, 0.44f, 1.0f);
        rectangle(0, left + 2.0f, top + 2.0f,
            std::max(0.0f, barWidth - 4.0f) * std::min(1.0f, std::max(0.0f, progress)), barHeight - 4.0f);
        if (!currentLabel.empty()) {
            glUniform4f(colorLocation, 0.82f, 0.82f, 0.79f, 1.0f);
            glBindTexture(GL_TEXTURE_2D, label);
            const float w = std::min(0.95f * width, float(labelWidth));
            rectangle(2, (width - w) * 0.5f, top + barHeight + 16.0f,
                w, w * labelHeight / labelWidth);
        }
        SDL_GL_SwapWindow(window);

        if (depth) glEnable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        glBindTexture(GL_TEXTURE_2D, oldTexture);
        glActiveTexture(oldUnit);
        glBindVertexArray(oldVao);
        glUseProgram(oldProgram);
        return true;
    }

    bool closed() const { return cancelled; }

    void release()
    {
        glDeleteTextures(1, &label);
        glDeleteTextures(1, &logo);
        glDeleteVertexArrays(1, &vao);
        glDeleteProgram(program);
        program = vao = logo = label = 0;
    }
};
