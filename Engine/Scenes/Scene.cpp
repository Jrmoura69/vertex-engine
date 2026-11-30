#include "Scene.h"
#include "Locomotion.h"
#include "../Renderer/SkyModel.h"
#include "../Core/Profiler.h"

#include "../Renderer/Renderer.h"

#include <entt/entity/registry.hpp>

#include <algorithm>
#include <cstring>
#include <iostream>

namespace Vertex
{
    Scene::Scene()
        : registry(std::make_unique<entt::registry>()),
          updating(false),
          camera(),
          directionalLight(),
          ambientColor(0.25f, 0.28f, 0.35f),
          backgroundColor(0.05f, 0.05f, 0.08f),
          shadowCenter(0.0f, 0.0f, 0.0f),
          shadowRadius(15.0f),
          renderer(nullptr)
    {
    }

    Scene::~Scene()
    {
        // A GPU precisa ser liberada com ShutdownRenderer() antes do
        // contexto OpenGL ser destruido (o Engine faz isso).
    }

    GameObject& Scene::CreateGameObject(const char* name)
    {
        gameObjects.push_back(std::make_unique<GameObject>(name));
        return *gameObjects.back();
    }

    GameObject* Scene::FindGameObject(const char* name)
    {
        if (!name)
        {
            return nullptr;
        }

        for (auto& object : gameObjects)
        {
            if (std::strcmp(object->GetName(), name) == 0)
            {
                return object.get();
            }
        }

        return nullptr;
    }

    int Scene::IndexOf(const GameObject* object) const
    {
        for (size_t i = 0; i < gameObjects.size(); ++i)
        {
            if (gameObjects[i].get() == object) return static_cast<int>(i);
        }

        return -1;
    }

    bool Scene::MoveGameObject(GameObject* object, size_t index)
    {
        const int from = IndexOf(object);

        if (from < 0 || updating)
        {
            return false;
        }

        index = std::min(index, gameObjects.size() - 1);
        std::unique_ptr<GameObject> item = std::move(gameObjects[static_cast<size_t>(from)]);
        gameObjects.erase(gameObjects.begin() + from);
        gameObjects.insert(gameObjects.begin() + static_cast<std::ptrdiff_t>(index), std::move(item));
        return true;
    }

    bool Scene::DestroyGameObject(GameObject* object)
    {
        const bool exists = std::any_of(
            gameObjects.begin(),
            gameObjects.end(),
            [object](const std::unique_ptr<GameObject>& item) { return item.get() == object; }
        );

        if (!exists)
        {
            return false;
        }

        if (updating)
        {
            // Estamos no meio do Update/fisica: apagar agora quebraria
            // o laco que esta percorrendo os objetos.
            object->SetActive(false);

            if (std::find(pendingDestroy.begin(), pendingDestroy.end(), object) == pendingDestroy.end())
            {
                pendingDestroy.push_back(object);
            }

            return true;
        }

        DestroyNow(object);

        return true;
    }

    void Scene::DestroyNow(GameObject* object)
    {
        // Remove os filhos primeiro (senao ficariam apontando para
        // um pai que nao existe mais).
        std::vector<GameObject*> children;

        for (auto& item : gameObjects)
        {
            if (item->GetParent() == object)
            {
                children.push_back(item.get());
            }
        }

        for (GameObject* child : children)
        {
            DestroyNow(child);
        }

        auto it = std::find_if(
            gameObjects.begin(),
            gameObjects.end(),
            [object](const std::unique_ptr<GameObject>& item) { return item.get() == object; }
        );

        if (it == gameObjects.end())
        {
            return;
        }

        if (renderer && (*it)->HasGPUMesh())
        {
            renderer->DestroyGPUMesh((*it)->GetGPUMesh());
        }

        // Pode estar na fila (ex.: filho de um objeto ja removido).
        pendingDestroy.erase(
            std::remove(pendingDestroy.begin(), pendingDestroy.end(), object),
            pendingDestroy.end()
        );

        gameObjects.erase(it);
    }

