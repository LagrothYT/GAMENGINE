#include "Map.h"

#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <utility>

namespace Game
{
namespace
{
constexpr const char* MapHeader = "FARM_MAP_V1";
constexpr int MaxMapFieldSize = 512;
constexpr float Pi = 3.1415926535f;

std::string stripComment(const std::string& line)
{
    const size_t commentStart = line.find('#');
    if (commentStart == std::string::npos)
        return line;
    return line.substr(0, commentStart);
}

bool isFiniteVec3(const Engine::Vec3& value)
{
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

bool parseVehicleType(const std::string& name, VehicleType& outType)
{
    if (name == "Tractor")
    {
        outType = VehicleType::Tractor;
        return true;
    }
    if (name == "Combine")
    {
        outType = VehicleType::Combine;
        return true;
    }
    return false;
}

bool parseToolMode(const std::string& name, ToolMode& outMode)
{
    if (name == "Work")
    {
        outMode = ToolMode::Work;
        return true;
    }
    if (name == "Seed")
    {
        outMode = ToolMode::Seed;
        return true;
    }
    if (name == "Harvest")
    {
        outMode = ToolMode::Harvest;
        return true;
    }
    return false;
}

bool streamHasExtraToken(std::istringstream& stream)
{
    std::string extra;
    return static_cast<bool>(stream >> extra);
}

bool parseSpawn(std::istringstream& stream, Engine::Transform& outTransform)
{
    float yawDegrees = 0.0f;
    if (!(stream >> outTransform.position.x >> outTransform.position.y >> outTransform.position.z >> yawDegrees))
        return false;
    if (streamHasExtraToken(stream))
        return false;
    if (!isFiniteVec3(outTransform.position) || !std::isfinite(yawDegrees))
        return false;

    outTransform.rotation = {};
    outTransform.rotation.y = yawDegrees * Pi / 180.0f;
    outTransform.scale = { 1.0f, 1.0f, 1.0f };
    return true;
}

float radiansToDegrees(float radians)
{
    return radians * 180.0f / Pi;
}

bool spawnInsideField(const Engine::Transform& transform, int fieldWidth, int fieldHeight, float tileSize)
{
    const float halfWidth = static_cast<float>(fieldWidth) * tileSize * 0.5f;
    const float halfHeight = static_cast<float>(fieldHeight) * tileSize * 0.5f;
    return transform.position.x >= -halfWidth && transform.position.x <= halfWidth &&
        transform.position.z >= -halfHeight && transform.position.z <= halfHeight;
}
}

MapData makeDefaultMapData()
{
    MapData data;
    data.tractorSpawn.position = { 0.0f, 0.0f, 0.0f };
    data.combineSpawn.position = { 8.0f, 0.0f, 0.0f };
    data.tractorModelPath = "assets/tractor.glb";
    data.combineModelPath = "builtin";
    data.cultivator.enabled = true;
    data.cultivator.transform.position = { 0.0f, 0.0f, 5.0f };
    data.cultivator.transform.scale = { 1.0f, 1.0f, 1.0f };
    data.cultivator.modelPath = "assets/cultivator.glb";
    data.cultivator.widthTiles = 3;
    data.cultivator.attachedToTractor = false;
    return data;
}

bool validateMapData(const MapData& data)
{
    if (!isValidMapName(data.name))
        return false;
    if (!isValidAssetPath(data.tractorModelPath) || !isValidAssetPath(data.combineModelPath))
        return false;
    if (!isValidAssetPath(data.cultivator.modelPath) || !isValidImplementWidth(data.cultivator.widthTiles))
        return false;
    if (data.fieldWidth <= 0 || data.fieldHeight <= 0 || data.tileSize <= 0.0f)
        return false;
    if (data.fieldWidth > MaxMapFieldSize || data.fieldHeight > MaxMapFieldSize)
        return false;
    if (!std::isfinite(data.tileSize))
        return false;
    if (!isFiniteVec3(data.tractorSpawn.position) || !isFiniteVec3(data.tractorSpawn.rotation))
        return false;
    if (!isFiniteVec3(data.combineSpawn.position) || !isFiniteVec3(data.combineSpawn.rotation))
        return false;
    if (!spawnInsideField(data.tractorSpawn, data.fieldWidth, data.fieldHeight, data.tileSize))
        return false;
    if (!spawnInsideField(data.combineSpawn, data.fieldWidth, data.fieldHeight, data.tileSize))
        return false;
    if (data.cultivator.enabled)
    {
        if (!isFiniteVec3(data.cultivator.transform.position) || !isFiniteVec3(data.cultivator.transform.rotation))
            return false;
        if (!spawnInsideField(data.cultivator.transform, data.fieldWidth, data.fieldHeight, data.tileSize))
            return false;
    }
    if (data.startingHarvestedCount < 0)
        return false;
    if (!findToolProfile(data.startingVehicle, data.startingTool))
        return false;
    if (!data.initialTiles.empty() &&
        data.initialTiles.size() != static_cast<size_t>(data.fieldWidth) * static_cast<size_t>(data.fieldHeight))
    {
        return false;
    }

    return true;
}

bool isValidMapName(const std::string& name)
{
    if (name.empty())
        return false;

    for (unsigned char character : name)
    {
        if (std::isalnum(character) || character == '_' || character == '-')
            continue;
        return false;
    }

    return true;
}

bool isValidAssetPath(const std::string& path)
{
    if (path.empty() || path == "builtin")
        return true;
    if (path.size() > 240)
        return false;
    if (path.find('\\') != std::string::npos || path.find("..") != std::string::npos)
        return false;
    if (path.front() == '/' || path.front() == '.')
        return false;
    if (path.size() >= 2 && path[1] == ':')
        return false;

    for (unsigned char character : path)
    {
        if (std::isalnum(character) || character == '_' || character == '-' || character == '/' || character == '.')
            continue;
        return false;
    }

    return true;
}

bool loadMap(const char* path, MapData& outData)
{
    std::ifstream file(path);
    if (!file)
        return false;

    MapData loadedData = makeDefaultMapData();
    loadedData.tractorModelPath = "builtin";
    loadedData.combineModelPath = "builtin";
    loadedData.cultivator.enabled = false;
    loadedData.cultivator.modelPath = "assets/cultivator.glb";
    loadedData.cultivator.widthTiles = 3;
    loadedData.cultivator.attachedToTractor = false;
    bool sawHeader = false;
    bool sawName = false;
    bool sawField = false;
    bool sawTractorSpawn = false;
    bool sawCombineSpawn = false;
    bool sawTractorModel = false;
    bool sawCombineModel = false;
    bool sawCultivatorEnabled = false;
    bool sawCultivatorSpawn = false;
    bool sawCultivatorModel = false;
    bool sawCultivatorWidth = false;
    bool sawStartingVehicle = false;
    bool sawStartingTool = false;
    bool sawStartingHarvestedCount = false;
    bool sawTiles = false;

    std::string line;
    while (std::getline(file, line))
    {
        std::istringstream stream(stripComment(line));
        std::string key;
        if (!(stream >> key))
            continue;

        if (!sawHeader)
        {
            if (key != MapHeader)
                return false;
            if (streamHasExtraToken(stream))
                return false;
            sawHeader = true;
            continue;
        }

        if (key == "name")
        {
            if (sawName)
                return false;
            if (!(stream >> loadedData.name))
                return false;
            if (streamHasExtraToken(stream))
                return false;
            sawName = true;
        }
        else if (key == "field")
        {
            if (sawField)
                return false;
            if (!(stream >> loadedData.fieldWidth >> loadedData.fieldHeight >> loadedData.tileSize))
                return false;
            if (streamHasExtraToken(stream))
                return false;
            if (loadedData.fieldWidth <= 0 || loadedData.fieldHeight <= 0 || loadedData.tileSize <= 0.0f)
                return false;
            if (loadedData.fieldWidth > MaxMapFieldSize || loadedData.fieldHeight > MaxMapFieldSize)
                return false;
            if (!std::isfinite(loadedData.tileSize))
                return false;
            sawField = true;
        }
        else if (key == "tractor_spawn")
        {
            if (sawTractorSpawn)
                return false;
            if (!parseSpawn(stream, loadedData.tractorSpawn))
                return false;
            sawTractorSpawn = true;
        }
        else if (key == "combine_spawn")
        {
            if (sawCombineSpawn)
                return false;
            if (!parseSpawn(stream, loadedData.combineSpawn))
                return false;
            sawCombineSpawn = true;
        }
        else if (key == "tractor_model")
        {
            if (sawTractorModel)
                return false;
            if (!(stream >> loadedData.tractorModelPath))
                return false;
            if (streamHasExtraToken(stream))
                return false;
            if (!isValidAssetPath(loadedData.tractorModelPath))
                return false;
            sawTractorModel = true;
        }
        else if (key == "combine_model")
        {
            if (sawCombineModel)
                return false;
            if (!(stream >> loadedData.combineModelPath))
                return false;
            if (streamHasExtraToken(stream))
                return false;
            if (!isValidAssetPath(loadedData.combineModelPath))
                return false;
            sawCombineModel = true;
        }
        else if (key == "cultivator_enabled")
        {
            if (sawCultivatorEnabled)
                return false;
            int enabled = 0;
            if (!(stream >> enabled))
                return false;
            if (streamHasExtraToken(stream))
                return false;
            if (enabled != 0 && enabled != 1)
                return false;
            loadedData.cultivator.enabled = enabled == 1;
            sawCultivatorEnabled = true;
        }
        else if (key == "cultivator_spawn")
        {
            if (sawCultivatorSpawn)
                return false;
            if (!parseSpawn(stream, loadedData.cultivator.transform))
                return false;
            sawCultivatorSpawn = true;
        }
        else if (key == "cultivator_model")
        {
            if (sawCultivatorModel)
                return false;
            if (!(stream >> loadedData.cultivator.modelPath))
                return false;
            if (streamHasExtraToken(stream))
                return false;
            if (!isValidAssetPath(loadedData.cultivator.modelPath))
                return false;
            sawCultivatorModel = true;
        }
        else if (key == "cultivator_width_tiles")
        {
            if (sawCultivatorWidth)
                return false;
            if (!(stream >> loadedData.cultivator.widthTiles))
                return false;
            if (streamHasExtraToken(stream))
                return false;
            if (!isValidImplementWidth(loadedData.cultivator.widthTiles))
                return false;
            sawCultivatorWidth = true;
        }
        else if (key == "starting_vehicle")
        {
            if (sawStartingVehicle)
                return false;
            std::string vehicleName;
            if (!(stream >> vehicleName))
                return false;
            if (streamHasExtraToken(stream))
                return false;
            if (!parseVehicleType(vehicleName, loadedData.startingVehicle))
                return false;
            sawStartingVehicle = true;
        }
        else if (key == "starting_tool")
        {
            if (sawStartingTool)
                return false;
            std::string toolName;
            if (!(stream >> toolName))
                return false;
            if (streamHasExtraToken(stream))
                return false;
            if (!parseToolMode(toolName, loadedData.startingTool))
                return false;
            sawStartingTool = true;
        }
        else if (key == "starting_harvested_count")
        {
            if (sawStartingHarvestedCount)
                return false;
            if (!(stream >> loadedData.startingHarvestedCount))
                return false;
            if (streamHasExtraToken(stream))
                return false;
            if (loadedData.startingHarvestedCount < 0)
                return false;
            sawStartingHarvestedCount = true;
        }
        else if (key == "tiles")
        {
            if (sawTiles)
                return false;
            if (!sawField)
                return false;

            std::vector<TileState> loadedTiles;
            loadedTiles.reserve(static_cast<size_t>(loadedData.fieldWidth) * static_cast<size_t>(loadedData.fieldHeight));
            for (int z = 0; z < loadedData.fieldHeight; ++z)
            {
                std::string row;
                if (!std::getline(file, row))
                    return false;
                std::istringstream rowStream(stripComment(row));
                if (!(rowStream >> row))
                    return false;
                if (static_cast<int>(row.size()) != loadedData.fieldWidth)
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
            loadedData.initialTiles = std::move(loadedTiles);
            sawTiles = true;
        }
        else
        {
            return false;
        }
    }

    if (!sawHeader || !sawName || !sawField || !sawTractorSpawn || !sawCombineSpawn ||
        !sawStartingVehicle || !sawStartingTool || !sawStartingHarvestedCount)
    {
        return false;
    }

    if (!validateMapData(loadedData))
        return false;

    outData = loadedData;
    return true;
}

bool saveMap(const char* path, const MapData& data)
{
    if (!validateMapData(data))
        return false;

    std::error_code error;
    const std::filesystem::path outputPath(path);
    const std::filesystem::path parentPath = outputPath.parent_path();
    if (!parentPath.empty())
    {
        std::filesystem::create_directories(parentPath, error);
        if (error)
            return false;
    }

    std::ofstream file(path);
    if (!file)
        return false;

    file << std::setprecision(9);
    file << MapHeader << '\n';
    file << "name " << data.name << '\n';
    file << "field " << data.fieldWidth << ' ' << data.fieldHeight << ' ' << data.tileSize << '\n';
    file << "tractor_spawn "
         << data.tractorSpawn.position.x << ' '
         << data.tractorSpawn.position.y << ' '
         << data.tractorSpawn.position.z << ' '
         << radiansToDegrees(data.tractorSpawn.rotation.y) << '\n';
    file << "combine_spawn "
         << data.combineSpawn.position.x << ' '
         << data.combineSpawn.position.y << ' '
         << data.combineSpawn.position.z << ' '
         << radiansToDegrees(data.combineSpawn.rotation.y) << '\n';
    file << "tractor_model " << (data.tractorModelPath.empty() ? "builtin" : data.tractorModelPath) << '\n';
    file << "combine_model " << (data.combineModelPath.empty() ? "builtin" : data.combineModelPath) << '\n';
    file << "cultivator_enabled " << (data.cultivator.enabled ? 1 : 0) << '\n';
    file << "cultivator_spawn "
         << data.cultivator.transform.position.x << ' '
         << data.cultivator.transform.position.y << ' '
         << data.cultivator.transform.position.z << ' '
         << radiansToDegrees(data.cultivator.transform.rotation.y) << '\n';
    file << "cultivator_model " << (data.cultivator.modelPath.empty() ? "assets/cultivator.glb" : data.cultivator.modelPath) << '\n';
    file << "cultivator_width_tiles " << data.cultivator.widthTiles << '\n';
    file << "starting_vehicle " << (data.startingVehicle == VehicleType::Combine ? "Combine" : "Tractor") << '\n';

    const char* toolName = "Work";
    if (data.startingTool == ToolMode::Seed)
        toolName = "Seed";
    else if (data.startingTool == ToolMode::Harvest)
        toolName = "Harvest";
    file << "starting_tool " << toolName << '\n';
    file << "starting_harvested_count " << data.startingHarvestedCount << '\n';
    if (!data.initialTiles.empty())
    {
        file << "tiles\n";
        for (int z = 0; z < data.fieldHeight; ++z)
        {
            for (int x = 0; x < data.fieldWidth; ++x)
            {
                const TileState state = data.initialTiles[z * data.fieldWidth + x];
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
    }

    return true;
}
}
