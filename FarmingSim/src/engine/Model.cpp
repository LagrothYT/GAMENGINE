#include "Model.h"

#include <algorithm>

namespace Engine
{
Mesh::Mesh(Mesh&& other) noexcept
    : vao(other.vao),
      vbo(other.vbo),
      ebo(other.ebo),
      indexCount(other.indexCount),
      color(other.color)
{
    other.vao = 0;
    other.vbo = 0;
    other.ebo = 0;
    other.indexCount = 0;
}

Mesh& Mesh::operator=(Mesh&& other) noexcept
{
    if (this != &other)
    {
        vao = other.vao;
        vbo = other.vbo;
        ebo = other.ebo;
        indexCount = other.indexCount;
        color = other.color;

        other.vao = 0;
        other.vbo = 0;
        other.ebo = 0;
        other.indexCount = 0;
    }
    return *this;
}

namespace
{
void addCubePart(Model& model, Vec3 center, Vec3 size, Vec3 color)
{
    const Vec3 half = size * 0.5f;
    const std::vector<Vertex> vertices = {
        { { center.x - half.x, center.y - half.y, center.z - half.z }, { 0.0f, 0.0f, -1.0f } },
        { { center.x + half.x, center.y - half.y, center.z - half.z }, { 0.0f, 0.0f, -1.0f } },
        { { center.x + half.x, center.y + half.y, center.z - half.z }, { 0.0f, 0.0f, -1.0f } },
        { { center.x - half.x, center.y + half.y, center.z - half.z }, { 0.0f, 0.0f, -1.0f } },

        { { center.x - half.x, center.y - half.y, center.z + half.z }, { 0.0f, 0.0f, 1.0f } },
        { { center.x + half.x, center.y - half.y, center.z + half.z }, { 0.0f, 0.0f, 1.0f } },
        { { center.x + half.x, center.y + half.y, center.z + half.z }, { 0.0f, 0.0f, 1.0f } },
        { { center.x - half.x, center.y + half.y, center.z + half.z }, { 0.0f, 0.0f, 1.0f } },

        { { center.x - half.x, center.y - half.y, center.z - half.z }, { -1.0f, 0.0f, 0.0f } },
        { { center.x - half.x, center.y + half.y, center.z - half.z }, { -1.0f, 0.0f, 0.0f } },
        { { center.x - half.x, center.y + half.y, center.z + half.z }, { -1.0f, 0.0f, 0.0f } },
        { { center.x - half.x, center.y - half.y, center.z + half.z }, { -1.0f, 0.0f, 0.0f } },

        { { center.x + half.x, center.y - half.y, center.z - half.z }, { 1.0f, 0.0f, 0.0f } },
        { { center.x + half.x, center.y + half.y, center.z - half.z }, { 1.0f, 0.0f, 0.0f } },
        { { center.x + half.x, center.y + half.y, center.z + half.z }, { 1.0f, 0.0f, 0.0f } },
        { { center.x + half.x, center.y - half.y, center.z + half.z }, { 1.0f, 0.0f, 0.0f } },

        { { center.x - half.x, center.y + half.y, center.z - half.z }, { 0.0f, 1.0f, 0.0f } },
        { { center.x + half.x, center.y + half.y, center.z - half.z }, { 0.0f, 1.0f, 0.0f } },
        { { center.x + half.x, center.y + half.y, center.z + half.z }, { 0.0f, 1.0f, 0.0f } },
        { { center.x - half.x, center.y + half.y, center.z + half.z }, { 0.0f, 1.0f, 0.0f } },

        { { center.x - half.x, center.y - half.y, center.z - half.z }, { 0.0f, -1.0f, 0.0f } },
        { { center.x + half.x, center.y - half.y, center.z - half.z }, { 0.0f, -1.0f, 0.0f } },
        { { center.x + half.x, center.y - half.y, center.z + half.z }, { 0.0f, -1.0f, 0.0f } },
        { { center.x - half.x, center.y - half.y, center.z + half.z }, { 0.0f, -1.0f, 0.0f } },
    };

    const std::vector<uint32_t> indices = {
        0, 1, 2, 0, 2, 3,
        4, 6, 5, 4, 7, 6,
        8, 9, 10, 8, 10, 11,
        12, 14, 13, 12, 15, 14,
        16, 17, 18, 16, 18, 19,
        20, 22, 21, 20, 23, 22,
    };

    for (const Vertex& vertex : vertices)
        includePoint(model, vertex.position);
    model.meshes.push_back(uploadMesh(vertices, indices, color));
}
}

void includePoint(Model& model, Vec3 point)
{
    model.minBounds.x = std::min(model.minBounds.x, point.x);
    model.minBounds.y = std::min(model.minBounds.y, point.y);
    model.minBounds.z = std::min(model.minBounds.z, point.z);
    model.maxBounds.x = std::max(model.maxBounds.x, point.x);
    model.maxBounds.y = std::max(model.maxBounds.y, point.y);
    model.maxBounds.z = std::max(model.maxBounds.z, point.z);
    model.hasBounds = true;
}

float modelRadius(const Model& model)
{
    if (!model.hasBounds)
        return 1.0f;

    const Vec3 extents = model.maxBounds - model.minBounds;
    return std::max({ extents.x, extents.y, extents.z }) * 0.5f;
}

Mesh uploadMesh(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, Vec3 color)
{
    Mesh mesh{};
    mesh.indexCount = static_cast<GLsizei>(indices.size());
    mesh.color = color;

    glGenVertexArrays(1, &mesh.vao);
    glGenBuffers(1, &mesh.vbo);
    glGenBuffers(1, &mesh.ebo);

    glBindVertexArray(mesh.vao);

    glBindBuffer(GL_ARRAY_BUFFER, mesh.vbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(Vertex)), vertices.data(), GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(indices.size() * sizeof(uint32_t)), indices.data(), GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, position)));

    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, normal)));

    glBindVertexArray(0);
    return mesh;
}

