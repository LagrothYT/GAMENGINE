#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <windows.h>
#include <commdlg.h>
#include <windowsx.h>

#include "game/Map.h"
#include "game/Tool.h"
#include "game/VehicleTypes.h"

namespace
{
constexpr int WindowWidth = 1280;
constexpr int WindowHeight = 820;
constexpr int PanelWidth = 330;
constexpr int StatusHeight = 26;
constexpr int ViewPadding = 28;
constexpr const char* DefaultMapPath = "assets/maps/default.farmap";
constexpr float Pi = 3.1415926535f;

enum ControlId
{
    IdName = 100,
    IdFieldWidth,
    IdFieldHeight,
    IdTileSize,
    IdTractorX,
    IdTractorY,
    IdTractorZ,
    IdTractorYaw,
    IdCombineX,
    IdCombineY,
    IdCombineZ,
    IdCombineYaw,
    IdStartingVehicle,
    IdStartingTool,
    IdHarvested,
    IdApply,
    IdSave,
    IdLoad,
    IdNew,
    IdSelect,
    IdPlaceTractor,
    IdPlaceCombine,
    IdPaintGrass,
    IdPaintWorked,
    IdPaintSeeded,
    IdPaintGrowing,
    IdPaintReady,
    IdContextEditTractor,
    IdContextEditCombine,
    IdContextEditCultivator,
    IdContextSpawnCultivator,
    IdObjectX,
    IdObjectY,
    IdObjectZ,
    IdObjectYaw,
    IdObjectModel,
    IdObjectWidth,
    IdObjectBrowseModel,
    IdObjectApply,
    IdViewport,
    IdStatus
};

enum class EditorTool
{
    Select,
    PlaceTractor,
    PlaceCombine,
    Paint
};

enum class Selection
{
    None,
    Tractor,
    Combine,
    Cultivator
};

struct EditorState
{
    Game::MapData map = Game::makeDefaultMapData();
    bool dirty = false;
    std::string status = "Ready";
    EditorTool tool = EditorTool::Select;
    Selection selection = Selection::None;
    Game::TileState brushState = Game::TileState::Worked;
    float zoom = 10.0f;
    float panX = 0.0f;
    float panY = 0.0f;
    bool draggingPan = false;
    POINT lastMouse{};
    HWND mainWindow = nullptr;
    HWND viewport = nullptr;
    HWND statusText = nullptr;
    HWND objectWindow = nullptr;
    Selection objectWindowSelection = Selection::None;
    HWND objectX = nullptr;
    HWND objectY = nullptr;
    HWND objectZ = nullptr;
    HWND objectYaw = nullptr;
    HWND objectModel = nullptr;
    HWND objectWidth = nullptr;
    Engine::Vec3 contextWorld{};
};

EditorState g_editor;
WNDPROC g_originalEditProc = nullptr;
WNDPROC g_originalComboProc = nullptr;

bool applyProperties();
void saveMap();
HWND makeControl(HWND parent, const wchar_t* cls, const wchar_t* text, DWORD style, int id, int x, int y, int w, int h);
void makeLabel(HWND parent, const wchar_t* text, int x, int y);
void showViewportContextMenu(HWND hwnd, int x, int y);

LRESULT CALLBACK applyOnEnterProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_KEYDOWN && wParam == VK_RETURN)
    {
        applyProperties();
        return 0;
    }
    if (message == WM_KEYDOWN && wParam == 'S' && (GetKeyState(VK_CONTROL) & 0x8000))
    {
        saveMap();
        return 0;
    }

    wchar_t className[32]{};
    GetClassNameW(hwnd, className, static_cast<int>(std::size(className)));
    if (lstrcmpiW(className, L"COMBOBOX") == 0)
        return CallWindowProcW(g_originalComboProc, hwnd, message, wParam, lParam);

    return CallWindowProcW(g_originalEditProc, hwnd, message, wParam, lParam);
}

float radiansToDegrees(float radians)
{
    return radians * 180.0f / Pi;
}

float degreesToRadians(float degrees)
{
    return degrees * Pi / 180.0f;
}

std::wstring widen(const std::string& text)
{
    return std::wstring(text.begin(), text.end());
}

std::string normalizeSlashes(std::string path)
{
    std::replace(path.begin(), path.end(), '\\', '/');
    return path;
}

std::string lowercase(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char character) {
        return static_cast<char>(std::tolower(character));
    });
    return text;
}

std::string modelPathFromSelectedFile(const std::string& selectedPath)
{
    const std::string normalizedPath = normalizeSlashes(selectedPath);
    const std::string lowerPath = lowercase(normalizedPath);
    const std::string assetMarker = "/assets/";
    const size_t assetMarkerIndex = lowerPath.find(assetMarker);
    if (assetMarkerIndex != std::string::npos)
        return "assets/" + normalizedPath.substr(assetMarkerIndex + assetMarker.size());
    if (lowerPath.rfind("assets/", 0) == 0)
        return normalizedPath;

    char currentDirectory[MAX_PATH]{};
    if (GetCurrentDirectoryA(static_cast<DWORD>(sizeof(currentDirectory)), currentDirectory) == 0)
        return {};

    std::string normalizedCurrentDirectory = normalizeSlashes(currentDirectory);
    if (!normalizedCurrentDirectory.empty() && normalizedCurrentDirectory.back() != '/')
        normalizedCurrentDirectory.push_back('/');

    const std::string lowerCurrentDirectory = lowercase(normalizedCurrentDirectory);
    if (lowerPath.rfind(lowerCurrentDirectory, 0) == 0)
        return normalizedPath.substr(normalizedCurrentDirectory.size());

    return {};
}

void setStatus(const std::string& text)
{
    g_editor.status = text;
    if (g_editor.statusText)
        SetWindowTextW(g_editor.statusText, widen(text).c_str());
}

void ensureInitialTiles()
{
    const size_t expectedTileCount = static_cast<size_t>(std::max(0, g_editor.map.fieldWidth)) *
        static_cast<size_t>(std::max(0, g_editor.map.fieldHeight));
    if (g_editor.map.initialTiles.size() != expectedTileCount)
        g_editor.map.initialTiles.assign(expectedTileCount, Game::TileState::Grass);
}

Game::TileState tileAt(int x, int z)
{
    if (x < 0 || z < 0 || x >= g_editor.map.fieldWidth || z >= g_editor.map.fieldHeight)
        return Game::TileState::Grass;
    if (g_editor.map.initialTiles.empty())
        return Game::TileState::Grass;
    return g_editor.map.initialTiles[z * g_editor.map.fieldWidth + x];
}

bool setTileAt(int x, int z, Game::TileState state)
{
    if (x < 0 || z < 0 || x >= g_editor.map.fieldWidth || z >= g_editor.map.fieldHeight)
        return false;
    ensureInitialTiles();
    Game::TileState& tile = g_editor.map.initialTiles[z * g_editor.map.fieldWidth + x];
    if (tile == state)
        return false;
    tile = state;
    g_editor.dirty = true;
    return true;
}

HWND item(int id)
{
    return GetDlgItem(g_editor.mainWindow, id);
}

