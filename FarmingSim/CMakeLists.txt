cmake_minimum_required(VERSION 3.20)

project(FarmingSim LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(FarmingSim
    src/main.cpp
    src/engine/AssetPath.cpp
    src/engine/Camera.cpp
    src/engine/GltfLoader.cpp
    src/engine/Math.cpp
    src/engine/Model.cpp
    src/engine/PlatformWindow.cpp
    src/engine/Renderer.cpp
    src/engine/Time.cpp
    src/engine/UiRenderer.cpp
    src/game/Field.cpp
    src/game/Implement.cpp
    src/game/Map.cpp
    src/game/SaveGame.cpp
    src/game/Tool.cpp
    src/game/VehicleModelAssets.cpp
    src/glad.c
)

add_executable(LevelEditor
    src/editor/LevelEditorMain.cpp
    src/game/Map.cpp
    src/game/Tool.cpp
)

target_include_directories(FarmingSim PRIVATE
    src
    include
    cgltf-1.15
)

target_include_directories(LevelEditor PRIVATE
    src
    include
)

target_link_libraries(FarmingSim PRIVATE
    opengl32
    gdi32
    user32
    dwmapi
)

target_link_libraries(LevelEditor PRIVATE
    gdi32
    user32
    comdlg32
)

add_custom_command(TARGET FarmingSim POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_SOURCE_DIR}/assets
            $<TARGET_FILE_DIR:FarmingSim>/assets
)

add_custom_command(TARGET LevelEditor POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_SOURCE_DIR}/assets
            $<TARGET_FILE_DIR:LevelEditor>/assets
)

if (MINGW)
    target_link_options(FarmingSim PRIVATE -municode)
    target_link_options(LevelEditor PRIVATE -municode)
endif()
