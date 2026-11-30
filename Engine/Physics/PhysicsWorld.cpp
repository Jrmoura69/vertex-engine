// Fisica simples da propria engine. So e compilada quando a Jolt
// Physics esta desligada (cmake -DVERTEX_USE_JOLT=OFF).
#ifndef VERTEX_USE_JOLT

#include "PhysicsWorld.h"

#include "../Scenes/GameObject.h"

#include <algorithm>
#include <iostream>
#include <cmath>
#include <unordered_map>

namespace Vertex
{
    namespace
    {
        // Passo maximo da simulacao. Frames longos sao divididos em
        // varios passos pequenos (mais estavel, menos "atravessar parede").
        constexpr float MaxStep = 1.0f / 120.0f;
        constexpr int MaxSubSteps = 16;

        // Quantas vezes as colisoes sao resolvidas por passo
        // (mais = pilhas de objetos mais firmes).
        constexpr int SolverIterations = 4;

        // Penetracao toleravel: evita tremedeira em objetos apoiados.
        constexpr float Slop = 0.002f;

        // Abaixo desta velocidade de impacto nao ha quique
        // (senao objetos parados ficariam pulando por causa da gravidade).
        constexpr float BounceThreshold = 1.0f;

        constexpr float MaxSpeed = 150.0f;

        // Inclinacao minima da superficie para contar como "chao".
        constexpr float GroundNormalY = 0.6f;

        float Component(const Vector3& v, int axis)
        {
            return axis == 0 ? v.x : (axis == 1 ? v.y : v.z);
        }

        void SetComponent(Vector3& v, int axis, float value)
        {
            if (axis == 0) v.x = value;
            else if (axis == 1) v.y = value;
            else v.z = value;
        }

        bool BoundsOverlap(const WorldShape& a, const WorldShape& b)
        {
            return std::fabs(a.center.x - b.center.x) <= a.halfExtents.x + b.halfExtents.x &&
                   std::fabs(a.center.y - b.center.y) <= a.halfExtents.y + b.halfExtents.y &&
                   std::fabs(a.center.z - b.center.z) <= a.halfExtents.z + b.halfExtents.z;
        }

        // Todas as funcoes abaixo devolvem a normal apontando de B para A
        // e 'depth' = quanto um esta dentro do outro.

        bool SphereSphere(const WorldShape& a, const WorldShape& b, Vector3& normal, float& depth)
        {
            const Vector3 delta = a.center - b.center;
            const float radii = a.radius + b.radius;
            const float distanceSquared = delta.LengthSquared();

            if (distanceSquared >= radii * radii)
            {
                return false;
            }

            const float distance = std::sqrt(distanceSquared);

            normal = distance > 0.00001f ? delta / distance : Vector3(0.0f, 1.0f, 0.0f);
            depth = radii - distance;

            return true;
        }

        // Normal da CAIXA para a ESFERA.
        bool SphereBox(const WorldShape& sphere, const WorldShape& box, Vector3& normal, float& depth)
        {
            const Vector3 local = sphere.center - box.center;

            const Vector3 closest(
                std::clamp(local.x, -box.halfExtents.x, box.halfExtents.x),
                std::clamp(local.y, -box.halfExtents.y, box.halfExtents.y),
                std::clamp(local.z, -box.halfExtents.z, box.halfExtents.z)
            );

            const Vector3 delta = local - closest;
            const float distanceSquared = delta.LengthSquared();

            if (distanceSquared >= sphere.radius * sphere.radius)
            {
                return false;
            }

            if (distanceSquared > 0.0000001f)
            {
                const float distance = std::sqrt(distanceSquared);

                normal = delta / distance;
                depth = sphere.radius - distance;

                return true;
            }

            // Centro da esfera DENTRO da caixa: sai pela face mais proxima.
            int bestAxis = 1;
            float bestDistance = 1e30f;

            for (int axis = 0; axis < 3; ++axis)
            {
                const float toFace = Component(box.halfExtents, axis) - std::fabs(Component(local, axis));

                if (toFace < bestDistance)
                {
                    bestDistance = toFace;
                    bestAxis = axis;
                }
            }

            normal = Vector3(0.0f, 0.0f, 0.0f);
            SetComponent(normal, bestAxis, Component(local, bestAxis) >= 0.0f ? 1.0f : -1.0f);
            depth = sphere.radius + bestDistance;

            return true;
        }

