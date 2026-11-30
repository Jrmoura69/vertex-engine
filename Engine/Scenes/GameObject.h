#pragma once

#include <functional>
#include <string>

#include "../Math/Transform.h"
#include "../Rendering/Mesh.h"
#include "../Rendering/GPUMesh.h"
#include "../Rendering/Material.h"
#include "Mechanic.h"
#include "Reaction.h"
#include "Timeline.h"
#include "../Gameplay/Gameplay.h"
#include "../Rendering/MeshSource.h"
#include "../Physics/PhysicsTypes.h"
#include "../Animation/Animation.h"
#include "../Animation/Humanoid.h"
#include "../Effects/Particles.h"
#include "Terrain.h"
#include "Water.h"
#include "../Physics/Joints.h"

#include <cstdint>
#include <map>
#include <variant>
#include <vector>

class Renderer;

namespace Vertex
{
    // Luz presa num objeto (lampada, tocha, lanterna). A posicao e a do
    // objeto; o spot ilumina para a frente do objeto (eixo +Z, azul).
    enum class LightType
    {
        Point,  // em todas as direcoes
        Spot    // cone (lanterna, holofote)
    };

    struct Light
    {
        LightType type = LightType::Point;
        Vector3 color = Vector3(1.0f, 0.85f, 0.6f);
        float intensity = 6.0f;
        float range = 8.0f;          // metros (alcance; some suave ate la)
        float innerAngle = 20.0f;    // graus: dentro do cone, luz cheia (spot)
        float outerAngle = 32.0f;    // graus: borda do cone (spot)
        bool enabled = true;

        // Faz sombra (ate 4 spots e 2 lampadas com sombra ao mesmo tempo).
        bool castShadows = false;
    };

    /*
        Sonda de luz: guarda a luz que chega num ponto da cena vinda de todos
        os lados (paredes, chao, ceu) — a iluminacao indireta. Objetos dentro
        do raio usam essa luz no lugar da luz do ceu, e superficies lisas
        refletem o que a sonda "viu" (salas, tuneis, garagens).
        Calcule com Ferramentas > Calcular sondas de luz (ou no Play, sozinha).
    */
    struct LightProbe
    {
        float radius = 10.0f;        // metros: quem esta dentro usa a sonda
        float intensity = 1.0f;
        bool reflections = true;     // guarda tambem o reflexo (cubo)
        bool baked = false;          // ja foi calculada
        Vector3 sh[9];               // luz em harmonicos esfericos (irradiancia)
    };

    /*
        Nivel de detalhe (LOD): longe da camera o objeto troca por versoes
        com menos triangulos (geradas sozinhas) e, se quiser, some.
    */
    struct LodSettings
    {
        bool enabled = false;
        float distance1 = 30.0f;     // a partir daqui: versao media
        float distance2 = 70.0f;     // a partir daqui: versao simples
        float quality1 = 0.5f;       // fracao dos triangulos (0.05 a 1)
        float quality2 = 0.2f;
        float cullDistance = 0.0f;   // some depois daqui (0 = nunca)
    };

    class GameObject;

    // Funcao chamada todo frame para este objeto (logica de jogo).
    using UpdateCallback = std::function<void(GameObject& self, float deltaTime)>;

    /*
        Valor de uma propriedade: numero, verdadeiro/falso, texto ou vetor.
        Propriedades sao configuracoes do objeto que vao para o arquivo
        de cena (velocidade, vida, som a tocar...) e que os
        comportamentos leem.
    */
    using PropertyValue = std::variant<bool, float, std::string, Vector3>;

    // Funcao chamada quando este objeto comeca/para de tocar em outro.
    using CollisionCallback = std::function<void(GameObject& self, GameObject& other)>;

    class GameObject
    {
    public:
        GameObject();

        explicit GameObject(const char* name);

        ~GameObject();

        GameObject(const GameObject&) = delete;
        GameObject& operator=(const GameObject&) = delete;

        GameObject(GameObject&& other) = default;
        GameObject& operator=(GameObject&& other) = default;

        const char* GetName() const;
        void SetName(const char* name);

        Transform& GetTransform();
        const Transform& GetTransform() const;

