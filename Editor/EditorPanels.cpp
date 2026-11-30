// Paineis do editor: Hierarquia, Inspetor, Assets e Console.

#include "EditorApp.h"
#include "Scenes/Prefabs.h"
#include "EditorTheme.h"

#include "EditorConsole.h"
#include "EditorPaths.h"
#include "EditorPicking.h"

#include "Core/FileSystem.h"
#include "Rendering/Model.h"
#include "Scenes/SceneSerializer.h"

#include <imgui.h>
#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>

namespace fs = std::filesystem;

namespace VertexEditor
{
    namespace
    {

        constexpr const char* ObjectPayload = "VTX_OBJ";
        constexpr const char* AssetPayload = "VTX_ASSET";

        void CopyText(char* buffer, size_t size, const std::string& text)
        {
            const size_t count = std::min(size - 1, text.size());
            std::memcpy(buffer, text.data(), count);
            buffer[count] = '\0';
        }

        // Caminho de asset arrastado do painel Assets ("" se nao for).
        std::string AcceptAsset()
        {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(AssetPayload))
            {
                return std::string(static_cast<const char*>(payload->Data));
            }

            return std::string();
        }

        struct ObjectLook
        {
            Theme::Icon icon;
            ImU32 color;
        };

        // Icone do objeto na hierarquia, pelo que ele tem.
        ObjectLook LookOf(const Vertex::GameObject& object)
        {
            using Kind = Vertex::MeshSource::Kind;
            using Theme::Icon;

            if (!object.GetPrefabSource().empty()) return { Icon::Prefab, IM_COL32(100, 180, 255, 255) };
            if (object.HasVehicle()) return { Icon::Car, IM_COL32(255, 120, 90, 255) };
            if (object.HasTerrain()) return { Icon::Terrain, IM_COL32(110, 205, 120, 255) };
            if (object.HasWater()) return { Icon::Water, IM_COL32(90, 180, 255, 255) };
            if (object.HasLight())
            {
                return { object.GetLight().type == Vertex::LightType::Spot ? Icon::Spot : Icon::Light, IM_COL32(255, 210, 90, 255) };
            }
            if (object.HasParticles()) return { Icon::Particles, IM_COL32(255, 160, 80, 255) };
            if (object.HasJoint()) return { Icon::Joint, IM_COL32(190, 170, 255, 255) };

            switch (object.GetMeshSource().kind)
            {
            case Kind::Model: return { Icon::Model, IM_COL32(110, 185, 255, 255) };
            case Kind::Cube: return { Icon::Cube, Theme::Silver };
            case Kind::Sphere: return { Icon::Sphere, Theme::Silver };
            case Kind::Plane: return { Icon::Plane, Theme::Silver };
            case Kind::Cylinder: return { Icon::Cylinder, Theme::Silver };
            case Kind::Triangle: return { Icon::Triangle, Theme::Silver };
            case Kind::Custom: return { Icon::Cube, Theme::Silver };
            default: break;
            }

            if (!object.GetScript().empty()) return { Icon::Script, IM_COL32(255, 225, 110, 255) };
            return { Icon::Empty, Theme::Muted };
        }

