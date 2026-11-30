#pragma once

#include "../Math/Vector3.h"

#include <cstddef>
#include <memory>
#include <string>

namespace Vertex
{
    /*
        Audio do jogo (usa a biblioteca miniaudio).

        Formatos: WAV, MP3 e FLAC. OGG quando o arquivo stb_vorbis.c
        estiver em External/stb (o CMake detecta sozinho).

            audio.Play("Assets/Sounds/coin.wav");                 // efeito
            audio.PlayAt("Assets/Sounds/bounce.wav", posicao);    // efeito 3D
            audio.PlayMusic("Assets/Sounds/music.wav", 0.4f);     // musica em loop

        Efeitos sao carregados uma vez e ficam na memoria; a musica e
        lida do disco aos poucos (streaming), entao pode ser grande.

        Som 3D: quanto mais longe da camera, mais baixo, e sai mais no
        alto-falante do lado em que o objeto esta. O Engine atualiza a
        posicao do "ouvinte" com a camera todo frame.

        Se o computador nao tiver saida de som, tudo continua
        funcionando em silencio (nenhuma chamada da erro).
    */
    class AudioSystem
    {
    public:
        AudioSystem();
        ~AudioSystem();

        AudioSystem(const AudioSystem&) = delete;
        AudioSystem& operator=(const AudioSystem&) = delete;

        bool Initialize();
        void Shutdown();

        // Chamado pelo Engine todo frame (libera sons que terminaram).
        void Update();

        // true se ha um dispositivo de som de verdade.
        bool HasOutputDevice() const;

        // ---- Efeitos sonoros ----
        // volume: 0 = mudo, 1 = normal.  pitch: 1 = normal, 2 = mais agudo/rapido.
        bool Play(const std::string& path, float volume = 1.0f, float pitch = 1.0f);

        bool PlayAt(
            const std::string& path,
            const Vector3& position,
            float volume = 1.0f,
            float pitch = 1.0f
        );

        // ---- Sons em loop (motor do carro, chuva, vento) ----
        // Devolve um numero (0 = falhou) para mudar pitch/volume enquanto toca.
        int PlayLoop(const std::string& path, float volume = 1.0f, float pitch = 1.0f);
        void SetLoopPitch(int id, float pitch);      // 0.1 a 4
        void SetLoopVolume(int id, float volume);
        void StopLoop(int id);
        size_t GetLoopCount() const;

        // Carrega o arquivo antes de precisar (evita engasgo no 1o uso).
        bool Preload(const std::string& path);

        void StopAllSounds();

        size_t GetActiveSoundCount() const;

        // ---- Musica (uma por vez) ----
        bool PlayMusic(const std::string& path, float volume = 0.5f, bool loop = true);
        void StopMusic();
        void SetMusicPaused(bool paused);
        void SetMusicVolume(float volume);
        bool IsMusicPlaying() const;

        // ---- Geral ----
        // Volumes separados (tela de opcoes): efeitos e musica, 0 a 1.
        void SetEffectsVolume(float volume);
        float GetEffectsVolume() const;
        void SetMusicChannelVolume(float volume);
        float GetMusicChannelVolume() const;

        // Este build toca .ogg?
        static bool SupportsOgg();

        void SetMasterVolume(float volume);
        float GetMasterVolume() const;

        void SetListener(
            const Vector3& position,
            const Vector3& forward,
            const Vector3& up
        );

    private:
        // Os detalhes do miniaudio ficam so no .cpp (o header dele tem
        // 4 MB; inclui-lo aqui deixaria toda a compilacao lenta).
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
}
