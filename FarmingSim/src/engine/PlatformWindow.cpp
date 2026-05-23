#include "PlatformWindow.h"

#include <algorithm>
#include <stdexcept>
#include <string>

#include <glad/glad.h>
#include <windowsx.h>

namespace Engine
{
using WglCreateContextAttribsARB = HGLRC(WINAPI*)(HDC, HGLRC, const int*);

#ifndef WGL_CONTEXT_MAJOR_VERSION_ARB
#define WGL_CONTEXT_MAJOR_VERSION_ARB 0x2091
#define WGL_CONTEXT_MINOR_VERSION_ARB 0x2092
#define WGL_CONTEXT_PROFILE_MASK_ARB 0x9126
#define WGL_CONTEXT_CORE_PROFILE_BIT_ARB 0x00000001
#define WGL_CONTEXT_FLAGS_ARB 0x2094
#define WGL_CONTEXT_FORWARD_COMPATIBLE_BIT_ARB 0x00000002
#endif

static PROC loadGlProc(const char* name)
{
    PROC proc = wglGetProcAddress(name);
    if (proc == nullptr || proc == reinterpret_cast<PROC>(0x1) || proc == reinterpret_cast<PROC>(0x2) ||
        proc == reinterpret_cast<PROC>(0x3) || proc == reinterpret_cast<PROC>(-1))
    {
        static HMODULE opengl = LoadLibraryA("opengl32.dll");
        proc = GetProcAddress(opengl, name);
    }
    return proc;
}

PlatformWindow::~PlatformWindow()
{
    shutdown();
}

void PlatformWindow::create(HINSTANCE instance, int width, int height, const wchar_t* title)
{
    WNDCLASSW windowClass{};
    windowClass.style = CS_OWNDC;
    windowClass.lpfnWndProc = PlatformWindow::windowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursor(nullptr, IDC_ARROW);
    windowClass.lpszClassName = L"FarmingSimWindowClass";

    if (!RegisterClassW(&windowClass) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        throw std::runtime_error("Failed to register window class.");

    RECT rect{ 0, 0, width, height };
    AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);
    const int windowWidth = rect.right - rect.left;
    const int windowHeight = rect.bottom - rect.top;
    const int windowX = std::max(0, (GetSystemMetrics(SM_CXSCREEN) - windowWidth) / 2);
    const int windowY = std::max(0, (GetSystemMetrics(SM_CYSCREEN) - windowHeight) / 2);

    window_ = CreateWindowExW(
        0,
        windowClass.lpszClassName,
        title,
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        windowX,
        windowY,
        windowWidth,
        windowHeight,
        nullptr,
        nullptr,
        instance,
        this);

    if (!window_)
        throw std::runtime_error("Failed to create window.");

    deviceContext_ = GetDC(window_);
    if (!deviceContext_)
        throw std::runtime_error("Failed to get device context.");

    PIXELFORMATDESCRIPTOR pfd{};
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cDepthBits = 24;
    pfd.cStencilBits = 8;
    pfd.iLayerType = PFD_MAIN_PLANE;

    const int pixelFormat = ChoosePixelFormat(deviceContext_, &pfd);
    if (pixelFormat == 0 || !SetPixelFormat(deviceContext_, pixelFormat, &pfd))
        throw std::runtime_error("Failed to set pixel format.");

    HGLRC temporaryContext = wglCreateContext(deviceContext_);
    if (!temporaryContext || !wglMakeCurrent(deviceContext_, temporaryContext))
        throw std::runtime_error("Failed to create temporary OpenGL context.");

    auto* wglCreateContextAttribsARB =
        reinterpret_cast<WglCreateContextAttribsARB>(wglGetProcAddress("wglCreateContextAttribsARB"));
    if (!wglCreateContextAttribsARB)
        throw std::runtime_error("OpenGL 4.3 context creation is not available.");

    const int contextAttributes[] = {
        WGL_CONTEXT_MAJOR_VERSION_ARB, 4,
        WGL_CONTEXT_MINOR_VERSION_ARB, 3,
        WGL_CONTEXT_PROFILE_MASK_ARB, WGL_CONTEXT_CORE_PROFILE_BIT_ARB,
        WGL_CONTEXT_FLAGS_ARB, WGL_CONTEXT_FORWARD_COMPATIBLE_BIT_ARB,
        0
    };

    renderContext_ = wglCreateContextAttribsARB(deviceContext_, nullptr, contextAttributes);
    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(temporaryContext);

    if (!renderContext_ || !wglMakeCurrent(deviceContext_, renderContext_))
        throw std::runtime_error("Failed to create OpenGL 4.3 core context.");

    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(loadGlProc)))
        throw std::runtime_error("Failed to load OpenGL functions.");

    RECT clientRect{};
    if (GetClientRect(window_, &clientRect))
    {
        framebufferWidth_ = std::max(1L, clientRect.right - clientRect.left);
        framebufferHeight_ = std::max(1L, clientRect.bottom - clientRect.top);
    }
    else
    {
        framebufferWidth_ = width;
        framebufferHeight_ = height;
    }

    glViewport(0, 0, framebufferWidth_, framebufferHeight_);
}

