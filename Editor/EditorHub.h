#pragma once

// Tela inicial (Hub) da Vertex: projetos recentes, novo projeto a partir de
// um modelo e abrir pasta. Ocupa a janela inteira; o editor so aparece
// depois que um projeto esta aberto.

#include "EditorTheme.h"
#include <string>
#include <vector>

namespace VertexEditor
{
    struct ProjectTemplate
    {
        const char* name;
        const char* description;
        Theme::Icon icon;
        std::vector<const char*> scenes;   // cenas da engine (Assets/Scenes/...)
        const char* startScene;            // "" = Scenes/main.vscene
    };

    const std::vector<ProjectTemplate>& ProjectTemplates();

    // "agora", "há 5 min", "há 3 h", "ontem", "há 4 dias", "12/03/2026".
    std::string HubRelativeTime(long long secondsAgo, long long unixTime);
}
