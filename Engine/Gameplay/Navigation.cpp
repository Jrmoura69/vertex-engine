#include "Navigation.h"

#include "../Physics/PhysicsTypes.h"
#include "../Rendering/Mesh.h"
#include "../Scenes/GameObject.h"
#include "../Scenes/Scene.h"
#include "../Scenes/Terrain.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <deque>
#include <limits>
#include <queue>

namespace Vertex
{
    namespace
    {
        // Objetos que a navegacao ignora: se movem ou nao bloqueiam.
        bool Ignored(const GameObject* object)
        {
            if (!object) return true;
            const BodyType type = object->GetBody().type;
            return type == BodyType::Dynamic || type == BodyType::Character || object->GetCollider().isTrigger;
        }

        // Raycast que atravessa os objetos ignorados.
        bool SolidRay(Scene& scene, Vector3 origin, const Vector3& direction, float maxDistance, RaycastHit& hit)
        {
            const GameObject* skip = nullptr;

            for (int tries = 0; tries < 8 && maxDistance > 0.0f; ++tries)
            {
                if (!scene.Raycast(origin, direction, maxDistance, hit, skip, false))
                {
                    return false;
                }

                if (!Ignored(hit.object))
                {
                    return true;
                }

                // Continua do outro lado do objeto ignorado.
                const float advance = hit.distance + 0.01f;
                origin = origin + direction * advance;
                maxDistance -= advance;
                skip = hit.object;
            }

            return false;
        }

        // Caixa (no mundo) dos objetos com colisor parado.
        bool StaticBounds(const Scene& scene, Vector3& outMin, Vector3& outMax)
        {
            bool any = false;
            outMin = Vector3(std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max());
            outMax = outMin * -1.0f;

            auto add = [&](const Vector3& p)
            {
                outMin = Vector3(std::min(outMin.x, p.x), std::min(outMin.y, p.y), std::min(outMin.z, p.z));
                outMax = Vector3(std::max(outMax.x, p.x), std::max(outMax.y, p.y), std::max(outMax.z, p.z));
                any = true;
            };

            for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
            {
                const GameObject* object = scene.GetGameObject(i);

                if (!object || !object->IsActiveInHierarchy())
                {
                    continue;
                }

                // Terreno: a fisica usa o relevo dele (centrado no objeto).
                if (object->HasTerrain())
                {
                    const Terrain& terrain = object->GetTerrain();
                    const float half = terrain.size * 0.5f;
                    const Matrix4 world = object->GetWorldMatrix();

                    for (int c = 0; c < 8; ++c)
                    {
                        add(world.TransformPoint(Vector3(c & 1 ? half : -half, c & 2 ? terrain.maxHeight : 0.0f, c & 4 ? half : -half)));
                    }

                    continue;
                }

                if (!object->HasCollider() || Ignored(object))
                {
                    continue;
                }

                const Matrix4 world = object->GetWorldMatrix();
                const Collider& collider = object->GetCollider();
                const Mesh* mesh = object->GetMesh();

                // Caixa local do colisor (antes da escala; a matriz do mundo aplica escala e giro).
                Vector3 lo, hi;

                switch (collider.shape)
                {
                case ColliderShape::Box:
                    lo = collider.offset - collider.halfExtents;
                    hi = collider.offset + collider.halfExtents;
                    break;
                case ColliderShape::Sphere:
                    lo = collider.offset - Vector3(collider.radius, collider.radius, collider.radius);
                    hi = collider.offset + Vector3(collider.radius, collider.radius, collider.radius);
                    break;
                case ColliderShape::Capsule:
                case ColliderShape::Cylinder:
                {
                    const float h = collider.halfHeight + (collider.shape == ColliderShape::Capsule ? collider.radius : 0.0f);
                    lo = collider.offset - Vector3(collider.radius, h, collider.radius);
                    hi = collider.offset + Vector3(collider.radius, h, collider.radius);
                    break;
                }
                default:
                    if (!mesh || mesh->GetVertexCount() == 0) continue;
                    lo = Vector3(std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max());
                    hi = lo * -1.0f;

                    for (const auto& vertex : mesh->GetVertices())
                    {
                        lo = Vector3(std::min(lo.x, vertex.position.x), std::min(lo.y, vertex.position.y), std::min(lo.z, vertex.position.z));
                        hi = Vector3(std::max(hi.x, vertex.position.x), std::max(hi.y, vertex.position.y), std::max(hi.z, vertex.position.z));
                    }
                    break;
                }

                for (int c = 0; c < 8; ++c)
                {
                    add(world.TransformPoint(Vector3(c & 1 ? hi.x : lo.x, c & 2 ? hi.y : lo.y, c & 4 ? hi.z : lo.z)));
                }
            }

            return any;
        }
    }

