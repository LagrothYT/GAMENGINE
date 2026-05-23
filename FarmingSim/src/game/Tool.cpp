#include "Tool.h"

#include <algorithm>
#include <cmath>

namespace Game
{
namespace
{
constexpr float ToolMarkerHeight = 0.08f;

constexpr ToolProfile ToolProfiles[] = {
    { VehicleType::Tractor, ToolMode::Work, 3, ToolMountSide::Rear, 2.5f, 0.08f, 0.35f },
    { VehicleType::Tractor, ToolMode::Seed, 3, ToolMountSide::Rear, 2.5f, 0.08f, 0.35f },
    { VehicleType::Combine, ToolMode::Harvest, 3, ToolMountSide::Front, 2.5f, 0.08f, 0.45f },
};
}

const wchar_t* toolModeName(ToolMode mode)
{
    if (mode == ToolMode::Harvest)
        return L"Harvest";
    if (mode == ToolMode::Seed)
        return L"Seed";
    return L"Work";
}

const ToolProfile* findToolProfile(VehicleType vehicleType, ToolMode mode)
{
    for (const ToolProfile& profile : ToolProfiles)
    {
        if (profile.vehicleType == vehicleType && profile.mode == mode)
            return &profile;
    }
    return nullptr;
}

ToolMode defaultToolForVehicle(VehicleType vehicleType)
{
    if (vehicleType == VehicleType::Combine)
        return ToolMode::Harvest;
    return ToolMode::Work;
}

Engine::Vec3 AttachedTool::worldPosition(const Engine::Transform& tractorTransform) const
{
    const Engine::Vec3 forward = Engine::transformForward(tractorTransform);
    const float direction = mountSide == ToolMountSide::Front ? 1.0f : -1.0f;
    return tractorTransform.position + forward * (distanceFromVehicle * direction);
}

Engine::Vec3 AttachedTool::rightDirection(const Engine::Transform& tractorTransform) const
{
    return {
        std::cos(tractorTransform.rotation.y),
        0.0f,
        -std::sin(tractorTransform.rotation.y),
    };
}

void AttachedTool::applyProfile(const ToolProfile& profile)
{
    mountSide = profile.mountSide;
    distanceFromVehicle = profile.distanceFromVehicle;
}

void AttachedTool::updateTransform(const Engine::Transform& tractorTransform, float tileSize, const ToolProfile& profile)
{
    object.transform.position = worldPosition(tractorTransform);
    object.transform.position.y = ToolMarkerHeight;
    object.transform.rotation = tractorTransform.rotation;
    const float markerWidth = std::max(0.05f, tileSize * static_cast<float>(profile.widthTiles) - profile.markerWidthInset);
    object.transform.scale = { markerWidth, 0.16f, tileSize * profile.markerDepthTiles };
}
}
