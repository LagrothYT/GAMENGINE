#include "Renderer.h"

#include <cstdio>
#include <stdexcept>

namespace Engine
{
static GLuint compileShader(GLenum type, const char* source)
{
    const GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);

    GLint success = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (!success)
    {
        char log[2048]{};
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        throw std::runtime_error(std::string("Shader compilation failed:\n") + log);
    }

    return shader;
}

static GLuint createShaderProgram()
{
    static constexpr const char* vertexSource = R"(
        #version 430 core
        layout (location = 0) in vec3 aPosition;
        layout (location = 1) in vec3 aNormal;

        uniform mat4 uModel;
        uniform mat4 uView;
        uniform mat4 uProjection;

        out vec3 vNormal;

        void main()
        {
            vec4 worldPosition = uModel * vec4(aPosition, 1.0);
            vNormal = mat3(uModel) * aNormal;
            gl_Position = uProjection * uView * worldPosition;
        }
    )";

    static constexpr const char* fragmentSource = R"(
        #version 430 core
        in vec3 vNormal;

        uniform vec3 uColor;

        out vec4 fragColor;

        void main()
        {
            vec3 normal = normalize(vNormal);
            vec3 lightDir = normalize(vec3(-0.35, 0.9, 0.25));
            float diffuse = max(abs(dot(normal, lightDir)), 0.0);
            vec3 color = uColor * (0.25 + diffuse * 0.75);
            fragColor = vec4(color, 1.0);
        }
    )";

    const GLuint vertex = compileShader(GL_VERTEX_SHADER, vertexSource);
    const GLuint fragment = compileShader(GL_FRAGMENT_SHADER, fragmentSource);
    const GLuint program = glCreateProgram();
    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glLinkProgram(program);

    GLint success = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &success);
    if (!success)
    {
        char log[2048]{};
        glGetProgramInfoLog(program, sizeof(log), nullptr, log);
        throw std::runtime_error(std::string("Shader link failed:\n") + log);
    }

    glDeleteShader(vertex);
    glDeleteShader(fragment);
    return program;
}

void Renderer::initialize()
{
    shader_ = createShaderProgram();
    modelLocation_ = glGetUniformLocation(shader_, "uModel");
    viewLocation_ = glGetUniformLocation(shader_, "uView");
    projectionLocation_ = glGetUniformLocation(shader_, "uProjection");
    colorLocation_ = glGetUniformLocation(shader_, "uColor");

    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
}

void Renderer::shutdown()
{
    if (shader_)
    {
        glDeleteProgram(shader_);
        shader_ = 0;
    }

    modelLocation_ = -1;
    viewLocation_ = -1;
    projectionLocation_ = -1;
    colorLocation_ = -1;
}

void Renderer::beginFrame(Vec3 clearColor)
{
    glClearColor(clearColor.x, clearColor.y, clearColor.z, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUseProgram(shader_);
}

void Renderer::setCamera(const Mat4& view, const Mat4& projection)
{
    glUniformMatrix4fv(viewLocation_, 1, GL_FALSE, view.m);
    glUniformMatrix4fv(projectionLocation_, 1, GL_FALSE, projection.m);
}

void Renderer::drawModel(const Model& model, const Transform& transform)
{
    const Mat4 modelMatrix = transformMatrix(transform);
    glUniformMatrix4fv(modelLocation_, 1, GL_FALSE, modelMatrix.m);

    for (const Mesh& mesh : model.meshes)
    {
        glUniform3f(colorLocation_, mesh.color.x, mesh.color.y, mesh.color.z);
        glBindVertexArray(mesh.vao);
        glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, nullptr);
    }

    glBindVertexArray(0);
}
}
