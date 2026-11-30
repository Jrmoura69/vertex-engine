// Janela "Aprender": os guias e tutoriais de docs/ lidos dentro do editor
// (Ajuda > Guias e tutoriais, e a pagina Aprender do Hub). O texto e
// separado em blocos pelo GuideDocument (sem ImGui); aqui so o desenho.

#include "EditorApp.h"
#include "EditorPaths.h"
#include "EditorTheme.h"
#include "Core/FileSystem.h"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <iostream>

namespace fs = std::filesystem;

namespace VertexEditor
{
    namespace
    {
        bool IsGuideLink(const std::string& target)
        {
            return target.size() > 3 && target.compare(target.size() - 3, 3, ".md") == 0 && target.find("://") == std::string::npos;
        }

        const GuideEntry* FindGuide(const std::string& file)
        {
            for (const GuideEntry& entry : Guides())
            {
                if (file == entry.file) return &entry;
            }
            return nullptr;
        }
    }

    bool EditorApp::OpenGuide(const std::string& file)
    {
        // "docs/Reacoes.md", "../README.md" e "Reacoes.md#secao" viram o nome do arquivo.
        std::string name = file;
        const size_t hash = name.find('#');
        if (hash != std::string::npos) name = name.substr(0, hash);
        const std::string base = FromPath(ToPath(name).filename());
        std::string path = Vertex::FileSystem::ResolvePath("docs/" + base);

        if (base == "README.md" && !Vertex::FileSystem::Exists(path))
        {
            path = Vertex::FileSystem::ResolvePath("README.md");
        }

        std::string text;

        if (!Vertex::FileSystem::ReadTextFile(path, text))
        {
            Notify("Guia não encontrado: " + base, VxNotifyKind::Warning);
            std::cerr << "Aviso: guia nao encontrado (" << path << ")\n";
            return false;
        }

        guideDoc = GuideDocument::Parse(text);
        guideFile = base;
        guidePath = path;
        guideHeadingY.assign(guideDoc.blocks.size(), 0.0f);
        guideJump = 0;
        showGuide = true;
        guideFocus = true;
        return true;
    }

