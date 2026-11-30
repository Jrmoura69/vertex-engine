#pragma once

#include "Math/Matrix4.h"
#include "Math/Vector3.h"

#include <cstdint>

#include <string>
#include <vector>

namespace Vertex
{
    class GameObject;
    class Scene;
}

namespace VertexEditor
{
    /*
        ================================================================
        VERTEX SMART SETUP
        ================================================================

        Olha um objeto (normalmente um modelo recem-solto na cena) e
        oferece perfis prontos. Em vez de configurar dez componentes, o
        desenvolvedor escolhe "Personagem Jogavel" e a Vertex monta:
        capsula do tamanho do modelo, corpo Character, controle, camera
        em terceira pessoa, animacoes ligadas, Vida e Inventario.

            SmartAnalysis a = AnalyzeObject(scene, modelo);
            if (a.Suggests(SmartProfile::PlayableCharacter)) {
                PlayableOptions opcoes = DefaultPlayableOptions(a);
                Vertex::GameObject* jogador = ApplyPlayableCharacter(scene, modelo, a, opcoes);
            }

        Sem ImGui: a interface fica no editor (EditorSmartSetup.cpp).
    */

    enum class SmartRole : int
    {
        Idle, Walk, Run, Jump, Attack, Death,
        Count
    };

    const char* SmartRoleName(SmartRole role);        // "Parado", "Andando"...

    enum class SmartProfile : int
    {
        PlayableCharacter,
        Enemy,
        Vehicle,
        Door,
        Collectible,
    };

    struct SmartSuggestion
    {
        SmartProfile profile = SmartProfile::PlayableCharacter;
        std::string label;                 // "Criar Personagem Jogável"
        int score = 0;                     // 0..100 (o maior aparece primeiro)
        std::vector<std::string> reasons;  // por que a Vertex sugere
    };

    struct SmartAnalysis
    {
        bool valid = false;
        std::string name;

        // Caixa do modelo inteiro (com os filhos), no mundo.
        Vertex::Vector3 boundsMin = Vertex::Vector3(0.0f, 0.0f, 0.0f);
        Vertex::Vector3 boundsMax = Vertex::Vector3(0.0f, 0.0f, 0.0f);
        float height = 0.0f;
        float width = 0.0f;                // maior lado na horizontal

        bool hasMesh = false;
        bool hasSkeleton = false;
        std::string animatedName;          // objeto com o animador ("" = nenhum)
        std::vector<std::string> clips;    // animacoes do modelo
        std::string roles[static_cast<int>(SmartRole::Count)];   // clipe escolhido para cada papel
        int mappedRoles = 0;

        bool alreadyPlayable = false;      // ja tem controle/corpo Character
        bool alreadySetUp = false;         // ja e veiculo, porta ou coletavel

        // Veiculo: rodas achadas pelo nome (wheel, roda, pneu, tire) ou
        // pela forma (cilindro em pe nos cantos de baixo).
        std::vector<std::uint64_t> wheelIds;
        std::vector<std::string> wheelNames;
        int frontAxis = 0;                 // 0 = +Z, 1 = -Z, 2 = +X, 3 = -X (eixo comprido)

        // Porta: placa fina e alta (ou o nome).
        bool looksDoor = false;
        int doorLongAxis = 0;              // 0 = X, 2 = Z (para onde a porta e comprida)

        // Coletavel: pequeno (ou o nome); nome e categoria do item.
        bool looksCollectible = false;
        std::string itemName;
        std::string itemCategory;

        std::vector<SmartSuggestion> suggestions;

        bool Suggests(SmartProfile profile) const;
        const std::string& Role(SmartRole role) const { return roles[static_cast<int>(role)]; }
    };

    SmartAnalysis AnalyzeObject(const Vertex::Scene& scene, const Vertex::GameObject& object);

    // Clipe que melhor serve para o papel ("" = nenhum). Entende nomes em
    // ingles e portugues (Idle/Parado, Walk/Andar, Run/Correr, Jump/Pular,
    // Attack/Ataque/Punch, Death/Morrer...), com ou sem prefixos do Mixamo.
    std::string MatchClip(const std::vector<std::string>& clips, SmartRole role);

    struct PlayableOptions
    {
        std::string name = "Jogador";
        float speed = 4.0f;
        float runSpeed = 7.0f;
        float jumpHeight = 1.2f;
        float capsuleRadius = 0.3f;
        float capsuleHeight = 1.8f;        // altura total da capsula
        bool modelFacesPlusZ = true;       // frente do modelo (glTF = +Z)
        bool addHealth = true;
        float maxHealth = 100.0f;
        bool addInventory = true;
        bool addHealthBar = true;
        bool addCamera = true;
        float cameraDistance = 6.0f;
        bool canAttack = true;
        std::string roles[static_cast<int>(SmartRole::Count)];
    };

