#pragma once

#include "../Math/Matrix4.h"
#include "../Math/Vector3.h"
#include "../RHI/RHI.h"

#include <string>
#include <unordered_map>

/*
    Programa de shader (vertex + fragment).

    Os caminhos sao resolvidos com FileSystem::ResolvePath, entao
    "Shaders/basic.vert" funciona rodando da raiz do projeto ou de
    dentro de build/bin/Debug.

    Compila pela RHI (Engine/RHI). Destroy() precisa do dispositivo grafico
    ainda vivo (o Renderer faz isso no Shutdown). O destrutor tambem chama
    Destroy(), mas so faz algo se a RHI ainda existir.
*/
class Shader
{
public:
    Shader();
    ~Shader();

    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;

    Shader(Shader&& other) noexcept;
    Shader& operator=(Shader&& other) noexcept;

    bool LoadFromFiles(
        const char* vertexPath,
        const char* fragmentPath
    );

    bool LoadFromSource(
        const char* vertexSource,
        const char* fragmentSource
    );

    void Destroy();

    void Use() const;

    bool IsValid() const;

    unsigned int GetProgram() const;

    void SetInt(const char* name, int value) const;
    void SetFloat(const char* name, float value) const;
    void SetVector2(const char* name, float x, float y) const;
    void SetVector3(const char* name, const Vertex::Vector3& value) const;
    void SetVector4(const char* name, float x, float y, float z, float w) const;
    void SetMatrix4(const char* name, const float* matrix) const;
    void SetMatrix4(const char* name, const Vertex::Matrix4& matrix) const;

    // Varias matrizes seguidas (ex.: uBones[0]). 'matrices' tem count*16 floats.
    void SetMatrix4Array(const char* name, const float* matrices, int count) const;

    Vertex::RHI::ProgramHandle GetHandle() const { return program; }

private:
    int GetUniformLocation(const char* name) const;

    Vertex::RHI::ProgramHandle program;

    std::string debugName;

    // Procurar o uniform pelo nome e lento; guardamos o resultado.
    mutable std::unordered_map<std::string, int> uniformCache;
};
