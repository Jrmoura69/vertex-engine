#pragma once

#include "../Math/Matrix4.h"
#include "../Math/Vector3.h"

#include <memory>
#include <string>
#include <vector>

namespace Vertex
{
    // Maximo de ossos por modelo (tem que bater com MAX_BONES nos shaders).
    constexpr int MaxBones = 100;

    // Rotacao em quaternion (x, y, z, w). So o basico que a animacao usa.
    struct Quaternion
    {
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
        float w = 1.0f;

        static Quaternion Slerp(const Quaternion& a, Quaternion b, float t);
        Quaternion Normalized() const;
    };

    // Posicao, rotacao e escala de um osso em relacao ao osso pai.
    struct JointPose
    {
        Vector3 translation = Vector3(0.0f, 0.0f, 0.0f);
        Quaternion rotation;
        Vector3 scale = Vector3(1.0f, 1.0f, 1.0f);

        Matrix4 ToMatrix() const;

        static JointPose Lerp(const JointPose& a, const JointPose& b, float t);
    };

    /*
        Esqueleto: a lista de ossos. Os pais vem SEMPRE antes dos filhos.
        A pose "de descanso" (rest) e a pose em que o modelo foi salvo;
        os vertices da malha ficam guardados ja nessa pose.
    */
    struct Skeleton
    {
        struct Joint
        {
            std::string name;
            int parent = -1;          // -1 = osso raiz

            JointPose rest;

            // Raiz: o que fica acima do osso no arquivo (nos que nao sao ossos).
            Matrix4 base = Matrix4::Identity();

            // Inversa da posicao do osso (no espaco do modelo) em descanso.
            Matrix4 inverseRest = Matrix4::Identity();
        };

        std::vector<Joint> joints;

        int Find(const std::string& name) const;
    };

    // Uma animacao: "Idle", "Walk", "Jump"...
    struct AnimationClip
    {
        enum class Path { Translation, Rotation, Scale };

        struct Channel
        {
            int joint = 0;
            Path path = Path::Translation;
            bool step = false;              // sem interpolacao (pula de quadro)
            std::vector<float> times;       // segundos
            std::vector<float> values;      // 3 (posicao/escala) ou 4 (rotacao) por quadro
        };

        std::string name;
        float duration = 0.0f;
        std::vector<Channel> channels;

        // Aplica os quadros do tempo 'time' sobre a pose (ossos sem
        // animacao ficam como estao).
        void Sample(float time, std::vector<JointPose>& pose) const;
    };

    // Tudo que um modelo animado traz: o esqueleto e as animacoes.
    struct AnimationSet
    {
        Skeleton skeleton;
        std::vector<AnimationClip> clips;

        int FindClip(const std::string& name) const;
    };

    /*
        ANIMADOR: componente que toca as animacoes de um modelo.
        Fica no objeto raiz do modelo; as partes (filhos) usam os ossos dele.

            animator.Play("Walk");        // troca suave (0.25 s)
            animator.Play("Jump", 0.1f);  // troca mais rapida
            animator.speed = 1.5f;        // mais rapido
    */
    // Como uma animacao toca (Play): pelo 'loop' do animador, sempre
    // repetindo ou uma vez so (para no ultimo quadro; IsFinished() fica true).
    enum class PlayMode { Default, Loop, Once };

    class Animator
    {
    public:
        void SetData(std::shared_ptr<const AnimationSet> data, const std::string& modelPath);
        bool HasData() const;

        const AnimationSet* GetData() const;
        const std::string& GetModelPath() const;

        // Comeca uma animacao. 'fade' = segundos de mistura com a anterior.
        // Tocar a mesma que ja esta tocando nao reinicia.
        bool Play(const std::string& name, float fade = 0.25f, PlayMode mode = PlayMode::Default);

        // Mistura uma segunda animacao por cima da atual (andar -> correr),
        // com os passos sincronizados. weight 0 = so a atual, 1 = so a segunda.
        // Nome vazio tira a mistura. Play() tambem tira.
        void SetBlend(const std::string& name, float weight);
        std::string GetBlendName() const;
        float GetBlendWeight() const;

        // Tocando uma vez so e ja chegou ao fim.
        bool IsFinished() const;

        // Volta suavemente para a pose de descanso.
        void Stop(float fade = 0.25f);

        // Nome da animacao tocando ("" = nenhuma).
        std::string GetCurrentName() const;

        float GetTime() const;
        bool IsPlaying() const;

        // Avanca o tempo e recalcula os ossos.
        void Update(float deltaTime);

        // Volta tudo ao inicio (sem tocar nada). Usado ao parar o Play.
        void Reset();

        // Matrizes que vao para o shader (uma por osso). Vazio = pose de descanso.
        const std::vector<Matrix4>& GetBoneMatrices() const;

        // Matrizes de cada osso no espaco do modelo (depois do Update).
        // O IK mexe nelas e chama RebuildBones().
        const std::vector<Matrix4>& GetModelMatrices() const;
        std::vector<Matrix4>& EditModelMatrices();
        void RebuildBones();

        // ---- Configuracao (vai para o arquivo de cena) ----
        std::string defaultClip;   // toca sozinha ao iniciar o jogo
        bool playOnStart = true;
        bool loop = true;
        float speed = 1.0f;

        // Multiplicador do Movimento (velocidade dos pes). Nao vai para o arquivo.
        float rate = 1.0f;

    private:
        void BuildMatrices(const std::vector<JointPose>& pose);
        bool Loops(PlayMode mode) const { return mode == PlayMode::Default ? loop : mode == PlayMode::Loop; }

        std::shared_ptr<const AnimationSet> data;
        std::string modelPath;

        int current = -1;
        float time = 0.0f;

        PlayMode currentMode = PlayMode::Default;
        int blend = -1;             // segunda animacao misturada (-1 = nenhuma)
        float blendWeight = 0.0f;

        int previous = -1;          // -1 com fade = vindo da pose de descanso
        PlayMode previousMode = PlayMode::Default;
        int previousBlend = -1;
        float previousBlendWeight = 0.0f;
        float previousTime = 0.0f;
        float fadeDuration = 0.0f;
        float fadeElapsed = 0.0f;

        bool started = false;

        std::vector<Matrix4> bones;
        std::vector<Matrix4> model;
    };
}
