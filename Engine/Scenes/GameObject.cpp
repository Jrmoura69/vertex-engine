#include "GameObject.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace Vertex
{
    namespace
    {
        std::uint64_t nextObjectId = 1;
    }

    GameObject::GameObject()
        : GameObject("GameObject")
    {
    }

    GameObject::GameObject(const char* objectName)
        : name(objectName ? objectName : "GameObject"),
          transform(),
          parent(nullptr),
          mesh(),
          meshSource(),
          gpuMesh(),
          material(),
          hasMesh(false),
          meshDirty(false),
          active(true),
          castShadows(true),
          rotationSpeed(0.0f, 0.0f, 0.0f),
          id(nextObjectId++)
    {
    }

    GameObject::~GameObject() = default;

    const char* GameObject::GetName() const
    {
        return name.c_str();
    }

    void GameObject::SetName(const char* objectName)
    {
        name = objectName ? objectName : "GameObject";
    }

    Transform& GameObject::GetTransform()
    {
        return transform;
    }

    const Transform& GameObject::GetTransform() const
    {
        return transform;
    }

    void GameObject::SetParent(GameObject* newParent)
    {
        // Nao permite ciclos (ser pai de si mesmo ou de um ancestral).
        for (GameObject* ancestor = newParent; ancestor; ancestor = ancestor->parent)
        {
            if (ancestor == this)
            {
                return;
            }
        }

        parent = newParent;
    }

    GameObject* GameObject::GetParent() const
    {
        return parent;
    }

    Matrix4 GameObject::GetWorldMatrix() const
    {
        const Matrix4 local = transform.GetMatrix();

        return parent ? parent->GetWorldMatrix() * local : local;
    }

    Matrix4 GameObject::GetWorldNormalMatrix() const
    {
        // A inversa-transposta de (Pai * Filho) e o produto das
        // inversas-transpostas de cada um.
        const Matrix4 local = transform.GetNormalMatrix();

        return parent ? parent->GetWorldNormalMatrix() * local : local;
    }

    Vector3 GameObject::GetWorldPosition() const
    {
        return parent
            ? parent->GetWorldMatrix().TransformPoint(transform.position)
            : transform.position;
    }

    Vector3 GameObject::GetWorldScale() const
    {
        Vector3 scale(
            std::fabs(transform.scale.x),
            std::fabs(transform.scale.y),
            std::fabs(transform.scale.z)
        );

        return parent ? parent->GetWorldScale() * scale : scale;
    }

    std::uint64_t GameObject::GetId() const
    {
        return id;
    }

    void GameObject::SetBoxCollider(const Vector3& halfExtents, const Vector3& offset)
    {
        collider.shape = ColliderShape::Box;
        collider.halfExtents = Vector3(
            std::fabs(halfExtents.x),
            std::fabs(halfExtents.y),
            std::fabs(halfExtents.z)
        );
        collider.offset = offset;
    }

    void GameObject::SetSphereCollider(float radius, const Vector3& offset)
    {
        collider.shape = ColliderShape::Sphere;
        collider.radius = std::fabs(radius);
        collider.offset = offset;
    }

    void GameObject::SetCapsuleCollider(float radius, float halfHeight, const Vector3& offset)
    {
        collider.shape = ColliderShape::Capsule;
        collider.radius = std::max(std::fabs(radius), 0.001f);
        collider.halfHeight = std::fabs(halfHeight);
        collider.offset = offset;
    }

    void GameObject::SetCylinderCollider(float radius, float halfHeight, const Vector3& offset)
    {
        collider.shape = ColliderShape::Cylinder;
        collider.radius = std::max(std::fabs(radius), 0.001f);
        collider.halfHeight = std::max(std::fabs(halfHeight), 0.001f);
        collider.offset = offset;
    }

    bool GameObject::SetMeshCollider()
    {
        if (!hasMesh || mesh.GetVertexCount() < 3)
        {
            return false;
        }

        collider.shape = ColliderShape::Mesh;
        collider.offset = Vector3(0.0f, 0.0f, 0.0f);

        return true;
    }

    bool GameObject::FitCapsuleColliderToMesh()
    {
        Vector3 minimum;
        Vector3 maximum;

        if (!hasMesh || !mesh.GetBounds(minimum, maximum))
        {
            return false;
        }

        const Vector3 size = maximum - minimum;
        const float radius = std::max(std::max(size.x, size.z) * 0.5f, 0.01f);
        const float halfHeight = std::max(size.y * 0.5f - radius, 0.0f);

        SetCapsuleCollider(radius, halfHeight, (minimum + maximum) * 0.5f);

        return true;
    }

    bool GameObject::FitCylinderColliderToMesh()
    {
        Vector3 minimum;
        Vector3 maximum;

        if (!hasMesh || !mesh.GetBounds(minimum, maximum))
        {
            return false;
        }

        const Vector3 size = maximum - minimum;

        SetCylinderCollider(std::max(size.x, size.z) * 0.5f, size.y * 0.5f, (minimum + maximum) * 0.5f);

        return true;
    }

    bool GameObject::FitBoxColliderToMesh()
    {
        Vector3 minimum;
        Vector3 maximum;

        if (!hasMesh || !mesh.GetBounds(minimum, maximum))
        {
            return false;
        }

        SetBoxCollider((maximum - minimum) * 0.5f, (minimum + maximum) * 0.5f);

        return true;
    }

    bool GameObject::FitSphereColliderToMesh()
    {
        Vector3 minimum;
        Vector3 maximum;

        if (!hasMesh || !mesh.GetBounds(minimum, maximum))
        {
            return false;
        }

        const Vector3 center = (minimum + maximum) * 0.5f;

        // Raio = vertice mais distante do centro.
        float radiusSquared = 0.0f;

        for (const Vertex& vertex : mesh.GetVertices())
        {
            radiusSquared = std::max(radiusSquared, (vertex.position - center).LengthSquared());
        }

        SetSphereCollider(std::sqrt(radiusSquared), center);

        return true;
    }

    bool GameObject::HasAnimator() const
    {
        return hasAnimator;
    }

    Animator& GameObject::GetAnimator()
    {
        return animator;
    }

    const Animator& GameObject::GetAnimator() const
    {
        return animator;
    }

    void GameObject::SetAnimator(std::shared_ptr<const AnimationSet> data, const std::string& modelPath)
    {
        hasAnimator = data != nullptr;
        animator.SetData(std::move(data), modelPath);
    }

    void GameObject::RemoveAnimator()
    {
        hasAnimator = false;
        animator = Animator();
        locomotion = LocomotionSettings();
        movement = LocomotionRuntime();
    }

    bool GameObject::HasTerrain() const
    {
        return hasTerrain;
    }

    Terrain& GameObject::GetTerrain()
    {
        return terrain;
    }

    const Terrain& GameObject::GetTerrain() const
    {
        return terrain;
    }

    Terrain& GameObject::AddTerrain(int resolution, float size, float maxHeight)
    {
        hasTerrain = true;
        terrain = Terrain();
        terrain.resolution = std::clamp(resolution, 2, 1025);
        terrain.size = std::max(size, 1.0f);
        terrain.maxHeight = std::max(maxHeight, 0.0f);
        terrain.Flatten(0.0f);
        RebuildTerrainMesh();
        SetMeshCollider();
        return terrain;
    }

    void GameObject::RemoveTerrain()
    {
        hasTerrain = false;
        terrain = Terrain();
    }

    Water& GameObject::AddWater(float size)
    {
        hasWater = true;
        water = Water();
        water.size = std::max(size, 1.0f);
        RebuildWaterMesh();

        // Translucida, lisa, sem sombra propria.
        MaterialSurface& surface = GetMaterial().GetSurface();
        surface.alphaMode = AlphaMode::Blend;
        surface.opacity = 0.8f;
        GetMaterial().SetRoughness(0.05f);
        GetMaterial().SetMetallic(0.0f);
        SetCastShadows(false);
        RemoveCollider();
        return water;
    }

    void GameObject::SetWater(const Water& settings)
    {
        hasWater = true;
        water = settings;
        water.size = std::max(water.size, 1.0f);
        RebuildWaterMesh();
    }

    void GameObject::RemoveWater()
    {
        hasWater = false;
        water = Water();
    }

    void GameObject::RebuildWaterMesh()
    {
        if (!hasWater)
        {
            return;
        }

        Mesh built;
        water.BuildMesh(built);
        SetMesh(built, MeshSource::WaterMesh());
    }

    bool GameObject::GetWaterHeight(float worldX, float worldZ, float& outY) const
    {
        if (!hasWater)
        {
            return false;
        }

        const Vector3 position = GetWorldPosition();
        const Vector3 scale = GetWorldScale();
        const float halfX = water.size * 0.5f * std::fabs(scale.x);
        const float halfZ = water.size * 0.5f * std::fabs(scale.z);

        if (std::fabs(worldX - position.x) > halfX || std::fabs(worldZ - position.z) > halfZ)
        {
            return false;
        }

        outY = position.y;
        return true;
    }

    void GameObject::RebuildTerrainMesh()
    {
        if (!hasTerrain)
        {
            return;
        }

        Mesh built;
        terrain.BuildMesh(built);
        SetMesh(built, MeshSource::TerrainMesh());
    }

    bool GameObject::GetTerrainHeight(float worldX, float worldZ, float& outY) const
    {
        if (!hasTerrain)
        {
            return false;
        }

        // Terreno sem giro: so posicao e escala do objeto.
        const Vector3 position = GetWorldPosition();
        const Vector3 scale = GetWorldScale();
        const float sx = std::fabs(scale.x) > 1e-6f ? scale.x : 1.0f;
        const float sz = std::fabs(scale.z) > 1e-6f ? scale.z : 1.0f;
        const float localX = (worldX - position.x) / sx;
        const float localZ = (worldZ - position.z) / sz;

        if (!terrain.Contains(localX, localZ))
        {
            return false;
        }

        outY = position.y + terrain.HeightAt(localX, localZ) * scale.y;
        return true;
    }

    int GameObject::GetTerrainLayerAt(float worldX, float worldZ) const
    {
        if (!hasTerrain)
        {
            return -1;
        }

        const Vector3 position = GetWorldPosition();
        const Vector3 scale = GetWorldScale();
        const float sx = std::fabs(scale.x) > 1e-6f ? scale.x : 1.0f;
        const float sz = std::fabs(scale.z) > 1e-6f ? scale.z : 1.0f;
        const float localX = (worldX - position.x) / sx;
        const float localZ = (worldZ - position.z) / sz;

        if (!terrain.Contains(localX, localZ) || terrain.IsHole(localX, localZ))
        {
            return -1;
        }

        return terrain.DominantLayer(localX, localZ);
    }

    bool GameObject::HasParticles() const
    {
        return hasParticles;
    }

    ParticleEmitter& GameObject::GetParticles()
    {
        return particles;
    }

    const ParticleEmitter& GameObject::GetParticles() const
    {
        return particles;
    }

    ParticleEmitter& GameObject::AddParticles(const ParticleSettings& settings)
    {
        hasParticles = true;
        particles = ParticleEmitter();
        particles.settings = settings;
        return particles;
    }

    void GameObject::RemoveParticles()
    {
        hasParticles = false;
        particles = ParticleEmitter();
    }

    const Animator* GameObject::FindAnimatorInParents() const
    {
        const GameObject* object = this;

        for (int depth = 0; object && depth < 256; ++depth, object = object->GetParent())
        {
            if (object->hasAnimator)
            {
                return &object->animator;
            }
        }

        return nullptr;
    }

    void GameObject::RemoveCollider()
    {
        collider.shape = ColliderShape::None;
    }

    bool GameObject::HasCollider() const
    {
        return collider.shape != ColliderShape::None;
    }

    Collider& GameObject::GetCollider()
    {
        return collider;
    }

    const Collider& GameObject::GetCollider() const
    {
        return collider;
    }

    void GameObject::SetTrigger(bool isTrigger)
    {
        collider.isTrigger = isTrigger;
    }

    void GameObject::SetBodyType(BodyType type)
    {
        body.type = type;

        if (type == BodyType::Static)
        {
            body.velocity = Vector3(0.0f, 0.0f, 0.0f);
        }
    }

    RigidBody& GameObject::GetBody()
    {
        return body;
    }

    const RigidBody& GameObject::GetBody() const
    {
        return body;
    }

    void GameObject::AddImpulse(const Vector3& impulse)
    {
        if (body.type == BodyType::Dynamic || body.type == BodyType::Character)
        {
            body.velocity += impulse / std::max(body.mass, 0.0001f);
        }
    }

    void GameObject::SetOnCollisionEnter(CollisionCallback callback)
    {
        onCollisionEnter = std::move(callback);
    }

    void GameObject::SetOnCollisionExit(CollisionCallback callback)
    {
        onCollisionExit = std::move(callback);
    }

    void GameObject::SetScriptCollisionCallbacks(CollisionCallback enter, CollisionCallback exit)
    {
        scriptCollisionEnter = std::move(enter);
        scriptCollisionExit = std::move(exit);
    }

    bool GameObject::HasLight() const
    {
        return hasLight;
    }

    Light& GameObject::GetLight()
    {
        return light;
    }

    const Light& GameObject::GetLight() const
    {
        return light;
    }

    void GameObject::SetLight(const Light& newLight)
    {
        light = newLight;
        light.range = std::max(light.range, 0.01f);
        light.outerAngle = std::clamp(light.outerAngle, 1.0f, 89.0f);
        light.innerAngle = std::clamp(light.innerAngle, 0.0f, light.outerAngle);
        hasLight = true;
    }

    void GameObject::RemoveLight()
    {
        hasLight = false;
    }

    void GameObject::SetScript(const std::string& path)
    {
        scriptPath = path;
    }

    const std::string& GameObject::GetScript() const
    {
        return scriptPath;
    }

    void GameObject::NotifyCollisionEnter(GameObject& other)
    {
        if (onCollisionEnter)
        {
            // Copia: o callback pode trocar o proprio callback.
            CollisionCallback callback = onCollisionEnter;
            callback(*this, other);
        }

        if (scriptCollisionEnter)
        {
            CollisionCallback callback = scriptCollisionEnter;
            callback(*this, other);
        }
    }

    void GameObject::NotifyCollisionExit(GameObject& other)
    {
        if (onCollisionExit)
        {
            CollisionCallback callback = onCollisionExit;
            callback(*this, other);
        }

        if (scriptCollisionExit)
        {
            CollisionCallback callback = scriptCollisionExit;
            callback(*this, other);
        }
    }

    void GameObject::SetMesh(const Mesh& newMesh)
    {
        SetMesh(newMesh, MeshSource::Custom());
    }

    void GameObject::SetMesh(const Mesh& newMesh, const MeshSource& source)
    {
        mesh = newMesh;
        meshSource = source;
        hasMesh = !mesh.IsEmpty();
        meshDirty = true;
        boundsValid = false;
    }

    bool GameObject::SetPrimitive(const MeshSource& source)
    {
        Mesh built;

        if (!source.BuildPrimitive(built))
        {
            return false;
        }

        SetMesh(built, source);

        return true;
    }

    const MeshSource& GameObject::GetMeshSource() const
    {
        return meshSource;
    }

    void GameObject::SetProperty(const std::string& propertyName, const PropertyValue& value)
    {
        properties[propertyName] = value;
    }

    bool GameObject::HasProperty(const std::string& propertyName) const
    {
        return properties.find(propertyName) != properties.end();
    }

    void GameObject::RemoveProperty(const std::string& propertyName)
    {
        properties.erase(propertyName);
    }

    float GameObject::GetFloat(const std::string& propertyName, float defaultValue) const
    {
        const auto it = properties.find(propertyName);

        if (it != properties.end())
        {
            if (const float* value = std::get_if<float>(&it->second)) return *value;
            if (const bool* flag = std::get_if<bool>(&it->second)) return *flag ? 1.0f : 0.0f;
        }

        return defaultValue;
    }

    bool GameObject::GetBool(const std::string& propertyName, bool defaultValue) const
    {
        const auto it = properties.find(propertyName);

        if (it != properties.end())
        {
            if (const bool* flag = std::get_if<bool>(&it->second)) return *flag;
            if (const float* value = std::get_if<float>(&it->second)) return *value != 0.0f;
        }

        return defaultValue;
    }

    std::string GameObject::GetString(const std::string& propertyName, const std::string& defaultValue) const
    {
        const auto it = properties.find(propertyName);

        if (it != properties.end())
        {
            if (const std::string* text = std::get_if<std::string>(&it->second)) return *text;
        }

        return defaultValue;
    }

    Vector3 GameObject::GetVector3(const std::string& propertyName, const Vector3& defaultValue) const
    {
        const auto it = properties.find(propertyName);

        if (it != properties.end())
        {
            if (const Vector3* vector = std::get_if<Vector3>(&it->second)) return *vector;
        }

        return defaultValue;
    }

    const std::map<std::string, PropertyValue>& GameObject::GetProperties() const
    {
        return properties;
    }

    std::map<std::string, PropertyValue>& GameObject::GetProperties()
    {
        return properties;
    }

    const std::vector<std::string>& GameObject::GetBehaviors() const
    {
        return behaviors;
    }

    bool GameObject::HasBehavior(const std::string& behaviorName) const
    {
        return std::find(behaviors.begin(), behaviors.end(), behaviorName) != behaviors.end();
    }

    void GameObject::AddBehaviorName(const std::string& behaviorName)
    {
        if (!HasBehavior(behaviorName))
        {
            behaviors.push_back(behaviorName);
        }
    }

    void GameObject::RemoveBehaviorName(const std::string& behaviorName)
    {
        behaviors.erase(std::remove(behaviors.begin(), behaviors.end(), behaviorName), behaviors.end());
    }

    Mesh* GameObject::GetMesh()
    {
        return hasMesh ? &mesh : nullptr;
    }

    const Mesh* GameObject::GetMesh() const
    {
        return hasMesh ? &mesh : nullptr;
    }

    void GameObject::MarkMeshDirty()
    {
        meshDirty = true;
        boundsValid = false;
    }

    bool GameObject::GetLocalBounds(Vector3& outMin, Vector3& outMax) const
    {
        if (!boundsValid)
        {
            boundsEmpty = !hasMesh || !mesh.GetBounds(boundsMin, boundsMax);
            boundsValid = true;
        }

        if (boundsEmpty) return false;
        outMin = boundsMin;
        outMax = boundsMax;
        return true;
    }

    bool GameObject::IsMeshDirty() const
    {
        return meshDirty;
    }

    void GameObject::ClearMeshDirty()
    {
        meshDirty = false;
    }

    GPUMesh& GameObject::GetGPUMesh()
    {
        return gpuMesh;
    }

    const GPUMesh& GameObject::GetGPUMesh() const
    {
        return gpuMesh;
    }

    Material& GameObject::GetMaterial()
    {
        return material;
    }

    const Material& GameObject::GetMaterial() const
    {
        return material;
    }

    bool GameObject::HasMesh() const
    {
        return hasMesh;
    }

    bool GameObject::HasGPUMesh() const
    {
        return gpuMesh.IsValid();
    }

    bool GameObject::HasMaterial() const
    {
        return material.IsValid();
    }

    void GameObject::SetActive(bool isActive)
    {
        active = isActive;
    }

    bool GameObject::IsActive() const
    {
        return active;
    }

    bool GameObject::IsActiveInHierarchy() const
    {
        for (const GameObject* object = this; object; object = object->parent)
        {
            if (!object->active)
            {
                return false;
            }
        }

        return true;
    }

    void GameObject::SetCastShadows(bool value)
    {
        castShadows = value;
    }

    bool GameObject::GetCastShadows() const
    {
        return castShadows;
    }

    void GameObject::SetRotationSpeed(const Vector3& newRotationSpeed)
    {
        rotationSpeed = newRotationSpeed;
    }

    const Vector3& GameObject::GetRotationSpeed() const
    {
        return rotationSpeed;
    }

    void GameObject::SetUpdateCallback(UpdateCallback callback)
    {
        updateCallback = std::move(callback);
    }

    void GameObject::Update(float deltaTime)
    {
        if (!IsActiveInHierarchy())
        {
            return;
        }

        if (rotationSpeed.LengthSquared() > 0.0f)
        {
            transform.Rotate(rotationSpeed * deltaTime);
        }

        if (updateCallback)
        {
            UpdateCallback callback = updateCallback;
            callback(*this, deltaTime);
        }
    }

    Mechanic* GameObject::FindMechanic(const std::string& type)
    {
        for (Mechanic& mechanic : mechanics)
        {
            if (mechanic.type == type) return &mechanic;
        }

        return nullptr;
    }

    const Mechanic* GameObject::FindMechanic(const std::string& type) const
    {
        for (const Mechanic& mechanic : mechanics)
        {
            if (mechanic.type == type) return &mechanic;
        }

        return nullptr;
    }
}
