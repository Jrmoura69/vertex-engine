#include "GPUMesh.h"

namespace Vertex
{
    GPUMesh::GPUMesh()
        : indexCount(0)
    {
    }

    GPUMesh::~GPUMesh()
    {
        /*
         * O GPUMesh nao libera os recursos da placa sozinho: quem cria e
         * destroi e o Renderer (DestroyGPUMesh), enquanto o dispositivo
         * grafico (RHI) ainda existe.
         */

        Clear();
    }

    GPUMesh::GPUMesh(GPUMesh&& other) noexcept
        : input(other.input),
          vertexBuffer(other.vertexBuffer),
          indexBuffer(other.indexBuffer),
          indexCount(other.indexCount)
    {
        shareKey[0] = other.shareKey[0];
        shareKey[1] = other.shareKey[1];
        other.Clear();
    }

    GPUMesh& GPUMesh::operator=(GPUMesh&& other) noexcept
    {
        if (this == &other)
        {
            return *this;
        }

        // A liberacao passa pelo Renderer (DestroyGPUMesh).
        Clear();

        input = other.input;
        vertexBuffer = other.vertexBuffer;
        indexBuffer = other.indexBuffer;
        indexCount = other.indexCount;
        shareKey[0] = other.shareKey[0];
        shareKey[1] = other.shareKey[1];

        other.Clear();

        return *this;
    }

    bool GPUMesh::IsValid() const
    {
        return input.IsValid() &&
               vertexBuffer.IsValid() &&
               indexBuffer.IsValid() &&
               indexCount > 0;
    }

    RHI::VertexInputHandle GPUMesh::GetInput() const
    {
        return input;
    }

    RHI::BufferHandle GPUMesh::GetVertexBuffer() const
    {
        return vertexBuffer;
    }

    RHI::BufferHandle GPUMesh::GetIndexBuffer() const
    {
        return indexBuffer;
    }

    size_t GPUMesh::GetIndexCount() const
    {
        return indexCount;
    }

    void GPUMesh::Clear()
    {
        input = {};
        vertexBuffer = {};
        indexBuffer = {};
        indexCount = 0;
        shareKey[0] = 0;
        shareKey[1] = 0;
    }
}
