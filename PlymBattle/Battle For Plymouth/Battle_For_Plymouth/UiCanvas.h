#pragma once

#include <GL/glew.h>
#include <array>
#include <string>
#include <vector>
#include <unordered_map>

struct UiRect {
    float x, y, w, h;
    bool contains(float px, float py) const;
};

using UiColour = std::array<float, 4>;

class UiCanvas {
    struct Label {
        GLuint texture = 0;
        int textureWidth = 0;
        int layoutWidth = 0;
    };

    GLuint program = 0, vao = 0;
    GLint rectUniform = -1, styleUniform = -1, colourUniform = -1, ringUniform = -1;
    GLint rotationUniform = -1, viewportUniform = -1;
    GLint sliceUniform = -1;
    GLint oldProgram = 0, oldVao = 0, oldUnit = 0, oldTexture = 0;
    bool depth = false, blend = false, cull = false;
    float width = 0, height = 0;
    std::unordered_map<int, std::unordered_map<std::string, Label>> labels;
    struct DynamicLabel {
        Label label;
        std::string text;
        int height = 0;
    };
    DynamicLabel fpsLabel, serviceLabel;

    static Label makeLabel(const std::string& text, int pixelHeight);
    void clearLabels();
    void quad(UiRect rect, UiColour colour, int style, GLuint texture = 0, float rotation = 0.0f);

public:
    static constexpr float designWidth = 960.0f;
    static constexpr float designHeight = 540.0f;
    static float scaleForViewport(float width, float height);
    bool create();
    void release();
    void begin(float viewportWidth, float viewportHeight);
    void end();
    void fill(UiRect rect, UiColour colour);
    enum class Eye { Closed, Half, Open };
    void eyeIcon(UiRect rect, Eye state, UiColour colour);
    void diamond(UiRect rect, UiColour colour);
    void fillGlow(UiRect rect, UiColour colour);
    void backdrop();
    void shadeBottom(UiRect rect, float opacity);
    void image(UiRect rect, GLuint texture, float opacity = 1.0f);
    void premultipliedImage(UiRect rect, GLuint texture, float opacity);
    void nineSlice(UiRect rect, GLuint texture, std::array<float, 2> sourceInset, float borderPixels);
    void imageRotated(UiRect rect, GLuint texture, float opacity, float radians);
    void progressRing(UiRect rect, float progress, float revolution, UiColour colour);
    enum class TextSlot { Cached, Fps, Service };
    struct TextBlock {
        std::string source;
        std::vector<std::string> lines;
        int height = 0, limit = 0, width = 0;
    };
    // Sizes and widths are in drawable pixels, including the texture padding.
    int textWidth(const std::string& value, float size, TextSlot slot = TextSlot::Cached);
    void fitText(TextBlock& block, const std::string& value, float size, float maxWidth);
    void text(const std::string& value, float centreX, float centreY, float size,
        UiColour colour, TextSlot slot = TextSlot::Cached);
private:
    Label labelFor(const std::string& value, int pixelHeight, TextSlot slot);
};