    void Scene::FlushPendingDestroy()
    {
        while (!pendingDestroy.empty())
        {
            GameObject* object = pendingDestroy.back();
            pendingDestroy.pop_back();

            DestroyNow(object);
        }
    }

    entt::registry& Scene::GetRegistry()
    {
        return *registry;
    }

    const PhysicsWorld& Scene::GetPhysics() const
    {
        return physics;
    }

    PhysicsWorld& Scene::GetPhysics()
    {
        return physics;
    }

    bool Scene::Raycast(
        const Vector3& origin,
        const Vector3& direction,
        float maxDistance,
        RaycastHit& outHit,
        const GameObject* ignore,
        bool sync
    ) const
    {
        return physics.Raycast(gameObjects, origin, direction, maxDistance, outHit, ignore, sync);
    }

    void Scene::PrepareQueries() const
    {
        physics.SyncForQueries(gameObjects);
    }

    // =====================================================================
    // Vida e dano
    // =====================================================================

    int Scene::AddDamageListener(std::function<void(const DamageInfo&)> listener)
    {
        const int id = nextDamageListener++;
        damageListeners.emplace_back(id, std::move(listener));
        return id;
    }

    void Scene::RemoveDamageListener(int id)
    {
        damageListeners.erase(std::remove_if(damageListeners.begin(), damageListeners.end(),
                                             [id](const auto& entry) { return entry.first == id; }),
                              damageListeners.end());
    }

    void Scene::NotifyDamage(const DamageInfo& info)
    {
        // Copia: um ouvinte pode se remover (ou adicionar outro) no meio.
        const auto listeners = damageListeners;

        for (const auto& entry : listeners)
        {
            if (entry.second) entry.second(info);
        }
    }

    float Scene::Damage(GameObject& target, float amount, GameObject* source)
    {
        if (!target.HasHealth() || amount <= 0.0f || !std::isfinite(amount))
        {
            return 0.0f;
        }

        HealthState& state = target.GetHealthState();

        if (state.dead || state.invulnerableLeft > 0.0f)
        {
            return 0.0f;
        }

        // Mesmo time (diferente de 0) nao se fere.
        const int team = target.GetHealth().team;

        if (source && source != &target && team != 0 && source->HasHealth() && source->GetHealth().team == team)
        {
            return 0.0f;
        }

        DamageInfo info;
        info.target = &target;
        info.source = source;
        info.healthBefore = state.current;
        const float applied = std::min(amount, state.current);
        state.current = std::max(0.0f, state.current - amount);
        state.invulnerableLeft = target.GetHealth().invulnerableTime;
        info.amount = applied;
        info.healthAfter = state.current;

        if (state.current <= 0.0f)
        {
            state.dead = true;
            info.killed = true;

            if (target.GetHealth().destroyOnDeath)
            {
                state.destroyIn = std::max(0.0f, target.GetHealth().destroyDelay);
            }
        }

        NotifyDamage(info);
        return applied;
    }

    float Scene::Heal(GameObject& target, float amount, GameObject* source)
    {
        if (!target.HasHealth() || amount <= 0.0f || !std::isfinite(amount))
        {
            return 0.0f;
        }

        HealthState& state = target.GetHealthState();

        if (state.dead)
        {
            return 0.0f;   // morto precisa de Revive
        }

        DamageInfo info;
        info.target = &target;
        info.source = source;
        info.healed = true;
        info.healthBefore = state.current;
        state.current = std::min(target.GetHealth().maxHealth, state.current + amount);
        info.healthAfter = state.current;
        info.amount = -(state.current - info.healthBefore);

        if (info.healthAfter > info.healthBefore)
        {
            NotifyDamage(info);
        }

        return info.healthAfter - info.healthBefore;
    }

    bool Scene::Revive(GameObject& target)
    {
        if (!target.HasHealth())
        {
            return false;
        }

        DamageInfo info;
        info.target = &target;
        info.revived = true;
        info.healthBefore = target.GetHealthState().current;
        target.ResetHealth();
        info.healthAfter = target.GetHealthState().current;
        NotifyDamage(info);
        return true;
    }

