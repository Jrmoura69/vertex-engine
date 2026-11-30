#pragma once

#include "Core/GameManifest.h"

#include <string>
#include <vector>

namespace VertexEditor
{
    /*
        Um projeto = a pasta de UM jogo, separada da engine:

            MeuJogo/
              Projeto.vproject     nome do jogo e cena inicial (JSON)
              Assets/              modelos, texturas, sons
                Models/  Textures/  Sounds/
              Scenes/              cenas (.vscene)
              Prefabs/             prefabs (.vprefab)

        Os caminhos dentro das cenas sao relativos a pasta do projeto
        ("Assets/Models/casa.glb"), entao a pasta pode ser copiada ou
        movida para outro PC sem quebrar nada.
    */
    struct EditorProject
    {
        static constexpr const char* FileName = "Projeto.vproject";

        std::string root;          // pasta (caminho absoluto, com '/')
        std::string name;
        std::string startScene;    // relativo a root, ex.: "Scenes/main.vscene"
        int fileVersion = 0;       // formato do Projeto.vproject ao abrir (0 = projeto novo)
        std::string savedBy;       // versao da engine que gravou por ultimo
        bool newerFormat = false;  // gravado por uma engine mais nova

        // Nome, versao, resolucao, tela cheia, icone do jogo exportado.
        Vertex::GameManifest game;

        bool IsOpen() const { return !root.empty(); }

        std::string FilePath() const;

        // "Scenes/a.vscene" -> "/.../MeuJogo/Scenes/a.vscene"
        std::string ToAbsolute(const std::string& path) const;

        // Caminho dentro do projeto -> relativo com '/'.
        // Fora do projeto: devolve o caminho absoluto.
        std::string ToRelative(const std::string& path) const;

        bool Save(std::string& error) const;

        // Cria a pasta 'parentFolder/name' com a estrutura acima e uma
        // cena inicial (chao, cubo, camera e sol).
        static bool Create(const std::string& parentFolder, const std::string& name, EditorProject& out, std::string& error);

        // Abre uma pasta. Sem Projeto.vproject, cria um (a pasta vira
        // projeto; a cena inicial e a primeira .vscene encontrada).
        static bool Open(const std::string& folder, EditorProject& out, std::string& error);

        // Nome valido para pasta (sem / \ : * ? " < > |).
        static bool IsValidName(const std::string& name);
    };

    /*
        Preferencias do editor (nao do jogo): projetos recentes, grade,
        encaixe, velocidade da camera. Ficam na pasta de preferencias do
        usuario (no Windows: %APPDATA%/Vertex/Editor/editor.json).
    */
    struct EditorSettings
    {
        std::vector<std::string> recentProjects;
        float cameraSpeed = 8.0f;
        bool showGrid = true;
        bool snap = false;
        float snapMove = 0.5f;
        float snapRotate = 15.0f;
        float snapScale = 0.1f;

        // Visual do editor (Editar > Preferencias).
        float uiScale = 1.0f;
        std::string touchMode = "auto";   // modo toque: "auto" (liga ao tocar na tela; no celular sempre), "on", "off"
        std::string theme = "Vertex Escuro";                       // paleta pronta usada como base
        std::vector<std::pair<std::string, std::string>> paletteOverrides; // papel -> "#RRGGBB" mudados pelo usuario
        bool assetGrid = true;
        float assetThumbSize = 72.0f;
        int assetFilter = 0;          // Navegador de Conteudo: tipo mostrado (0 = todos)

        // Atalhos trocados pelo usuario (id do comando -> "Ctrl+S"; "" = sem atalho).
        std::vector<std::pair<std::string, std::string>> shortcuts;

        // Janela e paineis (reabre como estava).
        int windowX = -1, windowY = -1, windowWidth = 0, windowHeight = 0;
        bool windowMaximized = false;
        std::vector<std::pair<std::string, bool>> panels;   // painel -> aberto
        bool wireframe = false;       // viewport em arame
        float autosaveMinutes = 3.0f; // salvamento automatico (0 = desligado)
        std::string graphics = "auto"; // backend grafico: "auto" (Vulkan se der), "vulkan", "opengl" ou "gles"; vale ao reabrir
        std::string lastLayout;       // ultimo arranjo salvo/aberto pelo nome

        static constexpr size_t MaxRecent = 10;

        // Coloca no topo da lista (sem repetir).
        void AddRecent(const std::string& projectRoot);
        void RemoveRecent(const std::string& projectRoot);

        bool Load(const std::string& path);
        bool Save(const std::string& path) const;
    };
}
