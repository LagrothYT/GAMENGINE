#pragma once

#include "engine/Model.h"
#include "engine/Transform.h"

#include "VehicleTypes.h"

namespace Game
{
enum class ToolMode
{
    Work,
    Seed,
    Harvest
};

enum class ToolMountSide
{
    Rear,
    Front
};

struct ToolProfile
{
    VehicleType vehicleType = VehicleType::Tractor;
    ToolMode mode = ToolMode::Work;
    int widthTiles = 3;
    ToolMountSide mountSide = ToolMountSide::Rear;
    float distanceFromVehicle = 2.5f;
    float markerWidthInset = 0.08f;
    float markerDepthTiles = 0.35f;
};

const wchar_t* toolModeName(ToolMode mode);
const ToolProfile* findToolProfile(VehicleType vehicleType, ToolMode mode);
ToolMode defaultToolForVehicle(VehicleType vehicleType);

struct AttachedTool
{
    Engine::GameObject object{};
    float distanceFromVehicle = 2.5f;
    ToolMountSide mountSide = ToolMountSide::Rear;

    Engine::Vec3 worldPosition(const Engine::Transform& tractorTransform) const;
    Engine::Vec3 rightDirection(const Engine::Transform& tractorTransform) const;
    void applyProfile(const ToolProfile& profile);
    void updateTransform(const Engine::Transform& tractorTransform, float tileSize, const ToolProfile& profile);
};
}