    void Scene::UpdateHealth(float deltaTime)
    {
        const size_t count = gameObjects.size();

        for (size_t i = 0; i < count; ++i)
        {
            GameObject& object = *gameObjects[i];

            if (!object.HasHealth() || !object.IsActiveInHierarchy())
            {
                continue;
            }

            HealthState& state = object.GetHealthState();
            const HealthSettings& settings = object.GetHealth();

            if (state.invulnerableLeft > 0.0f)
            {
                state.invulnerableLeft = std::max(0.0f, state.invulnerableLeft - deltaTime);
            }

            if (!state.dead && settings.regeneration > 0.0f && state.current < settings.maxHealth)
            {
                state.current = std::min(settings.maxHealth, state.current + settings.regeneration * deltaTime);
            }

            if (state.dead && state.destroyIn >= 0.0f)
            {
                state.destroyIn -= deltaTime;

                if (state.destroyIn < 0.0f)
                {
                    state.destroyIn = -1.0f;
                    DestroyGameObject(&object);
                }
            }
        }
    }

    // =====================================================================
    // Percepcao
    // =====================================================================

    bool Scene::CanSee(const GameObject& observer, const GameObject& target, const SightSettings& sight, float* outDistance) const
    {
        if (&observer == &target || !target.IsActiveInHierarchy())
        {
            return false;
        }

        const Matrix4 world = observer.GetWorldMatrix();
        const Vector3 eye = observer.GetWorldPosition() + Vector3(0.0f, sight.eyeHeight, 0.0f);
        const Vector3 center = target.GetWorldPosition();
        const Vector3 toTarget = center - eye;
        const float distance = toTarget.Length();

        if (outDistance) *outDistance = distance;

        if (distance > sight.distance || distance < 1e-4f)
        {
            return distance < 1e-4f;
        }

        // Cone de visao a partir da frente do objeto: +Z local, como nos
        // modelos glTF e no Lua (obj.forward).
        if (sight.angle < 359.0f)
        {
            Vector3 forward = world.TransformDirection(Vector3(0.0f, 0.0f, 1.0f)).Normalized();
            const float cosine = forward.Dot(toTarget * (1.0f / distance));
            const float half = std::clamp(sight.angle, 0.0f, 360.0f) * 0.5f * 3.14159265f / 180.0f;

            if (cosine < std::cos(half))
            {
                return false;
            }
        }

        if (!sight.lineOfSight)
        {
            return true;
        }

        // Nada no meio: mira no centro e um pouco acima (cabeca).
        auto isTarget = [&target](const GameObject* hit)
        {
            for (const GameObject* o = hit; o; o = o->GetParent())
            {
                if (o == &target) return true;
            }

            return false;
        };

        for (const float lift : { 0.0f, 0.5f })
        {
            const Vector3 aim = center + Vector3(0.0f, lift, 0.0f);
            const Vector3 direction = aim - eye;
            const float length = direction.Length();
            RaycastHit hit;

            if (!Raycast(eye, direction, length, hit, &observer) || isTarget(hit.object) || hit.distance >= length - 0.05f)
            {
                return true;
            }
        }

        return false;
    }

    // =====================================================================
    // Navegacao e agentes
    // =====================================================================

    bool Scene::BuildNavigation()
    {
        navigationTried = true;
        return navigation.Build(*this, navigationSettings);
    }

    bool Scene::EnsureNavigation()
    {
        if (navigation.IsBuilt())
        {
            return true;
        }

        if (!navigationSettings.enabled || navigationTried)
        {
            return false;
        }

        return BuildNavigation();
    }

    bool Scene::MoveTo(GameObject& agent, const Vector3& destination)
    {
        if (!agent.HasNavAgent() || !EnsureNavigation())
        {
            return false;
        }

        NavAgentState& state = agent.GetNavAgentState();
        std::vector<Vector3> path;
        const Vector3 position = agent.GetWorldPosition();

        if (!navigation.FindPath(position, destination, path))
        {
            state.moving = false;
            state.path.clear();
            return false;
        }

        float ground = 0.0f;

        if (navigation.GroundHeight(position, ground))
        {
            state.heightOffset = position.y - ground;
        }

        state.path = std::move(path);
        state.next = 0;
        state.destination = destination;
        state.moving = true;
        state.arrived = false;
        return true;
    }

