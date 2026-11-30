// Fisica usando a biblioteca Jolt Physics. So e compilada quando
// VERTEX_USE_JOLT esta ligado no CMake (o padrao).
#ifdef VERTEX_USE_JOLT

#include "PhysicsWorld.h"

#include "../Scenes/GameObject.h"

// O Jolt.h precisa ser o PRIMEIRO include da Jolt.
#include <Jolt/Jolt.h>

#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Body/BodyLockMulti.h>
#include <Jolt/Physics/Constraints/DistanceConstraint.h>
#include <Jolt/Physics/Constraints/FixedConstraint.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/PointConstraint.h>
#include <Jolt/Physics/Constraints/SliderConstraint.h>
#include <Jolt/Physics/Vehicle/VehicleCollisionTester.h>
#include <Jolt/Physics/Vehicle/VehicleConstraint.h>
#include <Jolt/Physics/Vehicle/WheeledVehicleController.h>
#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayerInterfaceTable.h>
#include <Jolt/Physics/Collision/BroadPhase/ObjectVsBroadPhaseLayerFilterTable.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/ObjectLayerPairFilterTable.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <iostream>
#include <mutex>
#include <thread>
#include <unordered_map>

namespace Vertex
{
    namespace
    {
        // ------------------------------------------------------------
        // Limites da simulacao (aumente se o seu jogo precisar de mais).
        // ------------------------------------------------------------
        constexpr unsigned int MaxBodies = 8192;
        constexpr unsigned int MaxBodyPairs = 16384;
        constexpr unsigned int MaxContactConstraints = 8192;

        constexpr float GroundNormalY = 0.6f;

        // Camadas: a Jolt usa isso para nem testar "parado contra parado".
        namespace Layers
        {
            constexpr JPH::ObjectLayer NonMoving = 0;
            constexpr JPH::ObjectLayer Moving = 1;
            constexpr unsigned int Count = 2;
        }

        namespace BroadPhaseLayers
        {
            constexpr JPH::BroadPhaseLayer NonMoving(0);
            constexpr JPH::BroadPhaseLayer Moving(1);
            constexpr unsigned int Count = 2;
        }

        void TraceImpl(const char* format, ...)
        {
            va_list list;
            va_start(list, format);

            char buffer[1024];
            std::vsnprintf(buffer, sizeof(buffer), format, list);

            va_end(list);

            std::cout << "Jolt: " << buffer << "\n";
        }

#ifdef JPH_ENABLE_ASSERTS
        bool AssertFailedImpl(const char* expression, const char* message, const char* file, JPH::uint line)
        {
            std::cerr << "Jolt: assert falhou em " << file << ":" << line << ": (" << expression << ") "
                      << (message ? message : "") << "\n";

            return false; // false = nao para o programa
        }
#endif

        // ------------------------------------------------------------
        // Recursos globais da Jolt, compartilhados por todas as cenas
        // e criados so quando a primeira cena usa fisica.
        // ------------------------------------------------------------
        struct Globals
        {
            std::unique_ptr<JPH::TempAllocatorImpl> tempAllocator;
            std::unique_ptr<JPH::JobSystemThreadPool> jobSystem;

            int users = 0;
        };

        Globals globals;

        void AcquireGlobals()
        {
            if (globals.users++ > 0)
            {
                return;
            }

            JPH::RegisterDefaultAllocator();

            JPH::Trace = TraceImpl;
            JPH_IF_ENABLE_ASSERTS(JPH::AssertFailed = AssertFailedImpl;)

            JPH::Factory::sInstance = new JPH::Factory();
            JPH::RegisterTypes();

            // Memoria temporaria usada durante cada passo da simulacao.
            globals.tempAllocator = std::make_unique<JPH::TempAllocatorImpl>(16 * 1024 * 1024);

            // A Jolt divide o trabalho entre varios nucleos do processador.
            const int cores = static_cast<int>(std::thread::hardware_concurrency());
            const int threads = std::clamp(cores - 1, 1, 8);

            globals.jobSystem = std::make_unique<JPH::JobSystemThreadPool>(
                JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, threads);
        }

        void ReleaseGlobals()
        {
            if (--globals.users > 0)
            {
                return;
            }

            globals.jobSystem.reset();
            globals.tempAllocator.reset();

            JPH::UnregisterTypes();

            delete JPH::Factory::sInstance;
            JPH::Factory::sInstance = nullptr;
        }

        // ------------------------------------------------------------
        // Conversoes entre a matematica da engine e a da Jolt
        // ------------------------------------------------------------
        JPH::Vec3 ToJolt(const Vector3& v)
        {
            return JPH::Vec3(v.x, v.y, v.z);
        }

        Vector3 FromJolt(JPH::Vec3Arg v)
        {
            return Vector3(v.GetX(), v.GetY(), v.GetZ());
        }

        // Posicao, rotacao e escala de um objeto no mundo.
        struct WorldPose
        {
            Vector3 position;
            Vector3 scale;
            JPH::Quat rotation = JPH::Quat::sIdentity();
            Matrix4 rotationMatrix = Matrix4::Identity();
        };

        WorldPose DecomposeWorld(const GameObject& object)
        {
            const Matrix4 world = object.GetWorldMatrix();
            const float* m = world.m;

            Vector3 axisX(m[0], m[1], m[2]);
            Vector3 axisY(m[4], m[5], m[6]);
            Vector3 axisZ(m[8], m[9], m[10]);

            WorldPose pose;
            pose.position = Vector3(m[12], m[13], m[14]);
            // A escala vem do produto das escalas (valor exato e estavel).
            // Medir o comprimento dos eixos da matriz daria 0.9999999 num
            // frame e 1.0000001 no outro, e o corpo seria recriado toda
            // hora por "ter mudado de tamanho".
            pose.scale = object.GetWorldScale();

            // Sem escala, sobram os tres eixos da rotacao.
            const float lengthX = axisX.Length();
            const float lengthY = axisY.Length();

            axisX = lengthX > 0.000001f ? axisX / lengthX : Vector3(1.0f, 0.0f, 0.0f);
            axisY = lengthY > 0.000001f ? axisY / lengthY : Vector3(0.0f, 1.0f, 0.0f);

            // Refaz o Z a partir de X e Y: garante eixos perpendiculares
            // (escalas diferentes em pais girados podem entorta-los).
            axisZ = axisX.Cross(axisY).Normalized();
            axisY = axisZ.Cross(axisX).Normalized();

            const JPH::Mat44 rotation(
                JPH::Vec4(axisX.x, axisX.y, axisX.z, 0.0f),
                JPH::Vec4(axisY.x, axisY.y, axisY.z, 0.0f),
                JPH::Vec4(axisZ.x, axisZ.y, axisZ.z, 0.0f),
                JPH::Vec4(0.0f, 0.0f, 0.0f, 1.0f));

            pose.rotation = rotation.GetQuaternion().Normalized();

            pose.rotationMatrix.m[0] = axisX.x; pose.rotationMatrix.m[1] = axisX.y; pose.rotationMatrix.m[2] = axisX.z;
            pose.rotationMatrix.m[4] = axisY.x; pose.rotationMatrix.m[5] = axisY.y; pose.rotationMatrix.m[6] = axisY.z;
            pose.rotationMatrix.m[8] = axisZ.x; pose.rotationMatrix.m[9] = axisZ.y; pose.rotationMatrix.m[10] = axisZ.z;

            return pose;
        }

        /*
            Rotacao da Jolt (quaternion) -> angulos do Transform.
            O Transform monta a rotacao como RotY * RotX * RotZ; aqui
            fazemos o caminho inverso a partir da matriz.
        */
        Vector3 ToEuler(JPH::QuatArg quaternion)
        {
            const JPH::Mat44 r = JPH::Mat44::sRotation(quaternion);

            // elemento(linha, coluna)
            const auto e = [&r](int row, int column) { return r(row, column); };

            const float sinX = std::clamp(-e(1, 2), -1.0f, 1.0f);

            Vector3 euler;
            euler.x = std::asin(sinX);

            if (std::fabs(sinX) < 0.9999f)
            {
                euler.y = std::atan2(e(0, 2), e(2, 2));
                euler.z = std::atan2(e(1, 0), e(1, 1));
            }
            else
            {
                // Olhando reto para cima/baixo: Y e Z giram no mesmo
                // eixo ("gimbal lock"); deixamos tudo no Y.
                euler.y = std::atan2(-e(2, 0), e(0, 0));
                euler.z = 0.0f;
            }

            return euler;
        }

        JPH::EMotionType ToMotionType(BodyType type)
        {
            switch (type)
            {
            case BodyType::Dynamic:   return JPH::EMotionType::Dynamic;
            case BodyType::Kinematic: return JPH::EMotionType::Kinematic;
            case BodyType::Character: return JPH::EMotionType::Kinematic; // corpo que acompanha o personagem
            default:                  return JPH::EMotionType::Static;
            }
        }

