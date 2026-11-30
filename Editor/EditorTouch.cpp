// Modo toque do editor: interface maior, gestos na cena, rolar com o dedo,
// segurar = botao direito, e o arranjo de celular (um painel por vez).
//
// Os gestos em si (tap, segurar, 2 dedos...) ficam em TouchGestures.h, sem
// SDL e sem ImGui. O SDL ja transforma o 1o dedo em mouse (o ImGui clica
// nos botoes sozinho); aqui entra o que o mouse nao cobre.

#include "EditorApp.h"
#include "EditorTheme.h"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <iostream>

namespace VertexEditor
{
    void EditorApp::SetTouchUI(bool enabled)
    {
        if (touchUI != enabled)
        {
            std::cout << "Modo toque " << (enabled ? "ligado" : "desligado") << ".\n";
        }

        touchUI = enabled;
        ApplyTheme();

        ImGuiIO& io = ImGui::GetIO();
        io.ConfigWindowsMoveFromTitleBarOnly = enabled;   // arrastar o dedo no painel rola, nao move a janela
        io.MouseDragThreshold = enabled ? 20.0f : 6.0f;   // arrastar para soltar (drag & drop) so depois de rolar ter chance

        touch.slop = 10.0f * std::max(settings.uiScale, 1.0f);
        touch.doubleTapDistance = 40.0f * std::max(settings.uiScale, 1.0f);

        if (!enabled)
        {
            touch.Cancel();
            touchFrame = TouchGestures::Frame();
        }
    }

    bool EditorApp::PhoneLayout() const
    {
        if (!touchUI) return false;
        const ImVec2 size = ImGui::GetMainViewport()->Size;
        const float scale = std::max(settings.uiScale, 0.5f);
        return size.y > size.x || size.x / scale < 1000.0f || size.y / scale < 600.0f;
    }

    void EditorApp::ApplySafeArea()
    {
        // A area segura (sem entalhe da camera, cantos arredondados e barras
        // do sistema) vira margem da area de trabalho do ImGui: menus, barras
        // e paineis ficam dentro dela. No PC e a janela inteira (margem 0).
        SDL_Rect safe{};
        int width = 0;
        int height = 0;
        if (!SDL_GetWindowSafeArea(window, &safe) || !SDL_GetWindowSize(window, &width, &height) || safe.w <= 0 || safe.h <= 0)
        {
            return;
        }

        const float left = static_cast<float>(safe.x);
        const float top = static_cast<float>(safe.y);
        const float right = static_cast<float>(width - (safe.x + safe.w));
        const float bottom = static_cast<float>(height - (safe.y + safe.h));

        // Registro quando muda (celular: girar, entrar em tela cheia).
        static SDL_Rect lastSafe{ -1, -1, -1, -1 };
        if (safe.x != lastSafe.x || safe.y != lastSafe.y || safe.w != lastSafe.w || safe.h != lastSafe.h)
        {
            lastSafe = safe;
            std::cout << "Tela: " << width << "x" << height << " pontos, area segura " << safe.x << "," << safe.y << " " << safe.w << "x" << safe.h
                      << " (escala " << SDL_GetWindowDisplayScale(window) << ")\n";
        }

        if (left <= 0.0f && top <= 0.0f && right <= 0.0f && bottom <= 0.0f)
        {
            return;
        }

        ImGuiViewportP* viewport = static_cast<ImGuiViewportP*>(ImGui::GetMainViewport());
        viewport->BuildWorkInsetMin.x += left;
        viewport->BuildWorkInsetMin.y += top;
        viewport->BuildWorkInsetMax.x += right;
        viewport->BuildWorkInsetMax.y += bottom;

        // Ja vale neste quadro tambem (sem pular no primeiro).
        viewport->WorkInsetMin = ImMax(viewport->WorkInsetMin, ImVec2(left, top));
        viewport->WorkInsetMax = ImMax(viewport->WorkInsetMax, ImVec2(right, bottom));
        viewport->UpdateWorkRect();
    }

