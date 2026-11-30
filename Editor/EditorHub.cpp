// Tela inicial (Hub): ocupa a janela inteira, sem o editor por tras.
//
//   +-----------+--------------------------------------------+
//   |  VERTEX   |  Projetos                 [busca] [+ Novo] |
//   |           |  ----------------------------------------- |
//   | Projetos  |  [icone] Nome do jogo          há 2 h    x |
//   | Novo      |          /caminho/do/projeto               |
//   | Abrir...  |  ...                                       |
//   |           |                                            |
//   | < Editor  |                                            |
//   +-----------+--------------------------------------------+

#include "EditorApp.h"
#include "EditorHub.h"
#include "EditorPaths.h"
#include "Core/FileSystem.h"
#include <imgui.h>
#include <algorithm>
#include <cctype>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <filesystem>

#ifndef VERTEX_VERSION
#define VERTEX_VERSION "dev"
#endif

namespace fs = std::filesystem;

namespace VertexEditor
{
    const std::vector<ProjectTemplate>& ProjectTemplates()
    {
        static const std::vector<ProjectTemplate> templates = {
            { "Vazio", "Chão, cubo, câmera e sol. Para começar do zero.", Theme::Icon::Cube, {}, "" },
            { "Plataforma 3D", "Menu, fase com moedas, inimigo, pausa, opções e fim de jogo.", Theme::Icon::Gamepad,
              { "Assets/Scenes/menu.vscene", "Assets/Scenes/plataforma.vscene" }, "Assets/Scenes/menu.vscene" },
            { "Carro e terreno", "Terreno com morros, carro para dirigir, portão, pêndulo e mola.", Theme::Icon::Car,
              { "Assets/Scenes/mundo.vscene" }, "Assets/Scenes/mundo.vscene" },
            { "Personagem", "Boneco animado que anda, pula, sobe escada e rampa.", Theme::Icon::Animation,
              { "Assets/Scenes/personagem.vscene" }, "Assets/Scenes/personagem.vscene" },
            { "Corrida realista", "Pista de 1,5 km entre morros, lago e floresta; 3 voltas contra 2 rivais com IA.", Theme::Icon::Star,
              { "Assets/Scenes/corrida.vscene" }, "Assets/Scenes/corrida.vscene" },
            { "Mundo aberto", "Terreno pintado com 8 camadas, floresta, grama e lago. Para começar um cenário grande.", Theme::Icon::Terrain,
              { "Assets/Scenes/natureza.vscene" }, "Assets/Scenes/natureza.vscene" },
            { "Física", "Rampa, bolas e pilhas de caixotes para derrubar. Corpos, colisores e juntas.", Theme::Icon::Body,
              { "Assets/Scenes/arena.vscene" }, "Assets/Scenes/arena.vscene" },
            { "Materiais e luz", "Vitrine de materiais (metal, vidro, neon), luzes, sombras, céu e pós-processamento.", Theme::Icon::Light,
              { "Assets/Scenes/visual.vscene" }, "Assets/Scenes/visual.vscene" },
        };
        return templates;
    }

    std::string HubRelativeTime(long long secondsAgo, long long unixTime)
    {
        if (secondsAgo < 60) return "agora";
        if (secondsAgo < 3600) return "há " + std::to_string(secondsAgo / 60) + " min";
        if (secondsAgo < 86400) return "há " + std::to_string(secondsAgo / 3600) + " h";
        if (secondsAgo < 2 * 86400) return "ontem";
        if (secondsAgo < 30 * 86400) return "há " + std::to_string(secondsAgo / 86400) + " dias";

        const std::time_t t = static_cast<std::time_t>(unixTime);
        std::tm local{};
#ifdef _WIN32
        localtime_s(&local, &t);
#else
        localtime_r(&t, &local);
#endif
        char text[32];
        std::strftime(text, sizeof(text), "%d/%m/%Y", &local);
        return text;
    }

    namespace
    {
        // Corta um texto com "..." para caber na largura.
        std::string Ellipsize(const std::string& text, float width)
        {
            if (ImGui::CalcTextSize(text.c_str()).x <= width)
            {
                return text;
            }

            std::string cut = text;

            while (!cut.empty() && ImGui::CalcTextSize((cut + "...").c_str()).x > width)
            {
                cut.pop_back();
                while (!cut.empty() && (static_cast<unsigned char>(cut.back()) & 0xC0) == 0x80) cut.pop_back();
                if (!cut.empty() && (static_cast<unsigned char>(cut.back()) & 0xC0) == 0xC0) cut.pop_back();
            }

            return cut + "...";
        }

        ImU32 WithAlpha(ImU32 color, float alpha)
        {
            const ImU32 a = static_cast<ImU32>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f);
            return (color & ~IM_COL32_A_MASK) | (a << IM_COL32_A_SHIFT);
        }

        void BoldText(ImDrawList* draw, ImVec2 pos, ImU32 color, const char* text, float sizeScale = 1.0f)
        {
            ImFont* bold = Theme::Bold();
            const float size = ImGui::GetStyle().FontSizeBase * sizeScale;
            draw->AddText(bold ? bold : ImGui::GetFont(), size, pos, color, text);
        }

        float BoldWidth(const char* text, float sizeScale = 1.0f)
        {
            ImFont* bold = Theme::Bold();
            ImFont* font = bold ? bold : ImGui::GetFont();
            return font->CalcTextSizeA(ImGui::GetStyle().FontSizeBase * sizeScale, FLT_MAX, 0.0f, text).x;
        }