void fitViewportToMap()
{
    if (!g_editor.viewport || g_editor.map.fieldWidth <= 0 || g_editor.map.fieldHeight <= 0 || g_editor.map.tileSize <= 0.0f)
        return;

    RECT rect{};
    GetClientRect(g_editor.viewport, &rect);
    const int viewportWidth = std::max(1, static_cast<int>(rect.right - rect.left));
    const int viewportHeight = std::max(1, static_cast<int>(rect.bottom - rect.top));
    const float worldWidth = static_cast<float>(g_editor.map.fieldWidth) * g_editor.map.tileSize;
    const float worldHeight = static_cast<float>(g_editor.map.fieldHeight) * g_editor.map.tileSize;
    const float usableWidth = std::max(1.0f, static_cast<float>(viewportWidth - ViewPadding * 2));
    const float usableHeight = std::max(1.0f, static_cast<float>(viewportHeight - ViewPadding * 2));

    g_editor.zoom = std::clamp(std::min(usableWidth / worldWidth, usableHeight / worldHeight), 2.0f, 48.0f);
    g_editor.panX = 0.0f;
    g_editor.panY = 0.0f;
}

void clampViewportPan()
{
    if (!g_editor.viewport || g_editor.map.fieldWidth <= 0 || g_editor.map.fieldHeight <= 0 || g_editor.map.tileSize <= 0.0f)
        return;

    RECT rect{};
    GetClientRect(g_editor.viewport, &rect);
    const int viewportWidth = std::max(1, static_cast<int>(rect.right - rect.left));
    const int viewportHeight = std::max(1, static_cast<int>(rect.bottom - rect.top));
    const float fieldScreenWidth = static_cast<float>(g_editor.map.fieldWidth) * g_editor.map.tileSize * g_editor.zoom;
    const float fieldScreenHeight = static_cast<float>(g_editor.map.fieldHeight) * g_editor.map.tileSize * g_editor.zoom;

    const float maxPanX = std::max(0.0f, (fieldScreenWidth - static_cast<float>(viewportWidth)) * 0.5f + static_cast<float>(ViewPadding));
    const float maxPanY = std::max(0.0f, (fieldScreenHeight - static_cast<float>(viewportHeight)) * 0.5f + static_cast<float>(ViewPadding));
    g_editor.panX = std::clamp(g_editor.panX, -maxPanX, maxPanX);
    g_editor.panY = std::clamp(g_editor.panY, -maxPanY, maxPanY);
}

void setEditText(int id, const char* text)
{
    SetWindowTextA(item(id), text);
}

void setEditText(HWND edit, const char* text)
{
    SetWindowTextA(edit, text);
}

std::string getEditText(HWND edit)
{
    char buffer[256]{};
    GetWindowTextA(edit, buffer, static_cast<int>(sizeof(buffer)));
    return buffer;
}

void setEditFloat(int id, float value)
{
    char buffer[64]{};
    std::snprintf(buffer, sizeof(buffer), "%.3f", value);
    setEditText(id, buffer);
}

void setEditFloat(HWND edit, float value)
{
    char buffer[64]{};
    std::snprintf(buffer, sizeof(buffer), "%.3f", value);
    setEditText(edit, buffer);
}

void setEditInt(int id, int value)
{
    char buffer[64]{};
    std::snprintf(buffer, sizeof(buffer), "%d", value);
    setEditText(id, buffer);
}

void setEditInt(HWND edit, int value)
{
    char buffer[64]{};
    std::snprintf(buffer, sizeof(buffer), "%d", value);
    setEditText(edit, buffer);
}

std::string getEditText(int id)
{
    char buffer[256]{};
    GetWindowTextA(item(id), buffer, static_cast<int>(sizeof(buffer)));
    return buffer;
}

bool readFloat(int id, float& outValue)
{
    const std::string text = getEditText(id);
    char* end = nullptr;
    const float value = std::strtof(text.c_str(), &end);
    if (end == text.c_str() || *end != '\0' || !std::isfinite(value))
        return false;
    outValue = value;
    return true;
}

bool readFloat(HWND edit, float& outValue)
{
    char buffer[128]{};
    GetWindowTextA(edit, buffer, static_cast<int>(sizeof(buffer)));
    char* end = nullptr;
    const float value = std::strtof(buffer, &end);
    if (end == buffer || *end != '\0' || !std::isfinite(value))
        return false;
    outValue = value;
    return true;
}

bool readInt(int id, int& outValue)
{
    const std::string text = getEditText(id);
    char* end = nullptr;
    const long value = std::strtol(text.c_str(), &end, 10);
    if (end == text.c_str() || *end != '\0')
        return false;
    outValue = static_cast<int>(value);
    return true;
}

bool readInt(HWND edit, int& outValue)
{
    char buffer[128]{};
    GetWindowTextA(edit, buffer, static_cast<int>(sizeof(buffer)));
    char* end = nullptr;
    const long value = std::strtol(buffer, &end, 10);
    if (end == buffer || *end != '\0')
        return false;
    outValue = static_cast<int>(value);
    return true;
}

const char* vehicleName(Game::VehicleType type)
{
    return type == Game::VehicleType::Combine ? "Combine" : "Tractor";
}

const char* toolName(Game::ToolMode mode)
{
    if (mode == Game::ToolMode::Seed)
        return "Seed";
    if (mode == Game::ToolMode::Harvest)
        return "Harvest";
    return "Work";
}

void refreshControls()
{
    setEditText(IdName, g_editor.map.name.c_str());
    setEditInt(IdFieldWidth, g_editor.map.fieldWidth);
    setEditInt(IdFieldHeight, g_editor.map.fieldHeight);
    setEditFloat(IdTileSize, g_editor.map.tileSize);
    setEditInt(IdHarvested, g_editor.map.startingHarvestedCount);
    SendMessageW(item(IdStartingVehicle), CB_SETCURSEL, g_editor.map.startingVehicle == Game::VehicleType::Combine ? 1 : 0, 0);

    int toolIndex = 0;
    if (g_editor.map.startingTool == Game::ToolMode::Seed)
        toolIndex = 1;
    else if (g_editor.map.startingTool == Game::ToolMode::Harvest)
        toolIndex = 2;
    SendMessageW(item(IdStartingTool), CB_SETCURSEL, toolIndex, 0);
    clampViewportPan();
    InvalidateRect(g_editor.viewport, nullptr, FALSE);
}

bool readControlsIntoMap(Game::MapData& map)
{
    map.name = getEditText(IdName);
    if (!readInt(IdFieldWidth, map.fieldWidth) || !readInt(IdFieldHeight, map.fieldHeight) ||
        !readFloat(IdTileSize, map.tileSize))
    {
        setStatus("Invalid field values");
        return false;
    }

    const int vehicleIndex = static_cast<int>(SendMessageW(item(IdStartingVehicle), CB_GETCURSEL, 0, 0));
    map.startingVehicle = vehicleIndex == 1 ? Game::VehicleType::Combine : Game::VehicleType::Tractor;

    const int toolIndex = static_cast<int>(SendMessageW(item(IdStartingTool), CB_GETCURSEL, 0, 0));
    if (toolIndex == 1)
        map.startingTool = Game::ToolMode::Seed;
    else if (toolIndex == 2)
        map.startingTool = Game::ToolMode::Harvest;
    else
        map.startingTool = Game::ToolMode::Work;

    if (!readInt(IdHarvested, map.startingHarvestedCount))
    {
        setStatus("Invalid harvested count");
        return false;
    }

    return true;
}

