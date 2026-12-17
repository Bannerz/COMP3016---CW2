#define GLEW_STATIC

#include "UiCanvas.h"
#include "MapTextures.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#pragma comment(lib, "gdi32.lib")

namespace {
HFONT labelFont(int pixelHeight)
{
    const int fontHeight = std::max(1, static_cast<int>(std::lround(pixelHeight * 0.75f)));
    return CreateFontW(-fontHeight, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
        DEFAULT_PITCH, L"Georgia");
}

int labelPadding(int pixelHeight) { return std::max(2, pixelHeight / 8); }

GLuint compile(GLenum kind, const char* source)
{
    const GLuint shader = glCreateShader(kind);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint compiled = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled) return shader;
    char log[1024]{};
    glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
    std::fprintf(stderr, "UI shader failed: %s\n", log);
    glDeleteShader(shader);
    return 0;
}
}

bool UiRect::contains(float px, float py) const
{
    return px >= x && px < x + w && py >= y && py < y + h;
}

float UiCanvas::scaleForViewport(float width, float height)
{
    return std::min(width / designWidth, height / designHeight);
}

bool UiCanvas::create()
{
    const GLuint vertex = compile(GL_VERTEX_SHADER, R"GLSL(
        #version 410 core
        uniform vec4 uRect;
        uniform float uRotation;
        uniform vec2 uViewport;
        out vec2 uv;
        void main() {
            uv = vec2(float(gl_VertexID / 2), float(gl_VertexID % 2));
            vec2 pixelSize = uRect.zw * uViewport * 0.5;
            vec2 local = vec2((uv.x - 0.5) * pixelSize.x, (0.5 - uv.y) * pixelSize.y);
            float cosine = cos(uRotation), sine = sin(uRotation);
            vec2 rotated = vec2(cosine * local.x - sine * local.y,
                sine * local.x + cosine * local.y);
            vec2 centre = uRect.xy + vec2(uRect.z * 0.5, -uRect.w * 0.5);
            gl_Position = vec4(centre + vec2(2.0 * rotated.x / uViewport.x,
                2.0 * rotated.y / uViewport.y), 0, 1);
        }
    )GLSL");
    const GLuint fragment = compile(GL_FRAGMENT_SHADER, R"GLSL(
        #version 410 core
        uniform vec4 uRect;
        uniform int uStyle;
        uniform vec4 uColour;
        uniform vec2 uRing;
        uniform vec4 uSlice;
        uniform sampler2D uImage;
        in vec2 uv;
        out vec4 pixel;
        // Remap each axis into two fixed borders and a stretchable centre.
        float sliceAxis(float position, float sourceInset, float destinationInset) {
            float distanceFromCentre = abs(position - 0.5);
            float centreEnd = 0.5 - destinationInset;
            float mapped = distanceFromCentre < centreEnd
                ? distanceFromCentre * (0.5 - sourceInset) / centreEnd
                : 0.5 - (0.5 - distanceFromCentre) * sourceInset / destinationInset;
            return 0.5 + sign(position - 0.5) * mapped;
        }
        void main() {
            if (uStyle == 12) {
                pixel = texture(uImage, uv) * uColour.a;
            } else if (uStyle == 1 || uStyle == 7) {
                vec2 imageUv = uv;
                if (uStyle == 7) {
                    imageUv = vec2(sliceAxis(uv.x, uSlice.x, uSlice.z),
                        sliceAxis(uv.y, uSlice.y, uSlice.w));
                }
                vec4 colour = texture(uImage, imageUv);
                vec3 srgb = mix(1.055 * pow(colour.rgb, vec3(1.0 / 2.4)) - 0.055,
                    12.92 * colour.rgb, lessThanEqual(colour.rgb, vec3(0.0031308)));
                pixel = vec4(srgb, colour.a * uColour.a);
            } else if (uStyle == 2) {
                pixel = vec4(uColour.rgb, texture(uImage, uv).r * uColour.a);
            } else if (uStyle == 3) {
                float glow = 1.0 - smoothstep(0.0, 0.69, length((uv - vec2(0.5, 0.38))
                    * vec2(1.0, 1.1)));
                pixel = vec4(mix(vec3(0.030, 0.037, 0.047), vec3(0.13, 0.145, 0.16), glow), 1);
            } else if (uStyle == 4) {
                vec2 offset = uv - vec2(0.5);
                float radius = length(offset);
                float aa = fwidth(radius);
                float stroke = 1.0 - smoothstep(0.036 - aa, 0.036 + aa, abs(radius - 0.41));
                float turn = fract(atan(offset.x, -offset.y) / 6.2831853 + 1.0);
                float fill = step(turn, uRing.x);
                float activity = pow(0.5 + 0.5 * cos(6.2831853 * (turn - uRing.y)), 38.0);
                float brightness = mix(0.15 + 0.23 * activity, 0.72 + 0.28 * activity, fill);
                pixel = vec4(uColour.rgb, uColour.a * brightness * stroke);
            } else if (uStyle == 5) {
                pixel = vec4(0, 0, 0, smoothstep(0.0, 1.0, uv.y) * uColour.a);
            } else if (uStyle == 6) {
                vec2 point = (uv - vec2(0.5)) * 2.0;
                float alpha = exp(-3.5 * dot(point, point));
                pixel = vec4(uColour.rgb, uColour.a * alpha);
            } else if (uStyle == 8) {
                vec2 point = abs(uv * 2.0 - 1.0);
                float distance = point.x + point.y;
                float aa = fwidth(distance);
                pixel = vec4(uColour.rgb, uColour.a * (1.0 - smoothstep(1.0 - aa, 1.0, distance)));
            } else if (uStyle >= 9 && uStyle <= 11) {
                // Draw the three eye silhouettes in the same 28 x 16 sprite space.
                vec2 p = (uv - 0.5) * vec2(28.0, 16.0);
                p.x = abs(p.x);
                float curve = 1.0 - p.x * p.x / 132.25;
                float aa = max(0.15, 0.65 * fwidth(p.y));
                float ink, shape;
                if (uStyle == 9) {
                    float lid = length(vec2(max(p.x - 11.0, 0.0), p.y + 3.0 - 4.0 * max(curve, 0.04))) - 0.95;
                    vec2 lash = p - vec2(6.2, -0.3);
                    vec2 dir = vec2(1.4, 2.9);
                    lash -= dir * clamp(dot(lash, dir) / dot(dir, dir), 0.0, 1.0);
                    float middle = length(vec2(p.x, p.y - clamp(p.y, 1.0, 4.0)));
                    ink = min(lid, min(length(lash), middle) - 0.72);
                    shape = ink;
                } else {
                    float opening = uStyle == 10 ? 2.65 : 5.4;
                    shape = abs(p.y) - opening * curve;
                    float rim = length(vec2(max(p.x - 11.5, 0.0), abs(p.y) - opening * max(curve, 0.0))) - 0.84;
                    float iris = min(length(p) - (uStyle == 10 ? 2.15 : 2.75), -shape);
                    ink = min(rim, iris);
                    shape = min(shape, rim);
                }
                // Dark keyline against sky and sunlit surfaces.
                float coverage = 1.0 - smoothstep(-aa, aa, ink);
                float alpha = 1.0 - smoothstep(0.95-aa, 0.95+aa, shape);
                pixel = vec4(mix(vec3(0.055,0.04,0.03), uColour.rgb, coverage), alpha * uColour.a);
            } else {
                pixel = uColour;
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
            std::fprintf(stderr, "UI shader link failed: %s\n", log);
            glDeleteProgram(program);
            program = 0;
        }
    }
    glDeleteShader(vertex);
    glDeleteShader(fragment);
    if (!program) return false;

    rectUniform = glGetUniformLocation(program, "uRect");
    styleUniform = glGetUniformLocation(program, "uStyle");
    colourUniform = glGetUniformLocation(program, "uColour");
    ringUniform = glGetUniformLocation(program, "uRing");
    rotationUniform = glGetUniformLocation(program, "uRotation");
    sliceUniform = glGetUniformLocation(program, "uSlice");
    viewportUniform = glGetUniformLocation(program, "uViewport");
    glProgramUniform1i(program, glGetUniformLocation(program, "uImage"), 0);
    glGenVertexArrays(1, &vao);
    return true;
}

UiCanvas::Label UiCanvas::makeLabel(const std::string& text, int pixelHeight)
{
    const HDC dc = CreateCompatibleDC(nullptr);
    if (!dc) return {};
    const HFONT font = labelFont(pixelHeight);
    const auto oldFont = font ? SelectObject(dc, font) : nullptr;
    SIZE size{};
    GetTextExtentPoint32A(dc, text.c_str(), static_cast<int>(text.size()), &size);
    const int padding = labelPadding(pixelHeight);
    const int layoutWidth = (std::max(1L, size.cx) + padding + 3) & ~3;
    // GDI measures advances. Georgia's serifs can extend beyond either end
    // of that span. Keep the extra transparent pixels out of menu layout.
    const int margin = (pixelHeight / 4 + 3) & ~3;
    const int width = layoutWidth + 2 * std::max(4, margin);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -pixelHeight;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void* pixels = nullptr;
    const HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    GLuint texture = 0;
    if (bitmap) {
        const auto oldBitmap = SelectObject(dc, bitmap);
        std::memset(pixels, 0, static_cast<std::size_t>(width) * pixelHeight * 4);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        // Draw the exact run measured above without a second formatting pass.
        TextOutA(dc, (width - size.cx) / 2, (pixelHeight - size.cy) / 2,
            text.data(), static_cast<int>(text.size()));
        GdiFlush();
        const auto* bgra = static_cast<const unsigned char*>(pixels);
        std::vector<unsigned char> coverage(static_cast<std::size_t>(width) * pixelHeight);
        for (std::size_t i = 0; i < coverage.size(); ++i) coverage[i] = bgra[4 * i + 1];
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, width, pixelHeight, 0, GL_RED, GL_UNSIGNED_BYTE,
            coverage.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        SelectObject(dc, oldBitmap);
        DeleteObject(bitmap);
    }
    if (font) {
        SelectObject(dc, oldFont);
        DeleteObject(font);
    }
    DeleteDC(dc);
    return {texture, width, layoutWidth};
}

void UiCanvas::begin(float viewportWidth, float viewportHeight)
{
    if (width != viewportWidth || height != viewportHeight) clearLabels();
    width = viewportWidth;
    height = viewportHeight;
    glGetIntegerv(GL_CURRENT_PROGRAM, &oldProgram);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldVao);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &oldUnit);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &oldTexture);
    depth = glIsEnabled(GL_DEPTH_TEST);
    blend = glIsEnabled(GL_BLEND);
    cull = glIsEnabled(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(program);
    glBindVertexArray(vao);
}