        void SelectionColors()
        {
            ImGui::PushStyleColor(ImGuiCol_Header, ImGui::ColorConvertU32ToFloat4(Theme::Selection));
            ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImGui::ColorConvertU32ToFloat4(Theme::SelectionHover));
            ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImGui::ColorConvertU32ToFloat4(Theme::Selection));
        }

        ImTextureID TextureId(const Texture* texture)
        {
            return static_cast<ImTextureID>(static_cast<std::uintptr_t>(texture ? texture->GetID() : 0));
        }
    }

    // =====================================================================
    // Hierarquia
    // =====================================================================

    void EditorApp::DrawCreateMenuItems(Vertex::GameObject* parent)
    {
        if (ImGui::MenuItem("Objeto vazio")) CreatePrimitive("empty", parent);
        if (ImGui::MenuItem("Cubo")) CreatePrimitive("cube", parent);
        if (ImGui::MenuItem("Esfera")) CreatePrimitive("sphere", parent);
        if (ImGui::MenuItem("Plano")) CreatePrimitive("plane", parent);
        if (ImGui::MenuItem("Cilindro")) CreatePrimitive("cylinder", parent);
        if (ImGui::MenuItem("Terreno")) CreatePrimitive("terrain", parent);
        if (ImGui::MenuItem("Água (lago)")) CreatePrimitive("water", parent);
        if (ImGui::MenuItem("Carro (veículo)")) CreatePrimitive("car", parent);
        ImGui::Separator();
        if (ImGui::MenuItem("Luz pontual (lâmpada)")) CreatePrimitive("pointlight", parent);
        if (ImGui::MenuItem("Spot (lanterna)")) CreatePrimitive("spotlight", parent);
        if (ImGui::MenuItem("Sonda de luz (luz indireta)")) CreatePrimitive("lightprobe", parent);
        ImGui::Separator();

        if (ImGui::BeginMenu("Efeito de partículas"))
        {
            if (ImGui::MenuItem("Fogo")) CreatePrimitive("particles:fogo", parent);
            if (ImGui::MenuItem("Fumaça")) CreatePrimitive("particles:fumaca", parent);
            if (ImGui::MenuItem("Faíscas")) CreatePrimitive("particles:faiscas", parent);
            if (ImGui::MenuItem("Chuva")) CreatePrimitive("particles:chuva", parent);
            if (ImGui::MenuItem("Explosão")) CreatePrimitive("particles:explosao", parent);
            if (ImGui::MenuItem("Magia")) CreatePrimitive("particles:magia", parent);
            ImGui::EndMenu();
        }

        ImGui::Separator();
        ImGui::TextDisabled("Modelos e prefabs: arraste do painel Assets.");
    }

    void EditorApp::DrawHierarchy()
    {
        const bool hierarchyOpen = PanelBegin("Hierarchy");

        if (!hierarchyOpen)
        {
            PanelEnd("Hierarchy");
            return;
        }

        if (!project.IsOpen())
        {
            ImGui::TextDisabled("Abra um projeto.");
            PanelEnd("Hierarchy");
            return;
        }

        if (Theme::IconButton(Theme::Icon::Plus, "Criar", false, Theme::AccentBright))
        {
            ImGui::OpenPopup("criar");
        }

        if (ImGui::BeginPopup("criar"))
        {
            DrawCreateMenuItems(nullptr);
            ImGui::EndPopup();
        }

        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%zu objetos", scene.GetGameObjectCount());

        Theme::SearchField("##buscaHierarquia", hierarchyFilter, sizeof(hierarchyFilter), "Buscar objeto...",
                           ImGui::GetContentRegionAvail().x);
        const bool filtering = hierarchyFilter[0] != '\0';

        ImGui::Separator();

        ImGui::BeginChild("arvore");
        SelectionColors(); // linha escolhida em azul da logo

        // Filhos de cada objeto (a cena guarda so o pai de cada um).
        ChildMap children;
        std::vector<Vertex::GameObject*> roots;

        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
        {
            Vertex::GameObject* object = scene.GetGameObject(i);

            if (!object)
            {
                continue;
            }

            if (object->GetParent())
            {
                children[object->GetParent()].push_back(object);
            }
            else
            {
                roots.push_back(object);
            }
        }

        deferredAction = nullptr;
        hierarchyOrderPrevious = std::move(hierarchyOrder);
        hierarchyOrder.clear();

        // A camera do jogo fica sempre no topo da lista.
        if (Theme::Matches("Câmera do jogo", hierarchyFilter))
        {
            ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth;

            if (cameraSelected)
            {
                flags |= ImGuiTreeNodeFlags_Selected;
            }

            const ImVec2 cursor = ImGui::GetCursorScreenPos();
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(Theme::AccentBright));
            ImGui::TreeNodeEx("##cameraDoJogo", flags, "%sCâmera do jogo", Theme::IconGap());
            ImGui::PopStyleColor();
            Theme::TreeNodeIcon(cursor, Theme::Icon::Camera, Theme::AccentBright);

            if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
            {
                SelectGameCamera();
            }
        }

        if (filtering)
        {
            // Busca: lista simples com todos os objetos que batem (sem arvore).
            const ChildMap none;
            int found = 0;

            for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
            {
                Vertex::GameObject* object = scene.GetGameObject(i);

                if (object && Theme::Matches(object->GetName(), hierarchyFilter))
                {
                    DrawHierarchyNode(*object, none);
                    ++found;
                }
            }

            hierarchyFound = found;

            if (found == 0)
            {
                ImGui::TextDisabled("Nenhum objeto com \"%s\".", hierarchyFilter);
            }
        }
        else
        {
            for (Vertex::GameObject* root : roots)
            {
                DrawHierarchyNode(*root, children);
            }
        }

        // Espaco vazio embaixo: soltar aqui tira o objeto do pai;
        // clicar tira a selecao; botao direito cria objetos.
        const ImVec2 rest = ImGui::GetContentRegionAvail();
        ImGui::InvisibleButton("##vazio", ImVec2(std::max(rest.x, 1.0f), std::max(rest.y, 40.0f)));

        if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
        {
            Select(nullptr);
        }

        if (ImGui::BeginDragDropTarget())
        {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(ObjectPayload))
            {
                const std::uint64_t id = *static_cast<const std::uint64_t*>(payload->Data);

                deferredAction = [this, id]()
                {
                    for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
                    {
                        if (scene.GetGameObject(i)->GetId() == id)
                        {
                            Reparent(*scene.GetGameObject(i), nullptr);
                            break;
                        }
                    }
                };
            }

            const std::string asset = AcceptAsset();

            if (!asset.empty())
            {
                deferredAction = [this, asset]() { SpawnAsset(asset, nullptr); };
            }

            ImGui::EndDragDropTarget();
        }

        if (ImGui::BeginPopupContextItem("criarVazio"))
        {
            DrawCreateMenuItems(nullptr);
            ImGui::EndPopup();
        }

        ImGui::PopStyleColor(3);
        ImGui::EndChild();

        // Mudancas na cena so depois de percorrer a arvore.
        if (deferredAction)
        {
            std::function<void()> action = std::move(deferredAction);
            deferredAction = nullptr;
            action();
        }

        PanelEnd("Hierarchy");
    }

    void EditorApp::DrawHierarchyNode(Vertex::GameObject& object, const ChildMap& children)
    {
        const std::uint64_t id = object.GetId();
        const auto found = children.find(&object);
        const bool hasChildren = found != children.end() && !found->second.empty();
        const bool isSelected = IsSelected(id);
        hierarchyOrder.push_back(id);

        ImGui::PushID(static_cast<int>(id));

        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;

        if (!hasChildren)
        {
            flags |= ImGuiTreeNodeFlags_Leaf;
        }

        if (isSelected)
        {
            flags |= ImGuiTreeNodeFlags_Selected;
        }

        // Abre o caminho ate o selecionado (ex.: clicou numa parte na cena).
        if (hasChildren && selectedId != 0)
        {
            if (Vertex::GameObject* selected = GetSelected())
            {
                if (selected != &object && EditorPicking::IsDescendantOf(*selected, object))
                {
                    ImGui::SetNextItemOpen(true);
                }
            }
        }

        const bool renaming = renamingId == id;
        const bool inactive = !object.IsActiveInHierarchy();

        // Partes de uma copia de prefab: nome em azul (como na Unity).
        const bool inPrefab = !inactive && Vertex::Prefabs::FindInstanceRoot(object) != nullptr;

        if (inactive)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        }
        else if (inPrefab)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.55f, 0.78f, 1.0f, 1.0f));
        }

        const ImVec2 cursor = ImGui::GetCursorScreenPos();
        const float rightEdge = cursor.x + ImGui::GetContentRegionAvail().x;
        ImGui::SetNextItemAllowOverlap(); // o olho fica por cima da linha
        const bool open = ImGui::TreeNodeEx("##no", flags, "%s%s", Theme::IconGap(), renaming ? "" : object.GetName());

        if (inactive || inPrefab)
        {
            ImGui::PopStyleColor();
        }

        {
            const ObjectLook look = LookOf(object);
            const ImU32 color = inactive ? ((look.color & 0x00FFFFFF) | 0x66000000) : look.color;
            Theme::TreeNodeIcon(cursor, look.icon, color);
        }

        if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen())
        {
            const ImGuiIO& io = ImGui::GetIO();

            if (io.KeyCtrl)
            {
                ToggleSelection(&object);   // Ctrl: junta ou tira
            }
            else if (io.KeyShift && selectedId != 0)
            {
                // Shift: do principal ate este, na ordem da lista.
                const auto from = std::find(hierarchyOrderPrevious.begin(), hierarchyOrderPrevious.end(), selectedId);
                const auto to = std::find(hierarchyOrderPrevious.begin(), hierarchyOrderPrevious.end(), id);

                if (from != hierarchyOrderPrevious.end() && to != hierarchyOrderPrevious.end())
                {
                    const auto first = std::min(from, to);
                    const auto last = std::max(from, to);

                    for (auto it = first; it <= last; ++it)
                    {
                        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
                        {
                            if (scene.GetGameObject(i)->GetId() == *it) AddToSelection(scene.GetGameObject(i));
                        }
                    }

                    AddToSelection(&object);
                }
                else
                {
                    Select(&object);
                }
            }
            else
            {
                Select(&object);
            }
        }

        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
        {
            renamingId = id;
            renameFocus = true;
            CopyText(renameBuffer, sizeof(renameBuffer), object.GetName());
        }

        // Arrastar o objeto (para dentro de outro).
        if (ImGui::BeginDragDropSource())
        {
            ImGui::SetDragDropPayload(ObjectPayload, &id, sizeof(id));
            ImGui::Text("%s", object.GetName());
            ImGui::EndDragDropSource();
        }

        if (ImGui::BeginDragDropTarget())
        {
            // Em cima da linha: 1/4 de cima = antes, 1/4 de baixo = depois (mesma pasta),
            // meio = vira filho.
            const ImVec2 rowMin = ImGui::GetItemRectMin();
            const ImVec2 rowMax = ImGui::GetItemRectMax();
            const float y = ImGui::GetIO().MousePos.y;
            const float h = rowMax.y - rowMin.y;
            const int zone = y < rowMin.y + h * 0.28f ? -1 : (y > rowMax.y - h * 0.28f ? 1 : 0);

            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(ObjectPayload, ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect))
            {
                ImDrawList* draw = ImGui::GetWindowDrawList();

                if (zone == 0)
                {
                    draw->AddRect(rowMin, rowMax, Theme::Accent, 3.0f, 0, 1.5f);
                }
                else
                {
                    const float lineY = zone < 0 ? rowMin.y : rowMax.y;
                    draw->AddLine(ImVec2(rowMin.x, lineY), ImVec2(rowMax.x, lineY), Theme::Accent, 2.0f);
                    draw->AddCircleFilled(ImVec2(rowMin.x + 3.0f, lineY), 3.0f, Theme::Accent);
                }

                if (payload->IsDelivery())
                {
                    const std::uint64_t draggedId = *static_cast<const std::uint64_t*>(payload->Data);
                    Vertex::GameObject* target = &object;

                    deferredAction = [this, draggedId, target, zone]()
                    {
                        Vertex::GameObject* dragged = nullptr;

                        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
                        {
                            if (scene.GetGameObject(i)->GetId() == draggedId) dragged = scene.GetGameObject(i);
                        }

                        if (!dragged || dragged == target)
                        {
                            return;
                        }

                        if (zone == 0)
                        {
                            if (!Reparent(*dragged, target))
                            {
                                std::cout << "Aviso: nao da para colocar um objeto dentro dele mesmo ou de um filho dele.\n";
                            }

                            return;
                        }

                        // Reordenar: mesma "pasta" do alvo, antes ou depois dele.
                        if (EditorPicking::IsDescendantOf(*target, *dragged))
                        {
                            std::cout << "Aviso: nao da para colocar um objeto dentro dele mesmo ou de um filho dele.\n";
                            return;
                        }

                        RecordUndo(std::string("Reordenar ") + dragged->GetName());

                        if (dragged->GetParent() != target->GetParent())
                        {
                            const Vertex::Matrix4 world = dragged->GetWorldMatrix();
                            dragged->SetParent(target->GetParent());
                            Vertex::TransformGizmo::ApplyWorldMatrix(*dragged, world);
                        }

                        const int from = scene.IndexOf(dragged);
                        int to = scene.IndexOf(target) + (zone > 0 ? 1 : 0);
                        if (from < to) --to;   // tirar da lista antes desloca o alvo
                        scene.MoveGameObject(dragged, static_cast<size_t>(std::max(to, 0)));
                        dirty = true;
                    };
                }
            }

            const std::string asset = AcceptAsset();

            if (!asset.empty() && Vertex::AssetCache::IsTextureFile(asset))
            {
                Vertex::GameObject* target = &object;
                deferredAction = [this, target, asset]() { ApplyTexture(*target, asset); };
            }
            else if (!asset.empty() && (Vertex::AssetCache::Extension(asset) == ".lua" || Vertex::AssetCache::Extension(asset) == ".vgraph"))
            {
                Vertex::GameObject* target = &object;
                deferredAction = [this, target, asset]() { AssignScript(*target, asset); };
            }

            ImGui::EndDragDropTarget();
        }

        if (VertexContextMenu::BeginItem("menu"))
        {
            if (!IsSelected(id)) Select(&object);

            if (VertexContextMenu::Item("Renomear", VxIcon::Pencil, "F2"))
            {
                renamingId = id;
                renameFocus = true;
                CopyText(renameBuffer, sizeof(renameBuffer), object.GetName());
            }

            if (VertexContextMenu::Item("Duplicar", VxIcon::Copy, "Ctrl+D")) deferredAction = [this]() { DuplicateSelected(); };
            if (VertexContextMenu::Item("Apagar", VxIcon::Trash, "Delete")) deferredAction = [this]() { DeleteSelected(); };
            if (VertexContextMenu::Item("Focar", VxIcon::Search, "F")) FocusSelected();
            VertexContextMenu::Separator();
            if (VertexContextMenu::Item(object.IsActive() ? "Esconder" : "Mostrar", object.IsActive() ? VxIcon::EyeOff : VxIcon::Eye, "H")) commands.Execute("edit.hide");
            if (VertexContextMenu::Item(object.IsLocked() ? "Destravar na cena" : "Travar na cena", object.IsLocked() ? VxIcon::Unlock : VxIcon::Lock, "Ctrl+L")) commands.Execute("edit.lock");
            VertexContextMenu::Separator();

            if (object.GetParent() && VertexContextMenu::Item("Tirar de dentro do pai", VxIcon::ArrowLeft))
            {
                Vertex::GameObject* target = &object;
                deferredAction = [this, target]() { Reparent(*target, nullptr); };
            }

            if (VertexContextMenu::BeginSubmenu("Criar filho", VxIcon::Plus))
            {
                DrawCreateMenuItems(&object);
                VertexContextMenu::EndSubmenu();
            }

            VertexContextMenu::End();
        }

        // Olho: mostra / esconde o objeto (o mesmo que "Ativo" no inspetor).
        {
            const ImVec2 rowMin = ImGui::GetItemRectMin();
            const float rowHeight = ImGui::GetItemRectSize().y;
            const float size = ImGui::GetFontSize();
            const ImVec2 back = ImGui::GetCursorScreenPos();

            ImGui::SetCursorScreenPos(ImVec2(rightEdge - size - 6.0f, rowMin.y));

            if (ImGui::InvisibleButton("##olho", ImVec2(size + 4.0f, rowHeight)))
            {
                const bool active = !object.IsActive();
                RecordUndo(active ? "Mostrar objeto" : "Esconder objeto");
                object.SetActive(active);
            }

            if (options.selfTest && std::string(object.GetName()) == "Carro")
            {
                selfTestEyeX = (ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) * 0.5f;
                selfTestEyeY = (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) * 0.5f;
            }

            const bool hovered = ImGui::IsItemHovered();
            ImGui::SetItemTooltip(object.IsActive() ? "Esconder (desativa o objeto)" : "Mostrar (ativa o objeto)");

            const bool rowHovered = ImGui::IsMouseHoveringRect(rowMin, ImVec2(rightEdge, rowMin.y + rowHeight));
            ImU32 color = 0;

            if (!object.IsActive()) color = hovered ? Theme::Silver : Theme::Muted;              // escondido: sempre visivel
            else if (hovered) color = Theme::AccentBright;
            else if (rowHovered || isSelected) color = (Theme::Muted & 0x00FFFFFF) | 0xAA000000; // so ao passar o mouse

            if (color)
            {
                Theme::DrawIcon(ImGui::GetWindowDrawList(), object.IsActive() ? Theme::Icon::Eye : Theme::Icon::EyeOff,
                                ImVec2(rightEdge - size - 4.0f, rowMin.y + (rowHeight - size) * 0.5f), size, color);
            }

            // Cadeado: travado nao seleciona clicando na cena.
            ImGui::SetCursorScreenPos(ImVec2(rightEdge - size * 2.0f - 12.0f, rowMin.y));

            if (ImGui::InvisibleButton("##cadeado", ImVec2(size + 4.0f, rowHeight)))
            {
                const bool lock = !object.IsLocked();
                RecordUndo(lock ? "Travar objeto" : "Destravar objeto");
                object.SetLocked(lock);
            }

            const bool lockHovered = ImGui::IsItemHovered();
            ImGui::SetItemTooltip(object.IsLocked() ? "Destravar (volta a selecionar clicando na cena)" : "Travar: não seleciona clicando na cena");
            ImU32 lockColor = 0;
            if (object.IsLocked()) lockColor = lockHovered ? Theme::Silver : Theme::WarningColor;
            else if (lockHovered) lockColor = Theme::AccentBright;
            else if (rowHovered) lockColor = (Theme::Muted & 0x00FFFFFF) | 0x88000000;

            if (lockColor)
            {
                Theme::DrawIcon(ImGui::GetWindowDrawList(), object.IsLocked() ? Theme::Icon::Lock : Theme::Icon::Unlock,
                                ImVec2(rightEdge - size * 2.0f - 10.0f, rowMin.y + (rowHeight - size) * 0.5f), size, lockColor);
            }

            ImGui::SetCursorScreenPos(back);
        }

        // Renomear no lugar.
        if (renaming)
        {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(-1.0f);

            if (renameFocus)
            {
                ImGui::SetKeyboardFocusHere();
                renameFocus = false;
            }

            const bool enter = ImGui::InputText("##renomear", renameBuffer, sizeof(renameBuffer),
                                                ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);

            if (ImGui::IsKeyPressed(ImGuiKey_Escape))
            {
                renamingId = 0;
            }
            else if (enter || ImGui::IsItemDeactivated())
            {
                if (renameBuffer[0] != '\0' && std::strcmp(renameBuffer, object.GetName()) != 0)
                {
                    RecordUndo(std::string("Renomear ") + object.GetName());
                    object.SetName(renameBuffer);
                }

                renamingId = 0;
            }
        }

        if (open)
        {
            if (hasChildren)
            {
                for (Vertex::GameObject* child : found->second)
                {
                    DrawHierarchyNode(*child, children);
                }
            }

            ImGui::TreePop();
        }

        ImGui::PopID();
    }

    // =====================================================================
    // Inspetor
    // =====================================================================

    void EditorApp::DrawInspector()
    {
        const bool inspectorOpen = PanelBegin("Inspector");

        if (!inspectorOpen)
        {
            PanelEnd("Inspector");
            return;
        }

        if (IsPlaying())
        {
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.09f, 0.25f, 0.48f, 0.9f));
            ImGui::BeginChild("avisoPlay", ImVec2(0.0f, ImGui::GetTextLineHeightWithSpacing() * 2.0f + 8.0f), ImGuiChildFlags_None);
            ImGui::SetCursorPos(ImVec2(8.0f, 4.0f));
            ImGui::TextUnformatted("MODO PLAY: pode mexer à vontade,");
            ImGui::SetCursorPosX(8.0f);
            ImGui::TextUnformatted("mas tudo volta como era ao parar.");
            ImGui::EndChild();
            ImGui::PopStyleColor();
        }

        if (!project.IsOpen())
        {
            ImGui::TextDisabled("Abra um projeto.");
        }
        else if (cameraSelected)
        {
            DrawCameraInspector();
        }
        else if (Vertex::GameObject* selected = GetSelected())
        {
            DrawObjectInspector(*selected);
        }
        else
        {
            DrawSceneSettings();
        }

        PanelEnd("Inspector");
    }

    void EditorApp::DrawObjectInspector(Vertex::GameObject& object)
    {
        DrawPrefabBar(object);
        ImGui::PushItemWidth(-110.0f);

        // ---- Nome e ativo ----
        bool active = object.IsActive();

        if (ImGui::Checkbox("##ativo", &active))
        {
            RecordUndo(active ? "Ativar objeto" : "Desativar objeto");
            object.SetActive(active);
        }

        ImGui::SetItemTooltip("Ativo (desmarcado = some do jogo)");
        ImGui::SameLine();

        char name[128];
        CopyText(name, sizeof(name), object.GetName());
        ImGui::SetNextItemWidth(-1.0f);

        if (ImGui::InputText("##nome", name, sizeof(name)) && name[0] != '\0')
        {
            object.SetName(name);
        }

        TrackLastItem("Renomear");

        bool shadows = object.GetCastShadows();

        if (ImGui::Checkbox("Projeta sombra", &shadows))
        {
            RecordUndo("Sombra");
            object.SetCastShadows(shadows);
        }

        if (object.GetParent())
        {
            ImGui::SameLine();
            ImGui::TextDisabled("  filho de: %s", object.GetParent()->GetName());
        }

        // ---- Terreno: primeiro (pinceis e camadas sao o que mais se usa) ----
        if (object.HasTerrain())
        {
            DrawTerrainComponent(object);
        }

        if (object.HasWater())
        {
            DrawWaterInspector(object);
        }

        // Terreno e agua: o resto comeca fechado.
        const bool special = object.HasTerrain() || object.HasWater();

        // ---- Transform ----
        {
            VxComponentAction action = VxComponentAction::None;

            if (VertexInspector::BeginComponent("Transform", VxIcon::Move, (special ? 0u : VxComponent_DefaultOpen) | VxComponent_Resettable, &action))
            {
                Vertex::Transform& transform = object.GetTransform();

                if (VertexProperty::Begin("##transform"))
                {
                    VertexProperty::Vec3("Posição", &transform.position.x, 0.05f, "%.3f", nullptr, "Metros (eixos do pai)");

                    float degrees[3] = { Vertex::Degrees(transform.rotation.x), Vertex::Degrees(transform.rotation.y), Vertex::Degrees(transform.rotation.z) };

                    if (VertexProperty::Vec3("Rotação", degrees, 0.5f, "%.1f°"))
                    {
                        transform.rotation = Vertex::Vector3(Vertex::Radians(degrees[0]), Vertex::Radians(degrees[1]), Vertex::Radians(degrees[2]));
                    }

                    VertexProperty::Vec3("Escala", &transform.scale.x, 0.02f, "%.3f", &scaleLocked, "Cadeado: muda os três eixos juntos");
                    VertexProperty::End();
                }

                VertexInspector::EndComponent();
            }

            if (action == VxComponentAction::Reset)
            {
                RecordUndo("Zerar transform");
                object.GetTransform().position = Vertex::Vector3(0.0f, 0.0f, 0.0f);
                object.GetTransform().rotation = Vertex::Vector3(0.0f, 0.0f, 0.0f);
                object.GetTransform().scale = Vertex::Vector3(1.0f, 1.0f, 1.0f);
            }
        }

        // ---- Malha ----
        if (Theme::SectionHeader(Theme::Icon::Cube, "Malha", special ? 0 : ImGuiTreeNodeFlags_DefaultOpen))
        {
            using Kind = Vertex::MeshSource::Kind;

            const Vertex::MeshSource source = object.GetMeshSource();
            const char* kinds[] = { "Nenhuma", "Cubo", "Plano", "Esfera", "Cilindro", "Triângulo", "Modelo (arquivo)", "Feita no código" };
            const Kind kindValues[] = { Kind::None, Kind::Cube, Kind::Plane, Kind::Sphere, Kind::Cylinder, Kind::Triangle, Kind::Model, Kind::Custom };
            constexpr int kindCount = 8;   // o ultimo ("Feita no codigo") so aparece, nao se escolhe

            int current = 0;

            for (int i = 0; i < kindCount; ++i)
            {
                if (kindValues[i] == source.kind)
                {
                    current = i;
                }
            }

            if (!object.HasMesh() && source.kind != Kind::Model)
            {
                current = 0;
            }

            if (ImGui::BeginCombo("Tipo", kinds[current]))
            {
                for (int i = 0; i < kindCount - 1; ++i)
                {
                    if (ImGui::Selectable(kinds[i], i == current) && i != current)
                    {
                        RecordUndo("Trocar malha");

                        switch (kindValues[i])
                        {
                        case Kind::None: object.SetMesh(Vertex::Mesh(), Vertex::MeshSource()); break;
                        case Kind::Cube: object.SetPrimitive(Vertex::MeshSource::Cube()); break;
                        case Kind::Plane: object.SetPrimitive(Vertex::MeshSource::Plane()); break;
                        case Kind::Sphere: object.SetPrimitive(Vertex::MeshSource::Sphere()); break;
                        case Kind::Cylinder: object.SetPrimitive(Vertex::MeshSource::Cylinder()); break;
                        case Kind::Triangle: object.SetPrimitive(Vertex::MeshSource::Triangle()); break;
                        case Kind::Model:
                        {
                            // Sem arquivo ainda: fica sem malha ate soltar um modelo aqui.
                            Vertex::MeshSource model = Vertex::MeshSource::FromModel("", "", 0);
                            object.SetMesh(Vertex::Mesh(), model);
                            break;
                        }
                        default: break;
                        }
                    }
                }

                ImGui::EndCombo();
            }

            if (source.kind == Kind::Plane)
            {
                float size = source.size;
                float repeat = source.uvRepeat;

                if (ImGui::DragFloat("Tamanho", &size, 0.1f, 0.1f, 1000.0f, "%.2f"))
                {
                    object.SetPrimitive(Vertex::MeshSource::Plane(size, repeat));
                }

                TrackLastItem("Tamanho do plano");

                if (ImGui::DragFloat("Repetir textura", &repeat, 0.05f, 0.05f, 200.0f, "%.2f"))
                {
                    object.SetPrimitive(Vertex::MeshSource::Plane(size, repeat));
                }

                TrackLastItem("Repetição da textura");
            }
            else if (source.kind == Kind::Sphere)
            {
                int detail[2] = { source.segments, source.rings };

                if (ImGui::DragInt2("Detalhe", detail, 0.2f, 3, 128))
                {
                    object.SetPrimitive(Vertex::MeshSource::Sphere(std::max(detail[0], 3), std::max(detail[1], 2)));
                }

                TrackLastItem("Detalhe da esfera");
            }
            else if (source.kind == Kind::Model)
            {
                char path[512];
                CopyText(path, sizeof(path), source.modelPath.empty() ? std::string("(arraste um modelo do Assets aqui)") : source.modelPath);
                ImGui::BeginDisabled();
                ImGui::InputText("Arquivo", path, sizeof(path), ImGuiInputTextFlags_ReadOnly);
                ImGui::EndDisabled();

                // Soltar um modelo aqui troca a malha (primeira parte).
                if (ImGui::BeginDragDropTarget())
                {
                    const std::string asset = AcceptAsset();

                    if (!asset.empty() && Vertex::AssetCache::IsModelFile(asset))
                    {
                        if (const Vertex::Model* model = assets.LoadModel(asset))
                        {
                            if (!model->parts.empty())
                            {
                                RecordUndo("Trocar modelo");
                                object.SetMesh(model->parts[0].mesh, Vertex::MeshSource::FromModel(asset, model->parts[0].name, 0));
                            }
                        }
                    }

                    ImGui::EndDragDropTarget();
                }

                if (!source.modelPath.empty())
                {
                    if (const Vertex::Model* model = assets.LoadModel(source.modelPath))
                    {
                        if (model->parts.size() > 1)
                        {
                            const int index = std::clamp(source.partIndex, 0, static_cast<int>(model->parts.size()) - 1);

                            if (ImGui::BeginCombo("Parte", model->parts[index].name.c_str()))
                            {
                                for (int i = 0; i < static_cast<int>(model->parts.size()); ++i)
                                {
                                    ImGui::PushID(i);

                                    if (ImGui::Selectable(model->parts[i].name.c_str(), i == index) && i != index)
                                    {
                                        RecordUndo("Trocar parte do modelo");
                                        object.SetMesh(model->parts[i].mesh, Vertex::MeshSource::FromModel(source.modelPath, model->parts[i].name, i));
                                    }

                                    ImGui::PopID();
                                }

                                ImGui::EndCombo();
                            }
                        }
                    }
                }
            }
            else if (source.kind == Kind::Custom)
            {
                ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "Malha montada no código: não vai para o arquivo.");
            }

            if (const Vertex::Mesh* mesh = object.GetMesh())
            {
                ImGui::TextDisabled("%zu vértices, %zu triângulos", mesh->GetVertexCount(), mesh->GetIndexCount() / 3);
            }
        }

        // ---- Material ----
        if (object.HasMesh() && VertexInspector::BeginComponent("Material", VxIcon::Material, special ? 0u : VxComponent_DefaultOpen))
        {
            Vertex::Material& material = object.GetMaterial();
            const std::string linkBefore = material.GetAssetSource();
            const std::string valuesBefore = linkBefore.empty() ? std::string() : MaterialDocument::Serialize(material);

            // Ligado a um .vmat: o arquivo manda (mudar aqui desliga).
            if (!linkBefore.empty())
            {
                const std::string label = "Usa " + linkBefore.substr(linkBefore.find_last_of("/\\") == std::string::npos ? 0 : linkBefore.find_last_of("/\\") + 1);
                VertexLayout::TextColored(label.c_str(), Theme::Accent);
                VertexLayout::Tooltip(linkBefore.c_str());

                if (VertexButton("Editar material", VxButtonStyle::Primary, VxIcon::Pencil))
                {
                    OpenMaterialEditor(linkBefore);
                }

                VertexLayout::SameLine();

                if (VertexButton("Desligar", VxButtonStyle::Ghost, VxIcon::Unlock))
                {
                    RecordUndo("Desligar material");
                    material.SetAssetSource(std::string());
                    MarkDirty();
                }

                VertexLayout::SameLine();

                if (VertexIconButton("##recarregarMaterial", VxIcon::ArrowLeft, "Voltar aos valores do arquivo"))
                {
                    ApplyMaterialAsset(object, linkBefore);
                }

                VertexInspector::Hint("Mudar um valor aqui desliga do arquivo (o objeto passa a ter material próprio).");
            }

            if (VertexProperty::Begin("##material"))
            {
                // Material em arquivo (.vmat): soltar aplica e liga o objeto ao arquivo.
                std::string asset = material.GetAssetSource();

                if (VertexProperty::Asset("Material (.vmat)", asset,
                                          [](const std::string& path) { return VertexAssetBrowser::Classify(path, false) == VxAssetType::Material; },
                                          VxIcon::Material, "(próprio do objeto — solte um .vmat)", "Arraste um material do Navegador de Conteúdo").changed)
                {
                    if (asset.empty()) material.SetAssetSource(std::string());   // o campo ja gravou o desfazer
                    else ApplyMaterialAsset(object, asset, false);
                }

                Vertex::Vector3 color = material.GetBaseColor();
                if (VertexProperty::Color("Cor", &color.x)) material.SetBaseColor(color);

                float metallic = material.GetMetallic();
                if (VertexProperty::Slider("Metálico", metallic, 0.0f, 1.0f)) material.SetMetallic(metallic);

                float roughness = material.GetRoughness();
                if (VertexProperty::Slider("Rugosidade", roughness, 0.0f, 1.0f)) material.SetRoughness(roughness);

                std::string texture = material.GetTextureSource();
                const VxEdit edit = VertexProperty::Texture("Textura", texture,
                                                            material.GetTexture() && material.GetTexture()->IsValid() ? material.GetTexture()->GetID() : 0,
                                                            [](const std::string& path) { return Vertex::AssetCache::IsTextureFile(path); });

                if (edit.changed)
                {
                    if (texture.empty())
                    {
                        material.SetTexture(nullptr);
                        material.SetTextureSource("");
                    }
                    else if (Texture* loaded = assets.LoadTexture(texture, true))
                    {
                        material.SetTexture(loaded);   // o campo ja gravou o desfazer
                        material.SetTextureSource(texture);
                    }
                }

                VertexProperty::End();
            }

            if (material.GetAssetSource().empty() && VertexButton("Salvar como material (.vmat)", VxButtonStyle::Ghost, VxIcon::Save))
            {
                SaveMaterialAsset(object, assetFolder);
            }

            DrawSurfaceInspector(object);

            // Mexeu num valor de um objeto ligado (sem trocar o arquivo): desliga.
            if (!linkBefore.empty() && material.GetAssetSource() == linkBefore && MaterialDocument::Serialize(material) != valuesBefore)
            {
                material.SetAssetSource(std::string());
                Notify(std::string(object.GetName()) + " agora tem material próprio (desligado de " + linkBefore + ")", VxNotifyKind::Info);
            }

            VertexInspector::EndComponent();
        }

        // ---- Colisor ----
        if (Theme::SectionHeader(Theme::Icon::Collider, "Colisor", special ? 0 : ImGuiTreeNodeFlags_DefaultOpen))
        {
            if (!object.HasCollider())
            {
                ImGui::TextDisabled("Sem colisor (a física atravessa o objeto).");

                if (ImGui::Button("+ Caixa"))
                {
                    RecordUndo("Adicionar colisor");

                    if (!object.FitBoxColliderToMesh())
                    {
                        object.SetBoxCollider(Vertex::Vector3(0.5f, 0.5f, 0.5f));
                    }
                }

                ImGui::SameLine();

                if (ImGui::Button("+ Esfera"))
                {
                    RecordUndo("Adicionar colisor");

                    if (!object.FitSphereColliderToMesh())
                    {
                        object.SetSphereCollider(0.5f);
                    }
                }
            }
            else
            {
                Vertex::Collider& collider = object.GetCollider();
                // Ordem do combo = ordem do enum, sem o "None".
                int shape = static_cast<int>(collider.shape) - 1;
                const char* shapes[] = { "Caixa", "Esfera", "Cápsula", "Cilindro", "Malha" };

                if (ImGui::Combo("Forma", &shape, shapes, 5) && shape != static_cast<int>(collider.shape) - 1)
                {
                    RecordUndo("Forma do colisor");
                    const Vertex::Vector3 offset = collider.offset;
                    const bool trigger = collider.isTrigger;

                    switch (shape)
                    {
                    case 0:
                        if (!object.FitBoxColliderToMesh()) object.SetBoxCollider(Vertex::Vector3(0.5f, 0.5f, 0.5f), offset);
                        break;
                    case 1:
                        if (!object.FitSphereColliderToMesh()) object.SetSphereCollider(0.5f, offset);
                        break;
                    case 2:
                        if (!object.FitCapsuleColliderToMesh()) object.SetCapsuleCollider(0.5f, 0.5f, offset);
                        break;
                    case 3:
                        if (!object.FitCylinderColliderToMesh()) object.SetCylinderCollider(0.5f, 0.5f, offset);
                        break;
                    default:
                        if (!object.SetMeshCollider())
                        {
                            std::cout << "Aviso: o colisor de malha precisa de um objeto com malha.\n";
                        }
                        break;
                    }

                    object.SetTrigger(trigger);
                }

                if (collider.shape == Vertex::ColliderShape::Box)
                {
                    Theme::DragVec3("Meio-tamanho", &collider.halfExtents.x, 0.01f, 0.001f, 1000.0f, "%.3f");
                    TrackLastItem("Tamanho do colisor");
                }
                else if (collider.shape == Vertex::ColliderShape::Mesh)
                {
                    ImGui::TextWrapped("Usa os triângulos da malha. Em corpos que se movem, vira o \"casco\" convexo da malha.");
                }
                else
                {
                    ImGui::DragFloat("Raio", &collider.radius, 0.01f, 0.001f, 1000.0f, "%.3f");
                    TrackLastItem("Raio do colisor");

                    if (collider.shape == Vertex::ColliderShape::Capsule || collider.shape == Vertex::ColliderShape::Cylinder)
                    {
                        ImGui::DragFloat("Meia altura", &collider.halfHeight, 0.01f, 0.0f, 1000.0f, "%.3f");
                        TrackLastItem("Altura do colisor");
                    }
                }

                if (collider.shape != Vertex::ColliderShape::Mesh)
                {
                    Theme::DragVec3("Deslocamento", &collider.offset.x, 0.01f, 0.0f, 0.0f, "%.3f");
                    TrackLastItem("Deslocamento do colisor");
                }

                bool trigger = collider.isTrigger;

                if (ImGui::Checkbox("Gatilho (detecta, não bloqueia)", &trigger))
                {
                    RecordUndo("Gatilho");
                    object.SetTrigger(trigger);
                }

                if (object.HasMesh() && collider.shape != Vertex::ColliderShape::Mesh)
                {
                    if (ImGui::SmallButton("Ajustar à malha"))
                    {
                        RecordUndo("Ajustar colisor");

                        switch (collider.shape)
                        {
                        case Vertex::ColliderShape::Box: object.FitBoxColliderToMesh(); break;
                        case Vertex::ColliderShape::Sphere: object.FitSphereColliderToMesh(); break;
                        case Vertex::ColliderShape::Capsule: object.FitCapsuleColliderToMesh(); break;
                        default: object.FitCylinderColliderToMesh(); break;
                        }
                    }

                    ImGui::SameLine();
                }

                if (ImGui::SmallButton("Remover colisor"))
                {
                    RecordUndo("Remover colisor");
                    object.RemoveCollider();
                }
            }
        }

        // ---- Corpo fisico ----
        if (object.HasCollider() && VertexInspector::BeginComponent("Corpo físico", VxIcon::Body, VxComponent_DefaultOpen))
        {
            Vertex::RigidBody& body = object.GetBody();
            int type = static_cast<int>(body.type);
            const char* types[] = { "Static (parado)", "Dynamic (física move)", "Kinematic (código move)", "Character (personagem)" };

            if (VertexProperty::Begin("##corpo"))
            {
                if (VertexProperty::Enum("Tipo", type, types, 4, "Quem move o objeto"))
                {
                    object.SetBodyType(static_cast<Vertex::BodyType>(type));

                    // Personagem sem colisor (ou com caixa): sugere a capsula.
                    if (body.type == Vertex::BodyType::Character && object.GetCollider().shape != Vertex::ColliderShape::Capsule)
                    {
                        if (!object.FitCapsuleColliderToMesh()) object.SetCapsuleCollider(0.4f, 0.5f);
                    }
                }

                if (body.type == Vertex::BodyType::Character)
                {
                    VertexProperty::Float("Degrau máximo", body.stepHeight, 0.01f, 0.0f, 2.0f, "%.2f m");
                    VertexProperty::Slider("Rampa máxima", body.maxSlope, 0.0f, 89.0f, "%.0f°");
                    VertexProperty::Float("Massa", body.mass, 0.5f, 0.001f, 100000.0f, "%.1f kg");
                    VertexProperty::Float("Gravidade (x)", body.gravityScale, 0.02f, -10.0f, 10.0f, "%.2f");
                }
                else if (body.type == Vertex::BodyType::Dynamic)
                {
                    VertexProperty::Float("Massa", body.mass, 0.05f, 0.001f, 100000.0f, "%.2f kg");
                    VertexProperty::Slider("Quique", body.restitution, 0.0f, 1.0f);
                    VertexProperty::Slider("Atrito", body.friction, 0.0f, 2.0f);
                    VertexProperty::Float("Gravidade (x)", body.gravityScale, 0.02f, -10.0f, 10.0f, "%.2f");
                    VertexProperty::Float("Amortecimento", body.linearDamping, 0.01f, 0.0f, 10.0f, "%.2f");
                    VertexProperty::Bool("Travar rotação", body.freezeRotation, "Bom para personagens: a física não tomba o objeto");
                }
                else
                {
                    VertexProperty::Slider("Quique", body.restitution, 0.0f, 1.0f);
                    VertexProperty::Slider("Atrito", body.friction, 0.0f, 2.0f);
                }

                VertexProperty::End();
            }

            if (body.type == Vertex::BodyType::Character)
            {
                VertexInspector::Hint("No script: velocity.x/z para andar, velocity.y para pular.");
            }

            VertexInspector::EndComponent();
        }

        // ---- Luz ----
        if (Theme::SectionHeader(Theme::Icon::Light, "Luz", object.HasLight() ? ImGuiTreeNodeFlags_DefaultOpen : 0))
        {
            if (!object.HasLight())
            {
                ImGui::TextDisabled("Sem luz.");

                if (ImGui::Button("+ Luz pontual"))
                {
                    RecordUndo("Adicionar luz");
                    object.SetLight(Vertex::Light());
                }

                ImGui::SameLine();

                if (ImGui::Button("+ Spot"))
                {
                    RecordUndo("Adicionar luz");
                    Vertex::Light light;
                    light.type = Vertex::LightType::Spot;
                    light.range = 12.0f;
                    light.intensity = 12.0f;
                    object.SetLight(light);
                }
            }
            else
            {
                Vertex::Light light = object.GetLight();
                bool changed = false;

                int type = light.type == Vertex::LightType::Spot ? 1 : 0;
                const char* types[] = { "Pontual (todas as direções)", "Spot (cone para a frente, eixo azul)" };

                if (ImGui::Combo("Tipo##luz", &type, types, 2))
                {
                    RecordUndo("Tipo de luz");
                    light.type = type == 1 ? Vertex::LightType::Spot : Vertex::LightType::Point;
                    object.SetLight(light);
                }

                changed |= ImGui::Checkbox("Acesa", &light.enabled);
                TrackLastItem("Acender luz");
                changed |= ImGui::ColorEdit3("Cor##luz", &light.color.x);
                TrackLastItem("Cor da luz");
                changed |= ImGui::DragFloat("Intensidade##luz", &light.intensity, 0.1f, 0.0f, 1000.0f, "%.1f");
                TrackLastItem("Intensidade da luz");
                changed |= ImGui::DragFloat("Alcance (m)", &light.range, 0.1f, 0.1f, 500.0f, "%.1f");
                TrackLastItem("Alcance da luz");

                if (light.type == Vertex::LightType::Spot)
                {
                    changed |= ImGui::SliderFloat("Abertura (°)", &light.outerAngle, 1.0f, 89.0f, "%.0f");
                    TrackLastItem("Abertura do spot");
                    changed |= ImGui::SliderFloat("Borda suave (°)", &light.innerAngle, 0.0f, light.outerAngle, "%.0f");
                    TrackLastItem("Borda do spot");
                }

                if (changed)
                {
                    object.SetLight(light);
                }

                bool shadows = light.castShadows;

                if (ImGui::Checkbox("Faz sombra", &shadows))
                {
                    RecordUndo("Sombra da luz");
                    light.castShadows = shadows;
                    object.SetLight(light);
                }

                if (light.castShadows)
                {
                    ImGui::SameLine();
                    ImGui::TextDisabled("(até 4 spots e 2 lâmpadas)");
                }

                if (ImGui::SmallButton("Remover luz"))
                {
                    RecordUndo("Remover luz");
                    object.RemoveLight();
                }

                ImGui::TextDisabled("Até 8 luzes ao mesmo tempo (as mais perto da câmera).");
            }
        }

        // ---- Sonda de luz e LOD ----
        DrawLightProbeInspector(object);
        if (object.GetMesh() && !object.HasTerrain() && !object.HasWater()) DrawLodInspector(object);

        // ---- Junta e veiculo (precisam de corpo) ----
        if (object.HasCollider())
        {
            DrawJointInspector(object);
            DrawVehicleInspector(object);
        }

        // ---- Particulas ----
        DrawParticlesInspector(object);

        // ---- Animacao (modelos com esqueleto) ----
        {
            // Modelo animado de onde o animador pode vir.
            std::string animatedModel;
            const Vertex::MeshSource& source = object.GetMeshSource();

            if (!object.HasAnimator() && source.kind == Vertex::MeshSource::Kind::Model)
            {
                const Vertex::Model* model = assets.LoadModel(source.modelPath);

                if (model && model->animation)
                {
                    animatedModel = source.modelPath;
                }
            }

            if ((object.HasAnimator() || !animatedModel.empty()) &&
                Theme::SectionHeader(Theme::Icon::Animation, "Animação", ImGuiTreeNodeFlags_DefaultOpen))
            {
                if (!object.HasAnimator())
                {
                    if (ImGui::Button("Adicionar animador"))
                    {
                        RecordUndo("Adicionar animador");
                        object.SetAnimator(assets.LoadModel(animatedModel)->animation, animatedModel);
                    }
                }
                else
                {
                    Vertex::Animator& animator = object.GetAnimator();
                    const Vertex::AnimationSet* data = animator.GetData();

                    ImGui::TextDisabled("Modelo: %s", animator.GetModelPath().c_str());

                    if (data)
                    {
                        ImGui::TextDisabled("%d ossos, %d animação(ões)",
                            static_cast<int>(data->skeleton.joints.size()), static_cast<int>(data->clips.size()));

                        if (ImGui::BeginCombo("Animação inicial", animator.defaultClip.empty() ? "(nenhuma)" : animator.defaultClip.c_str()))
                        {
                            for (const Vertex::AnimationClip& clip : data->clips)
                            {
                                const bool chosen = clip.name == animator.defaultClip;
                                char label[192];
                                std::snprintf(label, sizeof(label), "%s  (%.2f s)", clip.name.c_str(), clip.duration);

                                if (ImGui::Selectable(label, chosen) && !chosen)
                                {
                                    RecordUndo("Animação inicial");
                                    animator.defaultClip = clip.name;

                                    if (previewAnimations) animator.Play(clip.name);
                                }
                            }

                            ImGui::EndCombo();
                        }
                    }

                    bool playOnStart = animator.playOnStart;

                    if (ImGui::Checkbox("Tocar ao iniciar", &playOnStart))
                    {
                        RecordUndo("Tocar ao iniciar");
                        animator.playOnStart = playOnStart;
                    }

                    ImGui::SameLine();
                    bool loop = animator.loop;

                    if (ImGui::Checkbox("Repetir", &loop))
                    {
                        RecordUndo("Repetir animação");
                        animator.loop = loop;
                    }

                    ImGui::DragFloat("Velocidade", &animator.speed, 0.01f, -5.0f, 5.0f, "%.2fx");
                    TrackLastItem("Velocidade da animação");

                    if (!IsPlaying())
                    {
                        if (!previewAnimations)
                        {
                            if (ImGui::Button("Pré-visualizar"))
                            {
                                previewAnimations = true;
                                animator.Reset();
                                animator.Play(animator.defaultClip, 0.0f);
                            }
                        }
                        else if (ImGui::Button("Parar pré-visualização"))
                        {
                            StopAnimationPreview();
                        }
                    }

                    if (ImGui::SmallButton("Remover animador"))
                    {
                        RecordUndo("Remover animador");
                        object.RemoveAnimator();
                    }

                    ImGui::TextDisabled("Nos scripts: obj:PlayAnimation(\"Walk\")");
                }
            }

            // ---- Movimento (estados automaticos e IK) ----
            DrawMovementInspector(object);
        }

        // ---- Vida e agente de navegacao ----
        DrawGameplayComponents(object);
        DrawSmartSetupInspector(object);
        DrawUIScreenInspector(object);

        // ---- Mecanicas (Gameplay Composer) e Reacoes ----
        DrawMechanicsInspector(object);
        DrawReactionsInspector(object);

        // ---- Script Lua ----
        DrawScriptInspector(object);

        // ---- Comportamentos ----
        if (Theme::SectionHeader(Theme::Icon::Gear, "Comportamentos (C++)"))
        {
            ImGui::TextDisabled("Lógica pronta, escrita em C++ e registrada pelo nome.");
            ImGui::TextDisabled("Para lógica própria do jogo, use um script Lua.");

            std::string toRemove;

            for (const std::string& behavior : object.GetBehaviors())
            {
                ImGui::PushID(behavior.c_str());
                ImGui::BulletText("%s", behavior.c_str());
                ImGui::SameLine();

                if (ImGui::SmallButton("x"))
                {
                    toRemove = behavior;
                }

                ImGui::PopID();
            }

            if (!toRemove.empty())
            {
                RecordUndo("Remover comportamento");
                object.RemoveBehaviorName(toRemove);
            }

            ImGui::SetNextItemWidth(160.0f);
            ImGui::InputTextWithHint("##novoComportamento", "nome", newBehaviorName, sizeof(newBehaviorName));
            ImGui::SameLine();

            if (ImGui::Button("Adicionar##comportamento") && newBehaviorName[0] != '\0')
            {
                const std::string behavior = newBehaviorName;

                if (!scene.IsBehaviorRegistered(behavior))
                {
                    scene.RegisterBehavior(behavior, [](Vertex::GameObject&) {});
                }

                RecordUndo("Adicionar comportamento");
                scene.AddBehavior(object, behavior);
                newBehaviorName[0] = '\0';
            }
        }

        // ---- Propriedades ----
        if (Theme::SectionHeader(Theme::Icon::List, "Propriedades"))
        {
            ImGui::TextDisabled("Valores lidos pelos comportamentos (velocidade, vida...).");

            std::string toRemove;

            // As variaveis do script ja aparecem na secao Script.
            std::vector<Vertex::ScriptProperty> scriptVars;
            std::string scriptError;

            if (!object.GetScript().empty())
            {
                scripts.GetScriptProperties(object.GetScript(), scriptVars, scriptError);
            }

            for (auto& [key, value] : object.GetProperties())
            {
                const bool isScriptVar = std::any_of(scriptVars.begin(), scriptVars.end(),
                                                     [&key](const Vertex::ScriptProperty& p) { return p.name == key; });

                if (isScriptVar)
                {
                    continue;
                }

                ImGui::PushID(key.c_str());

                const std::string label = key;

                if (bool* b = std::get_if<bool>(&value))
                {
                    if (ImGui::Checkbox(label.c_str(), b))
                    {
                        // a fotografia foi tirada na ativacao (TrackLastItem)
                    }
                }
                else if (float* f = std::get_if<float>(&value))
                {
                    ImGui::DragFloat(label.c_str(), f, 0.05f);
                }
                else if (std::string* text = std::get_if<std::string>(&value))
                {
                    char buffer[256];
                    CopyText(buffer, sizeof(buffer), *text);

                    if (ImGui::InputText(label.c_str(), buffer, sizeof(buffer)))
                    {
                        *text = buffer;
                    }
                }
                else if (Vertex::Vector3* v = std::get_if<Vertex::Vector3>(&value))
                {
                    Theme::DragVec3(label.c_str(), &v->x, 0.05f);
                }

                TrackLastItem("Propriedade " + key);

                ImGui::SameLine();

                if (ImGui::SmallButton("x"))
                {
                    toRemove = key;
                }

                ImGui::PopID();
            }

            if (!toRemove.empty())
            {
                RecordUndo("Remover propriedade");
                object.RemoveProperty(toRemove);
            }

            ImGui::SetNextItemWidth(120.0f);
            ImGui::InputTextWithHint("##novaPropriedade", "nome", newPropertyName, sizeof(newPropertyName));
            ImGui::SameLine();
            ImGui::SetNextItemWidth(90.0f);

            const char* types[] = { "Sim/não", "Número", "Texto", "Vetor" };
            ImGui::Combo("##tipoPropriedade", &newPropertyType, types, 4);
            ImGui::SameLine();

            if (ImGui::Button("Adicionar##propriedade") && newPropertyName[0] != '\0' && !object.HasProperty(newPropertyName))
            {
                RecordUndo("Adicionar propriedade");

                Vertex::PropertyValue value = 0.0f;

                switch (newPropertyType)
                {
                case 0: value = false; break;
                case 2: value = std::string(); break;
                case 3: value = Vertex::Vector3(); break;
                default: break;
                }

                object.SetProperty(newPropertyName, value);
                newPropertyName[0] = '\0';
            }
        }

        ImGui::Spacing();
        ImGui::Separator();

        if (!InPrefabMode() && !Vertex::Prefabs::FindInstanceRoot(object) && ImGui::Button("Salvar como prefab"))
        {
            SaveObjectAsPrefab(object);
        }

        if (!InPrefabMode() && !Vertex::Prefabs::FindInstanceRoot(object))
        {
            ImGui::SetItemTooltip("Grava em Prefabs/ e liga este objeto ao arquivo: arraste do Assets para criar cópias; mudar o prefab muda todas.");
        }

        ImGui::PopItemWidth();
    }

    void EditorApp::AssignScript(Vertex::GameObject& object, const std::string& relativePath)
    {
        if (object.GetScript() == relativePath)
        {
            return;
        }

        RecordUndo(std::string("Script em ") + object.GetName());
        object.SetScript(relativePath);
        std::cout << "Script " << relativePath << " ligado a '" << object.GetName() << "'\n";
    }

    std::string EditorApp::CreateScriptFile(const std::string& rawName)
    {
        // Nome de script = nome de variavel Lua (letras, numeros e _).
        std::string name;

        for (char c : rawName)
        {
            if (std::isalnum(static_cast<unsigned char>(c)) || c == '_')
            {
                name += c;
            }
        }

        if (name.empty() || std::isdigit(static_cast<unsigned char>(name[0])))
        {
            name = "Script" + name;
        }

        const std::string folder = assetFolder.rfind("Assets", 0) == 0 ? assetFolder : std::string("Assets/Scripts");
        const std::string relative = folder + "/" + name + ".lua";
        const std::string absolute = project.ToAbsolute(relative);

        std::error_code error;

        if (!fs::exists(ToPath(absolute), error))
        {
            if (!Vertex::ScriptSystem::WriteTemplate(absolute, name))
            {
                std::cerr << "Erro: nao foi possivel criar " << relative << "\n";
                return std::string();
            }

            std::cout << "Script criado: " << relative << "\n";
        }

        RefreshAssets();
        return relative;
    }

    void EditorApp::DrawScriptInspector(Vertex::GameObject& object)
    {
        if (!Theme::SectionHeader(Theme::Icon::Script, "Script (Lua)", ImGuiTreeNodeFlags_DefaultOpen))
        {
            return;
        }

        const std::string path = object.GetScript();

        auto dropTarget = [this, &object]()
        {
            if (ImGui::BeginDragDropTarget())
            {
                const std::string asset = AcceptAsset();

                if (!asset.empty() && (Vertex::AssetCache::Extension(asset) == ".lua" || Vertex::AssetCache::Extension(asset) == ".vgraph"))
                {
                    AssignScript(object, asset);
                }

                ImGui::EndDragDropTarget();
            }
        };

        if (path.empty())
        {
            ImGui::TextDisabled("Sem script. Arraste um .lua ou um script visual (.vgraph) para cá,");
            dropTarget();
            ImGui::TextDisabled("ou crie / escolha um:");

            ImGui::SetNextItemWidth(150.0f);

            if (newScriptName[0] == '\0')
            {
                CopyText(newScriptName, sizeof(newScriptName), object.GetName());
            }

            ImGui::InputText("##nomeScript", newScriptName, sizeof(newScriptName));
            ImGui::SameLine();

            if (ImGui::Button("+ Novo script"))
            {
                const std::string created = CreateScriptFile(newScriptName);

                if (!created.empty())
                {
                    AssignScript(object, created);
                    newScriptName[0] = '\0';
                }
            }

            ImGui::SetNextItemWidth(-1.0f);

            if (ImGui::BeginCombo("##escolherScript", "Escolher um script do projeto..."))
            {
                if (scriptFiles.empty())
                {
                    ImGui::TextDisabled("Nenhum .lua no projeto ainda.");
                }

                for (const std::string& file : scriptFiles)
                {
                    if (ImGui::Selectable(file.c_str()))
                    {
                        AssignScript(object, file);
                    }
                }

                ImGui::EndCombo();
            }

            return;
        }

        char buffer[512];
        CopyText(buffer, sizeof(buffer), path);
        ImGui::BeginDisabled();
        ImGui::InputText("Arquivo##script", buffer, sizeof(buffer), ImGuiInputTextFlags_ReadOnly);
        ImGui::EndDisabled();
        dropTarget();

        const bool visual = Vertex::AssetCache::Extension(path) == ".vgraph";

        if (ImGui::SmallButton(visual ? "Editar os blocos" : "Editar o código"))
        {
            if (visual)
            {
                OpenGraphEditor(path);
            }
            else
            {
                const std::string url = "file:///" + FromPath(ToPath(Vertex::FileSystem::ResolvePath(path)).lexically_normal());
                SDL_OpenURL(url.c_str());
            }
        }

        ImGui::SetItemTooltip(visual ? "Abre no Script Visual (blocos ligados por fios)." : "Abre no editor de texto do sistema. Salvou, o editor recarrega sozinho.");
        ImGui::SameLine();

        if (ImGui::SmallButton("Tirar o script"))
        {
            RecordUndo("Tirar script");
            object.SetScript("");
            return;
        }

        std::vector<Vertex::ScriptProperty> vars;
        std::string error;

        if (!scripts.GetScriptProperties(path, vars, error))
        {
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1.0f), "%s", error.c_str());
            ImGui::PopTextWrapPos();
            return;
        }

        if (vars.empty())
        {
            ImGui::TextDisabled("O script não tem variáveis (props).");
            return;
        }

        ImGui::TextDisabled("Variáveis (props do script):");

        std::string toReset;

        for (const Vertex::ScriptProperty& var : vars)
        {
            ImGui::PushID(var.name.c_str());

            // Valor do objeto (mudado aqui) ou o padrao escrito no script.
            Vertex::PropertyValue value = var.value;
            const bool custom = object.HasProperty(var.name) &&
                                object.GetProperties().at(var.name).index() == var.value.index();

            if (custom)
            {
                value = object.GetProperties().at(var.name);
            }

            bool changed = false;
            const char* label = var.name.c_str();

            if (bool* b = std::get_if<bool>(&value))
            {
                changed = ImGui::Checkbox(label, b);
            }
            else if (float* f = std::get_if<float>(&value))
            {
                changed = ImGui::DragFloat(label, f, 0.05f);
            }
            else if (std::string* text = std::get_if<std::string>(&value))
            {
                char textBuffer[256];
                CopyText(textBuffer, sizeof(textBuffer), *text);

                if (ImGui::InputText(label, textBuffer, sizeof(textBuffer)))
                {
                    *text = textBuffer;
                    changed = true;
                }

                // Texto que e caminho: aceita soltar um asset.
                if (ImGui::BeginDragDropTarget())
                {
                    const std::string asset = AcceptAsset();

                    if (!asset.empty())
                    {
                        RecordUndo("Variável " + var.name);
                        object.SetProperty(var.name, asset);
                    }

                    ImGui::EndDragDropTarget();
                }
            }
            else if (Vertex::Vector3* v = std::get_if<Vertex::Vector3>(&value))
            {
                changed = Theme::DragVec3(label, &v->x, 0.05f);
            }

            if (changed)
            {
                object.SetProperty(var.name, value);
            }

            TrackLastItem("Variável " + var.name);

            if (custom)
            {
                ImGui::SameLine();

                if (ImGui::SmallButton("padrão"))
                {
                    toReset = var.name;
                }

                ImGui::SetItemTooltip("Volta ao valor escrito no script");
            }

            ImGui::PopID();
        }

        if (!toReset.empty())
        {
            RecordUndo("Variável " + toReset + " = padrão");
            object.RemoveProperty(toReset);
        }
    }

    void EditorApp::DrawSceneSettings()
    {
        ImGui::TextDisabled("Nenhum objeto selecionado: configurações da cena.");
        ImGui::Text("Cena: %s", scenePath.empty() ? "(nova, não salva)" : project.ToRelative(scenePath).c_str());

        ImGui::PushItemWidth(-130.0f);

        if (Theme::SectionHeader(Theme::Icon::Globe, "Ambiente", ImGuiTreeNodeFlags_DefaultOpen))
        {
            Vertex::Vector3 background = scene.GetBackgroundColor();

            if (ImGui::ColorEdit3("Cor do fundo", &background.x))
            {
                scene.SetBackgroundColor(background);
            }

            TrackLastItem("Cor do fundo");

            Vertex::Vector3 ambient = scene.GetAmbientColor();

            if (ImGui::ColorEdit3("Luz ambiente", &ambient.x))
            {
                scene.SetAmbientColor(ambient);
            }

            TrackLastItem("Luz ambiente");
        }

        if (Theme::SectionHeader(Theme::Icon::Sun, "Sol (luz principal)", ImGuiTreeNodeFlags_DefaultOpen))
        {
            Vertex::DirectionalLight& sun = scene.GetDirectionalLight();

            Vertex::Vector3 direction = sun.GetDirection();

            if (Theme::DragVec3("Direção", &direction.x, 0.01f, -1.0f, 1.0f, "%.2f") && direction.LengthSquared() > 1e-6f)
            {
                sun.SetDirection(direction);
            }

            TrackLastItem("Direção do sol");

            Vertex::Vector3 color = sun.GetColor();

            if (ImGui::ColorEdit3("Cor do sol", &color.x))
            {
                sun.SetColor(color);
            }

            TrackLastItem("Cor do sol");

            float intensity = sun.GetIntensity();

            if (ImGui::SliderFloat("Intensidade", &intensity, 0.0f, 10.0f))
            {
                sun.SetIntensity(intensity);
            }

            TrackLastItem("Intensidade do sol");

            ImGui::TextDisabled("Lâmpadas e lanternas: + Criar > Luz pontual / Spot.");
        }

        if (Theme::SectionHeader(Theme::Icon::Shadow, "Sombras"))
        {
            Vertex::ShadowSettings& shadows = scene.GetShadows();
            bool cascades = shadows.cascades;

            if (ImGui::Checkbox("Seguir a câmera (em cascata)", &cascades))
            {
                RecordUndo("Sombras em cascata");
                shadows.cascades = cascades;
            }

            if (shadows.cascades)
            {
                ImGui::DragFloat("Até (distância)", &shadows.distance, 0.5f, 5.0f, 2000.0f, "%.0f m");
                TrackLastItem("Distância das sombras");
                ImGui::TextDisabled("Perto da câmera nítida, longe mais grossa. Para cenários grandes.");
            }
            else
            {
                Vertex::Vector3 center = scene.GetShadowCenter();
                float radius = scene.GetShadowRadius();

                const bool a = Theme::DragVec3("Centro", &center.x, 0.1f);
                TrackLastItem("Área das sombras");
                const bool b = ImGui::DragFloat("Raio", &radius, 0.1f, 1.0f, 500.0f, "%.1f m");
                TrackLastItem("Área das sombras");

                if (a || b)
                {
                    scene.SetShadowArea(center, radius);
                }
            }
        }

        DrawLookSettings();
        DrawNavigationSettings();

        ImGui::Spacing();
        ImGui::TextDisabled("A câmera do jogo: selecione \"Câmera do jogo\" na hierarquia.");

        ImGui::PopItemWidth();
    }

    // Sonda de luz: luz indireta e reflexo de um ponto da cena.
    void EditorApp::DrawLightProbeInspector(Vertex::GameObject& object)
    {
        if (!Theme::SectionHeader(Theme::Icon::Light, "Sonda de luz", object.HasLightProbe() ? ImGuiTreeNodeFlags_DefaultOpen : 0))
        {
            return;
        }

        if (!object.HasLightProbe())
        {
            ImGui::TextDisabled("Sem sonda.");

            if (ImGui::Button("+ Sonda de luz"))
            {
                RecordUndo("Adicionar sonda de luz");
                object.SetLightProbe(Vertex::LightProbe());
            }

            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("Guarda a luz que chega neste ponto (paredes, chão, céu).\n"
                                  "Quem está dentro do raio fica com a luz e o reflexo do lugar.");
            }

            return;
        }

        Vertex::LightProbe& probe = object.GetLightProbe();
        ImGui::DragFloat("Raio##sonda", &probe.radius, 0.1f, 0.5f, 500.0f, "%.1f m");
        TrackLastItem("Raio da sonda");
        ImGui::SliderFloat("Força##sonda", &probe.intensity, 0.0f, 4.0f, "%.2f");
        TrackLastItem("Força da sonda");

        bool reflections = probe.reflections;

        if (ImGui::Checkbox("Reflexo do lugar", &reflections))
        {
            RecordUndo("Reflexo da sonda");
            probe.reflections = reflections;
            probe.baked = false;
        }

        ImGui::TextDisabled(probe.baked ? "Calculada." : "Ainda não calculada (calcula sozinha ao desenhar).");

        if (ImGui::Button("Calcular sondas de luz"))
        {
            bakeProbesRequested = true;
        }

        ImGui::SameLine();

        if (ImGui::SmallButton("Remover##sonda"))
        {
            RecordUndo("Remover sonda de luz");
            object.RemoveLightProbe();
        }
    }

    // LOD: versoes simplificadas da malha por distancia.
    void EditorApp::DrawLodInspector(Vertex::GameObject& object)
    {
        Vertex::LodSettings& lod = object.GetLod();

        if (!Theme::SectionHeader(Theme::Icon::Sliders, "Nível de detalhe (LOD)", lod.enabled ? ImGuiTreeNodeFlags_DefaultOpen : 0))
        {
            return;
        }

        bool enabled = lod.enabled;

        if (ImGui::Checkbox("Simplificar de longe", &enabled))
        {
            RecordUndo("LOD");
            lod.enabled = enabled;
        }

        if (ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("Longe da câmera a malha troca por versões com menos triângulos\n(feitas sozinhas). Deixa cenas grandes mais leves.");
        }

        if (!lod.enabled)
        {
            return;
        }

        const size_t triangles = object.GetMesh() ? object.GetMesh()->GetIndices().size() / 3 : 0;
        ImGui::TextDisabled("Malha: %zu triângulos", triangles);
        ImGui::DragFloat("Média a partir de", &lod.distance1, 0.5f, 1.0f, 5000.0f, "%.0f m");
        TrackLastItem("Distância do LOD 1");
        ImGui::SliderFloat("Triângulos (média)", &lod.quality1, 0.05f, 1.0f, "%.2f");
        TrackLastItem("Qualidade do LOD 1");
        ImGui::DragFloat("Simples a partir de", &lod.distance2, 0.5f, 1.0f, 5000.0f, "%.0f m");
        TrackLastItem("Distância do LOD 2");
        ImGui::SliderFloat("Triângulos (simples)", &lod.quality2, 0.02f, 1.0f, "%.2f");
        TrackLastItem("Qualidade do LOD 2");
        ImGui::DragFloat("Some depois de", &lod.cullDistance, 1.0f, 0.0f, 10000.0f, lod.cullDistance <= 0.0f ? "nunca" : "%.0f m");
        TrackLastItem("Distância de sumir");
        lod.distance2 = std::max(lod.distance2, lod.distance1);
    }

    // Ceu, nevoa e pos-processamento (configuracoes da cena).
    void EditorApp::DrawLookSettings()
    {
        if (Theme::SectionHeader(Theme::Icon::Sky, "Céu"))
        {
            Vertex::SkySettings& sky = scene.GetSky();

            int mode = static_cast<int>(sky.mode);
            const char* modes[] = { "Cor do fundo", "Gradiente (céu calculado)", "Foto 360", "Físico (hora do dia)" };

            if (ImGui::Combo("Tipo##ceu", &mode, modes, 4) && mode != static_cast<int>(sky.mode))
            {
                RecordUndo("Tipo do céu");
                sky.mode = static_cast<Vertex::SkyMode>(mode);

                // Céu físico: liga a luz do céu e o sol pela hora (fica bonito na hora).
                if (sky.mode == Vertex::SkyMode::Physical)
                {
                    sky.ambientFromSky = true;
                    sky.drivesSun = true;
                    scene.ApplySkyTime();
                }
            }

            if (sky.mode == Vertex::SkyMode::Physical)
            {
                const int hours = static_cast<int>(sky.timeOfDay) % 24;
                const int minutes = static_cast<int>((sky.timeOfDay - std::floor(sky.timeOfDay)) * 60.0f);
                char clock[32];
                std::snprintf(clock, sizeof(clock), "%02d:%02d", hours, minutes);

                if (ImGui::SliderFloat("Hora do dia", &sky.timeOfDay, 0.0f, 24.0f, clock))
                {
                    scene.ApplySkyTime();
                }

                TrackLastItem("Hora do dia");
                ImGui::SliderFloat("Passar o tempo", &sky.timeSpeed, 0.0f, 10.0f, sky.timeSpeed <= 0.0f ? "parado" : "%.1f h por minuto");
                TrackLastItem("Velocidade do tempo");

                if (ImGui::SliderFloat("Direção do sol", &sky.sunAzimuth, -180.0f, 180.0f, "%.0f graus"))
                {
                    scene.ApplySkyTime();
                }

                TrackLastItem("Direção do sol");

                if (ImGui::SliderFloat("Altura ao meio-dia", &sky.sunMaxElevation, 10.0f, 90.0f, "%.0f graus"))
                {
                    scene.ApplySkyTime();
                }

                TrackLastItem("Altura do sol");

                if (ImGui::SliderFloat("Névoa do ar", &sky.turbidity, 1.0f, 10.0f, "%.1f"))
                {
                    scene.ApplySkyTime();
                }

                TrackLastItem("Turbidez do céu");
                ImGui::SliderFloat("Nuvens", &sky.clouds, 0.0f, 1.0f, "%.2f");
                TrackLastItem("Nuvens");
                ImGui::SliderFloat("Vento das nuvens", &sky.cloudSpeed, 0.0f, 10.0f, "%.1f");
                TrackLastItem("Vento das nuvens");
                ImGui::ColorEdit3("Chão (abaixo do horizonte)", &sky.groundColor.x);
                TrackLastItem("Cor do chão do céu");

                bool stars = sky.stars;

                if (ImGui::Checkbox("Estrelas à noite", &stars))
                {
                    RecordUndo("Estrelas");
                    sky.stars = stars;
                }

                bool sunDisk = sky.sunDisk;
                ImGui::SameLine();

                if (ImGui::Checkbox("Sol e lua", &sunDisk))
                {
                    RecordUndo("Disco do sol");
                    sky.sunDisk = sunDisk;
                }

                bool drives = sky.drivesSun;

                if (ImGui::Checkbox("O sol segue a hora", &drives))
                {
                    RecordUndo("Sol pela hora");
                    sky.drivesSun = drives;
                    scene.ApplySkyTime();
                }

                if (ImGui::IsItemHovered())
                {
                    ImGui::SetTooltip("Direção, cor e força do Sol (luz principal) vêm da hora:\nlaranja no fim da tarde, lua azulada à noite.");
                }
            }

            if (sky.mode == Vertex::SkyMode::Gradient)
            {
                ImGui::ColorEdit3("Topo", &sky.topColor.x);
                TrackLastItem("Cor do céu");
                ImGui::ColorEdit3("Horizonte", &sky.horizonColor.x);
                TrackLastItem("Cor do horizonte");
                ImGui::ColorEdit3("Chão", &sky.groundColor.x);
                TrackLastItem("Cor do chão do céu");

                bool sunDisk = sky.sunDisk;

                if (ImGui::Checkbox("Disco do sol", &sunDisk))
                {
                    RecordUndo("Disco do sol");
                    sky.sunDisk = sunDisk;
                }
            }
            else if (sky.mode == Vertex::SkyMode::Texture)
            {
                char buffer[512];
                CopyText(buffer, sizeof(buffer), sky.texturePath.empty() ? std::string("(arraste uma imagem 2:1)") : sky.texturePath);

                ImGui::BeginDisabled();
                ImGui::InputText("Foto", buffer, sizeof(buffer), ImGuiInputTextFlags_ReadOnly);
                ImGui::EndDisabled();

                if (ImGui::BeginDragDropTarget())
                {
                    const std::string asset = AcceptAsset();

                    if (!asset.empty() && Vertex::AssetCache::IsTextureFile(asset))
                    {
                        if (Texture* texture = assets.LoadTexture(asset, true))
                        {
                            RecordUndo("Foto do céu");
                            sky.texture = texture;
                            sky.texturePath = asset;
                        }
                    }

                    ImGui::EndDragDropTarget();
                }

                ImGui::SliderFloat("Girar", &sky.rotation, -180.0f, 180.0f, "%.0f graus");
                TrackLastItem("Girar o céu");
                ImGui::TextDisabled("Panorama equiretangular (largura = 2x altura).");
            }

            if (sky.mode != Vertex::SkyMode::Color)
            {
                ImGui::SliderFloat("Brilho do céu", &sky.intensity, 0.0f, 4.0f, "%.2f");
                TrackLastItem("Brilho do céu");

                bool reflections = sky.reflections;

                if (ImGui::Checkbox("Reflexos do céu", &reflections))
                {
                    RecordUndo("Reflexos do céu");
                    sky.reflections = reflections;
                }

                ImGui::SameLine();
                ImGui::TextDisabled("(metais e superfícies lisas)");

                bool ambientFromSky = sky.ambientFromSky;

                if (ImGui::Checkbox("Luz ambiente do céu", &ambientFromSky))
                {
                    RecordUndo("Luz ambiente do céu");
                    sky.ambientFromSky = ambientFromSky;
                }

                if (ImGui::IsItemHovered())
                {
                    ImGui::SetTooltip("Iluminação indireta: cada superfície recebe a luz da parte do céu\n"
                                      "para onde está virada (no lugar da \"Luz ambiente\" fixa).");
                }

                if (sky.ambientFromSky)
                {
                    ImGui::SliderFloat("Força da luz do céu", &sky.skyLight, 0.0f, 3.0f, "%.2f");
                    TrackLastItem("Força da luz do céu");
                }
            }

            ImGui::TextDisabled("Salas e túneis: + Criar > Sonda de luz.");
        }

        if (Theme::SectionHeader(Theme::Icon::Fog, "Névoa"))
        {
            Vertex::FogSettings& fog = scene.GetFog();
            bool enabled = fog.enabled;

            if (ImGui::Checkbox("Ligada##nevoa", &enabled))
            {
                RecordUndo("Névoa");
                fog.enabled = enabled;
            }

            if (fog.enabled)
            {
                ImGui::ColorEdit3("Cor##nevoa", &fog.color.x);
                TrackLastItem("Cor da névoa");
                ImGui::DragFloat("Começa em", &fog.start, 0.5f, 0.0f, 5000.0f, "%.1f m");
                TrackLastItem("Início da névoa");
                ImGui::DragFloat("Cobre tudo em", &fog.end, 0.5f, 0.1f, 5000.0f, "%.1f m");
                TrackLastItem("Fim da névoa");

                bool affectsSky = fog.affectsSky;

                if (ImGui::Checkbox("Cobre o horizonte", &affectsSky))
                {
                    RecordUndo("Névoa no horizonte");
                    fog.affectsSky = affectsSky;
                }
            }
        }

        if (Theme::SectionHeader(Theme::Icon::Sliders, "Pós-processamento"))
        {
            Vertex::PostProcessSettings& post = scene.GetPostProcess();

            ImGui::SliderFloat("Exposição", &post.exposure, 0.05f, 4.0f, "%.2f");
            TrackLastItem("Exposição");

            bool bloom = post.bloom;

            if (ImGui::Checkbox("Bloom (brilho que vaza)", &bloom))
            {
                RecordUndo("Bloom");
                post.bloom = bloom;
            }

            if (post.bloom)
            {
                ImGui::SliderFloat("Força do bloom", &post.bloomIntensity, 0.0f, 2.0f, "%.2f");
                TrackLastItem("Força do bloom");
                ImGui::SliderFloat("A partir de", &post.bloomThreshold, 0.0f, 5.0f, "%.2f");
                TrackLastItem("Limite do bloom");
            }

            bool antiAliasing = post.antiAliasing;

            if (ImGui::Checkbox("Anti-serrilhado (FXAA)", &antiAliasing))
            {
                RecordUndo("Anti-serrilhado");
                post.antiAliasing = antiAliasing;
            }

            ImGui::SliderFloat("Contraste", &post.contrast, 0.5f, 1.5f, "%.2f");
            TrackLastItem("Contraste");
            ImGui::SliderFloat("Saturação", &post.saturation, 0.0f, 2.0f, "%.2f");
            TrackLastItem("Saturação");
            ImGui::ColorEdit3("Tom da imagem", &post.tint.x);
            TrackLastItem("Tom da imagem");
            ImGui::SliderFloat("Vinheta", &post.vignette, 0.0f, 1.0f, "%.2f");
            TrackLastItem("Vinheta");

            bool ssao = post.ssao;

            if (ImGui::Checkbox("Oclusão de ambiente (SSAO)", &ssao))
            {
                RecordUndo("SSAO");
                post.ssao = ssao;
            }

            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("Cantos, frestas e o chão embaixo dos objetos ficam mais escuros.");
            }

            if (post.ssao)
            {
                ImGui::SliderFloat("Raio##ssao", &post.ssaoRadius, 0.1f, 4.0f, "%.2f m");
                TrackLastItem("Raio do SSAO");
                ImGui::SliderFloat("Força##ssao", &post.ssaoIntensity, 0.0f, 3.0f, "%.2f");
                TrackLastItem("Força do SSAO");
            }

            if (ImGui::SmallButton("Voltar ao padrão##post"))
            {
                RecordUndo("Pós-processamento padrão");
                post = Vertex::PostProcessSettings();
            }
        }
    }

    // =====================================================================
    // Assets
    // =====================================================================

    void EditorApp::RefreshAssets()
    {
        assetRefreshTimer = 0.0f;
        assetEntries.clear();
        assetFolders.clear();

        if (!project.IsOpen())
        {
            return;
        }

        const fs::path root = ToPath(project.root);
        std::error_code error;

        auto hidden = [](const std::string& name) { return IsIgnoredFolder(name); };

        // Todas as pastas (para a arvore da esquerda).
        assetFolders.push_back("");

        scriptFiles.clear();
        sceneFiles.clear();
        assetAllFiles.clear();

        for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, error), end;
             !error && it != end; it.increment(error))
        {
            if (!it->is_directory(error))
            {
                if (assetAllFiles.size() < 20000)
                {
                    assetAllFiles.push_back(FromPath(fs::relative(it->path(), root, error)));
                }

                if (it->path().extension() == ".lua" || it->path().extension() == ".vgraph")
                {
                    scriptFiles.push_back(FromPath(fs::relative(it->path(), root, error)));
                }
                else if (it->path().extension() == ".vscene")
                {
                    sceneFiles.push_back(FromPath(fs::relative(it->path(), root, error)));
                }

                continue;
            }

            const std::string name = FromPath(it->path().filename());

            if (hidden(name) || it.depth() > 6)
            {
                it.disable_recursion_pending();
                continue;
            }

            assetFolders.push_back(FromPath(fs::relative(it->path(), root, error)));
        }

        std::sort(assetFolders.begin(), assetFolders.end());
        std::sort(scriptFiles.begin(), scriptFiles.end());
        std::sort(sceneFiles.begin(), sceneFiles.end());
        std::sort(assetAllFiles.begin(), assetAllFiles.end());

        // Conteudo da pasta aberta.
        fs::path folder = assetFolder.empty() ? root : root / ToPath(assetFolder);

        if (!fs::is_directory(folder, error))
        {
            assetFolder.clear();
            folder = root;
        }

        for (fs::directory_iterator it(folder, fs::directory_options::skip_permission_denied, error), end;
             !error && it != end; it.increment(error))
        {
            AssetEntry entry;
            entry.name = FromPath(it->path().filename());
            entry.isFolder = it->is_directory(error);

            if (hidden(entry.name))
            {
                continue;
            }

            entry.relativePath = FromPath(fs::relative(it->path(), root, error));
            assetEntries.push_back(entry);
        }

        std::sort(assetEntries.begin(), assetEntries.end(), [](const AssetEntry& a, const AssetEntry& b)
        {
            if (a.isFolder != b.isFolder) return a.isFolder;
            return a.name < b.name;
        });
    }

    const Vertex::RenderTarget* EditorApp::ModelThumbnail(const std::string& relativePath)
    {
        const auto found = modelThumbs.find(relativePath);

        if (found != modelThumbs.end())
        {
            return found->second.get(); // nullptr = falhou antes (nao tenta de novo)
        }

        // Uma por frame, para nao travar ao abrir uma pasta cheia de modelos.
        if (thumbsThisFrame >= 1)
        {
            return nullptr;
        }

        ++thumbsThisFrame;
        std::unique_ptr<Vertex::RenderTarget> target;

        const Vertex::Model* model = assets.LoadModel(relativePath);

        if (model && !model->IsEmpty())
        {
            thumbScene.Clear();

            if (assets.SpawnModel(thumbScene, relativePath, "miniatura"))
            {
                const int size = 128;
                target = std::make_unique<Vertex::RenderTarget>();

                if (target->Resize(size, size))
                {
                    // Camera de 3/4, de cima, enquadrando a caixa do modelo.
                    const Vertex::Vector3 center = model->GetCenter();
                    const Vertex::Vector3 extent = model->GetSize();
                    const float radius = std::max(0.05f, extent.Length() * 0.5f);
                    const Vertex::Vector3 direction = Vertex::Vector3(0.62f, 0.45f, 0.78f).Normalized();

                    Vertex::Camera camera = thumbScene.GetCamera();
                    camera.SetAspectRatio(1.0f);
                    camera.SetPosition(center + direction * (radius * 2.6f));
                    const Vertex::Vector3 forward = (direction * -1.0f).Normalized();
                    camera.SetRotation(Vertex::Vector3(std::asin(std::clamp(forward.y, -1.0f, 1.0f)), std::atan2(forward.x, -forward.z), 0.0f));
                    thumbScene.SetCamera(camera);
                    thumbScene.SetBackgroundColor(Vertex::Vector3(0.09f, 0.12f, 0.17f));

                    renderer.SetRenderTarget(target.get());
                    renderer.BeginFrame(Vertex::Vector3(0.09f, 0.12f, 0.17f));
                    thumbScene.Render(renderer);
                    renderer.SetRenderTarget(nullptr);
                }
                else
                {
                    target.reset();
                }
            }

            thumbScene.Clear();
        }

        const Vertex::RenderTarget* result = target.get();
        modelThumbs[relativePath] = std::move(target);
        return result;
    }

    // =====================================================================
    // Console
    // =====================================================================

    void EditorApp::DrawConsole()
    {
        EditorConsole& console = EditorConsole::Get();

        const int warnings = console.GetCount(EditorConsole::Level::Warning);
        const int errors = console.GetCount(EditorConsole::Level::Error);

        std::string title = "Console";
        if (errors > 0) title += " (" + std::to_string(errors) + (errors == 1 ? " erro)" : " erros)");

        if (VertexPanel* panel = panels.Find("Console"))
        {
            panel->SetTitle(title);
            panel->SetIcon(errors > 0 ? VxIcon::Error : VxIcon::Console, errors > 0 ? Theme::ErrorColor : 0);
        }

        const bool consoleOpen = PanelBegin("Console");

        if (!consoleOpen)
        {
            PanelEnd("Console");
            return;
        }

        if (ImGui::SmallButton("Limpar"))
        {
            console.Clear();
        }

        ImGui::SameLine();
        ImGui::Checkbox("Info", &consoleShowInfo);
        ImGui::SameLine();

        const std::string warningLabel = "Avisos (" + std::to_string(warnings) + ")";
        ImGui::Checkbox(warningLabel.c_str(), &consoleShowWarnings);
        ImGui::SameLine();

        const std::string errorLabel = "Erros (" + std::to_string(errors) + ")";
        ImGui::Checkbox(errorLabel.c_str(), &consoleShowErrors);
        ImGui::SameLine();

        ImGui::SetNextItemWidth(180.0f);
        ImGui::InputTextWithHint("##filtro", "filtrar", consoleFilter, sizeof(consoleFilter));

        ImGui::Separator();

        ImGui::BeginChild("mensagens", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);

        const bool atBottom = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4.0f;
        const std::string filter = consoleFilter;

        const std::vector<EditorConsole::Entry> entries = console.GetEntries();

        for (size_t i = 0; i < entries.size(); ++i)
        {
            const EditorConsole::Entry& entry = entries[i];

            if ((entry.level == EditorConsole::Level::Info && !consoleShowInfo) ||
                (entry.level == EditorConsole::Level::Warning && !consoleShowWarnings) ||
                (entry.level == EditorConsole::Level::Error && !consoleShowErrors))
            {
                continue;
            }

            if (!filter.empty() && entry.text.find(filter) == std::string::npos)
            {
                continue;
            }

            const bool lightTheme = Theme::Palette().light;
            ImVec4 color = ImGui::GetStyleColorVec4(ImGuiCol_Text);

            if (entry.level == EditorConsole::Level::Warning) color = lightTheme ? ImVec4(0.72f, 0.45f, 0.0f, 1.0f) : ImVec4(1.0f, 0.8f, 0.35f, 1.0f);
            if (entry.level == EditorConsole::Level::Error) color = lightTheme ? ImVec4(0.8f, 0.15f, 0.12f, 1.0f) : ImVec4(1.0f, 0.42f, 0.38f, 1.0f);

            ImGui::PushID(static_cast<int>(i));
            ImGui::TextDisabled("%6.1fs", entry.time);
            ImGui::SameLine();

            if (entry.count > 1)
            {
                ImGui::TextColored(color, "%s  (x%d)", entry.text.c_str(), entry.count);
            }
            else
            {
                ImGui::TextColored(color, "%s", entry.text.c_str());
            }

            if (ImGui::BeginPopupContextItem("copiar"))
            {
                if (ImGui::MenuItem("Copiar"))
                {
                    ImGui::SetClipboardText(entry.text.c_str());
                }

                ImGui::EndPopup();
            }

            ImGui::PopID();
        }

        // Mensagem nova: rola ate o fim (se ja estava no fim).
        const unsigned long long version = console.GetVersion();

        if (version != consoleSeenVersion && atBottom)
        {
            ImGui::SetScrollHereY(1.0f);
        }

        consoleSeenVersion = version;

        ImGui::EndChild();
        PanelEnd("Console");
    }

    // Relevo, metal/aspereza, brilho proprio e transparencia do material.
    void EditorApp::DrawSurfaceInspector(Vertex::GameObject& object)
    {
        Vertex::MaterialSurface& surface = object.GetMaterial().GetSurface();

        const bool hasExtras = surface.normalMap.IsSet() || surface.metalRoughMap.IsSet() || surface.emissionMap.IsSet() ||
                               !(surface.emissionColor == Vertex::Vector3(0.0f, 0.0f, 0.0f)) ||
                               surface.alphaMode != Vertex::AlphaMode::Opaque || surface.doubleSided;

        if (!ImGui::TreeNodeEx("Relevo, brilho e transparência", hasExtras ? ImGuiTreeNodeFlags_DefaultOpen : 0))
        {
            return;
        }

        // Uma textura extra: arrastar uma imagem do Assets.
        auto mapSlot = [this](const char* label, Vertex::MaterialMap& map, bool srgb, const char* undoName)
        {
            ImGui::PushID(label);

            if (map.texture && map.texture->IsValid())
            {
                ImGui::Image(TextureId(map.texture), ImVec2(24.0f, 24.0f), ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f));
                ImGui::SameLine();
            }

            char buffer[512];
            CopyText(buffer, sizeof(buffer), map.source.empty() ? std::string("(arraste uma imagem)") : map.source);

            ImGui::BeginDisabled();
            ImGui::InputText(label, buffer, sizeof(buffer), ImGuiInputTextFlags_ReadOnly);
            ImGui::EndDisabled();

            if (ImGui::BeginDragDropTarget())
            {
                const std::string asset = AcceptAsset();

                if (!asset.empty() && Vertex::AssetCache::IsTextureFile(asset))
                {
                    if (Texture* texture = assets.LoadTexture(asset, srgb))
                    {
                        RecordUndo(undoName);
                        map.texture = texture;
                        map.source = asset;
                    }
                    else
                    {
                        std::cerr << "Erro: nao foi possivel carregar a textura " << asset << "\n";
                    }
                }

                ImGui::EndDragDropTarget();
            }

            if (map.IsSet())
            {
                ImGui::SameLine();

                if (ImGui::SmallButton("x"))
                {
                    RecordUndo(undoName);
                    map = Vertex::MaterialMap();
                }
            }

            ImGui::PopID();
        };

        ImGui::DragFloat2("Repetir textura", &surface.tilingU, 0.05f, 0.01f, 1000.0f, "%.2f");
        TrackLastItem("Repetir textura");

        mapSlot("Normal map", surface.normalMap, false, "Normal map");

        if (surface.normalMap.IsSet())
        {
            ImGui::SliderFloat("Força do relevo", &surface.normalStrength, 0.0f, 3.0f, "%.2f");
            TrackLastItem("Força do relevo");
        }

        mapSlot("Metal/aspereza", surface.metalRoughMap, false, "Mapa de metal e aspereza");

        if (surface.metalRoughMap.IsSet())
        {
            ImGui::TextDisabled("Verde = aspereza, azul = metal (padrão glTF).");
        }

        ImGui::SeparatorText("Brilho próprio");
        ImGui::ColorEdit3("Cor do brilho", &surface.emissionColor.x);
        TrackLastItem("Cor do brilho");
        ImGui::DragFloat("Força do brilho", &surface.emissionStrength, 0.05f, 0.0f, 100.0f, "%.2f");
        TrackLastItem("Força do brilho");
        mapSlot("Onde brilha", surface.emissionMap, true, "Mapa de brilho");
        ImGui::TextDisabled("Acima de 1 ele \"vaza\" luz com o bloom (neon, lava, telas).");

        ImGui::SeparatorText("Transparência");

        int mode = static_cast<int>(surface.alphaMode);
        const char* modes[] = { "Sólido", "Recorte (folhas, grades)", "Translúcido (vidro, água)" };

        if (ImGui::Combo("Tipo", &mode, modes, 3) && mode != static_cast<int>(surface.alphaMode))
        {
            RecordUndo("Tipo de transparência");
            surface.alphaMode = static_cast<Vertex::AlphaMode>(mode);

            if (surface.alphaMode == Vertex::AlphaMode::Blend && surface.opacity >= 1.0f)
            {
                surface.opacity = 0.5f;
            }
        }

        if (surface.alphaMode != Vertex::AlphaMode::Opaque)
        {
            ImGui::SliderFloat("Opacidade", &surface.opacity, 0.0f, 1.0f, "%.2f");
            TrackLastItem("Opacidade");
        }

        if (surface.alphaMode == Vertex::AlphaMode::Cutout)
        {
            ImGui::SliderFloat("Limite do recorte", &surface.alphaCutoff, 0.01f, 1.0f, "%.2f");
            TrackLastItem("Limite do recorte");
            ImGui::TextDisabled("Usa o alpha (transparência) da textura.");
        }

        bool doubleSided = surface.doubleSided;

        if (ImGui::Checkbox("Dois lados", &doubleSided))
        {
            RecordUndo("Dois lados");
            surface.doubleSided = doubleSided;
        }

        ImGui::TreePop();
    }

    // Emissor de particulas: prontos (fogo, fumaca...) e todos os ajustes.
    void EditorApp::DrawParticlesInspector(Vertex::GameObject& object)
    {
        if (!Theme::SectionHeader(Theme::Icon::Particles, "Partículas", object.HasParticles() ? ImGuiTreeNodeFlags_DefaultOpen : 0))
        {
            return;
        }

        static const char* labels[] = { "Fogo", "Fumaça", "Faíscas", "Chuva", "Explosão", "Magia" };
        const std::vector<std::string>& presets = Vertex::ParticleEmitter::PresetNames();

        if (!object.HasParticles())
        {
            ImGui::TextDisabled("Sem partículas. Começar com:");

            for (size_t i = 0; i < presets.size(); ++i)
            {
                if (i % 3 != 0)
                {
                    ImGui::SameLine();
                }

                if (ImGui::Button(labels[i]))
                {
                    RecordUndo("Adicionar partículas");
                    object.AddParticles(Vertex::ParticleEmitter::Preset(presets[i]));
                }
            }

            return;
        }

        Vertex::ParticleEmitter& emitter = object.GetParticles();
        Vertex::ParticleSettings& p = emitter.settings;

        if (ImGui::BeginCombo("Trocar por", "(escolha um pronto)"))
        {
            for (size_t i = 0; i < presets.size(); ++i)
            {
                if (ImGui::Selectable(labels[i]))
                {
                    RecordUndo("Partículas prontas");
                    const std::string texture = p.texturePath;
                    Texture* loaded = p.texture;
                    p = Vertex::ParticleEmitter::Preset(presets[i]);
                    p.texturePath = texture;
                    p.texture = loaded;
                    emitter.Reset();
                }
            }

            ImGui::EndCombo();
        }

        // Pre-visualizacao no editor (fora do Play).
        if (!IsPlaying())
        {
            if (!previewAnimations)
            {
                if (ImGui::Button("Pré-visualizar"))
                {
                    previewAnimations = true;
                    emitter.Reset();
                }
            }
            else if (ImGui::Button("Parar pré-visualização##part"))
            {
                StopAnimationPreview();
            }

            ImGui::SameLine();
        }

        if (ImGui::Button("Soltar 20"))
        {
            emitter.Update(0.0f, object.GetWorldMatrix());
            emitter.Emit(20);
        }

        ImGui::SameLine();
        ImGui::TextDisabled("%d vivas", static_cast<int>(emitter.GetCount()));

        auto track = [this](const char* name) { TrackLastItem(name); };

        if (ImGui::TreeNodeEx("Emissão", ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::DragFloat("Por segundo", &p.rate, 0.5f, 0.0f, 5000.0f, "%.1f"); track("Partículas por segundo");
            ImGui::DragInt("Rajada inicial", &p.burst, 1.0f, 0, 5000); track("Rajada");
            ImGui::DragInt("Máximo", &p.maxParticles, 10.0f, 1, 20000); track("Máximo de partículas");

            bool loop = p.loop;
            if (ImGui::Checkbox("Repetir##part", &loop)) { RecordUndo("Repetir partículas"); p.loop = loop; }
            ImGui::SameLine();
            bool play = p.playOnStart;
            if (ImGui::Checkbox("Tocar ao iniciar##part", &play)) { RecordUndo("Tocar ao iniciar"); p.playOnStart = play; }

            if (!p.loop)
            {
                ImGui::DragFloat("Duração (s)", &p.duration, 0.05f, 0.0f, 600.0f, "%.2f"); track("Duração");
            }

            ImGui::DragFloat("Raio de nascimento", &p.emitRadius, 0.01f, 0.0f, 100.0f, "%.2f m"); track("Raio de nascimento");
            ImGui::TreePop();
        }

        if (ImGui::TreeNodeEx("Movimento", ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::DragFloatRange2("Vida (s)", &p.lifetimeMin, &p.lifetimeMax, 0.02f, 0.01f, 60.0f, "%.2f", "%.2f"); track("Vida");
            ImGui::DragFloatRange2("Velocidade", &p.speedMin, &p.speedMax, 0.05f, 0.0f, 200.0f, "%.2f", "%.2f"); track("Velocidade");
            Theme::DragVec3("Direção", &p.direction.x, 0.01f, -1.0f, 1.0f, "%.2f"); track("Direção");
            ImGui::SliderFloat("Abertura (°)##part", &p.spread, 0.0f, 180.0f, "%.0f"); track("Abertura");
            Theme::DragVec3("Gravidade", &p.gravity.x, 0.05f, -100.0f, 100.0f, "%.2f"); track("Gravidade");
            ImGui::DragFloat("Freio do ar", &p.drag, 0.01f, 0.0f, 20.0f, "%.2f"); track("Freio do ar");
            ImGui::DragFloat("Giro (°/s)", &p.spin, 1.0f, 0.0f, 1000.0f, "%.0f"); track("Giro");
            ImGui::DragFloat("Esticar", &p.stretch, 0.002f, 0.0f, 1.0f, "%.3f"); track("Esticar");

            bool worldSpace = p.worldSpace;
            if (ImGui::Checkbox("Ficam no mundo", &worldSpace)) { RecordUndo("Espaço das partículas"); p.worldSpace = worldSpace; }
            ImGui::SameLine();
            ImGui::TextDisabled("(desmarcado: andam junto com o objeto)");
            ImGui::TreePop();
        }

        if (ImGui::TreeNodeEx("Aparência", ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::DragFloatRange2("Tamanho", &p.startSize, &p.endSize, 0.01f, 0.0f, 50.0f, "início %.2f", "fim %.2f"); track("Tamanho");
            ImGui::ColorEdit3("Cor inicial", &p.startColor.x); track("Cor inicial");
            ImGui::ColorEdit3("Cor final", &p.endColor.x); track("Cor final");
            ImGui::DragFloatRange2("Opacidade##part", &p.startAlpha, &p.endAlpha, 0.01f, 0.0f, 1.0f, "início %.2f", "fim %.2f"); track("Opacidade");
            ImGui::DragFloat("Brilho", &p.brightness, 0.05f, 0.0f, 50.0f, "%.2f"); track("Brilho");

            int blend = static_cast<int>(p.blend);
            const char* blends[] = { "Soma luz (fogo, faíscas)", "Cobre (fumaça, chuva)" };

            if (ImGui::Combo("Mistura", &blend, blends, 2) && blend != static_cast<int>(p.blend))
            {
                RecordUndo("Mistura das partículas");
                p.blend = static_cast<Vertex::ParticleBlend>(blend);
            }

            char buffer[512];
            CopyText(buffer, sizeof(buffer), p.texturePath.empty() ? std::string("(bolinha suave; arraste uma imagem)") : p.texturePath);
            ImGui::BeginDisabled();
            ImGui::InputText("Textura##part", buffer, sizeof(buffer), ImGuiInputTextFlags_ReadOnly);
            ImGui::EndDisabled();

            if (ImGui::BeginDragDropTarget())
            {
                const std::string asset = AcceptAsset();

                if (!asset.empty() && Vertex::AssetCache::IsTextureFile(asset))
                {
                    if (Texture* texture = assets.LoadTexture(asset, true))
                    {
                        RecordUndo("Textura das partículas");
                        p.texture = texture;
                        p.texturePath = asset;
                    }
                }

                ImGui::EndDragDropTarget();
            }

            if (!p.texturePath.empty())
            {
                ImGui::SameLine();

                if (ImGui::SmallButton("x##parttex"))
                {
                    RecordUndo("Textura das partículas");
                    p.texture = nullptr;
                    p.texturePath.clear();
                }
            }

            ImGui::TreePop();
        }

        if (ImGui::SmallButton("Remover partículas"))
        {
            RecordUndo("Remover partículas");
            object.RemoveParticles();
        }

        ImGui::TextDisabled("Nos scripts: obj:EmitParticles(30), obj:StopParticles()");
    }

    // Junta: dobradica, mola, corda, solda, bola ou trilho.
    void EditorApp::DrawJointInspector(Vertex::GameObject& object)
    {
        if (!Theme::SectionHeader(Theme::Icon::Joint, "Junta", object.HasJoint() ? ImGuiTreeNodeFlags_DefaultOpen : 0))
        {
            return;
        }

        static const char* names[] = { "Solda (fixa)", "Dobradiça", "Bola (gira livre)", "Corda / corrente", "Mola", "Trilho" };

        if (!object.HasJoint())
        {
            ImGui::TextDisabled("Prende este objeto a outro (ou ao mundo).");

            for (int i = 0; i < 6; ++i)
            {
                if (i % 3 != 0) ImGui::SameLine();

                if (ImGui::Button(names[i]))
                {
                    RecordUndo("Adicionar junta");
                    Vertex::JointSettings joint;
                    joint.type = static_cast<Vertex::JointType>(i);

                    if (joint.type == Vertex::JointType::Distance || joint.type == Vertex::JointType::Spring)
                    {
                        // Presa 2 m acima, no mundo.
                        joint.targetAnchor = object.GetWorldPosition() + Vertex::Vector3(0.0f, 2.0f, 0.0f);
                    }

                    object.SetJoint(joint);

                    if (object.GetBody().type == Vertex::BodyType::Static)
                    {
                        object.SetBodyType(Vertex::BodyType::Dynamic);
                    }
                }
            }

            return;
        }

        Vertex::JointSettings& joint = object.GetJoint();

        int type = static_cast<int>(joint.type);

        if (ImGui::Combo("Tipo##junta", &type, names, 6) && type != static_cast<int>(joint.type))
        {
            RecordUndo("Tipo da junta");
            joint.type = static_cast<Vertex::JointType>(type);
        }

        char target[128];
        CopyText(target, sizeof(target), joint.target);

        if (ImGui::InputText("Preso em", target, sizeof(target)))
        {
            joint.target = target;
        }

        TrackLastItem("Alvo da junta");
        ImGui::TextDisabled(joint.target.empty() ? "(vazio = preso no mundo)" : "nome de outro objeto com colisor e corpo");

        Theme::DragVec3("Ponto (local)", &joint.anchor.x, 0.01f, 0.0f, 0.0f, "%.2f");
        TrackLastItem("Ponto da junta");

        const bool rope = joint.type == Vertex::JointType::Distance || joint.type == Vertex::JointType::Spring;

        if (rope)
        {
            Theme::DragVec3(joint.target.empty() ? "Outra ponta (mundo)" : "Outra ponta (local do outro)", &joint.targetAnchor.x, 0.01f, 0.0f, 0.0f, "%.2f");
            TrackLastItem("Outra ponta");
            ImGui::DragFloat("Mínimo (m)", &joint.minDistance, 0.01f, -1.0f, 1000.0f, "%.2f");
            TrackLastItem("Distância mínima");
            ImGui::DragFloat("Máximo (m)", &joint.maxDistance, 0.01f, -1.0f, 1000.0f, "%.2f");
            TrackLastItem("Distância máxima");
            ImGui::TextDisabled("-1 = a distância de quando o jogo começa.");
        }

        if (joint.type == Vertex::JointType::Spring)
        {
            ImGui::DragFloat("Oscilações/s", &joint.springFrequency, 0.05f, 0.0f, 30.0f, "%.2f");
            TrackLastItem("Frequência da mola");
            ImGui::SliderFloat("Amortecimento", &joint.springDamping, 0.0f, 1.0f, "%.2f");
            TrackLastItem("Amortecimento da mola");
        }

        if (joint.type == Vertex::JointType::Hinge || joint.type == Vertex::JointType::Slider)
        {
            Theme::DragVec3("Eixo (local)", &joint.axis.x, 0.01f, -1.0f, 1.0f, "%.2f");
            TrackLastItem("Eixo da junta");

            bool limits = joint.limits;

            if (ImGui::Checkbox("Limites", &limits))
            {
                RecordUndo("Limites da junta");
                joint.limits = limits;
            }

            if (joint.limits)
            {
                ImGui::DragFloatRange2(joint.type == Vertex::JointType::Hinge ? "De / até (graus)" : "De / até (m)",
                                       &joint.minLimit, &joint.maxLimit, 0.5f, -360.0f, 360.0f, "%.1f", "%.1f");
                TrackLastItem("Limites da junta");
            }

            bool motor = joint.motor;

            if (ImGui::Checkbox("Motor", &motor))
            {
                RecordUndo("Motor da junta");
                joint.motor = motor;
            }

            if (joint.motor)
            {
                ImGui::DragFloat(joint.type == Vertex::JointType::Hinge ? "Velocidade (graus/s)" : "Velocidade (m/s)", &joint.motorSpeed, 0.5f);
                TrackLastItem("Velocidade do motor");
                ImGui::DragFloat("Força máxima", &joint.motorForce, 5.0f, 0.0f, 1e6f, "%.0f");
                TrackLastItem("Força do motor");
            }
        }

        ImGui::TextDisabled("Precisa da física Jolt; um dos dois tem que ser Dynamic.");

        if (ImGui::SmallButton("Remover junta"))
        {
            RecordUndo("Remover junta");
            object.RemoveJoint();
        }
    }

    // Veiculo: carro de 4 rodas (Jolt).
    void EditorApp::DrawVehicleInspector(Vertex::GameObject& object)
    {
        if (!object.HasVehicle() && object.GetCollider().shape != Vertex::ColliderShape::Box)
        {
            return;
        }

        if (!Theme::SectionHeader(Theme::Icon::Car, "Veículo", object.HasVehicle() ? ImGuiTreeNodeFlags_DefaultOpen : 0))
        {
            return;
        }

        if (!object.HasVehicle())
        {
            ImGui::TextDisabled("Transforma esta caixa num carro de 4 rodas.");

            if (ImGui::Button("+ Veículo"))
            {
                RecordUndo("Adicionar veículo");
                object.SetVehicle(Vertex::VehicleSettings());
                object.SetBodyType(Vertex::BodyType::Dynamic);
                object.GetBody().mass = std::max(object.GetBody().mass, 800.0f);
            }

            return;
        }

        Vertex::VehicleSettings& v = object.GetVehicle();
        auto track = [this](const char* name) { TrackLastItem(name); };

        ImGui::DragFloat("Raio da roda", &v.wheelRadius, 0.01f, 0.05f, 3.0f, "%.2f m"); track("Raio da roda");
        ImGui::DragFloat("Largura da roda", &v.wheelWidth, 0.01f, 0.02f, 2.0f, "%.2f m"); track("Largura da roda");
        ImGui::DragFloat("Suspensão", &v.suspensionLength, 0.01f, 0.01f, 2.0f, "%.2f m"); track("Suspensão");
        ImGui::DragFloat("Dureza", &v.suspensionFrequency, 0.05f, 0.1f, 10.0f, "%.2f"); track("Dureza da suspensão");
        ImGui::DragFloat("Torque do motor", &v.engineTorque, 5.0f, 1.0f, 100000.0f, "%.0f Nm"); track("Torque");
        ImGui::DragFloat("Rotação máxima", &v.maxRpm, 50.0f, 1000.0f, 20000.0f, "%.0f rpm"); track("Rotação");
        ImGui::SliderFloat("Volante (graus)", &v.maxSteerAngle, 0.0f, 80.0f, "%.0f"); track("Volante");
        ImGui::DragFloat("Freio", &v.brakeTorque, 10.0f, 0.0f, 100000.0f, "%.0f Nm"); track("Freio");

        bool awd = v.fourWheelDrive;

        if (ImGui::Checkbox("Tração nas 4 rodas", &awd))
        {
            RecordUndo("Tração");
            v.fourWheelDrive = awd;
        }

        ImGui::SeparatorText("Rodas visuais (objetos sem colisor)");
        v.wheelObjects.resize(4);
        static const char* labels[] = { "Frente esq.", "Frente dir.", "Trás esq.", "Trás dir." };

        for (int i = 0; i < 4; ++i)
        {
            char name[128];
            CopyText(name, sizeof(name), v.wheelObjects[static_cast<size_t>(i)]);

            if (ImGui::InputText(labels[i], name, sizeof(name)))
            {
                v.wheelObjects[static_cast<size_t>(i)] = name;
            }

            track("Roda");
        }

        ImGui::TextDisabled("Scripts: obj.vehicleThrottle, vehicleSteering, vehicleBrake.");

        if (ImGui::SmallButton("Remover veículo"))
        {
            RecordUndo("Remover veículo");
            object.RemoveVehicle();
        }
    }
}
