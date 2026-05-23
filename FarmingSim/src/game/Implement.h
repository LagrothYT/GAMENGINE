#pragma once

#include <string>

#include "engine/Model.h"
#include "engine/Transform.h"

namespace Game
{
enum class ToolImplementType
{
    Cultivator
};

struct ImplementState
{
    ToolImplementType type = ToolImplementType::Cultivator;
    bool enabled = false;
    Engine::Transform transform{};
    std::string modelPath = "assets/cultivator.glb";
    int widthTiles = 3;
    bool attachedToTractor = false;
};

constexpr int MaxImplementWidthTiles = 15;

const char* implementTypeName(ToolImplementType type);
inline bool isValidImplementWidth(int widthTiles)
{
    return widthTiles > 0 && widthTiles <= MaxImplementWidthTiles;
}
void updateCultivatorAttachedTransform(ImplementState& cultivator, const Engine::Transform& tractorTransform);
Engine::Transform cultivatorVisualTransform(const ImplementState& cultivator, float tileSize);
Engine::Vec3 implementRightDirection(const ImplementState& implement);
Engine::Model loadImplementModelOrFallback(const ImplementState& implement);
}
