// Painel da cena do editor: imagem da cena, camera do editor, grade,
// clique para selecionar, contorno, gizmos e arrastar assets para a cena.

#include "EditorApp.h"
#include "EditorPaths.h"
#include "EditorTheme.h"

#include "EditorPicking.h"

#include "Scenes/SceneSerializer.h"

#include <imgui.h>
#include <imgui_internal.h> // ImRect / BeginDragDropTargetCustom

#include <algorithm>
#include <iostream>
#include <cmath>
#include <cstdint>
#include <string>

namespace VertexEditor
{
    namespace
    {
        const char* ViewModeName(int mode)
        {
            return mode == 1 ? "Arame" : "Sombreado";
        }


        const Vertex::Vector3 OutlineColor(1.0f, 0.55f, 0.1f);

        float Snap(float value, float step)
        {
            return step > 0.0f ? std::round(value / step) * step : value;
        }
    }

    void EditorApp::DrawSceneToolbar()
    {
        // Barra do viewport: gizmo, eixos, encaixe (passos), grade, modo de
        // exibicao, velocidade da camera e testar. Tudo sao comandos (os mesmos
        // dos menus e atalhos).
        ImGui::Dummy(ImVec2(0.0f, 2.0f));
        ImGui::Indent(6.0f);
        VertexToolbar::BeginInline("barraViewport");

        VertexToolbar::Command(commands, "view.translate");
        VertexToolbar::Command(commands, "view.rotate");
        VertexToolbar::Command(commands, "view.scale");
        VertexToolbar::Separator();

        int space = gizmo.GetSpace() == Vertex::TransformGizmo::Space::Local ? 1 : 0;
        const VxTabItem spaces[] = { { "Mundo", VxIcon::Globe, "Setas nos eixos do mundo (X)" }, { "Local", VxIcon::Local, "Setas nos eixos do objeto (X)" } };

        if (VertexTab("espaco", spaces, 2, space, true))
        {
            gizmo.SetSpace(space == 1 ? Vertex::TransformGizmo::Space::Local : Vertex::TransformGizmo::Space::World);
        }

        ImGui::SameLine();
        VertexToolbar::Separator();

        // Encaixe: liga/desliga e os tres passos (mover, girar, escalar).
        VertexToolbar::Command(commands, "view.snap");
        const bool phone = PhoneLayout();   // celular: so os botoes (passos e modos ficam no menu Viewport / Preferencias)

        if (!phone)
        {
        ImGui::BeginDisabled(!settings.snap);
        VertexIcon(VxIcon::Move, ImGui::GetFrameHeight() * 0.62f, Theme::Muted);
        ImGui::SameLine(0.0f, 2.0f);
        VertexToolbar::DragValue("##passoMover", settings.snapMove, 0.05f, 0.01f, 100.0f, "%.2f", 50.0f);
        ImGui::SetItemTooltip("Passo do mover (metros)");
        VertexIcon(VxIcon::Rotate, ImGui::GetFrameHeight() * 0.62f, Theme::Muted);
        ImGui::SameLine(0.0f, 2.0f);
        VertexToolbar::DragValue("##passoGirar", settings.snapRotate, 0.5f, 1.0f, 180.0f, "%.0f°", 44.0f);
        ImGui::SetItemTooltip("Passo do girar (graus)");
        VertexIcon(VxIcon::Scale, ImGui::GetFrameHeight() * 0.62f, Theme::Muted);
        ImGui::SameLine(0.0f, 2.0f);
        VertexToolbar::DragValue("##passoEscalar", settings.snapScale, 0.01f, 0.01f, 10.0f, "%.2f", 44.0f);
        ImGui::SetItemTooltip("Passo do escalar");
        ImGui::EndDisabled();
        }
        VertexToolbar::Separator();

        VertexToolbar::Command(commands, "view.grid");

        if (!phone)
        {
        int mode = settings.wireframe ? 1 : 0;
        const VxTabItem modes[] = { { ViewModeName(0), VxIcon::Lit, "Sombreado (Alt+4)" }, { ViewModeName(1), VxIcon::Wireframe, "Arame (Alt+2)" } };

        if (VertexTab("modoExibicao", modes, 2, mode, true))
        {
            commands.Execute(mode == 1 ? "view.wireframe" : "view.shaded");
        }

        ImGui::SameLine();
        VertexToolbar::Separator();
        VertexIcon(VxIcon::Camera, ImGui::GetFrameHeight() * 0.62f, Theme::Muted);
        ImGui::SameLine(0.0f, 4.0f);
        ImGui::SetNextItemWidth(100.0f);
        ImGui::SliderFloat("##velocidade", &settings.cameraSpeed, 0.5f, 100.0f, "%.1f m/s", ImGuiSliderFlags_Logarithmic);
        ImGui::SetItemTooltip("Velocidade da câmera do editor (rodinha enquanto voa)");
        ImGui::SameLine();
        }

        // Selecao multipla: quantos.
        const std::vector<Vertex::GameObject*> chosen = SelectedObjects();

        if (chosen.size() > 1)
        {
            VertexToolbar::Label((std::to_string(chosen.size()) + " selecionados").c_str(), false);
        }

        VertexToolbar::EndInline();
        ImGui::Unindent(6.0f);
        ImGui::Dummy(ImVec2(0.0f, 1.0f));
    }

    void EditorApp::DrawSceneView(float deltaTime)
    {
        // Insiste por alguns frames (no primeiro frame o encaixe das
        // janelas ainda esta sendo montado e pode roubar o foco).
        if (wantSceneFocus)
        {
            ImGui::SetNextWindowFocus();

            if (sceneFocused || ++focusAttempts > 10)
            {
                wantSceneFocus = false;
                focusAttempts = 0;
            }
        }

        const bool open = PanelBegin("SceneView");

        // Foco do painel: teclado e controle so vao para o jogo com ele.
        const bool focusedNow = open && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);

        if (sceneFocused && !focusedNow)
        {
            gameInput.ReleaseAll();
        }

        sceneFocused = focusedNow;

        if (!open)
        {
            viewWidth = viewHeight = 0.0f;
            viewHovered = false;
            PanelEnd("SceneView");
            return;
        }

        // Celular: a barra do viewport vira uma coluna de botoes sobre a cena (DrawTouchBar).
        if (!PhoneLayout())
        {
            DrawSceneToolbar();
        }

        const ImVec2 position = ImGui::GetCursorScreenPos();
        const ImVec2 available = ImGui::GetContentRegionAvail();

        viewX = position.x;
        viewY = position.y;
        viewWidth = std::max(available.x, 1.0f);
        viewHeight = std::max(available.y, 1.0f);

        editorCamera.SetAspectRatio(viewWidth / viewHeight);