        // Tudo que, se mudar, obriga a recriar o corpo na Jolt.
        struct BodyRecipe
        {
            ColliderShape shape = ColliderShape::None;
            Vector3 halfExtents;   // ja com a escala do objeto
            float radius = 0.0f;   // idem
            float halfHeight = 0.0f; // idem (capsula/cilindro)
            Vector3 offset;        // idem
            Vector3 scale;         // malha: escala aplicada aos vertices
            const Mesh* mesh = nullptr;     // malha: de onde vem os triangulos
            const void* meshData = nullptr; // malha: muda se os vertices mudarem
            size_t meshVertexCount = 0;
            size_t meshIndexCount = 0;
            bool trigger = false;
            bool freezeRotation = false;
            BodyType type = BodyType::Static;
            float mass = 1.0f;
            float linearDamping = 0.0f;

            bool operator==(const BodyRecipe& other) const
            {
                return shape == other.shape && halfExtents == other.halfExtents &&
                       radius == other.radius && halfHeight == other.halfHeight &&
                       offset == other.offset &&
                       (shape != ColliderShape::Mesh ||
                        (scale == other.scale && meshData == other.meshData &&
                         meshVertexCount == other.meshVertexCount &&
                         meshIndexCount == other.meshIndexCount)) &&
                       trigger == other.trigger && freezeRotation == other.freezeRotation &&
                       type == other.type && mass == other.mass &&
                       linearDamping == other.linearDamping;
            }
        };

        BodyRecipe MakeRecipe(const GameObject& object, const WorldPose& pose)
        {
            const Collider& collider = object.GetCollider();
            const RigidBody& body = object.GetBody();

            BodyRecipe recipe;
            recipe.shape = collider.shape;
            recipe.halfExtents = collider.halfExtents * pose.scale;
            recipe.radius = collider.radius * std::max(pose.scale.x, std::max(pose.scale.y, pose.scale.z));
            recipe.offset = collider.offset * pose.scale;

            if (collider.shape == ColliderShape::Capsule || collider.shape == ColliderShape::Cylinder)
            {
                recipe.radius = collider.radius * std::max(pose.scale.x, pose.scale.z);
                recipe.halfHeight = collider.halfHeight * pose.scale.y;
            }
            else if (collider.shape == ColliderShape::Mesh && object.HasMesh())
            {
                const Mesh* mesh = object.GetMesh();
                recipe.scale = pose.scale;
                recipe.mesh = mesh;
                recipe.meshData = mesh->GetVertices().data();
                recipe.meshVertexCount = mesh->GetVertexCount();
                recipe.meshIndexCount = mesh->GetIndexCount();
                recipe.offset = Vector3(0.0f, 0.0f, 0.0f);
            }

            recipe.trigger = collider.isTrigger;
            recipe.freezeRotation = body.freezeRotation;
            recipe.type = body.type;
            recipe.mass = std::max(body.mass, 0.0001f);
            recipe.linearDamping = std::max(body.linearDamping, 0.0f);

            return recipe;
        }

        // Malha -> forma da Jolt. Parada: os triangulos exatos (MeshShape).
        // Movendo-se: o "casco" convexo (a Jolt nao simula malhas
        // concavas em corpos dinamicos).
        JPH::RefConst<JPH::Shape> MakeMeshShape(const BodyRecipe& recipe)
        {
            if (recipe.mesh == nullptr || recipe.meshVertexCount < 3)
            {
                return nullptr;
            }

            const std::vector<Vertex>& vertices = recipe.mesh->GetVertices();
            const std::vector<unsigned int>& indices = recipe.mesh->GetIndices();
            const JPH::Vec3 scale = ToJolt(recipe.scale);

            if (recipe.type == BodyType::Static)
            {
                JPH::VertexList points;
                points.reserve(vertices.size());

                for (const Vertex& vertex : vertices)
                {
                    const JPH::Vec3 p = ToJolt(vertex.position) * scale;
                    points.push_back(JPH::Float3(p.GetX(), p.GetY(), p.GetZ()));
                }

                JPH::IndexedTriangleList triangles;

                if (!indices.empty())
                {
                    triangles.reserve(indices.size() / 3);

                    for (size_t i = 0; i + 2 < indices.size(); i += 3)
                    {
                        triangles.push_back(JPH::IndexedTriangle(indices[i], indices[i + 1], indices[i + 2], 0));
                    }
                }
                else
                {
                    for (size_t i = 0; i + 2 < vertices.size(); i += 3)
                    {
                        triangles.push_back(JPH::IndexedTriangle(
                            static_cast<JPH::uint32>(i),
                            static_cast<JPH::uint32>(i + 1),
                            static_cast<JPH::uint32>(i + 2), 0));
                    }
                }

                JPH::MeshShapeSettings settings(std::move(points), std::move(triangles));
                JPH::ShapeSettings::ShapeResult result = settings.Create();

                if (result.HasError())
                {
                    std::cerr << "[Physics] Colisor de malha invalido: " << result.GetError().c_str() << "\n";
                    return nullptr;
                }

                return result.Get();
            }

            JPH::Array<JPH::Vec3> points;
            points.reserve(vertices.size());

            for (const Vertex& vertex : vertices)
            {
                points.push_back(ToJolt(vertex.position) * scale);
            }

            JPH::ConvexHullShapeSettings settings(points);
            JPH::ShapeSettings::ShapeResult result = settings.Create();

            if (result.HasError())
            {
                std::cerr << "[Physics] Casco convexo invalido: " << result.GetError().c_str() << "\n";
                return nullptr;
            }

            return result.Get();
        }

        JPH::RefConst<JPH::Shape> MakeShape(const BodyRecipe& recipe)
        {
            JPH::RefConst<JPH::Shape> shape;

            if (recipe.shape == ColliderShape::Sphere)
            {
                shape = new JPH::SphereShape(std::max(recipe.radius, 0.001f));
            }
            else if (recipe.shape == ColliderShape::Capsule)
            {
                const float radius = std::max(recipe.radius, 0.001f);

                // Sem parte reta, a capsula e so uma esfera.
                if (recipe.halfHeight <= 0.0001f)
                {
                    shape = new JPH::SphereShape(radius);
                }
                else
                {
                    shape = new JPH::CapsuleShape(recipe.halfHeight, radius);
                }
            }
            else if (recipe.shape == ColliderShape::Cylinder)
            {
                const float radius = std::max(recipe.radius, 0.001f);
                const float halfHeight = std::max(recipe.halfHeight, 0.001f);
                const float convexRadius = std::min(JPH::cDefaultConvexRadius, std::min(radius, halfHeight) * 0.5f);

                shape = new JPH::CylinderShape(halfHeight, radius, convexRadius);
            }
            else if (recipe.shape == ColliderShape::Mesh)
            {
                shape = MakeMeshShape(recipe);
            }

            if (shape == nullptr)
            {
                const JPH::Vec3 half(
                    std::max(recipe.halfExtents.x, 0.001f),
                    std::max(recipe.halfExtents.y, 0.001f),
                    std::max(recipe.halfExtents.z, 0.001f));

                // "Raio convexo" = cantos levemente arredondados (mais
                // estavel). Precisa ser menor que a caixa.
                const float convexRadius = std::min(JPH::cDefaultConvexRadius, half.ReduceMin() * 0.5f);

                shape = new JPH::BoxShape(half, convexRadius);
            }

            // Colisor fora do centro do objeto.
            if (recipe.offset.LengthSquared() > 0.0f)
            {
                JPH::RotatedTranslatedShapeSettings settings(ToJolt(recipe.offset), JPH::Quat::sIdentity(), shape);
                JPH::ShapeSettings::ShapeResult result = settings.Create();

                if (!result.HasError())
                {
                    shape = result.Get();
                }
            }

            return shape;
        }

        // Um corpo da Jolt ligado a um GameObject.
        struct Tracked
        {
            JPH::BodyID bodyId;
            GameObject* object = nullptr;
            BodyRecipe recipe;

            // Character: quem calcula o movimento (degraus, rampas). O
            // corpo acima so o acompanha, para empurrar objetos e para
            // gatilhos/colisoes avisarem os scripts.
            JPH::Ref<JPH::CharacterVirtual> character;

            // Ultimos valores que a fisica escreveu no objeto. Se o
            // objeto estiver diferente disso, foi o SEU codigo que mexeu.
            Vector3 lastPosition;
            Vector3 lastRotation;
            Vector3 lastVelocity;
            Vector3 lastAngularVelocity;

            float lastRestitution = -1.0f;
            float lastFriction = -1.0f;
            float lastGravityScale = -1.0f;

            bool seen = false;
        };

        struct ContactRecord
        {
            std::uint64_t idA;
            std::uint64_t idB;
            float normalY;   // da normal que aponta de A para B
            bool touching;
        };

        // A Jolt chama isto (de varias threads) a cada contato.
        class Listener final : public JPH::ContactListener
        {
        public:
            void OnContactAdded(const JPH::Body& a, const JPH::Body& b,
                                const JPH::ContactManifold& manifold, JPH::ContactSettings&) override
            {
                Record(a, b, manifold);
            }

