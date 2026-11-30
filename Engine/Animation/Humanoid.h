#pragma once

#include "Animation.h"

#include <cstdint>
#include <string>
#include <vector>

namespace Vertex
{
    /*
        ================================================================
        MOVIMENTO: esqueleto humano, IK e estados automaticos
        ================================================================

        Tres pecas, sem depender da cena (a parte que olha o chao fica em
        Scenes/Locomotion.cpp):

          HumanoidMap   acha coxa, canela, pe, braco, mao, pescoco e cabeca
                        pelo nome dos ossos (ingles, portugues, Mixamo,
                        Blender ".L/.R") e pela hierarquia.
          PoseIK        mexe nas matrizes dos ossos (espaco do modelo):
                        duas juntas (perna/braco ate um alvo) e mirar.
          Locomotion*   configuracao e estado do "Movimento": parado,
                        andando, correndo, pulando, caindo, aterrissando.
    */

    namespace Rotation
    {
        Quaternion AxisAngle(const Vector3& axis, float radians);

        // Menor rotacao que leva a direcao 'from' para 'to'.
        Quaternion FromTo(const Vector3& from, const Vector3& to);

        Quaternion Multiply(const Quaternion& a, const Quaternion& b);
        Vector3 Rotate(const Quaternion& q, const Vector3& v);

        // Angulo entre duas direcoes (radianos).
        float Angle(const Vector3& a, const Vector3& b);
    }

    enum class HumanBone : int
    {
        Hips, Spine, Chest, Neck, Head,
        UpperLegL, LowerLegL, FootL,
        UpperLegR, LowerLegR, FootR,
        UpperArmL, LowerArmL, HandL,
        UpperArmR, LowerArmR, HandR,
        Count
    };

    const char* HumanBoneLabel(HumanBone bone);    // "Coxa esquerda"...

    struct HumanoidMap
    {
        int bones[static_cast<int>(HumanBone::Count)];

        HumanoidMap();

        int Get(HumanBone bone) const { return bones[static_cast<int>(bone)]; }

        bool HasLegs() const;      // as duas pernas com coxa, canela e pe
        bool HasArms() const;
        bool HasHead() const;
        int Found() const;         // quantos ossos foram achados

        static HumanoidMap Detect(const Skeleton& skeleton);
    };

    namespace PoseIK
    {
        Vector3 JointPosition(const std::vector<Matrix4>& model, int joint);

        // Gira a junta e tudo abaixo dela em volta de 'pivot' (espaco do modelo).
        void RotateSubtree(const Skeleton& skeleton, std::vector<Matrix4>& model, int joint, const Quaternion& rotation, const Vector3& pivot);
        void TranslateSubtree(const Skeleton& skeleton, std::vector<Matrix4>& model, int joint, const Vector3& offset);

        // Duas juntas (coxa-canela-pe, braco-antebraco-mao): leva a ponta
        // ate 'target'. 'bendHint' = para onde o joelho/cotovelo aponta se
        // o membro estiver esticado (senao mantem a dobra da animacao).
        // weight 0..1 mistura com a pose animada. Devolve false se os ossos
        // forem invalidos (comprimento zero).
        bool TwoBone(const Skeleton& skeleton, std::vector<Matrix4>& model, int root, int mid, int end,
                     const Vector3& target, const Vector3& bendHint, float weight);

        // Direcao da "frente" de um osso na pose de descanso, no espaco do
        // osso (para mirar a cabeca para a frente do modelo, +Z).
        Vector3 RestLocalDirection(const Skeleton& skeleton, int joint, const Vector3& modelDirection);

        // Direcao atual de 'localDirection' do osso, no espaco do modelo.
        Vector3 CurrentDirection(const std::vector<Matrix4>& model, int joint, const Vector3& localDirection);
    }

    // ---- Estados do Movimento ----
    enum class MoveState : int
    {
        Idle, Walk, Run, Jump, Fall, Land,
        Count
    };

    const char* MoveStateId(MoveState state);       // "parado", "andando"... (Lua e arquivo)
    const char* MoveStateLabel(MoveState state);    // "Parado", "Andando"... (editor)

    // Correntes de IK que o script pode mandar para um alvo.
    enum class IKChain : int
    {
        LeftHand, RightHand, LeftFoot, RightFoot,
        Count
    };

    bool IKChainFromName(const std::string& name, IKChain& out);   // "maoEsquerda", "leftHand"...

    struct LocomotionSettings
    {
        bool enabled = false;                       // animar sozinho pelo movimento
        std::string clips[static_cast<int>(MoveState::Count)];

        float walkSpeed = 1.5f;                     // m/s em que a animacao de andar toca a 1x
        float runSpeed = 4.5f;                      // m/s em que a de correr toca a 1x
        bool matchSpeed = true;                     // pes nao "patinam": anima na velocidade do corpo

        bool feetIK = true;                         // pes pisam no degrau / rampa
        float maxStep = 0.5f;                       // maior diferenca de altura que os pes alcancam
        bool alignFeet = true;                      // pe acompanha a inclinacao do chao

        bool lookAt = false;                        // cabeca olha para um alvo
        std::string lookTarget;                     // nome do objeto ("" = nenhum)
        float lookAngle = 70.0f;                    // quanto a cabeca pode virar (graus)

        // Preenche as animacoes que estiverem vazias pelo nome dos clipes
        // (Idle/Parado/Mixamo...). Devolve quantas achou.
        int AutoClips(const AnimationSet& set);

        bool HasAnyClip() const;
    };

    // Estado em tempo de jogo (nao vai para o arquivo).
    struct LocomotionRuntime
    {
        MoveState state = MoveState::Idle;
        float stateTime = 0.0f;
        float speed = 0.0f;              // horizontal (m/s), suavizada
        float verticalSpeed = 0.0f;
        bool grounded = true;
        float airTime = 0.0f;
        float lastAirTime = 0.0f;
        bool started = false;

        bool hasLast = false;
        Vector3 lastPosition = Vector3(0.0f, 0.0f, 0.0f);

        // Script tocou outra animacao por cima.
        bool suspended = false;
        bool resumeWhenFinished = false;

        // IK dos pes e do olhar (suavizados).
        float feetWeight = 0.0f;
        float footOffset[2] = { 0.0f, 0.0f };
        float pelvisOffset = 0.0f;
        float lookWeight = 0.0f;
        Vector3 lookDirection = Vector3(0.0f, 0.0f, 1.0f);
        bool lookInitialized = false;

        // Alvos mandados pelo script.
        struct Goal
        {
            bool active = false;
            bool useObject = false;
            std::uint64_t object = 0;    // GameObject::GetId()
            Vector3 point = Vector3(0.0f, 0.0f, 0.0f);
            float weight = 1.0f;
            float current = 0.0f;        // peso suavizado
        };

        Goal goals[static_cast<int>(IKChain::Count)];
        Goal look;                       // SetLookAt (por cima da configuracao)

        // Ossos achados (refeito quando o modelo muda).
        HumanoidMap map;
        const void* mapFor = nullptr;

        // Para desenhar no editor.
        bool debugValid[2] = { false, false };
        Vector3 debugFoot[2];
        Vector3 debugGround[2];
    };
}
