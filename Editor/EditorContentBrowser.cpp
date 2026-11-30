// Navegador de Conteudo (VertexAssetBrowser): pastas em arvore, grade ou
// lista com miniaturas, busca no projeto inteiro, filtro por tipo,
// importar, criar (pasta, script, cena, material), renomear, apagar,
// pre-visualizacao e arrastar para a cena, a hierarquia ou o inspetor.

#include "EditorApp.h"
#include "EditorTheme.h"

#include "EditorPaths.h"

#include "Core/FileSystem.h"
#include "Rendering/Model.h"
#include "Scenes/SceneSerializer.h"

#include <imgui.h>
#include <json.hpp>
#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

namespace fs = std::filesystem;

namespace VertexEditor
{
    namespace
    {
        constexpr const char* AssetPayload = "VTX_ASSET";

        ImTextureID TextureId(std::uintptr_t id)
        {
            return static_cast<ImTextureID>(static_cast<std::uintptr_t>(id));
        }

        ImU32 TypeColor(VxAssetType type)
        {
            switch (type)
            {
            case VxAssetType::Folder: return IM_COL32(242, 196, 92, 255);
            case VxAssetType::Model: return IM_COL32(110, 190, 255, 255);
            case VxAssetType::Texture: return IM_COL32(140, 230, 120, 255);
            case VxAssetType::Scene: return IM_COL32(255, 150, 80, 255);
            case VxAssetType::Script: return IM_COL32(255, 225, 110, 255);
            case VxAssetType::Sound: return IM_COL32(220, 150, 255, 255);
            case VxAssetType::Prefab: return IM_COL32(90, 200, 255, 255);
            case VxAssetType::Material: return IM_COL32(255, 120, 170, 255);
            case VxAssetType::UIScreen: return IM_COL32(120, 230, 210, 255);
            case VxAssetType::VisualScript: return IM_COL32(255, 170, 70, 255);
            default: return Theme::Muted;
            }
        }

        std::string ReadFile(const fs::path& path)
        {
            std::ifstream in(path, std::ios::binary);
            std::stringstream buffer;
            buffer << in.rdbuf();
            return buffer.str();
        }

        // Nome cortado com "..." para caber na largura.
        std::string Fit(const std::string& text, float maxWidth)
        {
            std::string label = text;

            if (ImGui::CalcTextSize(label.c_str()).x <= maxWidth)
            {
                return label;
            }

            while (!label.empty() && ImGui::CalcTextSize((label + "...").c_str()).x > maxWidth)
            {
                label.pop_back();
                while (!label.empty() && (static_cast<unsigned char>(label.back()) & 0xC0) == 0x80) label.pop_back();
                if (!label.empty() && (static_cast<unsigned char>(label.back()) & 0xC0) == 0xC0) label.pop_back();
            }

            return label + "...";
        }

        std::string HumanSize(std::uintmax_t bytes)
        {
            char buffer[32];
            if (bytes < 1024) std::snprintf(buffer, sizeof(buffer), "%ju B", bytes);
            else if (bytes < 1024 * 1024) std::snprintf(buffer, sizeof(buffer), "%.1f KB", bytes / 1024.0);
            else std::snprintf(buffer, sizeof(buffer), "%.1f MB", bytes / (1024.0 * 1024.0));
            return buffer;
        }

        // Nome livre na pasta: "Nova pasta", "Nova pasta 2"...
        fs::path FreeName(const fs::path& folder, const std::string& base, const std::string& extension)
        {
            std::error_code error;
            fs::path candidate = folder / ToPath(base + extension);

            for (int i = 2; fs::exists(candidate, error) && i < 1000; ++i)
            {
                candidate = folder / ToPath(base + " " + std::to_string(i) + extension);
            }

            return candidate;
        }

        // Cor e textura de um .vmat (para a miniatura).
        struct MaterialLook
        {
            ImU32 color = IM_COL32(200, 200, 200, 255);
            std::string texture;
        };

        std::unordered_map<std::string, MaterialLook> materialLooks;

        const MaterialLook& LookOfMaterial(const std::string& absolute)
        {
            auto found = materialLooks.find(absolute);

            if (found != materialLooks.end())
            {
                return found->second;
            }

            MaterialLook look;
            const nlohmann::json json = nlohmann::json::parse(ReadFile(ToPath(absolute)), nullptr, false);

            if (json.is_object() && json.contains("material") && json["material"].is_object())
            {
                const auto& m = json["material"];

                if (m.contains("color") && m["color"].is_array() && m["color"].size() == 3)
                {
                    auto channel = [](const nlohmann::json& v) { return static_cast<int>(std::clamp(v.is_number() ? v.get<float>() : 1.0f, 0.0f, 1.0f) * 255.0f); };
                    look.color = IM_COL32(channel(m["color"][0]), channel(m["color"][1]), channel(m["color"][2]), 255);
                }

                if (m.contains("texture") && m["texture"].is_string()) look.texture = m["texture"].get<std::string>();
            }

            return materialLooks[absolute] = look;
        }
    }

    // =====================================================================
    // Materiais em arquivo (.vmat)
    // =====================================================================

