#pragma once

#include "../Math/Matrix4.h"
#include "../Math/Vector3.h"

#include <cstdint>
#include <string>
#include <vector>

class Texture;

namespace Vertex
{
    /*
        EMISSOR DE PARTICULAS: fogo, fumaca, faiscas, chuva, explosoes.
        Componente de um GameObject (secao "Particulas" no inspetor):

            ParticleEmitter& e = objeto.AddParticles(ParticleEmitter::Preset("fogo"));
            e.settings.rate = 80;
            e.Emit(30);   // rajada na hora
    */
    enum class ParticleBlend
    {
        Additive, // soma luz: fogo, faiscas, magia (brilha com o bloom)
        Alpha     // cobre o que esta atras: fumaca, poeira, chuva
    };

    struct ParticleSettings
    {
        bool playOnStart = true;    // comeca sozinho no Play
        bool loop = true;           // false = solta uma vez e para
        float duration = 2.0f;      // segundos emitindo (quando nao repete)

        float rate = 30.0f;         // particulas por segundo
        int burst = 0;              // quantas soltar de uma vez ao comecar
        int maxParticles = 500;

        float lifetimeMin = 1.0f;   // segundos
        float lifetimeMax = 2.0f;

        float speedMin = 1.0f;      // metros por segundo
        float speedMax = 2.0f;
        Vector3 direction = Vector3(0.0f, 1.0f, 0.0f); // no espaco do objeto
        float spread = 25.0f;       // abertura do cone (graus, 180 = todas as direcoes)
        float emitRadius = 0.1f;    // nascem dentro desta esfera

        Vector3 gravity = Vector3(0.0f, 0.0f, 0.0f);   // aceleracao (m/s2)
        float drag = 0.0f;          // freio do ar

        float startSize = 0.3f;
        float endSize = 0.1f;
        Vector3 startColor = Vector3(1.0f, 1.0f, 1.0f);
        Vector3 endColor = Vector3(1.0f, 1.0f, 1.0f);
        float startAlpha = 1.0f;
        float endAlpha = 0.0f;
        float brightness = 1.0f;    // acima de 1 brilha com o bloom

        float spin = 0.0f;          // giro maximo (graus por segundo)
        float stretch = 0.0f;       // estica na direcao do movimento (chuva, faiscas)

        ParticleBlend blend = ParticleBlend::Additive;
        bool worldSpace = true;     // as que ja sairam ficam onde estao quando o objeto anda

        std::string texturePath;    // vazio = bolinha suave
        Texture* texture = nullptr;
    };

    struct Particle
    {
        Vector3 position;
        Vector3 velocity;
        float age = 0.0f;
        float lifetime = 1.0f;
        float rotation = 0.0f;
        float spin = 0.0f;
        float sizeScale = 1.0f;
    };

    class ParticleEmitter
    {
    public:
        ParticleSettings settings;

        // Prontos: "fogo", "fumaca", "faiscas", "chuva", "explosao", "magia".
        static ParticleSettings Preset(const std::string& name);
        static const std::vector<std::string>& PresetNames();

        void Play();               // (re)comeca a emitir
        void Stop();               // para de emitir; as que existem terminam
        void Clear();              // apaga todas na hora
        void Emit(int count);      // solta 'count' agora
        bool IsPlaying() const;

        // Avanca a simulacao. 'world' = matriz do objeto (posicao/rotacao).
        void Update(float deltaTime, const Matrix4& world);

        const std::vector<Particle>& GetParticles() const;
        size_t GetCount() const;

        // Usado pelo editor ao parar a pre-visualizacao / ao sair do Play.
        void Reset();

    private:
        void Spawn(const Matrix4& world);
        float Random();
        float Random(float a, float b);

        std::vector<Particle> particles;

        bool started = false;
        bool playing = false;
        float playTime = 0.0f;
        float spawnAccumulator = 0.0f;
        int pendingBurst = 0;

        Matrix4 lastWorld = Matrix4::Identity();
        std::uint32_t seed = 0x9E3779B9u;
    };
}
