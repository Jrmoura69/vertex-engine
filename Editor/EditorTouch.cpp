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
                const bool onBar = x >= touchBarRect[0] && x < touchBarRect[2] && y >= touchBarRect[1] && y < touchBarRect[3];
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

        if (!touchUI || IsPlaying() || viewWidth < 120.0f || viewHeight < 120.0f || !showViewport)
        {
            return;
        }

        const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                                       ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoMove;
        const float margin = 10.0f;
        ImGui::SetNextWindowPos(ImVec2(viewX + margin, viewY + viewHeight - margin), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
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

            if (button("focar", VxIcon::Search, "Focar", hasSelection)) commands.Execute("edit.focus");
            if (button("duplicar", VxIcon::Copy, "Duplicar", hasSelection)) commands.Execute("edit.duplicate");
            if (button("apagar", VxIcon::Trash, "Apagar", hasSelection)) commands.Execute("edit.delete");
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
        ImGui::PopStyleVar(2);
    }
}