    void NavigationGrid::Clear()
    {
        cells.clear();
        width = depth = 0;
        walkableCount = 0;
        built = false;
    }

    bool NavigationGrid::Build(Scene& scene, const NavigationSettings& settings)
    {
        const auto start = std::chrono::steady_clock::now();
        Clear();

        Vector3 lo = settings.boundsMin;
        Vector3 hi = settings.boundsMax;

        if (settings.autoBounds && !StaticBounds(scene, lo, hi))
        {
            return false;
        }

        // Margem e limite de tamanho (celula cresce se a area for enorme).
        lo = lo - Vector3(0.5f, 0.5f, 0.5f);
        hi = hi + Vector3(0.5f, settings.agentHeight + 0.5f, 0.5f);
        cellSize = std::max(0.05f, settings.cellSize);
        const float largest = std::max(hi.x - lo.x, hi.z - lo.z);
        cellSize = std::max(cellSize, largest / static_cast<float>(MaxCellsPerSide));
        maxStep = std::max(0.0f, settings.maxStep);

        width = std::max(1, static_cast<int>(std::ceil((hi.x - lo.x) / cellSize)));
        depth = std::max(1, static_cast<int>(std::ceil((hi.z - lo.z) / cellSize)));
        origin = Vector3(lo.x, 0.0f, lo.z);
        cells.assign(static_cast<size_t>(width) * static_cast<size_t>(depth), Cell());

        scene.PrepareQueries();   // sincroniza a fisica uma vez so

        const float top = hi.y + 1.0f;
        const float drop = top - lo.y + 1.0f;
        const float minUp = std::cos(settings.maxSlope * 3.14159265f / 180.0f);
        const Vector3 down(0.0f, -1.0f, 0.0f);
        const Vector3 up(0.0f, 1.0f, 0.0f);

        // 1) Chao, inclinacao e espaco livre de cada celula.
        for (int z = 0; z < depth; ++z)
        {
            for (int x = 0; x < width; ++x)
            {
                Cell& cell = cells[static_cast<size_t>(Index(x, z))];
                const Vector3 center = CellCenter(x, z);
                RaycastHit hit;

                if (!SolidRay(scene, Vector3(center.x, top, center.z), down, drop, hit))
                {
                    continue;
                }

                cell.ground = true;
                cell.height = hit.point.y;

                if (hit.normal.y < minUp)
                {
                    continue;   // inclinado demais
                }

                RaycastHit ceiling;
                const float clearance = std::max(0.1f, settings.agentHeight - 0.05f);

                if (SolidRay(scene, Vector3(center.x, cell.height + 0.05f, center.z), up, clearance, ceiling))
                {
                    continue;   // teto baixo
                }

                cell.walkable = true;
            }
        }

        // 2) Passagens entre vizinhas (degrau + nada no meio).
        auto link = [&](int x, int z, int dx, int dz, Edge forward, Edge backward)
        {
            const int nx = x + dx;
            const int nz = z + dz;
            if (nx < 0 || nz < 0 || nx >= width || nz >= depth) return;

            Cell& a = cells[static_cast<size_t>(Index(x, z))];
            Cell& b = cells[static_cast<size_t>(Index(nx, nz))];
            if (!a.walkable || !b.walkable || std::fabs(a.height - b.height) > maxStep + 0.001f) return;

            const float y = std::max(a.height, b.height) + std::max(maxStep, 0.2f) + 0.05f;
            const Vector3 from = CellCenter(x, z);
            const Vector3 direction(static_cast<float>(dx), 0.0f, static_cast<float>(dz));
            RaycastHit hit;

            if (SolidRay(scene, Vector3(from.x, y, from.z), direction, cellSize, hit))
            {
                return;   // parede fina entre as duas
            }

            a.edges |= forward;
            b.edges |= backward;
        };

        for (int z = 0; z < depth; ++z)
        {
            for (int x = 0; x < width; ++x)
            {
                link(x, z, 1, 0, PosX, NegX);
                link(x, z, 0, 1, PosZ, NegZ);
            }
        }

        // 3) Afasta das bordas pelo raio do agente: distancia (em metros)
        //    de cada celula ate a borda mais perto, por busca em largura.
        std::vector<float> distance(cells.size(), std::numeric_limits<float>::max());
        std::deque<int> queue;

        for (int z = 0; z < depth; ++z)
        {
            for (int x = 0; x < width; ++x)
            {
                const int i = Index(x, z);
                const Cell& cell = cells[static_cast<size_t>(i)];

                if (cell.walkable && cell.edges != (PosX | NegX | PosZ | NegZ))
                {
                    distance[static_cast<size_t>(i)] = cellSize * 0.5f;   // do centro ate a borda
                    queue.push_back(i);
                }
            }
        }

        while (!queue.empty())
        {
            const int i = queue.front();
            queue.pop_front();
            const int x = i % width;
            const int z = i / width;
            const Cell& cell = cells[static_cast<size_t>(i)];
            const Edge edges[4] = { PosX, NegX, PosZ, NegZ };
            const int dxs[4] = { 1, -1, 0, 0 };
            const int dzs[4] = { 0, 0, 1, -1 };

            for (int k = 0; k < 4; ++k)
            {
                if (!(cell.edges & edges[k])) continue;
                const int n = Index(x + dxs[k], z + dzs[k]);
                const float candidate = distance[static_cast<size_t>(i)] + cellSize;

                if (candidate < distance[static_cast<size_t>(n)])
                {
                    distance[static_cast<size_t>(n)] = candidate;
                    queue.push_back(n);
                }
            }
        }

        const float radius = std::max(0.0f, settings.agentRadius);

        for (size_t i = 0; i < cells.size(); ++i)
        {
            if (cells[i].walkable && distance[i] < radius - 0.001f)
            {
                cells[i].walkable = false;
            }
        }

        // Passagens so entre celulas que continuaram andaveis.
        walkableCount = 0;

        for (int z = 0; z < depth; ++z)
        {
            for (int x = 0; x < width; ++x)
            {
                Cell& cell = cells[static_cast<size_t>(Index(x, z))];

                if (!cell.walkable)
                {
                    cell.edges = 0;
                    continue;
                }

                ++walkableCount;
                if ((cell.edges & PosX) && !cells[static_cast<size_t>(Index(x + 1, z))].walkable) cell.edges &= ~PosX;
                if ((cell.edges & NegX) && !cells[static_cast<size_t>(Index(x - 1, z))].walkable) cell.edges &= ~NegX;
                if ((cell.edges & PosZ) && !cells[static_cast<size_t>(Index(x, z + 1))].walkable) cell.edges &= ~PosZ;
                if ((cell.edges & NegZ) && !cells[static_cast<size_t>(Index(x, z - 1))].walkable) cell.edges &= ~NegZ;
            }
        }

        built = walkableCount > 0;
        buildMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
        return built;
    }