        // Item da barra lateral (icone + texto), cheio quando escolhido.
        bool SidebarItem(const char* id, Theme::Icon icon, const char* label, bool active, float width, float scale)
        {
            ImDrawList* draw = ImGui::GetWindowDrawList();
            const float height = 38.0f * scale;
            const ImVec2 min = ImGui::GetCursorScreenPos();
            const ImVec2 max(min.x + width, min.y + height);
            const bool clicked = ImGui::InvisibleButton(id, ImVec2(width, height));
            const bool hovered = ImGui::IsItemHovered();

            if (active)
            {
                draw->AddRectFilled(min, max, WithAlpha(Theme::Accent, 0.16f), 7.0f * scale);
                draw->AddRectFilled(ImVec2(min.x, min.y + 8.0f * scale), ImVec2(min.x + 3.0f * scale, max.y - 8.0f * scale), Theme::Accent, 2.0f);
            }
            else if (hovered)
            {
                draw->AddRectFilled(min, max, Theme::TileHover, 7.0f * scale);
            }

            const float iconSize = 18.0f * scale;
            Theme::DrawIcon(draw, icon, ImVec2(min.x + 14.0f * scale, min.y + (height - iconSize) * 0.5f), iconSize,
                            active ? Theme::AccentBright : (hovered ? Theme::Silver : Theme::Muted));
            const ImU32 textColor = active ? Theme::TextColor : (hovered ? Theme::TextColor : Theme::Silver);
            draw->AddText(ImVec2(min.x + 44.0f * scale, min.y + (height - ImGui::GetTextLineHeight()) * 0.5f), textColor, label);
            return clicked;
        }

        // Botao desenhado (primario = azul cheio).
        bool HubButton(const char* id, Theme::Icon icon, const char* label, bool primary, float scale, float width = 0.0f)
        {
            ImDrawList* draw = ImGui::GetWindowDrawList();
            const float iconSize = 16.0f * scale;
            const float height = 36.0f * scale;
            const float textWidth = ImGui::CalcTextSize(label).x;
            const float w = width > 0.0f ? width : textWidth + iconSize + 40.0f * scale;
            const ImVec2 min = ImGui::GetCursorScreenPos();
            const ImVec2 max(min.x + w, min.y + height);
            const bool clicked = ImGui::InvisibleButton(id, ImVec2(w, height));
            const bool hovered = ImGui::IsItemHovered();
            const bool held = ImGui::IsItemActive();

            if (primary)
            {
                draw->AddRectFilled(min, max, held ? Theme::AccentDark : (hovered ? Theme::AccentHover : Theme::Accent), 7.0f * scale);
            }
            else
            {
                draw->AddRectFilled(min, max, hovered ? Theme::TileHover : Theme::Tile, 7.0f * scale);
                draw->AddRect(min, max, hovered ? Theme::Muted : Theme::Border, 7.0f * scale);
            }

            const float contentWidth = iconSize + 8.0f * scale + textWidth;
            const float x = min.x + (w - contentWidth) * 0.5f;
            const ImU32 color = primary ? IM_COL32(255, 255, 255, 255) : Theme::TextColor;
            Theme::DrawIcon(draw, icon, ImVec2(x, min.y + (height - iconSize) * 0.5f), iconSize, primary ? color : Theme::AccentBright);
            draw->AddText(ImVec2(x + iconSize + 8.0f * scale, min.y + (height - ImGui::GetTextLineHeight()) * 0.5f), color, label);
            return clicked;
        }

