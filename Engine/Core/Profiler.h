#pragma once

/*
    Perfilador: quanto tempo cada parte da engine gasta por frame.

        void Scene::Update(float dt)
        {
            VERTEX_PROFILE("Física");
            physics.Step(...);
        }

    So mede quando ligado (o painel Perfilador do editor liga); desligado,
    cada marca custa um "if". Quem desenha a janela chama BeginFrame() no
    comeco e EndFrame() no fim de cada frame.
*/

#include <array>
#include <chrono>
#include <cstddef>
#include <string>
#include <vector>

namespace Vertex
{
    class Profiler
    {
    public:
        static constexpr size_t HistorySize = 240;   // ~4 s a 60 FPS

        struct Section
        {
            std::string name;
            double current = 0.0;                    // ms acumulados no frame atual
            float last = 0.0f;                       // ms do ultimo frame fechado
            float average = 0.0f;                    // media dos ultimos frames
            float peak = 0.0f;                       // maior valor desde Limpar
            int calls = 0;                           // vezes no ultimo frame
            int callsNow = 0;
            std::array<float, HistorySize> history{};
        };

        static Profiler& Get();

        void SetEnabled(bool enabled);
        bool IsEnabled() const { return enabled; }

        void BeginFrame();
        void EndFrame();                             // fecha o frame (historico, medias, picos)

        int Register(const char* name);              // devolve o numero da secao (uma vez por nome)
        void Add(int section, double milliseconds);

        const std::vector<Section>& Sections() const { return sections; }
        const std::array<float, HistorySize>& FrameHistory() const { return frames; }
        size_t HistoryCursor() const { return cursor; }   // posicao do proximo valor (o mais antigo)
        float LastFrame() const { return lastFrame; }
        float AverageFrame() const { return averageFrame; }
        float PeakFrame() const { return peakFrame; }
        int FramesMeasured() const { return measured; }

        void ResetPeaks();
        void Clear();

        // Memoria usada pelo programa (MB), 0 se o sistema nao informar.
        static float ProcessMemoryMB();

    private:
        bool enabled = false;
        bool inFrame = false;
        std::vector<Section> sections;
        std::array<float, HistorySize> frames{};
        size_t cursor = 0;
        int measured = 0;
        float lastFrame = 0.0f;
        float averageFrame = 0.0f;
        float peakFrame = 0.0f;
        std::chrono::steady_clock::time_point frameStart;
    };

    // Mede do construtor ao destrutor.
    class ProfileScope
    {
    public:
        explicit ProfileScope(int section)
            : section(section), active(Profiler::Get().IsEnabled())
        {
            if (active) start = std::chrono::steady_clock::now();
        }

        ~ProfileScope()
        {
            if (active)
            {
                const auto end = std::chrono::steady_clock::now();
                Profiler::Get().Add(section, std::chrono::duration<double, std::milli>(end - start).count());
            }
        }

        ProfileScope(const ProfileScope&) = delete;
        ProfileScope& operator=(const ProfileScope&) = delete;

    private:
        int section;
        bool active;
        std::chrono::steady_clock::time_point start;
    };
}

#define VERTEX_PROFILE_CONCAT2(a, b) a##b
#define VERTEX_PROFILE_CONCAT(a, b) VERTEX_PROFILE_CONCAT2(a, b)
#define VERTEX_PROFILE(name)                                                                                   \
    static const int VERTEX_PROFILE_CONCAT(vertexProfileId_, __LINE__) = ::Vertex::Profiler::Get().Register(name); \
    ::Vertex::ProfileScope VERTEX_PROFILE_CONCAT(vertexProfileScope_, __LINE__)(VERTEX_PROFILE_CONCAT(vertexProfileId_, __LINE__))
