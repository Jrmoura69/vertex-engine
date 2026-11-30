#include "Shader.h"

#include "../Core/FileSystem.h"

#include <iostream>
#include <vector>

Shader::Shader() = default;

Shader::~Shader()
{
    Destroy();
}

Shader::Shader(Shader&& other) noexcept
    : program(other.program),
      debugName(std::move(other.debugName)),
      uniformCache(std::move(other.uniformCache))
{
    other.program = {};
}

Shader& Shader::operator=(Shader&& other) noexcept
{
    if (this != &other)
    {
        Destroy();

        program = other.program;
        debugName = std::move(other.debugName);
        uniformCache = std::move(other.uniformCache);

        other.program = {};
    }

    return *this;
}

bool Shader::LoadFromFiles(
    const char* vertexPath,
    const char* fragmentPath
)
{
    if (!vertexPath || !fragmentPath)
    {
        std::cerr << "Shader: caminho invalido.\n";
        return false;
    }

    const std::string resolvedVertex = Vertex::FileSystem::ResolvePath(vertexPath);
    const std::string resolvedFragment = Vertex::FileSystem::ResolvePath(fragmentPath);

    std::string vertexSource;
    std::string fragmentSource;

    if (!Vertex::FileSystem::ReadTextFile(resolvedVertex, vertexSource))
    {
        std::cerr << "Shader: nao foi possivel abrir " << vertexPath << "\n";
        return false;
    }

    if (!Vertex::FileSystem::ReadTextFile(resolvedFragment, fragmentSource))
    {
        std::cerr << "Shader: nao foi possivel abrir " << fragmentPath << "\n";
        return false;
    }

    debugName = std::string(vertexPath) + " + " + fragmentPath;

    return LoadFromSource(vertexSource.c_str(), fragmentSource.c_str());
}

bool Shader::LoadFromSource(
    const char* vertexSource,
    const char* fragmentSource
)
{
    Destroy();

    if (!Vertex::RHI::IsReady())
    {
        std::cerr << "Shader: o dispositivo grafico nao foi criado.\n";
        return false;
    }

    std::string log;
    program = Vertex::RHI::Get().CreateProgram(vertexSource, fragmentSource, debugName.c_str(), log);

    if (!program)
    {
        std::cerr << "Shader: erro em " << debugName << ":\n" << log << "\n";
        return false;
    }

    return true;
}

void Shader::Use() const
{
    if (program)
    {
        Vertex::RHI::Get().UseProgram(program);
    }
}

bool Shader::IsValid() const
{
    return program.IsValid();
}

unsigned int Shader::GetProgram() const
{
    return program.id;
}

int Shader::GetUniformLocation(const char* name) const
{
    if (!program || !name)
    {
        return -1;
    }

    auto it = uniformCache.find(name);

    if (it != uniformCache.end())
    {
        return it->second;
    }

    // -1 tambem e guardado: uniform que nao existe (ou que o
    // compilador removeu por nao ser usado) e simplesmente ignorado.
    const int location = Vertex::RHI::Get().GetUniformLocation(program, name);
    uniformCache.emplace(name, location);

    return location;
}

void Shader::SetInt(const char* name, int value) const
{
    const int location = GetUniformLocation(name);

    if (location >= 0)
    {
        Vertex::RHI::Get().SetUniformInt(location, value);
    }
}

void Shader::SetFloat(const char* name, float value) const
{
    const int location = GetUniformLocation(name);

    if (location >= 0)
    {
        Vertex::RHI::Get().SetUniformFloat(location, value);
    }
}

void Shader::SetVector2(const char* name, float x, float y) const
{
    const int location = GetUniformLocation(name);

    if (location >= 0)
    {
        Vertex::RHI::Get().SetUniformVec2(location, x, y);
    }
}

void Shader::SetVector4(const char* name, float x, float y, float z, float w) const
{
    const int location = GetUniformLocation(name);

    if (location >= 0)
    {
        Vertex::RHI::Get().SetUniformVec4(location, x, y, z, w);
    }
}

void Shader::SetVector3(const char* name, const Vertex::Vector3& value) const
{
    const int location = GetUniformLocation(name);

    if (location >= 0)
    {
        Vertex::RHI::Get().SetUniformVec3(location, value.x, value.y, value.z);
    }
}

void Shader::SetMatrix4Array(const char* name, const float* matrices, int count) const
{
    const int location = GetUniformLocation(name);

    if (location >= 0 && matrices && count > 0)
    {
        Vertex::RHI::Get().SetUniformMat4(location, matrices, count);
    }
}

void Shader::SetMatrix4(const char* name, const float* matrix) const
{
    const int location = GetUniformLocation(name);

    if (location >= 0 && matrix)
    {
        Vertex::RHI::Get().SetUniformMat4(location, matrix, 1);
    }
}

void Shader::SetMatrix4(const char* name, const Vertex::Matrix4& matrix) const
{
    SetMatrix4(name, matrix.m);
}

void Shader::Destroy()
{
    if (program && Vertex::RHI::IsReady())
    {
        Vertex::RHI::Get().DestroyProgram(program);
    }

    program = {};
    uniformCache.clear();
}