        bool BoxBox(const WorldShape& a, const WorldShape& b, Vector3& normal, float& depth)
        {
            const Vector3 delta = a.center - b.center;

            int bestAxis = -1;
            float bestOverlap = 1e30f;

            for (int axis = 0; axis < 3; ++axis)
            {
                const float overlap =
                    Component(a.halfExtents, axis) + Component(b.halfExtents, axis) -
                    std::fabs(Component(delta, axis));

                if (overlap <= 0.0f)
                {
                    return false;
                }

                // Separa pelo eixo em que estao MENOS encaixados.
                if (overlap < bestOverlap)
                {
                    bestOverlap = overlap;
                    bestAxis = axis;
                }
            }

            normal = Vector3(0.0f, 0.0f, 0.0f);
            SetComponent(normal, bestAxis, Component(delta, bestAxis) >= 0.0f ? 1.0f : -1.0f);
            depth = bestOverlap;

            return true;
        }

        bool Collide(const WorldShape& a, const WorldShape& b, Vector3& normal, float& depth)
        {
            if (!BoundsOverlap(a, b))
            {
                return false;
            }

            const bool aSphere = a.shape == ColliderShape::Sphere;
            const bool bSphere = b.shape == ColliderShape::Sphere;

            if (aSphere && bSphere)
            {
                return SphereSphere(a, b, normal, depth);
            }

            if (aSphere)
            {
                return SphereBox(a, b, normal, depth);
            }

            if (bSphere)
            {
                if (!SphereBox(b, a, normal, depth))
                {
                    return false;
                }

                normal = -normal; // veio de A para B; queremos de B para A

                return true;
            }

            return BoxBox(a, b, normal, depth);
        }

        struct Item
        {
            GameObject* object = nullptr;
            RigidBody* body = nullptr;
            WorldShape shape;
            float inverseMass = 0.0f; // 0 = nao e empurrado
            bool trigger = false;
            bool movable = false;     // Dynamic ou Kinematic
            const GameObject* terrain = nullptr; // terreno: colide pela altura, nao pela caixa
        };

        // Objeto encostando no terreno? Normal aponta do outro para o terreno
        // quando 'terrainFirst' (mesma convencao do Collide: de b para a).
        bool CollideTerrain(const GameObject& terrainObject, const WorldShape& other, bool terrainFirst, Vector3& normal, float& depth)
        {
            float ground = 0.0f;

            if (!terrainObject.GetTerrainHeight(other.center.x, other.center.z, ground))
            {
                return false;
            }

            const float bottom = other.center.y - other.halfExtents.y;

            if (bottom >= ground)
            {
                return false;
            }

            depth = ground - bottom;
            normal = terrainFirst ? Vector3(0.0f, -1.0f, 0.0f) : Vector3(0.0f, 1.0f, 0.0f);
            return true;
        }

        void MoveItem(Item& item, const Vector3& delta)
        {
            item.shape.center += delta;
            item.object->GetTransform().position += delta;
        }
    }

