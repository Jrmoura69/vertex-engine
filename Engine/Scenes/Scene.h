#pragma once

#include "../Renderer/RenderSettings.h"
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "GameObject.h"
#include "../Gameplay/Navigation.h"

#include "../Renderer/Camera.h"
#include "../Renderer/DirectionalLight.h"
#include "../Physics/PhysicsWorld.h"

// So as declaracoes do EnTT (leve). Para USAR o registry inclua
// <entt/entt.hpp> no seu .cpp.
#include <entt/entity/fwd.hpp>

class Renderer;

namespace Vertex
{
    class Scene
    {
    public:
        Scene();
        ~Scene();

        Scene(const Scene&) = delete;
        Scene& operator=(const Scene&) = delete;

        /*
            Cria um objeto e devolve uma referencia a ele.

            A referencia continua valida enquanto o objeto existir,
            mesmo criando outros objetos depois. (Antes os objetos
            ficavam direto num std::vector: criar o 2o objeto realocava
            o vetor e a referencia para o 1o virava lixo.)
        */
        GameObject& CreateGameObject(const char* name);

        // nullptr se nao existir.
        GameObject* FindGameObject(const char* name);

        // Remove o objeto e os filhos dele (e libera a malha na GPU).
        // Pode ser chamado de dentro de callbacks (Update, colisao):
        // nesse caso o objeto e desativado na hora e removido de
        // verdade no fim do frame.
        bool DestroyGameObject(GameObject* object);

        // Muda a ordem do objeto na lista (a hierarquia e o arquivo seguem
        // essa ordem). Leva o objeto para a posicao 'index'. false se nao achar.
        bool MoveGameObject(GameObject* object, size_t index);
        int IndexOf(const GameObject* object) const;

        /*
            ============================================================
            FISICA
            ============================================================
        */
        PhysicsWorld& GetPhysics();
        const PhysicsWorld& GetPhysics() const;

        /*
            ============================================================
            ECS (biblioteca EnTT)
            ============================================================
            Um "registry" para guardar SEUS dados de jogo como
            componentes (vida, pontos, inventario, IA...) e percorrer
            rapidamente todos os que tem certa combinacao.

                #include <entt/entt.hpp>

                struct Vida { int pontos = 100; };
                struct Dono { std::uint64_t objeto; };   // GameObject::GetId()

                entt::registry& reg = scene.GetRegistry();
                entt::entity e = reg.create();
                reg.emplace<Vida>(e, 50);

                for (auto [entidade, vida] : reg.view<Vida>().each()) { ... }

            Os GameObjects (malha, transform, fisica) continuam sendo a
            base da engine; o registry e um complemento para os dados
            do jogo. Ele e esvaziado em Scene::Clear().
        */
        entt::registry& GetRegistry();

        // "Atira" uma linha reta e devolve o primeiro colisor atingido.
        //   RaycastHit hit;
        //   if (scene.Raycast(origem, direcao, 100.0f, hit)) { hit.object ... }
        // 'ignore': objeto a pular (normalmente quem esta atirando).
        bool Raycast(
            const Vector3& origin,
            const Vector3& direction,
            float maxDistance,
            RaycastHit& outHit,
            const GameObject* ignore = nullptr,
            bool sync = true          // false: depois de PrepareQueries (muitos raycasts seguidos)
        ) const;

        // Atualiza a fisica uma vez antes de muitas consultas seguidas.
        void PrepareQueries() const;

        /*
            ============================================================
            VIDA, DANO, PERCEPCAO E NAVEGACAO (veja Gameplay/Gameplay.h)
            ============================================================
        */

        // Dano em quem tem Vida. Respeita invulnerabilidade e times.
        // Devolve o dano aplicado (0 = nao pegou).
        float Damage(GameObject& target, float amount, GameObject* source = nullptr);
        float Heal(GameObject& target, float amount, GameObject* source = nullptr);
        bool Revive(GameObject& target);              // volta com a vida cheia

        // Avisado a cada dano/cura/morte (os scripts usam para OnDamage/OnDeath).
        int AddDamageListener(std::function<void(const DamageInfo&)> listener);
        void RemoveDamageListener(int id);

        // O observador ve o alvo? (distancia, cone de visao, paredes no meio)
        bool CanSee(const GameObject& observer, const GameObject& target, const SightSettings& sight,
                    float* outDistance = nullptr) const;

        // Navegacao da cena (gerada sozinha na primeira vez que alguem pede).
        NavigationGrid& GetNavigation() { return navigation; }
        const NavigationGrid& GetNavigation() const { return navigation; }
        NavigationSettings& GetNavigationSettings() { return navigationSettings; }
        const NavigationSettings& GetNavigationSettings() const { return navigationSettings; }
        bool BuildNavigation();                       // gera agora (devolve se ha chao andavel)
        bool EnsureNavigation();                      // gera se ainda nao gerou (e se estiver ligada)

        // Agente: anda ate o ponto (precisa de AddNavAgent). false = sem caminho.
        bool MoveTo(GameObject& agent, const Vector3& destination);
        void StopAgent(GameObject& agent);

