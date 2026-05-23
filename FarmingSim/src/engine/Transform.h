#pragma once

#include "Math.h"

namespace Engine
{
struct Transform
{
    Vec3 position{};
    Vec3 rotation{};
    Vec3 scale{ 1.0f, 1.0f, 1.0f };
};

inline Mat4 transformMatrix(const Transform& transform)
{
    return multiply(translate(transform.position), multiply(rotateY(transform.rotation.y), scale(transform.scale)));
}

inline Vec3 transformForward(const Transform& transform)
{
    return normalize({ -std::sin(transform.rotation.y), 0.0f, -std::cos(transform.rotation.y) });
}
}