    // ------------------------------------------------------------------

    Vector3 NavigationGrid::CellCenter(int x, int z) const
    {
        const float h = (x >= 0 && z >= 0 && x < width && z < depth) ? cells[static_cast<size_t>(Index(x, z))].height : 0.0f;
        return Vector3(origin.x + (static_cast<float>(x) + 0.5f) * cellSize, h, origin.z + (static_cast<float>(z) + 0.5f) * cellSize);
    }

    bool NavigationGrid::CellWalkable(int x, int z) const
    {
        return x >= 0 && z >= 0 && x < width && z < depth && cells[static_cast<size_t>(Index(x, z))].walkable;
    }

    float NavigationGrid::CellHeight(int x, int z) const
    {
        return CellWalkable(x, z) ? cells[static_cast<size_t>(Index(x, z))].height : 0.0f;
    }

    bool NavigationGrid::CellOf(const Vector3& point, int& x, int& z) const
    {
        if (!built) return false;
        x = static_cast<int>(std::floor((point.x - origin.x) / cellSize));
        z = static_cast<int>(std::floor((point.z - origin.z) / cellSize));
        return x >= 0 && z >= 0 && x < width && z < depth;
    }

    bool NavigationGrid::IsWalkable(const Vector3& point) const
    {
        int x = 0, z = 0;
        return CellOf(point, x, z) && cells[static_cast<size_t>(Index(x, z))].walkable;
    }