    bool ComputeWorldShape(const GameObject& object, WorldShape& outShape)
    {
        const Collider& collider = object.GetCollider();

        if (collider.shape == ColliderShape::None)
        {
            return false;
        }

        const Matrix4 world = object.GetWorldMatrix();

        // A fisica simples so conhece caixa e esfera: capsula, cilindro
        // e malha viram a caixa que os envolve.
        Vector3 localCenter = collider.offset;
        Vector3 localHalf = collider.halfExtents;

        if (collider.shape == ColliderShape::Capsule)
        {
            localHalf = Vector3(collider.radius, collider.halfHeight + collider.radius, collider.radius);
        }
        else if (collider.shape == ColliderShape::Cylinder)
        {
            localHalf = Vector3(collider.radius, collider.halfHeight, collider.radius);
        }
        else if (collider.shape == ColliderShape::Mesh)
        {
            Vector3 minimum;
            Vector3 maximum;

            if (!object.HasMesh() || !object.GetMesh()->GetBounds(minimum, maximum))
            {
                return false;
            }

            localCenter = (minimum + maximum) * 0.5f;
            localHalf = (maximum - minimum) * 0.5f;
        }

        outShape.shape = collider.shape == ColliderShape::Sphere ? ColliderShape::Sphere : ColliderShape::Box;
        outShape.center = world.TransformPoint(localCenter);

        if (collider.shape == ColliderShape::Sphere)
        {
            const Vector3 scale = object.GetWorldScale();
            const float largest = std::max(scale.x, std::max(scale.y, scale.z));

            outShape.radius = collider.radius * largest;
            outShape.halfExtents = Vector3(outShape.radius, outShape.radius, outShape.radius);
        }
        else
        {
            // Caixa alinhada aos eixos que ENVOLVE a caixa do objeto,
            // mesmo que ele esteja girado e/ou escalado.
            const float* m = world.m;
            const Vector3& h = localHalf;

            outShape.radius = 0.0f;
            outShape.halfExtents = Vector3(
                std::fabs(m[0]) * h.x + std::fabs(m[4]) * h.y + std::fabs(m[8]) * h.z,
                std::fabs(m[1]) * h.x + std::fabs(m[5]) * h.y + std::fabs(m[9]) * h.z,
                std::fabs(m[2]) * h.x + std::fabs(m[6]) * h.y + std::fabs(m[10]) * h.z
            );
        }

        return true;
    }

    struct PhysicsWorld::Impl
    {
    };

    PhysicsWorld::PhysicsWorld() = default;
    PhysicsWorld::~PhysicsWorld() = default;

    const char* PhysicsWorld::GetBackendName()
    {
        return "Vertex (simples)";
    }

    void PhysicsWorld::Clear()
    {
        previousPairs.clear();
    }

    void PhysicsWorld::SetGravity(const Vector3& newGravity)
    {
        gravity = newGravity;
    }

    const Vector3& PhysicsWorld::GetGravity() const
    {
        return gravity;
    }