    void EditorApp::DrawGuideBlocks(float width)
    {
        const ImGuiStyle& style = ImGui::GetStyle();
        const fs::path folder = ToPath(guidePath).parent_path();
        std::string openLink;

        for (size_t i = 0; i < guideDoc.blocks.size(); ++i)
        {
            const GuideBlock& block = guideDoc.blocks[i];
            guideHeadingY[i] = ImGui::GetCursorPosY();

            if (guideJump == static_cast<int>(i))
            {
                ImGui::SetScrollY(std::max(0.0f, guideHeadingY[i] - style.ItemSpacing.y));
                guideJump = -1;
            }

            ImGui::PushID(static_cast<int>(i));

            switch (block.kind)
            {
            case GuideBlock::Kind::Heading:
            {
                const float sizes[] = { 1.75f, 1.35f, 1.12f };
                if (i > 0) ImGui::Dummy(ImVec2(0.0f, block.level == 1 ? 6.0f : 10.0f));
                if (Theme::Bold()) ImGui::PushFont(Theme::Bold(), style.FontSizeBase * sizes[std::clamp(block.level, 1, 3) - 1]);
                ImGui::PushStyleColor(ImGuiCol_Text, block.level == 1 ? Theme::TextColor : Theme::AccentBright);
                ImGui::TextWrapped("%s", block.text.c_str());
                ImGui::PopStyleColor();
                if (Theme::Bold()) ImGui::PopFont();
                if (block.level <= 2) ImGui::Separator();
                break;
            }

            case GuideBlock::Kind::Paragraph:
                ImGui::TextWrapped("%s", block.text.c_str());
                break;

            case GuideBlock::Kind::Bullet:
                ImGui::Bullet();
                ImGui::TextWrapped("%s", block.text.c_str());
                break;

            case GuideBlock::Kind::Numbered:
                ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Theme::AccentBright), "%d.", block.level);
                ImGui::SameLine();
                ImGui::TextWrapped("%s", block.text.c_str());
                break;

            case GuideBlock::Kind::Quote:
            {
                const ImVec2 start = ImGui::GetCursorScreenPos();
                ImGui::Indent(14.0f);
                ImGui::PushStyleColor(ImGuiCol_Text, Theme::Silver);
                ImGui::TextWrapped("%s", block.text.c_str());
                ImGui::PopStyleColor();
                ImGui::Unindent(14.0f);
                ImGui::GetWindowDrawList()->AddRectFilled(start, ImVec2(start.x + 3.0f, ImGui::GetCursorScreenPos().y - style.ItemSpacing.y), Theme::Accent);
                break;
            }

            case GuideBlock::Kind::Code:
            {
                // Fundo escuro e o texto como esta (da para selecionar e copiar).
                ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::ColorConvertU32ToFloat4(Theme::Panel));
                ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
                const int lines = 1 + static_cast<int>(std::count(block.text.begin(), block.text.end(), '\n'));
                const float height = lines * ImGui::GetTextLineHeight() + style.WindowPadding.y * 2.0f + 4.0f;
                ImGui::BeginChild("codigo", ImVec2(width, height), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
                ImGui::PushStyleColor(ImGuiCol_Text, Theme::Silver);
                ImGui::TextUnformatted(block.text.c_str());
                ImGui::PopStyleColor();
                ImGui::EndChild();
                ImGui::PopStyleVar();
                ImGui::PopStyleColor();
                if (ImGui::BeginPopupContextItem("copiarCodigo"))
                {
                    if (ImGui::MenuItem("Copiar")) ImGui::SetClipboardText(block.text.c_str());
                    ImGui::EndPopup();
                }
                break;
            }

            case GuideBlock::Kind::Table:
            {
                const int columns = static_cast<int>(block.rows.empty() ? 0 : block.rows[0].size());
                if (columns > 0 && ImGui::BeginTable("tabela", columns, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
                {
                    for (size_t r = 0; r < block.rows.size(); ++r)
                    {
                        ImGui::TableNextRow(r == 0 ? ImGuiTableRowFlags_Headers : 0);
                        for (int c = 0; c < columns; ++c)
                        {
                            ImGui::TableSetColumnIndex(c);
                            const std::string& cell = c < static_cast<int>(block.rows[r].size()) ? block.rows[r][static_cast<size_t>(c)] : std::string();
                            if (r == 0 && Theme::Bold()) ImGui::PushFont(Theme::Bold(), 0.0f);
                            ImGui::TextWrapped("%s", cell.c_str());
                            if (r == 0 && Theme::Bold()) ImGui::PopFont();
                        }
                    }
                    ImGui::EndTable();
                }
                break;
            }

            case GuideBlock::Kind::Image:
            {
                const std::string file = FromPath((folder / ToPath(block.image)).lexically_normal());
                auto found = guideImages.find(file);

                if (found == guideImages.end())
                {
                    auto texture = std::make_unique<Texture>();
                    if (!texture->LoadFromFile(file.c_str(), true)) texture.reset();
                    found = guideImages.emplace(file, std::move(texture)).first;
                }

                if (Texture* texture = found->second.get())
                {
                    const float w = std::min(width, static_cast<float>(texture->GetWidth()));
                    const float h = w * static_cast<float>(texture->GetHeight()) / std::max(1, texture->GetWidth());
                    ImGui::Image(static_cast<ImTextureID>(static_cast<std::uintptr_t>(texture->GetID())), ImVec2(w, h), ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f));
                }

                if (!block.text.empty()) ImGui::TextDisabled("%s", block.text.c_str());
                break;
            }

            case GuideBlock::Kind::Rule:
                ImGui::Separator();
                break;
            }

            // Links do bloco: outros guias abrem aqui; endereços da web, no navegador.
            if (!block.links.empty())
            {
                bool first = true;
                for (size_t l = 0; l < block.links.size(); ++l)
                {
                    const GuideLink& link = block.links[l];
                    if (!IsGuideLink(link.target) && link.target.rfind("http", 0) != 0) continue;
                    if (!first) ImGui::SameLine();
                    first = false;
                    ImGui::PushID(static_cast<int>(l));
                    const std::string label = (IsGuideLink(link.target) ? "→ " : "↗ ") + link.text;
                    if (ImGui::SmallButton(label.c_str())) openLink = link.target;
                    ImGui::SetItemTooltip("%s", link.target.c_str());
                    ImGui::PopID();
                }
            }

            ImGui::PopID();

            if (block.kind != GuideBlock::Kind::Heading) ImGui::Dummy(ImVec2(0.0f, 2.0f));
        }

