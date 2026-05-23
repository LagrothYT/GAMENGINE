#pragma once

#include <windows.h>

namespace Engine
{
struct InputState
{
    bool keys[256]{};
    int mouseX = 0;
    int mouseY = 0;
    int mouseDeltaX = 0;
    int mouseDeltaY = 0;
    bool rightMouseDown = false;
};

class PlatformWindow
{
public:
    PlatformWindow() = default;
    ~PlatformWindow();

    PlatformWindow(const PlatformWindow&) = delete;
    PlatformWindow& operator=(const PlatformWindow&) = delete;

    void create(HINSTANCE instance, int width, int height, const wchar_t* title);
    void pollEvents();
    void swapBuffers();
    void shutdown();
    void requestClose();
    void setTitle(const wchar_t* title);
    void endFrame();

    bool shouldClose() const { return shouldClose_; }
    int framebufferWidth() const { return framebufferWidth_; }
    int framebufferHeight() const { return framebufferHeight_; }
    HWND hwnd() const { return window_; }
    const InputState& input() const { return input_; }

private:
    static LRESULT CALLBACK windowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT handleMessage(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
    void updateMousePosition(LPARAM lParam);
    void clearInput();

    HWND window_ = nullptr;
    HDC deviceContext_ = nullptr;
    HGLRC renderContext_ = nullptr;
    bool shouldClose_ = false;
    int framebufferWidth_ = 1;
    int framebufferHeight_ = 1;
    InputState input_{};
};
}