    void Scene::StopAgent(GameObject& agent)
    {
        if (!agent.HasNavAgent())
        {
            return;
        }

        NavAgentState& state = agent.GetNavAgentState();
        state.path.clear();
        state.moving = false;

        if (agent.GetBody().type == BodyType::Character || agent.GetBody().type == BodyType::Dynamic)
        {
            agent.GetBody().velocity.x = 0.0f;
            agent.GetBody().velocity.z = 0.0f;
        }
    }

    void Scene::UpdateAgents(float deltaTime)
    {
        if (deltaTime <= 0.0f)
        {
            return;
        }

        const size_t count = gameObjects.size();

        for (size_t i = 0; i < count; ++i)
        {
            GameObject& object = *gameObjects[i];

            if (!object.HasNavAgent())
            {
                continue;
            }

            NavAgentState& state = object.GetNavAgentState();
            const NavAgentSettings& settings = object.GetNavAgent();
            state.arrived = false;

            if (!state.moving || !object.IsActiveInHierarchy() || object.IsDead())
            {
                continue;
            }

            const bool physical = object.GetBody().type == BodyType::Character || object.GetBody().type == BodyType::Dynamic;
            Vector3 position = object.GetWorldPosition();

            // Avanca os pontos ja alcancados.
            while (state.next < state.path.size())
            {
                const Vector3& point = state.path[state.next];
                const float dx = point.x - position.x;
                const float dz = point.z - position.z;
                const bool last = state.next + 1 == state.path.size();
                const float reach = last ? std::max(settings.stoppingDistance, 0.05f) : std::max(0.15f, navigation.GetCellSize() * 0.5f);

                if (dx * dx + dz * dz > reach * reach) break;
                ++state.next;
            }

            if (state.next >= state.path.size())
            {
                StopAgent(object);
                state.arrived = true;
                continue;
            }

            const Vector3 target = state.path[state.next];
            Vector3 direction(target.x - position.x, 0.0f, target.z - position.z);
            const float distance = direction.Length();
            direction = direction * (1.0f / std::max(distance, 1e-5f));

            if (physical)
            {
                // Controlador de personagem / corpo: a fisica cuida de gravidade e degraus.
                object.GetBody().velocity.x = direction.x * settings.speed;
                object.GetBody().velocity.z = direction.z * settings.speed;
            }
            else
            {
                // Sem corpo: desliza pela grade, colado no chao.
                const float step = std::min(distance, settings.speed * deltaTime);
                Transform& transform = object.GetTransform();
                Vector3 local = transform.position + direction * step;
                float ground = 0.0f;

                if (!object.GetParent() && navigation.GroundHeight(local, ground))
                {
                    local.y = ground + state.heightOffset;
                }

                transform.position = local;
            }

            // Vira para onde anda (frente = +Z, como os modelos glTF e o Lua).
            if (settings.rotate)
            {
                Transform& transform = object.GetTransform();
                const float desired = std::atan2(direction.x, direction.z);
                float delta = desired - transform.rotation.y;
                while (delta > 3.14159265f) delta -= 6.2831853f;
                while (delta < -3.14159265f) delta += 6.2831853f;
                const float maxTurn = settings.turnSpeed * 3.14159265f / 180.0f * deltaTime;
                transform.rotation.y += std::clamp(delta, -maxTurn, maxTurn);
            }
        }
    }

    std::vector<GameObject*> Scene::OverlapSphere(const Vector3& center, float radius) const
    {
        std::vector<GameObject*> result;
        physics.OverlapSphere(gameObjects, center, radius, result);
        return result;
    }

    void Scene::SetCamera(const Camera& newCamera)
    {
        camera = newCamera;
    }

    Camera& Scene::GetCamera()
    {
        return camera;
    }

    const Camera& Scene::GetCamera() const
    {
        return camera;
    }

    DirectionalLight& Scene::GetDirectionalLight()
    {
        return directionalLight;
    }

    const DirectionalLight& Scene::GetDirectionalLight() const
    {
        return directionalLight;
    }

