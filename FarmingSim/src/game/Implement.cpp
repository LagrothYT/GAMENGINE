#include "Implement.h"

#include <algorithm>
#include <cmath>
#include <exception>

#include "engine/GltfLoader.h"

namespace Game
{
namespace
{
constexpr float CultivatorAttachDistance = 3.0f;
constexpr float DefaultCultivatorWidthWorld = 6.0f;
}

const char* implementTypeName(ToolImplementType type)
{
    if (type == ToolImplementType::Cultivator)
        return "Cultivator";
    return "Unknown";
}

void updateCultivatorAttachedTransform(ImplementState& cultivator, const Engine::Transform& tractorTransform)
{
    const Engine::Vec3 forward = Engine::transformForward(tractorTransform);
    cultivator.transform.position = tractorTransform.position - forward * CultivatorAttachDistance;
    cultivator.transform.rotation = tractorTransform.rotation;
    cultivator.transform.scale = { 1.0f, 1.0f, 1.0f };
}

Engine::Transform cultivatorVisualTransform(const ImplementState& cultivator, float tileSize)
{
    Engine::Transform transform = cultivator.transform;
    const float widthWorld = std::max(0.1f, static_cast<float>(cultivator.widthTiles) * tileSize);
    transform.scale = {
        widthWorld / DefaultCultivatorWidthWorld,
        1.0f,
        std::max(0.3f, tileSize * 0.6f),
    };
    return transform;
}

Engine::Vec3 implementRightDirection(const ImplementState& implement)
{
    return {
        std::cos(implement.transform.rotation.y),
        0.0f,
        -std::sin(implement.transform.rotation.y),
    };
}

Engine::Model loadImplementModelOrFallback(const ImplementState& implement)
{
    if (implement.modelPath.empty() || implement.modelPath == "builtin")
        return Engine::createCubeModel({ 0.15f, 0.35f, 0.85f });

    try
    {
        Engine::GltfLoadOptions options;
        options.fitToBounds = true;
        options.targetLength = 1.0f;
        options.maxWidth = DefaultCultivatorWidthWorld;
        options.maxHeight = 0.75f;
        return Engine::loadGlbModel(implement.modelPath.c_str(), options);
    }
    catch (const std::exception&)
    {
        return Engine::createCubeModel({ 0.15f, 0.35f, 0.85f });
    }
}
}