            void OnContactPersisted(const JPH::Body& a, const JPH::Body& b,
                                    const JPH::ContactManifold& manifold, JPH::ContactSettings&) override
            {
                Record(a, b, manifold);
            }

            std::vector<ContactRecord> Take()
            {
                std::lock_guard<std::mutex> lock(mutex);
                std::vector<ContactRecord> result;
                result.swap(records);
                return result;
            }

        private:
            void Record(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& manifold)
            {
                ContactRecord record;
                record.idA = a.GetUserData();
                record.idB = b.GetUserData();
                record.normalY = manifold.mWorldSpaceNormal.GetY();

                // Profundidade negativa = contato "previsto" (ainda nao encostou).
                record.touching = manifold.mPenetrationDepth > -0.02f;

                std::lock_guard<std::mutex> lock(mutex);
                records.push_back(record);
            }

            std::mutex mutex;
            std::vector<ContactRecord> records;
        };

        // Filtro do raycast: pula gatilhos e, opcionalmente, um corpo.
        class RayFilter final : public JPH::BodyFilter
        {
        public:
            explicit RayFilter(JPH::BodyID ignoreId) : ignore(ignoreId) {}

            bool ShouldCollide(const JPH::BodyID& id) const override
            {
                return id != ignore;
            }

            bool ShouldCollideLocked(const JPH::Body& body) const override
            {
                return !body.IsSensor();
            }

        private:
            JPH::BodyID ignore;
        };
    }

    struct PhysicsWorld::Impl
    {
        // Tudo da Jolt e criado so em EnsureSystem(): os objetos dela
        // usam o alocador de memoria da Jolt, que precisa ser registrado antes.
        std::unique_ptr<JPH::BroadPhaseLayerInterfaceTable> broadPhaseLayers;
        std::unique_ptr<JPH::ObjectLayerPairFilterTable> layerPairs;
        std::unique_ptr<JPH::ObjectVsBroadPhaseLayerFilterTable> layerVsBroadPhase;

        std::unique_ptr<JPH::PhysicsSystem> system;
        Listener listener;

        std::unordered_map<std::uint64_t, Tracked> tracked;

        // Troncos solidos da folhagem: um corpo parado por terreno
        // (varios cilindros juntos), refeito quando as plantas mudam.
        struct FoliageBody
        {
            JPH::BodyID bodyId;
            unsigned int version = 0;
            Vector3 position;
            Vector3 rotation;
            Vector3 scale;
            bool seen = false;
        };

        std::unordered_map<std::uint64_t, FoliageBody> foliageBodies;

        void DestroyFoliageBody(FoliageBody& item)
        {
            if (!item.bodyId.IsInvalid())
            {
                JPH::BodyInterface& bodies = system->GetBodyInterface();
                bodies.RemoveBody(item.bodyId);
                bodies.DestroyBody(item.bodyId);
            }

            item.bodyId = JPH::BodyID();
        }

        void SyncFoliage(const ObjectList& objects)
        {
            for (auto& entry : foliageBodies) entry.second.seen = false;

            for (const auto& pointer : objects)
            {
                const GameObject& object = *pointer;

                if (!object.IsActiveInHierarchy() || !object.HasTerrain())
                {
                    continue;
                }

                const Terrain& terrain = object.GetTerrain();
                bool anySolid = false;

                for (const Terrain::FoliageType& type : terrain.foliageTypes)
                {
                    anySolid = anySolid || type.collision;
                }

                if (!anySolid || terrain.foliage.empty())
                {
                    continue;
                }

                const Transform& transform = object.GetTransform();
                const WorldPose pose = DecomposeWorld(object);
                FoliageBody& item = foliageBodies[object.GetId()];
                item.seen = true;

                if (!item.bodyId.IsInvalid() && item.version == terrain.foliageVersion &&
                    item.position == pose.position && item.rotation == transform.rotation && item.scale == pose.scale)
                {
                    continue;
                }

                DestroyFoliageBody(item);
                item.version = terrain.foliageVersion;
                item.position = pose.position;
                item.rotation = transform.rotation;
                item.scale = pose.scale;

                JPH::StaticCompoundShapeSettings compound;
                const float sx = std::fabs(pose.scale.x);
                const float sy = std::fabs(pose.scale.y);
                const float sz = std::fabs(pose.scale.z);
                const float horizontal = std::max(std::min(sx, sz), 0.01f);
                int added = 0;

                for (const Terrain::FoliageInstance& instance : terrain.foliage)
                {
                    if (instance.type >= terrain.foliageTypes.size() || added >= 20000) continue;
                    const Terrain::FoliageType& type = terrain.foliageTypes[instance.type];
                    if (!type.collision) continue;

                    const float radius = std::max(type.collisionRadius * instance.scale * horizontal, 0.02f);
                    const float halfHeight = std::max(type.collisionHeight * instance.scale * sy * 0.5f, radius * 0.5f);
                    const float ground = terrain.HeightAt(instance.x, instance.z);
                    compound.AddShape(JPH::Vec3(instance.x * sx, ground * sy + halfHeight, instance.z * sz), JPH::Quat::sIdentity(),
                                      new JPH::CylinderShapeSettings(halfHeight, radius, std::min(0.05f, radius * 0.5f)));
                    ++added;
                }

                if (added == 0)
                {
                    continue;
                }

                JPH::ShapeSettings::ShapeResult result = compound.Create();

                if (result.HasError())
                {
                    std::cerr << "Fisica: troncos da folhagem: " << result.GetError().c_str() << "\n";
                    continue;
                }

                JPH::BodyCreationSettings settings(result.Get(), JPH::RVec3(pose.position.x, pose.position.y, pose.position.z),
                                                   pose.rotation, JPH::EMotionType::Static, Layers::NonMoving);
                settings.mUserData = object.GetId();
                settings.mFriction = 0.6f;
                item.bodyId = system->GetBodyInterface().CreateAndAddBody(settings, JPH::EActivation::DontActivate);
            }

            for (auto it = foliageBodies.begin(); it != foliageBodies.end();)
            {
                if (!it->second.seen)
                {
                    DestroyFoliageBody(it->second);
                    it = foliageBodies.erase(it);
                }
                else
                {
                    ++it;
                }
            }
        }

        // Juntas e veiculos (por id do objeto dono).
        struct JointRecord
        {
            JPH::Ref<JPH::Constraint> constraint;
            JPH::BodyID bodyA;
            JPH::BodyID bodyB;            // invalido = preso ao mundo
            JointSettings settings;
            bool seen = false;
        };

        struct VehicleRecord
        {
            JPH::Ref<JPH::VehicleConstraint> constraint;
            JPH::Ref<JPH::VehicleCollisionTester> tester;
            JPH::BodyID body;
            VehicleSettings settings;
            bool seen = false;
        };

        std::unordered_map<std::uint64_t, JointRecord> joints;
        std::unordered_map<std::uint64_t, VehicleRecord> vehicles;

        bool hasGlobals = false;

        void DestroyJoint(JointRecord& record)
        {
            if (record.constraint && system)
            {
                system->RemoveConstraint(record.constraint);
            }

            record.constraint = nullptr;
        }

        void DestroyVehicle(VehicleRecord& record)
        {
            if (record.constraint && system)
            {
                system->RemoveStepListener(record.constraint);
                system->RemoveConstraint(record.constraint);
            }

            record.constraint = nullptr;
            record.tester = nullptr;
        }

        // Antes de apagar um corpo, tira as juntas/veiculos que usam ele.
        void RemoveConstraintsFor(const JPH::BodyID& id)
        {
            for (auto it = joints.begin(); it != joints.end();)
            {
                if (it->second.bodyA == id || it->second.bodyB == id)
                {
                    DestroyJoint(it->second);
                    it = joints.erase(it);
                }
                else
                {
                    ++it;
                }
            }

            for (auto it = vehicles.begin(); it != vehicles.end();)
            {
                if (it->second.body == id)
                {
                    DestroyVehicle(it->second);
                    it = vehicles.erase(it);
                }
                else
                {
                    ++it;
                }
            }
        }

        void RemoveAllConstraints()
        {
            for (auto& entry : joints) DestroyJoint(entry.second);
            for (auto& entry : vehicles) DestroyVehicle(entry.second);
            joints.clear();
            vehicles.clear();
        }

        ~Impl()
        {
            if (system)
            {
                RemoveAllConstraints();

                JPH::BodyInterface& bodies = system->GetBodyInterface();

                for (auto& entry : tracked)
                {
                    bodies.RemoveBody(entry.second.bodyId);
                    bodies.DestroyBody(entry.second.bodyId);
                }

                for (auto& entry : foliageBodies)
                {
                    DestroyFoliageBody(entry.second);
                }

                system.reset();
            }

            layerVsBroadPhase.reset();
            layerPairs.reset();
            broadPhaseLayers.reset();

            if (hasGlobals)
            {
                ReleaseGlobals();
            }
        }

