#include "AudioSystem.h"

#include "../Core/FileSystem.h"

#include <miniaudio.h>

#include <algorithm>
#include <iostream>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Vertex
{
    namespace
    {
        // Limite de efeitos tocando ao mesmo tempo. Acima disso os
        // novos sao ignorados (ninguem distingue 60 sons simultaneos).
        constexpr size_t MaxActiveSounds = 48;
    }

    struct AudioSystem::Impl
    {
        ma_engine engine;
        ma_context nullContext;

        bool engineReady = false;
        bool nullContextReady = false;
        bool hasDevice = false;

        float masterVolume = 1.0f;

        // Dois "canais" com volume proprio (tela de opcoes do jogo).
        ma_sound_group effectsGroup;
        ma_sound_group musicGroup;
        bool groupsReady = false;
        float effectsVolume = 1.0f;
        float musicGroupVolume = 1.0f;

        ma_sound_group* Effects() { return groupsReady ? &effectsGroup : nullptr; }
        ma_sound_group* MusicGroup() { return groupsReady ? &musicGroup : nullptr; }

        // Um "molde" por arquivo: mantem o som decodificado na memoria
        // para as proximas vezes tocarem na hora.
        std::unordered_map<std::string, std::unique_ptr<ma_sound>> preloaded;

        // Efeitos tocando agora.
        std::vector<std::unique_ptr<ma_sound>> active;

        // Sons em loop (com numero, para mudar pitch e volume).
        std::unordered_map<int, std::unique_ptr<ma_sound>> loops;
        int nextLoop = 1;

        std::unique_ptr<ma_sound> music;
        bool musicPaused = false;

        // Arquivos que falharam (para avisar so uma vez).
        std::unordered_set<std::string> failed;

        void Warn(const std::string& path, const char* what)
        {
            if (failed.insert(path).second)
            {
                std::cerr << "Audio: " << what << ": " << path << "\n";
            }
        }

        bool EnsurePreloaded(const std::string& path)
        {
            if (preloaded.find(path) != preloaded.end())
            {
                return true;
            }

            if (failed.count(path) > 0)
            {
                return false;
            }

            const std::string resolved = FileSystem::ResolvePath(path);

            auto sound = std::make_unique<ma_sound>();

            if (ma_sound_init_from_file(
                    &engine, resolved.c_str(), MA_SOUND_FLAG_DECODE,
                    nullptr, nullptr, sound.get()) != MA_SUCCESS)
            {
#ifdef VERTEX_HAS_OGG
                Warn(path, "nao foi possivel carregar o som (existe? e WAV/MP3/FLAC/OGG?)");
#else
                Warn(path, "nao foi possivel carregar o som (existe? e WAV/MP3/FLAC? OGG precisa do stb_vorbis.c)");
#endif
                return false;
            }

            preloaded.emplace(path, std::move(sound));

            return true;
        }

        ma_sound* Start(const std::string& path, float volume, float pitch, bool spatial)
        {
            if (!engineReady || !EnsurePreloaded(path))
            {
                return nullptr;
            }

            if (active.size() >= MaxActiveSounds)
            {
                return nullptr;
            }

            const std::string resolved = FileSystem::ResolvePath(path);

            ma_uint32 flags = MA_SOUND_FLAG_DECODE;

            if (!spatial)
            {
                flags |= MA_SOUND_FLAG_NO_SPATIALIZATION;
            }

            auto sound = std::make_unique<ma_sound>();

            // Como o arquivo ja esta em cache, isto nao le o disco de novo.
            if (ma_sound_init_from_file(
                    &engine, resolved.c_str(), flags,
                    Effects(), nullptr, sound.get()) != MA_SUCCESS)
            {
                return nullptr;
            }

            ma_sound_set_volume(sound.get(), std::max(volume, 0.0f));
            ma_sound_set_pitch(sound.get(), std::clamp(pitch, 0.1f, 4.0f));

            ma_sound* result = sound.get();
            active.push_back(std::move(sound));

            return result;
        }
    };

    AudioSystem::AudioSystem()
        : impl(std::make_unique<Impl>())
    {
    }

    AudioSystem::~AudioSystem()
    {
        Shutdown();
    }

    bool AudioSystem::Initialize()
    {
        if (impl->engineReady)
        {
            return true;
        }

        ma_engine_config config = ma_engine_config_init();

        if (ma_engine_init(&config, &impl->engine) == MA_SUCCESS)
        {
            impl->engineReady = true;
        }
        else
        {
            // Sem placa/saida de som: usa o dispositivo "nulo" para o
            // jogo rodar igual, so que em silencio.
            const ma_backend backends[] = { ma_backend_null };

            if (ma_context_init(backends, 1, nullptr, &impl->nullContext) == MA_SUCCESS)
            {
                impl->nullContextReady = true;

                config.pContext = &impl->nullContext;

                if (ma_engine_init(&config, &impl->engine) == MA_SUCCESS)
                {
                    impl->engineReady = true;
                }
            }
        }

        if (!impl->engineReady)
        {
            std::cerr << "Audio: nao foi possivel iniciar. O jogo segue sem som.\n";

            if (impl->nullContextReady)
            {
                ma_context_uninit(&impl->nullContext);
                impl->nullContextReady = false;
            }

            return false;
        }

        if (ma_sound_group_init(&impl->engine, 0, nullptr, &impl->effectsGroup) == MA_SUCCESS)
        {
            if (ma_sound_group_init(&impl->engine, 0, nullptr, &impl->musicGroup) == MA_SUCCESS)
            {
                impl->groupsReady = true;
                ma_sound_group_set_volume(&impl->effectsGroup, impl->effectsVolume);
                ma_sound_group_set_volume(&impl->musicGroup, impl->musicGroupVolume);
            }
            else
            {
                ma_sound_group_uninit(&impl->effectsGroup);
            }
        }

        ma_device* device = ma_engine_get_device(&impl->engine);

        impl->hasDevice =
            device && device->pContext && device->pContext->backend != ma_backend_null;

        if (impl->hasDevice)
        {
            std::cout << "Audio inicializado: " << ma_get_backend_name(device->pContext->backend)
                      << ", " << ma_engine_get_sample_rate(&impl->engine) << " Hz\n";
        }
        else
        {
            std::cout << "Audio: nenhuma saida de som encontrada (modo silencioso).\n";
        }

        return true;
    }

    void AudioSystem::Shutdown()
    {
        if (!impl->engineReady)
        {
            return;
        }

        // Os sons precisam ser liberados ANTES do engine.
        StopMusic();

        for (auto& sound : impl->active)
        {
            ma_sound_uninit(sound.get());
        }

        impl->active.clear();

        for (auto& loop : impl->loops)
        {
            ma_sound_uninit(loop.second.get());
        }

        impl->loops.clear();

        for (auto& entry : impl->preloaded)
        {
            ma_sound_uninit(entry.second.get());
        }

        impl->preloaded.clear();

        if (impl->groupsReady)
        {
            ma_sound_group_uninit(&impl->effectsGroup);
            ma_sound_group_uninit(&impl->musicGroup);
            impl->groupsReady = false;
        }

        ma_engine_uninit(&impl->engine);
        impl->engineReady = false;

        if (impl->nullContextReady)
        {
            ma_context_uninit(&impl->nullContext);
            impl->nullContextReady = false;
        }

        impl->hasDevice = false;
    }

    void AudioSystem::Update()
    {
        if (!impl->engineReady)
        {
            return;
        }

        auto& active = impl->active;

        for (size_t i = 0; i < active.size();)
        {
            if (ma_sound_at_end(active[i].get()))
            {
                ma_sound_uninit(active[i].get());

                active[i] = std::move(active.back());
                active.pop_back();
            }
            else
            {
                ++i;
            }
        }
    }

    bool AudioSystem::HasOutputDevice() const
    {
        return impl->hasDevice;
    }

    bool AudioSystem::Play(const std::string& path, float volume, float pitch)
    {
        ma_sound* sound = impl->Start(path, volume, pitch, false);

        if (!sound)
        {
            return false;
        }

        ma_sound_start(sound);

        return true;
    }

    bool AudioSystem::PlayAt(const std::string& path, const Vector3& position, float volume, float pitch)
    {
        ma_sound* sound = impl->Start(path, volume, pitch, true);

        if (!sound)
        {
            return false;
        }

        ma_sound_set_position(sound, position.x, position.y, position.z);

        // Ate 3 unidades de distancia toca no volume cheio;
        // depois vai diminuindo.
        ma_sound_set_min_distance(sound, 3.0f);
        ma_sound_set_max_distance(sound, 80.0f);

        ma_sound_start(sound);

        return true;
    }

    int AudioSystem::PlayLoop(const std::string& path, float volume, float pitch)
    {
        if (!impl->engineReady || !impl->EnsurePreloaded(path) || impl->loops.size() >= 32)
        {
            return 0;
        }

        auto sound = std::make_unique<ma_sound>();

        if (ma_sound_init_from_file(&impl->engine, FileSystem::ResolvePath(path).c_str(), MA_SOUND_FLAG_DECODE | MA_SOUND_FLAG_NO_SPATIALIZATION,
                                    impl->Effects(), nullptr, sound.get()) != MA_SUCCESS)
        {
            return 0;
        }

        ma_sound_set_looping(sound.get(), MA_TRUE);
        ma_sound_set_volume(sound.get(), std::max(volume, 0.0f));
        ma_sound_set_pitch(sound.get(), std::clamp(pitch, 0.1f, 4.0f));
        ma_sound_start(sound.get());

        const int id = impl->nextLoop++;
        impl->loops[id] = std::move(sound);
        return id;
    }

    void AudioSystem::SetLoopPitch(int id, float pitch)
    {
        const auto it = impl->loops.find(id);
        if (it != impl->loops.end()) ma_sound_set_pitch(it->second.get(), std::clamp(pitch, 0.1f, 4.0f));
    }

    void AudioSystem::SetLoopVolume(int id, float volume)
    {
        const auto it = impl->loops.find(id);
        if (it != impl->loops.end()) ma_sound_set_volume(it->second.get(), std::max(volume, 0.0f));
    }

    void AudioSystem::StopLoop(int id)
    {
        const auto it = impl->loops.find(id);
        if (it == impl->loops.end()) return;
        ma_sound_uninit(it->second.get());
        impl->loops.erase(it);
    }

    size_t AudioSystem::GetLoopCount() const
    {
        return impl->loops.size();
    }

    bool AudioSystem::Preload(const std::string& path)
    {
        return impl->engineReady && impl->EnsurePreloaded(path);
    }

    void AudioSystem::StopAllSounds()
    {
        if (!impl->engineReady)
        {
            return;
        }

        for (auto& sound : impl->active)
        {
            ma_sound_uninit(sound.get());
        }

        impl->active.clear();
    }

    size_t AudioSystem::GetActiveSoundCount() const
    {
        return impl->active.size();
    }

    bool AudioSystem::PlayMusic(const std::string& path, float volume, bool loop)
    {
        if (!impl->engineReady)
        {
            return false;
        }

        StopMusic();

        const std::string resolved = FileSystem::ResolvePath(path);

        auto music = std::make_unique<ma_sound>();

        // STREAM: le o arquivo aos poucos em vez de carregar tudo.
        if (ma_sound_init_from_file(
                &impl->engine, resolved.c_str(),
                MA_SOUND_FLAG_STREAM | MA_SOUND_FLAG_NO_SPATIALIZATION,
                impl->MusicGroup(), nullptr, music.get()) != MA_SUCCESS)
        {
            impl->Warn(path, "nao foi possivel abrir a musica");
            return false;
        }

        ma_sound_set_looping(music.get(), loop ? MA_TRUE : MA_FALSE);
        ma_sound_set_volume(music.get(), std::max(volume, 0.0f));
        ma_sound_start(music.get());

        impl->music = std::move(music);
        impl->musicPaused = false;

        return true;
    }

    void AudioSystem::StopMusic()
    {
        if (impl->music)
        {
            ma_sound_uninit(impl->music.get());
            impl->music.reset();
        }

        impl->musicPaused = false;
    }

    void AudioSystem::SetMusicPaused(bool paused)
    {
        if (!impl->music || paused == impl->musicPaused)
        {
            return;
        }

        if (paused)
        {
            ma_sound_stop(impl->music.get()); // para, mas guarda a posicao
        }
        else
        {
            ma_sound_start(impl->music.get());
        }

        impl->musicPaused = paused;
    }

    void AudioSystem::SetMusicVolume(float volume)
    {
        if (impl->music)
        {
            ma_sound_set_volume(impl->music.get(), std::max(volume, 0.0f));
        }
    }

    bool AudioSystem::IsMusicPlaying() const
    {
        return impl->music && !impl->musicPaused && ma_sound_is_playing(impl->music.get());
    }

    void AudioSystem::SetMasterVolume(float volume)
    {
        impl->masterVolume = std::max(volume, 0.0f);

        if (impl->engineReady)
        {
            ma_engine_set_volume(&impl->engine, impl->masterVolume);
        }
    }

    float AudioSystem::GetMasterVolume() const
    {
        return impl->masterVolume;
    }

    void AudioSystem::SetListener(const Vector3& position, const Vector3& forward, const Vector3& up)
    {
        if (!impl->engineReady)
        {
            return;
        }

        ma_engine_listener_set_position(&impl->engine, 0, position.x, position.y, position.z);
        ma_engine_listener_set_direction(&impl->engine, 0, forward.x, forward.y, forward.z);
        ma_engine_listener_set_world_up(&impl->engine, 0, up.x, up.y, up.z);
    }

    void AudioSystem::SetEffectsVolume(float volume)
    {
        impl->effectsVolume = std::clamp(volume, 0.0f, 2.0f);

        if (impl->groupsReady)
        {
            ma_sound_group_set_volume(&impl->effectsGroup, impl->effectsVolume);
        }
    }

    float AudioSystem::GetEffectsVolume() const
    {
        return impl->effectsVolume;
    }

    void AudioSystem::SetMusicChannelVolume(float volume)
    {
        impl->musicGroupVolume = std::clamp(volume, 0.0f, 2.0f);

        if (impl->groupsReady)
        {
            ma_sound_group_set_volume(&impl->musicGroup, impl->musicGroupVolume);
        }
    }

    float AudioSystem::GetMusicChannelVolume() const
    {
        return impl->musicGroupVolume;
    }

    bool AudioSystem::SupportsOgg()
    {
#ifdef VERTEX_HAS_OGG
        return true;
#else
        return false;
#endif
    }
}