        /*
            Hierarquia: um objeto com pai se move, gira e escala junto
            com ele (o Transform passa a ser RELATIVO ao pai).
            Ex.: partes de um modelo, arma na mao, rodas de um carro.

            Remover o pai com Scene::DestroyGameObject remove os filhos.
        */
        void SetParent(GameObject* parent);
        GameObject* GetParent() const;

        // Matrizes finais (ja combinadas com as dos pais).
        Matrix4 GetWorldMatrix() const;
        Matrix4 GetWorldNormalMatrix() const;
        Vector3 GetWorldPosition() const;
        Vector3 GetWorldScale() const;

        // Numero unico deste objeto (nunca se repete).
        std::uint64_t GetId() const;

        /*
            ============================================================
            FISICA
            ============================================================
            1. De um colisor ao objeto (caixa ou esfera).
            2. Escolha o tipo de corpo: Static (padrao, parado),
               Dynamic (a fisica move) ou Kinematic (seu codigo move).

                bola.SetSphereCollider(1.0f);
                bola.SetBodyType(BodyType::Dynamic);
                bola.GetBody().restitution = 0.6f;   // quica

            Corpos Dynamic devem ser objetos SEM pai.
        */

        // halfExtents = metade do tamanho (caixa de lado 2 -> 1, 1, 1).
        void SetBoxCollider(
            const Vector3& halfExtents,
            const Vector3& offset = Vector3(0.0f, 0.0f, 0.0f)
        );

        void SetSphereCollider(
            float radius,
            const Vector3& offset = Vector3(0.0f, 0.0f, 0.0f)
        );

        // Cria o colisor com o tamanho exato da malha do objeto.
        // false se o objeto nao tiver malha.
        // Capsula em pe (eixo Y). Altura total = 2 * (halfHeight + radius).
        void SetCapsuleCollider(
            float radius,
            float halfHeight,
            const Vector3& offset = Vector3(0.0f, 0.0f, 0.0f)
        );

        // Cilindro em pe (eixo Y). Altura total = 2 * halfHeight.
        void SetCylinderCollider(
            float radius,
            float halfHeight,
            const Vector3& offset = Vector3(0.0f, 0.0f, 0.0f)
        );

        // Usa os triangulos da propria malha. Retorna false sem malha.
        bool SetMeshCollider();

        bool FitBoxColliderToMesh();
        bool FitSphereColliderToMesh();
        bool FitCapsuleColliderToMesh();
        bool FitCylinderColliderToMesh();

        void RemoveCollider();
        bool HasCollider() const;

        Collider& GetCollider();
        const Collider& GetCollider() const;

        // true = detecta quem entra mas nao bloqueia (moeda, checkpoint).
        void SetTrigger(bool isTrigger);

        void SetBodyType(BodyType type);

        RigidBody& GetBody();
        const RigidBody& GetBody() const;

        // Empurrao instantaneo (pulo, explosao, chute). Considera a massa.
        void AddImpulse(const Vector3& impulse);

        // Chamadas UMA vez quando o contato comeca / termina.
        // Valem tanto para colisoes normais quanto para gatilhos.
        //   moeda.SetOnCollisionEnter([](GameObject& self, GameObject& other) { ... });
        void SetOnCollisionEnter(CollisionCallback callback);
        void SetOnCollisionExit(CollisionCallback callback);

        // Usado pelos scripts Lua (ScriptSystem): avisos de contato que
        // nao atrapalham os de SetOnCollisionEnter (comportamentos).
        void SetScriptCollisionCallbacks(CollisionCallback enter, CollisionCallback exit);

        // Luz do objeto (opcional).
        bool HasLight() const;
        Light& GetLight();
        const Light& GetLight() const;
        void SetLight(const Light& newLight);
        void RemoveLight();

        // Sonda de luz (opcional).
        bool HasLightProbe() const { return hasLightProbe; }
        LightProbe& GetLightProbe() { return lightProbe; }
        const LightProbe& GetLightProbe() const { return lightProbe; }
        void SetLightProbe(const LightProbe& probe) { lightProbe = probe; hasLightProbe = true; }
        void RemoveLightProbe() { hasLightProbe = false; lightProbe = LightProbe(); }

        // Reacoes: "Quando... -> Fazer..." (aba Reacoes do Inspetor).
        std::vector<Reaction>& GetReactions() { return reactions; }
        const std::vector<Reaction>& GetReactions() const { return reactions; }

