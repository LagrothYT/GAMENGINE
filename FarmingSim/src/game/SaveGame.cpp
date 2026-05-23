#include "SaveGame.h"

#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "Map.h"

namespace Game
{
namespace
{
constexpr const char* SaveHeader = "FARM_SAVE_V7";
constexpr int MaxSaveFieldSize = 512;
constexpr int MaxCombineWheat = 1500;

bool isKnownVehicleName(const std::string& name)
{
    return name == "Tractor" || name == "Combine";
}

bool isKnownToolName(const std::string& name)
{
    return name == "Work" || name == "Seed" || name == "Harvest";
}

bool isFiniteVec3(const Engine::Vec3& value)
{
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

bool isFiniteTransform(const Engine::Transform& transform)
{
    return isFiniteVec3(transform.position) && isFiniteVec3(transform.rotation) && isFiniteVec3(transform.scale);
}

bool isKnownTileState(TileState state)
{
    return state == TileState::Grass ||
        state == TileState::Worked ||
        state == TileState::Seeded ||
        state == TileState::Growing ||
        state == TileState::Ready;
}

bool isValidCultivatorState(const ImplementState& cultivator)
{
    if (!isValidImplementWidth(cultivator.widthTiles))
        return false;
    if (!isValidAssetPath(cultivator.modelPath))
        return false;
    if (!isFiniteTransform(cultivator.transform))
        return false;
    if (cultivator.attachedToTractor && !cultivator.enabled)
        return false;
    return true;
}
}

bool saveGame(const char* path, const SaveGameData& data)
{
    const Engine::Transform& tractorTransform = data.tractorTransform;
    const Engine::Transform& combineTransform = data.combineTransform;
    const Field& field = data.field;

    if (!isKnownVehicleName(data.activeVehicle) || !isKnownToolName(data.selectedTool))
        return false;
    if (!isFiniteTransform(tractorTransform) || !isFiniteTransform(combineTransform))
        return false;
    if (!isValidCultivatorState(data.cultivator))
        return false;
    if (data.harvestedCount < 0 || data.combineWheat < 0 || data.combineWheat > MaxCombineWheat)
        return false;
    if (field.width <= 0 || field.height <= 0 || !std::isfinite(field.tileSize) || field.tileSize <= 0.0f)
        return false;
    if (field.width > MaxSaveFieldSize || field.height > MaxSaveFieldSize)
        return false;

    const size_t expectedTileCount = static_cast<size_t>(field.width) * static_cast<size_t>(field.height);
    if (field.tiles.size() != expectedTileCount || field.growthTimers.size() != expectedTileCount)
        return false;
    for (TileState state : field.tiles)
    {
        if (!isKnownTileState(state))
            return false;
    }
    for (float timer : field.growthTimers)
    {
        if (!std::isfinite(timer) || timer < 0.0f)
            return false;
    }

    std::ofstream file(path);
    if (!file)
        return false;

    file << std::setprecision(9);
    file << SaveHeader << '\n';
    file << "tractor_position "
         << tractorTransform.position.x << ' '
         << tractorTransform.position.y << ' '
         << tractorTransform.position.z << '\n';
    file << "tractor_rotation "
         << tractorTransform.rotation.x << ' '
         << tractorTransform.rotation.y << ' '
         << tractorTransform.rotation.z << '\n';
    file << "combine_position "
         << combineTransform.position.x << ' '
         << combineTransform.position.y << ' '
         << combineTransform.position.z << '\n';
    file << "combine_rotation "
         << combineTransform.rotation.x << ' '
         << combineTransform.rotation.y << ' '
         << combineTransform.rotation.z << '\n';
    file << "active_vehicle " << data.activeVehicle << '\n';
    file << "selected_tool " << data.selectedTool << '\n';
    file << "harvested_count " << data.harvestedCount << '\n';
    file << "combine_wheat " << data.combineWheat << '\n';
    file << "cultivator_enabled " << (data.cultivator.enabled ? 1 : 0) << '\n';
    file << "cultivator_position "
         << data.cultivator.transform.position.x << ' '
         << data.cultivator.transform.position.y << ' '
         << data.cultivator.transform.position.z << '\n';
    file << "cultivator_rotation "
         << data.cultivator.transform.rotation.x << ' '
         << data.cultivator.transform.rotation.y << ' '
         << data.cultivator.transform.rotation.z << '\n';
    file << "cultivator_model " << (data.cultivator.modelPath.empty() ? "assets/cultivator.glb" : data.cultivator.modelPath) << '\n';
    file << "cultivator_width_tiles " << data.cultivator.widthTiles << '\n';
    file << "cultivator_attached " << (data.cultivator.attachedToTractor ? 1 : 0) << '\n';
    file << "field " << field.width << ' ' << field.height << ' ' << field.tileSize << '\n';
    file << "tiles\n";

    for (int z = 0; z < field.height; ++z)
    {
        for (int x = 0; x < field.width; ++x)
        {
            const TileState state = field.tiles[z * field.width + x];
            if (state == TileState::Grass)
                file << '0';
            else if (state == TileState::Worked)
                file << '1';
            else if (state == TileState::Seeded)
                file << '2';
            else if (state == TileState::Growing)
                file << '3';
            else
                file << '4';
        }
        file << '\n';
    }

    file << "growth_timers\n";
    for (int z = 0; z < field.height; ++z)
    {
        for (int x = 0; x < field.width; ++x)
        {
            if (x > 0)
                file << ' ';
            file << field.growthTimers[z * field.width + x];
        }
        file << '\n';
    }

    return true;
}

bool loadGame(const char* path, SaveGameData& outData)
{
    std::ifstream file(path);
    if (!file)
        return false;

    std::string token;
    std::string header;
    Engine::Transform loadedTractor{};
    Engine::Transform loadedCombine{};
    std::string loadedActiveVehicle;
    std::string loadedSelectedTool;
    int loadedWidth = 0;
    int loadedHeight = 0;
    int loadedHarvestedCount = 0;
    int loadedCombineWheat = 0;
    float loadedTileSize = 0.0f;
    ImplementState loadedCultivator;

    file >> header;
    if (header != SaveHeader)
        return false;

    file >> token;
    if (token != "tractor_position")
        return false;
    if (!(file >> loadedTractor.position.x >> loadedTractor.position.y >> loadedTractor.position.z))
        return false;

    file >> token;
    if (token != "tractor_rotation")
        return false;
    if (!(file >> loadedTractor.rotation.x >> loadedTractor.rotation.y >> loadedTractor.rotation.z))
        return false;

    file >> token;
    if (token != "combine_position")
        return false;
    if (!(file >> loadedCombine.position.x >> loadedCombine.position.y >> loadedCombine.position.z))
        return false;

    file >> token;
    if (token != "combine_rotation")
        return false;
    if (!(file >> loadedCombine.rotation.x >> loadedCombine.rotation.y >> loadedCombine.rotation.z))
        return false;

    if (!isFiniteTransform(loadedTractor) || !isFiniteTransform(loadedCombine))
        return false;

    file >> token;
    if (token != "active_vehicle")
        return false;
    if (!(file >> loadedActiveVehicle))
        return false;
    if (!isKnownVehicleName(loadedActiveVehicle))
        return false;

    file >> token;
    if (token != "selected_tool")
        return false;
    if (!(file >> loadedSelectedTool))
        return false;
    if (!isKnownToolName(loadedSelectedTool))
        return false;

    file >> token;
    if (token != "harvested_count")
        return false;
    if (!(file >> loadedHarvestedCount))
        return false;
    if (loadedHarvestedCount < 0)
        return false;

    file >> token;
    if (token != "combine_wheat")
        return false;
    if (!(file >> loadedCombineWheat))
        return false;
    if (loadedCombineWheat < 0 || loadedCombineWheat > MaxCombineWheat)
        return false;

    file >> token;
    if (token != "cultivator_enabled")
        return false;
    int cultivatorEnabled = 0;
    if (!(file >> cultivatorEnabled) || (cultivatorEnabled != 0 && cultivatorEnabled != 1))
        return false;
    loadedCultivator.enabled = cultivatorEnabled == 1;

    file >> token;
    if (token != "cultivator_position")
        return false;
    if (!(file >> loadedCultivator.transform.position.x >> loadedCultivator.transform.position.y >> loadedCultivator.transform.position.z))
        return false;

    file >> token;
    if (token != "cultivator_rotation")
        return false;
    if (!(file >> loadedCultivator.transform.rotation.x >> loadedCultivator.transform.rotation.y >> loadedCultivator.transform.rotation.z))
        return false;
    loadedCultivator.transform.scale = { 1.0f, 1.0f, 1.0f };

    file >> token;
    if (token != "cultivator_model")
        return false;
    if (!(file >> loadedCultivator.modelPath))
        return false;

    file >> token;
    if (token != "cultivator_width_tiles")
        return false;
    if (!(file >> loadedCultivator.widthTiles))
        return false;

    file >> token;
    if (token != "cultivator_attached")
        return false;
    int cultivatorAttached = 0;
    if (!(file >> cultivatorAttached) || (cultivatorAttached != 0 && cultivatorAttached != 1))
        return false;
    loadedCultivator.attachedToTractor = cultivatorAttached == 1;
    if (!isValidCultivatorState(loadedCultivator))
        return false;

    file >> token;
    if (token != "field")
        return false;
    if (!(file >> loadedWidth >> loadedHeight >> loadedTileSize))
        return false;

    if (loadedWidth <= 0 || loadedHeight <= 0 || !std::isfinite(loadedTileSize) || loadedTileSize <= 0.0f)
        return false;
    if (loadedWidth > MaxSaveFieldSize || loadedHeight > MaxSaveFieldSize)
        return false;

    file >> token;
    if (token != "tiles")
        return false;

    std::vector<TileState> loadedTiles;
    loadedTiles.reserve(static_cast<size_t>(loadedWidth) * static_cast<size_t>(loadedHeight));

    for (int z = 0; z < loadedHeight; ++z)
    {
        std::string row;
        if (!(file >> row))
            return false;
        if (static_cast<int>(row.size()) != loadedWidth)
            return false;

        for (char value : row)
        {
            if (value == '0')
                loadedTiles.push_back(TileState::Grass);
            else if (value == '1')
                loadedTiles.push_back(TileState::Worked);
            else if (value == '2')
                loadedTiles.push_back(TileState::Seeded);
            else if (value == '3')
                loadedTiles.push_back(TileState::Growing);
            else if (value == '4')
                loadedTiles.push_back(TileState::Ready);
            else
                return false;
        }
    }

    file >> token;
    if (token != "growth_timers")
        return false;
    file.ignore(std::numeric_limits<std::streamsize>::max(), '\n');

    std::vector<float> loadedGrowthTimers;
    loadedGrowthTimers.reserve(static_cast<size_t>(loadedWidth) * static_cast<size_t>(loadedHeight));

    for (int z = 0; z < loadedHeight; ++z)
    {
        std::string row;
        if (!std::getline(file, row))
            return false;
        std::istringstream rowStream(row);
        for (int x = 0; x < loadedWidth; ++x)
        {
            float timer = 0.0f;
            if (!(rowStream >> timer))
                return false;
            if (!std::isfinite(timer) || timer < 0.0f)
                return false;
            loadedGrowthTimers.push_back(timer);
        }
        std::string extra;
        if (rowStream >> extra)
            return false;
    }
    std::string trailingToken;
    if (file >> trailingToken)
        return false;

    const size_t expectedTileCount = static_cast<size_t>(loadedWidth) * static_cast<size_t>(loadedHeight);
    if (loadedTiles.size() != expectedTileCount || loadedGrowthTimers.size() != expectedTileCount)
        return false;

    for (size_t index = 0; index < loadedTiles.size(); ++index)
    {
        if (loadedTiles[index] != TileState::Seeded && loadedTiles[index] != TileState::Growing)
            loadedGrowthTimers[index] = 0.0f;
    }

    SaveGameData loadedData;
    loadedData.tractorTransform = loadedTractor;
    loadedData.combineTransform = loadedCombine;
    loadedData.activeVehicle = loadedActiveVehicle;
    loadedData.selectedTool = loadedSelectedTool;
    loadedData.field.width = loadedWidth;
    loadedData.field.height = loadedHeight;
    loadedData.field.tileSize = loadedTileSize;
    loadedData.field.tiles = std::move(loadedTiles);
    loadedData.field.growthTimers = std::move(loadedGrowthTimers);
    loadedData.cultivator = std::move(loadedCultivator);
    loadedData.harvestedCount = loadedHarvestedCount;
    loadedData.combineWheat = loadedCombineWheat;

    outData = std::move(loadedData);
    return true;
}
}
