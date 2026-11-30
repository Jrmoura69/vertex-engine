#pragma once

#include <SDL3/SDL.h>

#include <string>

namespace Vertex
{
    /*
        Ligacao com a biblioteca Dear ImGui: janelas de ferramentas para
        depurar o jogo (inspecionar objetos, mexer em valores ao vivo).

        O Engine cuida de tudo; para criar a SUA janela de depuracao,
        escreva codigo ImGui entre BeginFrame() e EndFrame() — veja
        Engine::DrawDebugPanels() como exemplo:

            #include <imgui.h>

            ImGui::Begin("Meu painel");
            ImGui::SliderFloat("Velocidade", &velocidade, 0.0f, 20.0f);
            if (ImGui::Button("Reiniciar")) { ... }
            ImGui::End();

        Nao use ImGui para a interface do jogo em si (placar, menus do
        jogador): para isso existe o UIRenderer. ImGui e para ferramentas.

        DOCKING: as janelas podem ser arrastadas pela barra de titulo e
        encaixadas nas bordas da tela ou umas nas outras (abas). O centro
        fica livre, mostrando o jogo. O arranjo e salvo em
        imgui_layout.ini, na pasta do executavel.
    */
    class DebugUI
    {
    public:
        DebugUI();
        ~DebugUI();

        DebugUI(const DebugUI&) = delete;
        DebugUI& operator=(const DebugUI&) = delete;

        // Usa o backend da RHI que estiver aberto: OpenGL (precisa do contexto)
        // ou Vulkan (o contexto e ignorado; o imgui_impl_vulkan desenha na tela).
        bool Initialize(SDL_Window* window, SDL_GLContext context);
        void Shutdown();

        bool IsInitialized() const;

        // Antes de Initialize: onde salvar o arranjo das janelas
        // (padrao: imgui_layout.ini na pasta do executavel).
        void SetLayoutFile(const std::string& path);

        // true (padrao): BeginFrame cria o espaco de encaixe na tela toda.
        // O editor desliga e cria o seu (abaixo da barra de menus).
        void SetAutoDockSpace(bool enabled);

        void SetVisible(bool visible);
        bool IsVisible() const;

        // Repasse cada evento do SDL (o ImGui precisa saber do mouse/teclado).
        void ProcessEvent(const SDL_Event& event);

        // true quando o mouse/teclado esta sendo usado por uma janela do
        // ImGui: nesse caso o jogo deve ignorar aquele clique/tecla.
        bool WantsMouse() const;
        bool WantsKeyboard() const;

        void BeginFrame();
        void EndFrame(); // desenha as janelas

    private:
        bool initialized;
        bool visible;
        bool frameStarted;

        // O ImGui guarda so o ponteiro: o texto precisa viver aqui.
        std::string layoutFile;
        bool autoDockSpace;
        bool vulkan = false;
    };
}