    void PhysicsWorld::Step(const ObjectList& objects, float deltaTime)
    {
        if (deltaTime <= 0.0f)
        {
            return;
        }

        // Juntas e veiculos so existem com a Jolt: avisa uma vez.
        if (!warnedJoints)
        {
            for (const auto& object : objects)
            {
                if (object->HasJoint() || object->HasVehicle())
                {
                    std::cerr << "Fisica simples: juntas e veiculos precisam da Jolt (VERTEX_USE_JOLT=ON); ignorados.\n";
                    warnedJoints = true;
                    break;
                }
            }
        }

        // ---- Junta os objetos que participam ----
        std::vector<Item> items;
        items.reserve(objects.size());

        for (const auto& object : objects)
        {
            if (!object->IsActiveInHierarchy())
            {
                continue;
            }

            Item item;

            if (!ComputeWorldShape(*object, item.shape))
            {
                continue;
            }

            item.object = object.get();
            item.body = &object->GetBody();

            if (object->HasTerrain() && object->GetBody().type == BodyType::Static)
            {
                item.terrain = object.get();
            }
            item.trigger = object->GetCollider().isTrigger;
            item.movable = item.body->type != BodyType::Static;

            if (item.body->type == BodyType::Dynamic || item.body->type == BodyType::Character)
            {
                item.inverseMass = 1.0f / std::max(item.body->mass, 0.0001f);
            }

            item.body->grounded = false;

            items.push_back(item);
        }

        std::set<PairKey> currentPairs;

        const int subSteps = std::clamp(
            static_cast<int>(std::ceil(deltaTime / MaxStep)), 1, MaxSubSteps
        );

        const float h = deltaTime / static_cast<float>(subSteps);

        for (int step = 0; step < subSteps; ++step)
        {
            // ---- Movimento ----
            for (Item& item : items)
            {
                RigidBody& body = *item.body;

                if (body.type == BodyType::Static)
                {
                    continue;
                }

                // (Na fisica simples o Character e um Dynamic que nao gira.)
                if (body.type == BodyType::Dynamic || body.type == BodyType::Character)
                {
                    body.velocity += gravity * (body.gravityScale * h);

                    if (body.linearDamping > 0.0f)
                    {
                        body.velocity *= 1.0f / (1.0f + body.linearDamping * h);
                    }

                    const float speed = body.velocity.Length();

                    if (speed > MaxSpeed)
                    {
                        body.velocity *= MaxSpeed / speed;
                    }
                }

                // Kinematic tambem anda pela propria velocidade
                // (sem gravidade), se voce definir uma.
                MoveItem(item, body.velocity * h);
            }

            // ---- Colisoes ----
            for (int iteration = 0; iteration < SolverIterations; ++iteration)
            {
                for (size_t i = 0; i < items.size(); ++i)
                {
                    for (size_t j = i + 1; j < items.size(); ++j)
                    {
                        Item& a = items[i];
                        Item& b = items[j];

                        // Dois objetos parados nunca "se encontram".
                        if (!a.movable && !b.movable)
                        {
                            continue;
                        }

                        Vector3 normal;
                        float depth = 0.0f;

                        bool touching = false;

                        if (a.terrain && !b.terrain)
                        {
                            touching = CollideTerrain(*a.terrain, b.shape, true, normal, depth);
                        }
                        else if (b.terrain && !a.terrain)
                        {
                            touching = CollideTerrain(*b.terrain, a.shape, false, normal, depth);
                        }
                        else
                        {
                            touching = Collide(a.shape, b.shape, normal, depth);
                        }

                        if (!touching)
                        {
                            continue;
                        }

                        const std::uint64_t idA = a.object->GetId();
                        const std::uint64_t idB = b.object->GetId();

                        currentPairs.emplace(std::min(idA, idB), std::max(idA, idB));

                        const float inverseMassSum = a.inverseMass + b.inverseMass;

                        // Gatilhos e pares sem corpo dinamico so geram evento.
                        if (a.trigger || b.trigger || inverseMassSum <= 0.0f)
                        {
                            continue;
                        }

                        // 1) Separa os dois (o mais leve anda mais).
                        const float correction = std::max(depth - Slop, 0.0f) / inverseMassSum;

                        MoveItem(a, normal * (correction * a.inverseMass));
                        MoveItem(b, normal * (-correction * b.inverseMass));

                        if (normal.y > GroundNormalY && a.inverseMass > 0.0f)
                        {
                            a.body->grounded = true;
                        }

                        if (normal.y < -GroundNormalY && b.inverseMass > 0.0f)
                        {
                            b.body->grounded = true;
                        }

                        // 2) Corrige as velocidades.
                        const Vector3 relative = a.body->velocity - b.body->velocity;
                        const float normalSpeed = relative.Dot(normal);

                        if (normalSpeed >= 0.0f)
                        {
                            continue; // ja estao se afastando
                        }

                        const float restitution = -normalSpeed > BounceThreshold
                            ? std::max(a.body->restitution, b.body->restitution)
                            : 0.0f;

                        const float impulse = -(1.0f + restitution) * normalSpeed / inverseMassSum;

                        a.body->velocity += normal * (impulse * a.inverseMass);
                        b.body->velocity -= normal * (impulse * b.inverseMass);

                        // 3) Atrito: freia o deslizamento ao longo da superficie.
                        const Vector3 tangentVelocity = relative - normal * normalSpeed;
                        const float tangentSpeed = tangentVelocity.Length();

                        if (tangentSpeed > 0.0001f)
                        {
                            const Vector3 tangent = tangentVelocity / tangentSpeed;

                            const float friction = std::sqrt(
                                std::max(a.body->friction, 0.0f) * std::max(b.body->friction, 0.0f)
                            );

                            const float frictionImpulse =
                                std::min(tangentSpeed / inverseMassSum, friction * impulse);

                            a.body->velocity -= tangent * (frictionImpulse * a.inverseMass);
                            b.body->velocity += tangent * (frictionImpulse * b.inverseMass);
                        }
                    }
                }
            }
        }

        // ---- Eventos de entrar / sair ----
        // Sao disparados so no fim, quando a simulacao ja terminou,
        // para o seu codigo poder mexer nos objetos a vontade.
        std::unordered_map<std::uint64_t, GameObject*> byId;

        for (const Item& item : items)
        {
            byId.emplace(item.object->GetId(), item.object);
        }

        std::vector<std::pair<GameObject*, GameObject*>> entered;
        std::vector<std::pair<GameObject*, GameObject*>> exited;

        for (const PairKey& pair : currentPairs)
        {
            if (previousPairs.find(pair) == previousPairs.end())
            {
                entered.emplace_back(byId[pair.first], byId[pair.second]);
            }
        }

        for (const PairKey& pair : previousPairs)
        {
            if (currentPairs.find(pair) != currentPairs.end())
            {
                continue;
            }

            // Se um dos dois foi destruido/desativado, nao ha quem avisar.
            auto first = byId.find(pair.first);
            auto second = byId.find(pair.second);

            if (first != byId.end() && second != byId.end())
            {
                exited.emplace_back(first->second, second->second);
            }
        }

        previousPairs = std::move(currentPairs);

        for (auto& pair : entered)
        {
            pair.first->NotifyCollisionEnter(*pair.second);
            pair.second->NotifyCollisionEnter(*pair.first);
        }

        for (auto& pair : exited)
        {
            pair.first->NotifyCollisionExit(*pair.second);
            pair.second->NotifyCollisionExit(*pair.first);
        }
    }