    void Scene::SetAmbientColor(const Vector3& color)
    {
        ambientColor = color;
    }

    const Vector3& Scene::GetAmbientColor() const
    {
        return ambientColor;
    }

    void Scene::SetBackgroundColor(const Vector3& color)
    {
        backgroundColor = color;
    }

    const Vector3& Scene::GetBackgroundColor() const
    {
        return backgroundColor;
    }

    void Scene::SetShadowArea(const Vector3& center, float radius)
    {
        shadowCenter = center;
        shadowRadius = std::max(radius, 0.5f);
    }

    const Vector3& Scene::GetShadowCenter() const
    {
        return shadowCenter;
    }

    float Scene::GetShadowRadius() const
    {
        return shadowRadius;
    }

    void Scene::RegisterBehavior(const std::string& name, BehaviorSetup setup)
    {
        if (!name.empty() && setup)
        {
            behaviors[name] = std::move(setup);
        }
    }

    bool Scene::IsBehaviorRegistered(const std::string& name) const
    {
        return behaviors.find(name) != behaviors.end();
    }

    std::vector<std::string> Scene::GetRegisteredBehaviors() const
    {
        std::vector<std::string> names;

        for (const auto& entry : behaviors)
        {
            names.push_back(entry.first);
        }

        return names;
    }

    bool Scene::AddBehavior(GameObject& object, const std::string& name)
    {
        if (name.empty())
        {
            return false;
        }

        object.AddBehaviorName(name);

        const auto it = behaviors.find(name);

        if (it == behaviors.end())
        {
            std::cerr << "Aviso: comportamento '" << name << "' nao registrado (objeto '"
                      << object.GetName() << "').\n";
            return false;
        }

        // Copia: o setup pode registrar outros comportamentos.
        BehaviorSetup setup = it->second;
        setup(object);

        return true;
    }

    bool Scene::IsUpdating() const
    {
        return updating;
    }

    bool Scene::InitializeRenderer(Renderer& newRenderer)
    {
        renderer = &newRenderer;
        return SyncGPUMeshes(newRenderer);
    }

    bool Scene::SyncGPUMeshes(Renderer& targetRenderer)
    {
        bool ok = true;

        for (auto& object : gameObjects)
        {
            if (!object->IsMeshDirty())
            {
                continue;
            }

            object->ClearMeshDirty();

            if (!object->HasMesh())
            {
                targetRenderer.DestroyGPUMesh(object->GetGPUMesh());
                continue;
            }

            // Modelos e primitivas vao divididos (copias usam os mesmos buffers);
            // terreno, agua e malhas feitas no codigo mudam sempre: cada um a sua.
            const MeshSource::Kind kind = object->GetMeshSource().kind;
            const bool shareable = kind == MeshSource::Kind::Model || kind == MeshSource::Kind::Cube || kind == MeshSource::Kind::Plane ||
                                   kind == MeshSource::Kind::Sphere || kind == MeshSource::Kind::Triangle || kind == MeshSource::Kind::Cylinder;

            const bool uploaded = shareable ? targetRenderer.UploadSharedMesh(*object->GetMesh(), object->GetGPUMesh())
                                            : targetRenderer.UploadMesh(*object->GetMesh(), object->GetGPUMesh());

            if (!uploaded)
            {
                std::cerr << "Erro ao enviar o mesh do GameObject '"
                          << object->GetName() << "' para a GPU.\n";
                ok = false;
            }
        }

        return ok;
    }

    void Scene::ApplySkyTime()
    {
        if (sky.mode != SkyMode::Physical || !sky.drivesSun) return;
        const SunState sun = SkyModel::ComputeSun(sky);
        directionalLight.SetDirection(sun.direction);
        directionalLight.SetColor(sun.color);
        directionalLight.SetIntensity(sun.intensity);
    }

    void Scene::AdvanceSkyTime(float deltaTime)
    {
        if (sky.mode != SkyMode::Physical) return;
        if (sky.timeSpeed != 0.0f)
        {
            sky.timeOfDay = std::fmod(sky.timeOfDay + sky.timeSpeed * deltaTime / 60.0f, 24.0f);
            if (sky.timeOfDay < 0.0f) sky.timeOfDay += 24.0f;
        }
        ApplySkyTime();
    }