        // Linhas do tempo deste objeto (painel Linha do Tempo).
        std::vector<Timeline>& GetTimelines() { return timelines; }
        const std::vector<Timeline>& GetTimelines() const { return timelines; }

        // Nivel de detalhe da malha.
        LodSettings& GetLod() { return lod; }
        const LodSettings& GetLod() const { return lod; }

        // ---- Animador (modelos com esqueleto) ----
        // Fica no objeto raiz do modelo; as partes filhas usam os ossos dele.
        bool HasAnimator() const;
        Animator& GetAnimator();
        const Animator& GetAnimator() const;
        void SetAnimator(std::shared_ptr<const AnimationSet> data, const std::string& modelPath);
        void RemoveAnimator();

        // Movimento: estados automaticos (parado, andando, correndo, pulando,
        // caindo, aterrissando) e IK dos pes/olhar. Vale com animador.
        LocomotionSettings& GetLocomotion() { return locomotion; }
        const LocomotionSettings& GetLocomotion() const { return locomotion; }
        LocomotionRuntime& GetMovement() { return movement; }
        const LocomotionRuntime& GetMovement() const { return movement; }

        // O animador que move esta malha: o proprio ou o do pai mais proximo.
        const Animator* FindAnimatorInParents() const;

        // ---- Terreno (grade de alturas) ----
        // AddTerrain ja cria a malha e um colisor de malha.
        bool HasTerrain() const;
        Terrain& GetTerrain();
        const Terrain& GetTerrain() const;
        Terrain& AddTerrain(int resolution = 129, float size = 64.0f, float maxHeight = 8.0f);
        void RemoveTerrain();
        // Chame depois de mudar as alturas (refaz a malha; o colisor acompanha).
        void RebuildTerrainMesh();
        // Altura do terreno (no mundo) embaixo do ponto (x, z) do mundo.
        bool GetTerrainHeight(float worldX, float worldZ, float& outY) const;

        // Camada de textura que mais aparece em (x, z) do mundo: 0 a 7;
        // -1 fora do terreno, num buraco ou sem camadas.
        int GetTerrainLayerAt(float worldX, float worldZ) const;

        // ---- Agua (lago, rio, mar) ----
        // AddWater cria a malha e um material translucido.
        bool HasWater() const { return hasWater; }
        Water& GetWater() { return water; }
        const Water& GetWater() const { return water; }
        Water& AddWater(float size = 40.0f);
        void RemoveWater();
        // So troca os ajustes e refaz a malha (nao mexe no material).
        void SetWater(const Water& settings);
        // Chame depois de mudar o tamanho.
        void RebuildWaterMesh();
        // Altura da superficie (sem as ondas) se (x, z) do mundo estiver
        // em cima desta agua.
        bool GetWaterHeight(float worldX, float worldZ, float& outY) const;

        // ---- Junta (dobradica, mola, corda...) e veiculo ----
        bool HasJoint() const { return hasJoint; }
        JointSettings& GetJoint() { return joint; }
        const JointSettings& GetJoint() const { return joint; }
        void SetJoint(const JointSettings& settings) { joint = settings; hasJoint = true; }
        void RemoveJoint() { hasJoint = false; joint = JointSettings(); }

        bool HasVehicle() const { return hasVehicle; }
        VehicleSettings& GetVehicle() { return vehicle; }
        const VehicleSettings& GetVehicle() const { return vehicle; }
        void SetVehicle(const VehicleSettings& settings) { vehicle = settings; hasVehicle = true; }
        void RemoveVehicle() { hasVehicle = false; vehicle = VehicleSettings(); }

        // ---- Particulas (fogo, fumaca, faiscas, chuva...) ----
        bool HasParticles() const;
        ParticleEmitter& GetParticles();
        const ParticleEmitter& GetParticles() const;
        ParticleEmitter& AddParticles(const ParticleSettings& settings = ParticleSettings());
        void RemoveParticles();

        // Script Lua do objeto ("Assets/Scripts/Jogador.lua"; "" = nenhum).
        // Vai para o arquivo de cena; quem roda o script e o ScriptSystem.
        void SetScript(const std::string& path);
        const std::string& GetScript() const;

        // Uso interno da fisica.
        void NotifyCollisionEnter(GameObject& other);
        void NotifyCollisionExit(GameObject& other);