void PlatformWindow::pollEvents()
{
    MSG message{};
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
    {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
}

void PlatformWindow::swapBuffers()
{
    ::SwapBuffers(deviceContext_);
}

void PlatformWindow::shutdown()
{
    if (renderContext_)
    {
        wglMakeCurrent(nullptr, nullptr);
        wglDeleteContext(renderContext_);
        renderContext_ = nullptr;
    }

    if (window_ && deviceContext_)
    {
        ReleaseDC(window_, deviceContext_);
        deviceContext_ = nullptr;
    }

    if (window_)
    {
        DestroyWindow(window_);
        window_ = nullptr;
    }
}

void PlatformWindow::requestClose()
{
    shouldClose_ = true;
}

void PlatformWindow::setTitle(const wchar_t* title)
{
    if (window_)
        SetWindowTextW(window_, title);
}

void PlatformWindow::endFrame()
{
    input_.mouseDeltaX = 0;
    input_.mouseDeltaY = 0;
}

void PlatformWindow::updateMousePosition(LPARAM lParam)
{
    const int newX = GET_X_LPARAM(lParam);
    const int newY = GET_Y_LPARAM(lParam);
    input_.mouseDeltaX += newX - input_.mouseX;
    input_.mouseDeltaY += newY - input_.mouseY;
    input_.mouseX = newX;
    input_.mouseY = newY;
}

void PlatformWindow::clearInput()
{
    input_ = {};
}

LRESULT CALLBACK PlatformWindow::windowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    PlatformWindow* window = reinterpret_cast<PlatformWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    if (message == WM_NCCREATE)
    {
        const CREATESTRUCTW* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        window = reinterpret_cast<PlatformWindow*>(create->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(window));
    }

    if (window)
    {
        switch (message)
        {
        case WM_MOUSEMOVE:
            window->updateMousePosition(lParam);
            break;
        case WM_RBUTTONDOWN:
            window->input_.rightMouseDown = true;
            SetCapture(hwnd);
            break;
        case WM_RBUTTONUP:
            window->input_.rightMouseDown = false;
            ReleaseCapture();
            break;
        default:
            break;
        }
    }

    if (window)
        return window->handleMessage(hwnd, message, wParam, lParam);

    return DefWindowProcW(hwnd, message, wParam, lParam);
}

LRESULT PlatformWindow::handleMessage(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_CLOSE:
    case WM_DESTROY:
        shouldClose_ = true;
        PostQuitMessage(0);
        return 0;
    case WM_KEYDOWN:
        if (wParam < 256)
            input_.keys[wParam] = true;
        if (wParam == VK_ESCAPE)
            shouldClose_ = true;
        return 0;
    case WM_KEYUP:
        if (wParam < 256)
            input_.keys[wParam] = false;
        return 0;
    case WM_KILLFOCUS:
        clearInput();
        return 0;
    case WM_MOUSEMOVE:
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP:
        return 0;
    case WM_SIZE:
        framebufferWidth_ = std::max(1, static_cast<int>(LOWORD(lParam)));
        framebufferHeight_ = std::max(1, static_cast<int>(HIWORD(lParam)));
        if (renderContext_)
            glViewport(0, 0, framebufferWidth_, framebufferHeight_);
        return 0;
    default:
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
}
}