    struct EnemyOptions
    {
        std::string name = "Inimigo";
        float patrolSpeed = 2.0f;
        float chaseSpeed = 4.5f;
        float sight = 15.0f;
        float damage = 10.0f;
        float maxHealth = 50.0f;
        int team = 2;
        float capsuleRadius = 0.3f;
        float capsuleHeight = 1.8f;
        bool modelFacesPlusZ = true;
        bool addHealthBar = true;
        std::string roles[static_cast<int>(SmartRole::Count)];
    };

    struct VehicleOptions
    {
        std::string name = "Veículo";
        int frontAxis = 0;                 // 0 = +Z, 1 = -Z, 2 = +X, 3 = -X
        float mass = 1200.0f;
        float enginePower = 600.0f;        // torque do motor (Nm)
        float maxSteer = 30.0f;            // graus
        bool fourWheelDrive = true;    // 4x4 arranca sem patinar (traseira com motor forte queima pneu)
        float suspension = 0.35f;          // curso (m)
        bool addCamera = true;
        float cameraDistance = 8.0f;
        bool showSpeedometer = true;
    };

    struct DoorOptions
    {
        std::string name = "Porta";
        int hingeSide = 0;                 // 0 = ponta negativa do eixo comprido, 1 = positiva
        float angle = 90.0f;
        float time = 0.6f;
        bool interact = true;              // abre com a tecla (Interagivel)
        bool locked = false;
        std::string key;                   // item exigido ("" = nenhum)
        bool consumeKey = false;
        float autoClose = 0.0f;
    };

    struct CollectibleOptions
    {
        std::string item = "Moeda";
        std::string category = "Item";
        int amount = 1;
        float radius = 1.0f;
        float spin = 90.0f;
        float bob = 0.15f;
    };

    PlayableOptions DefaultPlayableOptions(const SmartAnalysis& analysis);
    VehicleOptions DefaultVehicleOptions(const SmartAnalysis& analysis);
    DoorOptions DefaultDoorOptions(const SmartAnalysis& analysis);
    CollectibleOptions DefaultCollectibleOptions(const SmartAnalysis& analysis);
    EnemyOptions DefaultEnemyOptions(const SmartAnalysis& analysis);

    // Monta o perfil. O modelo vira filho de um objeto novo (a capsula),
    // sem sair do lugar. Devolve o objeto novo (ou nulo se nao der).
    // Quem chama grava o desfazer antes (um passo so).
    Vertex::GameObject* ApplyPlayableCharacter(Vertex::Scene& scene, Vertex::GameObject& model, const SmartAnalysis& analysis,
                                               const PlayableOptions& options, std::vector<std::string>* report = nullptr);
    Vertex::GameObject* ApplyEnemy(Vertex::Scene& scene, Vertex::GameObject& model, const SmartAnalysis& analysis,
                                   const EnemyOptions& options, std::vector<std::string>* report = nullptr);

    // Veiculo: caixa de colisao do corpo, corpo dinamico, 4 rodas que a
    // fisica gira e esterça (cada roda do modelo vai dentro de um pivo),
    // mecanica Controle de Veiculo e camera.
    Vertex::GameObject* ApplyVehicle(Vertex::Scene& scene, Vertex::GameObject& model, const SmartAnalysis& analysis,
                                     const VehicleOptions& options, std::vector<std::string>* report = nullptr);

    // Porta: pivo na dobradica (a porta gira na ponta, nao no meio),
    // colisor que acompanha, Interagivel + Porta (chave opcional).
    Vertex::GameObject* ApplyDoor(Vertex::Scene& scene, Vertex::GameObject& model, const SmartAnalysis& analysis,
                                  const DoorOptions& options, std::vector<std::string>* report = nullptr);

    // Coletavel: a mecanica no proprio objeto (sem colisor no caminho).
    Vertex::GameObject* ApplyCollectible(Vertex::Scene& scene, Vertex::GameObject& model, const SmartAnalysis& analysis,
                                         const CollectibleOptions& options, std::vector<std::string>* report = nullptr);

    // Angulos (radianos, ordem da engine: Y, X, Z) de uma matriz de rotacao.
    Vertex::Vector3 EulerFromMatrix(const Vertex::Matrix4& rotation);

    // Nome livre na cena ("Jogador", "Jogador 2"...).
    std::string UniqueObjectName(const Vertex::Scene& scene, const std::string& base);
}
