#include <algorithm>
#include <cmath>
#include <exception>
#include <iomanip>
#include <set>
#include <sstream>
#include <string>
#include <utility>

#include <windows.h>

#include "engine/Camera.h"
#include "engine/AssetPath.h"
#include "engine/PlatformWindow.h"
#include "engine/Renderer.h"
#include "engine/Time.h"
#include "engine/UiRenderer.h"
#include "game/Field.h"
#include "game/Implement.h"
#include "game/Map.h"
#include "game/SaveGame.h"
#include "game/Tool.h"
#include "game/VehicleModelAssets.h"
#include "game/VehicleTypes.h"

namespace
{
constexpr int WindowWidth = 1680;
constexpr int WindowHeight = 900;
constexpr float TractorCameraRadius = 2.5f;
constexpr float VehicleBoundsMargin = 1.0f;
constexpr int FieldChunkSize = 32;
constexpr int CombineWheatCapacity = 1500;
constexpr int WheatYieldPerTile = 1;
constexpr const char* SaveFilePath = "savegame.txt";
constexpr const char* DefaultMapPath = "assets/maps/default.farmap";
constexpr float CultivatorAttachRange = 3.0f;

struct VehicleSpec
{
    float maxSpeedMph = 0.0f;
    float workingSpeedMph = 0.0f;
    float turnRadius = 8.0f;
    float reverseSpeedMultiplier = 0.45f;
    float zeroToMaxSeconds = 1.0f;
};

float mphToMetersPerSecond(float mph)
{
    return mph * 0.44704f;
}

float metersPerSecondToMph(float metersPerSecond)
{
    return metersPerSecond / 0.44704f;
}

VehicleSpec vehicleSpecFor(Game::VehicleType type)
{
    if (type == Game::VehicleType::Combine)
        return { 20.0f, 7.0f, 11.0f, 0.35f, 2.5f };
    return { 35.0f, 10.0f, 7.5f, 0.45f, 1.3f };
}

const char* vehicleTypeName(Game::VehicleType type)
{
    if (type == Game::VehicleType::Combine)
        return "Combine";
    return "Tractor";
}

const wchar_t* vehicleTypeNameWide(Game::VehicleType type)
{
    if (type == Game::VehicleType::Combine)
        return L"Combine";
    return L"Tractor";
}

bool vehicleTypeFromName(const std::string& name, Game::VehicleType& outType)
{
    if (name == "Tractor")
    {
        outType = Game::VehicleType::Tractor;
        return true;
    }
    if (name == "Combine")
    {
        outType = Game::VehicleType::Combine;
        return true;
    }
    return false;
}

const char* toolModeSaveName(Game::ToolMode mode)
{
    if (mode == Game::ToolMode::Harvest)
        return "Harvest";
    if (mode == Game::ToolMode::Seed)
        return "Seed";
    return "Work";
}

bool toolModeFromName(const std::string& name, Game::ToolMode& outMode)
{
    if (name == "Work")
    {
        outMode = Game::ToolMode::Work;
        return true;
    }
    if (name == "Seed")
    {
        outMode = Game::ToolMode::Seed;
        return true;
    }
    if (name == "Harvest")
    {
        outMode = Game::ToolMode::Harvest;
        return true;
    }
    return false;
}

bool isTractorImplementTool(Game::ToolMode mode)
{
    return mode == Game::ToolMode::Work || mode == Game::ToolMode::Seed;
}

float distance2D(const Engine::Vec3& a, const Engine::Vec3& b)
{
    const float dx = a.x - b.x;
    const float dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}

const Game::ToolProfile& activeToolProfile(Game::VehicleType vehicleType, Game::ToolMode toolMode)
{
    if (const Game::ToolProfile* profile = Game::findToolProfile(vehicleType, toolMode))
        return *profile;

    return *Game::findToolProfile(vehicleType, Game::defaultToolForVehicle(vehicleType));
}

Game::ToolProfile toolProfileForActiveTool(
    Game::VehicleType vehicleType,
    Game::ToolMode toolMode,
    const Game::ImplementState& cultivator)
{
    Game::ToolProfile profile = activeToolProfile(vehicleType, toolMode);
    if (vehicleType == Game::VehicleType::Tractor && isTractorImplementTool(toolMode) && cultivator.enabled && cultivator.attachedToTractor)
        profile.widthTiles = cultivator.widthTiles;
    return profile;
}

void clampVehicleToField(Engine::Transform& transform, const Game::Field& field)
{
    const float halfWidth = static_cast<float>(field.width) * field.tileSize * 0.5f - VehicleBoundsMargin;
    const float halfHeight = static_cast<float>(field.height) * field.tileSize * 0.5f - VehicleBoundsMargin;

    if (halfWidth <= 0.0f || halfHeight <= 0.0f)
        return;

    transform.position.x = std::clamp(transform.position.x, -halfWidth, halfWidth);
    transform.position.z = std::clamp(transform.position.z, -halfHeight, halfHeight);
}

enum class LastActionResult
{
    NotUsed,
    Ok,
    Fail
};

struct DebugStats
{
    int grassCount = 0;
    int workedCount = 0;
    int seededCount = 0;
    int growingCount = 0;
    int readyCount = 0;
    int wheatHarvested = 0;
    int combineWheat = 0;
    int toolTileX = 0;
    int toolTileZ = 0;
    bool toolOverField = false;
    bool cultivatorEnabled = false;
    bool cultivatorAttached = false;
    Game::VehicleType activeVehicleType = Game::VehicleType::Tractor;
    Game::ToolMode selectedToolMode = Game::ToolMode::Work;
    LastActionResult lastSave = LastActionResult::NotUsed;
    LastActionResult lastLoad = LastActionResult::NotUsed;
};

const wchar_t* actionResultName(LastActionResult result)
{
    if (result == LastActionResult::Ok)
        return L"OK";
    if (result == LastActionResult::Fail)
        return L"FAIL";
    return L"N/A";
}

const char* actionResultNameAscii(LastActionResult result)
{
    if (result == LastActionResult::Ok)
        return "OK";
    if (result == LastActionResult::Fail)
        return "FAIL";
    return "N/A";
}

const char* toolModeNameAscii(Game::ToolMode mode)
{
    if (mode == Game::ToolMode::Harvest)
        return "Harvest";
    if (mode == Game::ToolMode::Seed)
        return "Seed";
    return "Work";
}

std::wstring buildDebugTitle(const DebugStats& stats)
{
    std::wstringstream title;
    title << L"FarmingSim"
          << L" | Vehicle: " << vehicleTypeNameWide(stats.activeVehicleType)
          << L" | Tool: " << Game::toolModeName(stats.selectedToolMode)
          << L" | Grass: " << stats.grassCount
          << L" Worked: " << stats.workedCount
          << L" Wheat Seeded: " << stats.seededCount
          << L" Wheat Growing: " << stats.growingCount
          << L" Ready Wheat: " << stats.readyCount
          << L" Wheat Harvested: " << stats.wheatHarvested
          << L" Combine Wheat: " << stats.combineWheat << L"/" << CombineWheatCapacity
          << L" | Cultivator: " << (stats.cultivatorEnabled ? (stats.cultivatorAttached ? L"Attached" : L"Detached") : L"None")
          << L" | Tool Tile: ";

    if (stats.toolOverField)
        title << stats.toolTileX << L"," << stats.toolTileZ;
    else
        title << L"outside";

    title << L" | Save: " << actionResultName(stats.lastSave)
          << L" | Load: " << actionResultName(stats.lastLoad);

    return title.str();
}

void drawTopDebugBar(Engine::UiRenderer& hud, const DebugStats& stats, int framebufferWidth)
{
    hud.drawRect(0.0f, 0.0f, static_cast<float>(framebufferWidth), 40.0f, { 0.05f, 0.07f, 0.08f }, 0.88f);

    std::ostringstream text;
    text << "Vehicle: " << vehicleTypeName(stats.activeVehicleType)
         << " | Tool: " << toolModeNameAscii(stats.selectedToolMode)
         << " | Grass: " << stats.grassCount
         << " Worked: " << stats.workedCount
         << " Wheat Seeded: " << stats.seededCount
         << " Growing: " << stats.growingCount
         << " Ready: " << stats.readyCount
         << " | Wheat Harvested: " << stats.wheatHarvested
         << " | Cultivator: " << (stats.cultivatorEnabled ? (stats.cultivatorAttached ? "Attached" : "Detached") : "None")
         << " | Save: " << actionResultNameAscii(stats.lastSave)
         << " Load: " << actionResultNameAscii(stats.lastLoad);

    hud.drawText(text.str(), 12.0f, 8.0f, 16.0f, { 0.92f, 0.95f, 0.91f });
}

void drawSpeedometer(
    Engine::UiRenderer& hud,
    float currentSpeedMph,
    bool workingMode,
    Game::VehicleType activeVehicleType,
    int framebufferWidth,
    int framebufferHeight)
{
    constexpr float Width = 270.0f;
    constexpr float Height = 112.0f;
    const float x = static_cast<float>(framebufferWidth) - Width - 18.0f;
    const float y = static_cast<float>(framebufferHeight) - Height - 18.0f;

    hud.drawRect(x, y, Width, Height, { 0.04f, 0.05f, 0.055f }, 0.82f);
    hud.drawRect(x, y, 5.0f, Height, workingMode ? Engine::Vec3{ 0.95f, 0.74f, 0.18f } : Engine::Vec3{ 0.20f, 0.65f, 0.95f }, 1.0f);
    hud.drawText("Speed", x + 18.0f, y + 10.0f, 15.0f, { 0.74f, 0.80f, 0.82f });

    std::ostringstream speedText;
    speedText << std::fixed << std::setprecision(1) << currentSpeedMph << " mph";
    hud.drawText(speedText.str(), x + 18.0f, y + 35.0f, 32.0f, { 0.96f, 0.98f, 0.92f });

    const VehicleSpec spec = vehicleSpecFor(activeVehicleType);
    const float fill = std::clamp(currentSpeedMph / std::max(1.0f, spec.maxSpeedMph), 0.0f, 1.0f);
    hud.drawBar(x + 18.0f, y + 84.0f, Width - 36.0f, 11.0f, fill, { 0.14f, 0.18f, 0.19f }, { 0.22f, 0.72f, 0.96f });
    hud.drawText(workingMode ? "WORK" : "TRAVEL", x + Width - 86.0f, y + 11.0f, 14.0f, workingMode ? Engine::Vec3{ 0.95f, 0.74f, 0.18f } : Engine::Vec3{ 0.62f, 0.82f, 1.0f });
}

void drawCombineStorage(Engine::UiRenderer& hud, int combineWheat, int framebufferWidth, int framebufferHeight)
{
    constexpr float Width = 270.0f;
    constexpr float Height = 72.0f;
    const float x = static_cast<float>(framebufferWidth) - Width - 18.0f;
    const float y = static_cast<float>(framebufferHeight) - 208.0f;

    hud.drawRect(x, y, Width, Height, { 0.04f, 0.05f, 0.055f }, 0.82f);
    hud.drawText("Combine Storage", x + 18.0f, y + 10.0f, 15.0f, { 0.86f, 0.80f, 0.56f });

    std::ostringstream wheatText;
    wheatText << combineWheat << " / " << CombineWheatCapacity;
    hud.drawText(wheatText.str(), x + Width - 120.0f, y + 10.0f, 15.0f, { 0.95f, 0.91f, 0.68f });

    const float fill = std::clamp(static_cast<float>(combineWheat) / static_cast<float>(CombineWheatCapacity), 0.0f, 1.0f);
    hud.drawBar(x + 18.0f, y + 43.0f, Width - 36.0f, 14.0f, fill, { 0.18f, 0.15f, 0.08f }, { 0.95f, 0.72f, 0.20f });
}

Engine::Vec3 activeToolWorldPosition(
    Game::VehicleType activeVehicleType,
    const Engine::Transform& activeVehicleTransform,
    const Game::AttachedTool& tool,
    const Game::ImplementState& cultivator)
{
    if (activeVehicleType == Game::VehicleType::Tractor && cultivator.enabled && cultivator.attachedToTractor)
        return cultivator.transform.position;
    return tool.worldPosition(activeVehicleTransform);
}

Engine::Vec3 activeToolRightDirection(
    Game::VehicleType activeVehicleType,
    const Engine::Transform& activeVehicleTransform,
    const Game::AttachedTool& tool,
    const Game::ImplementState& cultivator)
{
    if (activeVehicleType == Game::VehicleType::Tractor && cultivator.enabled && cultivator.attachedToTractor)
        return Game::implementRightDirection(cultivator);
    return tool.rightDirection(activeVehicleTransform);
}

bool canApplySelectedTool(
    Game::VehicleType activeVehicleType,
    Game::ToolMode selectedToolMode,
    const Game::ImplementState& cultivator)
{
    if (!Game::findToolProfile(activeVehicleType, selectedToolMode))
        return false;
    if (activeVehicleType == Game::VehicleType::Tractor && isTractorImplementTool(selectedToolMode))
        return cultivator.enabled && cultivator.attachedToTractor;
    return true;
}

struct VehicleController
{
    float currentSpeedMetersPerSecond = 0.0f;
    float currentSpeedMph = 0.0f;
    bool workingMode = false;