bool spawnInsideMapField(const Engine::Transform& transform, const Game::MapData& map)
{
    const float halfWidth = static_cast<float>(map.fieldWidth) * map.tileSize * 0.5f;
    const float halfHeight = static_cast<float>(map.fieldHeight) * map.tileSize * 0.5f;
    return transform.position.x >= -halfWidth && transform.position.x <= halfWidth &&
        transform.position.z >= -halfHeight && transform.position.z <= halfHeight;
}

std::string validationMessage(const Game::MapData& map)
{
    if (!Game::isValidMapName(map.name))
        return "Invalid: map name can only use letters, numbers, underscore, and dash";
    if (!Game::isValidAssetPath(map.tractorModelPath) || !Game::isValidAssetPath(map.combineModelPath))
        return "Invalid: model path must be relative, no spaces, no backslashes, no ..";
    if (map.cultivator.enabled)
    {
        if (!Game::isValidAssetPath(map.cultivator.modelPath))
            return "Invalid: cultivator model path must be relative and inside assets";
        if (!Game::isValidImplementWidth(map.cultivator.widthTiles))
            return "Invalid: cultivator width must be 1..15 tiles";
    }
    if (map.fieldWidth <= 0 || map.fieldHeight <= 0 || map.fieldWidth > 512 || map.fieldHeight > 512)
        return "Invalid: field size must be 1..512";
    if (!std::isfinite(map.tileSize) || map.tileSize <= 0.0f)
        return "Invalid: tile size must be positive";
    if (!spawnInsideMapField(map.tractorSpawn, map))
        return "Invalid: tractor spawn outside field";
    if (!spawnInsideMapField(map.combineSpawn, map))
        return "Invalid: combine spawn outside field";
    if (map.cultivator.enabled && !spawnInsideMapField(map.cultivator.transform, map))
        return "Invalid: cultivator spawn outside field";
    if (!Game::findToolProfile(map.startingVehicle, map.startingTool))
        return "Invalid: starting vehicle cannot use selected tool";
    if (map.startingHarvestedCount < 0)
        return "Invalid: harvested count cannot be negative";
    if (!Game::validateMapData(map))
        return "Invalid map data";
    return {};
}

COLORREF tileColor(Game::TileState state)
{
    if (state == Game::TileState::Worked)
        return RGB(112, 78, 48);
    if (state == Game::TileState::Seeded)
        return RGB(126, 138, 52);
    if (state == Game::TileState::Growing)
        return RGB(142, 164, 42);
    if (state == Game::TileState::Ready)
        return RGB(210, 170, 30);
    return RGB(58, 87, 48);
}

void syncInitialTilesForFieldSize(Game::MapData& map, int oldWidth, int oldHeight)
{
    const size_t newTileCount = static_cast<size_t>(std::max(0, map.fieldWidth)) *
        static_cast<size_t>(std::max(0, map.fieldHeight));
    if (newTileCount == 0)
    {
        map.initialTiles.clear();
        return;
    }

    std::vector<Game::TileState> newTiles(newTileCount, Game::TileState::Grass);
    const int copyWidth = std::min(oldWidth, map.fieldWidth);
    const int copyHeight = std::min(oldHeight, map.fieldHeight);
    if (!map.initialTiles.empty() && oldWidth > 0 && oldHeight > 0)
    {
        for (int z = 0; z < copyHeight; ++z)
        {
            for (int x = 0; x < copyWidth; ++x)
                newTiles[z * map.fieldWidth + x] = map.initialTiles[z * oldWidth + x];
        }
    }
    map.initialTiles = std::move(newTiles);
}

bool applyProperties()
{
    const int oldWidth = g_editor.map.fieldWidth;
    const int oldHeight = g_editor.map.fieldHeight;
    Game::MapData edited = g_editor.map;
    if (!readControlsIntoMap(edited))
        return false;
    if (edited.fieldWidth != oldWidth || edited.fieldHeight != oldHeight)
        syncInitialTilesForFieldSize(edited, oldWidth, oldHeight);

    const std::string message = validationMessage(edited);
    if (!message.empty())
    {
        setStatus(message);
        return false;
    }

    g_editor.map = edited;
    g_editor.dirty = true;
    fitViewportToMap();
    setStatus("Applied properties");
    InvalidateRect(g_editor.viewport, nullptr, FALSE);
    return true;
}

void newMap()
{
    g_editor.map = Game::makeDefaultMapData();
    g_editor.selection = Selection::None;
    g_editor.dirty = true;
    refreshControls();
    fitViewportToMap();
    setStatus("New default map");
}

void loadMap()
{
    Game::MapData loaded;
    if (!Game::loadMap(DefaultMapPath, loaded))
    {
        setStatus("Load failed");
        return;
    }
    g_editor.map = loaded;
    g_editor.selection = Selection::None;
    g_editor.dirty = false;
    refreshControls();
    fitViewportToMap();
    setStatus("Loaded assets/maps/default.farmap");
}

void saveMap()
{
    if (!applyProperties())
        return;
    const std::string message = validationMessage(g_editor.map);
    if (!message.empty())
    {
        setStatus(message);
        return;
    }
    if (!Game::saveMap(DefaultMapPath, g_editor.map))
    {
        setStatus("Save failed");
        return;
    }
    g_editor.dirty = false;
    setStatus("Saved assets/maps/default.farmap");
}

POINT worldToScreen(HWND viewport, const Engine::Vec3& world)
{
    RECT rect{};
    GetClientRect(viewport, &rect);
    const int width = std::max(1, static_cast<int>(rect.right - rect.left));
    const int height = std::max(1, static_cast<int>(rect.bottom - rect.top));
    POINT point{};
    point.x = static_cast<LONG>(width * 0.5f + g_editor.panX + world.x * g_editor.zoom);
    point.y = static_cast<LONG>(height * 0.5f + g_editor.panY + world.z * g_editor.zoom);
    return point;
}

Engine::Vec3 screenToWorld(HWND viewport, int x, int y)
{
    RECT rect{};
    GetClientRect(viewport, &rect);
    const int width = std::max(1, static_cast<int>(rect.right - rect.left));
    const int height = std::max(1, static_cast<int>(rect.bottom - rect.top));
    return {
        (static_cast<float>(x) - width * 0.5f - g_editor.panX) / g_editor.zoom,
        0.0f,
        (static_cast<float>(y) - height * 0.5f - g_editor.panY) / g_editor.zoom
    };
}

bool screenToTile(HWND viewport, int x, int y, int& tileX, int& tileZ)
{
    const Engine::Vec3 world = screenToWorld(viewport, x, y);
    const float fieldWorldWidth = static_cast<float>(g_editor.map.fieldWidth) * g_editor.map.tileSize;
    const float fieldWorldHeight = static_cast<float>(g_editor.map.fieldHeight) * g_editor.map.tileSize;
    const float localX = world.x + fieldWorldWidth * 0.5f;
    const float localZ = world.z + fieldWorldHeight * 0.5f;
    if (localX < 0.0f || localZ < 0.0f || localX >= fieldWorldWidth || localZ >= fieldWorldHeight)
        return false;

    tileX = static_cast<int>(localX / g_editor.map.tileSize);
    tileZ = static_cast<int>(localZ / g_editor.map.tileSize);
    return true;
}

