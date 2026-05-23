#pragma once

#include <algorithm>
#include <cmath>

namespace Engine
{
constexpr float Pi = 3.14159265f;

struct Vec3
{
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

inline Vec3 operator+(Vec3 a, Vec3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline Vec3 operator*(Vec3 v, float s) { return { v.x * s, v.y * s, v.z * s }; }

inline Vec3& operator+=(Vec3& a, Vec3 b)
{
    a = a + b;
    return a;
}

inline float dot(Vec3 a, Vec3 b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline Vec3 cross(Vec3 a, Vec3 b)
{
    return {
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x,
    };
}

inline Vec3 normalize(Vec3 v)
{
    const float len = std::sqrt(dot(v, v));
    if (len <= 0.00001f)
        return {};
    return v * (1.0f / len);
}

inline Vec3 lerp(Vec3 a, Vec3 b, float t)
{
    return a + (b - a) * t;
}

struct Mat4
{
    float m[16] = {
        1, 0, 0, 0,
        0, 1, 0, 0,
        0, 0, 1, 0,
        0, 0, 0, 1,
    };
};

inline Mat4 identity()
{
    return {};
}

Mat4 multiply(const Mat4& a, const Mat4& b);
Mat4 translate(Vec3 v);
Mat4 scale(Vec3 v);
Mat4 rotateY(float radians);
Mat4 perspective(float fovRadians, float aspect, float nearPlane, float farPlane);
Mat4 lookAt(Vec3 eye, Vec3 target, Vec3 up);
Vec3 transformPoint(const Mat4& matrix, Vec3 point);
Vec3 transformVector(const Mat4& matrix, Vec3 vector);
}
