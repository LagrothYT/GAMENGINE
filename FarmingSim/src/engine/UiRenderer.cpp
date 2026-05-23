#include "UiRenderer.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>

#include <windows.h>

namespace Engine
{
namespace
{
constexpr int FirstGlyph = 32;
constexpr int LastGlyph = 126;
constexpr int GlyphCount = LastGlyph - FirstGlyph + 1;
constexpr int FontAtlasColumns = 16;
constexpr int FontAtlasRows = 6;
constexpr int FontCellWidth = 34;
constexpr int FontCellHeight = 42;
constexpr int FontAtlasWidth = FontAtlasColumns * FontCellWidth;
constexpr int FontAtlasHeight = FontAtlasRows * FontCellHeight;
constexpr float FontBasePixelHeight = 22.0f;

GLuint compileUiShader(GLenum type, const char* source)
{
    const GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);

    GLint success = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (!success)
    {
        char log[2048]{};
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        throw std::runtime_error(std::string("UI shader compilation failed:\n") + log);
    }

    return shader;
}

GLuint createProgram(const char* vertexSource, const char* fragmentSource)
{
    const GLuint vertex = compileUiShader(GL_VERTEX_SHADER, vertexSource);
    const GLuint fragment = compileUiShader(GL_FRAGMENT_SHADER, fragmentSource);
    const GLuint program = glCreateProgram();
    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glLinkProgram(program);

    GLint success = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &success);
    if (!success)
    {
        char log[2048]{};
        glGetProgramInfoLog(program, sizeof(log), nullptr, log);
        throw std::runtime_error(std::string("UI shader link failed:\n") + log);
    }

    glDeleteShader(vertex);
    glDeleteShader(fragment);
    return program;
}

GLuint createShapeShaderProgram()
{
    static constexpr const char* vertexSource = R"(
        #version 430 core
        layout (location = 0) in vec2 aPosition;
        layout (location = 1) in vec4 aColor;

        uniform vec2 uViewport;

        out vec4 vColor;

        void main()
        {
            vec2 normalized = vec2(
                (aPosition.x / uViewport.x) * 2.0 - 1.0,
                1.0 - (aPosition.y / uViewport.y) * 2.0);
            gl_Position = vec4(normalized, 0.0, 1.0);
            vColor = aColor;
        }
    )";

    static constexpr const char* fragmentSource = R"(
        #version 430 core
        in vec4 vColor;
        out vec4 fragColor;

        void main()
        {
            fragColor = vColor;
        }
    )";

    return createProgram(vertexSource, fragmentSource);
}

GLuint createTextShaderProgram()
{
    static constexpr const char* vertexSource = R"(
        #version 430 core
        layout (location = 0) in vec2 aPosition;
        layout (location = 1) in vec2 aTexCoord;
        layout (location = 2) in vec4 aColor;

        uniform vec2 uViewport;

        out vec2 vTexCoord;
        out vec4 vColor;

        void main()
        {
            vec2 normalized = vec2(
                (aPosition.x / uViewport.x) * 2.0 - 1.0,
                1.0 - (aPosition.y / uViewport.y) * 2.0);
            gl_Position = vec4(normalized, 0.0, 1.0);
            vTexCoord = aTexCoord;
            vColor = aColor;
        }
    )";

    static constexpr const char* fragmentSource = R"(
        #version 430 core
        in vec2 vTexCoord;
        in vec4 vColor;

        uniform sampler2D uFont;

        out vec4 fragColor;

        void main()
        {
            float coverage = texture(uFont, vTexCoord).r;
            fragColor = vec4(vColor.rgb, vColor.a * coverage);
        }
    )";

    return createProgram(vertexSource, fragmentSource);
}

int glyphIndex(char character)
{
    const unsigned char value = static_cast<unsigned char>(character);
    if (value < FirstGlyph || value > LastGlyph)
        return '?' - FirstGlyph;
    return static_cast<int>(value) - FirstGlyph;
}
}