void drawMarker(HDC dc, POINT point, COLORREF color, bool selected)
{
    HBRUSH brush = CreateSolidBrush(color);
    HBRUSH oldBrush = static_cast<HBRUSH>(SelectObject(dc, brush));
    HPEN pen = CreatePen(PS_SOLID, selected ? 3 : 1, selected ? RGB(255, 255, 255) : RGB(20, 20, 20));
    HPEN oldPen = static_cast<HPEN>(SelectObject(dc, pen));
    Ellipse(dc, point.x - 7, point.y - 7, point.x + 7, point.y + 7);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
    DeleteObject(pen);
    DeleteObject(brush);
}

void paintViewportContents(HWND hwnd, HDC dc)
{
    RECT rect{};
    GetClientRect(hwnd, &rect);
    HRGN clipRegion = CreateRectRgn(rect.left, rect.top, rect.right, rect.bottom);
    SelectClipRgn(dc, clipRegion);

    HBRUSH background = CreateSolidBrush(RGB(34, 36, 38));
    FillRect(dc, &rect, background);
    DeleteObject(background);

    const float fieldWidth = static_cast<float>(g_editor.map.fieldWidth) * g_editor.map.tileSize;
    const float fieldHeight = static_cast<float>(g_editor.map.fieldHeight) * g_editor.map.tileSize;
    const POINT fieldMin = worldToScreen(hwnd, { -fieldWidth * 0.5f, 0.0f, -fieldHeight * 0.5f });
    const POINT fieldMax = worldToScreen(hwnd, { fieldWidth * 0.5f, 0.0f, fieldHeight * 0.5f });

    RECT fieldRect{
        std::min(fieldMin.x, fieldMax.x),
        std::min(fieldMin.y, fieldMax.y),
        std::max(fieldMin.x, fieldMax.x),
        std::max(fieldMin.y, fieldMax.y)
    };
    HBRUSH fieldBrush = CreateSolidBrush(RGB(58, 87, 48));
    FillRect(dc, &fieldRect, fieldBrush);
    DeleteObject(fieldBrush);

    if (!g_editor.map.initialTiles.empty())
    {
        for (int z = 0; z < g_editor.map.fieldHeight; ++z)
        {
            for (int x = 0; x < g_editor.map.fieldWidth; ++x)
            {
                const Game::TileState state = tileAt(x, z);
                if (state == Game::TileState::Grass)
                    continue;

                const float worldX0 = -fieldWidth * 0.5f + static_cast<float>(x) * g_editor.map.tileSize;
                const float worldZ0 = -fieldHeight * 0.5f + static_cast<float>(z) * g_editor.map.tileSize;
                const POINT tileMin = worldToScreen(hwnd, { worldX0, 0.0f, worldZ0 });
                const POINT tileMax = worldToScreen(hwnd, { worldX0 + g_editor.map.tileSize, 0.0f, worldZ0 + g_editor.map.tileSize });
                RECT tileRect{
                    std::min(tileMin.x, tileMax.x),
                    std::min(tileMin.y, tileMax.y),
                    std::max(tileMin.x, tileMax.x),
                    std::max(tileMin.y, tileMax.y)
                };
                HBRUSH tileBrush = CreateSolidBrush(tileColor(state));
                FillRect(dc, &tileRect, tileBrush);
                DeleteObject(tileBrush);
            }
        }
    }

    HPEN gridPen = CreatePen(PS_SOLID, 1, RGB(95, 120, 88));
    HPEN oldPen = static_cast<HPEN>(SelectObject(dc, gridPen));
    for (int x = 0; x <= g_editor.map.fieldWidth; ++x)
    {
        const float worldX = -fieldWidth * 0.5f + static_cast<float>(x) * g_editor.map.tileSize;
        const POINT a = worldToScreen(hwnd, { worldX, 0.0f, -fieldHeight * 0.5f });
        const POINT b = worldToScreen(hwnd, { worldX, 0.0f, fieldHeight * 0.5f });
        MoveToEx(dc, a.x, a.y, nullptr);
        LineTo(dc, b.x, b.y);
    }
    for (int z = 0; z <= g_editor.map.fieldHeight; ++z)
    {
        const float worldZ = -fieldHeight * 0.5f + static_cast<float>(z) * g_editor.map.tileSize;
        const POINT a = worldToScreen(hwnd, { -fieldWidth * 0.5f, 0.0f, worldZ });
        const POINT b = worldToScreen(hwnd, { fieldWidth * 0.5f, 0.0f, worldZ });
        MoveToEx(dc, a.x, a.y, nullptr);
        LineTo(dc, b.x, b.y);
    }
    SelectObject(dc, oldPen);
    DeleteObject(gridPen);

    HPEN borderPen = CreatePen(PS_SOLID, 2, RGB(230, 230, 230));
    oldPen = static_cast<HPEN>(SelectObject(dc, borderPen));
    SelectObject(dc, GetStockObject(NULL_BRUSH));
    Rectangle(dc, fieldRect.left, fieldRect.top, fieldRect.right, fieldRect.bottom);
    SelectObject(dc, oldPen);
    DeleteObject(borderPen);

    const POINT tractor = worldToScreen(hwnd, g_editor.map.tractorSpawn.position);
    const POINT combine = worldToScreen(hwnd, g_editor.map.combineSpawn.position);
    drawMarker(dc, tractor, RGB(80, 170, 255), g_editor.selection == Selection::Tractor);
    drawMarker(dc, combine, RGB(255, 180, 70), g_editor.selection == Selection::Combine);
    POINT cultivator{};
    if (g_editor.map.cultivator.enabled)
    {
        cultivator = worldToScreen(hwnd, g_editor.map.cultivator.transform.position);
        drawMarker(dc, cultivator, RGB(110, 210, 145), g_editor.selection == Selection::Cultivator);
    }
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(230, 230, 230));
    TextOutA(dc, tractor.x + 10, tractor.y - 10, "Tractor", lstrlenA("Tractor"));
    TextOutA(dc, combine.x + 10, combine.y - 10, "Combine", lstrlenA("Combine"));
    if (g_editor.map.cultivator.enabled)
        TextOutA(dc, cultivator.x + 10, cultivator.y - 10, "Cultivator", lstrlenA("Cultivator"));
    RECT helpRect{ 8, 8, 530, 28 };
    HBRUSH helpBrush = CreateSolidBrush(RGB(34, 36, 38));
    FillRect(dc, &helpRect, helpBrush);
    DeleteObject(helpBrush);
    const char* helpText = "Left click: select/move | Middle drag: pan | Right click: menu | Wheel: zoom";
    TextOutA(dc, 12, 10, helpText, lstrlenA(helpText));
    SelectClipRgn(dc, nullptr);
    DeleteObject(clipRegion);
}

