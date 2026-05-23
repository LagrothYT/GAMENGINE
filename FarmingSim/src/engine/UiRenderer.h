#pragma once

#include <array>
#include <string>
#include <vector>

#include <glad/glad.h>

#include "Math.h"

namespace Engine
{
class UiRenderer
{
public:
    void initialize();
    void shutdown();

    void beginFrame(int framebufferWidth, int framebufferHeight);
    void drawRect(float x, float y, float width, float height, Vec3 color, float alpha = 1.0f);
    void drawBar(float x, float y, float width, float height, float fillAmount, Vec3 backColor, Vec3 fillColor);
    void drawText(const std::string& text, float x, float y, float fontSize, Vec3 color, float alpha = 1.0f);
    void endFrame();

private:
    struct UiVertex
    {
        float x = 0.0f;
        float y = 0.0f;
        float r = 1.0f;
        float g = 1.0f;
        float b = 1.0f;
        float a = 1.0f;
    };

    struct TextVertex
    {
        float x = 0.0f;
        float y = 0.0f;
        float u = 0.0f;
        float v = 0.0f;
        float r = 1.0f;
        float g = 1.0f;
        float b = 1.0f;
        float a = 1.0f;
    };

    struct GlyphInfo
    {
        float u0 = 0.0f;
        float v0 = 0.0f;
        float u1 = 0.0f;
        float v1 = 0.0f;
        float advance = 0.0f;
    };

    void addQuad(float x, float y, float width, float height, Vec3 color, float alpha);
    void addTextQuad(float x, float y, float width, float height, const GlyphInfo& glyph, Vec3 color, float alpha);
    void createFontAtlas();

    GLuint shader_ = 0;
    GLuint vao_ = 0;
    GLuint vbo_ = 0;
    GLint viewportLocation_ = -1;
    GLuint textShader_ = 0;
    GLuint textVao_ = 0;
    GLuint textVbo_ = 0;
    GLuint fontTexture_ = 0;
    GLint textViewportLocation_ = -1;
    std::array<GlyphInfo, 95> glyphs_{};
    int framebufferWidth_ = 1;
    int framebufferHeight_ = 1;
    bool depthWasEnabled_ = false;
    bool blendWasEnabled_ = false;
    std::vector<UiVertex> vertices_;
    std::vector<TextVertex> textVertices_;
};
}