    bool NavigationGrid::GroundHeight(const Vector3& point, float& outHeight) const
    {
        int x = 0, z = 0;
        if (!CellOf(point, x, z) || !cells[static_cast<size_t>(Index(x, z))].walkable) return false;
        outHeight = cells[static_cast<size_t>(Index(x, z))].height;
        return true;
    }

    bool NavigationGrid::ClosestWalkable(const Vector3& point, Vector3& outPoint, float maxDistance) const
    {
        if (!built) return false;

        int cx = static_cast<int>(std::floor((point.x - origin.x) / cellSize));
        int cz = static_cast<int>(std::floor((point.z - origin.z) / cellSize));

        if (CellWalkable(cx, cz))
        {
            outPoint = Vector3(point.x, CellHeight(cx, cz), point.z);
            return true;
        }

        const int rings = std::max(1, static_cast<int>(std::ceil(maxDistance / cellSize)));
        float best = std::numeric_limits<float>::max();
        bool found = false;

        // Anel por anel: o primeiro anel com celula andavel tem a mais perto (aprox.).
        for (int r = 1; r <= rings && !found; ++r)
        {
            for (int dz = -r; dz <= r; ++dz)
            {
                for (int dx = -r; dx <= r; ++dx)
                {
                    if (std::abs(dx) != r && std::abs(dz) != r) continue;
                    if (!CellWalkable(cx + dx, cz + dz)) continue;

                    const Vector3 c = CellCenter(cx + dx, cz + dz);
                    const float d = (c.x - point.x) * (c.x - point.x) + (c.z - point.z) * (c.z - point.z);

                    if (d < best && d <= maxDistance * maxDistance + cellSize * cellSize)
                    {
                        best = d;
                        outPoint = c;
                        found = true;
                    }
                }
            }
        }

        return found;
    }

    bool NavigationGrid::Connected(int x, int z, int dx, int dz) const
    {
        const auto has = [this](int cx, int cz, std::uint8_t edge)
        {
            return cx >= 0 && cz >= 0 && cx < width && cz < depth && (cells[static_cast<size_t>(Index(cx, cz))].edges & edge) != 0;
        };

        const std::uint8_t ex = dx > 0 ? PosX : NegX;
        const std::uint8_t ez = dz > 0 ? PosZ : NegZ;

        if (dz == 0) return has(x, z, ex);
        if (dx == 0) return has(x, z, ez);

        // Diagonal: os dois caminhos em "L" precisam estar abertos (nao corta canto).
        return has(x, z, ex) && has(x + dx, z, ez) && has(x, z, ez) && has(x, z + dz, ex);
    }

    // Da para ir em linha reta de a ate b pela grade?
    bool NavigationGrid::StraightWalkable(const Vector3& a, const Vector3& b) const
    {
        int x = 0, z = 0, tx = 0, tz = 0;
        if (!CellOf(a, x, z) || !CellOf(b, tx, tz)) return false;

        // Percorre as celulas cruzadas pelo segmento (passo a passo, sem pular cantos).
        const float dx = b.x - a.x;
        const float dz = b.z - a.z;
        const int stepX = dx > 0 ? 1 : -1;
        const int stepZ = dz > 0 ? 1 : -1;
        const float invX = std::fabs(dx) > 1e-6f ? 1.0f / std::fabs(dx) : std::numeric_limits<float>::max();
        const float invZ = std::fabs(dz) > 1e-6f ? 1.0f / std::fabs(dz) : std::numeric_limits<float>::max();
        const float nextX = origin.x + static_cast<float>(x + (stepX > 0 ? 1 : 0)) * cellSize;
        const float nextZ = origin.z + static_cast<float>(z + (stepZ > 0 ? 1 : 0)) * cellSize;
        float tMaxX = std::fabs(dx) > 1e-6f ? std::fabs(nextX - a.x) * invX : std::numeric_limits<float>::max();
        float tMaxZ = std::fabs(dz) > 1e-6f ? std::fabs(nextZ - a.z) * invZ : std::numeric_limits<float>::max();
        const float tDeltaX = cellSize * invX;
        const float tDeltaZ = cellSize * invZ;

        for (int guard = 0; guard < width + depth + 4; ++guard)
        {
            if (x == tx && z == tz) return true;

            if (std::fabs(tMaxX - tMaxZ) < 1e-5f)
            {
                if (!Connected(x, z, stepX, stepZ)) return false;   // passa exatamente pelo canto
                x += stepX;
                z += stepZ;
                tMaxX += tDeltaX;
                tMaxZ += tDeltaZ;
            }
            else if (tMaxX < tMaxZ)
            {
                if (!Connected(x, z, stepX, 0)) return false;
                x += stepX;
                tMaxX += tDeltaX;
            }
            else
            {
                if (!Connected(x, z, 0, stepZ)) return false;
                z += stepZ;
                tMaxZ += tDeltaZ;
            }
        }

        return false;
    }