    bool EditorApp::ApplyMaterialAsset(Vertex::GameObject& object, const std::string& relativePath, bool recordUndo)
    {
        const std::string text = ReadFile(ToPath(project.ToAbsolute(relativePath)));

        if (text.empty())
        {
            std::cerr << "Erro: nao foi possivel ler o material " << relativePath << "\n";
            return false;
        }

        if (recordUndo) RecordUndo(std::string("Material em ") + object.GetName());

        if (!Vertex::SceneSerializer::LoadMaterialFromString(object, text, assets, relativePath))
        {
            return false;
        }

        // Fica ligado ao arquivo: mudar o .vmat no Editor de Material muda este objeto.
        object.GetMaterial().SetAssetSource(relativePath);

        if (materialObject && materialDoc.IsOpen() && materialDoc.Path() == relativePath)
        {
            SyncMaterialUsers(scene, relativePath, materialObject->GetMaterial());   // o que esta aberto (talvez sem salvar)
        }

        dirty = true;
        Notify("Material " + FromPath(ToPath(relativePath).filename()) + " aplicado em " + object.GetName(), VxNotifyKind::Success);
        return true;
    }

    bool EditorApp::SaveMaterialAsset(const Vertex::GameObject& object, const std::string& folder)
    {
        const fs::path destination = FreeName(ToPath(project.ToAbsolute(folder.empty() ? std::string("Assets") : folder)),
                                              std::string("M_") + object.GetName(), ".vmat");
        std::error_code error;
        fs::create_directories(destination.parent_path(), error);
        std::ofstream out(destination, std::ios::binary);

        if (!out)
        {
            Notify("Não foi possível gravar o material", VxNotifyKind::Error);
            return false;
        }

        out << Vertex::SceneSerializer::SaveMaterialToString(object.GetMaterial());
        out.close();
        materialLooks.erase(FromPath(destination));
        materialFilesTime = -100.0;
        RefreshAssets();
        previewAsset = project.ToRelative(FromPath(destination));
        Notify("Material criado: " + FromPath(destination.filename()), VxNotifyKind::Success);
        return true;
    }

    // =====================================================================
    // Navegacao
    // =====================================================================

    void EditorApp::OpenAssetFolder(const std::string& folder, bool record)
    {
        assetFilter[0] = '\0'; // abriu uma pasta: sai da busca
        assetFolder = folder;

        if (record)
        {
            // Corta o "avancar" e guarda a pasta nova.
            if (assetHistoryIndex + 1 < static_cast<int>(assetHistory.size()))
            {
                assetHistory.resize(static_cast<size_t>(assetHistoryIndex + 1));
            }

            if (assetHistory.empty() || assetHistory.back() != folder)
            {
                assetHistory.push_back(folder);
            }

            assetHistoryIndex = static_cast<int>(assetHistory.size()) - 1;
        }

        RefreshAssets();
    }

    void EditorApp::ImportAssets(const std::vector<std::string>& files)
    {
        for (const std::string& file : files)
        {
            ImportDroppedFile(file);
        }

        if (!files.empty())
        {
            Notify(std::to_string(files.size()) + (files.size() == 1 ? " arquivo importado" : " arquivos importados"), VxNotifyKind::Success);
        }
    }

