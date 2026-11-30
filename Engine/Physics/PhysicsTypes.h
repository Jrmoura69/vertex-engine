#pragma once

#include "../Math/Vector3.h"
#include "../Math/Matrix4.h"

namespace Vertex
{
    class GameObject;

    // ----------------------------------------------------------------
    // COLISOR: a "forma invisivel" usada para detectar toques.
    // ----------------------------------------------------------------
    enum class ColliderShape
    {
        None,
        Box,      // caixa (com a Jolt acompanha a rotacao do objeto)
        Sphere,
        Capsule,  // "pilula" em pe (eixo Y): otima para personagens
        Cylinder, // cilindro em pe (eixo Y): barris, colunas
        Mesh      // a propria malha do objeto (terreno, cenario detalhado).
                  // Em corpos que se movem vira o "casco" convexo da malha.
    };

    struct Collider
    {
        ColliderShape shape = ColliderShape::None;

        // Caixa: metade do tamanho em cada eixo (antes da escala do objeto).
        Vector3 halfExtents = Vector3(0.5f, 0.5f, 0.5f);

        // Esfera, capsula e cilindro: raio (antes da escala do objeto).
        float radius = 0.5f;

        // Capsula e cilindro: metade da altura da parte reta (eixo Y).
        // A capsula tem altura total = 2 * (halfHeight + radius).
        float halfHeight = 0.5f;

        // Deslocamento do centro em relacao ao objeto.
        Vector3 offset = Vector3(0.0f, 0.0f, 0.0f);

        // Gatilho: detecta quem entra/sai mas NAO bloqueia a passagem
        // (moedas, checkpoints, areas de dano, portas automaticas...).
        bool isTrigger = false;
    };

    // ----------------------------------------------------------------
    // CORPO: como o objeto se comporta na simulacao.
    // ----------------------------------------------------------------
    enum class BodyType
    {
        Static,    // nunca se move (chao, paredes). Padrao.
        Dynamic,   // a fisica move: gravidade, colisoes, quiques.
        Kinematic, // o SEU codigo move; empurra os dinamicos e nao e
                   // empurrado (plataformas moveis, portas, elevadores).
        Character  // CONTROLADOR DE PERSONAGEM: voce define a velocidade
                   // (velocity.x/z para andar, velocity.y para pular) e a
                   // engine cuida do resto: gravidade, sobe degraus e
                   // rampas, nao tomba nem quica. Use colisor capsula.
    };

    struct RigidBody
    {
        BodyType type = BodyType::Static;

        // Metros por segundo. Pode ler e alterar a qualquer momento
        // (ex.: body.velocity.y = 6 para pular).
        Vector3 velocity = Vector3(0.0f, 0.0f, 0.0f);

        // Objetos mais pesados empurram os mais leves.
        float mass = 1.0f;

        // Quique: 0 = nao quica, 1 = quica para sempre.
        float restitution = 0.0f;

        // Atrito: 0 = gelo, 1 = borracha.
        float friction = 0.5f;

        // 0 = ignora a gravidade, 1 = normal, 2 = cai mais rapido...
        float gravityScale = 1.0f;

        // Resistencia do ar: quanto maior, mais rapido perde velocidade.
        float linearDamping = 0.0f;

        // true = a fisica nao gira o corpo (ele so desliza/cai).
        // Use em PERSONAGENS, senao eles tombam como uma caixa qualquer.
        bool freezeRotation = false;

        // Character: degrau mais alto que ele sobe sozinho (metros)
        // e rampa mais inclinada que ele consegue subir (graus).
        float stepHeight = 0.35f;
        float maxSlope = 50.0f;

        // Giro em radianos por segundo, em volta de cada eixo.
        Vector3 angularVelocity = Vector3(0.0f, 0.0f, 0.0f);

        // (somente leitura) true quando esta apoiado em algo.
        // Use para permitir pulo so quando o personagem esta no chao.
        bool grounded = false;
    };

    // ----------------------------------------------------------------
    // RAYCAST: resultado de "atirar" uma linha reta na cena.
    // ----------------------------------------------------------------
    struct RaycastHit
    {
        GameObject* object = nullptr;

        Vector3 point = Vector3(0.0f, 0.0f, 0.0f);  // onde bateu
        Vector3 normal = Vector3(0.0f, 1.0f, 0.0f); // direcao da superficie
        float distance = 0.0f;
    };

    // Forma do colisor ja no espaco do mundo (uso interno e debug).
    struct WorldShape
    {
        ColliderShape shape = ColliderShape::None;

        Vector3 center = Vector3(0.0f, 0.0f, 0.0f);

        // Para esfera vale (raio, raio, raio).
        Vector3 halfExtents = Vector3(0.0f, 0.0f, 0.0f);

        float radius = 0.0f;

        // Orientacao da caixa (identidade = alinhada aos eixos).
        Matrix4 rotation = Matrix4::Identity();
    };
}
