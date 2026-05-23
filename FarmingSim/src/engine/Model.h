#pragma once

#include <cfloat>
#include <cstdint>
#include <vector>

#include <glad/glad.h>

#include "Math.h"
#include "Transform.h"

namespace Engine
{
struct Vertex
{
    Vec3 position;
    Vec3 normal;
};

struct Mesh
{
    Mesh() = default;
    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;
    Mesh(Mesh&& other) noexcept;
    Mesh& operator=(Mesh&& other) noexcept;

    GLuint vao = 0;
    GLuint vbo = 0;
    GLuint ebo = 0;
    GLsizei indexCount = 0;
    Vec3 color{ 0.8f, 0.8f, 0.8f };
};

struct Model
{
    Model() = default;
    Model(const Model&) = delete;
    Model& operator=(const Model&) = delete;
    Model(Model&&) noexcept = default;
    Model& operator=(Model&&) noexcept = default;

    std::vector<Mesh> meshes;
    Vec3 minBounds{ FLT_MAX, FLT_MAX, FLT_MAX };
    Vec3 maxBounds{ -FLT_MAX, -FLT_MAX, -FLT_MAX };
    bool hasBounds = false;
};

struct GameObject
{
    Transform transform;
    Model* model = nullptr;
};

void includePoint(Model& model, Vec3 point);
float modelRadius(const Model& model);
Mesh uploadMesh(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, Vec3 color);
void destroyModel(Model& model);
Model createCubeModel(Vec3 color);
Model createTractorTestModel();
Model createCombineTestModel();
Model createTileFieldModel(int halfTileCount, float tileSize);
}
