#pragma once

#include <string>

#include "engine/Transform.h"

#include "Field.h"
#include "Implement.h"

namespace Game
{
struct SaveGameData
{
    Engine::Transform tractorTransform;
    Engine::Transform combineTransform;
    std::string activeVehicle = "Tractor";
    std::string selectedTool = "Work";
    Field field;
    ImplementState cultivator;
    int harvestedCount = 0;
    int combineWheat = 0;
};

bool saveGame(const char* path, const SaveGameData& data);
bool loadGame(const char* path, SaveGameData& outData);
}
