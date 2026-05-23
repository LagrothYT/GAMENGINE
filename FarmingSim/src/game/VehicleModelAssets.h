#pragma once

#include <string>

#include "engine/Model.h"
#include "VehicleTypes.h"

namespace Game
{
Engine::Model createFallbackVehicleModel(VehicleType vehicleType);
Engine::Model loadVehicleModelOrFallback(VehicleType vehicleType, const std::string& modelPath);
}