    bool PhysicsWorld::Raycast(
        const ObjectList& objects,
        const Vector3& origin,
        const Vector3& direction,
        float maxDistance,
        RaycastHit& outHit,
        const GameObject* ignore,
        bool syncFirst
    ) const
    {
        (void)syncFirst;
        const Vector3 dir = direction.Normalized();

        if (dir.LengthSquared() == 0.0f || maxDistance <= 0.0f)
        {
            return false;
        }

        bool found = false;
        float closest = maxDistance;

        for (const auto& object : objects)
        {
            if (object.get() == ignore ||
                !object->IsActiveInHierarchy() ||
                object->GetCollider().isTrigger)
            {
                continue;
            }

            // Terreno: segue o relevo (a caixa do colisor seria grosseira).
            // Anda pelo raio em passos de meia celula e refina por bissecao.
            if (object->HasTerrain())
            {
                const float step = std::max(0.05f, object->GetTerrain().Spacing() * 0.5f * std::max(object->GetWorldScale().x, 0.01f));
                float previous = 0.0f;
                float ground = 0.0f;
                const auto below = [&](float t)
                {
                    const Vector3 p = origin + dir * t;
                    return object->GetTerrainHeight(p.x, p.z, ground) && p.y <= ground;
                };

                if (below(0.0f))
                {
                    continue;   // comeca embaixo do terreno: nao conta
                }

                bool hit = false;
                const int steps = std::min(4000, static_cast<int>(std::ceil(closest / step)) + 1);

                for (int i = 1; i <= steps && !hit; ++i)
                {
                    const float t = std::min(closest, static_cast<float>(i) * step);

                    if (below(t))
                    {
                        float lo = previous;
                        float hi = t;

                        for (int k = 0; k < 16; ++k)
                        {
                            const float mid = (lo + hi) * 0.5f;
                            if (below(mid)) hi = mid; else lo = mid;
                        }

                        const Vector3 p = origin + dir * hi;
                        const float e = step * 0.5f;
                        float hx0 = 0.0f, hx1 = 0.0f, hz0 = 0.0f, hz1 = 0.0f;
                        Vector3 n(0.0f, 1.0f, 0.0f);

                        if (object->GetTerrainHeight(p.x - e, p.z, hx0) && object->GetTerrainHeight(p.x + e, p.z, hx1) &&
                            object->GetTerrainHeight(p.x, p.z - e, hz0) && object->GetTerrainHeight(p.x, p.z + e, hz1))
                        {
                            n = Vector3(hx0 - hx1, 2.0f * e, hz0 - hz1).Normalized();
                        }

                        closest = hi;
                        found = true;
                        outHit.object = object.get();
                        outHit.distance = hi;
                        outHit.point = p;
                        outHit.normal = n;
                        hit = true;
                    }

                    previous = t;
                    if (t >= closest) break;
                }

                continue;
            }

            WorldShape shape;

            if (!ComputeWorldShape(*object, shape))
            {
                continue;
            }

            float distance = 0.0f;
            Vector3 normal;

            if (shape.shape == ColliderShape::Sphere)
            {
                // |origin + t*dir - center|^2 = r^2
                const Vector3 toOrigin = origin - shape.center;
                const float b = toOrigin.Dot(dir);
                const float c = toOrigin.LengthSquared() - shape.radius * shape.radius;

                if (c <= 0.0f)
                {
                    continue; // origem dentro da esfera
                }

                const float discriminant = b * b - c;

                if (discriminant < 0.0f)
                {
                    continue;
                }

                distance = -b - std::sqrt(discriminant);

                if (distance < 0.0f)
                {
                    continue;
                }

                normal = (origin + dir * distance - shape.center).Normalized();
            }
            else
            {
                // Metodo das "fatias": entra e sai de cada par de faces.
                float tEnter = 0.0f;
                float tExit = closest;
                int enterAxis = -1;
                bool miss = false;

                for (int axis = 0; axis < 3; ++axis)
                {
                    const float o = Component(origin, axis);
                    const float d = Component(dir, axis);
                    const float minimum = Component(shape.center, axis) - Component(shape.halfExtents, axis);
                    const float maximum = Component(shape.center, axis) + Component(shape.halfExtents, axis);

                    if (std::fabs(d) < 0.0000001f)
                    {
                        if (o < minimum || o > maximum)
                        {
                            miss = true;
                            break;
                        }

                        continue;
                    }

                    float t1 = (minimum - o) / d;
                    float t2 = (maximum - o) / d;

                    if (t1 > t2)
                    {
                        std::swap(t1, t2);
                    }

                    if (t1 > tEnter)
                    {
                        tEnter = t1;
                        enterAxis = axis;
                    }

                    tExit = std::min(tExit, t2);

                    if (tEnter > tExit)
                    {
                        miss = true;
                        break;
                    }
                }

                // enterAxis < 0: a origem ja esta dentro da caixa.
                if (miss || enterAxis < 0)
                {
                    continue;
                }

                distance = tEnter;
                normal = Vector3(0.0f, 0.0f, 0.0f);
                SetComponent(normal, enterAxis, Component(dir, enterAxis) > 0.0f ? -1.0f : 1.0f);
            }

            if (distance <= closest)
            {
                closest = distance;
                found = true;

                outHit.object = object.get();
                outHit.distance = distance;
                outHit.point = origin + dir * distance;
                outHit.normal = normal;
            }
        }

        return found;
    }

    void PhysicsWorld::SyncForQueries(const ObjectList&) const
    {
        // Esta versao le os objetos direto a cada consulta.
    }

    void PhysicsWorld::OverlapSphere(
        const ObjectList& objects,
        const Vector3& center,
        float radius,
        std::vector<GameObject*>& outObjects
    ) const
    {
        outObjects.clear();

        WorldShape query;
        query.shape = ColliderShape::Sphere;
        query.center = center;
        query.radius = radius;
        query.halfExtents = Vector3(radius, radius, radius);

        for (const auto& object : objects)
        {
            if (!object->IsActiveInHierarchy())
            {
                continue;
            }

            WorldShape shape;
            Vector3 normal;
            float depth = 0.0f;

            if (ComputeWorldShape(*object, shape) && Collide(query, shape, normal, depth))
            {
                outObjects.push_back(object.get());
            }
        }
    }
}

#endif // !VERTEX_USE_JOLT
