#include "Water.h"

#include "../Rendering/Mesh.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace Vertex
{
    float Water::WaveOffset(float worldX, float worldZ, float time) const
    {
        // Tres ondas cruzadas (igual ao basic.vert).
        const float k = 6.2831853f / std::max(waveScale, 0.1f);
        const float t = time * waveSpeed;
        float h = std::sin(worldX * k + t * 1.3f) * 0.5f;
        h += std::sin((worldX * 0.6f + worldZ * 0.8f) * k * 1.37f + t * 1.7f) * 0.3f;
        h += std::sin((worldX * -0.7f + worldZ * 0.71f) * k * 2.1f + t * 2.3f) * 0.2f;
        return h * waveHeight;
    }

    void Water::BuildMesh(Mesh& outMesh) const
    {
        const float extent = std::max(size, 1.0f);
        const int cells = std::clamp(static_cast<int>(extent / 0.75f), 8, 192);
        const float half = extent * 0.5f;

        std::vector<Vertex> vertices;
        std::vector<unsigned int> indices;
        vertices.reserve(static_cast<size_t>((cells + 1) * (cells + 1)));
        indices.reserve(static_cast<size_t>(cells * cells * 6));

        for (int z = 0; z <= cells; ++z)
        {
            for (int x = 0; x <= cells; ++x)
            {
                const float u = static_cast<float>(x) / cells;
                const float v = static_cast<float>(z) / cells;

                Vertex vertex;
                vertex.position = Vector3(-half + u * extent, 0.0f, -half + v * extent);
                vertex.normal = Vector3(0.0f, 1.0f, 0.0f);
                vertex.color = Vector3(1.0f, 1.0f, 1.0f);
                vertex.texCoordU = u;
                vertex.texCoordV = v;
                vertices.push_back(vertex);
            }
        }

        const int row = cells + 1;

        for (int z = 0; z < cells; ++z)
        {
            for (int x = 0; x < cells; ++x)
            {
                const unsigned int a = static_cast<unsigned int>(z * row + x);
                const unsigned int b = a + 1;
                const unsigned int c = a + static_cast<unsigned int>(row);
                const unsigned int d = c + 1;
                // anti-horario visto de cima (+Y)
                indices.insert(indices.end(), { a, c, b, b, c, d });
            }
        }

        outMesh.SetVertices(vertices);
        outMesh.SetIndices(indices);
    }
}