        if (IsPlaying())
        {
            scene.GetCamera().SetAspectRatio(viewWidth / viewHeight);
        }

        // A imagem e a cena desenhada no frame atual (RenderSceneView roda
        // antes do ImGui desenhar), entao nao ha atraso de um frame.
        if (sceneTarget.IsValid())
        {
            ImGui::Image(static_cast<ImTextureID>(static_cast<std::uintptr_t>(sceneTarget.GetColorTexture())),
                         ImVec2(viewWidth, viewHeight), ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f));
        }
        else
        {
            ImGui::Dummy(ImVec2(viewWidth, viewHeight));
        }

        const ImGuiIO& io = ImGui::GetIO();
        const ImVec2 mouse = io.MousePos;

        const bool mouseInView =
            mouse.x >= viewX && mouse.y >= viewY && mouse.x < viewX + viewWidth && mouse.y < viewY + viewHeight;

        viewHovered = mouseInView && ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);

        if (!project.IsOpen())
        {
            PanelEnd("SceneView");
            return;
        }

        const bool playing = playState == PlayState::Playing;
        const bool paused = playState == PlayState::Paused;

        // ---- Play: moldura, aviso e Esc ----
        if (IsPlaying())
        {
            ImDrawList* draw = ImGui::GetWindowDrawList();
            const ImU32 color = paused ? IM_COL32(205, 212, 224, 255) : IM_COL32(45, 140, 255, 255); // azul da logo
            draw->AddRect(ImVec2(viewX + 1.0f, viewY + 1.0f), ImVec2(viewX + viewWidth - 1.0f, viewY + viewHeight - 1.0f), color, 0.0f, 0, 3.0f);

            const char* text = paused ? "PAUSADO  (Ctrl+Shift+P continua, Ctrl+Alt+P avança um frame)"
                             : sceneFocused ? "JOGANDO  (Esc solta o teclado, Ctrl+P para)"
                             : "JOGANDO  (clique aqui para controlar o jogo)";

            // Embaixo, para nao cobrir o placar/HUD do jogo (que fica em cima).
            const float textY = viewY + viewHeight - ImGui::GetTextLineHeight() - 12.0f;
            draw->AddRectFilled(ImVec2(viewX + 8.0f, textY - 2.0f),
                                ImVec2(viewX + 16.0f + ImGui::CalcTextSize(text).x, textY + ImGui::GetTextLineHeight() + 2.0f),
                                IM_COL32(0, 0, 0, 150), 4.0f);
            draw->AddText(ImVec2(viewX + 12.0f, textY), color, text);

            if (sceneFocused && ImGui::IsKeyPressed(ImGuiKey_Escape, false))
            {
                ImGui::SetWindowFocus(nullptr);
                SDL_SetWindowRelativeMouseMode(window, false);
            }
        }

        // ---- Modo prefab: moldura azul e o nome do prefab ----
        if (InPrefabMode())
        {
            ImDrawList* draw = ImGui::GetWindowDrawList();
            const ImU32 color = IM_COL32(100, 180, 255, 255);
            draw->AddRect(ImVec2(viewX + 1.0f, viewY + 1.0f), ImVec2(viewX + viewWidth - 1.0f, viewY + viewHeight - 1.0f), color, 0.0f, 0, 3.0f);
            const std::string text = "MODO PREFAB: " + FromPath(ToPath(prefabEditPath).filename()) + "   (Ctrl+S salva; \"Voltar à cena\" na barra de cima)";
            const float textY = viewY + viewHeight - ImGui::GetTextLineHeight() - 12.0f;
            draw->AddRectFilled(ImVec2(viewX + 8.0f, textY - 2.0f),
                                ImVec2(viewX + 16.0f + ImGui::CalcTextSize(text.c_str()).x, textY + ImGui::GetTextLineHeight() + 2.0f),
                                IM_COL32(0, 0, 0, 150), 4.0f);
            draw->AddText(ImVec2(viewX + 12.0f, textY), color, text.c_str());
        }

        if (!IsPlaying())
        {
            UpdateEditorCamera(deltaTime, viewHovered);
        }

        // ---- Gizmo na camera do jogo (so editando) ----
        if (cameraSelected && !IsPlaying() && !flying && !orbiting && !io.KeyAlt)
        {
            gizmo.SetSnap(settings.snap || io.KeyCtrl);
            gizmo.SetSnapValues(settings.snapMove, settings.snapRotate, settings.snapScale);

            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && viewHovered && gizmo.IsOver())
            {
                BeginEdit("Mover câmera do jogo");
            }

            Vertex::Matrix4 world = CameraMatrix(scene.GetCamera());

            if (gizmo.ManipulateMatrix(world, editorCamera, viewX, viewY, viewWidth, viewHeight, false))
            {
                ApplyCameraMatrix(scene.GetCamera(), world);
            }

            if (gizmo.IsUsing())
            {
                gizmoDragging = true;
            }
        }

        // ---- Gizmo no objeto selecionado (editando ou pausado) ----
        Vertex::GameObject* selected = GetSelected();

        // Esculpindo terreno: o mouse e do pincel (sem gizmo no meio).
        const bool sculptMode = TerrainModeActive();

        if (selected && !playing && !flying && !orbiting && !io.KeyAlt && !sculptMode)
        {
            gizmo.SetSnap(settings.snap || io.KeyCtrl);
            gizmo.SetSnapValues(settings.snapMove, settings.snapRotate, settings.snapScale);

            const char* verb = "Mover ";

            if (gizmo.GetOperation() == Vertex::TransformGizmo::Operation::Rotate) verb = "Girar ";
            if (gizmo.GetOperation() == Vertex::TransformGizmo::Operation::Scale) verb = "Escalar ";

            // Fotografia para o desfazer no clique em cima do gizmo.
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && viewHovered && gizmo.IsOver())
            {
                BeginEdit(std::string(verb) + selected->GetName());
            }

            const Vertex::Matrix4 before = selected->GetWorldMatrix();
            gizmo.Manipulate(*selected, ViewCamera(), viewX, viewY, viewWidth, viewHeight);

            if (gizmo.IsUsing())
            {
                gizmoDragging = true;

                // Selecao multipla: os outros acompanham o mesmo movimento.
                const Vertex::Matrix4 after = selected->GetWorldMatrix();
                const Vertex::Matrix4 delta = after * before.Inverse();
                bool changed = false;
                for (int i = 0; i < 16; ++i) changed = changed || std::fabs(after.m[i] - before.m[i]) > 1e-7f;

                if (changed)
                {
                    for (Vertex::GameObject* other : SelectedObjects())
                    {
                        // So os de cima: um filho ja anda com o pai.
                        bool insideAnother = other == selected;

                        for (const Vertex::GameObject* parent = other->GetParent(); parent && !insideAnother; parent = parent->GetParent())
                        {
                            insideAnother = IsSelected(parent->GetId());
                        }

                        if (!insideAnother)
                        {
                            Vertex::TransformGizmo::ApplyWorldMatrix(*other, delta * other->GetWorldMatrix());
                        }
                    }
                }
            }
        }

        if (gizmoDragging && !gizmo.IsUsing())
        {
            gizmoDragging = false;
            CommitEdit();
        }

        // ---- Ferramenta ativa (terreno, folhagem...): usa o mouse no lugar do clique de selecionar ----
        VxViewportContext toolContext;
        toolContext.x = viewX;
        toolContext.y = viewY;
        toolContext.width = viewWidth;
        toolContext.height = viewHeight;
        toolContext.mouseX = mouse.x;
        toolContext.mouseY = mouse.y;
        toolContext.deltaTime = deltaTime;
        toolContext.hovered = viewHovered && !playing && !io.KeyAlt && (sculptMode || !gizmo.IsOver());

        if (VxTool* tool = tools.Active())
        {
            tool->HandleViewport(toolContext);
        }
        else
        {
            brushHover = false;
        }

        // ---- Icones de luzes e da camera do jogo (editando) ----
        Vertex::GameObject* iconObject = nullptr;  // icone sob o mouse
        bool iconCamera = false;

        if (!IsPlaying() && viewWidth > 1.0f && viewHeight > 1.0f)
        {
            editorCamera.SetAspectRatio(viewWidth / viewHeight);
            const Vertex::Matrix4 viewProjection = editorCamera.GetProjectionMatrix() * editorCamera.GetViewMatrix();
            ImDrawList* draw = ImGui::GetWindowDrawList();
            draw->PushClipRect(ImVec2(viewX, viewY), ImVec2(viewX + viewWidth, viewY + viewHeight), true);

            // Mundo -> tela; false se estiver atras da camera.
            auto toScreen = [&](const Vertex::Vector3& p, ImVec2& out)
            {
                const float* m = viewProjection.m;
                const float w = m[3] * p.x + m[7] * p.y + m[11] * p.z + m[15];

                if (w < 0.05f)
                {
                    return false;
                }

                const float x = (m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12]) / w;
                const float y = (m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13]) / w;
                out = ImVec2(viewX + (x * 0.5f + 0.5f) * viewWidth, viewY + (0.5f - y * 0.5f) * viewHeight);
                return true;
            };

            const float radius = 13.0f;
            float best = radius * radius;

            auto drawIcon = [&](const ImVec2& at, Theme::Icon icon, ImU32 color, bool chosen)
            {
                const bool hovered = viewHovered && (mouse.x - at.x) * (mouse.x - at.x) + (mouse.y - at.y) * (mouse.y - at.y) < radius * radius;
                draw->AddCircleFilled(at, radius, chosen ? IM_COL32(28, 95, 184, 235) : IM_COL32(8, 12, 20, hovered ? 235 : 190));
                draw->AddCircle(at, radius, chosen ? IM_COL32(110, 185, 255, 255) : (hovered ? IM_COL32(205, 212, 224, 220) : IM_COL32(60, 75, 95, 200)), 0, 1.5f);
                const float size = 16.0f;
                Theme::DrawIcon(draw, icon, ImVec2(at.x - size * 0.5f, at.y - size * 0.5f), size, color);
            };

            for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
            {
                Vertex::GameObject* object = scene.GetGameObject(i);

                if (!object || !object->HasLight() || !object->IsActiveInHierarchy())
                {
                    continue;
                }

                ImVec2 at;

                if (!toScreen(object->GetWorldPosition(), at))
                {
                    continue;
                }

                const Vertex::Light& light = object->GetLight();
                const ImU32 color = IM_COL32(static_cast<int>(std::min(1.0f, light.color.x) * 255.0f),
                                             static_cast<int>(std::min(1.0f, light.color.y) * 255.0f),
                                             static_cast<int>(std::min(1.0f, light.color.z) * 255.0f), 255);
                drawIcon(at, light.type == Vertex::LightType::Spot ? Theme::Icon::Spot : Theme::Icon::Light, color, object == selected);

                const float d = (mouse.x - at.x) * (mouse.x - at.x) + (mouse.y - at.y) * (mouse.y - at.y);

                if (d < best)
                {
                    best = d;
                    iconObject = object;
                    iconCamera = false;
                }
            }

            ImVec2 cameraAt;

            if (project.IsOpen() && toScreen(scene.GetCamera().GetPosition(), cameraAt))
            {
                drawIcon(cameraAt, Theme::Icon::Camera, Theme::AccentBright, cameraSelected);
                const float d = (mouse.x - cameraAt.x) * (mouse.x - cameraAt.x) + (mouse.y - cameraAt.y) * (mouse.y - cameraAt.y);

                if (d < best)
                {
                    iconObject = nullptr;
                    iconCamera = true;
                }
            }

            draw->PopClipRect();

            if (!viewHovered)
            {
                iconObject = nullptr;
                iconCamera = false;
            }
        }

        // ---- Navegacao (celulas andaveis e caminhos dos agentes) ----
        if (showNavigation)
        {
            DrawNavigationOverlay(viewX, viewY, viewWidth, viewHeight);
        }

        // ---- Desenho da ferramenta ativa (barra, contorno do pincel, ajuda) ----
        if (VxTool* tool = tools.Active())
        {
            toolContext.hovered = viewHovered;
            tool->DrawViewportOverlay(toolContext);
        }

        // ---- Clique para selecionar (jogando, o clique e do jogo) ----
        // No modo terreno o clique e do pincel (Esc sai do modo).
        if (viewHovered && !playing && !sculpting && !brushHover && !sculptMode && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !io.KeyAlt)
        {
            clickStartedInView = true;
            clickOnGizmo = (selected || (cameraSelected && !IsPlaying())) && gizmo.IsOver();
            clickStartX = mouse.x;
            clickStartY = mouse.y;
        }

        if (clickStartedInView && ImGui::IsMouseReleased(ImGuiMouseButton_Left) && touchSuppressClick)
        {
            // Toque: 2 dedos ou segurar (menu) nao seleciona nada ao soltar.
            clickStartedInView = false;
            touchSuppressClick = false;
        }

        if (clickStartedInView && ImGui::IsMouseReleased(ImGuiMouseButton_Left))
        {
            clickStartedInView = false;

            const float moved = std::fabs(mouse.x - clickStartX) + std::fabs(mouse.y - clickStartY);
            Vertex::Vector3 origin;
            Vertex::Vector3 direction;

            const bool additive = io.KeyCtrl || io.KeyShift;   // Ctrl/Shift+clique: junta ou tira da selecao

            if (!clickOnGizmo && moved < 5.0f && (iconObject || iconCamera))
            {
                // Clicou no icone de uma luz ou da camera.
                if (iconObject && additive) ToggleSelection(iconObject);
                else if (iconObject) Select(iconObject);
                else SelectGameCamera();
            }
            else if (!clickOnGizmo && moved < 5.0f && ScreenRay(mouse.x, mouse.y, origin, direction))
            {
                EditorPicking::Hit hit;
                const bool hitObject = EditorPicking::Pick(scene, origin, direction, hit);
                float cameraDistance = 0.0f;
                const bool hitCamera = !IsPlaying() && PickGameCamera(origin, direction, cameraDistance);

                if (hitCamera && (!hitObject || cameraDistance < hit.distance))
                {
                    SelectGameCamera();
                    orbitDistance = std::max(cameraDistance, 1.0f);
                }
                else if (hitObject)
                {
                    if (additive) ToggleSelection(EditorPicking::ChooseSelection(*hit.object, nullptr));
                    else Select(EditorPicking::ChooseSelection(*hit.object, GetSelected()));
                    orbitDistance = std::max(hit.distance, 1.0f);
                }
                else if (!additive)
                {
                    Select(nullptr);
                }
            }
        }

        // ---- Menu de contexto do viewport (clique rapido com o botao direito) ----
        if (openViewportMenu)
        {
            openViewportMenu = false;

            if (!IsPlaying() && viewHovered)
            {
                // O objeto embaixo do mouse entra na selecao (como nos editores 3D).
                Vertex::Vector3 origin;
                Vertex::Vector3 direction;
                EditorPicking::Hit hit;

                if (ScreenRay(mouse.x, mouse.y, origin, direction) && EditorPicking::Pick(scene, origin, direction, hit))
                {
                    Vertex::GameObject* target = EditorPicking::ChooseSelection(*hit.object, nullptr);
                    if (!IsSelected(target->GetId())) Select(target);
                }

                VertexContextMenu::OpenPopup("menuViewport");
            }
        }

        if (VertexContextMenu::BeginPopup("menuViewport"))
        {
            if (VertexContextMenu::BeginSubmenu("Criar", VxIcon::Plus, project.IsOpen()))
            {
                DrawCreateMenuItems(nullptr);
                VertexContextMenu::EndSubmenu();
            }

            VertexContextMenu::Separator();

            for (const char* id : { "edit.duplicate", "edit.delete", "edit.rename", "edit.focus" })
            {
                VertexMenuBar::CommandItem(commands, id);
            }

            VertexContextMenu::Separator();

            for (const char* id : { "edit.hide", "edit.lock", "edit.selectAll", "edit.deselect" })
            {
                VertexMenuBar::CommandItem(commands, id);
            }

            VertexContextMenu::Separator();

            if (VertexContextMenu::BeginSubmenu("Exibição", VxIcon::Lit))
            {
                for (const char* id : { "view.shaded", "view.wireframe", "view.grid" }) VertexMenuBar::CommandItem(commands, id);
                VertexContextMenu::EndSubmenu();
            }

            if (VertexContextMenu::BeginSubmenu("Gizmo", VxIcon::Move))
            {
                for (const char* id : { "view.translate", "view.rotate", "view.scale", "view.space", "view.snap" }) VertexMenuBar::CommandItem(commands, id);
                VertexContextMenu::EndSubmenu();
            }

            VertexContextMenu::End();
        }

        // ---- Soltar assets na cena ----
        const ImRect rect(ImVec2(viewX, viewY), ImVec2(viewX + viewWidth, viewY + viewHeight));

        if (ImGui::BeginDragDropTargetCustom(rect, ImGui::GetID("##SceneDrop")))
        {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("VTX_ASSET"))
            {
                const std::string path(static_cast<const char*>(payload->Data));
                const std::string extension = Vertex::AssetCache::Extension(path);

                if (Vertex::AssetCache::IsTextureFile(path))
                {
                    Vertex::Vector3 origin;
                    Vertex::Vector3 direction;
                    EditorPicking::Hit hit;

                    if (ScreenRay(mouse.x, mouse.y, origin, direction) && EditorPicking::Pick(scene, origin, direction, hit))
                    {
                        ApplyTexture(*hit.object, path);
                        Select(hit.object);
                    }
                }
                else if (extension == ".vscene")
                {
                    RunAfterUnsavedCheck([this, path]() { OpenScene(path); });
                }
                else if (extension == ".vmat")
                {
                    Vertex::Vector3 origin;
                    Vertex::Vector3 direction;
                    EditorPicking::Hit hit;

                    if (ScreenRay(mouse.x, mouse.y, origin, direction) && EditorPicking::Pick(scene, origin, direction, hit))
                    {
                        ApplyMaterialAsset(*hit.object, path);
                        Select(hit.object);
                    }
                    else
                    {
                        Notify("Solte o material em cima de um objeto", VxNotifyKind::Warning);
                    }
                }
                else if (extension == ".lua" || extension == ".vgraph")
                {
                    Vertex::Vector3 origin;
                    Vertex::Vector3 direction;
                    EditorPicking::Hit hit;

                    if (ScreenRay(mouse.x, mouse.y, origin, direction) && EditorPicking::Pick(scene, origin, direction, hit))
                    {
                        AssignScript(*hit.object, path);
                        Select(hit.object);
                    }
                }
                else
                {
                    const Vertex::Vector3 point = DropPoint(mouse.x, mouse.y);
                    SpawnAsset(path, &point);
                }
            }

            ImGui::EndDragDropTarget();
        }

        // Previa da camera do jogo no canto (camera selecionada, editando).
        previewWidth = previewHeight = 0.0f;

        if (cameraSelected && !IsPlaying() && viewWidth > 200.0f)
        {
            previewWidth = std::floor(viewWidth * 0.28f);
            previewHeight = std::floor(previewWidth * 9.0f / 16.0f);

            const ImVec2 corner(viewX + viewWidth - previewWidth - 10.0f, viewY + viewHeight - previewHeight - 10.0f);
            ImDrawList* draw = ImGui::GetWindowDrawList();

            if (previewTarget.IsValid())
            {
                draw->AddImage(static_cast<ImTextureID>(static_cast<std::uintptr_t>(previewTarget.GetColorTexture())),
                               corner, ImVec2(corner.x + previewWidth, corner.y + previewHeight), ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f));
            }

            draw->AddRect(ImVec2(corner.x - 1.0f, corner.y - 1.0f), ImVec2(corner.x + previewWidth + 1.0f, corner.y + previewHeight + 1.0f),
                          IM_COL32(255, 255, 255, 200));
            draw->AddText(ImVec2(corner.x + 6.0f, corner.y + 4.0f), IM_COL32(255, 255, 255, 230), "Câmera do jogo");
        }

        // Dica no canto quando a cena esta vazia.
        if (scene.GetGameObjectCount() == 0 && !IsPlaying())
        {
            ImGui::GetWindowDrawList()->AddText(ImVec2(viewX + 12.0f, viewY + 10.0f), IM_COL32(255, 255, 255, 170),
                                                "Cena vazia: use o menu Objeto ou arraste um modelo do painel Assets.");
        }

        PanelEnd("SceneView");
    }

    void EditorApp::UpdateEditorCamera(float deltaTime, bool hovered)
    {
        const ImGuiIO& io = ImGui::GetIO();

        if (touchUI)
        {
            UpdateTouchCamera(hovered);
        }

        // ---- Voar (botao direito segurado) ----
        if (!flying && hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
        {
            flying = true;
            focusAnimating = false;
            flyDeltaX = flyDeltaY = 0.0f;
            flyTravel = 0.0f;
            flyMovedKeys = false;
            SDL_SetWindowRelativeMouseMode(window, true);
        }

        if (flying && !ImGui::IsMouseDown(ImGuiMouseButton_Right))
        {
            flying = false;
            SDL_SetWindowRelativeMouseMode(window, false);

            // Clique rapido com o botao direito (sem girar nem andar) = menu de contexto.
            if (flyTravel < 4.0f && !flyMovedKeys)
            {
                openViewportMenu = true;
            }
        }

        if (flying)
        {
            const float sensitivity = 0.0025f;
            flyTravel += std::fabs(flyDeltaX) + std::fabs(flyDeltaY);

            Vertex::Vector3 rotation = editorCamera.GetRotation();
            rotation.y += flyDeltaX * sensitivity;
            rotation.x -= flyDeltaY * sensitivity;
            editorCamera.SetRotation(rotation);
            flyDeltaX = flyDeltaY = 0.0f;

            if (io.MouseWheel != 0.0f)
            {
                settings.cameraSpeed *= io.MouseWheel > 0.0f ? 1.2f : 1.0f / 1.2f;
                settings.cameraSpeed = std::clamp(settings.cameraSpeed, 0.5f, 100.0f);
            }

            Vertex::Vector3 move(0.0f, 0.0f, 0.0f);

            if (ImGui::IsKeyDown(ImGuiKey_W)) move += editorCamera.GetForward();
            if (ImGui::IsKeyDown(ImGuiKey_S)) move -= editorCamera.GetForward();
            if (ImGui::IsKeyDown(ImGuiKey_D)) move += editorCamera.GetRight();
            if (ImGui::IsKeyDown(ImGuiKey_A)) move -= editorCamera.GetRight();
            if (ImGui::IsKeyDown(ImGuiKey_E)) move += Vertex::Vector3::Up();
            if (ImGui::IsKeyDown(ImGuiKey_Q)) move -= Vertex::Vector3::Up();

            if (move.LengthSquared() > 0.0f)
            {
                flyMovedKeys = true;
                const float speed = settings.cameraSpeed * (io.KeyShift ? 3.0f : 1.0f);
                editorCamera.SetPosition(editorCamera.GetPosition() + move.Normalized() * speed * deltaTime);
            }

            return;
        }

        // ---- Arrastar a vista (botao do meio) ----
        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Middle))
        {
            panning = true;
            focusAnimating = false;
        }

        if (panning)
        {
            if (!ImGui::IsMouseDown(ImGuiMouseButton_Middle))
            {
                panning = false;
            }
            else
            {
                // Mais longe = arrasta mais rapido (a cena "acompanha" o mouse).
                const float scale = std::max(orbitDistance, 1.0f) * 0.0018f;
                editorCamera.SetPosition(editorCamera.GetPosition() -
                                         editorCamera.GetRight() * (io.MouseDelta.x * scale) +
                                         editorCamera.GetUp() * (io.MouseDelta.y * scale));
            }
        }

        // ---- Girar em volta (Alt + botao esquerdo) ----
        if (hovered && io.KeyAlt && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        {
            orbiting = true;
            focusAnimating = false;
        }

        if (orbiting)
        {
            if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
            {
                orbiting = false;
            }
            else
            {
                const Vertex::Vector3 pivot = editorCamera.GetPosition() + editorCamera.GetForward() * orbitDistance;

                Vertex::Vector3 rotation = editorCamera.GetRotation();
                rotation.y += io.MouseDelta.x * 0.005f;
                rotation.x -= io.MouseDelta.y * 0.005f;
                editorCamera.SetRotation(rotation);

                editorCamera.SetPosition(pivot - editorCamera.GetForward() * orbitDistance);
            }
        }

        // ---- Rodinha: aproximar / afastar ----
        if (hovered && io.MouseWheel != 0.0f)
        {
            focusAnimating = false;

            const float step = io.MouseWheel * std::max(orbitDistance * 0.15f, 0.3f);
            editorCamera.SetPosition(editorCamera.GetPosition() + editorCamera.GetForward() * step);
            orbitDistance = std::max(orbitDistance - step, 0.5f);
        }

        // ---- Animacao do "focar" (F) ----
        if (focusAnimating)
        {
            focusTime = std::min(focusTime + deltaTime / 0.25f, 1.0f);
            const float t = focusTime * focusTime * (3.0f - 2.0f * focusTime);

            editorCamera.SetPosition(Vertex::Vector3::Lerp(focusFrom, focusTo, t));

            if (focusTime >= 1.0f)
            {
                focusAnimating = false;
            }
        }
    }

    void EditorApp::FocusSelected()
    {
        if (IsPlaying())
        {
            return;
        }

        if (cameraSelected)
        {
            focusFrom = editorCamera.GetPosition();
            focusTo = scene.GetCamera().GetPosition() - editorCamera.GetForward() * 3.0f;
            focusTime = 0.0f;
            focusAnimating = true;
            orbitDistance = 3.0f;
            return;
        }

        Vertex::GameObject* selected = GetSelected();

        if (!selected)
        {
            return;
        }

        Vertex::Vector3 center = selected->GetWorldPosition();
        float radius = 1.0f;
        Vertex::Vector3 boundsMin;
        Vertex::Vector3 boundsMax;

        if (EditorPicking::WorldBounds(scene, *selected, boundsMin, boundsMax))
        {
            center = (boundsMin + boundsMax) * 0.5f;
            radius = std::max((boundsMax - boundsMin).Length() * 0.5f, 0.25f);
        }

        // Distancia para o objeto caber na vista, com uma folga.
        const float halfFov = Vertex::Radians(editorCamera.GetFOV()) * 0.5f;
        const float distance = radius / std::sin(halfFov) * 1.1f;

        focusFrom = editorCamera.GetPosition();
        focusTo = center - editorCamera.GetForward() * distance;
        focusTime = 0.0f;
        focusAnimating = true;
        orbitDistance = distance;
    }

    bool EditorApp::ScreenRay(float mouseX, float mouseY, Vertex::Vector3& origin, Vertex::Vector3& direction) const
    {
        if (viewWidth <= 1.0f || viewHeight <= 1.0f)
        {
            return false;
        }

        const float ndcX = ((mouseX - viewX) / viewWidth) * 2.0f - 1.0f;
        const float ndcY = 1.0f - ((mouseY - viewY) / viewHeight) * 2.0f;

        if (ndcX < -1.0f || ndcX > 1.0f || ndcY < -1.0f || ndcY > 1.0f)
        {
            return false;
        }

        const Vertex::Camera& camera = ViewCamera();
        origin = camera.GetPosition();
        direction = camera.GetRayDirection(ndcX, ndcY).Normalized();
        return true;
    }

    Vertex::Vector3 EditorApp::DropPoint(float mouseX, float mouseY)
    {
        Vertex::Vector3 origin;
        Vertex::Vector3 direction;

        if (!ScreenRay(mouseX, mouseY, origin, direction))
        {
            return editorCamera.GetPosition() + editorCamera.GetForward() * 6.0f;
        }

        Vertex::Vector3 point = origin + direction * 8.0f;
        EditorPicking::Hit hit;
        Vertex::Vector3 ground;

        if (EditorPicking::Pick(scene, origin, direction, hit))
        {
            point = hit.point;
        }
        else if (EditorPicking::RayPlaneY(origin, direction, 0.0f, ground) && (ground - origin).Length() < 200.0f)
        {
            point = ground;
        }

        if (settings.snap)
        {
            point.x = Snap(point.x, settings.snapMove);
            point.z = Snap(point.z, settings.snapMove);
        }

        return point;
    }

    void EditorApp::BuildGridLines(std::vector<Renderer::LineVertex>& lines) const
    {
        // Grade de 1 m no chao (y = 0), seguindo a camera; linha mais
        // forte a cada 10 m; eixo X vermelho e eixo Z azul.
        const int extent = 60;
        const float height = 0.003f; // um pouco acima, para nao "piscar" com chao em y = 0

        const Vertex::Vector3 cameraPosition = editorCamera.GetPosition();
        const int centerX = static_cast<int>(std::round(cameraPosition.x));
        const int centerZ = static_cast<int>(std::round(cameraPosition.z));

        // Cada linha vai em pedacos de 4 m: o esmaecer com a distancia (line.frag)
        // depende da posicao interpolada, e alguns drivers (o lavapipe, por
        // exemplo) interpolam linhas longas sem corrigir a perspectiva.
        auto add = [&lines](const Vertex::Vector3& a, const Vertex::Vector3& b, float r, float g, float bl, float alpha)
        {
            Renderer::LineVertex v;
            v.r = r; v.g = g; v.b = bl; v.a = alpha;
            const Vertex::Vector3 delta = b - a;
            const int pieces = std::max(1, static_cast<int>(std::ceil(delta.Length() / 4.0f)));
            for (int p = 0; p < pieces; ++p)
            {
                v.position = a + delta * (static_cast<float>(p) / pieces);
                lines.push_back(v);
                v.position = a + delta * (static_cast<float>(p + 1) / pieces);
                lines.push_back(v);
            }
        };

        const float minX = static_cast<float>(centerX - extent);
        const float maxX = static_cast<float>(centerX + extent);
        const float minZ = static_cast<float>(centerZ - extent);
        const float maxZ = static_cast<float>(centerZ + extent);

        for (int i = -extent; i <= extent; ++i)
        {
            const int x = centerX + i;
            const int z = centerZ + i;

            // Linhas paralelas a Z (x fixo).
            if (x == 0)
                add({ 0.0f, height, minZ }, { 0.0f, height, maxZ }, 0.25f, 0.45f, 1.0f, 0.85f);
            else if (x % 10 == 0)
                add({ float(x), height, minZ }, { float(x), height, maxZ }, 0.22f, 0.22f, 0.24f, 0.55f);
            else
                add({ float(x), height, minZ }, { float(x), height, maxZ }, 0.3f, 0.3f, 0.32f, 0.3f);

            // Linhas paralelas a X (z fixo).
            if (z == 0)
                add({ minX, height, 0.0f }, { maxX, height, 0.0f }, 1.0f, 0.3f, 0.3f, 0.85f);
            else if (z % 10 == 0)
                add({ minX, height, float(z) }, { maxX, height, float(z) }, 0.22f, 0.22f, 0.24f, 0.55f);
            else
                add({ minX, height, float(z) }, { maxX, height, float(z) }, 0.3f, 0.3f, 0.32f, 0.3f);
        }
    }

    void EditorApp::BuildGameCameraLines(std::vector<Renderer::LineVertex>& lines) const
    {
        // A camera do JOGO desenhada como uma piramide (o que o jogador vera).
        Vertex::Camera camera = scene.GetCamera();
        camera.SetAspectRatio(16.0f / 9.0f);

        const Vertex::Vector3 eye = camera.GetPosition();
        const float depth = 1.2f;

        Vertex::Vector3 corners[4];
        const float signs[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };

        for (int i = 0; i < 4; ++i)
        {
            const Vertex::Vector3 direction = camera.GetRayDirection(signs[i][0], signs[i][1]);
            const float along = std::max(direction.Dot(camera.GetForward()), 0.01f);
            corners[i] = eye + direction * (depth / along);
        }

        auto add = [&lines](const Vertex::Vector3& a, const Vertex::Vector3& b)
        {
            Renderer::LineVertex v;
            v.r = 0.95f; v.g = 0.95f; v.b = 0.95f; v.a = 0.9f;
            v.position = a;
            lines.push_back(v);
            v.position = b;
            lines.push_back(v);
        };

        for (int i = 0; i < 4; ++i)
        {
            add(eye, corners[i]);
            add(corners[i], corners[(i + 1) % 4]);
        }

        // "Seta" para cima, para saber qual lado e o de cima da tela.
        const Vertex::Vector3 topMiddle = (corners[2] + corners[3]) * 0.5f;
        add(corners[2], topMiddle + camera.GetUp() * 0.25f);
        add(corners[3], topMiddle + camera.GetUp() * 0.25f);
    }

    void EditorApp::RenderSceneView()
    {
        if (viewWidth < 2.0f || viewHeight < 2.0f)
        {
            return;
        }

        // Resolucao real (telas com zoom do Windows: 125%, 150%...).
        const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
        const int width = std::max(1, static_cast<int>(viewWidth * scale.x));
        const int height = std::max(1, static_cast<int>(viewHeight * scale.y));

        if (!sceneTarget.Resize(width, height))
        {
            return;
        }

        editorCamera.SetAspectRatio(static_cast<float>(width) / static_cast<float>(height));

        // Ferramentas > Calcular sondas de luz (ou o botao no Inspetor).
        if (bakeProbesRequested)
        {
            bakeProbesRequested = false;
            lastProbesBaked = renderer.BakeLightProbes(scene);
            std::cout << "Sondas de luz calculadas: " << lastProbesBaked << "\n";
            Notify(lastProbesBaked > 0 ? "Sondas de luz calculadas: " + std::to_string(lastProbesBaked) : std::string("Nenhuma sonda de luz na cena"),
                   lastProbesBaked > 0 ? VxNotifyKind::Success : VxNotifyKind::Warning);
            if (lastProbesBaked > 0) MarkDirty();
        }

        const int thickness = std::max(1, static_cast<int>(std::round(2.0f * scale.x)));

        // ---- Play: so o jogo, pela camera do jogo ----
        if (IsPlaying())
        {
            scene.GetCamera().SetAspectRatio(static_cast<float>(width) / static_cast<float>(height));

            renderer.SetRenderTarget(&sceneTarget);
            renderer.BeginFrame(scene.GetBackgroundColor());
            scene.Render(renderer);
            sceneObjectsDrawn = renderer.GetStats().objectsRendered;
            sceneObjectsCulled = renderer.GetStats().objectsCulled;
            sceneDrawCalls = renderer.GetStats().drawCalls;

            // Textos e botoes dos scripts (UI.Text, UI.Button...).
            gameUI.Flush(width, height);

            // Pausado: mostra o selecionado (para mexer pelo inspetor/gizmo).
            if (playState == PlayState::Paused)
            {
                if (const Vertex::GameObject* selected = GetSelected())
                {
                    renderer.DrawOutline(SelectionOutline(*selected), scene.GetCamera(), OutlineColor, thickness);
                }
            }

            renderer.SetRenderTarget(nullptr);
            return;
        }

        // A cena e desenhada pela camera do EDITOR; a do jogo fica guardada
        // (e o que vai para o arquivo).
        const Vertex::Camera gameCamera = scene.GetCamera();

        // Previa da camera do jogo (no canto, com ela selecionada).
        if (previewWidth > 1.0f && previewHeight > 1.0f &&
            previewTarget.Resize(static_cast<int>(previewWidth * scale.x), static_cast<int>(previewHeight * scale.y)))
        {
            scene.GetCamera().SetAspectRatio(previewWidth / previewHeight);
            renderer.SetRenderTarget(&previewTarget);
            renderer.BeginFrame(scene.GetBackgroundColor());
            scene.Render(renderer);
        }

        scene.SetCamera(editorCamera);

        renderer.SetRenderTarget(&sceneTarget);
        renderer.BeginFrame(scene.GetBackgroundColor());

        scene.Render(renderer);
        sceneObjectsDrawn = renderer.GetStats().objectsRendered;
        sceneObjectsCulled = renderer.GetStats().objectsCulled;
        sceneDrawCalls = renderer.GetStats().drawCalls;

        std::vector<Renderer::LineVertex> lines;

        if (settings.showGrid)
        {
            BuildGridLines(lines);
            renderer.DrawLines(lines, editorCamera, true, 55.0f);
            lines.clear();
        }

        if (project.IsOpen())
        {
            scene.SetCamera(gameCamera);
            BuildGameCameraLines(lines);
            scene.SetCamera(editorCamera);

            // Camera selecionada: piramide laranja.
            if (cameraSelected)
            {
                for (Renderer::LineVertex& v : lines)
                {
                    v.r = 1.0f; v.g = 0.55f; v.b = 0.1f; v.a = 1.0f;
                }
            }

            renderer.DrawLines(lines, editorCamera, !cameraSelected, 0.0f);
        }

        // Luzes: um losango em cada uma; a selecionada mostra o alcance/cone.
        {
            std::vector<Renderer::LineVertex> lightLines;
            const Vertex::GameObject* selectedLight = GetSelected();

            auto add = [&lightLines](const Vertex::Vector3& a, const Vertex::Vector3& b, const Vertex::Vector3& c, float alpha)
            {
                Renderer::LineVertex v;
                v.r = c.x; v.g = c.y; v.b = c.z; v.a = alpha;
                v.position = a; lightLines.push_back(v);
                v.position = b; lightLines.push_back(v);
            };

            // Emissores de particulas: uma estrelinha (para achar e clicar).
            for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
            {
                const Vertex::GameObject* object = scene.GetGameObject(i);

                if (!object || !object->HasParticles() || object->HasLight() || !object->IsActiveInHierarchy())
                {
                    continue;
                }

                const Vertex::Vector3 p = object->GetWorldPosition();
                const Vertex::Vector3 c(1.0f, 0.55f, 0.2f);
                const float s = 0.22f;

                add(p - Vertex::Vector3(s, 0, 0), p + Vertex::Vector3(s, 0, 0), c, 0.9f);
                add(p - Vertex::Vector3(0, s, 0), p + Vertex::Vector3(0, s, 0), c, 0.9f);
                add(p - Vertex::Vector3(0, 0, s), p + Vertex::Vector3(0, 0, s), c, 0.9f);
                add(p - Vertex::Vector3(s, s, 0) * 0.6f, p + Vertex::Vector3(s, s, 0) * 0.6f, c, 0.9f);
                add(p - Vertex::Vector3(s, -s, 0) * 0.6f, p + Vertex::Vector3(s, -s, 0) * 0.6f, c, 0.9f);

                // Direcao para onde elas saem (selecionado).
                if (object == selectedLight)
                {
                    const Vertex::Vector3 dir = object->GetWorldMatrix().TransformDirection(object->GetParticles().settings.direction);

                    if (dir.LengthSquared() > 1e-6f)
                    {
                        add(p, p + dir.Normalized() * 1.0f, c, 0.7f);
                    }
                }
            }

            for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
            {
                const Vertex::GameObject* object = scene.GetGameObject(i);

                if (!object || !object->HasLight() || !object->IsActiveInHierarchy())
                {
                    continue;
                }

                const Vertex::Light& light = object->GetLight();
                const Vertex::Vector3 p = object->GetWorldPosition();
                const Vertex::Vector3 c = light.enabled ? Vertex::Vector3(1.0f, 0.9f, 0.4f) : Vertex::Vector3(0.5f, 0.5f, 0.5f);
                const float s = 0.25f;
                const Vertex::Vector3 axes[3] = { { s, 0, 0 }, { 0, s, 0 }, { 0, 0, s } };

                for (int a = 0; a < 3; ++a)
                {
                    for (int b = a + 1; b < 3; ++b)
                    {
                        add(p + axes[a], p + axes[b], c, 0.9f);
                        add(p + axes[b], p - axes[a], c, 0.9f);
                        add(p - axes[a], p - axes[b], c, 0.9f);
                        add(p - axes[b], p + axes[a], c, 0.9f);
                    }
                }

                if (object != selectedLight)
                {
                    continue;
                }

                const Vertex::Matrix4 world = object->GetWorldMatrix();
                const Vertex::Vector3 forward = Vertex::Vector3(world.m[8], world.m[9], world.m[10]).Normalized();
                const Vertex::Vector3 right = Vertex::Vector3(world.m[0], world.m[1], world.m[2]).Normalized();
                const Vertex::Vector3 up = forward.Cross(right).Normalized();
                const int segments = 32;

                if (light.type == Vertex::LightType::Point)
                {
                    // Tres circulos do tamanho do alcance.
                    for (int k = 0; k < segments; ++k)
                    {
                        const float a0 = 6.2831853f * static_cast<float>(k) / segments;
                        const float a1 = 6.2831853f * static_cast<float>(k + 1) / segments;
                        const float r = light.range;
                        add(p + Vertex::Vector3(std::cos(a0), 0, std::sin(a0)) * r, p + Vertex::Vector3(std::cos(a1), 0, std::sin(a1)) * r, c, 0.6f);
                        add(p + Vertex::Vector3(std::cos(a0), std::sin(a0), 0) * r, p + Vertex::Vector3(std::cos(a1), std::sin(a1), 0) * r, c, 0.6f);
                        add(p + Vertex::Vector3(0, std::cos(a0), std::sin(a0)) * r, p + Vertex::Vector3(0, std::cos(a1), std::sin(a1)) * r, c, 0.6f);
                    }
                }
                else
                {
                    // Cone: borda no fim do alcance + 4 linhas da ponta.
                    const float angle = Vertex::Radians(light.outerAngle);
                    const Vertex::Vector3 center = p + forward * (light.range * std::cos(angle));
                    const float radius = light.range * std::sin(angle);

                    for (int k = 0; k < segments; ++k)
                    {
                        const float a0 = 6.2831853f * static_cast<float>(k) / segments;
                        const float a1 = 6.2831853f * static_cast<float>(k + 1) / segments;
                        const Vertex::Vector3 e0 = center + (right * std::cos(a0) + up * std::sin(a0)) * radius;
                        const Vertex::Vector3 e1 = center + (right * std::cos(a1) + up * std::sin(a1)) * radius;
                        add(e0, e1, c, 0.7f);

                        if (k % 8 == 0)
                        {
                            add(p, e0, c, 0.7f);
                        }
                    }
                }
            }

            if (!lightLines.empty())
            {
                renderer.DrawLines(lightLines, editorCamera, false, 0.0f);
            }
        }

        // No modo terreno o contorno da selecao so atrapalharia o pincel.
        if (const Vertex::GameObject* selected = GetSelected(); selected && !TerrainModeActive())
        {
            renderer.DrawOutline(SelectionOutline(*selected), editorCamera, OutlineColor, thickness);
        }

        scene.SetCamera(gameCamera);
        renderer.SetRenderTarget(nullptr);
    }

    // Celulas andaveis (verde-agua translucido) e o caminho de cada agente.
    void EditorApp::DrawNavigationOverlay(float viewX, float viewY, float viewWidth, float viewHeight)
    {
        const Vertex::NavigationGrid& nav = scene.GetNavigation();

        if (!nav.IsBuilt() || viewWidth < 2.0f || viewHeight < 2.0f)
        {
            return;
        }

        Vertex::Camera camera = IsPlaying() ? scene.GetCamera() : editorCamera;
        camera.SetAspectRatio(viewWidth / viewHeight);
        const Vertex::Matrix4 viewProjection = camera.GetProjectionMatrix() * camera.GetViewMatrix();
        const Vertex::Vector3 eye = camera.GetPosition();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->PushClipRect(ImVec2(viewX, viewY), ImVec2(viewX + viewWidth, viewY + viewHeight), true);

        auto toScreen = [&](const Vertex::Vector3& p, ImVec2& out)
        {
            const float* m = viewProjection.m;
            const float w = m[3] * p.x + m[7] * p.y + m[11] * p.z + m[15];
            if (w < 0.05f) return false;
            const float x = (m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12]) / w;
            const float y = (m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13]) / w;
            out = ImVec2(viewX + (x * 0.5f + 0.5f) * viewWidth, viewY + (0.5f - y * 0.5f) * viewHeight);
            return true;
        };

        const float half = nav.GetCellSize() * 0.45f;
        const float range = 70.0f;   // so perto da camera (cenas grandes)
        const ImU32 fill = IM_COL32(0, 184, 255, 46);
        int drawn = 0;

        for (int z = 0; z < nav.GetDepth() && drawn < 40000; ++z)
        {
            for (int x = 0; x < nav.GetWidth() && drawn < 40000; ++x)
            {
                if (!nav.CellWalkable(x, z)) continue;

                const Vertex::Vector3 c = nav.CellCenter(x, z);
                const float dx = c.x - eye.x, dz = c.z - eye.z;
                if (dx * dx + dz * dz > range * range) continue;

                const float y = c.y + 0.03f;
                ImVec2 a, b, d, e;

                if (toScreen(Vertex::Vector3(c.x - half, y, c.z - half), a) && toScreen(Vertex::Vector3(c.x + half, y, c.z - half), b) &&
                    toScreen(Vertex::Vector3(c.x + half, y, c.z + half), d) && toScreen(Vertex::Vector3(c.x - half, y, c.z + half), e))
                {
                    draw->AddQuadFilled(a, b, d, e, fill);
                    ++drawn;
                }
            }
        }

        // Caminho de cada agente andando.
        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
        {
            const Vertex::GameObject* object = scene.GetGameObject(i);
            if (!object || !object->HasNavAgent() || !object->GetNavAgentState().moving) continue;

            const Vertex::NavAgentState& state = object->GetNavAgentState();
            ImVec2 previous;
            bool hasPrevious = toScreen(object->GetWorldPosition(), previous);

            for (size_t k = state.next; k < state.path.size(); ++k)
            {
                ImVec2 point;
                if (!toScreen(state.path[k] + Vertex::Vector3(0.0f, 0.1f, 0.0f), point)) { hasPrevious = false; continue; }
                if (hasPrevious) draw->AddLine(previous, point, IM_COL32(255, 181, 71, 230), 2.5f);
                draw->AddCircleFilled(point, 4.0f, IM_COL32(255, 181, 71, 255));
                previous = point;
                hasPrevious = true;
            }
        }

        draw->PopClipRect();
    }
}