        // Troca a malha. Ela e (re)enviada para a GPU automaticamente
        // no proximo frame, mesmo depois da cena ja estar rodando.
        //
        // Sem 'source', a malha conta como "Custom" e NAO vai para o
        // arquivo de cena. Prefira SetPrimitive() ou Engine::SpawnModel().
        void SetMesh(const Mesh& mesh);
        void SetMesh(const Mesh& mesh, const MeshSource& source);

        // Cria a malha de uma primitiva e lembra a origem (salvavel).
        //   chao.SetPrimitive(MeshSource::Plane(24.0f));
        bool SetPrimitive(const MeshSource& source);

        const MeshSource& GetMeshSource() const;

        Mesh* GetMesh();
        const Mesh* GetMesh() const;

        // Chame depois de editar a malha via GetMesh() para reenviar.
        void MarkMeshDirty();
        bool IsMeshDirty() const;
        void ClearMeshDirty();

        GPUMesh& GetGPUMesh();
        const GPUMesh& GetGPUMesh() const;

        Material& GetMaterial();
        const Material& GetMaterial() const;

        bool HasMesh() const;
        bool HasGPUMesh() const;

        // Caixa da malha no espaco do objeto (para o frustum culling). Fica
        // guardada e e refeita quando a malha muda (SetMesh / MarkMeshDirty).
        bool GetLocalBounds(Vector3& outMin, Vector3& outMax) const;
        bool HasMaterial() const;

        // Objetos inativos nao sao atualizados nem desenhados.
        void SetActive(bool active);
        bool IsActive() const;

        // false tambem se algum pai estiver inativo.
        bool IsActiveInHierarchy() const;

        void SetCastShadows(bool castShadows);

        // Editor: travado = nao da para selecionar clicando na cena (so pela
        // hierarquia). Vai para o arquivo; o jogo ignora.
        bool IsLocked() const { return locked; }
        void SetLocked(bool value) { locked = value; }

        // Ligacao com um prefab (.vprefab). A raiz da copia guarda o caminho
        // do arquivo; cada objeto da copia guarda o numero dele dentro do
        // prefab (0 = nao veio do prefab, foi acrescentado na copia) e a
        // lista do que foi mudado nele ("material.color", "transform"...).
        // Quem sincroniza e Vertex::Prefabs (Scenes/Prefabs.h).
        // Tela de UI (.vui, feita no Editor de UI): objeto ativo = tela aparecendo.
        const std::string& GetUIScreen() const { return uiScreen; }
        void SetUIScreen(const std::string& path) { uiScreen = path; }
        bool HasUIScreen() const { return !uiScreen.empty(); }

        const std::string& GetPrefabSource() const { return prefabSource; }
        void SetPrefabSource(const std::string& path) { prefabSource = path; }
        unsigned int GetPrefabNode() const { return prefabNode; }
        void SetPrefabNode(unsigned int node) { prefabNode = node; }
        const std::vector<std::string>& GetPrefabOverrides() const { return prefabOverrides; }
        void SetPrefabOverrides(std::vector<std::string> overrides) { prefabOverrides = std::move(overrides); }
        bool GetCastShadows() const;

        void SetRotationSpeed(const Vector3& rotationSpeed); // radianos/segundo
        const Vector3& GetRotationSpeed() const;

        // Ex.: obj.SetUpdateCallback([](GameObject& self, float dt) { ... });
        void SetUpdateCallback(UpdateCallback callback);

        /*
            ============================================================
            PROPRIEDADES (vao para o arquivo de cena)
            ============================================================
                inimigo.SetProperty("velocidade", 4.0f);
                float v = inimigo.GetFloat("velocidade", 1.0f); // 1 = padrao
        */
        void SetProperty(const std::string& name, const PropertyValue& value);
        bool HasProperty(const std::string& name) const;
        void RemoveProperty(const std::string& name);

        float GetFloat(const std::string& name, float defaultValue = 0.0f) const;
        bool GetBool(const std::string& name, bool defaultValue = false) const;
        std::string GetString(const std::string& name, const std::string& defaultValue = "") const;
        Vector3 GetVector3(const std::string& name, const Vector3& defaultValue = Vector3()) const;

        const std::map<std::string, PropertyValue>& GetProperties() const;
        std::map<std::string, PropertyValue>& GetProperties();