    void update(Engine::Transform& transform, const Engine::InputState& input, float dt, const VehicleSpec& spec, bool isWorking)
    {
        const float throttle = (input.keys['W'] ? 1.0f : 0.0f) - (input.keys['S'] ? 1.0f : 0.0f);
        const float steering = (input.keys['A'] ? 1.0f : 0.0f) - (input.keys['D'] ? 1.0f : 0.0f);
        const float forwardSpeed = mphToMetersPerSecond(isWorking ? spec.workingSpeedMph : spec.maxSpeedMph);
        const float targetSpeed = throttle >= 0.0f ? throttle * forwardSpeed : throttle * forwardSpeed * spec.reverseSpeedMultiplier;
        const float acceleration = mphToMetersPerSecond(spec.maxSpeedMph) / std::max(0.1f, spec.zeroToMaxSeconds);
        const float braking = acceleration * 2.5f;
        const float delta = targetSpeed - currentSpeedMetersPerSecond;
        const float maxDelta = (std::abs(targetSpeed) < std::abs(currentSpeedMetersPerSecond) ? braking : acceleration) * dt;
        currentSpeedMetersPerSecond += std::clamp(delta, -maxDelta, maxDelta);
        if (std::abs(targetSpeed) < 0.01f && std::abs(currentSpeedMetersPerSecond) < 0.03f)
            currentSpeedMetersPerSecond = 0.0f;
        currentSpeedMph = std::abs(metersPerSecondToMph(currentSpeedMetersPerSecond));
        workingMode = isWorking;

        if (std::abs(currentSpeedMetersPerSecond) > 0.01f && std::abs(steering) > 0.0f)
            transform.rotation.y += steering * (currentSpeedMetersPerSecond / spec.turnRadius) * dt;

        transform.position += Engine::transformForward(transform) * (currentSpeedMetersPerSecond * dt);
    }
};

struct Vehicle
{
    Game::VehicleType type = Game::VehicleType::Tractor;
    Engine::GameObject object{};
    Engine::Transform startTransform{};
};

struct FieldChunk
{
    int startX = 0;
    int startZ = 0;
    int width = 0;
    int height = 0;
    Engine::Model model;
};

void destroyFieldChunks(std::vector<FieldChunk>& chunks)
{
    for (FieldChunk& chunk : chunks)
        Engine::destroyModel(chunk.model);
    chunks.clear();
}

void buildFieldChunks(const Game::Field& field, std::vector<FieldChunk>& chunks)
{
    destroyFieldChunks(chunks);

    for (int z = 0; z < field.height; z += FieldChunkSize)
    {
        for (int x = 0; x < field.width; x += FieldChunkSize)
        {
            FieldChunk chunk;
            chunk.startX = x;
            chunk.startZ = z;
            chunk.width = std::min(FieldChunkSize, field.width - x);
            chunk.height = std::min(FieldChunkSize, field.height - z);
            chunk.model = field.buildModel(chunk.startX, chunk.startZ, chunk.width, chunk.height);
            chunks.push_back(std::move(chunk));
        }
    }
}

void rebuildDirtyFieldChunks(const Game::Field& field, std::vector<FieldChunk>& chunks, const std::vector<Game::TileChange>& changedTiles)
{
    if (changedTiles.empty())
        return;

    const int chunksPerRow = (field.width + FieldChunkSize - 1) / FieldChunkSize;
    std::set<int> dirtyChunkIndices;
    for (const Game::TileChange& tile : changedTiles)
    {
        if (tile.x < 0 || tile.z < 0 || tile.x >= field.width || tile.z >= field.height)
            continue;

        const int chunkX = tile.x / FieldChunkSize;
        const int chunkZ = tile.z / FieldChunkSize;
        dirtyChunkIndices.insert(chunkZ * chunksPerRow + chunkX);
    }

    for (int chunkIndex : dirtyChunkIndices)
    {
        if (chunkIndex < 0 || chunkIndex >= static_cast<int>(chunks.size()))
            continue;

        FieldChunk& chunk = chunks[chunkIndex];
        Engine::destroyModel(chunk.model);
        chunk.model = field.buildModel(chunk.startX, chunk.startZ, chunk.width, chunk.height);
    }
}

int run(HINSTANCE instance)
{
    Engine::PlatformWindow window;
    window.create(instance, WindowWidth, WindowHeight, L"FarmingSim");

    Game::MapData mapData = Game::makeDefaultMapData();
    try
    {
        const std::string mapPath = Engine::resolveAssetPath(DefaultMapPath);
        Game::MapData loadedMapData;
        if (Game::loadMap(mapPath.c_str(), loadedMapData))
            mapData = loadedMapData;
    }
    catch (const std::exception&)
    {
    }
    Engine::Renderer renderer;
    renderer.initialize();
    Engine::UiRenderer hudRenderer;
    hudRenderer.initialize();

    Engine::Model tractorModel = Game::loadVehicleModelOrFallback(Game::VehicleType::Tractor, mapData.tractorModelPath);
    Engine::Model combineModel = Game::loadVehicleModelOrFallback(Game::VehicleType::Combine, mapData.combineModelPath);
    Game::ImplementState cultivator = mapData.cultivator;
    Engine::Model cultivatorModel = Game::loadImplementModelOrFallback(cultivator);
    Engine::Model toolModel = Engine::createCubeModel({ 0.95f, 0.85f, 0.10f });
    Game::Field field(mapData.fieldWidth, mapData.fieldHeight, mapData.tileSize);
    if (mapData.initialTiles.size() == field.tiles.size())
        field.tiles = mapData.initialTiles;
    std::vector<FieldChunk> fieldChunks;
    buildFieldChunks(field, fieldChunks);

    Vehicle tractor{};
    tractor.type = Game::VehicleType::Tractor;
    tractor.object.model = &tractorModel;
    tractor.object.transform = mapData.tractorSpawn;
    tractor.startTransform = tractor.object.transform;

    Vehicle combine{};
    combine.type = Game::VehicleType::Combine;
    combine.object.model = &combineModel;
    combine.object.transform = mapData.combineSpawn;
    combine.startTransform = combine.object.transform;

    Vehicle* activeVehicle = mapData.startingVehicle == Game::VehicleType::Combine ? &combine : &tractor;
    Game::ToolMode selectedToolMode = mapData.startingTool;
    if (!Game::findToolProfile(activeVehicle->type, selectedToolMode))
        selectedToolMode = Game::defaultToolForVehicle(activeVehicle->type);
    clampVehicleToField(tractor.object.transform, field);
    clampVehicleToField(combine.object.transform, field);
    tractor.startTransform = tractor.object.transform;
    combine.startTransform = combine.object.transform;
    if (cultivator.enabled && cultivator.attachedToTractor)
        Game::updateCultivatorAttachedTransform(cultivator, tractor.object.transform);

    Game::AttachedTool tool;
    tool.object.model = &toolModel;
    const Game::ToolProfile& initialToolProfile = activeToolProfile(activeVehicle->type, selectedToolMode);
    tool.applyProfile(initialToolProfile);
    tool.updateTransform(activeVehicle->object.transform, field.tileSize, initialToolProfile);

    Engine::FollowCamera followCamera;
    followCamera.configureForSubject(TractorCameraRadius);
    followCamera.snapToTarget(activeVehicle->object.transform);

    VehicleController vehicleController;
    int wheatHarvested = mapData.startingHarvestedCount;
    int combineWheat = 0;
    LastActionResult lastSave = LastActionResult::NotUsed;
    LastActionResult lastLoad = LastActionResult::NotUsed;
    bool resetWasDown = false;
    bool saveWasDown = false;
    bool loadWasDown = false;
    bool growWasDown = false;
    bool switchVehicleWasDown = false;
    bool attachWasDown = false;

    float previousTime = Engine::secondsSinceStart();
    float nextTitleUpdateTime = 0.0f;

    while (!window.shouldClose())
    {
        window.pollEvents();

        const float currentTime = Engine::secondsSinceStart();
        float dt = currentTime - previousTime;
        previousTime = currentTime;
        dt = std::min(dt, 0.05f);

        std::vector<Game::TileChange> growthChangedTiles;
        if (field.updateGrowth(dt, &growthChangedTiles))
        {
            rebuildDirtyFieldChunks(field, fieldChunks, growthChangedTiles);
        }

        const bool resetDown = window.input().keys['R'];
        if (resetDown && !resetWasDown)
        {
            activeVehicle->object.transform = activeVehicle->startTransform;
            clampVehicleToField(activeVehicle->object.transform, field);
            if (cultivator.enabled && cultivator.attachedToTractor)
                Game::updateCultivatorAttachedTransform(cultivator, tractor.object.transform);
            followCamera.resetOrbit();
            const Game::ToolProfile profile = toolProfileForActiveTool(activeVehicle->type, selectedToolMode, cultivator);
            tool.applyProfile(profile);
            tool.updateTransform(activeVehicle->object.transform, field.tileSize, profile);
            followCamera.snapToTarget(activeVehicle->object.transform);
        }
        resetWasDown = resetDown;

        const bool saveDown = window.input().keys[VK_F5];
        if (saveDown && !saveWasDown)
        {
            Game::SaveGameData saveData;
            saveData.tractorTransform = tractor.object.transform;
            saveData.combineTransform = combine.object.transform;
            saveData.activeVehicle = vehicleTypeName(activeVehicle->type);
            saveData.selectedTool = toolModeSaveName(selectedToolMode);
            saveData.field = field;
            saveData.cultivator = cultivator;
            saveData.harvestedCount = wheatHarvested;
            saveData.combineWheat = combineWheat;
            lastSave = Game::saveGame(SaveFilePath, saveData) ? LastActionResult::Ok : LastActionResult::Fail;
        }
        saveWasDown = saveDown;

        const bool loadDown = window.input().keys[VK_F9];
        if (loadDown && !loadWasDown)
        {
            Game::SaveGameData loadedData;
            const bool loaded = Game::loadGame(SaveFilePath, loadedData);
            lastLoad = loaded ? LastActionResult::Ok : LastActionResult::Fail;
            if (loaded)
            {
                Game::VehicleType loadedVehicleType = Game::VehicleType::Tractor;
                Game::ToolMode loadedToolMode = Game::ToolMode::Work;
                vehicleTypeFromName(loadedData.activeVehicle, loadedVehicleType);
                toolModeFromName(loadedData.selectedTool, loadedToolMode);

                tractor.object.transform = loadedData.tractorTransform;
                combine.object.transform = loadedData.combineTransform;
                activeVehicle = loadedVehicleType == Game::VehicleType::Combine ? &combine : &tractor;
                selectedToolMode = loadedToolMode;
                field = std::move(loadedData.field);
                cultivator = std::move(loadedData.cultivator);
                if (cultivator.enabled && cultivator.attachedToTractor)
                    Game::updateCultivatorAttachedTransform(cultivator, tractor.object.transform);
                Engine::destroyModel(cultivatorModel);
                cultivatorModel = Game::loadImplementModelOrFallback(cultivator);
                clampVehicleToField(tractor.object.transform, field);
                clampVehicleToField(combine.object.transform, field);
                wheatHarvested = loadedData.harvestedCount;
                combineWheat = loadedData.combineWheat;
                if (!Game::findToolProfile(activeVehicle->type, selectedToolMode))
                    selectedToolMode = Game::defaultToolForVehicle(activeVehicle->type);
                buildFieldChunks(field, fieldChunks);
                const Game::ToolProfile profile = toolProfileForActiveTool(activeVehicle->type, selectedToolMode, cultivator);
                tool.applyProfile(profile);
                tool.updateTransform(activeVehicle->object.transform, field.tileSize, profile);
                followCamera.snapToTarget(activeVehicle->object.transform);
            }
        }
        loadWasDown = loadDown;

        if (window.input().keys['1'])
        {
            if (Game::findToolProfile(activeVehicle->type, Game::ToolMode::Work))
                selectedToolMode = Game::ToolMode::Work;
        }
        if (window.input().keys['2'])
        {
            if (Game::findToolProfile(activeVehicle->type, Game::ToolMode::Seed))
                selectedToolMode = Game::ToolMode::Seed;
        }
        if (window.input().keys['3'])
        {
            if (Game::findToolProfile(activeVehicle->type, Game::ToolMode::Harvest))
                selectedToolMode = Game::ToolMode::Harvest;
        }

        const bool switchVehicleDown = window.input().keys['C'];
        if (switchVehicleDown && !switchVehicleWasDown)
        {
            activeVehicle = activeVehicle == &tractor ? &combine : &tractor;
            if (!Game::findToolProfile(activeVehicle->type, selectedToolMode))
                selectedToolMode = Game::defaultToolForVehicle(activeVehicle->type);
            const Game::ToolProfile profile = toolProfileForActiveTool(activeVehicle->type, selectedToolMode, cultivator);
            tool.applyProfile(profile);
            tool.updateTransform(activeVehicle->object.transform, field.tileSize, profile);
            followCamera.snapToTarget(activeVehicle->object.transform);
        }
        switchVehicleWasDown = switchVehicleDown;

        const bool attachDown = window.input().keys['E'];
        if (attachDown && !attachWasDown && activeVehicle->type == Game::VehicleType::Tractor && cultivator.enabled)
        {
            if (cultivator.attachedToTractor)
            {
                cultivator.attachedToTractor = false;
            }
            else if (distance2D(tractor.object.transform.position, cultivator.transform.position) <= CultivatorAttachRange)
            {
                cultivator.attachedToTractor = true;
                Game::updateCultivatorAttachedTransform(cultivator, tractor.object.transform);
            }
        }
        attachWasDown = attachDown;

        const bool usingTool = window.input().keys[VK_SPACE] &&
            canApplySelectedTool(activeVehicle->type, selectedToolMode, cultivator);
        vehicleController.update(activeVehicle->object.transform, window.input(), dt, vehicleSpecFor(activeVehicle->type), usingTool);
        clampVehicleToField(activeVehicle->object.transform, field);
        if (cultivator.enabled && cultivator.attachedToTractor)
            Game::updateCultivatorAttachedTransform(cultivator, tractor.object.transform);
        const Game::ToolProfile currentToolProfile = toolProfileForActiveTool(activeVehicle->type, selectedToolMode, cultivator);
        tool.applyProfile(currentToolProfile);
        if (activeVehicle->type == Game::VehicleType::Tractor && cultivator.enabled && cultivator.attachedToTractor)
        {
            tool.object.transform = cultivator.transform;
            tool.object.transform.position.y = 0.08f;
            const float markerWidth = std::max(0.05f, field.tileSize * static_cast<float>(currentToolProfile.widthTiles) - currentToolProfile.markerWidthInset);
            tool.object.transform.scale = { markerWidth, 0.16f, field.tileSize * currentToolProfile.markerDepthTiles };
        }
        else
        {
            tool.updateTransform(activeVehicle->object.transform, field.tileSize, currentToolProfile);
        }

        const bool growDown = window.input().keys['G'];
        std::vector<Game::TileChange> growChangedTiles;
        if (growDown && !growWasDown && field.makeGrowingTilesReady(&growChangedTiles))
        {
            rebuildDirtyFieldChunks(field, fieldChunks, growChangedTiles);
        }
        growWasDown = growDown;

        std::vector<Game::TileChange> toolChangedTiles;
        if (window.input().keys[VK_SPACE] &&
            canApplySelectedTool(activeVehicle->type, selectedToolMode, cultivator) &&
            field.applyToolAtWorldPosition(
                selectedToolMode,
                activeToolWorldPosition(activeVehicle->type, activeVehicle->object.transform, tool, cultivator),
                activeToolRightDirection(activeVehicle->type, activeVehicle->object.transform, tool, cultivator),
                currentToolProfile.widthTiles,
                wheatHarvested,
                &combineWheat,
                CombineWheatCapacity,
                WheatYieldPerTile,
                &toolChangedTiles))
        {
            rebuildDirtyFieldChunks(field, fieldChunks, toolChangedTiles);
        }

        followCamera.updateOrbitInput(window.input());
        followCamera.update(activeVehicle->object.transform, dt);

        if (currentTime >= nextTitleUpdateTime)
        {
            DebugStats stats{};
            const Game::TileCounts counts = field.countTiles();
            stats.grassCount = counts.grass;
            stats.workedCount = counts.worked;
            stats.seededCount = counts.seeded;
            stats.growingCount = counts.growing;
            stats.readyCount = counts.ready;
            stats.toolOverField = field.worldToTile(
                activeToolWorldPosition(activeVehicle->type, activeVehicle->object.transform, tool, cultivator),
                stats.toolTileX,
                stats.toolTileZ);
            stats.activeVehicleType = activeVehicle->type;
            stats.selectedToolMode = selectedToolMode;
            stats.wheatHarvested = wheatHarvested;
            stats.combineWheat = combineWheat;
            stats.cultivatorEnabled = cultivator.enabled;
            stats.cultivatorAttached = cultivator.attachedToTractor;
            stats.lastSave = lastSave;
            stats.lastLoad = lastLoad;

            const std::wstring title = buildDebugTitle(stats);
            window.setTitle(title.c_str());
            nextTitleUpdateTime = currentTime + 0.25f;
        }

        renderer.beginFrame({ 0.52f, 0.74f, 0.92f });
        renderer.setCamera(
            followCamera.camera.viewMatrix(),
            followCamera.camera.projectionMatrix(window.framebufferWidth(), window.framebufferHeight()));
        Engine::Transform fieldTransform{};
        for (const FieldChunk& chunk : fieldChunks)
            renderer.drawModel(chunk.model, fieldTransform);
        if (canApplySelectedTool(activeVehicle->type, selectedToolMode, cultivator))
            renderer.drawModel(*tool.object.model, tool.object.transform);
        if (cultivator.enabled)
            renderer.drawModel(cultivatorModel, Game::cultivatorVisualTransform(cultivator, field.tileSize));
        renderer.drawModel(*tractor.object.model, tractor.object.transform);
        renderer.drawModel(*combine.object.model, combine.object.transform);

        DebugStats frameStats{};
        const Game::TileCounts frameCounts = field.countTiles();
        frameStats.grassCount = frameCounts.grass;
        frameStats.workedCount = frameCounts.worked;
        frameStats.seededCount = frameCounts.seeded;
        frameStats.growingCount = frameCounts.growing;
        frameStats.readyCount = frameCounts.ready;
        frameStats.toolOverField = field.worldToTile(
            activeToolWorldPosition(activeVehicle->type, activeVehicle->object.transform, tool, cultivator),
            frameStats.toolTileX,
            frameStats.toolTileZ);
        frameStats.activeVehicleType = activeVehicle->type;
        frameStats.selectedToolMode = selectedToolMode;
        frameStats.wheatHarvested = wheatHarvested;
        frameStats.combineWheat = combineWheat;
        frameStats.cultivatorEnabled = cultivator.enabled;
        frameStats.cultivatorAttached = cultivator.attachedToTractor;
        frameStats.lastSave = lastSave;
        frameStats.lastLoad = lastLoad;

        hudRenderer.beginFrame(window.framebufferWidth(), window.framebufferHeight());
        drawTopDebugBar(hudRenderer, frameStats, window.framebufferWidth());
        if (activeVehicle->type == Game::VehicleType::Combine)
            drawCombineStorage(hudRenderer, combineWheat, window.framebufferWidth(), window.framebufferHeight());
        drawSpeedometer(
            hudRenderer,
            vehicleController.currentSpeedMph,
            vehicleController.workingMode,
            activeVehicle->type,
            window.framebufferWidth(),
            window.framebufferHeight());
        hudRenderer.endFrame();

        window.swapBuffers();
        window.endFrame();
    }

    destroyFieldChunks(fieldChunks);
    Engine::destroyModel(toolModel);
    Engine::destroyModel(cultivatorModel);
    Engine::destroyModel(combineModel);
    Engine::destroyModel(tractorModel);
    hudRenderer.shutdown();
    renderer.shutdown();

    return 0;
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int)
{
    try
    {
        SetProcessDPIAware();
        return run(instance);
    }
    catch (const std::exception& error)
    {
        MessageBoxA(nullptr, error.what(), "FarmingSim", MB_ICONERROR | MB_OK);
        return 1;
    }
}
