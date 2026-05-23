#include "VehicleModelAssets.h"

#include <exception>

#include "engine/GltfLoader.h"

namespace Game
{
Engine::Model createFallbackVehicleModel(VehicleType vehicleType)
{
    if (vehicleType == VehicleType::Combine)
        return Engine::createCombineTestModel();
    return Engine::createTractorTestModel();
}

Engine::Model loadVehicleModelOrFallback(VehicleType vehicleType, const std::string& modelPath)
{
    if (modelPath.empty() || modelPath == "builtin")
        return createFallbackVehicleModel(vehicleType);

    try
    {
        Engine::GltfLoadOptions options;
        options.fitToBounds = true;
        if (vehicleType == VehicleType::Combine)
        {
            options.targetLength = 5.2f;
            options.maxWidth = 3.4f;
            options.maxHeight = 2.4f;
        }
        else
        {
            options.targetLength = 3.2f;
            options.maxWidth = 2.2f;
            options.maxHeight = 1.9f;
        }
        return Engine::loadGlbModel(modelPath.c_str(), options);
    }
    catch (const std::exception&)
    {
        return createFallbackVehicleModel(vehicleType);
    }
}
}
