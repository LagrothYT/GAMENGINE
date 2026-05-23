#pragma once

#include <string>
#include <vector>

#include "engine/Transform.h"

#include "Field.h"
#include "Implement.h"
#include "Tool.h"
#include "VehicleTypes.h"

namespace Game
{
struct MapData
{
    std::string name = "DefaultFarm";

    int fieldWidth = 40;
    int fieldHeight = 40;
    float tileSize = 2.0f;

    Engine::Transform tractorSpawn;
    Engine::Transform combineSpawn;
    std::string tractorModelPath = "builtin";
    std::string combineModelPath = "builtin";
    ImplementState cultivator;

    VehicleType startingVehicle = VehicleType::Tractor;
    ToolMode startingTool = ToolMode::Work;

    int startingHarvestedCount = 0;
    std::vector<TileState> initialTiles;
};

MapData makeDefaultMapData();
bool isValidMapName(const std::string& name);
bool isValidAssetPath(const std::string& path);
bool validateMapData(const MapData& data);
bool loadMap(const char* path, MapData& outData);
bool saveMap(const char* path, const MapData& data);
}
