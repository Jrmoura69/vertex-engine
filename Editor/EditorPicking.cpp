#include "EditorPicking.h"

#include "Debug/TransformGizmo.h"
#include "Scenes/GameObject.h"
#include "Scenes/Scene.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace VertexEditor
{
    namespace EditorPicking
    {
        namespace
        {
            using Vertex::Vector3;

            // Raio contra caixa alinhada (metodo das "fatias"). t = entrada.
            bool RayBox(const Vector3& origin, const Vector3& direction, const Vector3& boxMin, const Vector3& boxMax, float& tEnter)
            {
                float tMin = 0.0f;
                float tMax = std::numeric_limits<float>::max();

                const float o[3] = { origin.x, origin.y, origin.z };
                const float d[3] = { direction.x, direction.y, direction.z };
                const float lo[3] = { boxMin.x, boxMin.y, boxMin.z };
                const float hi[3] = { boxMax.x, boxMax.y, boxMax.z };

                for (int axis = 0; axis < 3; ++axis)
                {
                    if (std::fabs(d[axis]) < 1e-12f)
                    {
                        if (o[axis] < lo[axis] || o[axis] > hi[axis])
                        {
                            return false;
                        }

                        continue;
                    }

                    float t1 = (lo[axis] - o[axis]) / d[axis];
                    float t2 = (hi[axis] - o[axis]) / d[axis];

                    if (t1 > t2)
                    {
                        std::swap(t1, t2);
                    }

                    tMin = std::max(tMin, t1);
                    tMax = std::min(tMax, t2);

                    if (tMin > tMax)
                    {
                        return false;
                    }
                }

                tEnter = tMin;
                return true;
            }

            // Moller-Trumbore, nos dois lados do triangulo (planos tem uma face so).
            bool RayTriangle(const Vector3& origin, const Vector3& direction, const Vector3& a, const Vector3& b, const Vector3& c, float& t)
            {
                const Vector3 edge1 = b - a;
                const Vector3 edge2 = c - a;
                const Vector3 p = direction.Cross(edge2);
                const float determinant = edge1.Dot(p);

                if (std::fabs(determinant) < 1e-12f)
                {
                    return false;
                }

                const float inverse = 1.0f / determinant;
                const Vector3 s = origin - a;
                const float u = s.Dot(p) * inverse;

                if (u < 0.0f || u > 1.0f)
                {
                    return false;
                }

                const Vector3 q = s.Cross(edge1);
                const float v = direction.Dot(q) * inverse;

                if (v < 0.0f || u + v > 1.0f)
                {
                    return false;
                }

                t = edge2.Dot(q) * inverse;
                return t > 0.0f;
            }
        }

        // Travado (ele ou um pai): nao seleciona clicando na cena.
        bool LockedInHierarchy(const Vertex::GameObject& object)
        {
            for (const Vertex::GameObject* current = &object; current; current = current->GetParent())
            {
                if (current->IsLocked()) return true;
            }

            return false;
        }

        bool Pick(Vertex::Scene& scene, const Vector3& origin, const Vector3& direction, Hit& outHit)
        {
            float best = std::numeric_limits<float>::max();
            Vertex::GameObject* bestObject = nullptr;

            for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
            {
                Vertex::GameObject* object = scene.GetGameObject(i);

                if (!object || !object->IsActiveInHierarchy() || !object->HasMesh() || LockedInHierarchy(*object))
                {
                    continue;
                }

                const Vertex::Mesh* mesh = object->GetMesh();
                Vector3 boundsMin;
                Vector3 boundsMax;

                if (!mesh || !mesh->GetBounds(boundsMin, boundsMax))
                {
                    continue;
                }

                Vertex::Matrix4 inverse;

                if (!Vertex::TransformGizmo::Inverse(object->GetWorldMatrix(), inverse))
                {
                    continue;
                }

                // Raio no espaco do objeto. A direcao nao e normalizada de
                // proposito: assim o "t" continua sendo a distancia no mundo.
                const Vector3 localOrigin = inverse.TransformPoint(origin);
                const Vector3 localDirection = inverse.TransformDirection(direction);

                // Folga para planos (caixa com espessura zero).
                const Vector3 pad(1e-4f, 1e-4f, 1e-4f);
                float tBox = 0.0f;

                if (!RayBox(localOrigin, localDirection, boundsMin - pad, boundsMax + pad, tBox) || tBox >= best)
                {
                    continue;
                }

                const std::vector<Vertex::Vertex>& vertices = mesh->GetVertices();
                const std::vector<unsigned int>& indices = mesh->GetIndices();

                for (size_t k = 0; k + 2 < indices.size(); k += 3)
                {
                    if (indices[k] >= vertices.size() || indices[k + 1] >= vertices.size() || indices[k + 2] >= vertices.size())
                    {
                        continue;
                    }

                    float t = 0.0f;

                    if (RayTriangle(localOrigin, localDirection,
                                    vertices[indices[k]].position,
                                    vertices[indices[k + 1]].position,
                                    vertices[indices[k + 2]].position, t) && t < best)
                    {
                        best = t;
                        bestObject = object;
                    }
                }
            }

            // Luzes e particulas (sem malha): uma bolinha clicavel de 0,3 m no simbolo.
            for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
            {
                Vertex::GameObject* object = scene.GetGameObject(i);

                if (!object || !(object->HasLight() || object->HasParticles()) || object->HasMesh() || !object->IsActiveInHierarchy() ||
                    LockedInHierarchy(*object))
                {
                    continue;
                }

                const Vector3 toCenter = object->GetWorldPosition() - origin;
                const float along = toCenter.Dot(direction);
                const float squared = toCenter.LengthSquared() - along * along;
                const float radius = 0.3f;

                if (along > 0.0f && squared <= radius * radius)
                {
                    const float t = along - std::sqrt(radius * radius - squared);

                    if (t < best)
                    {
                        best = t;
                        bestObject = object;
                    }
                }
            }

            if (!bestObject)
            {
                return false;
            }

            outHit.object = bestObject;
            outHit.distance = best;
            outHit.point = origin + direction * best;
            return true;
        }

        bool RayPlaneY(const Vector3& origin, const Vector3& direction, float height, Vector3& outPoint)
        {
            if (std::fabs(direction.y) < 1e-6f)
            {
                return false;
            }

            const float t = (height - origin.y) / direction.y;

            if (t <= 0.0f)
            {
                return false;
            }

            outPoint = origin + direction * t;
            return true;
        }

        bool IsDescendantOf(const Vertex::GameObject& object, const Vertex::GameObject& ancestor)
        {
            for (const Vertex::GameObject* current = &object; current; current = current->GetParent())
            {
                if (current == &ancestor)
                {
                    return true;
                }
            }

            return false;
        }

        std::vector<const Vertex::GameObject*> CollectWithChildren(const Vertex::Scene& scene, const Vertex::GameObject& root)
        {
            std::vector<const Vertex::GameObject*> result;

            for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
            {
                const Vertex::GameObject* object = scene.GetGameObject(i);

                if (object && IsDescendantOf(*object, root))
                {
                    result.push_back(object);
                }
            }

            return result;
        }

        bool WorldBounds(const Vertex::Scene& scene, const Vertex::GameObject& root, Vector3& outMin, Vector3& outMax)
        {
            bool any = false;
            const float big = std::numeric_limits<float>::max();
            outMin = Vector3(big, big, big);
            outMax = Vector3(-big, -big, -big);

            for (const Vertex::GameObject* object : CollectWithChildren(scene, root))
            {
                const Vertex::Mesh* mesh = object->GetMesh();
                Vector3 localMin;
                Vector3 localMax;

                if (!object->HasMesh() || !mesh || !mesh->GetBounds(localMin, localMax))
                {
                    continue;
                }

                const Vertex::Matrix4 world = object->GetWorldMatrix();

                for (int corner = 0; corner < 8; ++corner)
                {
                    const Vector3 local(
                        (corner & 1) ? localMax.x : localMin.x,
                        (corner & 2) ? localMax.y : localMin.y,
                        (corner & 4) ? localMax.z : localMin.z);

                    const Vector3 p = world.TransformPoint(local);

                    outMin = Vector3(std::min(outMin.x, p.x), std::min(outMin.y, p.y), std::min(outMin.z, p.z));
                    outMax = Vector3(std::max(outMax.x, p.x), std::max(outMax.y, p.y), std::max(outMax.z, p.z));
                }

                any = true;
            }

            return any;
        }

        Vertex::GameObject* ChooseSelection(Vertex::GameObject& hit, const Vertex::GameObject* currentSelection)
        {
            // Caminho do topo ate a parte clicada.
            std::vector<Vertex::GameObject*> path;

            for (Vertex::GameObject* current = &hit; current; current = current->GetParent())
            {
                path.insert(path.begin(), current);
            }

            if (currentSelection)
            {
                for (size_t i = 0; i + 1 < path.size(); ++i)
                {
                    if (path[i] == currentSelection)
                    {
                        return path[i + 1];
                    }
                }

                if (path.back() == currentSelection)
                {
                    return path.back();
                }
            }

            return path.front();
        }
    }
}