        // Cria o mundo da Jolt no primeiro uso.
        void EnsureSystem()
        {
            if (system)
            {
                return;
            }

            AcquireGlobals();
            hasGlobals = true;

            broadPhaseLayers = std::make_unique<JPH::BroadPhaseLayerInterfaceTable>(
                Layers::Count, BroadPhaseLayers::Count);

            broadPhaseLayers->MapObjectToBroadPhaseLayer(Layers::NonMoving, BroadPhaseLayers::NonMoving);
            broadPhaseLayers->MapObjectToBroadPhaseLayer(Layers::Moving, BroadPhaseLayers::Moving);

            // Quem se move colide com tudo; parado nao colide com parado.
            layerPairs = std::make_unique<JPH::ObjectLayerPairFilterTable>(Layers::Count);
            layerPairs->EnableCollision(Layers::Moving, Layers::Moving);
            layerPairs->EnableCollision(Layers::Moving, Layers::NonMoving);

            layerVsBroadPhase = std::make_unique<JPH::ObjectVsBroadPhaseLayerFilterTable>(
                *broadPhaseLayers, BroadPhaseLayers::Count, *layerPairs, Layers::Count);

            system = std::make_unique<JPH::PhysicsSystem>();
            system->Init(MaxBodies, 0, MaxBodyPairs, MaxContactConstraints,
                         *broadPhaseLayers, *layerVsBroadPhase, *layerPairs);

            system->SetContactListener(&listener);
        }

        void DestroyBody(Tracked& item)
        {
            RemoveConstraintsFor(item.bodyId);

            JPH::BodyInterface& bodies = system->GetBodyInterface();

            bodies.RemoveBody(item.bodyId);
            bodies.DestroyBody(item.bodyId);
            item.character = nullptr;
        }

        bool CreateBody(Tracked& item, const WorldPose& pose)
        {
            const BodyRecipe& recipe = item.recipe;
            const RigidBody& body = item.object->GetBody();

            const bool isStatic = recipe.type == BodyType::Static;

            const bool isCharacter = recipe.type == BodyType::Character;
            const JPH::RefConst<JPH::Shape> shape = MakeShape(recipe);

            // Personagem fica sempre em pe (o giro do objeto e so visual).
            const JPH::Quat rotation = isCharacter ? JPH::Quat::sIdentity() : pose.rotation;

            JPH::BodyCreationSettings settings(
                shape,
                JPH::RVec3(pose.position.x, pose.position.y, pose.position.z),
                rotation,
                ToMotionType(recipe.type),
                isStatic ? Layers::NonMoving : Layers::Moving);

            settings.mUserData = item.object->GetId();
            settings.mIsSensor = recipe.trigger;

            // Kinematic tambem "enxerga" objetos parados e gatilhos.
            settings.mCollideKinematicVsNonDynamic = true;

            // Corpos nunca "dormem": assim os eventos de contato e o
            // 'grounded' chegam todo frame, sem surpresas.
            settings.mAllowSleeping = false;

            // Deteccao continua: objetos rapidos nao atravessam paredes.
            settings.mMotionQuality = JPH::EMotionQuality::LinearCast;

            settings.mFriction = std::max(body.friction, 0.0f);
            settings.mRestitution = std::clamp(body.restitution, 0.0f, 1.0f);
            settings.mGravityFactor = body.gravityScale;
            settings.mLinearDamping = recipe.linearDamping;
            settings.mAngularDamping = 0.05f;

            settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
            settings.mMassPropertiesOverride.mMass = recipe.mass;

            if (recipe.freezeRotation)
            {
                settings.mAllowedDOFs =
                    JPH::EAllowedDOFs::TranslationX |
                    JPH::EAllowedDOFs::TranslationY |
                    JPH::EAllowedDOFs::TranslationZ;
            }

            item.bodyId = system->GetBodyInterface().CreateAndAddBody(settings, JPH::EActivation::Activate);

            if (item.bodyId.IsInvalid())
            {
                std::cerr << "Fisica: limite de " << MaxBodies << " corpos atingido.\n";
                return false;
            }

            if (!isStatic && !isCharacter)
            {
                system->GetBodyInterface().SetLinearAndAngularVelocity(
                    item.bodyId, ToJolt(body.velocity), ToJolt(body.angularVelocity));
            }

            if (isCharacter)
            {
                JPH::Ref<JPH::CharacterVirtualSettings> characterSettings = new JPH::CharacterVirtualSettings();
                characterSettings->mShape = shape;
                characterSettings->mUp = JPH::Vec3::sAxisY();
                characterSettings->mMaxSlopeAngle = JPH::DegreesToRadians(std::clamp(body.maxSlope, 0.0f, 89.0f));
                characterSettings->mMass = std::max(recipe.mass, 1.0f);

                // So o que toca a parte de baixo conta como "chao".
                float bottom = recipe.offset.y;

                if (recipe.shape == ColliderShape::Capsule) bottom -= recipe.halfHeight;
                else if (recipe.shape == ColliderShape::Sphere) bottom -= 0.0f;
                else if (recipe.shape == ColliderShape::Cylinder) bottom -= recipe.halfHeight * 0.5f;
                else bottom -= recipe.halfExtents.y * 0.5f;

                characterSettings->mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -bottom);

                item.character = new JPH::CharacterVirtual(
                    characterSettings,
                    JPH::RVec3(pose.position.x, pose.position.y, pose.position.z),
                    JPH::Quat::sIdentity(),
                    item.object->GetId(),
                    system.get());
            }

            item.lastPosition = item.object->GetTransform().position;
            item.lastRotation = item.object->GetTransform().rotation;
            item.lastVelocity = body.velocity;
            item.lastAngularVelocity = body.angularVelocity;
            item.lastRestitution = body.restitution;
            item.lastFriction = body.friction;
            item.lastGravityScale = body.gravityScale;

            return true;
        }

        /*
            Deixa os corpos da Jolt iguais aos objetos da cena:
            cria os novos, remove os que sumiram e repassa o que o
            codigo do jogo alterou (posicao, velocidade, propriedades).

            deltaTime > 0 : chamado pelo Step (Kinematic ganha velocidade
                            para empurrar os outros direito).
            deltaTime = 0 : chamado antes de um raycast/busca.
        */
        void Sync(const ObjectList& objects, float deltaTime)
        {
            EnsureSystem();

            JPH::BodyInterface& bodies = system->GetBodyInterface();

            for (auto& entry : tracked)
            {
                entry.second.seen = false;
            }

            for (const auto& pointer : objects)
            {
                GameObject& object = *pointer;

                if (!object.IsActiveInHierarchy() || !object.HasCollider())
                {
                    continue;
                }

                const WorldPose pose = DecomposeWorld(object);
                const BodyRecipe recipe = MakeRecipe(object, pose);

                auto it = tracked.find(object.GetId());

                // Forma, tipo ou massa mudou: recria o corpo.
                if (it != tracked.end() && !(it->second.recipe == recipe))
                {
                    DestroyBody(it->second);
                    tracked.erase(it);
                    it = tracked.end();
                }

                if (it == tracked.end())
                {
                    Tracked item;
                    item.object = &object;
                    item.recipe = recipe;

                    if (!CreateBody(item, pose))
                    {
                        continue;
                    }

                    item.seen = true;
                    tracked.emplace(object.GetId(), item);
                    continue;
                }

                Tracked& item = it->second;
                item.seen = true;
                item.object = &object;

                RigidBody& body = object.GetBody();
                const Transform& transform = object.GetTransform();

                const JPH::RVec3 position(pose.position.x, pose.position.y, pose.position.z);

                const bool moved =
                    transform.position != item.lastPosition ||
                    transform.rotation != item.lastRotation ||
                    object.GetParent() != nullptr; // filho: o pai pode ter movido

                if (recipe.type == BodyType::Static)
                {
                    if (moved)
                    {
                        bodies.SetPositionAndRotation(item.bodyId, position, pose.rotation,
                                                      JPH::EActivation::DontActivate);
                    }
                }
                else if (recipe.type == BodyType::Character)
                {
                    // Teletransporte feito pelo codigo do jogo (o andar
                    // normal e calculado no Step, pelo controlador).
                    if (transform.position != item.lastPosition || object.GetParent() != nullptr)
                    {
                        item.character->SetPosition(position);
                        bodies.SetPositionAndRotation(item.bodyId, position, JPH::Quat::sIdentity(),
                                                      JPH::EActivation::Activate);
                    }
                }
                else if (recipe.type == BodyType::Kinematic)
                {
                    if (moved && deltaTime > 0.0f)
                    {
                        // O codigo do jogo moveu o objeto: a Jolt calcula a
                        // velocidade necessaria para chegar la neste passo
                        // (e por isso ele empurra os outros corretamente).
                        bodies.MoveKinematic(item.bodyId, position, pose.rotation, deltaTime);
                    }
                    else if (!moved)
                    {
                        // Parado, ou andando pela propria 'velocity'.
                        bodies.SetLinearAndAngularVelocity(
                            item.bodyId, ToJolt(body.velocity), ToJolt(body.angularVelocity));
                    }
                }
                else // Dynamic
                {
                    if (moved)
                    {
                        // Teletransporte feito pelo codigo do jogo.
                        bodies.SetPositionAndRotation(item.bodyId, position, pose.rotation,
                                                      JPH::EActivation::Activate);
                    }

                    if (body.velocity != item.lastVelocity ||
                        body.angularVelocity != item.lastAngularVelocity)
                    {
                        bodies.SetLinearAndAngularVelocity(
                            item.bodyId, ToJolt(body.velocity), ToJolt(body.angularVelocity));
                    }
                }

                if (deltaTime > 0.0f || recipe.type != BodyType::Kinematic)
                {
                    item.lastPosition = transform.position;
                    item.lastRotation = transform.rotation;
                }

                item.lastVelocity = body.velocity;
                item.lastAngularVelocity = body.angularVelocity;

                if (body.restitution != item.lastRestitution)
                {
                    bodies.SetRestitution(item.bodyId, std::clamp(body.restitution, 0.0f, 1.0f));
                    item.lastRestitution = body.restitution;
                }

                if (body.friction != item.lastFriction)
                {
                    bodies.SetFriction(item.bodyId, std::max(body.friction, 0.0f));
                    item.lastFriction = body.friction;
                }

                if (body.gravityScale != item.lastGravityScale)
                {
                    bodies.SetGravityFactor(item.bodyId, body.gravityScale);
                    item.lastGravityScale = body.gravityScale;
                }
            }

            SyncFoliage(objects);

            // Objetos destruidos, desativados ou que perderam o colisor.
            for (auto it = tracked.begin(); it != tracked.end();)
            {
                if (!it->second.seen)
                {
                    DestroyBody(it->second);
                    it = tracked.erase(it);
                }
                else
                {
                    ++it;
                }
            }
        }