    bool NavigationGrid::FindPath(const Vector3& from, const Vector3& to, std::vector<Vector3>& outPath) const
    {
        outPath.clear();
        Vector3 start, goal;

        if (!ClosestWalkable(from, start, 3.0f) || !ClosestWalkable(to, goal, 3.0f))
        {
            return false;
        }

        int sx = 0, sz = 0, gx = 0, gz = 0;
        CellOf(start, sx, sz);
        CellOf(goal, gx, gz);

        const int startIndex = Index(sx, sz);
        const int goalIndex = Index(gx, gz);

        if (startIndex == goalIndex)
        {
            outPath.push_back(goal);
            return true;
        }

        // A* com 8 vizinhos; custo = distancia (com altura), heuristica octil.
        const size_t count = cells.size();
        std::vector<float> cost(count, std::numeric_limits<float>::max());
        std::vector<int> parent(count, -1);
        std::vector<std::uint8_t> closed(count, 0);
        using Node = std::pair<float, int>;
        std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;

        auto heuristic = [&](int i)
        {
            const float ax = static_cast<float>(std::abs(i % width - gx));
            const float az = static_cast<float>(std::abs(i / width - gz));
            return cellSize * (std::max(ax, az) + 0.41421356f * std::min(ax, az));
        };

        cost[static_cast<size_t>(startIndex)] = 0.0f;
        open.push({ heuristic(startIndex), startIndex });
        bool reached = false;
        const int dxs[8] = { 1, -1, 0, 0, 1, 1, -1, -1 };
        const int dzs[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };

        while (!open.empty())
        {
            const int current = open.top().second;
            open.pop();

            if (closed[static_cast<size_t>(current)]) continue;
            closed[static_cast<size_t>(current)] = 1;

            if (current == goalIndex)
            {
                reached = true;
                break;
            }

            const int x = current % width;
            const int z = current / width;
            const float h = cells[static_cast<size_t>(current)].height;

            for (int k = 0; k < 8; ++k)
            {
                if (!Connected(x, z, dxs[k], dzs[k])) continue;

                const int next = Index(x + dxs[k], z + dzs[k]);
                if (closed[static_cast<size_t>(next)]) continue;

                const float flat = (k < 4 ? 1.0f : 1.41421356f) * cellSize;
                const float rise = cells[static_cast<size_t>(next)].height - h;
                const float step = std::sqrt(flat * flat + rise * rise);
                const float candidate = cost[static_cast<size_t>(current)] + step;

                if (candidate < cost[static_cast<size_t>(next)])
                {
                    cost[static_cast<size_t>(next)] = candidate;
                    parent[static_cast<size_t>(next)] = current;
                    open.push({ candidate + heuristic(next), next });
                }
            }
        }

        if (!reached)
        {
            return false;
        }

        // Volta pelos pais: centro de cada celula.
        std::vector<Vector3> raw;

        for (int i = goalIndex; i != -1; i = parent[static_cast<size_t>(i)])
        {
            raw.push_back(CellCenter(i % width, i / width));
        }

        std::reverse(raw.begin(), raw.end());
        raw.front() = start;
        raw.back() = goal;

        // Estica: de cada ponto, pula para o mais distante visivel em linha reta.
        size_t anchor = 0;

        while (anchor < raw.size() - 1)
        {
            size_t farthest = anchor + 1;

            for (size_t j = raw.size() - 1; j > anchor + 1; --j)
            {
                if (StraightWalkable(raw[anchor], raw[j]))
                {
                    farthest = j;
                    break;
                }
            }

            outPath.push_back(raw[farthest]);
            anchor = farthest;
        }

        return true;
    }
}
