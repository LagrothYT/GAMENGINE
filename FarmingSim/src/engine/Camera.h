#pragma once

#include "PlatformWindow.h"
#include "Math.h"
#include "Transform.h"

namespace Engine
{
struct Camera
{
    Vec3 position{};
    Vec3 target{};
    float verticalFovRadians = 60.0f * Pi / 180.0f;
    float nearPlane = 0.1f;
    float farPlane = 500.0f;

    Mat4 viewMatrix() const;
    Mat4 projectionMatrix(int width, int height) const;
};

struct FollowCamera
{
    Camera camera{};
    float distance = 11.0f;
    float height = 5.0f;
    float targetHeight = 1.7f;
    float lookAhead = 2.2f;
    float orbitYawOffset = 0.0f;
    float orbitPitchOffset = 0.0f;
    float positionStiffness = 10.0f;
    float targetStiffness = 16.0f;
    bool initialized = false;

    void configureForSubject(float subjectRadius);
    void updateOrbitInput(const InputState& input);
    void resetOrbit();
    void snapToTarget(const Transform& targetTransform);
    void update(const Transform& targetTransform, float dt);
};
}
