#pragma once

#include "Model.h"

namespace Engine
{
struct GltfLoadOptions
{
    bool fitToBounds = false;
    float targetLength = 3.0f;
    float maxWidth = 2.0f;
    float maxHeight = 2.0f;
};

Model loadGlbModel(const char* relativePath);
Model loadGlbModel(const char* relativePath, const GltfLoadOptions& options);
}
