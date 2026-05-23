#include "Field.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Game
{
namespace
{
constexpr float SeededToGrowingSeconds = 5.0f;
constexpr float SeededToReadySeconds = 10.0f;
constexpr int CropCylinderSides = 8;
constexpr float Pi = 3.1415926535f;

void addTile(
    std::vector<Engine::Vertex>& vertices,
    std::vector<uint32_t>& indices,
    float x0,
    float z0,
    float x1,
    float z1)
{
    const uint32_t startIndex = static_cast<uint32_t>(vertices.size());
    vertices.push_back({ { x0, 0.0f, z0 }, { 0.0f, 1.0f, 0.0f } });
    vertices.push_back({ { x1, 0.0f, z0 }, { 0.0f, 1.0f, 0.0f } });
    vertices.push_back({ { x1, 0.0f, z1 }, { 0.0f, 1.0f, 0.0f } });
    vertices.push_back({ { x0, 0.0f, z1 }, { 0.0f, 1.0f, 0.0f } });

    indices.push_back(startIndex + 0);
    indices.push_back(startIndex + 1);
    indices.push_back(startIndex + 2);
    indices.push_back(startIndex + 0);
    indices.push_back(startIndex + 2);
    indices.push_back(startIndex + 3);
}

void addCropCylinder(
    std::vector<Engine::Vertex>& vertices,
    std::vector<uint32_t>& indices,
    float centerX,
    float centerZ,
    float radius,
    float height)
{
    const uint32_t sideStart = static_cast<uint32_t>(vertices.size());

    for (int side = 0; side < CropCylinderSides; ++side)
    {
        const float angle = (static_cast<float>(side) / static_cast<float>(CropCylinderSides)) * Pi * 2.0f;
        const float x = std::cos(angle);
        const float z = std::sin(angle);
        const Engine::Vec3 normal{ x, 0.0f, z };

        vertices.push_back({ { centerX + x * radius, 0.02f, centerZ + z * radius }, normal });
        vertices.push_back({ { centerX + x * radius, height, centerZ + z * radius }, normal });
    }

    for (int side = 0; side < CropCylinderSides; ++side)
    {
        const uint32_t current = sideStart + static_cast<uint32_t>(side * 2);
        const uint32_t next = sideStart + static_cast<uint32_t>(((side + 1) % CropCylinderSides) * 2);

        indices.push_back(current + 0);
        indices.push_back(next + 0);
        indices.push_back(next + 1);
        indices.push_back(current + 0);
        indices.push_back(next + 1);
        indices.push_back(current + 1);
    }

    const uint32_t bottomCenter = static_cast<uint32_t>(vertices.size());
    vertices.push_back({ { centerX, 0.02f, centerZ }, { 0.0f, -1.0f, 0.0f } });
    const uint32_t topCenter = static_cast<uint32_t>(vertices.size());
    vertices.push_back({ { centerX, height, centerZ }, { 0.0f, 1.0f, 0.0f } });

    for (int side = 0; side < CropCylinderSides; ++side)
    {
        const uint32_t current = sideStart + static_cast<uint32_t>(side * 2);
        const uint32_t next = sideStart + static_cast<uint32_t>(((side + 1) % CropCylinderSides) * 2);

        indices.push_back(bottomCenter);
        indices.push_back(next + 0);
        indices.push_back(current + 0);

        indices.push_back(topCenter);
        indices.push_back(current + 1);
        indices.push_back(next + 1);
    }
}
}

Field::Field()
    : tiles(width * height, TileState::Grass),
      growthTimers(width * height, 0.0f)
{
}

Field::Field(int fieldWidth, int fieldHeight, float fieldTileSize)
    : width(fieldWidth),
      height(fieldHeight),
      tileSize(fieldTileSize),
      tiles(width * height, TileState::Grass),
      growthTimers(width * height, 0.0f)
{
}

bool Field::worldToTile(Engine::Vec3 worldPosition, int& tileX, int& tileZ) const
{
    const float fieldWorldWidth = static_cast<float>(width) * tileSize;
    const float fieldWorldHeight = static_cast<float>(height) * tileSize;

    const float localX = worldPosition.x + fieldWorldWidth * 0.5f;
    const float localZ = worldPosition.z + fieldWorldHeight * 0.5f;

    if (localX < 0.0f || localZ < 0.0f || localX >= fieldWorldWidth || localZ >= fieldWorldHeight)
        return false;

    tileX = static_cast<int>(localX / tileSize);
    tileZ = static_cast<int>(localZ / tileSize);
    return true;
}

bool Field::applyToolAtWorldPosition(
    Engine::Vec3 worldPosition,
    ToolMode mode,
    int& harvestedCount,
    int* combineWheat,
    int combineWheatCapacity,
    int wheatYieldPerTile)
{
    int tileX = 0;
    int tileZ = 0;
    if (!worldToTile(worldPosition, tileX, tileZ))
        return false;

    const int tileIndex = tileZ * width + tileX;
    TileState& tile = tiles[tileIndex];
    if (mode == ToolMode::Work && tile == TileState::Grass)
    {
        tile = TileState::Worked;
        growthTimers[tileIndex] = 0.0f;
        return true;
    }

    if (mode == ToolMode::Seed && tile == TileState::Worked)
    {
        tile = TileState::Seeded;
        growthTimers[tileIndex] = 0.0f;
        return true;
    }

    if (mode == ToolMode::Harvest && tile == TileState::Ready)
    {
        if (combineWheat)
        {
            if (*combineWheat < 0 || combineWheatCapacity <= 0 || wheatYieldPerTile <= 0)
                return false;
            if (*combineWheat + wheatYieldPerTile > combineWheatCapacity)
                return false;
            *combineWheat += wheatYieldPerTile;
        }

        tile = TileState::Worked;
        growthTimers[tileIndex] = 0.0f;
        harvestedCount += wheatYieldPerTile;
        return true;
    }

    return false;
}

bool Field::applyToolAtWorldPosition(
    ToolMode mode,
    const Engine::Vec3& centerPosition,
    const Engine::Vec3& rightDirection,
    int widthTiles,
    int& harvestedCount,
    int* combineWheat,
    int combineWheatCapacity,
    int wheatYieldPerTile,
    std::vector<TileChange>* changedTiles)
{
    if (widthTiles <= 0)
        return false;

    bool changedAnyTile = false;
    const int halfWidth = widthTiles / 2;
    const int startOffset = -halfWidth;
    const int endOffset = startOffset + widthTiles - 1;

    for (int offset = startOffset; offset <= endOffset; ++offset)
    {
        const Engine::Vec3 tilePosition = centerPosition + rightDirection * (tileSize * static_cast<float>(offset));
        int tileX = 0;
        int tileZ = 0;
        if (!worldToTile(tilePosition, tileX, tileZ))
            continue;

        if (applyToolAtWorldPosition(tilePosition, mode, harvestedCount, combineWheat, combineWheatCapacity, wheatYieldPerTile))
        {
            if (changedTiles)
                changedTiles->push_back({ tileX, tileZ });
            changedAnyTile = true;
        }
    }

    return changedAnyTile;
}

bool Field::updateGrowth(float dt, std::vector<TileChange>* changedTiles)
{
    bool changedAnyTile = false;
    for (size_t index = 0; index < tiles.size(); ++index)
    {
        TileState& tile = tiles[index];
        if (tile != TileState::Seeded && tile != TileState::Growing)
            continue;

        growthTimers[index] += dt;

        if (tile == TileState::Seeded && growthTimers[index] >= SeededToGrowingSeconds)
        {
            tile = TileState::Growing;
            if (changedTiles)
                changedTiles->push_back({ static_cast<int>(index % static_cast<size_t>(width)), static_cast<int>(index / static_cast<size_t>(width)) });
            changedAnyTile = true;
        }

        if (tile == TileState::Growing && growthTimers[index] >= SeededToReadySeconds)
        {
            tile = TileState::Ready;
            growthTimers[index] = 0.0f;
            if (changedTiles)
                changedTiles->push_back({ static_cast<int>(index % static_cast<size_t>(width)), static_cast<int>(index / static_cast<size_t>(width)) });
            changedAnyTile = true;
        }
    }
    return changedAnyTile;
}

bool Field::makeGrowingTilesReady(std::vector<TileChange>* changedTiles)
{
    bool changedAnyTile = false;
    for (size_t index = 0; index < tiles.size(); ++index)
    {
        TileState& tile = tiles[index];
        if (tile == TileState::Seeded || tile == TileState::Growing)
        {
            tile = TileState::Ready;
            growthTimers[index] = 0.0f;
            if (changedTiles)
                changedTiles->push_back({ static_cast<int>(index % static_cast<size_t>(width)), static_cast<int>(index / static_cast<size_t>(width)) });
            changedAnyTile = true;
        }
    }
    return changedAnyTile;
}

TileCounts Field::countTiles() const
{
    TileCounts counts{};
    for (TileState state : tiles)
    {
        if (state == TileState::Grass)
            ++counts.grass;
        else if (state == TileState::Worked)
            ++counts.worked;
        else if (state == TileState::Seeded)
            ++counts.seeded;
        else if (state == TileState::Growing)
            ++counts.growing;
        else if (state == TileState::Ready)
            ++counts.ready;
    }
    return counts;
}

Engine::Model Field::buildModel() const
{
    return buildModel(0, 0, width, height);
}

Engine::Model Field::buildModel(int startX, int startZ, int tileCountX, int tileCountZ) const
{
    Engine::Model model{};
    const int endX = std::clamp(startX + tileCountX, 0, width);
    const int endZ = std::clamp(startZ + tileCountZ, 0, height);
    startX = std::clamp(startX, 0, width);
    startZ = std::clamp(startZ, 0, height);

    if (startX >= endX || startZ >= endZ)
        return model;

    const float fieldHalfWidth = static_cast<float>(width) * tileSize * 0.5f;
    const float fieldHalfHeight = static_cast<float>(height) * tileSize * 0.5f;
    const int tileCount = (endX - startX) * (endZ - startZ);

    std::vector<Engine::Vertex> grassVertices;
    std::vector<uint32_t> grassIndices;
    std::vector<Engine::Vertex> workedVertices;
    std::vector<uint32_t> workedIndices;
    std::vector<Engine::Vertex> seededVertices;
    std::vector<uint32_t> seededIndices;
    std::vector<Engine::Vertex> growingVertices;
    std::vector<uint32_t> growingIndices;
    std::vector<Engine::Vertex> readyVertices;
    std::vector<uint32_t> readyIndices;
    std::vector<Engine::Vertex> growingCropVertices;
    std::vector<uint32_t> growingCropIndices;
    std::vector<Engine::Vertex> readyCropVertices;
    std::vector<uint32_t> readyCropIndices;

    grassVertices.reserve(tileCount * 4);
    grassIndices.reserve(tileCount * 6);
    workedVertices.reserve(tileCount * 4);
    workedIndices.reserve(tileCount * 6);
    seededVertices.reserve(tileCount * 4);
    seededIndices.reserve(tileCount * 6);
    growingVertices.reserve(tileCount * 4);
    growingIndices.reserve(tileCount * 6);
    readyVertices.reserve(tileCount * 4);
    readyIndices.reserve(tileCount * 6);
    growingCropVertices.reserve(tileCount * CropCylinderSides * 2);
    growingCropIndices.reserve(tileCount * CropCylinderSides * 12);
    readyCropVertices.reserve(tileCount * CropCylinderSides * 2);
    readyCropIndices.reserve(tileCount * CropCylinderSides * 12);

    for (int tileZ = startZ; tileZ < endZ; ++tileZ)
    {
        for (int tileX = startX; tileX < endX; ++tileX)
        {
            const float x0 = -fieldHalfWidth + static_cast<float>(tileX) * tileSize;
            const float z0 = -fieldHalfHeight + static_cast<float>(tileZ) * tileSize;
            const float x1 = x0 + tileSize;
            const float z1 = z0 + tileSize;
            const float centerX = x0 + tileSize * 0.5f;
            const float centerZ = z0 + tileSize * 0.5f;
            const float cropRadius = tileSize * 0.055f;

            const TileState state = tiles[tileZ * width + tileX];
            if (state == TileState::Worked)
                addTile(workedVertices, workedIndices, x0, z0, x1, z1);
            else if (state == TileState::Seeded)
                addTile(seededVertices, seededIndices, x0, z0, x1, z1);
            else if (state == TileState::Growing)
            {
                addTile(growingVertices, growingIndices, x0, z0, x1, z1);
                addCropCylinder(growingCropVertices, growingCropIndices, centerX, centerZ, cropRadius, tileSize * 0.35f);
            }
            else if (state == TileState::Ready)
            {
                addTile(readyVertices, readyIndices, x0, z0, x1, z1);
                addCropCylinder(readyCropVertices, readyCropIndices, centerX, centerZ, cropRadius, tileSize * 0.55f);
            }
            else
                addTile(grassVertices, grassIndices, x0, z0, x1, z1);
        }
    }

    for (const Engine::Vertex& vertex : grassVertices)
        Engine::includePoint(model, vertex.position);
    for (const Engine::Vertex& vertex : workedVertices)
        Engine::includePoint(model, vertex.position);
    for (const Engine::Vertex& vertex : seededVertices)
        Engine::includePoint(model, vertex.position);
    for (const Engine::Vertex& vertex : growingVertices)
        Engine::includePoint(model, vertex.position);
    for (const Engine::Vertex& vertex : readyVertices)
        Engine::includePoint(model, vertex.position);
    for (const Engine::Vertex& vertex : growingCropVertices)
        Engine::includePoint(model, vertex.position);
    for (const Engine::Vertex& vertex : readyCropVertices)
        Engine::includePoint(model, vertex.position);

    if (!grassVertices.empty())
        model.meshes.push_back(Engine::uploadMesh(grassVertices, grassIndices, { 0.22f, 0.48f, 0.18f }));
    if (!workedVertices.empty())
        model.meshes.push_back(Engine::uploadMesh(workedVertices, workedIndices, { 0.48f, 0.28f, 0.13f }));
    if (!seededVertices.empty())
        model.meshes.push_back(Engine::uploadMesh(seededVertices, seededIndices, { 0.54f, 0.60f, 0.20f }));
    if (!growingVertices.empty())
        model.meshes.push_back(Engine::uploadMesh(growingVertices, growingIndices, { 0.70f, 0.78f, 0.16f }));
    if (!readyVertices.empty())
        model.meshes.push_back(Engine::uploadMesh(readyVertices, readyIndices, { 1.0f, 0.82f, 0.08f }));
    if (!growingCropVertices.empty())
        model.meshes.push_back(Engine::uploadMesh(growingCropVertices, growingCropIndices, { 0.55f, 0.78f, 0.12f }));
    if (!readyCropVertices.empty())
        model.meshes.push_back(Engine::uploadMesh(readyCropVertices, readyCropIndices, { 0.95f, 0.70f, 0.05f }));

    return model;
}
}
