#include "Mesh.h"

#include <algorithm>
#include <cmath>

namespace Vertex
{
    namespace
    {
        const Vector3 White(1.0f, 1.0f, 1.0f);

        // Adiciona um quadrado (2 triangulos). Os 4 cantos devem vir em
        // sentido anti-horario vistos de fora: baixo-esq, baixo-dir,
        // cima-dir, cima-esq.
        void AddQuad(
            std::vector<Vertex>& vertices,
            std::vector<unsigned int>& indices,
            const Vector3& a,
            const Vector3& b,
            const Vector3& c,
            const Vector3& d,
            const Vector3& normal,
            float uvScale = 1.0f
        )
        {
            const unsigned int start = static_cast<unsigned int>(vertices.size());

            vertices.emplace_back(a, normal, White, 0.0f,    0.0f);
            vertices.emplace_back(b, normal, White, uvScale, 0.0f);
            vertices.emplace_back(c, normal, White, uvScale, uvScale);
            vertices.emplace_back(d, normal, White, 0.0f,    uvScale);

            indices.insert(indices.end(), {
                start + 0, start + 1, start + 2,
                start + 2, start + 3, start + 0
            });
        }
    }

    Mesh::Mesh() = default;

    void Mesh::SetVertices(const std::vector<Vertex>& newVertices)
    {
        vertices = newVertices;
        skinned = false;

        for (const Vertex& vertex : vertices)
        {
            if (vertex.weights[0] + vertex.weights[1] + vertex.weights[2] + vertex.weights[3] > 0.0f)
            {
                skinned = true;
                break;
            }
        }
    }

    void Mesh::SetIndices(const std::vector<unsigned int>& newIndices)
    {
        indices = newIndices;
    }

    bool Mesh::IsSkinned() const
    {
        return skinned;
    }

    const std::vector<Vertex>& Mesh::GetVertices() const
    {
        return vertices;
    }

    const std::vector<unsigned int>& Mesh::GetIndices() const
    {
        return indices;
    }

    size_t Mesh::GetVertexCount() const
    {
        return vertices.size();
    }

    size_t Mesh::GetIndexCount() const
    {
        return indices.size();
    }

    bool Mesh::IsEmpty() const
    {
        return vertices.empty() || indices.empty();
    }

    bool Mesh::GetBounds(Vector3& outMin, Vector3& outMax) const
    {
        if (vertices.empty())
        {
            return false;
        }

        outMin = vertices[0].position;
        outMax = vertices[0].position;

        for (const Vertex& vertex : vertices)
        {
            const Vector3& p = vertex.position;

            outMin = Vector3(std::min(outMin.x, p.x), std::min(outMin.y, p.y), std::min(outMin.z, p.z));
            outMax = Vector3(std::max(outMax.x, p.x), std::max(outMax.y, p.y), std::max(outMax.z, p.z));
        }

        return true;
    }

    void Mesh::Clear()
    {
        vertices.clear();
        indices.clear();
    }

    void Mesh::SetVertexColor(const Vector3& color)
    {
        for (Vertex& vertex : vertices)
        {
            vertex.color = color;
        }
    }

    Mesh Mesh::CreateTriangle()
    {
        Mesh mesh;

        const Vector3 normal(0.0f, 0.0f, 1.0f);

        mesh.vertices = {
            Vertex(Vector3( 0.0f,  1.0f, 0.0f), normal, Vector3(1.0f, 0.0f, 0.0f), 0.5f, 1.0f),
            Vertex(Vector3(-1.0f, -1.0f, 0.0f), normal, Vector3(0.0f, 1.0f, 0.0f), 0.0f, 0.0f),
            Vertex(Vector3( 1.0f, -1.0f, 0.0f), normal, Vector3(0.0f, 0.0f, 1.0f), 1.0f, 0.0f)
        };

        mesh.indices = { 0, 1, 2 };

        return mesh;
    }

    Mesh Mesh::CreateCube()
    {
        /*
            Antes cada vertice tinha uma cor diferente (vermelho, verde,
            azul...). Como o shader multiplica textura * cor do vertice,
            a textura aparecia manchada de arco-iris. Agora o cubo e
            branco; use SetVertexColor() se quiser tingir.
        */
        Mesh mesh;

        auto& v = mesh.vertices;
        auto& i = mesh.indices;

        // Frente (+Z)
        AddQuad(v, i, {-1, -1,  1}, { 1, -1,  1}, { 1,  1,  1}, {-1,  1,  1}, { 0,  0,  1});
        // Tras (-Z)
        AddQuad(v, i, { 1, -1, -1}, {-1, -1, -1}, {-1,  1, -1}, { 1,  1, -1}, { 0,  0, -1});
        // Esquerda (-X)
        AddQuad(v, i, {-1, -1, -1}, {-1, -1,  1}, {-1,  1,  1}, {-1,  1, -1}, {-1,  0,  0});
        // Direita (+X)
        AddQuad(v, i, { 1, -1,  1}, { 1, -1, -1}, { 1,  1, -1}, { 1,  1,  1}, { 1,  0,  0});
        // Cima (+Y)
        AddQuad(v, i, {-1,  1,  1}, { 1,  1,  1}, { 1,  1, -1}, {-1,  1, -1}, { 0,  1,  0});
        // Baixo (-Y)
        AddQuad(v, i, {-1, -1, -1}, { 1, -1, -1}, { 1, -1,  1}, {-1, -1,  1}, { 0, -1,  0});

        return mesh;
    }