        // Objetos com colisor tocando a esfera (explosao, area de ataque).
        std::vector<GameObject*> OverlapSphere(const Vector3& center, float radius) const;

        void SetCamera(const Camera& camera);
        Camera& GetCamera();
        const Camera& GetCamera() const;

        DirectionalLight& GetDirectionalLight();
        const DirectionalLight& GetDirectionalLight() const;

        // Luz ambiente (cor do "ceu" que ilumina as sombras).
        void SetAmbientColor(const Vector3& color);
        const Vector3& GetAmbientColor() const;

        void SetBackgroundColor(const Vector3& color);
        const Vector3& GetBackgroundColor() const;

        // Ceu, nevoa e pos-processamento (bloom, anti-serrilhado, cor).
        SkySettings& GetSky() { return sky; }
        const SkySettings& GetSky() const { return sky; }

        // Ceu fisico: poe o sol (direcao, cor e forca) na hora do ceu.
        // Chamado sozinho no Update; chame depois de mudar a hora na mao.
        void ApplySkyTime();
        // Avanca a hora (timeSpeed = horas por minuto real).
        void AdvanceSkyTime(float deltaTime);
        ShadowSettings& GetShadows() { return shadows; }
        const ShadowSettings& GetShadows() const { return shadows; }
        FogSettings& GetFog() { return fog; }
        const FogSettings& GetFog() const { return fog; }
        PostProcessSettings& GetPostProcess() { return postProcess; }
        const PostProcessSettings& GetPostProcess() const { return postProcess; }

        // Regiao coberta pelas sombras do sol: uma esfera em volta de
        // 'center'. Objetos fora dela nao projetam nem recebem sombra.
        // Raio maior = cobre mais, mas a sombra fica menos nitida.
        void SetShadowArea(const Vector3& center, float radius);
        const Vector3& GetShadowCenter() const;
        float GetShadowRadius() const;

        /*
            ============================================================
            COMPORTAMENTOS
            ============================================================
            Um comportamento e uma funcao C++ com NOME, que da logica a
            um objeto (liga SetUpdateCallback, SetOnCollisionEnter...).
            Como o arquivo de cena guarda so o nome, a logica volta
            sozinha quando a cena e carregada.

                scene.RegisterBehavior("Girar", [](GameObject& obj)
                {
                    obj.SetUpdateCallback([](GameObject& self, float dt)
                    {
                        float v = self.GetFloat("velocidade", 1.0f);
                        self.GetTransform().Rotate(Vector3(0, v * dt, 0));
                    });
                });

                scene.AddBehavior(moinho, "Girar");

            Registre ANTES de carregar uma cena. Na fase 4 do roteiro,
            os scripts em Lua vao ocupar este papel.
        */
        using BehaviorSetup = std::function<void(GameObject&)>;

        void RegisterBehavior(const std::string& name, BehaviorSetup setup);
        bool IsBehaviorRegistered(const std::string& name) const;
        std::vector<std::string> GetRegisteredBehaviors() const;

        // Liga o comportamento ao objeto. Nome desconhecido: o nome fica
        // guardado no objeto (para nao sumir do arquivo) e devolve false.
        bool AddBehavior(GameObject& object, const std::string& name);

        // true durante Update() (callbacks, fisica).
        bool IsUpdating() const;

        bool InitializeRenderer(Renderer& renderer);

        void Update(float deltaTime);

        // So as animacoes (o Update ja chama). O editor usa para pre-visualizar.
        void UpdateAnimations(float deltaTime);

        // So as particulas (o Update ja chama).
        void UpdateParticles(float deltaTime);

        void Render(Renderer& renderer);

        void ShutdownRenderer(Renderer& renderer);

        size_t GetGameObjectCount() const;

        GameObject* GetGameObject(size_t index);
        const GameObject* GetGameObject(size_t index) const;

        void Clear();

    private:
        // Envia para a GPU as malhas novas ou alteradas.
        bool SyncGPUMeshes(Renderer& renderer);

        void DestroyNow(GameObject* object);

        void FlushPendingDestroy();

        void UpdateHealth(float deltaTime);
        void UpdateAgents(float deltaTime);
        void NotifyDamage(const DamageInfo& info);

        std::vector<std::unique_ptr<GameObject>> gameObjects;

        PhysicsWorld physics;

        std::unique_ptr<entt::registry> registry;

        // true enquanto percorremos os objetos (Update / fisica).
        bool updating;

        std::vector<GameObject*> pendingDestroy;

        Camera camera;

        DirectionalLight directionalLight;

        Vector3 ambientColor;
        Vector3 backgroundColor;

        SkySettings sky;
        ShadowSettings shadows;
        FogSettings fog;
        PostProcessSettings postProcess;

        Vector3 shadowCenter;
        float shadowRadius;

        std::map<std::string, BehaviorSetup> behaviors;

        // Renderer usado para liberar malhas quando objetos sao removidos.
        Renderer* renderer;

        NavigationGrid navigation;
        NavigationSettings navigationSettings;
        bool navigationTried = false;
        std::vector<std::pair<int, std::function<void(const DamageInfo&)>>> damageListeners;
        int nextDamageListener = 1;
    };
}
