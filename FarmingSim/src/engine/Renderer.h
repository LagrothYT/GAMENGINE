#pragma once

#include <glad/glad.h>

#include "Math.h"
#include "Model.h"
#include "Transform.h"

namespace Engine
{
class Renderer
{
public:
    void initialize();
    void shutdown();
    void beginFrame(Vec3 clearColor);
    void setCamera(const Mat4& view, const Mat4& projection);
    void drawModel(const Model& model, const Transform& transform);

private:
    GLuint shader_ = 0;
    GLint modelLocation_ = -1;
    GLint viewLocation_ = -1;
    GLint projectionLocation_ = -1;
    GLint colorLocation_ = -1;
};
}