        static bool SameJoint(const JointSettings& a, const JointSettings& b)
        {
            // Motor (velocidade/forca) muda na hora, sem recriar.
            return a.type == b.type && a.target == b.target && a.anchor == b.anchor && a.targetAnchor == b.targetAnchor &&
                   a.axis == b.axis && a.limits == b.limits && a.minLimit == b.minLimit && a.maxLimit == b.maxLimit &&
                   a.minDistance == b.minDistance && a.maxDistance == b.maxDistance &&
                   a.springFrequency == b.springFrequency && a.springDamping == b.springDamping && a.motor == b.motor;
        }

        static JPH::Vec3 Perpendicular(JPH::Vec3Arg axis)
        {
            return axis.GetNormalizedPerpendicular();
        }

        GameObject* FindByName(const ObjectList& objects, const std::string& name)
        {
            for (const auto& pointer : objects)
            {
                if (pointer->IsActiveInHierarchy() && name == pointer->GetName())
                {
                    return pointer.get();
                }
            }

            return nullptr;
        }

        JPH::Ref<JPH::Constraint> CreateJoint(const GameObject& owner, const GameObject* target, JPH::Body& a, JPH::Body& b)
        {
            const JointSettings& j = owner.GetJoint();
            const Matrix4 world = owner.GetWorldMatrix();
            const JPH::RVec3 point = ToJolt(world.TransformPoint(j.anchor));
            JPH::Vec3 axis = ToJolt(world.TransformDirection(j.axis));
            axis = axis.LengthSq() > 1e-8f ? axis.Normalized() : JPH::Vec3::sAxisY();

            // Corda/mola: o ponto no outro objeto (no mundo, se nao houver outro).
            const JPH::RVec3 otherPoint = target
                ? ToJolt(target->GetWorldMatrix().TransformPoint(j.targetAnchor))
                : ToJolt(j.targetAnchor);

            const float toRadians = JPH::JPH_PI / 180.0f;

            switch (j.type)
            {
            case JointType::Fixed:
            {
                JPH::FixedConstraintSettings settings;
                settings.mAutoDetectPoint = true;
                return settings.Create(b, a); // dono = corpo 2: angulos e motor no sentido do dono
            }
            case JointType::Point:
            {
                JPH::PointConstraintSettings settings;
                settings.mSpace = JPH::EConstraintSpace::WorldSpace;
                settings.mPoint1 = settings.mPoint2 = point;
                return settings.Create(b, a); // dono = corpo 2: angulos e motor no sentido do dono
            }
            case JointType::Hinge:
            {
                JPH::HingeConstraintSettings settings;
                settings.mSpace = JPH::EConstraintSpace::WorldSpace;
                settings.mPoint1 = settings.mPoint2 = point;
                settings.mHingeAxis1 = settings.mHingeAxis2 = axis;
                settings.mNormalAxis1 = settings.mNormalAxis2 = Perpendicular(axis);

                if (j.limits)
                {
                    settings.mLimitsMin = std::clamp(std::min(j.minLimit, j.maxLimit), -180.0f, 0.0f) * toRadians;
                    settings.mLimitsMax = std::clamp(std::max(j.minLimit, j.maxLimit), 0.0f, 180.0f) * toRadians;
                }

                settings.mMotorSettings.SetTorqueLimit(std::max(j.motorForce, 0.0f));
                return settings.Create(b, a); // dono = corpo 2: angulos e motor no sentido do dono
            }
            case JointType::Slider:
            {
                JPH::SliderConstraintSettings settings;
                settings.mSpace = JPH::EConstraintSpace::WorldSpace;
                settings.mPoint1 = settings.mPoint2 = point;
                settings.mSliderAxis1 = settings.mSliderAxis2 = axis;
                settings.mNormalAxis1 = settings.mNormalAxis2 = Perpendicular(axis);

                if (j.limits)
                {
                    settings.mLimitsMin = std::min(j.minLimit, j.maxLimit);
                    settings.mLimitsMax = std::max(j.minLimit, j.maxLimit);
                }

                settings.mMotorSettings.SetForceLimit(std::max(j.motorForce, 0.0f));
                return settings.Create(b, a); // dono = corpo 2: angulos e motor no sentido do dono
            }
            case JointType::Distance:
            case JointType::Spring:
            {
                JPH::DistanceConstraintSettings settings;
                settings.mSpace = JPH::EConstraintSpace::WorldSpace;
                settings.mPoint1 = otherPoint; // corpo 1 = o outro
                settings.mPoint2 = point;

                const float current = static_cast<float>((point - otherPoint).Length());

                if (j.type == JointType::Distance)
                {
                    // Corda: pode ficar frouxa (min 0), nao estica alem do max.
                    settings.mMinDistance = j.minDistance >= 0.0f ? j.minDistance : 0.0f;
                    settings.mMaxDistance = j.maxDistance >= 0.0f ? j.maxDistance : current;
                }
                else
                {
                    settings.mMinDistance = j.minDistance >= 0.0f ? j.minDistance : current;
                    settings.mMaxDistance = j.maxDistance >= 0.0f ? j.maxDistance : current;
                    settings.mLimitsSpringSettings.mFrequency = std::max(j.springFrequency, 0.0f);
                    settings.mLimitsSpringSettings.mDamping = std::clamp(j.springDamping, 0.0f, 1.0f);
                }

                settings.mMaxDistance = std::max(settings.mMaxDistance, settings.mMinDistance);
                return settings.Create(b, a); // dono = corpo 2: angulos e motor no sentido do dono
            }
            }

            return nullptr;
        }

        void ApplyMotor(JointRecord& record)
        {
            const JointSettings& j = record.settings;

            if (!record.constraint || !j.motor)
            {
                return;
            }

            if (j.type == JointType::Hinge)
            {
                auto* hinge = static_cast<JPH::HingeConstraint*>(record.constraint.GetPtr());
                hinge->SetMotorState(JPH::EMotorState::Velocity);
                hinge->SetTargetAngularVelocity(j.motorSpeed * JPH::JPH_PI / 180.0f);
                hinge->GetMotorSettings().SetTorqueLimit(std::max(j.motorForce, 0.0f));
            }
            else if (j.type == JointType::Slider)
            {
                auto* slider = static_cast<JPH::SliderConstraint*>(record.constraint.GetPtr());
                slider->SetMotorState(JPH::EMotorState::Velocity);
                slider->SetTargetVelocity(j.motorSpeed);
                slider->GetMotorSettings().SetForceLimit(std::max(j.motorForce, 0.0f));
            }
        }