        // Fundo: gradiente escuro, brilho azul num canto e grade bem leve.
        void DrawBackdrop(ImDrawList* draw, ImVec2 min, ImVec2 max, float scale)
        {
            draw->AddRectFilledMultiColor(min, max, IM_COL32(12, 18, 26, 255), IM_COL32(9, 13, 19, 255), IM_COL32(7, 10, 15, 255),
                                          IM_COL32(11, 16, 23, 255));

            const ImVec2 glow(max.x - 120.0f * scale, min.y + 40.0f * scale);
            for (int i = 12; i >= 1; --i)
            {
                draw->AddCircleFilled(glow, 46.0f * scale * static_cast<float>(i), WithAlpha(Theme::Accent, 0.010f), 48);
            }

            const float step = 48.0f * scale;
            const ImU32 line = IM_COL32(255, 255, 255, 6);
            for (float x = min.x; x < max.x; x += step) draw->AddLine(ImVec2(x, min.y), ImVec2(x, max.y), line);
            for (float y = min.y; y < max.y; y += step) draw->AddLine(ImVec2(min.x, y), ImVec2(max.x, y), line);
        }
    }

    void EditorApp::DrawProjectHub()
    {
        if (!hubVisible)
        {
            return;
        }

        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        const float scale = Theme::GetOptions().scale;
        const ImGuiStyle& style = ImGui::GetStyle();

        // Janela comum que cobre tudo e fica por baixo das outras (os dialogos
        // de caminho e o "salvar alteracoes" abrem por cima dela).
        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                                       ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking |
                                       ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoBackground;
        const bool open = ImGui::Begin("Vertex Hub###ProjectHub", nullptr, flags);
        ImGui::PopStyleVar(3);

        if (!open)
        {
            ImGui::End();
            return;
        }

        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec2 winMin = ImGui::GetWindowPos();
        const ImVec2 winMax(winMin.x + ImGui::GetWindowWidth(), winMin.y + ImGui::GetWindowHeight());
        const float pad = 18.0f * scale;

        // Tela estreita (celular em pe): sem barra lateral; abas no topo e
        // tudo numa coluna que rola com o dedo.
        const bool narrow = ImGui::GetWindowWidth() / scale < 760.0f;
        const float scrollY = narrow ? ImGui::GetScrollY() : 0.0f;
        const float top = winMin.y - scrollY;
        const float sidebarWidth = narrow ? 0.0f : 252.0f * scale;

        DrawBackdrop(draw, ImVec2(winMin.x + sidebarWidth, winMin.y), winMax, scale);

        std::string toOpen;
        bool create = false;
        bool backToEditor = false;
        float narrowTop = 0.0f;   // onde o conteudo comeca (abaixo das abas)

        if (narrow)
        {
            // Topo: logo + nome, e as abas (Projetos | Novo | Aprender).
            const float logoSize = 30.0f * scale;
            const ImVec2 cursor(winMin.x + 14.0f * scale, top + 14.0f * scale);
            if (Texture* logo = assets.LoadTexture(Vertex::FileSystem::ResolvePath("Assets/Branding/vertex_logo.png"), false))
            {
                draw->AddImage(static_cast<ImTextureID>(static_cast<std::uintptr_t>(logo->GetID())), cursor,
                               ImVec2(cursor.x + logoSize, cursor.y + logoSize), ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f));
            }
            const float brandY = cursor.y + (logoSize - style.FontSizeBase * 1.15f) * 0.5f;
            BoldText(draw, ImVec2(cursor.x + logoSize + 10.0f * scale, brandY), Theme::TextColor, "VERTEX", 1.15f);
            BoldText(draw, ImVec2(cursor.x + logoSize + 10.0f * scale + BoldWidth("VERTEX ", 1.15f), brandY), Theme::Accent, "ENGINE", 1.15f);

            float tabY = cursor.y + logoSize + 14.0f * scale;
            const float tabGap = 6.0f * scale;
            const float tabWidth = std::floor((winMax.x - winMin.x - 28.0f * scale - 2.0f * tabGap) / 3.0f);
            struct Tab { const char* id; Theme::Icon icon; const char* label; int page; };
            const Tab tabs[] = { { "##abaProjetos", Theme::Icon::Project, "Projetos", 0 }, { "##abaNovo", Theme::Icon::Plus, "Novo", 1 },
                                 { "##abaAprender", Theme::Icon::Info, "Aprender", 2 } };
            for (int i = 0; i < 3; ++i)
            {
                ImGui::SetCursorScreenPos(ImVec2(winMin.x + 14.0f * scale + i * (tabWidth + tabGap), tabY));
                if (HubButton(tabs[i].id, tabs[i].icon, tabs[i].label, hubPage == tabs[i].page, scale, tabWidth)) hubPage = tabs[i].page;
            }
            tabY += 36.0f * scale + 10.0f * scale;

            if (project.IsOpen())
            {
                ImGui::SetCursorScreenPos(ImVec2(winMin.x + 14.0f * scale, tabY));
                if (HubButton("##voltarEditor", Theme::Icon::ArrowLeft, "Voltar ao editor", false, scale, winMax.x - winMin.x - 28.0f * scale)) backToEditor = true;
                tabY += 36.0f * scale + 10.0f * scale;
            }

            draw->AddLine(ImVec2(winMin.x, tabY), ImVec2(winMax.x, tabY), Theme::Border);
            narrowTop = tabY + 8.0f * scale;
        }
        else
        {
        // ================= Barra lateral =================
        draw->AddRectFilled(winMin, ImVec2(winMin.x + sidebarWidth, winMax.y), Theme::Panel);
        draw->AddLine(ImVec2(winMin.x + sidebarWidth, winMin.y), ImVec2(winMin.x + sidebarWidth, winMax.y), Theme::Border);
        }

        if (!narrow)
        {
            const float logoSize = 40.0f * scale;
            ImVec2 cursor(winMin.x + pad, winMin.y + 24.0f * scale);

            if (Texture* logo = assets.LoadTexture(Vertex::FileSystem::ResolvePath("Assets/Branding/vertex_logo.png"), false))
            {
                draw->AddImage(static_cast<ImTextureID>(static_cast<std::uintptr_t>(logo->GetID())), cursor,
                               ImVec2(cursor.x + logoSize, cursor.y + logoSize), ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f));
            }

            const float brandX = cursor.x + logoSize + 12.0f * scale;
            const float brandY = cursor.y + (logoSize - style.FontSizeBase * 1.25f) * 0.5f - 6.0f * scale;
            BoldText(draw, ImVec2(brandX, brandY), Theme::TextColor, "VERTEX", 1.25f);
            BoldText(draw, ImVec2(brandX + BoldWidth("VERTEX ", 1.25f), brandY), Theme::Accent, "ENGINE", 1.25f);
            draw->AddText(ImVec2(brandX, brandY + style.FontSizeBase * 1.35f), Theme::Muted, "Hub de projetos");

            ImGui::SetCursorScreenPos(ImVec2(winMin.x + 12.0f * scale, cursor.y + logoSize + 34.0f * scale));
            const float itemWidth = sidebarWidth - 24.0f * scale;

            const float itemX = winMin.x + 12.0f * scale;
            if (SidebarItem("##navProjetos", Theme::Icon::Project, "Projetos", hubPage == 0, itemWidth, scale)) hubPage = 0;
            ImGui::SetCursorScreenPos(ImVec2(itemX, ImGui::GetCursorScreenPos().y + 2.0f * scale));
            if (SidebarItem("##navNovo", Theme::Icon::Plus, "Novo projeto", hubPage == 1, itemWidth, scale)) hubPage = 1;
            ImGui::SetCursorScreenPos(ImVec2(itemX, ImGui::GetCursorScreenPos().y + 2.0f * scale));
            if (SidebarItem("##navAprender", Theme::Icon::Info, "Aprender", hubPage == 2, itemWidth, scale)) hubPage = 2;

            ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
            ImGui::SetCursorScreenPos(ImVec2(winMin.x + 12.0f * scale, ImGui::GetCursorScreenPos().y));

            if (SidebarItem("##navAbrir", Theme::Icon::FolderOpen, "Abrir pasta...", false, itemWidth, scale))
            {
                ShowFileDialog(DialogKind::OpenProject);
            }

            ImGui::SetItemTooltip("Uma pasta sem Projeto.vproject vira projeto.");

            // Rodape da barra: voltar ao editor e versao.
            const float footerY = winMax.y - 24.0f * scale - ImGui::GetTextLineHeight();

            if (project.IsOpen())
            {
                ImGui::SetCursorScreenPos(ImVec2(winMin.x + 12.0f * scale, footerY - 52.0f * scale));

                if (SidebarItem("##navVoltar", Theme::Icon::ArrowLeft, "Voltar ao editor", false, itemWidth, scale))
                {
                    backToEditor = true;
                }

                ImGui::SetItemTooltip("Volta para \"%s\" (Esc)", project.name.c_str());
            }

            draw->AddLine(ImVec2(winMin.x + pad, footerY - 10.0f * scale), ImVec2(winMin.x + sidebarWidth - pad, footerY - 10.0f * scale), Theme::Border);
            const std::string version = std::string("v") + VERTEX_VERSION + " · Developer Build";
            draw->AddText(ImVec2(winMin.x + pad, footerY), Theme::Muted, version.c_str());
        }

        // ================= Conteudo =================
        const float margin = narrow ? 14.0f * scale : 40.0f * scale;
        const float contentX = winMin.x + sidebarWidth + margin;
        const float contentRight = winMax.x - margin;
        const float contentWidth = contentRight - contentX;
        float y = narrow ? narrowTop + 8.0f * scale : top + 34.0f * scale;

        auto title = [&](const char* text, const std::string& subtitle)
        {
            BoldText(draw, ImVec2(contentX, y), Theme::TextColor, text, narrow ? 1.4f : 1.75f);
            const float sub = style.FontSizeBase * (narrow ? 1.6f : 1.95f);
            draw->AddText(nullptr, 0.0f, ImVec2(contentX, y + sub), Theme::Muted, subtitle.c_str(), nullptr, contentWidth);
            const float lines = std::ceil(ImGui::CalcTextSize(subtitle.c_str(), nullptr, false, contentWidth).y / ImGui::GetTextLineHeight());
            y += sub + ImGui::GetTextLineHeight() * std::max(lines, 1.0f) + (narrow ? 14.0f : 22.0f) * scale;
        };

        if (hubPage == 0)
        {
            // ---------- Projetos ----------
            std::vector<std::string> shown;

            for (const std::string& path : settings.recentProjects)
            {
                if (Theme::Matches(FromPath(ToPath(path).filename()).c_str(), hubSearch) || Theme::Matches(path.c_str(), hubSearch))
                {
                    shown.push_back(path);
                }
            }

            const size_t total = settings.recentProjects.size();
            title("Projetos", total == 0 ? std::string("Seus jogos aparecem aqui.")
                                         : std::to_string(total) + (total == 1 ? " projeto recente" : " projetos recentes"));

            // Acoes no canto: busca, abrir, novo.
            if (narrow)
            {
                // Celular: Abrir e Novo numa linha; a busca embaixo, larga.
                const float half = std::floor((contentWidth - 10.0f * scale) * 0.5f);
                ImGui::SetCursorScreenPos(ImVec2(contentX, y));
                if (HubButton("##abrirN", Theme::Icon::FolderOpen, "Abrir pasta", false, scale, half)) ShowFileDialog(DialogKind::OpenProject);
                ImGui::SetCursorScreenPos(ImVec2(contentX + half + 10.0f * scale, y));
                if (HubButton("##novoN", Theme::Icon::Plus, "Novo projeto", true, scale, half)) hubPage = 1;
                y += 36.0f * scale + 10.0f * scale;
                if (total > 0)
                {
                    ImGui::SetCursorScreenPos(ImVec2(contentX, y));
                    Theme::SearchField("##buscaProjeto", hubSearch, sizeof(hubSearch), "Buscar projeto...", contentWidth);
                    y += ImGui::GetFrameHeight() + 12.0f * scale;
                }
            }
            else
            {
                const float headerY = top + 40.0f * scale;
                const float newWidth = ImGui::CalcTextSize("Novo projeto").x + 56.0f * scale;
                const float openWidth = ImGui::CalcTextSize("Abrir").x + 56.0f * scale;
                const float searchWidth = std::min(280.0f * scale, contentWidth * 0.3f);

                ImGui::SetCursorScreenPos(ImVec2(contentRight - newWidth, headerY));
                if (HubButton("##novo", Theme::Icon::Plus, "Novo projeto", true, scale, newWidth)) hubPage = 1;

                ImGui::SetCursorScreenPos(ImVec2(contentRight - newWidth - 10.0f * scale - openWidth, headerY));
                if (HubButton("##abrir", Theme::Icon::FolderOpen, "Abrir", false, scale, openWidth)) ShowFileDialog(DialogKind::OpenProject);

                if (total > 0)
                {
                    const float fieldHeight = ImGui::GetFrameHeight();
                    ImGui::SetCursorScreenPos(ImVec2(contentRight - newWidth - openWidth - 20.0f * scale - searchWidth,
                                                     headerY + (36.0f * scale - fieldHeight) * 0.5f));
                    Theme::SearchField("##buscaProjeto", hubSearch, sizeof(hubSearch), "Buscar projeto...", searchWidth);
                }
            }

            if (total == 0)
            {
                // Estado vazio: convite para o primeiro projeto.
                const float boxWidth = std::min(520.0f * scale, contentWidth);
                const float boxHeight = 250.0f * scale;
                const ImVec2 min(contentX + (contentWidth - boxWidth) * 0.5f, y + 40.0f * scale);
                const ImVec2 max(min.x + boxWidth, min.y + boxHeight);
                draw->AddRectFilled(min, max, WithAlpha(Theme::Panel, 0.85f), 14.0f * scale);
                draw->AddRect(min, max, Theme::Border, 14.0f * scale);

                const float icon = 56.0f * scale;
                Theme::DrawIcon(draw, Theme::Icon::Project, ImVec2(min.x + (boxWidth - icon) * 0.5f, min.y + 32.0f * scale), icon, Theme::AccentBright);
                const char* head = "Nenhum projeto ainda";
                BoldText(draw, ImVec2(min.x + (boxWidth - BoldWidth(head, 1.2f)) * 0.5f, min.y + 104.0f * scale), Theme::TextColor, head, 1.2f);
                const char* hint = "Comece com um modelo pronto ou um projeto vazio.";
                draw->AddText(ImVec2(min.x + (boxWidth - ImGui::CalcTextSize(hint).x) * 0.5f, min.y + 136.0f * scale), Theme::Muted, hint);

                const float buttonWidth = 220.0f * scale;
                ImGui::SetCursorScreenPos(ImVec2(min.x + (boxWidth - buttonWidth) * 0.5f, min.y + 178.0f * scale));
                if (HubButton("##primeiro", Theme::Icon::Plus, "Criar primeiro projeto", true, scale, buttonWidth)) hubPage = 1;
            }
            else
            {
                // Cabecalho da lista.
                const float timeColumn = (narrow ? 96.0f : 150.0f) * scale;
                draw->AddText(ImVec2(contentX + 64.0f * scale, y), Theme::Muted, "NOME");
                draw->AddText(ImVec2(contentRight - timeColumn, y), Theme::Muted, "MODIFICADO");
                y += ImGui::GetTextLineHeight() + 8.0f * scale;
                draw->AddLine(ImVec2(contentX, y), ImVec2(contentRight, y), Theme::Border);
                y += 6.0f * scale;

                // Lista rolavel.
                ImGui::SetCursorScreenPos(ImVec2(contentX, y));
                ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
                ImGui::BeginChild("##listaProjetos", ImVec2(contentWidth, std::max(winMax.y - y - 24.0f * scale, 240.0f * scale)), ImGuiChildFlags_None,
                                  ImGuiWindowFlags_NoBackground);
                ImDrawList* list = ImGui::GetWindowDrawList();
                std::string toForget;
                const auto now = std::chrono::system_clock::now();
                const float rowHeight = 62.0f * scale;
                const float rowWidth = ImGui::GetContentRegionAvail().x;

                if (shown.empty())
                {
                    ImGui::Dummy(ImVec2(0.0f, 12.0f * scale));
                    ImGui::TextDisabled("Nenhum projeto com \"%s\".", hubSearch);
                }

                for (const std::string& path : shown)
                {
                    ImGui::PushID(path.c_str());
                    std::error_code error;
                    const fs::path file = ToPath(path) / EditorProject::FileName;
                    const bool exists = fs::exists(file, error);
                    const std::string name = FromPath(ToPath(path).filename());
                    const ImVec2 min = ImGui::GetCursorScreenPos();
                    const ImVec2 max(min.x + rowWidth, min.y + rowHeight);

                    ImGui::SetNextItemAllowOverlap();
                    if (ImGui::InvisibleButton("##linha", ImVec2(rowWidth, rowHeight)) && exists) toOpen = path;
                    const bool hovered = ImGui::IsItemHovered() || ImGui::IsMouseHoveringRect(min, max);
                    if (exists) ImGui::SetItemTooltip("Abrir %s", path.c_str());

                    if (hovered)
                    {
                        list->AddRectFilled(min, max, exists ? Theme::TileHover : WithAlpha(Theme::Tile, 0.6f), 9.0f * scale);
                    }

                    // Bloco com a inicial do projeto.
                    const float tile = 40.0f * scale;
                    const ImVec2 tileMin(min.x + 10.0f * scale, min.y + (rowHeight - tile) * 0.5f);
                    list->AddRectFilled(tileMin, ImVec2(tileMin.x + tile, tileMin.y + tile), exists ? WithAlpha(Theme::Accent, 0.18f) : Theme::Tile, 8.0f * scale);
                    list->AddRect(tileMin, ImVec2(tileMin.x + tile, tileMin.y + tile), exists ? WithAlpha(Theme::Accent, 0.45f) : Theme::Border, 8.0f * scale);
                    std::string initial = name.empty() ? std::string("?") : name.substr(0, 1);
                    if (!name.empty() && (static_cast<unsigned char>(name[0]) & 0x80)) initial = name.substr(0, 2);   // primeira letra acentuada (2 bytes)
                    if (initial.size() == 1) initial[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(initial[0])));
                    ImFont* bold = Theme::Bold();
                    ImFont* font = bold ? bold : ImGui::GetFont();
                    const float letterSize = style.FontSizeBase * 1.3f;
                    const ImVec2 letter = font->CalcTextSizeA(letterSize, FLT_MAX, 0.0f, initial.c_str());
                    list->AddText(font, letterSize, ImVec2(tileMin.x + (tile - letter.x) * 0.5f, tileMin.y + (tile - letter.y) * 0.5f),
                                  exists ? Theme::AccentBright : Theme::Muted, initial.c_str());

                    // Nome e caminho.
                    const float textX = tileMin.x + tile + 14.0f * scale;
                    const float textWidth = rowWidth - (textX - min.x) - timeColumn - 20.0f * scale;
                    const std::string shownName = Ellipsize(name, textWidth);
                    list->AddText(font, style.FontSizeBase * 1.05f, ImVec2(textX, min.y + 12.0f * scale), exists ? Theme::TextColor : Theme::Muted,
                                  shownName.c_str());
                    const std::string shownPath = Ellipsize(path, textWidth);
                    list->AddText(ImVec2(textX, min.y + 16.0f * scale + ImGui::GetTextLineHeight()), Theme::Muted, shownPath.c_str());

                    // Modificado.
                    std::string when = "pasta não encontrada";
                    if (exists)
                    {
                        const auto written = fs::last_write_time(file, error);
                        if (!error)
                        {
                            // (sem clock_cast: o libc++ do Android ainda nao tem)
                            const auto sys = std::chrono::system_clock::now() +
                                             std::chrono::duration_cast<std::chrono::system_clock::duration>(written - fs::file_time_type::clock::now());
                            const long long ago = std::chrono::duration_cast<std::chrono::seconds>(now - sys).count();
                            when = HubRelativeTime(std::max(0LL, ago), std::chrono::duration_cast<std::chrono::seconds>(sys.time_since_epoch()).count());
                        }
                    }
                    list->AddText(ImVec2(max.x - timeColumn, min.y + (rowHeight - ImGui::GetTextLineHeight()) * 0.5f),
                                  exists ? Theme::Silver : Theme::ErrorColor, when.c_str());

                    // X para tirar da lista.
                    if (hovered)
                    {
                        const float x = 24.0f * scale;
                        const ImVec2 bMin(max.x - x - 10.0f * scale, min.y + (rowHeight - x) * 0.5f);
                        ImGui::SetCursorScreenPos(bMin);
                        if (ImGui::InvisibleButton("##esquecer", ImVec2(x, x))) toForget = path;
                        ImGui::SetItemTooltip("Tirar da lista (não apaga a pasta)");
                        const bool xHover = ImGui::IsItemHovered();
                        if (xHover) list->AddRectFilled(bMin, ImVec2(bMin.x + x, bMin.y + x), Theme::Tile, 6.0f * scale);
                        const ImVec2 c(bMin.x + x * 0.5f, bMin.y + x * 0.5f);
                        const float r = x * 0.2f;
                        const ImU32 xColor = xHover ? Theme::TextColor : Theme::Muted;
                        list->AddLine(ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), xColor, 1.6f);
                        list->AddLine(ImVec2(c.x + r, c.y - r), ImVec2(c.x - r, c.y + r), xColor, 1.6f);
                        ImGui::SetCursorScreenPos(ImVec2(min.x, max.y));
                    }

                    ImGui::SetCursorScreenPos(ImVec2(min.x, max.y + 4.0f * scale));
                    ImGui::Dummy(ImVec2(0.0f, 0.0f));
                    ImGui::PopID();
                }

                ImGui::EndChild();
                ImGui::PopStyleVar();

                if (!toForget.empty())
                {
                    settings.RemoveRecent(toForget);
                }
            }
        }
        else if (hubPage == 2)
        {
            // ---------- Aprender: tutorial e guias (abrem na janela Aprender) ----------
            title("Aprender", "Tutorial passo a passo e guias de cada parte da engine. Abrem aqui dentro, sem internet.");

            // Destaque: o tutorial.
            {
                const ImVec2 min(contentX, y);
                const float height = 118.0f * scale;
                const ImVec2 max(contentRight, y + height);
                draw->AddRectFilled(min, max, WithAlpha(Theme::Accent, 0.16f), 12.0f * scale);
                draw->AddRect(min, max, WithAlpha(Theme::Accent, 0.6f), 12.0f * scale);
                const float icon = 56.0f * scale;
                Theme::DrawIcon(draw, Theme::Icon::Gamepad, ImVec2(min.x + 28.0f * scale, min.y + (height - icon) * 0.5f), icon, Theme::AccentBright);
                const float tx = min.x + 28.0f * scale + icon + 24.0f * scale;
                BoldText(draw, ImVec2(tx, min.y + 24.0f * scale), Theme::TextColor, narrow ? "Tutorial" : "Tutorial: seu primeiro jogo", 1.3f);
                if (!narrow)
                {
                    draw->AddText(nullptr, 0.0f, ImVec2(tx, min.y + 24.0f * scale + style.FontSizeBase * 1.6f), Theme::Muted,
                                  "Cerca de uma hora, do projeto vazio ao jogo exportado: fase, física, script do jogador, moedas, som, menu e save.",
                                  nullptr, contentRight - tx - 260.0f * scale);
                }
                const float buttonWidth = narrow ? std::min(170.0f * scale, contentRight - tx - 16.0f * scale) : 210.0f * scale;
                ImGui::SetCursorScreenPos(narrow ? ImVec2(tx, min.y + 24.0f * scale + style.FontSizeBase * 1.7f)
                                                 : ImVec2(max.x - buttonWidth - 24.0f * scale, min.y + (height - ImGui::GetFrameHeight() - 12.0f * scale) * 0.5f));
                if (HubButton("##tutorial", Theme::Icon::Play, "Começar o tutorial", true, scale, buttonWidth)) OpenGuide("Tutorial.md");
                y = max.y + 26.0f * scale;
            }

            // Os guias, em colunas por grupo.
            const char* groups[] = { "Começar", "Sem programar", "Programar", "Mundo", "Projeto" };
            const int columns = narrow ? 1 : 3;
            const float gap = 18.0f * scale;
            const float columnWidth = std::floor((contentWidth - gap * (columns - 1)) / columns);
            float columnY[3] = { y, y, y };
            int column = 0;

            for (const char* group : groups)
            {
                float& cy = columnY[column];
                const float x = contentX + column * (columnWidth + gap);
                BoldText(draw, ImVec2(x, cy), Theme::Silver, group, 1.0f);
                cy += ImGui::GetTextLineHeight() + 10.0f * scale;

                for (const GuideEntry& entry : Guides())
                {
                    if (std::string(entry.group) != group || std::string(entry.file) == "Tutorial.md") continue;
                    const float rowHeight = ImGui::GetTextLineHeight() * 2.0f + 22.0f * scale;
                    const ImVec2 rmin(x, cy);
                    const ImVec2 rmax(x + columnWidth, cy + rowHeight);
                    ImGui::SetCursorScreenPos(rmin);
                    ImGui::PushID(entry.file);
                    if (ImGui::InvisibleButton("##guia", ImVec2(columnWidth, rowHeight))) OpenGuide(entry.file);
                    const bool hovered = ImGui::IsItemHovered();
                    ImGui::SetItemTooltip("%s", entry.description);
                    ImGui::PopID();
                    draw->AddRectFilled(rmin, rmax, hovered ? Theme::TileHover : WithAlpha(Theme::Panel, 0.92f), 8.0f * scale);
                    BoldText(draw, ImVec2(rmin.x + 14.0f * scale, rmin.y + 9.0f * scale), Theme::TextColor, entry.title, 1.0f);
                    // Descricao numa linha (cortada com "...").
                    std::string description = entry.description;
                    const float maxWidth = columnWidth - 28.0f * scale;
                    if (ImGui::CalcTextSize(description.c_str()).x > maxWidth)
                    {
                        while (!description.empty() && ImGui::CalcTextSize((description + "…").c_str()).x > maxWidth)
                        {
                            // tira um caractere inteiro (UTF-8)
                            do { description.pop_back(); } while (!description.empty() && (static_cast<unsigned char>(description.back()) & 0xC0) == 0x80);
                        }
                        description += "…";
                    }
                    draw->AddText(ImVec2(rmin.x + 14.0f * scale, rmin.y + 13.0f * scale + ImGui::GetTextLineHeight()), Theme::Muted, description.c_str());
                    cy += rowHeight + 8.0f * scale;
                }

                cy += 14.0f * scale;
                // Proximo grupo na coluna mais curta.
                column = static_cast<int>(std::min_element(columnY, columnY + columns) - columnY);
            }
            y = *std::max_element(columnY, columnY + columns);
        }
        else
        {
            // ---------- Novo projeto ----------
            title("Novo projeto", "Escolha um modelo e onde salvar. Cada jogo fica numa pasta própria.");

            const std::vector<ProjectTemplate>& templates = ProjectTemplates();
            // Celular: 2 colunas de cartoes menores e as configuracoes embaixo (rola).
            const float panelWidth = narrow ? contentWidth : std::min(340.0f * scale, contentWidth * 0.38f);
            const float gridWidth = narrow ? contentWidth : contentWidth - panelWidth - 28.0f * scale;
            const float gap = (narrow ? 10.0f : 16.0f) * scale;
            // 2 colunas ate 4 modelos; mais que isso, 3 colunas (cabe tudo sem rolar).
            const int columns = narrow ? 2 : (templates.size() > 4 ? 3 : 2);
            const int rows = (static_cast<int>(templates.size()) + columns - 1) / columns;
            const float cardWidth = std::floor((gridWidth - gap * (columns - 1)) / columns);
            const float cardHeight = narrow ? 118.0f * scale
                                            : std::clamp((winMax.y - y - 40.0f * scale - gap * (rows - 1)) / rows, 150.0f * scale, 320.0f * scale);
            const float bandHeight = cardHeight * (narrow ? 0.6f : (rows > 2 ? 0.48f : 0.55f));
            const float gridTop = y;

            for (int i = 0; i < static_cast<int>(templates.size()); ++i)
            {
                const ProjectTemplate& item = templates[i];
                const ImVec2 min(contentX + (i % columns) * (cardWidth + gap), gridTop + (i / columns) * (cardHeight + gap));
                const ImVec2 max(min.x + cardWidth, min.y + cardHeight);
                const bool chosen = newProjectTemplate == i;

                ImGui::PushID(i);
                ImGui::SetCursorScreenPos(min);
                if (ImGui::InvisibleButton("##modelo", ImVec2(cardWidth, cardHeight))) newProjectTemplate = i;
                const bool hovered = ImGui::IsItemHovered();
                if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) create = true;
                ImGui::SetItemTooltip("Clique para escolher; dois cliques cria o projeto.");
                ImGui::PopID();

                const float rounding = 12.0f * scale;
                draw->AddRectFilled(min, max, hovered || chosen ? Theme::TileHover : WithAlpha(Theme::Panel, 0.92f), rounding);

                // Faixa de cima com a "arte" do modelo: gradiente + icone grande.
                const ImVec2 bandMax(max.x, min.y + bandHeight);
                const ImU32 top = chosen ? WithAlpha(Theme::Accent, 0.38f) : WithAlpha(Theme::Accent, hovered ? 0.24f : 0.14f);
                draw->AddRectFilled(min, bandMax, top, rounding, ImDrawFlags_RoundCornersTop);
                draw->AddRectFilledMultiColor(ImVec2(min.x, min.y + bandHeight * 0.45f), bandMax, IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0),
                                              IM_COL32(0, 0, 0, 70), IM_COL32(0, 0, 0, 70));
                const float icon = std::min(72.0f * scale, bandHeight * 0.5f);
                Theme::DrawIcon(draw, item.icon, ImVec2(min.x + (cardWidth - icon) * 0.5f, min.y + (bandHeight - icon) * 0.5f), icon,
                                chosen ? IM_COL32(255, 255, 255, 255) : Theme::Silver);

                BoldText(draw, ImVec2(min.x + 12.0f * scale, bandMax.y + (narrow ? 10.0f : 14.0f) * scale), Theme::TextColor, item.name, narrow ? 1.0f : 1.08f);
                if (!narrow)
                {
                    draw->AddText(nullptr, 0.0f, ImVec2(min.x + 16.0f * scale, bandMax.y + 20.0f * scale + style.FontSizeBase * 1.1f), Theme::Muted,
                                  item.description, nullptr, cardWidth - 32.0f * scale);
                }

                draw->AddRect(min, max, chosen ? Theme::Accent : (hovered ? Theme::Muted : Theme::Border), rounding, 0, chosen ? 2.0f : 1.0f);

                if (chosen)
                {
                    const float check = 22.0f * scale;
                    const ImVec2 c(max.x - check - 10.0f * scale, min.y + 10.0f * scale);
                    draw->AddCircleFilled(ImVec2(c.x + check * 0.5f, c.y + check * 0.5f), check * 0.5f, Theme::Accent);
                    Theme::DrawIcon(draw, Theme::Icon::Check, ImVec2(c.x + check * 0.2f, c.y + check * 0.2f), check * 0.6f, IM_COL32(255, 255, 255, 255));
                }
            }

            // Painel da direita (no celular, embaixo): nome, local, criar.
            {
                const float gridHeight = rows * cardHeight + (rows - 1) * gap;
                const ImVec2 min(contentRight - panelWidth, narrow ? gridTop + gridHeight + 16.0f * scale : gridTop);
                const float panelHeight = narrow ? 400.0f * scale : gridHeight;
                const ImVec2 max(contentRight, min.y + panelHeight);
                draw->AddRectFilled(min, max, WithAlpha(Theme::Panel, 0.94f), 12.0f * scale);
                draw->AddRect(min, max, Theme::Border, 12.0f * scale);

                const float inner = panelWidth - 40.0f * scale;
                const float x = min.x + 20.0f * scale;
                float py = min.y + 20.0f * scale;

                BoldText(draw, ImVec2(x, py), Theme::TextColor, "Configurações do projeto", 1.05f);
                py += style.FontSizeBase * 1.1f + 18.0f * scale;

                draw->AddText(ImVec2(x, py), Theme::Muted, "Nome do projeto");
                py += ImGui::GetTextLineHeight() + 6.0f * scale;
                ImGui::SetCursorScreenPos(ImVec2(x, py));
                ImGui::SetNextItemWidth(inner);
                ImGui::InputText("##nomeProjeto", newProjectName, sizeof(newProjectName));
                py += ImGui::GetFrameHeight() + 16.0f * scale;

                draw->AddText(ImVec2(x, py), Theme::Muted, "Local");
                py += ImGui::GetTextLineHeight() + 6.0f * scale;
                const float chooseWidth = ImGui::GetFrameHeight() + 6.0f * scale;
                ImGui::SetCursorScreenPos(ImVec2(x, py));
                ImGui::SetNextItemWidth(inner - chooseWidth - 6.0f * scale);
                ImGui::InputText("##localProjeto", newProjectParent, sizeof(newProjectParent));
                ImGui::SameLine(0.0f, 6.0f * scale);
                const ImVec2 folderMin = ImGui::GetCursorScreenPos();
                const float folderSize = ImGui::GetFrameHeight();
                if (ImGui::InvisibleButton("##escolherLocal", ImVec2(chooseWidth, folderSize))) ShowFileDialog(DialogKind::ChooseProjectParent);
                ImGui::SetItemTooltip("Escolher pasta...");
                draw->AddRectFilled(folderMin, ImVec2(folderMin.x + chooseWidth, folderMin.y + folderSize),
                                    ImGui::IsItemHovered() ? Theme::TileHover : Theme::Tile, 5.0f * scale);
                const float fi = folderSize * 0.6f;
                Theme::DrawIcon(draw, Theme::Icon::Folder, ImVec2(folderMin.x + (chooseWidth - fi) * 0.5f, folderMin.y + (folderSize - fi) * 0.5f), fi,
                                IM_COL32(242, 204, 102, 255));
                py += folderSize + 12.0f * scale;

                const std::string where = FromPath(ToPath(newProjectParent) / ToPath(newProjectName));
                draw->AddText(nullptr, 0.0f, ImVec2(x, py), Theme::Muted, ("Será criado em:\n" + where).c_str(), nullptr, inner);
                py += ImGui::GetTextLineHeight() * 3.0f + 10.0f * scale;

                const ProjectTemplate& chosen = templates[std::clamp(newProjectTemplate, 0, static_cast<int>(templates.size()) - 1)];
                Theme::DrawIcon(draw, chosen.icon, ImVec2(x, py), 18.0f * scale, Theme::AccentBright);
                draw->AddText(ImVec2(x + 26.0f * scale, py + (18.0f * scale - ImGui::GetTextLineHeight()) * 0.5f), Theme::Silver,
                              (std::string("Modelo: ") + chosen.name).c_str());

                if (!hubError.empty())
                {
                    draw->AddText(nullptr, 0.0f, ImVec2(x, py + 30.0f * scale), Theme::ErrorColor, hubError.c_str(), nullptr, inner);
                }

                ImGui::SetCursorScreenPos(ImVec2(x, max.y - 20.0f * scale - 40.0f * scale));
                const bool nameOk = newProjectName[0] != '\0';
                ImGui::BeginDisabled(!nameOk);
                if (HubButton("##criar", Theme::Icon::Plus, "Criar projeto", true, scale, inner)) create = true;
                ImGui::EndDisabled();
                y = max.y + 24.0f * scale;
            }
        }

        // Celular: o tamanho do conteudo (para rolar com o dedo ate o fim).
        if (narrow)
        {
            ImGui::SetCursorScreenPos(ImVec2(winMin.x, std::max(y, top + ImGui::GetWindowHeight()) - 1.0f));
            ImGui::Dummy(ImVec2(1.0f, 1.0f));
        }

        // Esc volta ao editor (se houver projeto aberto).
        if (project.IsOpen() && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::IsAnyItemActive() &&
            ImGui::IsKeyPressed(ImGuiKey_Escape, false))
        {
            backToEditor = true;
        }

        // Acoes no fim (podem fechar esta tela).
        if (!toOpen.empty())
        {
            RunAfterUnsavedCheck([this, toOpen]() { OpenProject(toOpen); });
        }

        if (create && newProjectName[0] != '\0')
        {
            const std::string parent = newProjectParent;
            const std::string name = newProjectName;
            const int templateIndex = newProjectTemplate;
            RunAfterUnsavedCheck([this, parent, name, templateIndex]() { CreateProject(parent, name, templateIndex); });
        }

        if (project.IsOpen() && (backToEditor || (!toOpen.empty() && hubError.empty()) || (create && hubError.empty())))
        {
            hubVisible = false;
        }

        ImGui::End();
    }
}
