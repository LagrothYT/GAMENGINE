#include "Camera.h"

#include <algorithm>
#include <cmath>

namespace Engine
{
Mat4 Camera::viewMatrix() const
{
    return lookAt(position, target, { 0.0f, 1.0f, 0.0f });
}

Mat4 Camera::projectionMatrix(int width, int height) const
{
    const float aspect = static_cast<float>(std::max(1, width)) / static_cast<float>(std::max(1, height));
    return perspective(verticalFovRadians, aspect, nearPlane, farPlane);
}

void FollowCamera::configureForSubject(float subjectRadius)
{
    const float radius = std::max(1.0f, subjectRadius);
    distance = radius * 3.0f;
    height = radius * 1.35f;
    targetHeight = radius * 0.48f;
    lookAhead = radius * 0.7f;
}

void FollowCamera::updateOrbitInput(const InputState& input)
{
    if (!input.rightMouseDown)
        return;

    constexpr float MouseSensitivity = 0.006f;
    orbitYawOffset -= static_cast<float>(input.mouseDeltaX) * MouseSensitivity;
    orbitPitchOffset += static_cast<float>(input.mouseDeltaY) * MouseSensitivity;
    orbitPitchOffset = std::clamp(orbitPitchOffset, -0.75f, 0.75f);
}

void FollowCamera::resetOrbit()
{
    orbitYawOffset = 0.0f;
    orbitPitchOffset = 0.0f;
}

void FollowCamera::snapToTarget(const Transform& targetTransform)
{
    const float yaw = targetTransform.rotation.y + orbitYawOffset;
    const Vec3 forward{ -std::sin(yaw), 0.0f, -std::cos(yaw) };
    camera.target = targetTransform.position + Vec3{ 0.0f, targetHeight, 0.0f } + forward * lookAhead;
    camera.position = targetTransform.position - forward * distance + Vec3{ 0.0f, height + orbitPitchOffset * distance, 0.0f };
    initialized = true;
}

void FollowCamera::update(const Transform& targetTransform, float dt)
{
    if (!initialized)
        snapToTarget(targetTransform);

    const float yaw = targetTransform.rotation.y + orbitYawOffset;
    const Vec3 forward{ -std::sin(yaw), 0.0f, -std::cos(yaw) };
    const Vec3 desiredTarget = targetTransform.position + Vec3{ 0.0f, targetHeight, 0.0f } + forward * lookAhead;
    const Vec3 desiredPosition = targetTransform.position - forward * distance + Vec3{ 0.0f, height + orbitPitchOffset * distance, 0.0f };

    const float positionAlpha = 1.0f - std::exp(-positionStiffness * dt);
    const float targetAlpha = 1.0f - std::exp(-targetStiffness * dt);
    camera.position = lerp(camera.position, desiredPosition, positionAlpha);
    camera.target = lerp(camera.target, desiredTarget, targetAlpha);
}
}