void paintViewport(HWND hwnd)
{
    PAINTSTRUCT ps{};
    HDC windowDc = BeginPaint(hwnd, &ps);
    RECT rect{};
    GetClientRect(hwnd, &rect);
    const int width = std::max(1, static_cast<int>(rect.right - rect.left));
    const int height = std::max(1, static_cast<int>(rect.bottom - rect.top));

    HDC memoryDc = CreateCompatibleDC(windowDc);
    HBITMAP bitmap = CreateCompatibleBitmap(windowDc, width, height);
    HBITMAP oldBitmap = static_cast<HBITMAP>(SelectObject(memoryDc, bitmap));
    paintViewportContents(hwnd, memoryDc);
    BitBlt(windowDc, 0, 0, width, height, memoryDc, 0, 0, SRCCOPY);
    SelectObject(memoryDc, oldBitmap);
    DeleteObject(bitmap);
    DeleteDC(memoryDc);
    EndPaint(hwnd, &ps);
}

void moveSelectedSpawn(HWND viewport, int x, int y)
{
    if (g_editor.tool == EditorTool::Paint)
    {
        int tileX = 0;
        int tileZ = 0;
        if (screenToTile(viewport, x, y, tileX, tileZ))
        {
            if (setTileAt(tileX, tileZ, g_editor.brushState))
            {
                setStatus("Painted tile");
                InvalidateRect(viewport, nullptr, FALSE);
            }
        }
        return;
    }

    Engine::Vec3 world = screenToWorld(viewport, x, y);
    if (g_editor.tool == EditorTool::PlaceTractor)
        g_editor.selection = Selection::Tractor;
    else if (g_editor.tool == EditorTool::PlaceCombine)
        g_editor.selection = Selection::Combine;

    if (g_editor.selection == Selection::Tractor)
    {
        g_editor.map.tractorSpawn.position.x = world.x;
        g_editor.map.tractorSpawn.position.z = world.z;
        g_editor.dirty = true;
    }
    else if (g_editor.selection == Selection::Combine)
    {
        g_editor.map.combineSpawn.position.x = world.x;
        g_editor.map.combineSpawn.position.z = world.z;
        g_editor.dirty = true;
    }
    else if (g_editor.selection == Selection::Cultivator && g_editor.map.cultivator.enabled)
    {
        g_editor.map.cultivator.transform.position.x = world.x;
        g_editor.map.cultivator.transform.position.z = world.z;
        g_editor.map.cultivator.attachedToTractor = false;
        g_editor.dirty = true;
    }
    InvalidateRect(viewport, nullptr, FALSE);
}