        void SyncJoints(const ObjectList& objects)
        {
            for (auto& entry : joints) entry.second.seen = false;

            JPH::BodyInterface& bodies = system->GetBodyInterface();

            for (const auto& pointer : objects)
            {
                GameObject& owner = *pointer;

                if (!owner.HasJoint() || !owner.IsActiveInHierarchy())
                {
                    continue;
                }

                auto ownerIt = tracked.find(owner.GetId());

                if (ownerIt == tracked.end() || ownerIt->second.character)
                {
                    continue;
                }

                const JointSettings& settings = owner.GetJoint();
                GameObject* target = settings.target.empty() ? nullptr : FindByName(objects, settings.target);
                JPH::BodyID targetId;

                if (target)
                {
                    auto targetIt = tracked.find(target->GetId());

                    if (targetIt == tracked.end() || target == &owner)
                    {
                        continue; // o outro ainda nao tem corpo
                    }

                    targetId = targetIt->second.bodyId;
                }

                auto it = joints.find(owner.GetId());

                if (it != joints.end() && (!SameJoint(it->second.settings, settings) ||
                                           it->second.bodyA != ownerIt->second.bodyId || it->second.bodyB != targetId))
                {
                    DestroyJoint(it->second);
                    joints.erase(it);
                    it = joints.end();
                }

                if (it == joints.end())
                {
                    JointRecord record;
                    record.bodyA = ownerIt->second.bodyId;
                    record.bodyB = targetId;
                    record.settings = settings;

                    if (targetId.IsInvalid())
                    {
                        JPH::BodyLockWrite lock(system->GetBodyLockInterface(), record.bodyA);

                        if (lock.Succeeded())
                        {
                            record.constraint = CreateJoint(owner, nullptr, lock.GetBody(), JPH::Body::sFixedToWorld);
                        }
                    }
                    else
                    {
                        const JPH::BodyID ids[2] = { record.bodyA, record.bodyB };
                        JPH::BodyLockMultiWrite lock(system->GetBodyLockInterface(), ids, 2);
                        JPH::Body* a = lock.GetBody(0);
                        JPH::Body* b = lock.GetBody(1);

                        if (a && b)
                        {
                            record.constraint = CreateJoint(owner, target, *a, *b);
                        }
                    }

                    if (!record.constraint)
                    {
                        continue;
                    }

                    system->AddConstraint(record.constraint);
                    it = joints.emplace(owner.GetId(), record).first;
                }

                it->second.settings.motorSpeed = settings.motorSpeed;
                it->second.settings.motorForce = settings.motorForce;
                it->second.seen = true;
                ApplyMotor(it->second);

                bodies.ActivateBody(it->second.bodyA);
            }

            for (auto it = joints.begin(); it != joints.end();)
            {
                if (!it->second.seen)
                {
                    DestroyJoint(it->second);
                    it = joints.erase(it);
                }
                else
                {
                    ++it;
                }
            }
        }

        static bool SameVehicle(const VehicleSettings& a, const VehicleSettings& b)
        {
            return a.wheelRadius == b.wheelRadius && a.wheelWidth == b.wheelWidth && a.suspensionLength == b.suspensionLength &&
                   a.suspensionFrequency == b.suspensionFrequency && a.suspensionDamping == b.suspensionDamping &&
                   a.engineTorque == b.engineTorque && a.maxRpm == b.maxRpm && a.maxSteerAngle == b.maxSteerAngle &&
                   a.brakeTorque == b.brakeTorque && a.fourWheelDrive == b.fourWheelDrive && a.wheelPositions == b.wheelPositions;
        }

        void SyncVehicles(const ObjectList& objects)
        {
            for (auto& entry : vehicles) entry.second.seen = false;

            for (const auto& pointer : objects)
            {
                GameObject& owner = *pointer;

                if (!owner.HasVehicle() || !owner.IsActiveInHierarchy())
                {
                    continue;
                }

                auto ownerIt = tracked.find(owner.GetId());

                if (ownerIt == tracked.end() || ownerIt->second.recipe.type != BodyType::Dynamic)
                {
                    continue;
                }

                VehicleSettings& settings = owner.GetVehicle();
                auto it = vehicles.find(owner.GetId());

                if (it != vehicles.end() && (!SameVehicle(it->second.settings, settings) || it->second.body != ownerIt->second.bodyId))
                {
                    DestroyVehicle(it->second);
                    vehicles.erase(it);
                    it = vehicles.end();
                }

                if (it == vehicles.end())
                {
                    VehicleRecord record;
                    record.body = ownerIt->second.bodyId;
                    record.settings = settings;

                    // Rodas: as posicoes dadas ou os 4 cantos de baixo do colisor.
                    std::vector<Vector3> positions = settings.wheelPositions;

                    if (positions.size() != 4)
                    {
                        const BodyRecipe& recipe = ownerIt->second.recipe;
                        const Vector3 half = recipe.halfExtents;
                        const float x = half.x;
                        const float y = recipe.offset.y - half.y * 0.9f;
                        const float z = half.z - settings.wheelRadius * 1.3f;
                        positions = { { x, y, z }, { -x, y, z }, { x, y, -z }, { -x, y, -z } };
                    }

                    JPH::VehicleConstraintSettings vehicle;
                    vehicle.mUp = JPH::Vec3::sAxisY();
                    vehicle.mForward = JPH::Vec3::sAxisZ();
                    vehicle.mMaxPitchRollAngle = JPH::DegreesToRadians(70.0f);
                    vehicle.mWheels.resize(4);

                    for (int i = 0; i < 4; ++i)
                    {
                        JPH::WheelSettingsWV* wheel = new JPH::WheelSettingsWV();
                        wheel->mPosition = ToJolt(positions[static_cast<size_t>(i)]);
                        wheel->mSuspensionDirection = JPH::Vec3(0.0f, -1.0f, 0.0f);
                        wheel->mSteeringAxis = JPH::Vec3::sAxisY();
                        wheel->mWheelUp = JPH::Vec3::sAxisY();
                        wheel->mWheelForward = JPH::Vec3::sAxisZ();
                        wheel->mSuspensionMinLength = 0.05f;
                        wheel->mSuspensionMaxLength = 0.05f + std::max(settings.suspensionLength, 0.01f);
                        wheel->mSuspensionSpring.mFrequency = std::max(settings.suspensionFrequency, 0.1f);
                        wheel->mSuspensionSpring.mDamping = std::clamp(settings.suspensionDamping, 0.0f, 1.0f);
                        wheel->mRadius = std::max(settings.wheelRadius, 0.05f);
                        wheel->mWidth = std::max(settings.wheelWidth, 0.02f);
                        wheel->mMaxSteerAngle = i < 2 ? JPH::DegreesToRadians(std::clamp(settings.maxSteerAngle, 0.0f, 80.0f)) : 0.0f;
                        wheel->mMaxBrakeTorque = std::max(settings.brakeTorque, 0.0f);
                        wheel->mMaxHandBrakeTorque = i < 2 ? 0.0f : std::max(settings.brakeTorque * 2.0f, 0.0f);
                        vehicle.mWheels[static_cast<size_t>(i)] = wheel;
                    }

                    JPH::WheeledVehicleControllerSettings* controller = new JPH::WheeledVehicleControllerSettings();
                    controller->mEngine.mMaxTorque = std::max(settings.engineTorque, 1.0f);
                    controller->mEngine.mMaxRPM = std::max(settings.maxRpm, 1000.0f);

                    controller->mDifferentials.resize(settings.fourWheelDrive ? 2 : 1);
                    controller->mDifferentials[0].mLeftWheel = 2;
                    controller->mDifferentials[0].mRightWheel = 3;

                    if (settings.fourWheelDrive)
                    {
                        controller->mDifferentials[0].mEngineTorqueRatio = 0.5f;
                        controller->mDifferentials[1].mLeftWheel = 0;
                        controller->mDifferentials[1].mRightWheel = 1;
                        controller->mDifferentials[1].mEngineTorqueRatio = 0.5f;
                    }

                    vehicle.mController = controller;

                    {
                        JPH::BodyLockWrite lock(system->GetBodyLockInterface(), record.body);

                        if (!lock.Succeeded())
                        {
                            continue;
                        }

                        record.constraint = new JPH::VehicleConstraint(lock.GetBody(), vehicle);
                    }

                    record.tester = new JPH::VehicleCollisionTesterCastCylinder(Layers::Moving);
                    record.constraint->SetVehicleCollisionTester(record.tester);
                    system->AddConstraint(record.constraint);
                    system->AddStepListener(record.constraint);
                    it = vehicles.emplace(owner.GetId(), record).first;
                }

                it->second.seen = true;

                // Comandos do motorista. Re com o carro ainda indo para frente = freio.
                float forward = std::clamp(settings.throttle, -1.0f, 1.0f);
                float brake = std::clamp(settings.brake, 0.0f, 1.0f);
                const float speed = settings.speed / 3.6f;

                if ((forward < 0.0f && speed > 1.0f) || (forward > 0.0f && speed < -1.0f))
                {
                    brake = std::max(brake, std::fabs(forward));
                    forward = 0.0f;
                }

                auto* controller = static_cast<JPH::WheeledVehicleController*>(it->second.constraint->GetController());
                controller->SetDriverInput(forward, std::clamp(settings.steering, -1.0f, 1.0f), brake, std::clamp(settings.handBrake, 0.0f, 1.0f));

                if (forward != 0.0f || settings.steering != 0.0f || brake > 0.0f)
                {
                    system->GetBodyInterface().ActivateBody(it->second.body);
                }
            }

            for (auto it = vehicles.begin(); it != vehicles.end();)
            {
                if (!it->second.seen)
                {
                    DestroyVehicle(it->second);
                    it = vehicles.erase(it);
                }
                else
                {
                    ++it;
                }
            }
        }