void destroyModel(Model& model)
{
    for (Mesh& mesh : model.meshes)
    {
        if (mesh.ebo)
            glDeleteBuffers(1, &mesh.ebo);
        if (mesh.vbo)
            glDeleteBuffers(1, &mesh.vbo);
        if (mesh.vao)
            glDeleteVertexArrays(1, &mesh.vao);

        mesh = {};
    }

    model.meshes.clear();
    model.minBounds = { FLT_MAX, FLT_MAX, FLT_MAX };
    model.maxBounds = { -FLT_MAX, -FLT_MAX, -FLT_MAX };
    model.hasBounds = false;
}

Model createCubeModel(Vec3 color)
{
    Model model{};
    addCubePart(model, { 0.0f, 0.0f, 0.0f }, { 1.0f, 1.0f, 1.0f }, color);
    return model;
}

Model createTractorTestModel()
{
    Model model{};
    addCubePart(model, { 0.0f, 0.45f, 0.0f }, { 2.0f, 0.9f, 3.0f }, { 0.78f, 0.12f, 0.08f });
    addCubePart(model, { 0.0f, 1.15f, -0.75f }, { 1.2f, 0.9f, 1.0f }, { 0.20f, 0.24f, 0.28f });
    addCubePart(model, { 0.0f, 0.35f, 1.85f }, { 0.55f, 0.35f, 0.7f }, { 0.08f, 0.08f, 0.08f });
    return model;
}

Model createCombineTestModel()
{
    Model model{};
    addCubePart(model, { 0.0f, 0.65f, 0.15f }, { 2.7f, 1.3f, 3.2f }, { 0.86f, 0.62f, 0.12f });
    addCubePart(model, { 0.55f, 1.55f, -0.75f }, { 1.2f, 0.9f, 1.0f }, { 0.16f, 0.20f, 0.22f });
    addCubePart(model, { 0.0f, 0.35f, -2.25f }, { 4.8f, 0.35f, 0.55f }, { 0.08f, 0.08f, 0.08f });
    addCubePart(model, { 0.0f, 0.85f, 2.05f }, { 1.8f, 0.8f, 0.8f }, { 0.65f, 0.38f, 0.10f });
    addCubePart(model, { -1.6f, 0.28f, -0.75f }, { 0.45f, 0.55f, 1.0f }, { 0.03f, 0.03f, 0.03f });
    addCubePart(model, { 1.6f, 0.28f, -0.75f }, { 0.45f, 0.55f, 1.0f }, { 0.03f, 0.03f, 0.03f });
    addCubePart(model, { -1.55f, 0.28f, 1.25f }, { 0.4f, 0.5f, 0.9f }, { 0.03f, 0.03f, 0.03f });
    addCubePart(model, { 1.55f, 0.28f, 1.25f }, { 0.4f, 0.5f, 0.9f }, { 0.03f, 0.03f, 0.03f });
    return model;
}

Model createTileFieldModel(int halfTileCount, float tileSize)
{
    Model model{};

    const int tileCount = halfTileCount * 2;
    const float fieldHalfSize = static_cast<float>(halfTileCount) * tileSize;

    for (int z = 0; z < tileCount; ++z)
    {
        for (int x = 0; x < tileCount; ++x)
        {
            const float x0 = -fieldHalfSize + static_cast<float>(x) * tileSize;
            const float z0 = -fieldHalfSize + static_cast<float>(z) * tileSize;
            const float x1 = x0 + tileSize;
            const float z1 = z0 + tileSize;
            const bool darker = ((x + z) % 2) == 0;
            const Vec3 color = darker ? Vec3{ 0.20f, 0.42f, 0.16f } : Vec3{ 0.24f, 0.48f, 0.19f };

            const std::vector<Vertex> vertices = {
                { { x0, 0.0f, z0 }, { 0.0f, 1.0f, 0.0f } },
                { { x1, 0.0f, z0 }, { 0.0f, 1.0f, 0.0f } },
                { { x1, 0.0f, z1 }, { 0.0f, 1.0f, 0.0f } },
                { { x0, 0.0f, z1 }, { 0.0f, 1.0f, 0.0f } },
            };
            const std::vector<uint32_t> indices = { 0, 1, 2, 0, 2, 3 };

            for (const Vertex& vertex : vertices)
                includePoint(model, vertex.position);
            model.meshes.push_back(uploadMesh(vertices, indices, color));
        }
    }

    return model;
}
}