LRESULT CALLBACK viewportProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        paintViewport(hwnd);
        return 0;
    case WM_LBUTTONDOWN:
    {
        SetFocus(hwnd);
        const int x = GET_X_LPARAM(lParam);
        const int y = GET_Y_LPARAM(lParam);
        const POINT tractor = worldToScreen(hwnd, g_editor.map.tractorSpawn.position);
        const POINT combine = worldToScreen(hwnd, g_editor.map.combineSpawn.position);
        const POINT cultivator = worldToScreen(hwnd, g_editor.map.cultivator.transform.position);
        const float tractorDistance = std::hypot(static_cast<float>(x - tractor.x), static_cast<float>(y - tractor.y));
        const float combineDistance = std::hypot(static_cast<float>(x - combine.x), static_cast<float>(y - combine.y));
        const float cultivatorDistance = std::hypot(static_cast<float>(x - cultivator.x), static_cast<float>(y - cultivator.y));

        if (g_editor.tool == EditorTool::Select && tractorDistance <= 12.0f)
            g_editor.selection = Selection::Tractor;
        else if (g_editor.tool == EditorTool::Select && combineDistance <= 12.0f)
            g_editor.selection = Selection::Combine;
        else if (g_editor.tool == EditorTool::Select && g_editor.map.cultivator.enabled && cultivatorDistance <= 12.0f)
            g_editor.selection = Selection::Cultivator;
        else
            moveSelectedSpawn(hwnd, x, y);

        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_MBUTTONDOWN:
        g_editor.draggingPan = true;
        g_editor.lastMouse = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        SetCapture(hwnd);
        return 0;
    case WM_MBUTTONUP:
        g_editor.draggingPan = false;
        ReleaseCapture();
        return 0;
    case WM_RBUTTONDOWN:
        showViewportContextMenu(hwnd, GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
        return 0;
    case WM_MOUSEMOVE:
        if (g_editor.draggingPan)
        {
            POINT mouse{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            g_editor.panX += static_cast<float>(mouse.x - g_editor.lastMouse.x);
            g_editor.panY += static_cast<float>(mouse.y - g_editor.lastMouse.y);
            clampViewportPan();
            g_editor.lastMouse = mouse;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        else if ((wParam & MK_LBUTTON) && g_editor.tool == EditorTool::Paint)
        {
            moveSelectedSpawn(hwnd, GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
        }
        return 0;
    case WM_MOUSEWHEEL:
    {
        const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
        g_editor.zoom = std::clamp(g_editor.zoom + static_cast<float>(delta) / WHEEL_DELTA * 1.25f, 2.0f, 48.0f);
        clampViewportPan();
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    default:
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }

    return DefWindowProcW(hwnd, message, wParam, lParam);
}

HWND makeControl(HWND parent, const wchar_t* cls, const wchar_t* text, DWORD style, int id, int x, int y, int w, int h)
{
    return CreateWindowExW(
        0,
        cls,
        text,
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | style,
        x,
        y,
        w,
        h,
        parent,
        reinterpret_cast<HMENU>(id),
        GetModuleHandleW(nullptr),
        nullptr);
}

void makeLabel(HWND parent, const wchar_t* text, int x, int y)
{
    makeControl(parent, L"STATIC", text, 0, 0, x, y, 110, 20);
}

void makeSmallLabel(HWND parent, const wchar_t* text, int x, int y)
{
    makeControl(parent, L"STATIC", text, 0, 0, x, y, 48, 20);
}

void makeEdit(HWND parent, int id, int x, int y)
{
    HWND edit = makeControl(parent, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, id, x, y, 150, 22);
    WNDPROC previousProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(edit, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(applyOnEnterProc)));
    if (!g_originalEditProc)
        g_originalEditProc = previousProc;
}

void subclassCombo(HWND combo)
{
    WNDPROC previousProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(combo, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(applyOnEnterProc)));
    if (!g_originalComboProc)
        g_originalComboProc = previousProc;
}

void layoutControls(HWND hwnd)
{
    RECT rect{};
    GetClientRect(hwnd, &rect);
    const int clientWidth = std::max(1, static_cast<int>(rect.right - rect.left));
    const int clientHeight = std::max(1, static_cast<int>(rect.bottom - rect.top));
    const int viewportX = std::min(PanelWidth, clientWidth);
    const int viewportWidth = std::max(1, clientWidth - viewportX);
    const int viewportHeight = std::max(1, clientHeight - StatusHeight);

    MoveWindow(g_editor.viewport, viewportX, 0, viewportWidth, viewportHeight, TRUE);
    MoveWindow(g_editor.statusText, 0, viewportHeight, clientWidth, StatusHeight, TRUE);
    clampViewportPan();
    InvalidateRect(hwnd, nullptr, FALSE);
    if (g_editor.viewport)
        InvalidateRect(g_editor.viewport, nullptr, FALSE);
}

void createControls(HWND hwnd)
{
    int y = 12;
    makeControl(hwnd, L"BUTTON", L"New", 0, IdNew, 12, y, 70, 26);
    makeControl(hwnd, L"BUTTON", L"Load", 0, IdLoad, 88, y, 70, 26);
    makeControl(hwnd, L"BUTTON", L"Save", 0, IdSave, 164, y, 70, 26);
    y += 38;

    makeControl(hwnd, L"BUTTON", L"Select", BS_AUTORADIOBUTTON | WS_GROUP, IdSelect, 12, y, 85, 22);
    makeControl(hwnd, L"BUTTON", L"Tractor", BS_AUTORADIOBUTTON, IdPlaceTractor, 100, y, 90, 22);
    makeControl(hwnd, L"BUTTON", L"Combine", BS_AUTORADIOBUTTON, IdPlaceCombine, 195, y, 95, 22);
    SendMessageW(item(IdSelect), BM_SETCHECK, BST_CHECKED, 0);
    y += 36;

    makeControl(hwnd, L"BUTTON", L"Grass", 0, IdPaintGrass, 12, y, 72, 24);
    makeControl(hwnd, L"BUTTON", L"Worked", 0, IdPaintWorked, 90, y, 72, 24);
    makeControl(hwnd, L"BUTTON", L"Seeded", 0, IdPaintSeeded, 168, y, 72, 24);
    y += 28;
    makeControl(hwnd, L"BUTTON", L"Growing", 0, IdPaintGrowing, 12, y, 88, 24);
    makeControl(hwnd, L"BUTTON", L"Ready", 0, IdPaintReady, 106, y, 72, 24);
    y += 34;

    makeLabel(hwnd, L"Name", 12, y);
    makeEdit(hwnd, IdName, 130, y);
    y += 30;
    makeLabel(hwnd, L"Field Width", 12, y);
    makeEdit(hwnd, IdFieldWidth, 130, y);
    y += 26;
    makeLabel(hwnd, L"Field Height", 12, y);
    makeEdit(hwnd, IdFieldHeight, 130, y);
    y += 26;
    makeLabel(hwnd, L"Tile Size", 12, y);
    makeEdit(hwnd, IdTileSize, 130, y);
    y += 38;

    makeLabel(hwnd, L"Start Vehicle", 12, y);
    HWND vehicleCombo = makeControl(hwnd, L"COMBOBOX", L"", CBS_DROPDOWNLIST, IdStartingVehicle, 130, y, 150, 120);
    subclassCombo(vehicleCombo);
    SendMessageW(vehicleCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Tractor"));
    SendMessageW(vehicleCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Combine"));
    y += 30;
    makeLabel(hwnd, L"Start Tool", 12, y);
    HWND toolCombo = makeControl(hwnd, L"COMBOBOX", L"", CBS_DROPDOWNLIST, IdStartingTool, 130, y, 150, 120);
    subclassCombo(toolCombo);
    SendMessageW(toolCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Work"));
    SendMessageW(toolCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Seed"));
    SendMessageW(toolCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Harvest"));
    y += 30;
    makeLabel(hwnd, L"Wheat Harvested", 12, y);
    makeEdit(hwnd, IdHarvested, 130, y);
    y += 38;

    makeControl(hwnd, L"BUTTON", L"Apply Properties", 0, IdApply, 12, y, 140, 28);

    WNDCLASSW viewportClass{};
    viewportClass.style = CS_HREDRAW | CS_VREDRAW;
    viewportClass.lpfnWndProc = viewportProc;
    viewportClass.hInstance = GetModuleHandleW(nullptr);
    viewportClass.hCursor = LoadCursor(nullptr, IDC_CROSS);
    viewportClass.lpszClassName = L"FarmingSimLevelViewport";
    viewportClass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    RegisterClassW(&viewportClass);

    g_editor.viewport = CreateWindowExW(
        WS_EX_CLIENTEDGE,
        viewportClass.lpszClassName,
        L"",
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
        PanelWidth,
        0,
        100,
        100,
        hwnd,
        reinterpret_cast<HMENU>(IdViewport),
        GetModuleHandleW(nullptr),
        nullptr);
    g_editor.statusText = makeControl(hwnd, L"STATIC", L"Ready", SS_SUNKEN, IdStatus, 0, 0, 100, StatusHeight);
    refreshControls();
    layoutControls(hwnd);
    fitViewportToMap();
}

void updateToolRadio()
{
    SendMessageW(item(IdSelect), BM_SETCHECK, g_editor.tool == EditorTool::Select ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(item(IdPlaceTractor), BM_SETCHECK, g_editor.tool == EditorTool::PlaceTractor ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(item(IdPlaceCombine), BM_SETCHECK, g_editor.tool == EditorTool::PlaceCombine ? BST_CHECKED : BST_UNCHECKED, 0);
}

void showViewportContextMenu(HWND hwnd, int x, int y)
{
    g_editor.contextWorld = screenToWorld(hwnd, x, y);
    POINT screenPoint{ x, y };
    ClientToScreen(hwnd, &screenPoint);

    const POINT tractor = worldToScreen(hwnd, g_editor.map.tractorSpawn.position);
    const POINT combine = worldToScreen(hwnd, g_editor.map.combineSpawn.position);
    const POINT cultivator = worldToScreen(hwnd, g_editor.map.cultivator.transform.position);
    const float tractorDistance = std::hypot(static_cast<float>(x - tractor.x), static_cast<float>(y - tractor.y));
    const float combineDistance = std::hypot(static_cast<float>(x - combine.x), static_cast<float>(y - combine.y));
    const float cultivatorDistance = std::hypot(static_cast<float>(x - cultivator.x), static_cast<float>(y - cultivator.y));

    HMENU menu = CreatePopupMenu();
    if (tractorDistance <= 12.0f)
        AppendMenuW(menu, MF_STRING, IdContextEditTractor, L"Edit Tractor Spawn");
    if (combineDistance <= 12.0f)
        AppendMenuW(menu, MF_STRING, IdContextEditCombine, L"Edit Combine Spawn");
    if (g_editor.map.cultivator.enabled && cultivatorDistance <= 12.0f)
        AppendMenuW(menu, MF_STRING, IdContextEditCultivator, L"Edit Cultivator");
    if (tractorDistance <= 12.0f || combineDistance <= 12.0f || (g_editor.map.cultivator.enabled && cultivatorDistance <= 12.0f))
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

    HMENU toolMenu = CreatePopupMenu();
    AppendMenuW(toolMenu, MF_STRING, IdContextSpawnCultivator, L"Cultivator");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(toolMenu), L"Tool");

    HMENU brushMenu = CreatePopupMenu();
    AppendMenuW(brushMenu, MF_STRING, IdPaintGrass, L"Grass");
    AppendMenuW(brushMenu, MF_STRING, IdPaintWorked, L"Worked");
    AppendMenuW(brushMenu, MF_STRING, IdPaintSeeded, L"Seeded Wheat");
    AppendMenuW(brushMenu, MF_STRING, IdPaintGrowing, L"Growing Wheat");
    AppendMenuW(brushMenu, MF_STRING, IdPaintReady, L"Ready Wheat");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(brushMenu), L"Brush");

    SetForegroundWindow(g_editor.mainWindow);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, screenPoint.x, screenPoint.y, 0, g_editor.mainWindow, nullptr);
    DestroyMenu(menu);
}

Engine::Transform& selectedObjectTransform()
{
    if (g_editor.objectWindowSelection == Selection::Cultivator)
        return g_editor.map.cultivator.transform;
    if (g_editor.objectWindowSelection == Selection::Combine)
        return g_editor.map.combineSpawn;
    return g_editor.map.tractorSpawn;
}

std::string& selectedObjectModelPath()
{
    if (g_editor.objectWindowSelection == Selection::Cultivator)
        return g_editor.map.cultivator.modelPath;
    if (g_editor.objectWindowSelection == Selection::Combine)
        return g_editor.map.combineModelPath;
    return g_editor.map.tractorModelPath;
}

void browseObjectModel()
{
    char selectedPath[MAX_PATH]{};
    OPENFILENAMEA openFile{};
    openFile.lStructSize = sizeof(openFile);
    openFile.hwndOwner = g_editor.objectWindow ? g_editor.objectWindow : g_editor.mainWindow;
    openFile.lpstrFilter = "GLB Models (*.glb)\0*.glb\0All Files (*.*)\0*.*\0";
    openFile.lpstrFile = selectedPath;
    openFile.nMaxFile = static_cast<DWORD>(sizeof(selectedPath));
    openFile.lpstrInitialDir = "assets";
    openFile.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

    if (!GetOpenFileNameA(&openFile))
        return;

    const std::string modelPath = modelPathFromSelectedFile(selectedPath);
    if (modelPath.empty() || !Game::isValidAssetPath(modelPath))
    {
        setStatus("Choose a GLB inside the project assets folder");
        return;
    }

    setEditText(g_editor.objectModel, modelPath.c_str());
    setStatus("Selected model: " + modelPath);
}

void refreshObjectWindow()
{
    if (!g_editor.objectX || !g_editor.objectY || !g_editor.objectZ || !g_editor.objectYaw)
        return;

    Engine::Transform& transform = selectedObjectTransform();
    setEditFloat(g_editor.objectX, transform.position.x);
    setEditFloat(g_editor.objectY, transform.position.y);
    setEditFloat(g_editor.objectZ, transform.position.z);
    setEditFloat(g_editor.objectYaw, radiansToDegrees(transform.rotation.y));
    if (g_editor.objectModel)
        setEditText(g_editor.objectModel, selectedObjectModelPath().c_str());
    if (g_editor.objectWidth)
    {
        if (g_editor.objectWindowSelection == Selection::Cultivator)
        {
            setEditInt(g_editor.objectWidth, g_editor.map.cultivator.widthTiles);
            EnableWindow(g_editor.objectWidth, TRUE);
        }
        else
        {
            setEditText(g_editor.objectWidth, "");
            EnableWindow(g_editor.objectWidth, FALSE);
        }
    }
}

void applyObjectWindow()
{
    if (!g_editor.objectWindow)
        return;

    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float yaw = 0.0f;
    if (!readFloat(g_editor.objectX, x) || !readFloat(g_editor.objectY, y) ||
        !readFloat(g_editor.objectZ, z) || !readFloat(g_editor.objectYaw, yaw))
    {
        setStatus("Invalid object transform");
        return;
    }
    const std::string modelPath = getEditText(g_editor.objectModel);
    if (!Game::isValidAssetPath(modelPath))
    {
        setStatus("Invalid model path");
        return;
    }
    int widthTiles = 0;
    if (g_editor.objectWindowSelection == Selection::Cultivator)
    {
        if (!readInt(g_editor.objectWidth, widthTiles) || !Game::isValidImplementWidth(widthTiles))
        {
            setStatus("Invalid cultivator width");
            return;
        }
    }

    Engine::Transform& transform = selectedObjectTransform();
    transform.position = { x, y, z };
    transform.rotation = {};
    transform.rotation.y = degreesToRadians(yaw);
    transform.scale = { 1.0f, 1.0f, 1.0f };
    selectedObjectModelPath() = modelPath.empty() ? "builtin" : modelPath;
    if (g_editor.objectWindowSelection == Selection::Cultivator)
    {
        g_editor.map.cultivator.enabled = true;
        g_editor.map.cultivator.widthTiles = widthTiles;
        g_editor.map.cultivator.attachedToTractor = false;
    }
    g_editor.dirty = true;
    refreshControls();
    if (g_editor.objectWindowSelection == Selection::Cultivator)
        setStatus("Updated cultivator");
    else
        setStatus(g_editor.objectWindowSelection == Selection::Combine ? "Updated combine spawn" : "Updated tractor spawn");
    InvalidateRect(g_editor.viewport, nullptr, FALSE);
}

LRESULT CALLBACK objectWindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_CREATE:
        g_editor.objectWindow = hwnd;
        makeSmallLabel(hwnd, L"X", 14, 16);
        g_editor.objectX = makeControl(hwnd, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, IdObjectX, 72, 12, 130, 22);
        makeSmallLabel(hwnd, L"Y", 14, 46);
        g_editor.objectY = makeControl(hwnd, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, IdObjectY, 72, 42, 130, 22);
        makeSmallLabel(hwnd, L"Z", 14, 76);
        g_editor.objectZ = makeControl(hwnd, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, IdObjectZ, 72, 72, 130, 22);
        makeSmallLabel(hwnd, L"Yaw", 14, 106);
        g_editor.objectYaw = makeControl(hwnd, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, IdObjectYaw, 72, 102, 130, 22);
        makeSmallLabel(hwnd, L"Model", 14, 136);
        g_editor.objectModel = makeControl(hwnd, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, IdObjectModel, 72, 132, 220, 22);
        makeControl(hwnd, L"BUTTON", L"Browse...", 0, IdObjectBrowseModel, 300, 131, 90, 24);
        makeControl(hwnd, L"STATIC", L"Width Tiles", 0, 0, 14, 166, 70, 20);
        g_editor.objectWidth = makeControl(hwnd, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, IdObjectWidth, 72, 162, 90, 22);
        makeControl(hwnd, L"BUTTON", L"Apply", 0, IdObjectApply, 72, 202, 80, 26);
        refreshObjectWindow();
        return 0;
    case WM_COMMAND:
        if (LOWORD(wParam) == IdObjectBrowseModel)
        {
            browseObjectModel();
            return 0;
        }
        if (LOWORD(wParam) == IdObjectApply)
        {
            applyObjectWindow();
            return 0;
        }
        return 0;
    case WM_KEYDOWN:
        if (wParam == VK_RETURN)
        {
            applyObjectWindow();
            return 0;
        }
        break;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        g_editor.objectWindow = nullptr;
        g_editor.objectX = nullptr;
        g_editor.objectY = nullptr;
        g_editor.objectZ = nullptr;
        g_editor.objectYaw = nullptr;
        g_editor.objectModel = nullptr;
        g_editor.objectWidth = nullptr;
        return 0;
    default:
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

void showObjectWindow(Selection selection)
{
    g_editor.objectWindowSelection = selection;

    WNDCLASSW objectClass{};
    objectClass.lpfnWndProc = objectWindowProc;
    objectClass.hInstance = GetModuleHandleW(nullptr);
    objectClass.hCursor = LoadCursor(nullptr, IDC_ARROW);
    objectClass.lpszClassName = L"FarmingSimObjectProperties";
    objectClass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    RegisterClassW(&objectClass);

    if (!g_editor.objectWindow)
    {
        const wchar_t* title = L"Tractor Spawn";
        if (selection == Selection::Combine)
            title = L"Combine Spawn";
        else if (selection == Selection::Cultivator)
            title = L"Cultivator";
        g_editor.objectWindow = CreateWindowExW(
            WS_EX_TOOLWINDOW,
            objectClass.lpszClassName,
            title,
            WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
            CW_USEDEFAULT,
            CW_USEDEFAULT,
            430,
            310,
            g_editor.mainWindow,
            nullptr,
            GetModuleHandleW(nullptr),
            nullptr);
    }
    else
    {
        const wchar_t* title = L"Tractor Spawn";
        if (selection == Selection::Combine)
            title = L"Combine Spawn";
        else if (selection == Selection::Cultivator)
            title = L"Cultivator";
        SetWindowTextW(g_editor.objectWindow, title);
        refreshObjectWindow();
        ShowWindow(g_editor.objectWindow, SW_SHOWNORMAL);
        SetForegroundWindow(g_editor.objectWindow);
    }
}

LRESULT CALLBACK mainProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_CREATE:
        g_editor.mainWindow = hwnd;
        createControls(hwnd);
        return 0;
    case WM_ERASEBKGND:
    {
        HDC dc = reinterpret_cast<HDC>(wParam);
        RECT rect{};
        GetClientRect(hwnd, &rect);
        HBRUSH brush = CreateSolidBrush(GetSysColor(COLOR_BTNFACE));
        FillRect(dc, &rect, brush);
        DeleteObject(brush);
        return 1;
    }
    case WM_SIZE:
        layoutControls(hwnd);
        return 0;
    case WM_KEYDOWN:
        if (wParam == 'S' && (GetKeyState(VK_CONTROL) & 0x8000))
        {
            saveMap();
            return 0;
        }
        break;
    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IdNew:
            newMap();
            break;
        case IdLoad:
            loadMap();
            break;
        case IdSave:
            saveMap();
            break;
        case IdApply:
            applyProperties();
            break;
        case IdSelect:
            g_editor.tool = EditorTool::Select;
            updateToolRadio();
            break;
        case IdPlaceTractor:
            g_editor.tool = EditorTool::PlaceTractor;
            updateToolRadio();
            break;
        case IdPlaceCombine:
            g_editor.tool = EditorTool::PlaceCombine;
            updateToolRadio();
            break;
        case IdContextEditTractor:
            g_editor.selection = Selection::Tractor;
            showObjectWindow(Selection::Tractor);
            InvalidateRect(g_editor.viewport, nullptr, FALSE);
            break;
        case IdContextEditCombine:
            g_editor.selection = Selection::Combine;
            showObjectWindow(Selection::Combine);
            InvalidateRect(g_editor.viewport, nullptr, FALSE);
            break;
        case IdContextEditCultivator:
            g_editor.selection = Selection::Cultivator;
            showObjectWindow(Selection::Cultivator);
            InvalidateRect(g_editor.viewport, nullptr, FALSE);
            break;
        case IdContextSpawnCultivator:
            g_editor.map.cultivator.enabled = true;
            g_editor.map.cultivator.transform.position = g_editor.contextWorld;
            g_editor.map.cultivator.transform.rotation = {};
            g_editor.map.cultivator.transform.scale = { 1.0f, 1.0f, 1.0f };
            g_editor.map.cultivator.modelPath = "assets/cultivator.glb";
            g_editor.map.cultivator.widthTiles = 3;
            g_editor.map.cultivator.attachedToTractor = false;
            g_editor.selection = Selection::Cultivator;
            g_editor.dirty = true;
            showObjectWindow(Selection::Cultivator);
            setStatus("Placed cultivator");
            InvalidateRect(g_editor.viewport, nullptr, FALSE);
            break;
        case IdPaintGrass:
            g_editor.tool = EditorTool::Paint;
            g_editor.brushState = Game::TileState::Grass;
            updateToolRadio();
            setStatus("Brush: Grass");
            break;
        case IdPaintWorked:
            g_editor.tool = EditorTool::Paint;
            g_editor.brushState = Game::TileState::Worked;
            updateToolRadio();
            setStatus("Brush: Worked");
            break;
        case IdPaintSeeded:
            g_editor.tool = EditorTool::Paint;
            g_editor.brushState = Game::TileState::Seeded;
            updateToolRadio();
            setStatus("Brush: Seeded");
            break;
        case IdPaintGrowing:
            g_editor.tool = EditorTool::Paint;
            g_editor.brushState = Game::TileState::Growing;
            updateToolRadio();
            setStatus("Brush: Growing");
            break;
        case IdPaintReady:
            g_editor.tool = EditorTool::Paint;
            g_editor.brushState = Game::TileState::Ready;
            updateToolRadio();
            setStatus("Brush: Ready");
            break;
        default:
            if (HIWORD(wParam) == EN_CHANGE || HIWORD(wParam) == CBN_SELCHANGE)
                g_editor.dirty = true;
            break;
        }
        return 0;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }

    return DefWindowProcW(hwnd, message, wParam, lParam);
}

int run(HINSTANCE instance)
{
    WNDCLASSW windowClass{};
    windowClass.lpfnWndProc = mainProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursor(nullptr, IDC_ARROW);
    windowClass.lpszClassName = L"FarmingSimNativeLevelEditor";
    windowClass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    if (!RegisterClassW(&windowClass))
        throw std::runtime_error("Failed to register level editor window class.");

    try
    {
        Game::MapData loaded;
        if (Game::loadMap(DefaultMapPath, loaded))
            g_editor.map = loaded;
        else
            g_editor.status = "Map load failed; using default map";
    }
    catch (const std::exception&)
    {
        g_editor.status = "Map load failed; using default map";
    }

    RECT rect{ 0, 0, WindowWidth, WindowHeight };
    AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);
    const int windowWidth = rect.right - rect.left;
    const int windowHeight = rect.bottom - rect.top;
    const int windowX = std::max(0, (GetSystemMetrics(SM_CXSCREEN) - windowWidth) / 2);
    const int windowY = std::max(0, (GetSystemMetrics(SM_CYSCREEN) - windowHeight) / 2);
    HWND window = CreateWindowExW(
        0,
        windowClass.lpszClassName,
        L"FarmingSim LevelEditor",
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN | WS_CLIPSIBLINGS | WS_VISIBLE,
        windowX,
        windowY,
        windowWidth,
        windowHeight,
        nullptr,
        nullptr,
        instance,
        nullptr);

    if (!window)
        throw std::runtime_error("Failed to create level editor window.");

    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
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
        MessageBoxA(nullptr, error.what(), "LevelEditor", MB_ICONERROR | MB_OK);
        return 1;
    }
}