        // Depois do passo: velocidade, rpm e as rodas visuais.
        void ReadVehicles(const ObjectList& objects)
        {
            for (auto& entry : vehicles)
            {
                auto owner = tracked.find(entry.first);

                if (owner == tracked.end())
                {
                    continue;
                }

                GameObject& object = *owner->second.object;
                VehicleSettings& settings = object.GetVehicle();
                VehicleRecord& record = entry.second;

                JPH::BodyLockRead lock(system->GetBodyLockInterface(), record.body);

                if (!lock.Succeeded())
                {
                    continue;
                }

                const JPH::Body& body = lock.GetBody();
                const JPH::Vec3 forward = body.GetRotation() * JPH::Vec3::sAxisZ();
                settings.speed = body.GetLinearVelocity().Dot(forward) * 3.6f;

                auto* controller = static_cast<JPH::WheeledVehicleController*>(record.constraint->GetController());
                settings.rpm = controller->GetEngine().GetCurrentRPM();
                settings.gear = controller->GetTransmission().GetCurrentGear();

                for (size_t i = 0; i < settings.wheelObjects.size() && i < 4; ++i)
                {
                    if (settings.wheelObjects[i].empty())
                    {
                        continue;
                    }

                    GameObject* wheel = FindByName(objects, settings.wheelObjects[i]);

                    if (!wheel)
                    {
                        continue;
                    }

                    // Cilindro (eixo Y) deitado como roda: eixo vira o "direita" da roda.
                    const JPH::RMat44 transform = record.constraint->GetWheelWorldTransform(static_cast<JPH::uint>(i), JPH::Vec3::sAxisY(), JPH::Vec3::sAxisX());
                    Matrix4 worldMatrix;

                    for (int column = 0; column < 4; ++column)
                    {
                        const JPH::Vec4 c = column < 3 ? JPH::Vec4(transform.GetColumn3(column), 0.0f) : JPH::Vec4(JPH::Vec3(transform.GetTranslation()), 1.0f);
                        worldMatrix.m[column * 4 + 0] = c.GetX();
                        worldMatrix.m[column * 4 + 1] = c.GetY();
                        worldMatrix.m[column * 4 + 2] = c.GetZ();
                        worldMatrix.m[column * 4 + 3] = c.GetW();
                    }

                    Matrix4 local = worldMatrix;

                    if (const GameObject* parent = wheel->GetParent())
                    {
                        const Matrix4 parentWorld = parent->GetWorldMatrix();
                        // Tira a escala do pai da conta (so posicao/giro).
                        local = parentWorld.Inverse() * worldMatrix;
                    }

                    Vector3 axisX(local.m[0], local.m[1], local.m[2]);
                    Vector3 axisY(local.m[4], local.m[5], local.m[6]);
                    Vector3 axisZ(local.m[8], local.m[9], local.m[10]);
                    axisX = axisX.Normalized();
                    axisY = axisY.Normalized();
                    axisZ = axisZ.Normalized();

                    const JPH::Mat44 rotation(JPH::Vec4(axisX.x, axisX.y, axisX.z, 0.0f), JPH::Vec4(axisY.x, axisY.y, axisY.z, 0.0f),
                                              JPH::Vec4(axisZ.x, axisZ.y, axisZ.z, 0.0f), JPH::Vec4(0.0f, 0.0f, 0.0f, 1.0f));

                    Transform& wheelTransform = wheel->GetTransform();
                    wheelTransform.position = Vector3(local.m[12], local.m[13], local.m[14]);
                    wheelTransform.rotation = ToEuler(rotation.GetQuaternion().Normalized());
                }
            }
        }

        void UpdateCharacter(Tracked& item, float deltaTime, const Vector3& worldGravity)
        {
            GameObject& object = *item.object;
            RigidBody& body = object.GetBody();
            JPH::CharacterVirtual& character = *item.character;
            JPH::BodyInterface& bodies = system->GetBodyInterface();

            character.SetMaxSlopeAngle(JPH::DegreesToRadians(std::clamp(body.maxSlope, 0.0f, 89.0f)));
            character.SetMass(std::max(body.mass, 1.0f));

            const JPH::Vec3 gravityVector = ToJolt(worldGravity) * body.gravityScale;
            const bool wasOnGround = character.GetGroundState() == JPH::CharacterVirtual::EGroundState::OnGround;

            // Andar = o que o jogo pediu em X/Z. Em Y: gravidade no ar;
            // no chao fica parado (a nao ser que o jogo mande pular).
            JPH::Vec3 velocity(body.velocity.x, body.velocity.y, body.velocity.z);

            if (wasOnGround && body.velocity.y <= 0.0f)
            {
                // Em cima de plataforma movel: vai junto com ela.
                velocity.SetY(character.GetGroundVelocity().GetY());
                velocity += JPH::Vec3(character.GetGroundVelocity().GetX(), 0.0f, character.GetGroundVelocity().GetZ());
            }
            else
            {
                velocity.SetY(body.velocity.y + gravityVector.GetY() * deltaTime);
            }

            // Nao deixa "escalar" rampa mais inclinada que o maximo.
            velocity = character.CancelVelocityTowardsSteepSlopes(velocity);

            character.SetLinearVelocity(velocity);

            JPH::CharacterVirtual::ExtendedUpdateSettings settings;
            const float step = std::max(body.stepHeight, 0.0f);
            settings.mWalkStairsStepUp = JPH::Vec3(0.0f, step, 0.0f);
            settings.mStickToFloorStepDown = JPH::Vec3(0.0f, -std::max(step, 0.05f), 0.0f);

            const JPH::DefaultBroadPhaseLayerFilter broadPhaseFilter(*layerVsBroadPhase, Layers::Moving);
            const JPH::DefaultObjectLayerFilter layerFilter(*layerPairs, Layers::Moving);
            const JPH::IgnoreSingleBodyFilter bodyFilter(item.bodyId); // o proprio corpo
            const JPH::ShapeFilter shapeFilter;

            character.ExtendedUpdate(deltaTime, gravityVector, settings,
                                     broadPhaseFilter, layerFilter, bodyFilter, shapeFilter,
                                     *globals.tempAllocator);

            const JPH::RVec3 position = character.GetPosition();
            const bool onGround = character.GetGroundState() == JPH::CharacterVirtual::EGroundState::OnGround;

            Vector3 newVelocity = FromJolt(character.GetLinearVelocity());

            // Pisou no chao: zera a queda (a velocidade de andar continua a do jogo).
            if (onGround && newVelocity.y < 0.0f)
            {
                newVelocity.y = 0.0f;
            }

            body.velocity = Vector3(body.velocity.x, newVelocity.y, body.velocity.z);
            body.grounded = onGround;

            // O corpo acompanha (com velocidade, para empurrar os outros).
            bodies.MoveKinematic(item.bodyId, position, JPH::Quat::sIdentity(), deltaTime);

            if (!object.GetParent())
            {
                object.GetTransform().position = Vector3(
                    static_cast<float>(position.GetX()),
                    static_cast<float>(position.GetY()),
                    static_cast<float>(position.GetZ()));
            }

            item.lastPosition = object.GetTransform().position;
            item.lastVelocity = body.velocity;
        }

