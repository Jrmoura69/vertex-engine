#pragma once

#include "PhysicsTypes.h"

#include <cstdint>
#include <memory>
#include <set>
#include <utility>
#include <vector>

namespace Vertex
{
    /*
        Simulacao de fisica da cena. A Scene chama Step() todo frame;
        normalmente voce nao usa esta classe direto, e sim:

            objeto.SetBoxCollider(...) / SetSphereCollider(...)
            objeto.SetBodyType(BodyType::Dynamic)
            objeto.GetBody().velocity = ...
            objeto.SetOnCollisionEnter(...)
            scene.Raycast(...)

        Existem DUAS implementacoes com exatamente a mesma interface,
        escolhidas no CMake (opcao VERTEX_USE_JOLT):

          - Jolt Physics (padrao): fisica completa. Os corpos giram,
            tombam e rolam; caixas acompanham a rotacao do objeto
            (da para fazer rampas); nao atravessam paredes mesmo rapidos.
            Arquivo: PhysicsWorldJolt.cpp

          - Fisica simples da engine (VERTEX_USE_JOLT=OFF): caixas sempre
            alinhadas aos eixos, nada gira. Compila muito mais rapido.
            Arquivo: PhysicsWorld.cpp

        Nas duas: gravidade, quique (restitution), atrito (friction),
        gatilhos, eventos de entrar/sair, raycast e busca por area.
    */
    class PhysicsWorld
    {
    public:
        PhysicsWorld();
        ~PhysicsWorld();

        PhysicsWorld(const PhysicsWorld&) = delete;
        PhysicsWorld& operator=(const PhysicsWorld&) = delete;

        // "Jolt Physics" ou "Vertex (simples)".
        static const char* GetBackendName();

        using ObjectList = std::vector<std::unique_ptr<GameObject>>;

        void SetGravity(const Vector3& newGravity);
        const Vector3& GetGravity() const;

        void Step(const ObjectList& objects, float deltaTime);

        // Esquece todos os corpos e contatos (troca de cena).
        void Clear();

        // Linha reta a partir de 'origin'. Devolve o colisor mais
        // proximo atingido (gatilhos sao ignorados).
        bool Raycast(
            const ObjectList& objects,
            const Vector3& origin,
            const Vector3& direction,
            float maxDistance,
            RaycastHit& outHit,
            const GameObject* ignore = nullptr,
            bool syncFirst = true   // false = use depois de SyncForQueries (muitos raycasts seguidos)
        ) const;

        // Atualiza os corpos uma vez antes de muitas consultas seguidas
        // (a navegacao faz milhares de raycasts).
        void SyncForQueries(const ObjectList& objects) const;

        // Todos os objetos cujo colisor toca a esfera dada
        // (explosoes, "inimigos por perto", area de ataque...).
        void OverlapSphere(
            const ObjectList& objects,
            const Vector3& center,
            float radius,
            std::vector<GameObject*>& outObjects
        ) const;

    private:
        using PairKey = std::pair<std::uint64_t, std::uint64_t>;

        Vector3 gravity = Vector3(0.0f, -9.81f, 0.0f);

        // Pares que estavam se tocando no frame anterior
        // (para saber quem ENTROU e quem SAIU do contato).
        std::set<PairKey> previousPairs;
        bool warnedJoints = false; // fisica simples: avisou que juntas precisam da Jolt

        // Dados internos da implementacao escolhida.
        struct Impl;
        std::unique_ptr<Impl> impl;
    };

    // Calcula a forma do colisor no mundo. false se nao tiver colisor.
    bool ComputeWorldShape(const GameObject& object, WorldShape& outShape);
}
