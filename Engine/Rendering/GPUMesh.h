#pragma once

#include <cstddef>

#include "../RHI/RHI.h"

class Renderer;

namespace Vertex
{
    class Mesh;

    class GPUMesh
    {
        friend class ::Renderer;

    public:
        GPUMesh();
        ~GPUMesh();

        GPUMesh(const GPUMesh&) = delete;
        GPUMesh& operator=(const GPUMesh&) = delete;

        GPUMesh(GPUMesh&& other) noexcept;
        GPUMesh& operator=(GPUMesh&& other) noexcept;

        bool IsValid() const;

        // Como desenhar (vertices + indices) e os buffers por baixo.
        RHI::VertexInputHandle GetInput() const;
        RHI::BufferHandle GetVertexBuffer() const;
        RHI::BufferHandle GetIndexBuffer() const;

        size_t GetIndexCount() const;

        // Dividida com outros objetos (mesma malha, mesmos buffers na placa)?
        bool IsShared() const { return shareKey[0] != 0 || shareKey[1] != 0; }

        void Clear();

    private:
        RHI::VertexInputHandle input;
        RHI::BufferHandle vertexBuffer;
        RHI::BufferHandle indexBuffer;

        size_t indexCount;
        unsigned long long shareKey[2] = { 0, 0 };   // conteudo da malha (Renderer::UploadSharedMesh)
    };
}