void UiRenderer::initialize()
{
    shader_ = createShapeShaderProgram();
    viewportLocation_ = glGetUniformLocation(shader_, "uViewport");

    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);

    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(UiVertex), reinterpret_cast<void*>(offsetof(UiVertex, x)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(UiVertex), reinterpret_cast<void*>(offsetof(UiVertex, r)));
    glBindVertexArray(0);

    textShader_ = createTextShaderProgram();
    textViewportLocation_ = glGetUniformLocation(textShader_, "uViewport");
    glUseProgram(textShader_);
    glUniform1i(glGetUniformLocation(textShader_, "uFont"), 0);

    glGenVertexArrays(1, &textVao_);
    glGenBuffers(1, &textVbo_);

    glBindVertexArray(textVao_);
    glBindBuffer(GL_ARRAY_BUFFER, textVbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(TextVertex), reinterpret_cast<void*>(offsetof(TextVertex, x)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(TextVertex), reinterpret_cast<void*>(offsetof(TextVertex, u)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(TextVertex), reinterpret_cast<void*>(offsetof(TextVertex, r)));
    glBindVertexArray(0);

    createFontAtlas();
}

void UiRenderer::shutdown()
{
    if (fontTexture_)
    {
        glDeleteTextures(1, &fontTexture_);
        fontTexture_ = 0;
    }
    if (textVbo_)
    {
        glDeleteBuffers(1, &textVbo_);
        textVbo_ = 0;
    }
    if (textVao_)
    {
        glDeleteVertexArrays(1, &textVao_);
        textVao_ = 0;
    }
    if (textShader_)
    {
        glDeleteProgram(textShader_);
        textShader_ = 0;
    }
    if (vbo_)
    {
        glDeleteBuffers(1, &vbo_);
        vbo_ = 0;
    }
    if (vao_)
    {
        glDeleteVertexArrays(1, &vao_);
        vao_ = 0;
    }
    if (shader_)
    {
        glDeleteProgram(shader_);
        shader_ = 0;
    }

    viewportLocation_ = -1;
    textViewportLocation_ = -1;
    vertices_.clear();
    textVertices_.clear();
}

void UiRenderer::beginFrame(int framebufferWidth, int framebufferHeight)
{
    framebufferWidth_ = std::max(1, framebufferWidth);
    framebufferHeight_ = std::max(1, framebufferHeight);
    vertices_.clear();
    textVertices_.clear();

    depthWasEnabled_ = glIsEnabled(GL_DEPTH_TEST) == GL_TRUE;
    blendWasEnabled_ = glIsEnabled(GL_BLEND) == GL_TRUE;
}

void UiRenderer::drawRect(float x, float y, float width, float height, Vec3 color, float alpha)
{
    if (width <= 0.0f || height <= 0.0f || alpha <= 0.0f)
        return;
    addQuad(x, y, width, height, color, alpha);
}

void UiRenderer::drawBar(float x, float y, float width, float height, float fillAmount, Vec3 backColor, Vec3 fillColor)
{
    drawRect(x, y, width, height, backColor, 0.86f);
    const float fillWidth = std::clamp(fillAmount, 0.0f, 1.0f) * width;
    drawRect(x, y, fillWidth, height, fillColor, 0.95f);
}

void UiRenderer::drawText(const std::string& text, float x, float y, float fontSize, Vec3 color, float alpha)
{
    if (fontSize <= 0.0f || alpha <= 0.0f)
        return;

    const float scale = fontSize / FontBasePixelHeight;
    float cursorX = x;
    for (char character : text)
    {
        const GlyphInfo& glyph = glyphs_[glyphIndex(character)];
        addTextQuad(
            cursorX,
            y,
            static_cast<float>(FontCellWidth) * scale,
            static_cast<float>(FontCellHeight) * scale,
            glyph,
            color,
            alpha);
        cursorX += glyph.advance * scale;
    }
}

void UiRenderer::endFrame()
{
    if (vertices_.empty() && textVertices_.empty())
        return;

    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    if (!vertices_.empty())
    {
        glUseProgram(shader_);
        glUniform2f(viewportLocation_, static_cast<float>(framebufferWidth_), static_cast<float>(framebufferHeight_));
        glBindVertexArray(vao_);
        glBindBuffer(GL_ARRAY_BUFFER, vbo_);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices_.size() * sizeof(UiVertex)), vertices_.data(), GL_DYNAMIC_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices_.size()));
    }

    if (!textVertices_.empty())
    {
        glUseProgram(textShader_);
        glUniform2f(textViewportLocation_, static_cast<float>(framebufferWidth_), static_cast<float>(framebufferHeight_));
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, fontTexture_);
        glBindVertexArray(textVao_);
        glBindBuffer(GL_ARRAY_BUFFER, textVbo_);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(textVertices_.size() * sizeof(TextVertex)), textVertices_.data(), GL_DYNAMIC_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(textVertices_.size()));
    }

    glBindVertexArray(0);

    if (depthWasEnabled_)
        glEnable(GL_DEPTH_TEST);
    else
        glDisable(GL_DEPTH_TEST);

    if (blendWasEnabled_)
        glEnable(GL_BLEND);
    else
        glDisable(GL_BLEND);
}

void UiRenderer::addQuad(float x, float y, float width, float height, Vec3 color, float alpha)
{
    const UiVertex topLeft{ x, y, color.x, color.y, color.z, alpha };
    const UiVertex topRight{ x + width, y, color.x, color.y, color.z, alpha };
    const UiVertex bottomRight{ x + width, y + height, color.x, color.y, color.z, alpha };
    const UiVertex bottomLeft{ x, y + height, color.x, color.y, color.z, alpha };

    vertices_.push_back(topLeft);
    vertices_.push_back(bottomLeft);
    vertices_.push_back(bottomRight);
    vertices_.push_back(topLeft);
    vertices_.push_back(bottomRight);
    vertices_.push_back(topRight);
}