        if (!openLink.empty())
        {
            if (IsGuideLink(openLink)) OpenGuide(openLink);
            else SDL_OpenURL(openLink.c_str());
        }
    }

    void EditorApp::DrawGuideWindow()
    {
        if (!showGuide)
        {
            return;
        }

        ImGui::SetNextWindowSize(ImVec2(1000.0f, 680.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

        if (guideFocus)
        {
            ImGui::SetNextWindowFocus();
            guideFocus = false;
        }

        VertexWindow window("Aprender", "Guide", VxIcon::File, &showGuide, VxWindow_NoDocking | VxWindow_NoCollapse);

        if (!window)
        {
            return;
        }

        // Esquerda: os guias, por grupo.
        const float listWidth = 240.0f;
        ImGui::BeginChild("listaGuias", ImVec2(listWidth, 0.0f), ImGuiChildFlags_Borders);
        std::string group;
        std::string open;

        for (const GuideEntry& entry : Guides())
        {
            if (group != entry.group)
            {
                group = entry.group;
                if (ImGui::GetCursorPosY() > 10.0f) ImGui::Spacing();
                ImGui::TextDisabled("%s", entry.group);
            }

            if (ImGui::Selectable(entry.title, guideFile == entry.file)) open = entry.file;
            ImGui::SetItemTooltip("%s", entry.description);
        }

        ImGui::EndChild();
        ImGui::SameLine();

        // Direita: o guia aberto, com "Ir para" (indice dos titulos).
        ImGui::BeginGroup();
        const std::vector<int> headings = guideDoc.Headings();
        const GuideEntry* entry = FindGuide(guideFile);
        ImGui::TextDisabled("%s", entry ? entry->description : guideFile.c_str());
        ImGui::SetNextItemWidth(320.0f);

        if (ImGui::BeginCombo("##irPara", "Ir para..."))
        {
            for (int index : headings)
            {
                const GuideBlock& block = guideDoc.blocks[static_cast<size_t>(index)];
                if (block.level > 2) continue;
                const std::string label = std::string(block.level == 2 ? "    " : "") + block.text + "##h" + std::to_string(index);
                if (ImGui::Selectable(label.c_str())) guideJump = index;
            }
            ImGui::EndCombo();
        }

        ImGui::SameLine();
        if (VertexButton("Abrir o arquivo", VxButtonStyle::Secondary, VxIcon::FolderOpen))
        {
            SDL_OpenURL(("file:///" + FromPath(ToPath(guidePath).lexically_normal())).c_str());
        }
        ImGui::SetItemTooltip("%s", guidePath.c_str());

        ImGui::BeginChild("textoGuia", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
        const float width = std::min(ImGui::GetContentRegionAvail().x, 860.0f);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
        DrawGuideBlocks(width);
        ImGui::PopTextWrapPos();
        ImGui::EndChild();
        ImGui::EndGroup();

        if (!open.empty())
        {
            OpenGuide(open);
        }
    }
}