    void EditorApp::HandleBackButton()
    {
        ImGuiIO& io = ImGui::GetIO();

        if (ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel))
        {
            io.AddKeyEvent(ImGuiKey_Escape, true);   // fecha o menu/janela como o Esc
            io.AddKeyEvent(ImGuiKey_Escape, false);
        }
        else if (showGuide)
        {
            showGuide = false;
        }
        else if (showPreferences)
        {
            showPreferences = false;
        }
        else if (IsPlaying())
        {
            StopPlay();
        }
        else if (hubVisible && project.IsOpen())
        {
            hubVisible = false;
        }
        else
        {
            Notify("Para sair: Menu > Arquivo > Sair (o trabalho fica salvo automaticamente).", VxNotifyKind::Info);
        }
    }

    void EditorApp::HandleTouchEvent(const SDL_Event& event)
    {
        if (event.tfinger.touchID == SDL_MOUSE_TOUCHID)
        {
            return;   // mouse fingindo dedo (Android): o mouse ja e tratado
        }

        if (!touchUI && settings.touchMode == "auto" && event.type == SDL_EVENT_FINGER_DOWN)
        {
            SetTouchUI(true);
            Notify("Modo toque ligado (Preferências > Modo toque para mudar).", VxNotifyKind::Info);
        }

        if (!touchUI)
        {
            return;
        }

        int width = 0;
        int height = 0;
        SDL_GetWindowSize(window, &width, &height);
        const float x = event.tfinger.x * static_cast<float>(width);
        const float y = event.tfinger.y * static_cast<float>(height);

        switch (event.type)
        {
        case SDL_EVENT_FINGER_DOWN:
            if (touch.Fingers() == 0)
            {
                const bool inView = x >= viewX && x < viewX + viewWidth && y >= viewY && y < viewY + viewHeight;
                const bool onBar = (x >= touchBarRect[0] && x < touchBarRect[2] && y >= touchBarRect[1] && y < touchBarRect[3]) ||
                                   (x >= gizmoBarRect[0] && x < gizmoBarRect[2] && y >= gizmoBarRect[1] && y < gizmoBarRect[3]);
                const bool popup = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
                touchStartedInView = inView && !onBar && !popup && !hubScreen;
                touchSuppressClick = false;
            }
            touch.Down(event.tfinger.fingerID, x, y, touchClock);
            break;

        case SDL_EVENT_FINGER_MOTION:
            touch.Move(event.tfinger.fingerID, x, y);
            break;

        case SDL_EVENT_FINGER_UP:
            touch.Up(event.tfinger.fingerID, x, y, touchClock);
            break;

        case SDL_EVENT_FINGER_CANCELED:
            touch.Cancel();
            touchSuppressClick = true;
            break;

        default:
            break;
        }
    }

    void EditorApp::UpdateTouch(float deltaTime)
    {
        if (!touchUI)
        {
            return;
        }

        ImGuiIO& io = ImGui::GetIO();

        // Segurar fora da cena: solta o botao direito no quadro seguinte.
        if (touchRightClick == 1)
        {
            io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
            io.AddMouseButtonEvent(ImGuiMouseButton_Right, false);
            touchRightClick = 0;
        }

        touchClock += deltaTime;
        touch.Update(touchClock);
        touchFrame = touch.Take();

        // Segurar em cima de um painel = botao direito (menus de contexto).
        if (touchFrame.longPress && !touchStartedInView)
        {
            io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
            io.AddMousePosEvent(touchFrame.x, touchFrame.y);
            io.AddMouseButtonEvent(ImGuiMouseButton_Right, true);
            touchRightClick = 1;
        }
    }

    void EditorApp::UpdateTouchCamera(bool hovered)
    {
        (void)hovered;
        const TouchGestures::Frame& t = touchFrame;

        if (!touchStartedInView || IsPlaying())
        {
            return;
        }

        // 2 dedos: arrastar a vista e pinçar para aproximar/afastar.
        if (t.multi)
        {
            touchSuppressClick = true;

            if (t.panX != 0.0f || t.panY != 0.0f || t.pinch != 0.0f)
            {
                focusAnimating = false;
                const float scale = std::max(orbitDistance, 1.0f) * 0.0022f / std::max(settings.uiScale, 1.0f);
                editorCamera.SetPosition(editorCamera.GetPosition() - editorCamera.GetRight() * (t.panX * scale) + editorCamera.GetUp() * (t.panY * scale));

                const float step = t.pinch * std::max(orbitDistance * 0.006f, 0.01f) / std::max(settings.uiScale, 1.0f);
                editorCamera.SetPosition(editorCamera.GetPosition() + editorCamera.GetForward() * step);
                orbitDistance = std::max(orbitDistance - step, 0.5f);
            }
            return;
        }

        // Segurar parado: o menu do viewport (como o botao direito).
        if (t.longPress)
        {
            touchSuppressClick = true;
            openViewportMenu = true;
            return;
        }

        // Dois toques: foca o que foi tocado.
        if (t.doubleTap)
        {
            FocusSelected();
            return;
        }

        // 1 dedo arrastando (fora do gizmo): gira em volta do ponto da frente.
        if (t.moved && !t.held && !clickOnGizmo && !gizmoDragging && (t.dragX != 0.0f || t.dragY != 0.0f))
        {
            focusAnimating = false;
            const float speed = 0.006f / std::max(settings.uiScale, 1.0f);
            const Vertex::Vector3 pivot = editorCamera.GetPosition() + editorCamera.GetForward() * orbitDistance;
            Vertex::Vector3 rotation = editorCamera.GetRotation();
            rotation.y += t.dragX * speed;
            rotation.x = std::clamp(rotation.x - t.dragY * speed, -1.55f, 1.55f);
            editorCamera.SetRotation(rotation);
            editorCamera.SetPosition(pivot - editorCamera.GetForward() * orbitDistance);
        }
    }

    void EditorApp::ApplyTouchScroll()
    {
        const TouchGestures::Frame& t = touchFrame;

        if (!touchUI || touchStartedInView || t.fingers != 1 || t.multi || !t.moved || t.held || (t.dragX == 0.0f && t.dragY == 0.0f))
        {
            return;
        }

        ImGuiContext& g = *ImGui::GetCurrentContext();

        if (g.DragDropActive)
        {
            return;
        }

        // Sobe ate a janela que tem o que rolar.
        ImGuiWindow* target = g.HoveredWindow;
        while (target && target->ScrollMax.y <= 0.0f && target->ScrollMax.x <= 0.0f && (target->Flags & ImGuiWindowFlags_ChildWindow))
        {
            target = target->ParentWindow;
        }

        if (!target || (target->ScrollMax.y <= 0.0f && target->ScrollMax.x <= 0.0f))
        {
            return;
        }

        // O dedo encostou num botao/linha e saiu andando: era para rolar.
        // (Um campo de arrastar/slider ja mudou de valor: esse continua.)
        if (g.ActiveId != 0)
        {
            if (g.ActiveIdHasBeenEditedBefore)
            {
                return;
            }
            ImGui::ClearActiveID();
        }

        if (target->ScrollMax.y > 0.0f) ImGui::SetScrollY(target, std::clamp(target->Scroll.y - t.dragY, 0.0f, target->ScrollMax.y));
        if (target->ScrollMax.x > 0.0f && std::fabs(t.dragX) > std::fabs(t.dragY)) ImGui::SetScrollX(target, std::clamp(target->Scroll.x - t.dragX, 0.0f, target->ScrollMax.x));
    }

    void EditorApp::DrawTouchBar()
    {
        touchBarRect[0] = touchBarRect[1] = touchBarRect[2] = touchBarRect[3] = 0.0f;
        gizmoBarRect[0] = gizmoBarRect[1] = gizmoBarRect[2] = gizmoBarRect[3] = 0.0f;

        if (!touchUI || IsPlaying() || viewWidth < 120.0f || viewHeight < 120.0f || !showViewport)
        {
            return;
        }

        const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                                       ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoMove;
        const float margin = 10.0f;
        const bool phone = PhoneLayout();
        // Celular: so icones, no canto de baixo a direita (a coluna do gizmo fica em cima a esquerda).
        if (phone) ImGui::SetNextWindowPos(ImVec2(viewX + viewWidth - margin, viewY + viewHeight - margin), ImGuiCond_Always, ImVec2(1.0f, 1.0f));
        else ImGui::SetNextWindowPos(ImVec2(viewX + margin, viewY + viewHeight - margin), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
        ImGui::SetNextWindowBgAlpha(0.82f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 8.0f));

        if (ImGui::Begin("##barraToque", nullptr, flags))
        {
            const bool hasSelection = GetSelected() != nullptr || cameraSelected;

            auto button = [&](const char* id, VxIcon icon, const char* label, bool enabled)
            {
                ImGui::BeginDisabled(!enabled);
                const bool pressed = Theme::IconButton(icon, label);
                ImGui::EndDisabled();
                ImGui::SameLine();
                (void)id;
                return pressed;
            };

            if (button("focar", VxIcon::Search, phone ? "##focarToque" : "Focar", hasSelection)) commands.Execute("edit.focus");
            if (phone) ImGui::SetItemTooltip("Focar");
            if (button("duplicar", VxIcon::Copy, phone ? "##duplicarToque" : "Duplicar", hasSelection)) commands.Execute("edit.duplicate");
            if (phone) ImGui::SetItemTooltip("Duplicar");
            if (button("apagar", VxIcon::Trash, phone ? "##apagarToque" : "Apagar", hasSelection)) commands.Execute("edit.delete");
            if (phone) ImGui::SetItemTooltip("Apagar");
            if (button("desfazer", VxIcon::Undo, "##desfazerToque", undo.CanUndo())) commands.Execute("edit.undo");
            if (button("menu", VxIcon::List, "##menuToque", true)) openViewportMenu = true;
            ImGui::NewLine();

            const ImVec2 pos = ImGui::GetWindowPos();
            const ImVec2 size = ImGui::GetWindowSize();
            touchBarRect[0] = pos.x;
            touchBarRect[1] = pos.y;
            touchBarRect[2] = pos.x + size.x;
            touchBarRect[3] = pos.y + size.y;
        }

        ImGui::End();

        // Celular: a barra do viewport vira uma coluna no canto de cima:
        // mover, girar, escalar, eixos do mundo/objeto, encaixe e grade.
        if (phone)
        {
            ImGui::SetNextWindowPos(ImVec2(viewX + margin, viewY + margin), ImGuiCond_Always, ImVec2(0.0f, 0.0f));
            ImGui::SetNextWindowBgAlpha(0.82f);

            // Tela baixa: a coluna nao cabe acima da barra de baixo; vira uma linha.
            const ImGuiStyle& style = ImGui::GetStyle();
            const float buttonStep = ImGui::GetFrameHeight() + style.ItemSpacing.y;
            const float columnHeight = 6.0f * buttonStep + style.ItemSpacing.y * 2.0f + 16.0f;
            const float barHeight = touchBarRect[3] > touchBarRect[1] ? touchBarRect[3] - touchBarRect[1] : buttonStep + 16.0f;
            const bool row = viewHeight < columnHeight + barHeight + 3.0f * margin;

            if (ImGui::Begin("##barraGizmo", nullptr, flags))
            {
                auto command = [&](const char* id)
                {
                    VxCommand* c = commands.Find(id);
                    if (!c) return;
                    if (VertexIconButton((std::string("##g_") + id).c_str(), static_cast<VxIcon>(c->icon), c->DisplayLabel().c_str(), c->IsChecked(), c->IsEnabled()))
                    {
                        commands.Execute(id);
                    }
                    if (row) ImGui::SameLine();
                };

                command("view.translate");
                command("view.rotate");
                command("view.scale");
                if (!row) ImGui::Separator();
                const bool local = gizmo.GetSpace() == Vertex::TransformGizmo::Space::Local;
                if (VertexIconButton("##g_espaco", local ? VxIcon::Local : VxIcon::Globe, local ? "Eixos do objeto (toque: mundo)" : "Eixos do mundo (toque: objeto)", local))
                {
                    gizmo.SetSpace(local ? Vertex::TransformGizmo::Space::World : Vertex::TransformGizmo::Space::Local);
                }
                if (row) ImGui::SameLine();
                command("view.snap");
                command("view.grid");
                if (row) ImGui::NewLine();

                const ImVec2 pos = ImGui::GetWindowPos();
                const ImVec2 size = ImGui::GetWindowSize();
                gizmoBarRect[0] = pos.x;
                gizmoBarRect[1] = pos.y;
                gizmoBarRect[2] = pos.x + size.x;
                gizmoBarRect[3] = pos.y + size.y;
            }

            ImGui::End();
        }

        ImGui::PopStyleVar(2);
    }
}
