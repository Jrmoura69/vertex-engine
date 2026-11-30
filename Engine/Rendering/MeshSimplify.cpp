#include "MeshSimplify.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>

namespace Vertex
{
    namespace
    {
        // Direcao da normal em 14 grupos (6 faces + 8 cantos de um cubo).
        int NormalBucket(const Vector3& n)
        {
            const float ax = std::fabs(n.x), ay = std::fabs(n.y), az = std::fabs(n.z);
            const float m = std::max(ax, std::max(ay, az));
            if (m <= 0.0f) return 0;
            // Perto de um eixo: grupo da face; senao: canto.
            if (ax > 0.8f * m && ay < 0.55f * m && az < 0.55f * m) return n.x > 0 ? 1 : 2;
            if (ay > 0.8f * m && ax < 0.55f * m && az < 0.55f * m) return n.y > 0 ? 3 : 4;
            if (az > 0.8f * m && ax < 0.55f * m && ay < 0.55f * m) return n.z > 0 ? 5 : 6;
            return 7 + (n.x > 0 ? 1 : 0) + (n.y > 0 ? 2 : 0) + (n.z > 0 ? 4 : 0);
        }

        Mesh Cluster(const Mesh& source, float cell, const Vector3& minimum)
        {
            const std::vector<::Vertex::Vertex>& vertices = source.GetVertices();
            const std::vector<unsigned int>& indices = source.GetIndices();

            struct Accum
            {
                Vector3 position = Vector3(0, 0, 0);
                Vector3 normal = Vector3(0, 0, 0);
                Vector3 color = Vector3(0, 0, 0);
                float u = 0.0f, v = 0.0f;
                float count = 0.0f;
                unsigned int representative = 0;
                unsigned int output = 0;
            };

            std::unordered_map<std::uint64_t, unsigned int> keyToCluster;
            std::vector<Accum> clusters;
            std::vector<unsigned int> vertexCluster(vertices.size());
            keyToCluster.reserve(vertices.size());

            for (size_t i = 0; i < vertices.size(); ++i)
            {
                const ::Vertex::Vertex& v = vertices[i];
                const std::uint64_t x = static_cast<std::uint64_t>(std::max(0.0f, std::floor((v.position.x - minimum.x) / cell))) & 0xFFFFF;
                const std::uint64_t y = static_cast<std::uint64_t>(std::max(0.0f, std::floor((v.position.y - minimum.y) / cell))) & 0xFFFFF;
                const std::uint64_t z = static_cast<std::uint64_t>(std::max(0.0f, std::floor((v.position.z - minimum.z) / cell))) & 0xFFFF;
                const std::uint64_t key = x | (y << 20) | (z << 40) | (static_cast<std::uint64_t>(NormalBucket(v.normal)) << 56);
                auto found = keyToCluster.find(key);
                unsigned int c;
                if (found == keyToCluster.end())
                {
                    c = static_cast<unsigned int>(clusters.size());
                    keyToCluster.emplace(key, c);
                    clusters.emplace_back();
                    clusters.back().representative = static_cast<unsigned int>(i);
                }
                else
                {
                    c = found->second;
                }

                Accum& a = clusters[c];
                a.position += v.position;
                a.normal += v.normal;
                a.color += v.color;
                a.u += v.texCoordU;
                a.v += v.texCoordV;
                a.count += 1.0f;
                vertexCluster[i] = c;
            }

            std::vector<::Vertex::Vertex> outVertices;
            outVertices.reserve(clusters.size());

            for (Accum& a : clusters)
            {
                ::Vertex::Vertex v = vertices[a.representative];   // ossos e pesos do representante
                const float inv = 1.0f / std::max(a.count, 1.0f);
                v.position = a.position * inv;
                const float length = a.normal.Length();
                v.normal = length > 1e-6f ? a.normal * (1.0f / length) : vertices[a.representative].normal;
                v.color = a.color * inv;
                v.texCoordU = a.u * inv;
                v.texCoordV = a.v * inv;
                a.output = static_cast<unsigned int>(outVertices.size());
                outVertices.push_back(v);
            }

            std::vector<unsigned int> outIndices;
            outIndices.reserve(indices.size());

            for (size_t t = 0; t + 2 < indices.size(); t += 3)
            {
                if (indices[t] >= vertices.size() || indices[t + 1] >= vertices.size() || indices[t + 2] >= vertices.size()) continue;
                const unsigned int a = clusters[vertexCluster[indices[t]]].output;
                const unsigned int b = clusters[vertexCluster[indices[t + 1]]].output;
                const unsigned int c = clusters[vertexCluster[indices[t + 2]]].output;
                if (a == b || b == c || a == c) continue;
                outIndices.push_back(a);
                outIndices.push_back(b);
                outIndices.push_back(c);
            }

            Mesh result;
            result.SetVertices(outVertices);
            result.SetIndices(outIndices);
            return result;
        }
    }

    namespace MeshSimplify
    {
        Mesh Simplify(const Mesh& source, float targetRatio)
        {
            const std::vector<::Vertex::Vertex>& vertices = source.GetVertices();
            const size_t triangles = source.GetIndices().size() / 3;
            targetRatio = std::clamp(targetRatio, 0.02f, 1.0f);

            if (vertices.empty() || triangles < 8 || targetRatio >= 0.999f)
            {
                return source;
            }

            Vector3 minimum = vertices[0].position;
            Vector3 maximum = vertices[0].position;

            for (const ::Vertex::Vertex& v : vertices)
            {
                minimum = Vector3(std::min(minimum.x, v.position.x), std::min(minimum.y, v.position.y), std::min(minimum.z, v.position.z));
                maximum = Vector3(std::max(maximum.x, v.position.x), std::max(maximum.y, v.position.y), std::max(maximum.z, v.position.z));
            }

            const Vector3 size = maximum - minimum;
            const float extent = std::max(size.x, std::max(size.y, size.z));

            if (extent <= 0.0f)
            {
                return source;
            }

            // Procura o tamanho da grade (busca binaria em escala log).
            const size_t target = std::max<size_t>(4, static_cast<size_t>(static_cast<float>(triangles) * targetRatio));
            float low = extent / 2048.0f;   // celula pequena: quase nada muda
            float high = extent / 2.0f;     // celula enorme: quase nada sobra
            Mesh best;
            size_t bestDiff = SIZE_MAX;

            for (int iteration = 0; iteration < 12; ++iteration)
            {
                const float cell = std::sqrt(low * high);
                Mesh attempt = Cluster(source, cell, minimum);
                const size_t count = attempt.GetIndices().size() / 3;
                const size_t diff = count > target ? count - target : target - count;

                if (count >= 4 && diff < bestDiff)
                {
                    bestDiff = diff;
                    best = std::move(attempt);
                }

                if (count > target) low = cell; else high = cell;
                if (diff * 20 < target) break;   // a 5% do alvo: bom
            }

            return best.GetIndices().empty() ? source : best;
        }
    }
}
