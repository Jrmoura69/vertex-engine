#include "FoliageMeshes.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Vertex
{
    namespace
    {
        constexpr float Pi = 3.14159265f;

        struct Builder
        {
            std::vector<Vertex> vertices;
            std::vector<unsigned int> indices;
            std::uint32_t seed = 12345u;

            float Random()
            {
                seed = seed * 1664525u + 1013904223u;
                return static_cast<float>((seed >> 8) & 0xFFFFFF) / 16777215.0f;
            }

            unsigned int Add(const Vector3& position, const Vector3& normal, const Vector3& color)
            {
                Vertex v;
                v.position = position;
                v.normal = normal.Normalized();
                v.color = color;
                v.texCoordU = 0.0f;
                v.texCoordV = 0.0f;
                vertices.push_back(v);
                return static_cast<unsigned int>(vertices.size() - 1);
            }

            void Triangle(unsigned int a, unsigned int b, unsigned int c)
            {
                indices.insert(indices.end(), { a, b, c });
            }

            // Lamina de grama: curva, afinando ate a ponta.
            void Blade(const Vector3& base, float angle, float height, float width, float lean, const Vector3& root, const Vector3& tip)
            {
                const Vector3 side(std::cos(angle) * width * 0.5f, 0.0f, std::sin(angle) * width * 0.5f);
                const Vector3 bend(-std::sin(angle) * lean, 0.0f, std::cos(angle) * lean);
                const Vector3 face = Vector3(-std::sin(angle), 0.0f, std::cos(angle));
                // Normal quase para cima: a grama fica clara dos dois lados.
                const Vector3 normal = face * 0.35f + Vector3(0.0f, 1.0f, 0.0f);
                const int segments = 3;
                unsigned int previousLeft = 0, previousRight = 0;

                for (int i = 0; i <= segments; ++i)
                {
                    const float t = static_cast<float>(i) / segments;
                    const float narrow = 1.0f - t * 0.85f;
                    const Vector3 center = base + Vector3(0.0f, height * t, 0.0f) + bend * (t * t);
                    const Vector3 color = root * (1.0f - t) + tip * t;

                    if (i == segments)
                    {
                        const unsigned int top = Add(center, normal, color);
                        Triangle(previousLeft, previousRight, top);
                        break;
                    }

                    const unsigned int left = Add(center - side * narrow, normal, color);
                    const unsigned int right = Add(center + side * narrow, normal, color);

                    if (i > 0)
                    {
                        Triangle(previousLeft, previousRight, right);
                        Triangle(previousLeft, right, left);
                    }

                    previousLeft = left;
                    previousRight = right;
                }
            }

            // Cone (copa do pinheiro) ou cilindro (tronco).
            void Cone(const Vector3& base, float bottomRadius, float topRadius, float height, int segments,
                      const Vector3& bottomColor, const Vector3& topColor, bool cap)
            {
                const unsigned int start = static_cast<unsigned int>(vertices.size());
                const float slope = (bottomRadius - topRadius) / std::max(height, 0.001f);

                for (int i = 0; i <= segments; ++i)
                {
                    const float a = static_cast<float>(i) / segments * 2.0f * Pi + Random() * 0.0f;
                    const Vector3 dir(std::cos(a), 0.0f, std::sin(a));
                    const Vector3 normal = dir + Vector3(0.0f, slope, 0.0f);
                    Add(base + dir * bottomRadius, normal, bottomColor);
                    Add(base + dir * topRadius + Vector3(0.0f, height, 0.0f), normal, topColor);
                }

                for (int i = 0; i < segments; ++i)
                {
                    const unsigned int b0 = start + static_cast<unsigned int>(i * 2);
                    const unsigned int t0 = b0 + 1;
                    const unsigned int b1 = b0 + 2;
                    const unsigned int t1 = b0 + 3;
                    Triangle(b0, t0, b1);
                    Triangle(b1, t0, t1);
                }

                if (cap)
                {
                    // Fundo da copa (visto de baixo).
                    const unsigned int center = Add(base, Vector3(0.0f, -1.0f, 0.0f), bottomColor * 0.6f);
                    const unsigned int ring = static_cast<unsigned int>(vertices.size());

                    for (int i = 0; i <= segments; ++i)
                    {
                        const float a = static_cast<float>(i) / segments * 2.0f * Pi;
                        Add(base + Vector3(std::cos(a), 0.0f, std::sin(a)) * bottomRadius, Vector3(0.0f, -1.0f, 0.0f), bottomColor * 0.6f);
                    }

                    for (int i = 0; i < segments; ++i)
                    {
                        Triangle(center, ring + static_cast<unsigned int>(i), ring + static_cast<unsigned int>(i + 1));
                    }
                }
            }

            // Bola irregular (copa, arbusto, pedra). squash achata em Y.
            void Blob(const Vector3& center, float radius, float squash, float roughness, int rings, int segments,
                      const Vector3& darkColor, const Vector3& lightColor)
            {
                const unsigned int start = static_cast<unsigned int>(vertices.size());
                std::vector<float> noise(static_cast<size_t>((rings + 1) * (segments + 1)));

                for (float& n : noise) n = 1.0f + (Random() * 2.0f - 1.0f) * roughness;

                // A costura (ultima coluna) repete a primeira, e os polos sao um ponto so.
                for (int r = 0; r <= rings; ++r)
                {
                    noise[static_cast<size_t>(r * (segments + 1) + segments)] = noise[static_cast<size_t>(r * (segments + 1))];
                }

                for (int s = 0; s <= segments; ++s)
                {
                    noise[static_cast<size_t>(s)] = noise[0];
                    noise[static_cast<size_t>(rings * (segments + 1) + s)] = noise[static_cast<size_t>(rings * (segments + 1))];
                }

                for (int r = 0; r <= rings; ++r)
                {
                    const float phi = static_cast<float>(r) / rings * Pi;

                    for (int s = 0; s <= segments; ++s)
                    {
                        const float theta = static_cast<float>(s) / segments * 2.0f * Pi;
                        const Vector3 dir(std::sin(phi) * std::cos(theta), std::cos(phi), std::sin(phi) * std::sin(theta));
                        const float n = noise[static_cast<size_t>(r * (segments + 1) + s)];
                        const Vector3 p = center + Vector3(dir.x, dir.y * squash, dir.z) * (radius * n);
                        // Em cima mais claro (luz do ceu), embaixo mais escuro.
                        const float t = std::clamp(dir.y * 0.5f + 0.5f, 0.0f, 1.0f);
                        Add(p, Vector3(dir.x, dir.y / std::max(squash, 0.2f), dir.z), darkColor * (1.0f - t) + lightColor * t);
                    }
                }

                const unsigned int row = static_cast<unsigned int>(segments + 1);

                for (int r = 0; r < rings; ++r)
                {
                    for (int s = 0; s < segments; ++s)
                    {
                        const unsigned int a = start + static_cast<unsigned int>(r) * row + static_cast<unsigned int>(s);
                        const unsigned int b = a + 1;
                        const unsigned int c = a + row;
                        const unsigned int d = c + 1;
                        Triangle(a, b, c);
                        Triangle(b, d, c);
                    }
                }
            }

            Mesh Build()
            {
                Mesh mesh;
                mesh.SetVertices(vertices);
                mesh.SetIndices(indices);
                return mesh;
            }
        };
    }

    Mesh BuildFoliageMesh(Terrain::FoliageShape shape, float& outHeight)
    {
        Builder b;
        const Vector3 bark(0.16f, 0.09f, 0.05f);
        const Vector3 barkLight(0.24f, 0.15f, 0.08f);

        switch (shape)
        {
        case Terrain::FoliageShape::Grass:
        {
            // Tufo com 9 laminas.
            for (int i = 0; i < 9; ++i)
            {
                const float angle = b.Random() * 2.0f * Pi;
                const float distance = b.Random() * 0.18f;
                const Vector3 base(std::cos(angle) * distance, 0.0f, std::sin(angle) * distance);
                const float height = 0.35f + b.Random() * 0.3f;
                const Vector3 root(0.05f, 0.12f, 0.02f);
                const Vector3 tip = Vector3(0.28f, 0.48f, 0.08f) * (0.85f + b.Random() * 0.3f);
                b.Blade(base, b.Random() * 2.0f * Pi, height, 0.06f + b.Random() * 0.03f, 0.08f + b.Random() * 0.15f, root, tip);
            }

            outHeight = 0.6f;
            break;
        }
        case Terrain::FoliageShape::Flower:
        {
            const Vector3 colors[3] = { Vector3(0.9f, 0.85f, 0.75f), Vector3(0.95f, 0.65f, 0.05f), Vector3(0.55f, 0.18f, 0.75f) };

            for (int i = 0; i < 5; ++i)
            {
                const float angle = b.Random() * 2.0f * Pi;
                const Vector3 base(std::cos(angle) * 0.12f, 0.0f, std::sin(angle) * 0.12f);
                const float height = 0.3f + b.Random() * 0.2f;
                b.Blade(base, b.Random() * 2.0f * Pi, height, 0.03f, 0.05f, Vector3(0.05f, 0.14f, 0.03f), Vector3(0.12f, 0.3f, 0.05f));
                // Flor: bolinha achatada no alto.
                b.Blob(base + Vector3(0.0f, height, 0.0f), 0.06f, 0.5f, 0.1f, 3, 6, colors[i % 3] * 0.7f, colors[i % 3]);
            }

            for (int i = 0; i < 4; ++i)
            {
                b.Blade(Vector3(0.0f, 0.0f, 0.0f), b.Random() * 2.0f * Pi, 0.25f, 0.06f, 0.12f, Vector3(0.05f, 0.12f, 0.02f), Vector3(0.2f, 0.4f, 0.07f));
            }

            outHeight = 0.5f;
            break;
        }
        case Terrain::FoliageShape::Pine:
        {
            b.Cone(Vector3(0.0f, 0.0f, 0.0f), 0.22f, 0.12f, 1.6f, 7, bark, barkLight, false);
            const float levels[4][3] = { { 1.0f, 1.9f, 2.2f }, { 2.4f, 1.5f, 1.9f }, { 3.6f, 1.1f, 1.7f }, { 4.7f, 0.7f, 1.6f } };

            for (const auto& level : levels)
            {
                const float shade = 0.85f + b.Random() * 0.3f;
                b.Cone(Vector3(0.0f, level[0], 0.0f), level[1], 0.0f, level[2], 9,
                       Vector3(0.02f, 0.08f, 0.03f) * shade, Vector3(0.07f, 0.22f, 0.07f) * shade, true);
            }

            outHeight = 6.3f;
            break;
        }
        case Terrain::FoliageShape::Tree:
        {
            b.Cone(Vector3(0.0f, 0.0f, 0.0f), 0.25f, 0.14f, 2.4f, 7, bark, barkLight, false);
            // Galhos curtos subindo para a copa.
            b.Cone(Vector3(0.0f, 1.8f, 0.0f), 0.1f, 0.05f, 1.0f, 5, bark, barkLight, false);
            const Vector3 dark(0.04f, 0.12f, 0.02f);
            const Vector3 light(0.22f, 0.42f, 0.07f);
            b.Blob(Vector3(0.0f, 3.4f, 0.0f), 1.6f, 0.85f, 0.18f, 7, 10, dark, light);
            b.Blob(Vector3(0.9f, 2.9f, 0.3f), 1.0f, 0.8f, 0.2f, 6, 8, dark, light * 0.9f);
            b.Blob(Vector3(-0.7f, 3.0f, -0.5f), 1.1f, 0.8f, 0.2f, 6, 8, dark, light * 0.95f);
            b.Blob(Vector3(0.2f, 4.3f, -0.2f), 0.9f, 0.85f, 0.2f, 6, 8, dark, light * 1.1f);
            outHeight = 5.2f;
            break;
        }
        case Terrain::FoliageShape::Bush:
        {
            const Vector3 dark(0.03f, 0.1f, 0.02f);
            const Vector3 light(0.16f, 0.34f, 0.06f);
            b.Blob(Vector3(0.0f, 0.45f, 0.0f), 0.7f, 0.7f, 0.22f, 6, 9, dark, light);
            b.Blob(Vector3(0.5f, 0.35f, 0.2f), 0.45f, 0.75f, 0.25f, 5, 8, dark, light * 0.9f);
            b.Blob(Vector3(-0.4f, 0.32f, -0.3f), 0.5f, 0.75f, 0.25f, 5, 8, dark, light * 1.05f);
            outHeight = 1.0f;
            break;
        }
        case Terrain::FoliageShape::Rock:
        {
            b.Blob(Vector3(0.0f, 0.1f, 0.0f), 0.6f, 0.6f, 0.25f, 5, 7, Vector3(0.12f, 0.115f, 0.11f), Vector3(0.32f, 0.31f, 0.29f));
            b.Blob(Vector3(0.45f, 0.0f, 0.25f), 0.3f, 0.6f, 0.3f, 4, 6, Vector3(0.11f, 0.1f, 0.1f), Vector3(0.28f, 0.27f, 0.25f));
            outHeight = 0.6f;
            break;
        }
        case Terrain::FoliageShape::Model:
        default:
            b.Blob(Vector3(0.0f, 0.5f, 0.0f), 0.5f, 1.0f, 0.0f, 6, 8, Vector3(0.5f, 0.0f, 0.5f), Vector3(1.0f, 0.2f, 1.0f));
            outHeight = 1.0f;
            break;
        }

        return b.Build();
    }
}