        // ---- Vida (veja Gameplay.h). O dano passa por Scene::Damage. ----
        bool HasHealth() const { return hasHealth; }
        HealthSettings& GetHealth() { return health; }
        const HealthSettings& GetHealth() const { return health; }
        HealthState& GetHealthState() { return healthState; }
        const HealthState& GetHealthState() const { return healthState; }
        void AddHealth(const HealthSettings& settings = HealthSettings())
        {
            health = settings;
            hasHealth = true;
            ResetHealth();
        }
        void RemoveHealth() { hasHealth = false; health = HealthSettings(); healthState = HealthState(); }
        void ResetHealth() { healthState = HealthState(); healthState.current = health.maxHealth; }
        bool IsDead() const { return hasHealth && healthState.dead; }

        // ---- Agente de navegacao (anda sozinho ate um destino) ----
        bool HasNavAgent() const { return hasNavAgent; }
        NavAgentSettings& GetNavAgent() { return navAgent; }
        const NavAgentSettings& GetNavAgent() const { return navAgent; }
        NavAgentState& GetNavAgentState() { return navAgentState; }
        const NavAgentState& GetNavAgentState() const { return navAgentState; }
        void AddNavAgent(const NavAgentSettings& settings = NavAgentSettings()) { navAgent = settings; hasNavAgent = true; navAgentState = NavAgentState(); }
        void RemoveNavAgent() { hasNavAgent = false; navAgent = NavAgentSettings(); navAgentState = NavAgentState(); }

        // Mecanicas do Gameplay Composer (veja Mechanic.h), na ordem do inspetor.
        std::vector<Mechanic>& GetMechanics() { return mechanics; }
        const std::vector<Mechanic>& GetMechanics() const { return mechanics; }
        Mechanic* FindMechanic(const std::string& type);
        const Mechanic* FindMechanic(const std::string& type) const;
        bool HasMechanics() const { return !mechanics.empty(); }

        // Nomes dos comportamentos ligados (veja Scene::RegisterBehavior).
        const std::vector<std::string>& GetBehaviors() const;
        bool HasBehavior(const std::string& name) const;

        // Uso interno da Scene: so registra o nome.
        void AddBehaviorName(const std::string& name);

        // Tira o comportamento da lista (a logica ja ligada continua ate
        // a cena ser recarregada; o editor usa isto, o jogo nao precisa).
        void RemoveBehaviorName(const std::string& name);

        void Update(float deltaTime);

    private:
        std::string name;

        Transform transform;

        GameObject* parent;

        Mesh mesh;
        MeshSource meshSource;
        GPUMesh gpuMesh;
        Material material;

        bool hasMesh;
        bool meshDirty;
        mutable bool boundsValid = false;
        mutable bool boundsEmpty = true;
        mutable Vector3 boundsMin;
        mutable Vector3 boundsMax;
        bool active;
        bool castShadows;
        bool locked = false;
        std::string prefabSource;
        std::string uiScreen;
        unsigned int prefabNode = 0;
        std::vector<std::string> prefabOverrides;

        Vector3 rotationSpeed;

        UpdateCallback updateCallback;

        std::uint64_t id;

        Collider collider;
        RigidBody body;

        CollisionCallback onCollisionEnter;
        CollisionCallback onCollisionExit;
        CollisionCallback scriptCollisionEnter;
        CollisionCallback scriptCollisionExit;
        std::string scriptPath;
        bool hasLight = false;
        Light light;

        bool hasLightProbe = false;
        LightProbe lightProbe;
        std::vector<Reaction> reactions;
        std::vector<Timeline> timelines;
        LodSettings lod;

        bool hasAnimator = false;
        Animator animator;
        LocomotionSettings locomotion;
        LocomotionRuntime movement;

        bool hasParticles = false;
        ParticleEmitter particles;

        bool hasTerrain = false;
        Terrain terrain;

        bool hasWater = false;
        Water water;

        bool hasJoint = false;
        JointSettings joint;

        bool hasVehicle = false;
        VehicleSettings vehicle;

        std::map<std::string, PropertyValue> properties;
        std::vector<std::string> behaviors;
        std::vector<Mechanic> mechanics;

        bool hasHealth = false;
        HealthSettings health;
        HealthState healthState;

        bool hasNavAgent = false;
        NavAgentSettings navAgent;
        NavAgentState navAgentState;
    };
}
