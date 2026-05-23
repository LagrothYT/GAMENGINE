#pragma once

#include <vector>

#include "engine/Math.h"
#include "engine/Model.h"

#include "Tool.h"

namespace Game
{
enum class TileState
{
    Grass,
    Worked,
    Seeded,
    Growing,
    Ready
};

struct TileCounts
{
    int grass = 0;
    int worked = 0;
    int seeded = 0;
    int growing = 0;
    int ready = 0;
};

struct TileChange
{
    int x = 0;
    int z = 0;
};

struct Field
{
    int width = 40;
    int height = 40;
    float tileSize = 2.0f;
    std::vector<TileState> tiles;
    std::vector<float> growthTimers;

    Field();
    Field(int fieldWidth, int fieldHeight, float fieldTileSize);

    bool worldToTile(Engine::Vec3 worldPosition, int& tileX, int& tileZ) const;
    bool applyToolAtWorldPosition(
        Engine::Vec3 worldPosition,
        ToolMode mode,
        int& harvestedCount,
        int* combineWheat = nullptr,
        int combineWheatCapacity = 0,
        int wheatYieldPerTile = 1);
    bool applyToolAtWorldPosition(
        ToolMode mode,
        const Engine::Vec3& centerPosition,
        const Engine::Vec3& rightDirection,
        int widthTiles,
        int& harvestedCount,
        int* combineWheat = nullptr,
        int combineWheatCapacity = 0,
        int wheatYieldPerTile = 1,
        std::vector<TileChange>* changedTiles = nullptr);
    bool updateGrowth(float dt, std::vector<TileChange>* changedTiles = nullptr);
    bool makeGrowingTilesReady(std::vector<TileChange>* changedTiles = nullptr);
    TileCounts countTiles() const;
    Engine::Model buildModel() const;
    Engine::Model buildModel(int startX, int startZ, int tileCountX, int tileCountZ) const;
};
}
