#include "Time.h"

#include <windows.h>

namespace Engine
{
float secondsSinceStart()
{
    static LARGE_INTEGER frequency{};
    static LARGE_INTEGER start{};
    if (frequency.QuadPart == 0)
    {
        QueryPerformanceFrequency(&frequency);
        QueryPerformanceCounter(&start);
    }

    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return static_cast<float>(static_cast<double>(now.QuadPart - start.QuadPart) / static_cast<double>(frequency.QuadPart));
}
}
