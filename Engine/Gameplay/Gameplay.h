#pragma once

#include "../Math/Vector3.h"

#include <vector>

namespace Vertex
{
    class GameObject;

    /*
        ================================================================
        VIDA E DANO
        ================================================================

        Tudo que pode ser atingido usa o mesmo padrao: o componente Vida.
        Assim uma bala, uma armadilha ou uma espada funcionam com qualquer
        objeto, e os scripts ficam sabendo (OnDamage, OnDeath, OnHeal).

            HealthSettings vida;
            vida.maxHealth = 50;
            vida.team = 2;                       // inimigos nao se ferem
            objeto.AddHealth(vida);

            scene.Damage(objeto, 10, &atirador); // devolve o dano aplicado
            scene.Heal(objeto, 5);
    */
    struct HealthSettings
    {
        float maxHealth = 100.0f;
        float invulnerableTime = 0.4f;   // segundos sem levar dano depois de um golpe
        float regeneration = 0.0f;       // vida recuperada por segundo (0 = nao recupera)
        int team = 0;                    // 0 = sem time; mesmo time (diferente de 0) nao se fere
        bool destroyOnDeath = false;     // some ao morrer
        float destroyDelay = 0.0f;       // espera antes de sumir (animacao de morte)
    };

    // Estado durante o jogo (comeca com a vida cheia).
    struct HealthState
    {
        float current = 100.0f;
        float invulnerableLeft = 0.0f;
        float destroyIn = -1.0f;         // >= 0: contando para sumir
        bool dead = false;
    };

    struct DamageInfo
    {
        GameObject* target = nullptr;
        GameObject* source = nullptr;    // quem causou (pode ser nulo)
        float amount = 0.0f;             // positivo = dano, negativo = cura
        float healthBefore = 0.0f;
        float healthAfter = 0.0f;
        bool killed = false;             // este golpe matou
        bool healed = false;             // foi cura (Heal)
        bool revived = false;            // voltou a viver (Revive)
    };

    /*
        ================================================================
        PERCEPCAO
        ================================================================

        "Eu vejo aquele objeto?": distancia, angulo de visao (cone a
        partir da frente do objeto) e nada bloqueando no meio (raycast
        na fisica).

        Frente dos objetos na jogabilidade = +Z local: a mesma do Lua
        (obj.forward) e dos modelos glTF. (A camera e o Transform::
        GetForward do C++ usam -Z, a convencao do OpenGL.)

            SightSettings visao;
            visao.distance = 20;
            visao.angle = 110;
            if (scene.CanSee(guarda, jogador, visao)) ...
    */
    struct SightSettings
    {
        float distance = 15.0f;          // metros
        float angle = 120.0f;            // abertura do cone em graus (360 = em volta toda)
        float eyeHeight = 0.6f;          // altura dos olhos acima do centro do objeto
        bool lineOfSight = true;         // paredes bloqueiam a visao
    };

    /*
        ================================================================
        AGENTE DE NAVEGACAO
        ================================================================

        Um objeto com agente anda sozinho ate um destino desviando de
        paredes e obstaculos, pelo caminho que a navegacao da cena calcula
        (Scene::GetNavigation). Com corpo "Character" ele usa o controlador
        de personagem (gravidade, degraus); sem corpo, desliza pela grade.

            objeto.AddNavAgent();
            scene.MoveTo(objeto, Vector3(10, 0, 4));
    */
    struct NavAgentSettings
    {
        float speed = 3.5f;              // metros por segundo
        float turnSpeed = 540.0f;        // graus por segundo
        float stoppingDistance = 0.3f;   // para a esta distancia do destino
        bool rotate = true;              // vira para onde anda
    };

    struct NavAgentState
    {
        std::vector<Vector3> path;       // pontos ate o destino
        size_t next = 0;                 // proximo ponto
        Vector3 destination = Vector3(0.0f, 0.0f, 0.0f);
        bool moving = false;
        bool arrived = false;            // chegou neste quadro (os scripts recebem OnArrive)
        float heightOffset = 0.0f;       // altura do objeto acima do chao (sem corpo)
    };
}