void UiRenderer::addTextQuad(float x, float y, float width, float height, const GlyphInfo& glyph, Vec3 color, float alpha)
{
    const TextVertex topLeft{ x, y, glyph.u0, glyph.v0, color.x, color.y, color.z, alpha };
    const TextVertex topRight{ x + width, y, glyph.u1, glyph.v0, color.x, color.y, color.z, alpha };
    const TextVertex bottomRight{ x + width, y + height, glyph.u1, glyph.v1, color.x, color.y, color.z, alpha };
    const TextVertex bottomLeft{ x, y + height, glyph.u0, glyph.v1, color.x, color.y, color.z, alpha };

    textVertices_.push_back(topLeft);
    textVertices_.push_back(bottomLeft);
    textVertices_.push_back(bottomRight);
    textVertices_.push_back(topLeft);
    textVertices_.push_back(bottomRight);
    textVertices_.push_back(topRight);
}

void UiRenderer::createFontAtlas()
{
    BITMAPINFO bitmapInfo{};
    bitmapInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bitmapInfo.bmiHeader.biWidth = FontAtlasWidth;
    bitmapInfo.bmiHeader.biHeight = -FontAtlasHeight;
    bitmapInfo.bmiHeader.biPlanes = 1;
    bitmapInfo.bmiHeader.biBitCount = 32;
    bitmapInfo.bmiHeader.biCompression = BI_RGB;

    void* pixels = nullptr;
    HDC screenDc = GetDC(nullptr);
    HDC memoryDc = CreateCompatibleDC(screenDc);
    HBITMAP bitmap = CreateDIBSection(memoryDc, &bitmapInfo, DIB_RGB_COLORS, &pixels, nullptr, 0);
    ReleaseDC(nullptr, screenDc);

    if (!memoryDc || !bitmap || !pixels)
        throw std::runtime_error("Failed to create HUD font atlas.");

    HGDIOBJ oldBitmap = SelectObject(memoryDc, bitmap);
    RECT clearRect{ 0, 0, FontAtlasWidth, FontAtlasHeight };
    HBRUSH blackBrush = CreateSolidBrush(RGB(0, 0, 0));
    FillRect(memoryDc, &clearRect, blackBrush);
    DeleteObject(blackBrush);

    HFONT font = CreateFontW(
        -22,
        0,
        0,
        0,
        FW_SEMIBOLD,
        FALSE,
        FALSE,
        FALSE,
        ANSI_CHARSET,
        OUT_DEFAULT_PRECIS,
        CLIP_DEFAULT_PRECIS,
        ANTIALIASED_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE,
        L"Segoe UI");
    HGDIOBJ oldFont = SelectObject(memoryDc, font);
    SetBkMode(memoryDc, TRANSPARENT);
    SetTextColor(memoryDc, RGB(255, 255, 255));

    for (int index = 0; index < GlyphCount; ++index)
    {
        const char character = static_cast<char>(FirstGlyph + index);
        const int column = index % FontAtlasColumns;
        const int row = index / FontAtlasColumns;
        const int x = column * FontCellWidth;
        const int y = row * FontCellHeight;

        SIZE textSize{};
        GetTextExtentPoint32A(memoryDc, &character, 1, &textSize);
        TextOutA(memoryDc, x + 3, y + 7, &character, 1);

        GlyphInfo& glyph = glyphs_[index];
        glyph.u0 = static_cast<float>(x) / static_cast<float>(FontAtlasWidth);
        glyph.v0 = static_cast<float>(y) / static_cast<float>(FontAtlasHeight);
        glyph.u1 = static_cast<float>(x + FontCellWidth) / static_cast<float>(FontAtlasWidth);
        glyph.v1 = static_cast<float>(y + FontCellHeight) / static_cast<float>(FontAtlasHeight);
        glyph.advance = static_cast<float>(std::clamp(static_cast<int>(textSize.cx) + 1, 5, FontCellWidth));
    }

    SelectObject(memoryDc, oldFont);
    DeleteObject(font);
    SelectObject(memoryDc, oldBitmap);

    glGenTextures(1, &fontTexture_);
    glBindTexture(GL_TEXTURE_2D, fontTexture_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(
        GL_TEXTURE_2D,
        0,
        GL_RGBA8,
        FontAtlasWidth,
        FontAtlasHeight,
        0,
        GL_BGRA,
        GL_UNSIGNED_BYTE,
        pixels);

    DeleteObject(bitmap);
    DeleteDC(memoryDc);
}
}