    void Scene::Update(float deltaTime)
    {
        updating = true;
        AdvanceSkyTime(deltaTime);

        // 1) Logica de cada objeto. Laco por indice e com a contagem
        //    guardada: callbacks podem criar objetos novos (eles
        //    comecam a ser atualizados no proximo frame).
        const size_t count = gameObjects.size();

        {
            VERTEX_PROFILE("Lógica dos objetos");

            for (size_t i = 0; i < count; ++i)
            {
                gameObjects[i]->Update(deltaTime);
            }
        }

        // Vida (invulnerabilidade, regeneracao, sumir ao morrer) e agentes.
        {
            VERTEX_PROFILE("Vida e navegação");
            UpdateHealth(deltaTime);
            UpdateAgents(deltaTime);
        }

        // 2) Fisica: move os corpos, resolve colisoes, dispara eventos.
        {
            VERTEX_PROFILE("Física");
            physics.Step(gameObjects, deltaTime);
        }

        // 3) Animacoes com esqueleto (depois da logica, que pode trocar a animacao).
        {
            VERTEX_PROFILE("Animações");
            UpdateAnimations(deltaTime);
        }

        {
            VERTEX_PROFILE("Partículas");
            UpdateParticles(deltaTime);
        }

        updating = false;

        // 4) Remove de verdade o que foi destruido durante o frame.
        FlushPendingDestroy();
    }

    void Scene::UpdateAnimations(float deltaTime)
    {
        for (auto& object : gameObjects)
        {
            if (object->HasAnimator() && object->IsActiveInHierarchy())
            {
                // Movimento: escolhe o estado/animacao, anima, depois o IK.
                Locomotion::Drive(*this, *object, deltaTime);
                object->GetAnimator().Update(deltaTime);

                if (Locomotion::WantsIK(*object))
                {
                    Locomotion::ApplyIK(*this, *object, deltaTime);
                }
            }
        }
    }

    void Scene::UpdateParticles(float deltaTime)
    {
        for (auto& object : gameObjects)
        {
            if (object->HasParticles() && object->IsActiveInHierarchy())
            {
                object->GetParticles().Update(deltaTime, object->GetWorldMatrix());
            }
        }
    }

    void Scene::Render(Renderer& targetRenderer)
    {
        renderer = &targetRenderer;

        // Objetos criados (ou malhas trocadas) depois do inicio do jogo
        // agora tambem aparecem. Antes so os que existiam no
        // InitializeRenderer() eram enviados para a GPU.
        SyncGPUMeshes(targetRenderer);

        targetRenderer.RenderScene(*this);
    }

    void Scene::ShutdownRenderer(Renderer& targetRenderer)
    {
        for (auto& object : gameObjects)
        {
            if (object->HasGPUMesh())
            {
                targetRenderer.DestroyGPUMesh(object->GetGPUMesh());
            }

            // Se o renderer for iniciado de novo, reenvia tudo.
            if (object->HasMesh())
            {
                object->MarkMeshDirty();
            }
        }

        renderer = nullptr;
    }

    size_t Scene::GetGameObjectCount() const
    {
        return gameObjects.size();
    }

    GameObject* Scene::GetGameObject(size_t index)
    {
        return index < gameObjects.size() ? gameObjects[index].get() : nullptr;
    }

    const GameObject* Scene::GetGameObject(size_t index) const
    {
        return index < gameObjects.size() ? gameObjects[index].get() : nullptr;
    }

    void Scene::Clear()
    {
        // Antes Clear() apagava os objetos sem liberar as malhas da GPU.
        if (renderer)
        {
            for (auto& object : gameObjects)
            {
                if (object->HasGPUMesh())
                {
                    renderer->DestroyGPUMesh(object->GetGPUMesh());
                }
            }
        }

        pendingDestroy.clear();
        gameObjects.clear();

        registry->clear();

        // Corpos da fisica e contatos da cena anterior.
        physics.Clear();

        navigation.Clear();
        navigationTried = false;
    }
}