        GameObject* ObjectOf(const JPH::BodyID& bodyId) const
        {
            const auto it = tracked.find(system->GetBodyInterface().GetUserData(bodyId));

            return it != tracked.end() ? it->second.object : nullptr;
        }
    };

    PhysicsWorld::PhysicsWorld()
        : impl(std::make_unique<Impl>())
    {
    }

    PhysicsWorld::~PhysicsWorld() = default;

    const char* PhysicsWorld::GetBackendName()
    {
        return "Jolt Physics";
    }

    void PhysicsWorld::Clear()
    {
        if (impl->system)
        {
            impl->RemoveAllConstraints();

            for (auto& entry : impl->tracked)
            {
                impl->DestroyBody(entry.second);
            }

            for (auto& entry : impl->foliageBodies)
            {
                impl->DestroyFoliageBody(entry.second);
            }
        }

        impl->tracked.clear();
        impl->foliageBodies.clear();
        impl->listener.Take(); // descarta contatos pendentes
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

    bool ComputeWorldShape(const GameObject& object, WorldShape& outShape)
    {
        const Collider& collider = object.GetCollider();

        if (collider.shape == ColliderShape::None)
        {
            return false;
        }

        const WorldPose pose = DecomposeWorld(object);

        // Para desenho e consultas: capsula, cilindro e malha sao
        // aproximados pela caixa (girada) que os envolve.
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
        outShape.center = object.GetWorldMatrix().TransformPoint(localCenter);
        outShape.rotation = pose.rotationMatrix;

        if (collider.shape == ColliderShape::Sphere)
        {
            outShape.radius = collider.radius * std::max(pose.scale.x, std::max(pose.scale.y, pose.scale.z));
            outShape.halfExtents = Vector3(outShape.radius, outShape.radius, outShape.radius);
        }
        else
        {
            outShape.radius = 0.0f;
            outShape.halfExtents = localHalf * pose.scale;
        }

        return true;
    }

    void PhysicsWorld::Step(const ObjectList& objects, float deltaTime)
    {
        if (deltaTime <= 0.0f)
        {
            return;
        }

        // Cena sem nenhum colisor: nem inicia a Jolt.
        if (!impl->system)
        {
            const bool anyCollider = std::any_of(objects.begin(), objects.end(),
                [](const std::unique_ptr<GameObject>& object) { return object->HasCollider(); });

            if (!anyCollider)
            {
                return;
            }
        }

        impl->Sync(objects, deltaTime);
        impl->SyncJoints(objects);
        impl->SyncVehicles(objects);

        JPH::PhysicsSystem& system = *impl->system;
        JPH::BodyInterface& bodies = system.GetBodyInterface();

        system.SetGravity(ToJolt(gravity));

        for (auto& entry : impl->tracked)
        {
            entry.second.object->GetBody().grounded = false;
        }

        // ---- Personagens (controlador) ----
        for (auto& entry : impl->tracked)
        {
            Tracked& item = entry.second;

            if (!item.character)
            {
                continue;
            }

            impl->UpdateCharacter(item, deltaTime, gravity);
        }

        // Um passo de colisao a cada ~1/60 s (recomendacao da Jolt).
        const int steps = std::clamp(static_cast<int>(std::ceil(deltaTime * 60.0f - 0.01f)), 1, 6);

        system.Update(deltaTime, steps, globals.tempAllocator.get(), globals.jobSystem.get());

        // ---- Traz o resultado de volta para os objetos ----
        for (auto& entry : impl->tracked)
        {
            Tracked& item = entry.second;
            GameObject& object = *item.object;
            RigidBody& body = object.GetBody();

            if (item.recipe.type == BodyType::Static)
            {
                continue;
            }

            JPH::RVec3 position;
            JPH::Quat rotation;
            bodies.GetPositionAndRotation(item.bodyId, position, rotation);

            Transform& transform = object.GetTransform();

            // (Corpos que se movem devem ser objetos sem pai.)
            if (!object.GetParent())
            {
                transform.position = Vector3(
                    static_cast<float>(position.GetX()),
                    static_cast<float>(position.GetY()),
                    static_cast<float>(position.GetZ()));

                if (item.recipe.type == BodyType::Dynamic && !item.recipe.freezeRotation)
                {
                    transform.rotation = ToEuler(rotation);
                }
            }

            if (item.recipe.type == BodyType::Dynamic)
            {
                JPH::Vec3 linear;
                JPH::Vec3 angular;
                bodies.GetLinearAndAngularVelocity(item.bodyId, linear, angular);

                body.velocity = FromJolt(linear);
                body.angularVelocity = FromJolt(angular);
            }

            item.lastPosition = transform.position;
            item.lastRotation = transform.rotation;
            item.lastVelocity = body.velocity;
            item.lastAngularVelocity = body.angularVelocity;
        }

        impl->ReadVehicles(objects);

        // ---- Contatos: 'grounded' e eventos de entrar / sair ----
        std::set<PairKey> currentPairs;

        for (const ContactRecord& record : impl->listener.Take())
        {
            currentPairs.emplace(std::min(record.idA, record.idB), std::max(record.idA, record.idB));

            if (!record.touching)
            {
                continue;
            }

            const auto a = impl->tracked.find(record.idA);
            const auto b = impl->tracked.find(record.idB);

            if (a == impl->tracked.end() || b == impl->tracked.end())
            {
                continue;
            }

            // Gatilho nao e "chao".
            if (a->second.recipe.trigger || b->second.recipe.trigger)
            {
                continue;
            }

            // "No chao" = apoiado em algo E nao subindo em relacao a ele.
            // (No frame do pulo o contato ainda existe; sem a segunda
            // condicao daria para pular duas vezes seguidas.)
            RigidBody& bodyA = a->second.object->GetBody();
            RigidBody& bodyB = b->second.object->GetBody();

            const float risingB = bodyB.velocity.y - bodyA.velocity.y;

            // A normal aponta de A para B. Para cima: B esta sobre A.
            if (record.normalY > GroundNormalY && b->second.recipe.type == BodyType::Dynamic && risingB < 0.5f)
            {
                bodyB.grounded = true;
            }

            if (record.normalY < -GroundNormalY && a->second.recipe.type == BodyType::Dynamic && -risingB < 0.5f)
            {
                bodyA.grounded = true;
            }
        }

        std::vector<std::pair<GameObject*, GameObject*>> entered;
        std::vector<std::pair<GameObject*, GameObject*>> exited;

        const auto find = [this](std::uint64_t id) -> GameObject*
        {
            const auto it = impl->tracked.find(id);
            return it != impl->tracked.end() ? it->second.object : nullptr;
        };

        for (const PairKey& pair : currentPairs)
        {
            if (previousPairs.find(pair) == previousPairs.end())
            {
                GameObject* first = find(pair.first);
                GameObject* second = find(pair.second);

                if (first && second)
                {
                    entered.emplace_back(first, second);
                }
            }
        }

        for (const PairKey& pair : previousPairs)
        {
            if (currentPairs.find(pair) != currentPairs.end())
            {
                continue;
            }

            // Se um dos dois foi destruido/desativado, nao ha quem avisar.
            GameObject* first = find(pair.first);
            GameObject* second = find(pair.second);

            if (first && second)
            {
                exited.emplace_back(first, second);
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
        const Vector3 dir = direction.Normalized();

        if (dir.LengthSquared() == 0.0f || maxDistance <= 0.0f)
        {
            return false;
        }

        // Garante que objetos criados/movidos neste frame ja contam.
        if (syncFirst)
        {
            impl->Sync(objects, 0.0f);
        }

        JPH::BodyID ignoreId;

        if (ignore)
        {
            const auto it = impl->tracked.find(ignore->GetId());

            if (it != impl->tracked.end())
            {
                ignoreId = it->second.bodyId;
            }
        }

        const JPH::RRayCast ray(
            JPH::RVec3(origin.x, origin.y, origin.z),
            ToJolt(dir * maxDistance));

        JPH::RayCastResult hit;
        const RayFilter filter(ignoreId);

        if (!impl->system->GetNarrowPhaseQuery().CastRay(ray, hit, {}, {}, filter))
        {
            return false;
        }

        GameObject* object = impl->ObjectOf(hit.mBodyID);

        if (!object)
        {
            return false;
        }

        outHit.object = object;
        outHit.distance = hit.mFraction * maxDistance;
        outHit.point = origin + dir * outHit.distance;
        outHit.normal = -dir;

        // Direcao da superficie no ponto atingido.
        JPH::BodyLockRead lock(impl->system->GetBodyLockInterface(), hit.mBodyID);

        if (lock.Succeeded())
        {
            const JPH::RVec3 point(outHit.point.x, outHit.point.y, outHit.point.z);
            outHit.normal = FromJolt(lock.GetBody().GetWorldSpaceSurfaceNormal(hit.mSubShapeID2, point));
        }

        return true;
    }

    void PhysicsWorld::SyncForQueries(const ObjectList& objects) const
    {
        impl->Sync(objects, 0.0f);
    }

    void PhysicsWorld::OverlapSphere(
        const ObjectList& objects,
        const Vector3& center,
        float radius,
        std::vector<GameObject*>& outObjects
    ) const
    {
        outObjects.clear();

        if (radius <= 0.0f)
        {
            return;
        }

        impl->Sync(objects, 0.0f);

        const JPH::SphereShape sphere(radius);
        sphere.SetEmbedded(); // vive na pilha: a Jolt nao deve tentar apagar

        const JPH::RVec3 position(center.x, center.y, center.z);

        JPH::AllHitCollisionCollector<JPH::CollideShapeCollector> collector;

        impl->system->GetNarrowPhaseQuery().CollideShape(
            &sphere,
            JPH::Vec3::sReplicate(1.0f),
            JPH::RMat44::sTranslation(position),
            JPH::CollideShapeSettings(),
            position,
            collector);

        for (const JPH::CollideShapeResult& result : collector.mHits)
        {
            GameObject* object = impl->ObjectOf(result.mBodyID2);

            if (object && std::find(outObjects.begin(), outObjects.end(), object) == outObjects.end())
            {
                outObjects.push_back(object);
            }
        }
    }
}

#endif // VERTEX_USE_JOLT
