#pragma once

// Visual do editor: cores tiradas da logo da Vertex (fundo azul-noite,
// azul eletrico de destaque, texto prateado) e icones desenhados em vetor
// (nao dependem de fonte de icones nem de imagens).

#include <imgui.h>

#include "Framework/VxIcons.h"
#include "Framework/VxPalette.h"

namespace VertexEditor
{
    namespace Theme
    {
        // Cores do tema atual (Apply muda conforme claro/escuro e destaque).
        // Cores do tema atual (Apply calcula a partir da paleta).
        inline ImU32 Accent = IM_COL32(0, 184, 255, 255);
        inline ImU32 AccentBright = IM_COL32(110, 210, 255, 255);
        inline ImU32 AccentHover = IM_COL32(60, 200, 255, 255);
        inline ImU32 AccentDark = IM_COL32(0, 140, 200, 255);
        inline ImU32 Silver = IM_COL32(205, 214, 226, 255);   // icones e texto forte
        inline ImU32 Muted = IM_COL32(125, 139, 156, 255);
        inline ImU32 PlayGreen = IM_COL32(61, 214, 140, 255);
        inline ImU32 WarningColor = IM_COL32(255, 181, 71, 255);
        inline ImU32 ErrorColor = IM_COL32(255, 92, 108, 255);
        inline ImU32 Hole = IM_COL32(10, 15, 20, 255);        // "furos" dentro dos icones
        inline ImU32 Tile = IM_COL32(26, 35, 48, 255);        // fundo das miniaturas
        inline ImU32 TileHover = IM_COL32(36, 47, 62, 255);
        inline ImU32 Selection = IM_COL32(0, 128, 255, 128);  // linha escolhida (hierarquia, Assets)
        inline ImU32 SelectionHover = IM_COL32(0, 128, 255, 66);
        inline ImU32 Background = IM_COL32(10, 15, 20, 255);
        inline ImU32 Panel = IM_COL32(17, 24, 33, 255);
        inline ImU32 PanelAlt = IM_COL32(26, 35, 48, 255);
        inline ImU32 Border = IM_COL32(36, 48, 65, 255);
        inline ImU32 TextColor = IM_COL32(229, 237, 245, 255);

        // Preferencias do visual (Editar > Preferencias).
        struct Options
        {
            float scale = 1.0f;          // tamanho da interface (0,75 a 4)
            bool touch = false;          // modo toque: alvos maiores para o dedo
            VxPalette palette = VxPalette::Default();
        };

        // Aplica a paleta, espacamentos e a fonte em negrito. Chamar depois de
        // iniciar o ImGui (e de novo quando as preferencias mudam).
        void Apply(const Options& options = Options());
        const Options& GetOptions();
        const VxPalette& Palette();
        ImU32 Color(const VxColor& color, float alphaScale = 1.0f);

        // Fonte em negrito (titulos); nullptr se o arquivo nao existir.
        ImFont* Bold();

        // Icones vetoriais: a lista fica em Framework/VxIcons.h (sem ImGui).
        using Icon = VertexEditor::VxIcon;

        // Desenha o icone num quadrado de lado `size` a partir de `min`.
        void DrawIcon(ImDrawList* draw, Icon icon, ImVec2 min, float size, ImU32 color);

        // Icone do tamanho da linha de texto, no cursor (como um Text()).
        void IconText(Icon icon, ImU32 color);

        // Botao com icone e texto (label pode ser "" para so o icone; use
        // "##id" para diferenciar). active = aceso (ferramenta escolhida).
        bool IconButton(Icon icon, const char* label, bool active = false, ImU32 iconColor = 0);

        // Botao principal (azul cheio), ex.: "Criar projeto". Sempre em par.
        void PushPrimary();
        void PopPrimary();

        // DragFloat3 com faixas vermelha / verde / azul (X, Y, Z) em cada campo.
        bool DragVec3(const char* label, float v[3], float speed = 1.0f, float min = 0.0f, float max = 0.0f,
                      const char* format = "%.3f", ImGuiSliderFlags flags = 0);

        // Icone na aba (ou na barra de titulo) da janela atual. Chamar logo
        // depois do Begin(), antes de testar o retorno. O titulo da janela
        // deve comecar com IconGap().
        void WindowIcon(Icon icon, ImU32 color);

        // Campo de busca com lupa; devolve true se o texto mudou.
        bool SearchField(const char* id, char* buffer, size_t size, const char* hint, float width);

        // Busca sem diferenciar maiusculas (e sem acentos comuns).
        bool Matches(const char* text, const char* filter);

        // CollapsingHeader com icone e titulo em negrito.
        bool SectionHeader(Icon icon, const char* label, ImGuiTreeNodeFlags flags = 0);

        // Espacos para abrir lugar para um icone antes de um texto de TreeNode.
        const char* IconGap();

        // Desenha o icone de um TreeNode chamado com IconGap() no comeco do
        // texto. `cursor` = GetCursorScreenPos() antes do TreeNode.
        void TreeNodeIcon(ImVec2 cursor, Icon icon, ImU32 color, bool framed = false);
    }
}