    void EditorApp::DrawAssetFolderTree(const std::string& folder, int depth)
    {
        // Filhos diretos desta pasta (a lista assetFolders vem ordenada).
        for (const std::string& candidate : assetFolders)
        {
            if (candidate.empty())
            {
                continue;
            }

            const fs::path path = ToPath(candidate);
            const std::string parent = FromPath(path.parent_path());

            if (parent != folder)
            {
                continue;
            }

            bool hasChildren = false;

            for (const std::string& other : assetFolders)
            {
                if (other.size() > candidate.size() && other.compare(0, candidate.size() + 1, candidate + "/") == 0)
                {
                    hasChildren = true;
                    break;
                }
            }

            const bool current = candidate == assetFolder;
            const bool insideCurrent = assetFolder.size() > candidate.size() && assetFolder.compare(0, candidate.size() + 1, candidate + "/") == 0;
            ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
            if (!hasChildren) flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
            if (current) flags |= ImGuiTreeNodeFlags_Selected;
            if (insideCurrent) ImGui::SetNextItemOpen(true, ImGuiCond_Always);

            const ImVec2 cursor = ImGui::GetCursorScreenPos();
            const std::string label = std::string(Theme::IconGap()) + FromPath(path.filename()) + "##" + candidate;
            const bool open = ImGui::TreeNodeEx(label.c_str(), flags);
            Theme::TreeNodeIcon(cursor, current ? VxIcon::FolderOpen : VxIcon::Folder, TypeColor(VxAssetType::Folder));

            if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
            {
                OpenAssetFolder(candidate);
            }

            // Soltar um arquivo numa pasta da arvore = mover para ela.
            if (ImGui::BeginDragDropTarget())
            {
                if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(AssetPayload))
                {
                    const std::string dragged(static_cast<const char*>(payload->Data));
                    std::error_code error;
                    const fs::path from = ToPath(project.ToAbsolute(dragged));
                    const fs::path to = ToPath(project.ToAbsolute(candidate)) / from.filename();

                    if (!fs::exists(to, error))
                    {
                        fs::rename(from, to, error);
                        if (error) Notify("Não foi possível mover: " + error.message(), VxNotifyKind::Error);
                        else { Notify("Movido para " + candidate, VxNotifyKind::Success); OnAssetMoved(dragged, project.ToRelative(FromPath(to))); }
                        RefreshAssets();
                    }
                }

                ImGui::EndDragDropTarget();
            }

            if (open && hasChildren)
            {
                if (depth < 8) DrawAssetFolderTree(candidate, depth + 1);
                ImGui::TreePop();
            }
        }
    }

    // =====================================================================
    // Menu de contexto de um arquivo
    // =====================================================================

    void EditorApp::AssetContextMenu(const AssetEntry& entry, std::string& action)
    {
        if (!VertexContextMenu::BeginItem("##menuAsset"))
        {
            return;
        }

        previewAsset = entry.relativePath;
        const VxAssetType type = VertexAssetBrowser::Classify(entry.relativePath, entry.isFolder);

        if (VertexContextMenu::Item(entry.isFolder ? "Abrir pasta" : "Abrir / usar", VxIcon::FolderOpen))
        {
            action = entry.isFolder ? std::string("#pasta:") + entry.relativePath : entry.relativePath;
        }

        if (type == VxAssetType::Material)
        {
            Vertex::GameObject* selected = GetSelected();

            if (VertexContextMenu::Item("Editar material", VxIcon::Pencil))
            {
                OpenMaterialEditor(entry.relativePath);
            }

            if (VertexContextMenu::Item("Aplicar no selecionado", VxIcon::Material, nullptr, selected != nullptr) && selected)
            {
                ApplyMaterialAsset(*selected, entry.relativePath);
            }
        }

        if ((type == VxAssetType::Model || type == VxAssetType::Prefab) && VertexContextMenu::Item("Colocar na cena", VxIcon::Plus))
        {
            SpawnAsset(entry.relativePath, nullptr);
        }

        if (type == VxAssetType::Prefab && VertexContextMenu::Item("Editar prefab", VxIcon::Pencil))
        {
            pendingPrefabOpen = entry.relativePath;
        }

        if (type == VxAssetType::VisualScript)
        {
            if (VertexContextMenu::Item("Editar blocos", VxIcon::Pencil)) OpenGraphEditor(entry.relativePath);
            Vertex::GameObject* selected = GetSelected();
            if (VertexContextMenu::Item("Ligar no selecionado", VxIcon::Link, nullptr, selected != nullptr) && selected) AssignScript(*selected, entry.relativePath);
        }

        if (type == VxAssetType::UIScreen)
        {
            if (VertexContextMenu::Item("Editar tela", VxIcon::Pencil)) OpenUIEditor(entry.relativePath);
            if (VertexContextMenu::Item("Colocar na cena", VxIcon::Plus)) SpawnAsset(entry.relativePath, nullptr);
        }

        VertexContextMenu::Separator();

        if (VertexContextMenu::Item("Renomear", VxIcon::Pencil, "F2"))
        {
            renamingAsset = entry.relativePath;
            const std::string name = entry.name;
            std::snprintf(assetRenameBuffer, sizeof(assetRenameBuffer), "%s", name.c_str());
        }

        if (!entry.isFolder && VertexContextMenu::Item("Duplicar", VxIcon::Copy))
        {
            const fs::path source = ToPath(project.ToAbsolute(entry.relativePath));
            const fs::path copy = FreeName(source.parent_path(), FromPath(source.stem()) + " cópia", FromPath(source.extension()));
            std::error_code error;
            fs::copy_file(source, copy, error);
            if (error) Notify("Não foi possível duplicar: " + error.message(), VxNotifyKind::Error);
            RefreshAssets();
        }

        if (VertexContextMenu::Item("Copiar caminho", VxIcon::Copy))
        {
            ImGui::SetClipboardText(entry.relativePath.c_str());
            Notify("Caminho copiado: " + entry.relativePath);
        }

        if (VertexContextMenu::Item("Mostrar no explorador", VxIcon::Folder))
        {
            const std::string folder = entry.isFolder ? entry.relativePath : FromPath(ToPath(entry.relativePath).parent_path());
            const std::string url = "file:///" + FromPath(ToPath(project.ToAbsolute(folder.empty() ? std::string(".") : folder)).lexically_normal());
            SDL_OpenURL(url.c_str());
        }

        VertexContextMenu::Separator();

        if (VertexContextMenu::Item("Apagar...", VxIcon::Trash, "Delete"))
        {
            deletingAsset = entry.relativePath;
        }

        VertexContextMenu::End();
    }

    // =====================================================================
    // Lista (detalhes)
    // =====================================================================

    void EditorApp::DrawAssetList(const std::vector<AssetEntry>& entries, std::string& open, std::string& action)
    {
        const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY |
                                      ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp;

        if (!ImGui::BeginTable("##listaAssets", 3, flags))
        {
            return;
        }

        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Nome", ImGuiTableColumnFlags_WidthStretch, 3.0f);
        ImGui::TableSetupColumn("Tipo", ImGuiTableColumnFlags_WidthStretch, 1.2f);
        ImGui::TableSetupColumn("Tamanho", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableHeadersRow();

        const float row = ImGui::GetTextLineHeight() + 6.0f;

        for (const AssetEntry& entry : entries)
        {
            const VxAssetType type = VertexAssetBrowser::Classify(entry.relativePath, entry.isFolder);
            ImGui::PushID(entry.relativePath.c_str());
            ImGui::TableNextRow(0, row);
            ImGui::TableSetColumnIndex(0);

            const ImVec2 at = ImGui::GetCursorScreenPos();
            const std::string label = std::string(Theme::IconGap()) + entry.name;

            if (ImGui::Selectable(label.c_str(), previewAsset == entry.relativePath,
                                  ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick, ImVec2(0.0f, row - 4.0f)))
            {
                previewAsset = entry.relativePath;

                if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                {
                    if (entry.isFolder) open = entry.relativePath;
                    else action = entry.relativePath;
                }
            }

            if (!entry.isFolder && ImGui::BeginDragDropSource())
            {
                ImGui::SetDragDropPayload(AssetPayload, entry.relativePath.c_str(), entry.relativePath.size() + 1);
                VertexIcon(VertexAssetBrowser::TypeIcon(type), 0.0f, TypeColor(type));
                ImGui::SameLine();
                ImGui::TextUnformatted(entry.name.c_str());
                ImGui::EndDragDropSource();
            }

            AssetContextMenu(entry, action);

            const float s = ImGui::GetFontSize();
            Theme::DrawIcon(ImGui::GetWindowDrawList(), VertexAssetBrowser::TypeIcon(type), ImVec2(at.x, at.y + (row - 4.0f - s) * 0.5f), s, TypeColor(type));

            ImGui::TableSetColumnIndex(1);
            ImGui::TextDisabled("%s", VertexAssetBrowser::TypeName(type));
            ImGui::TableSetColumnIndex(2);

            if (!entry.isFolder)
            {
                std::error_code error;
                const std::uintmax_t bytes = fs::file_size(ToPath(project.ToAbsolute(entry.relativePath)), error);
                ImGui::TextDisabled("%s", error ? "-" : HumanSize(bytes).c_str());
            }

            ImGui::PopID();
        }

        ImGui::EndTable();
    }

    // =====================================================================
    // Grade com miniaturas
    // =====================================================================

    void EditorApp::DrawAssetGrid(const std::vector<AssetEntry>& entries, std::string& open, std::string& action)
    {
        const ImGuiStyle& style = ImGui::GetStyle();
        const float tile = settings.assetThumbSize;
        const float cellWidth = tile + 18.0f;
        const float labelHeight = ImGui::GetTextLineHeight();
        const float cellHeight = tile + labelHeight + 14.0f;
        const float available = ImGui::GetContentRegionAvail().x;
        const int columns = std::max(1, static_cast<int>((available + style.ItemSpacing.x) / (cellWidth + style.ItemSpacing.x)));
        ImDrawList* draw = ImGui::GetWindowDrawList();
        int column = 0;

        for (const AssetEntry& entry : entries)
        {
            ImGui::PushID(entry.relativePath.c_str());
            const VxAssetType type = VertexAssetBrowser::Classify(entry.relativePath, entry.isFolder);
            const ImU32 color = TypeColor(type);
            const ImVec2 min = ImGui::GetCursorScreenPos();
            const bool chosen = previewAsset == entry.relativePath;

            if (ImGui::InvisibleButton("##celula", ImVec2(cellWidth, cellHeight)))
            {
                previewAsset = entry.relativePath;
            }

            const bool hovered = ImGui::IsItemHovered();

            if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
            {
                if (entry.isFolder) open = entry.relativePath;
                else action = entry.relativePath;
            }

            if (!entry.isFolder && ImGui::BeginDragDropSource())
            {
                ImGui::SetDragDropPayload(AssetPayload, entry.relativePath.c_str(), entry.relativePath.size() + 1);
                VertexIcon(VertexAssetBrowser::TypeIcon(type), 0.0f, color);
                ImGui::SameLine();
                ImGui::TextUnformatted(entry.name.c_str());
                ImGui::EndDragDropSource();
            }

            AssetContextMenu(entry, action);

            // Cartao: fundo, borda ciano se escolhido.
            const ImVec2 max(min.x + cellWidth, min.y + cellHeight);

            if (chosen)
            {
                draw->AddRectFilled(min, max, Theme::Color(Theme::Palette().selection, 0.30f), 5.0f);
                draw->AddRect(min, max, Theme::Accent, 5.0f, 0, 1.5f);
            }
            else if (hovered)
            {
                draw->AddRectFilled(min, max, Theme::TileHover, 5.0f);
            }

            const ImVec2 thumbMin(min.x + (cellWidth - tile) * 0.5f, min.y + 5.0f);
            const ImVec2 thumbMax(thumbMin.x + tile, thumbMin.y + tile);
            bool drewPicture = false;

            if (type == VxAssetType::Texture)
            {
                draw->AddRectFilled(thumbMin, thumbMax, Theme::Tile, 4.0f);

                if (const Texture* texture = assets.LoadTexture(entry.relativePath, true))
                {
                    const float w = static_cast<float>(std::max(1, texture->GetWidth()));
                    const float h = static_cast<float>(std::max(1, texture->GetHeight()));
                    const float fit = (tile - 6.0f) / std::max(w, h);
                    const ImVec2 size(w * fit, h * fit);
                    const ImVec2 at(thumbMin.x + (tile - size.x) * 0.5f, thumbMin.y + (tile - size.y) * 0.5f);
                    draw->AddImageRounded(TextureId(texture->GetID()), at, ImVec2(at.x + size.x, at.y + size.y), ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f),
                                          IM_COL32_WHITE, 3.0f);
                    drewPicture = true;
                }
            }
            else if (type == VxAssetType::Model)
            {
                if (const Vertex::RenderTarget* thumb = ModelThumbnail(entry.relativePath))
                {
                    draw->AddImageRounded(TextureId(thumb->GetColorTexture()), thumbMin, thumbMax, ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f), IM_COL32_WHITE, 4.0f);
                    drewPicture = true;
                }
            }
            else if (type == VxAssetType::Material && MaterialThumbnail(entry.relativePath))
            {
                // Esfera desenhada com o material de verdade (luz, relevo, brilho).
                draw->AddRectFilled(thumbMin, thumbMax, Theme::Tile, 4.0f);
                draw->AddImageRounded(TextureId(MaterialThumbnail(entry.relativePath)->GetColorTexture()), thumbMin, thumbMax, ImVec2(0.0f, 1.0f),
                                      ImVec2(1.0f, 0.0f), IM_COL32_WHITE, 4.0f);
                drewPicture = true;
            }
            else if (type == VxAssetType::Material)
            {
                // Bolinha com a cor (e a textura) do material, enquanto a miniatura nao fica pronta.
                const std::string absolute = project.ToAbsolute(entry.relativePath);
                const MaterialLook look = LookOfMaterial(absolute);
                const ImVec2 center((thumbMin.x + thumbMax.x) * 0.5f, (thumbMin.y + thumbMax.y) * 0.5f);
                const float radius = tile * 0.36f;
                draw->AddRectFilled(thumbMin, thumbMax, Theme::Tile, 4.0f);
                draw->AddCircleFilled(center, radius, look.color, 48);

                if (!look.texture.empty())
                {
                    if (const Texture* texture = assets.LoadTexture(look.texture, true))
                    {
                        draw->AddImageRounded(TextureId(texture->GetID()), ImVec2(center.x - radius * 0.72f, center.y - radius * 0.72f),
                                              ImVec2(center.x + radius * 0.72f, center.y + radius * 0.72f), ImVec2(0, 1), ImVec2(1, 0), look.color, radius);
                    }
                }

                draw->AddCircleFilled(ImVec2(center.x - radius * 0.35f, center.y - radius * 0.38f), radius * 0.22f, IM_COL32(255, 255, 255, 70), 24);
                drewPicture = true;
            }

            if (!drewPicture)
            {
                const float iconSize = tile * (type == VxAssetType::Folder ? 0.72f : 0.5f);
                Theme::DrawIcon(draw, VertexAssetBrowser::TypeIcon(type),
                                ImVec2(thumbMin.x + (tile - iconSize) * 0.5f, thumbMin.y + (tile - iconSize) * 0.5f), iconSize, color);
            }

            if (type != VxAssetType::Folder)
            {
                draw->AddRectFilled(ImVec2(thumbMin.x + 6.0f, thumbMax.y - 2.0f), ImVec2(thumbMax.x - 6.0f, thumbMax.y), color, 1.0f);
            }

            const std::string label = Fit(entry.name, cellWidth - 6.0f);
            const float textWidth = ImGui::CalcTextSize(label.c_str()).x;
            draw->AddText(ImVec2(min.x + (cellWidth - textWidth) * 0.5f, thumbMax.y + 5.0f), chosen ? Theme::TextColor : ImGui::GetColorU32(ImGuiCol_Text), label.c_str());

            // Pre-visualizacao: segure o mouse em cima.
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal) && !ImGui::IsMouseDragging(ImGuiMouseButton_Left))
            {
                ImGui::BeginTooltip();
                ImGui::TextUnformatted(entry.name.c_str());
                ImGui::TextDisabled("%s  ·  %s", VertexAssetBrowser::TypeName(type), entry.relativePath.c_str());

                if (type == VxAssetType::Texture)
                {
                    if (const Texture* texture = assets.LoadTexture(entry.relativePath, true))
                    {
                        const float big = 220.0f;
                        const float w = static_cast<float>(std::max(1, texture->GetWidth()));
                        const float h = static_cast<float>(std::max(1, texture->GetHeight()));
                        const float fit = big / std::max(w, h);
                        ImGui::Image(TextureId(texture->GetID()), ImVec2(w * fit, h * fit), ImVec2(0, 1), ImVec2(1, 0));
                        ImGui::TextDisabled("%d x %d pixels", texture->GetWidth(), texture->GetHeight());
                    }
                }
                else if (type == VxAssetType::Model)
                {
                    if (const Vertex::RenderTarget* thumb = ModelThumbnail(entry.relativePath))
                    {
                        ImGui::Image(TextureId(thumb->GetColorTexture()), ImVec2(200, 200), ImVec2(0, 1), ImVec2(1, 0));
                    }

                    if (const Vertex::Model* model = assets.LoadModel(entry.relativePath))
                    {
                        const Vertex::Vector3 size = model->GetSize();
                        ImGui::TextDisabled("%zu triângulos  ·  %zu partes  ·  %.2f x %.2f x %.2f m%s", model->GetTriangleCount(), model->parts.size(),
                                            size.x, size.y, size.z, model->animation ? "  ·  com esqueleto" : "");
                    }
                }

                if (!entry.isFolder)
                {
                    std::error_code error;
                    const std::uintmax_t bytes = fs::file_size(ToPath(project.ToAbsolute(entry.relativePath)), error);
                    if (!error) ImGui::TextDisabled("%s", HumanSize(bytes).c_str());
                    ImGui::TextDisabled("Arraste para a cena, a hierarquia ou o inspetor.");
                }

                ImGui::EndTooltip();
            }

            ImGui::PopID();

            if (++column < columns) ImGui::SameLine();
            else column = 0;
        }

        if (column != 0)
        {
            ImGui::NewLine();
        }
    }

    // =====================================================================
    // Painel
    // =====================================================================

    void EditorApp::DrawAssets()
    {
        thumbsThisFrame = 0;
        const bool visible = PanelBegin("Assets");

        if (!visible)
        {
            PanelEnd("Assets");
            return;
        }

        if (!project.IsOpen())
        {
            ImGui::TextDisabled("Abra um projeto.");
            PanelEnd("Assets");
            return;
        }

        // Arquivos novos aparecem sozinhos (relista a cada 2 s).
        assetRefreshTimer += ImGui::GetIO().DeltaTime;

        if (assetRefreshTimer > 2.0f)
        {
            RefreshAssets();
            materialLooks.clear();
        }

        if (assetHistory.empty())
        {
            assetHistory.push_back(assetFolder);
            assetHistoryIndex = 0;
        }

        std::string open;    // pasta a abrir (depois de desenhar)
        std::string action;  // arquivo a usar (duplo clique)
        const fs::path currentFolder = ToPath(project.ToAbsolute(assetFolder.empty() ? std::string(".") : assetFolder));

        // ---- Barra: Adicionar, Importar, Salvar tudo, voltar/avancar, caminho ----
        VertexToolbar::BeginInline("barraConteudo");

        if (VertexButton("Adicionar", VxButtonStyle::Primary, VxIcon::Plus))
        {
            VertexContextMenu::OpenPopup("adicionarAsset");
        }

        ImGui::SameLine();

        if (VertexButton("Importar", VxButtonStyle::Secondary, VxIcon::Import))
        {
            ShowFileDialog(DialogKind::ImportAssets);
        }

        ImGui::SetItemTooltip("Copia arquivos do computador para esta pasta (ou arraste-os para a janela)");
        ImGui::SameLine();

        if (VertexButton("Salvar tudo", VxButtonStyle::Secondary, VxIcon::Save, dirty))
        {
            SaveScene();
        }

        ImGui::SameLine();
        VertexToolbar::Separator();

        const bool canBack = assetHistoryIndex > 0;
        const bool canForward = assetHistoryIndex + 1 < static_cast<int>(assetHistory.size());

        if (VertexToolbar::Button("##voltar", VxIcon::ArrowLeft, "Voltar", false, canBack))
        {
            --assetHistoryIndex;
            OpenAssetFolder(assetHistory[static_cast<size_t>(assetHistoryIndex)], false);
        }

        if (VertexToolbar::Button("##avancar", VxIcon::ArrowRight, "Avançar", false, canForward))
        {
            ++assetHistoryIndex;
            OpenAssetFolder(assetHistory[static_cast<size_t>(assetHistoryIndex)], false);
        }

        // Caminho clicavel: Conteudo > Assets > Models
        if (VertexButton((project.name + "##raiz").c_str(), VxButtonStyle::Ghost, VxIcon::Project))
        {
            open = "#raiz";
        }

        if (!assetFolder.empty())
        {
            std::string accumulated;
            size_t start = 0;

            while (start <= assetFolder.size())
            {
                size_t slash = assetFolder.find('/', start);
                if (slash == std::string::npos) slash = assetFolder.size();
                const std::string piece = assetFolder.substr(start, slash - start);
                accumulated += (accumulated.empty() ? "" : "/") + piece;
                ImGui::SameLine(0.0f, 0.0f);
                VertexIcon(VxIcon::ChevronRight, ImGui::GetFrameHeight() * 0.7f, Theme::Muted);
                ImGui::SameLine(0.0f, 0.0f);
                ImGui::PushID(accumulated.c_str());
                if (VertexButton(piece.c_str(), VxButtonStyle::Ghost)) open = accumulated;
                ImGui::PopID();
                start = slash + 1;
            }
        }

        // ---- direita: busca, filtro, grade/lista, tamanho ----
        const float rightWidth = 230.0f + 130.0f + ImGui::GetFrameHeight() * 2.0f + (settings.assetGrid ? 70.0f : 0.0f) + 24.0f;
        ImGui::SameLine();
        VertexToolbar::AlignRight(rightWidth);
        Theme::SearchField("##buscaAssets", assetFilter, sizeof(assetFilter), "Buscar no projeto...", 230.0f);
        ImGui::SameLine();

        std::vector<const char*> filterNames;
        for (int i = 0; i < VertexAssetBrowser::FilterCount(); ++i) filterNames.push_back(VertexAssetBrowser::FilterName(i));
        VertexToolbar::Combo("##filtroAssets", settings.assetFilter, filterNames.data(), static_cast<int>(filterNames.size()), 130.0f);

        int view = settings.assetGrid ? 0 : 1;
        const VxTabItem viewItems[] = { { "Grade", VxIcon::GridView, "Miniaturas" }, { "Lista", VxIcon::ListView, "Lista com detalhes" } };

        if (VertexTab("vistaAssets", viewItems, 2, view, true))
        {
            settings.assetGrid = view == 0;
        }

        if (settings.assetGrid)
        {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(70.0f);
            ImGui::SliderFloat("##tamanhoMiniatura", &settings.assetThumbSize, 48.0f, 128.0f, "");
            ImGui::SetItemTooltip("Tamanho das miniaturas");
        }

        VertexToolbar::EndInline();

        // Menu Adicionar.
        if (VertexContextMenu::BeginPopup("adicionarAsset"))
        {
            if (VertexContextMenu::Item("Pasta", VxIcon::Folder))
            {
                std::error_code error;
                const fs::path created = FreeName(currentFolder, "Nova pasta", "");
                fs::create_directories(created, error);
                RefreshAssets();
                renamingAsset = project.ToRelative(FromPath(created));
                std::snprintf(assetRenameBuffer, sizeof(assetRenameBuffer), "%s", FromPath(created.filename()).c_str());
            }

            if (VertexContextMenu::Item("Script Lua", VxIcon::Script))
            {
                const std::string created = CreateScriptFile(FromPath(FreeName(currentFolder, "NovoScript", ".lua").stem()));
                if (!created.empty()) Notify("Script criado: " + created, VxNotifyKind::Success);
                RefreshAssets();
            }

            if (VertexContextMenu::Item("Cena vazia", VxIcon::Scene))
            {
                const fs::path created = FreeName(currentFolder, "Nova cena", ".vscene");
                Vertex::Scene empty;

                if (Vertex::SceneSerializer::SaveScene(empty, FromPath(created)))
                {
                    Notify("Cena criada: " + FromPath(created.filename()), VxNotifyKind::Success);
                    previewAsset = project.ToRelative(FromPath(created));
                }

                RefreshAssets();
            }

            if (VertexContextMenu::Item("Material novo", VxIcon::Material))
            {
                std::string created;
                if (CreateMaterialAsset(assetFolder, &created)) OpenMaterialNow(created);
            }

            if (VertexContextMenu::Item("Script visual (blocos)", VxIcon::Link))
            {
                std::string created;
                if (CreateGraphAsset(assetFolder, &created)) OpenGraphEditor(created);
            }

            if (VertexContextMenu::Item("Tela de UI (menu ou HUD)", VxIcon::Layout))
            {
                std::string created;
                if (CreateUIAsset(assetFolder, &created)) OpenUIEditor(created);
            }

            Vertex::GameObject* selected = GetSelected();

            if (VertexContextMenu::Item(selected ? "Material (do objeto selecionado)" : "Material (selecione um objeto)", VxIcon::Material, nullptr,
                                        selected != nullptr) && selected)
            {
                SaveMaterialAsset(*selected, assetFolder);
            }

            VertexContextMenu::Separator();

            if (VertexContextMenu::Item("Importar arquivos...", VxIcon::Import))
            {
                ShowFileDialog(DialogKind::ImportAssets);
            }

            VertexContextMenu::End();
        }

        // ---- Esquerda: arvore de pastas ----
        ImGui::BeginChild("pastas", ImVec2(210.0f, 0.0f), ImGuiChildFlags_ResizeX | ImGuiChildFlags_Borders);

        {
            const ImVec2 cursor = ImGui::GetCursorScreenPos();
            ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
            if (assetFolder.empty()) flags |= ImGuiTreeNodeFlags_Selected;
            const std::string label = std::string(Theme::IconGap()) + "Conteúdo##raiz";
            const bool rootOpen = ImGui::TreeNodeEx(label.c_str(), flags);
            Theme::TreeNodeIcon(cursor, VxIcon::Project, Theme::Accent);

            if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
            {
                open = "#raiz";
            }

            if (rootOpen)
            {
                DrawAssetFolderTree("", 0);
                ImGui::TreePop();
            }
        }

        ImGui::EndChild();
        ImGui::SameLine();

        // ---- Direita: arquivos ----
        ImGui::BeginChild("arquivos", ImVec2(0.0f, -ImGui::GetTextLineHeightWithSpacing()), ImGuiChildFlags_Borders);

        // Com busca: o projeto inteiro. Sem busca: a pasta aberta. Depois o filtro de tipo.
        std::vector<AssetEntry> shown;
        const bool searching = assetFilter[0] != '\0';

        if (searching)
        {
            for (const std::string& path : assetAllFiles)
            {
                const std::string name = FromPath(ToPath(path).filename());

                if (Theme::Matches(name.c_str(), assetFilter) &&
                    VertexAssetBrowser::PassesFilter(VertexAssetBrowser::Classify(path, false), settings.assetFilter))
                {
                    AssetEntry found;
                    found.name = name;
                    found.relativePath = path;
                    shown.push_back(found);
                    if (shown.size() >= 500) break;
                }
            }

            assetFound = static_cast<int>(shown.size());
        }
        else
        {
            for (const AssetEntry& entry : assetEntries)
            {
                if (VertexAssetBrowser::PassesFilter(VertexAssetBrowser::Classify(entry.relativePath, entry.isFolder), settings.assetFilter))
                {
                    shown.push_back(entry);
                }
            }
        }

        if (settings.assetGrid) DrawAssetGrid(shown, open, action);
        else DrawAssetList(shown, open, action);

        if (shown.empty())
        {
            ImGui::TextDisabled(searching ? "Nada encontrado." : "Pasta vazia. Arraste arquivos do computador para cá ou use Importar.");
        }

        // Clique no vazio: menu de criar; clique esquerdo no vazio tira a escolha.
        if (VertexContextMenu::BeginWindow("##menuPasta"))
        {
            if (VertexContextMenu::Item("Nova pasta", VxIcon::Folder))
            {
                std::error_code error;
                fs::create_directories(FreeName(currentFolder, "Nova pasta", ""), error);
                RefreshAssets();
            }

            if (VertexContextMenu::Item("Importar arquivos...", VxIcon::Import)) ShowFileDialog(DialogKind::ImportAssets);
            if (VertexContextMenu::Item("Atualizar", VxIcon::Rotate)) RefreshAssets();
            VertexContextMenu::End();
        }

        if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsAnyItemHovered())
        {
            previewAsset.clear();
        }

        // F2 e Delete no navegador (com ele em foco).
        if (ImGui::IsWindowFocused() && !previewAsset.empty() && !ImGui::GetIO().WantTextInput)
        {
            if (ImGui::IsKeyPressed(ImGuiKey_F2, false))
            {
                renamingAsset = previewAsset;
                std::snprintf(assetRenameBuffer, sizeof(assetRenameBuffer), "%s", FromPath(ToPath(previewAsset).filename()).c_str());
            }

            if (ImGui::IsKeyPressed(ImGuiKey_Delete, false)) deletingAsset = previewAsset;
        }

        ImGui::EndChild();

        // ---- Rodape: quantos itens e o escolhido ----
        if (searching)
        {
            ImGui::TextDisabled("%zu resultado(s) para \"%s\"%s", shown.size(), assetFilter, shown.size() >= 500 ? " (mostrando 500)" : "");
        }
        else if (!previewAsset.empty())
        {
            std::error_code error;
            const std::uintmax_t bytes = fs::file_size(ToPath(project.ToAbsolute(previewAsset)), error);
            ImGui::TextDisabled("%zu itens  ·  %s  (%s)", shown.size(), previewAsset.c_str(), error ? "pasta" : HumanSize(bytes).c_str());
        }
        else
        {
            ImGui::TextDisabled("%zu itens", shown.size());
        }

        // ---- Renomear (janela pequena) ----
        if (!renamingAsset.empty())
        {
            VertexModal::Open("renomearAsset");
        }

        if (VertexModal::Begin("renomearAsset", "Renomear"))
        {
            if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
            ImGui::SetNextItemWidth(320.0f);
            const bool enter = ImGui::InputText("##novoNome", assetRenameBuffer, sizeof(assetRenameBuffer), ImGuiInputTextFlags_EnterReturnsTrue);
            ImGui::Spacing();

            if (VertexButton("Renomear", VxButtonStyle::Primary, VxIcon::None, true, 110.0f) || enter)
            {
                const std::string name = VxValidate::Name(assetRenameBuffer);
                const fs::path from = ToPath(project.ToAbsolute(renamingAsset));
                const fs::path to = from.parent_path() / ToPath(name);
                std::error_code error;

                if (name.empty() || name.find_first_of("/\\:*?\"<>|") != std::string::npos)
                {
                    Notify("Nome inválido", VxNotifyKind::Warning);
                }
                else if (fs::exists(to, error) && to != from)
                {
                    Notify("Já existe um arquivo com esse nome", VxNotifyKind::Warning);
                }
                else
                {
                    fs::rename(from, to, error);
                    if (error) Notify("Não foi possível renomear: " + error.message(), VxNotifyKind::Error);
                    else { previewAsset = project.ToRelative(FromPath(to)); OnAssetMoved(renamingAsset, previewAsset); }
                    renamingAsset.clear();
                    RefreshAssets();
                    VertexModal::Close();
                }
            }

            ImGui::SameLine();

            if (VertexButton("Cancelar", VxButtonStyle::Secondary, VxIcon::None, true, 110.0f) || ImGui::IsKeyPressed(ImGuiKey_Escape, false))
            {
                renamingAsset.clear();
                VertexModal::Close();
            }

            VertexModal::End();
        }

        // ---- Apagar (confirmacao) ----
        if (!deletingAsset.empty())
        {
            VertexModal::Open("apagarAsset");
        }

        const std::string question = "Apagar \"" + deletingAsset + "\" do disco?\nIsso não pode ser desfeito pelo Ctrl+Z.";
        const VxModalResult answer = VertexModal::Confirm("apagarAsset", "Apagar arquivo", question.c_str(), "Apagar", "Cancelar", true);

        if (answer == VxModalResult::Ok)
        {
            std::error_code error;
            fs::remove_all(ToPath(project.ToAbsolute(deletingAsset)), error);
            if (error) Notify("Não foi possível apagar: " + error.message(), VxNotifyKind::Error);
            else { Notify("Apagado: " + deletingAsset, VxNotifyKind::Success); OnAssetDeleted(deletingAsset); }
            if (previewAsset == deletingAsset) previewAsset.clear();
            deletingAsset.clear();
            RefreshAssets();
        }
        else if (answer == VxModalResult::Cancel)
        {
            deletingAsset.clear();
        }

        // ---- Abrir pasta / usar arquivo ----
        if (action.rfind("#pasta:", 0) == 0)
        {
            open = action.substr(7);
            action.clear();
        }

        if (!open.empty())
        {
            OpenAssetFolder(open == "#raiz" ? std::string() : open);
        }

        if (!action.empty())
        {
            const VxAssetType type = VertexAssetBrowser::Classify(action, false);

            if (type == VxAssetType::Scene)
            {
                RunAfterUnsavedCheck([this, action]() { OpenScene(action); });
            }
            else if (type == VxAssetType::Prefab)
            {
                pendingPrefabOpen = action;   // dois cliques: abre o prefab para editar (como na Unity)
            }
            else if (type == VxAssetType::Model)
            {
                SpawnAsset(action, nullptr);
            }
            else if (type == VxAssetType::Texture)
            {
                if (Vertex::GameObject* selected = GetSelected()) ApplyTexture(*selected, action);
            }
            else if (type == VxAssetType::Material)
            {
                OpenMaterialEditor(action);   // dois cliques: abre no Editor de Material
            }
            else if (type == VxAssetType::UIScreen)
            {
                OpenUIEditor(action);         // dois cliques: abre no Editor de UI
            }
            else if (type == VxAssetType::VisualScript)
            {
                OpenGraphEditor(action);      // dois cliques: abre no Script Visual
            }
            else
            {
                const std::string url = "file:///" + FromPath(ToPath(project.ToAbsolute(action)).lexically_normal());
                SDL_OpenURL(url.c_str());
            }
        }

        PanelEnd("Assets");
    }
}