void UiCanvas::end()
{
    if (depth) glEnable(GL_DEPTH_TEST);
    if (cull) glEnable(GL_CULL_FACE);
    if (!blend) glDisable(GL_BLEND);
    glBindTexture(GL_TEXTURE_2D, oldTexture);
    glActiveTexture(oldUnit);
    glBindVertexArray(oldVao);
    glUseProgram(oldProgram);
}

void UiCanvas::quad(UiRect rect, UiColour colour, int style, GLuint texture, float rotation)
{
    glUniform1i(styleUniform, style);
    glUniform4fv(colourUniform, 1, colour.data());
    glUniform1f(rotationUniform, rotation);
    glUniform2f(viewportUniform, width, height);
    glUniform4f(rectUniform, 2 * rect.x / width - 1, 1 - 2 * rect.y / height,
        2 * rect.w / width, 2 * rect.h / height);
    if (texture) glBindTexture(GL_TEXTURE_2D, texture);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void UiCanvas::fill(UiRect rect, UiColour colour)
{
    quad(rect, colour, 0);
}

void UiCanvas::eyeIcon(UiRect rect, Eye state, UiColour colour)
{
    quad(rect, colour, 9 + static_cast<int>(state));
}

void UiCanvas::diamond(UiRect rect, UiColour colour)
{
    quad(rect, colour, 8);
}

void UiCanvas::fillGlow(UiRect rect, UiColour colour)
{
    quad(rect, colour, 6);
}

void UiCanvas::backdrop()
{
    quad({0, 0, width, height}, {1, 1, 1, 1}, 3);
}

void UiCanvas::shadeBottom(UiRect rect, float opacity)
{
    quad(rect, {0, 0, 0, opacity}, 5);
}

void UiCanvas::premultipliedImage(UiRect rect, GLuint texture, float opacity)
{
    if (!texture) return;
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    quad(rect, {1, 1, 1, opacity}, 12, texture);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void UiCanvas::image(UiRect rect, GLuint texture, float opacity)
{
    if (texture) quad(rect, {1, 1, 1, opacity}, 1, texture);
}

void UiCanvas::nineSlice(UiRect rect, GLuint texture, std::array<float, 2> sourceInset, float borderPixels)
{
    if (!texture || rect.w <= 0 || rect.h <= 0 || borderPixels <= 0) return;
    const float inset = std::min(borderPixels, 0.49f * std::min(rect.w, rect.h));
    glUniform4f(sliceUniform, sourceInset[0], sourceInset[1], inset / rect.w, inset / rect.h);
    quad(rect, {1, 1, 1, 1}, 7, texture);
}

void UiCanvas::imageRotated(UiRect rect, GLuint texture, float opacity, float radians)
{
    if (texture) quad(rect, {1, 1, 1, opacity}, 1, texture, radians);
}

void UiCanvas::progressRing(UiRect rect, float progress, float revolution, UiColour colour)
{
    glUniform2f(ringUniform, progress, revolution);
    quad(rect, colour, 4);
}

UiCanvas::Label UiCanvas::labelFor(const std::string& value, int pixelHeight, TextSlot slot)
{
    Label label;
    if (slot != TextSlot::Cached) {
        auto& current = slot == TextSlot::Fps ? fpsLabel : serviceLabel;
        if (current.text != value || current.height != pixelHeight) {
            glDeleteTextures(1, &current.label.texture);
            current.label = makeLabel(value, pixelHeight);
            current.text = value;
            current.height = pixelHeight;
        }
        label = current.label;
    } else {
        auto result = labels[pixelHeight].try_emplace(value);
        if (result.second) result.first->second = makeLabel(value, pixelHeight);
        label = result.first->second;
    }
    return label;
}

int UiCanvas::textWidth(const std::string& value, float size, TextSlot slot)
{
    if (value.empty() || size<=0) return 0;
    return labelFor(value,std::max(1,int(std::lround(size))),slot).layoutWidth;
}

void UiCanvas::fitText(TextBlock& block, const std::string& value, float size, float maxWidth)
{
    const int pixels=std::max(1,int(std::lround(size)));
    const int limit=std::max(1,int(maxWidth));
    if (block.source==value && block.height==pixels && block.limit==limit) return;
    block={value,{},pixels,limit,0};
    if (value.empty()) return;

    // Measure with the same Georgia font as makeLabel, reserving its four-byte
    // alignment. Only finished lines go into the GL texture cache.
    const HDC dc=CreateCompatibleDC(nullptr);
    const HFONT font=dc ? labelFont(pixels) : nullptr;
    const auto oldFont=font ? SelectObject(dc,font) : nullptr;
    const int available=std::max(1,(limit & ~3)-labelPadding(pixels));
    std::size_t start=0;
    while (start<value.size()) {
        const int remaining=int(value.size()-start);
        int fit=0;
        SIZE extent{};
        if (!dc || !GetTextExtentExPointA(dc,value.data()+start,remaining,available,&fit,nullptr,&extent))
            fit=remaining;
        std::size_t end=start+std::max(1,fit);
        if (end<value.size()) {
            const auto space=value.rfind(' ',end);
            if (space!=std::string::npos && space>start) end=space;
        }
        const auto last=value.find_last_not_of(' ',end-1);
        if (last!=std::string::npos && last>=start) {
            block.lines.push_back(value.substr(start,last-start+1));
            block.width=std::max(block.width,textWidth(block.lines.back(),size));
        }
        start=value.find_first_not_of(' ',end);
    }
    if (font) {
        SelectObject(dc,oldFont);
        DeleteObject(font);
    }
    if (dc) DeleteDC(dc);
}

void UiCanvas::text(const std::string& value, float centreX, float centreY, float size,
    UiColour colour, TextSlot slot)
{
    if (value.empty() || size <= 0) return;
    const int pixelHeight = std::max(1, static_cast<int>(std::lround(size)));
    const Label label=labelFor(value,pixelHeight,slot);
    if (!label.texture) return;
    const float w = static_cast<float>(label.textureWidth);
    const float h = static_cast<float>(pixelHeight);
    quad({std::round(centreX - w * 0.5f), std::round(centreY - h * 0.5f), w, h},
        colour, 2, label.texture);
}

void UiCanvas::clearLabels()
{
    for (const auto& size : labels)
        for (const auto& item : size.second) glDeleteTextures(1, &item.second.texture);
    labels.clear();
    glDeleteTextures(1, &fpsLabel.label.texture);
    glDeleteTextures(1, &serviceLabel.label.texture);
    fpsLabel = {};
    serviceLabel = {};
}

void UiCanvas::release()
{
    clearLabels();
    glDeleteVertexArrays(1, &vao);
    glDeleteProgram(program);
    program = vao = 0;
}
