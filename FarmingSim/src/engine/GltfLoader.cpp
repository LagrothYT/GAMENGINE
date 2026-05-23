#include "GltfLoader.h"

#define CGLTF_IMPLEMENTATION
#include <cgltf.h>

#include <algorithm>
#include <cfloat>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "AssetPath.h"

namespace Engine
{
namespace
{
struct CgltfDataGuard
{
    cgltf_data* data = nullptr;

    ~CgltfDataGuard()
    {
        if (data)
            cgltf_free(data);
    }

    CgltfDataGuard() = default;
    CgltfDataGuard(const CgltfDataGuard&) = delete;
    CgltfDataGuard& operator=(const CgltfDataGuard&) = delete;
};

struct CpuMesh
{
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    Vec3 color{};
};

struct CpuModel
{
    std::vector<CpuMesh> meshes;
    Vec3 minBounds{ FLT_MAX, FLT_MAX, FLT_MAX };
    Vec3 maxBounds{ -FLT_MAX, -FLT_MAX, -FLT_MAX };
    bool hasBounds = false;
};

void includeCpuPoint(CpuModel& model, Vec3 point)
{
    model.minBounds.x = std::min(model.minBounds.x, point.x);
    model.minBounds.y = std::min(model.minBounds.y, point.y);
    model.minBounds.z = std::min(model.minBounds.z, point.z);
    model.maxBounds.x = std::max(model.maxBounds.x, point.x);
    model.maxBounds.y = std::max(model.maxBounds.y, point.y);
    model.maxBounds.z = std::max(model.maxBounds.z, point.z);
    model.hasBounds = true;
}
}

static const char* cgltfResultName(cgltf_result result)
{
    switch (result)
    {
    case cgltf_result_success: return "success";
    case cgltf_result_data_too_short: return "data_too_short";
    case cgltf_result_unknown_format: return "unknown_format";
    case cgltf_result_invalid_json: return "invalid_json";
    case cgltf_result_invalid_gltf: return "invalid_gltf";
    case cgltf_result_invalid_options: return "invalid_options";
    case cgltf_result_file_not_found: return "file_not_found";
    case cgltf_result_io_error: return "io_error";
    case cgltf_result_out_of_memory: return "out_of_memory";
    case cgltf_result_legacy_gltf: return "legacy_gltf";
    default: return "unknown_result";
    }
}

static Vec3 materialColor(const cgltf_primitive& primitive)
{
    if (primitive.material && primitive.material->has_pbr_metallic_roughness)
    {
        const cgltf_float* color = primitive.material->pbr_metallic_roughness.base_color_factor;
        return { color[0], color[1], color[2] };
    }
    return { 0.8f, 0.8f, 0.8f };
}

static Mat4 nodeWorldMatrix(const cgltf_node* node)
{
    Mat4 matrix{};
    cgltf_float values[16]{};
    cgltf_node_transform_world(node, values);
    for (int i = 0; i < 16; ++i)
        matrix.m[i] = values[i];
    return matrix;
}

static void generateMissingNormals(std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices)
{
    for (Vertex& vertex : vertices)
        vertex.normal = {};

    for (size_t i = 0; i + 2 < indices.size(); i += 3)
    {
        Vertex& a = vertices[indices[i + 0]];
        Vertex& b = vertices[indices[i + 1]];
        Vertex& c = vertices[indices[i + 2]];
        const Vec3 faceNormal = normalize(cross(b.position - a.position, c.position - a.position));
        a.normal += faceNormal;
        b.normal += faceNormal;
        c.normal += faceNormal;
    }

    for (Vertex& vertex : vertices)
        vertex.normal = normalize(vertex.normal);
}

static void appendNodeMeshes(cgltf_node* node, CpuModel& model)
{
    if (node->mesh)
    {
        const Mat4 nodeMatrix = nodeWorldMatrix(node);

        for (cgltf_size primitiveIndex = 0; primitiveIndex < node->mesh->primitives_count; ++primitiveIndex)
        {
            const cgltf_primitive& primitive = node->mesh->primitives[primitiveIndex];
            if (primitive.type != cgltf_primitive_type_triangles)
                continue;

            const cgltf_accessor* positionAccessor = nullptr;
            const cgltf_accessor* normalAccessor = nullptr;

            for (cgltf_size attributeIndex = 0; attributeIndex < primitive.attributes_count; ++attributeIndex)
            {
                const cgltf_attribute& attribute = primitive.attributes[attributeIndex];
                if (attribute.type == cgltf_attribute_type_position)
                    positionAccessor = attribute.data;
                else if (attribute.type == cgltf_attribute_type_normal)
                    normalAccessor = attribute.data;
            }

            if (!positionAccessor)
                continue;

            CpuMesh mesh;
            mesh.vertices.resize(positionAccessor->count);
            mesh.color = materialColor(primitive);
            for (cgltf_size i = 0; i < positionAccessor->count; ++i)
            {
                float position[3]{};
                cgltf_accessor_read_float(positionAccessor, i, position, 3);
                mesh.vertices[i].position = transformPoint(nodeMatrix, { position[0], position[1], position[2] });
                includeCpuPoint(model, mesh.vertices[i].position);

                if (normalAccessor)
                {
                    float normal[3]{};
                    cgltf_accessor_read_float(normalAccessor, i, normal, 3);
                    mesh.vertices[i].normal = normalize(transformVector(nodeMatrix, { normal[0], normal[1], normal[2] }));
                }
                else
                {
                    mesh.vertices[i].normal = { 0.0f, 1.0f, 0.0f };
                }
            }

            if (primitive.indices)
            {
                mesh.indices.resize(primitive.indices->count);
                for (cgltf_size i = 0; i < primitive.indices->count; ++i)
                    mesh.indices[i] = static_cast<uint32_t>(cgltf_accessor_read_index(primitive.indices, i));
            }
            else
            {
                mesh.indices.resize(positionAccessor->count);
                for (cgltf_size i = 0; i < positionAccessor->count; ++i)
                    mesh.indices[i] = static_cast<uint32_t>(i);
            }

            if (!normalAccessor)
                generateMissingNormals(mesh.vertices, mesh.indices);

            model.meshes.push_back(std::move(mesh));
        }
    }

    for (cgltf_size childIndex = 0; childIndex < node->children_count; ++childIndex)
        appendNodeMeshes(node->children[childIndex], model);
}

static float fitScale(const GltfLoadOptions& options, Vec3 extents)
{
    float scale = FLT_MAX;
    if (extents.z > 0.0001f)
        scale = std::min(scale, options.targetLength / extents.z);
    if (extents.x > 0.0001f)
        scale = std::min(scale, options.maxWidth / extents.x);
    if (extents.y > 0.0001f)
        scale = std::min(scale, options.maxHeight / extents.y);
    if (scale == FLT_MAX || scale <= 0.0f)
        return 1.0f;
    return scale;
}

static void fitCpuModelToVehicleBounds(CpuModel& model, const GltfLoadOptions& options)
{
    if (!model.hasBounds)
        return;

    const Vec3 extents = model.maxBounds - model.minBounds;
    const float scale = fitScale(options, extents);
    const Vec3 center{
        (model.minBounds.x + model.maxBounds.x) * 0.5f,
        model.minBounds.y,
        (model.minBounds.z + model.maxBounds.z) * 0.5f,
    };

    model.minBounds = { FLT_MAX, FLT_MAX, FLT_MAX };
    model.maxBounds = { -FLT_MAX, -FLT_MAX, -FLT_MAX };
    model.hasBounds = false;

    for (CpuMesh& mesh : model.meshes)
    {
        for (Vertex& vertex : mesh.vertices)
        {
            vertex.position = (vertex.position - center) * scale;
            includeCpuPoint(model, vertex.position);
        }
    }
}

static Model uploadCpuModel(const CpuModel& cpuModel)
{
    Model model{};
    for (const CpuMesh& mesh : cpuModel.meshes)
    {
        for (const Vertex& vertex : mesh.vertices)
            includePoint(model, vertex.position);
        model.meshes.push_back(uploadMesh(mesh.vertices, mesh.indices, mesh.color));
    }
    return model;
}

Model loadGlbModel(const char* relativePath)
{
    return loadGlbModel(relativePath, {});
}

Model loadGlbModel(const char* relativePath, const GltfLoadOptions& options)
{
    const std::string path = resolveAssetPath(relativePath);

    cgltf_options cgltfOptions{};
    CgltfDataGuard dataGuard;
    cgltf_result result = cgltf_parse_file(&cgltfOptions, path.c_str(), &dataGuard.data);
    if (result != cgltf_result_success)
        throw std::runtime_error("Failed to parse GLB model: " + path + "\ncgltf result: " + cgltfResultName(result));

    result = cgltf_load_buffers(&cgltfOptions, dataGuard.data, path.c_str());
    if (result != cgltf_result_success)
        throw std::runtime_error("Failed to load GLB buffers: " + path + "\ncgltf result: " + cgltfResultName(result));

    result = cgltf_validate(dataGuard.data);
    if (result != cgltf_result_success)
        throw std::runtime_error("GLB model failed validation: " + path + "\ncgltf result: " + cgltfResultName(result));

    CpuModel cpuModel{};
    const cgltf_data* data = dataGuard.data;
    const cgltf_scene* scene = data->scene ? data->scene : (data->scenes_count > 0 ? &data->scenes[0] : nullptr);
    if (scene)
    {
        for (cgltf_size nodeIndex = 0; nodeIndex < scene->nodes_count; ++nodeIndex)
            appendNodeMeshes(scene->nodes[nodeIndex], cpuModel);
    }
    if (cpuModel.meshes.empty())
        throw std::runtime_error("GLB model contains no triangle meshes with positions.");

    if (options.fitToBounds)
        fitCpuModelToVehicleBounds(cpuModel, options);

    return uploadCpuModel(cpuModel);
}
}