    Mesh Mesh::CreatePlane(float size, float uvRepeat)
    {
        Mesh mesh;

        const float h = size * 0.5f;

        AddQuad(
            mesh.vertices, mesh.indices,
            {-h, 0.0f,  h}, { h, 0.0f,  h}, { h, 0.0f, -h}, {-h, 0.0f, -h},
            {0.0f, 1.0f, 0.0f},
            uvRepeat
        );

        return mesh;
    }

    Mesh Mesh::CreateSphere(int segments, int rings)
    {
        Mesh mesh;

        segments = std::max(segments, 3);
        rings = std::max(rings, 2);

        for (int ring = 0; ring <= rings; ++ring)
        {
            const float v = static_cast<float>(ring) / static_cast<float>(rings);
            const float phi = v * PI; // 0 = polo norte, PI = polo sul

            for (int segment = 0; segment <= segments; ++segment)
            {
                const float u = static_cast<float>(segment) / static_cast<float>(segments);
                const float theta = u * 2.0f * PI;

                const Vector3 normal(
                    std::sin(phi) * std::sin(theta),
                    std::cos(phi),
                    std::sin(phi) * std::cos(theta)
                );

                mesh.vertices.emplace_back(normal, normal, White, u, 1.0f - v);
            }
        }

        const unsigned int stride = static_cast<unsigned int>(segments + 1);

        for (unsigned int ring = 0; ring < static_cast<unsigned int>(rings); ++ring)
        {
            for (unsigned int segment = 0; segment < static_cast<unsigned int>(segments); ++segment)
            {
                const unsigned int topLeft = ring * stride + segment;
                const unsigned int bottomLeft = topLeft + stride;

                mesh.indices.insert(mesh.indices.end(), {
                    topLeft, bottomLeft, topLeft + 1,
                    topLeft + 1, bottomLeft, bottomLeft + 1
                });
            }
        }

        return mesh;
    }

    Mesh Mesh::CreateCylinder(int segments)
    {
        Mesh mesh;
        segments = std::max(segments, 3);

        // Lado: duas fileiras (topo e base) com normais para fora.
        for (int row = 0; row < 2; ++row)
        {
            const float y = row == 0 ? 1.0f : -1.0f;

            for (int segment = 0; segment <= segments; ++segment)
            {
                const float u = static_cast<float>(segment) / static_cast<float>(segments);
                const float theta = u * 2.0f * PI;
                const Vector3 normal(std::sin(theta), 0.0f, std::cos(theta));
                mesh.vertices.emplace_back(Vector3(normal.x, y, normal.z), normal, White, u, row == 0 ? 1.0f : 0.0f);
            }
        }

        const unsigned int stride = static_cast<unsigned int>(segments + 1);

        for (unsigned int segment = 0; segment < static_cast<unsigned int>(segments); ++segment)
        {
            const unsigned int top = segment;
            const unsigned int bottom = segment + stride;
            mesh.indices.insert(mesh.indices.end(), { top, bottom, top + 1, top + 1, bottom, bottom + 1 });
        }

        // Tampas.
        for (int cap = 0; cap < 2; ++cap)
        {
            const float y = cap == 0 ? 1.0f : -1.0f;
            const Vector3 normal(0.0f, y, 0.0f);
            const unsigned int center = static_cast<unsigned int>(mesh.vertices.size());
            mesh.vertices.emplace_back(Vector3(0.0f, y, 0.0f), normal, White, 0.5f, 0.5f);

            for (int segment = 0; segment <= segments; ++segment)
            {
                const float theta = static_cast<float>(segment) / static_cast<float>(segments) * 2.0f * PI;
                const float x = std::sin(theta);
                const float z = std::cos(theta);
                mesh.vertices.emplace_back(Vector3(x, y, z), normal, White, 0.5f + x * 0.5f, 0.5f + z * 0.5f);
            }

            for (unsigned int segment = 0; segment < static_cast<unsigned int>(segments); ++segment)
            {
                const unsigned int a = center + 1 + segment;
                const unsigned int b = a + 1;

                if (cap == 0) mesh.indices.insert(mesh.indices.end(), { center, a, b });
                else          mesh.indices.insert(mesh.indices.end(), { center, b, a });
            }
        }

        return mesh;
    }
}
