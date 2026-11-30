#pragma once

/*
    Reflexao de um programa compilado para SPIR-V (Vulkan).

    O build (cmake/CompileShader.cmake) roda o glslang no modo "-R": os
    uniforms soltos do GLSL (uniform float uTempo;) vao todos para um bloco
    so, o VertexUniforms (set 0, binding 0; texturas do binding 1 em diante).
    O arquivo reflection.txt diz:

      - em que posicao (offset, regras std140) do bloco fica cada uniform;
      - o tamanho do bloco e o binding dele;
      - o binding de cada textura (sampler2D, samplerCube...).

    O backend Vulkan usa isso para preencher o bloco quando o renderizador
    chama Shader::SetFloat("uTempo", ...) e para ligar cada textura no lugar
    certo. Nao depende do Vulkan: e so leitura de texto.
*/

#include <string>
#include <vector>

namespace Vertex::RHI
{
    // Tipos como o glslang escreve (codigos do GLSL).
    enum class ShaderDataType : unsigned int
    {
        Int = 0x1404,
        Float = 0x1406,
        Vec2 = 0x8B50,
        Vec3 = 0x8B51,
        Vec4 = 0x8B52,
        Bool = 0x8B56,
        Mat3 = 0x8B5B,
        Mat4 = 0x8B5C,
        Sampler2D = 0x8B5E,
        SamplerCube = 0x8B60,
        Sampler2DShadow = 0x8B62,
        Sampler2DArray = 0x8DC1,
    };

    bool IsSamplerType(unsigned int type);

    struct ShaderReflection
    {
        struct Uniform
        {
            std::string name;
            unsigned int type = 0;
            int offset = 0;          // bytes desde o comeco do bloco
            int count = 1;           // > 1 em arrays
            int arrayStride = 0;     // bytes entre elementos do array
            unsigned int stages = 0; // 1 = vertex, 16 = fragment
        };

        struct Sampler
        {
            std::string name;
            unsigned int type = 0;
            int binding = 0;
            unsigned int stages = 0;
        };

        std::vector<Uniform> uniforms;
        std::vector<Sampler> samplers;
        int blockBinding = -1;       // 0 (VertexUniforms); -1 = programa sem uniforms soltos
        int blockSize = 0;           // bytes
        unsigned int blockStages = 0;

        // Le o texto do glslang (-q). Devolve false e explica em 'error'.
        bool Parse(const std::string& text, std::string& error);
        bool LoadFile(const std::string& path, std::string& error);

        // Uniform pelo nome. Aceita elemento de array ("uLuz[2]").
        // 'offset' recebe a posicao ja somada do elemento.
        const Uniform* FindUniform(const std::string& name, int* offset = nullptr) const;
        const Sampler* FindSampler(const std::string& name) const;

        // Bytes que um valor desse tipo ocupa no bloco (sem o preenchimento std140 do fim).
        static int TypeSize(unsigned int type);
    };
}
