// Vertex Editor: implementacao dos componentes (a unica parte, junto com o
// tema, que conversa direto com o Dear ImGui).

#include "VertexUI.h"

#include "../EditorTheme.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace VertexEditor
{
    namespace
    {
        ImU32 OrDefault(std::uint32_t color, ImU32 fallback)
        {
            return color ? static_cast<ImU32>(color) : fallback;
        }

        VxUndoHooks undoHooks;
        VxNotificationQueue notifications;

        // Desfazer de um campo: comecou / terminou / clicou sem mudar.
        VxEdit TrackItem(const char* label, bool changed)
        {
            VxEdit edit;
            edit.changed = changed;

            if (ImGui::IsItemActivated())
            {
                edit.started = true;
                if (undoHooks.begin) undoHooks.begin(label);
            }

            if (ImGui::IsItemDeactivatedAfterEdit())
            {
                edit.finished = true;
                if (undoHooks.commit) undoHooks.commit();
            }
            else if (ImGui::IsItemDeactivated())
            {
                if (undoHooks.cancel) undoHooks.cancel();
            }

            return edit;
        }

        // Campos que mudam num clique so (caixa de marcar, lista): comeca e termina juntos.
        VxEdit InstantEdit(const char* label, bool changed)
        {
            VxEdit edit;

            if (changed)
            {
                edit.changed = edit.started = edit.finished = true;
                if (undoHooks.begin) undoHooks.begin(label);
                if (undoHooks.commit) undoHooks.commit();
            }

            return edit;
        }

        // Linha da grade de propriedades: nome e o campo ocupando o resto.
        void PropertyLabel(const char* label, const char* tooltip)
        {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            const char* end = std::strstr(label, "##");
            ImGui::TextUnformatted(label, end);

            if (tooltip && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
            {
                ImGui::SetTooltip("%s", tooltip);
            }

            ImGui::TableSetColumnIndex(1);
            ImGui::SetNextItemWidth(-FLT_MIN);
        }

        std::string HiddenId(const char* label)
        {
            const char* hash = std::strstr(label, "##");
            return std::string("##") + (hash ? hash + 2 : label);
        }

        ImGuiKey KeyFromName(const std::string& key)
        {
            if (key.size() == 1)
            {
                const char c = key[0];
                if (c >= 'A' && c <= 'Z') return static_cast<ImGuiKey>(ImGuiKey_A + (c - 'A'));
                if (c >= '0' && c <= '9') return static_cast<ImGuiKey>(ImGuiKey_0 + (c - '0'));
                switch (c)
                {
                case '[': return ImGuiKey_LeftBracket;
                case ']': return ImGuiKey_RightBracket;
                case '-': return ImGuiKey_Minus;
                case '=': return ImGuiKey_Equal;
                case ';': return ImGuiKey_Semicolon;
                case '\'': return ImGuiKey_Apostrophe;
                case '`': return ImGuiKey_GraveAccent;
                default: break;
                }
            }

            if (key.size() >= 2 && key[0] == 'F')
            {
                const int n = std::atoi(key.c_str() + 1);
                if (n >= 1 && n <= 12) return static_cast<ImGuiKey>(ImGuiKey_F1 + (n - 1));
            }

            struct Named { const char* name; ImGuiKey key; };
            static const Named named[] = {
                { "Delete", ImGuiKey_Delete }, { "Backspace", ImGuiKey_Backspace }, { "Escape", ImGuiKey_Escape },
                { "Enter", ImGuiKey_Enter }, { "Space", ImGuiKey_Space }, { "Tab", ImGuiKey_Tab },
                { "Insert", ImGuiKey_Insert }, { "Home", ImGuiKey_Home }, { "End", ImGuiKey_End },
                { "PageUp", ImGuiKey_PageUp }, { "PageDown", ImGuiKey_PageDown }, { "Up", ImGuiKey_UpArrow },
                { "Down", ImGuiKey_DownArrow }, { "Left", ImGuiKey_LeftArrow }, { "Right", ImGuiKey_RightArrow },
                { "Comma", ImGuiKey_Comma }, { "Period", ImGuiKey_Period }, { "Slash", ImGuiKey_Slash },
            };

            for (const Named& entry : named)
            {
                if (key == entry.name) return entry.key;
            }

            return ImGuiKey_None;
        }
    }

    // ==================================================================
    // Icone e botoes
    // ==================================================================

    void VertexIcon(VxIcon icon, float size, std::uint32_t color)
    {
        if (size <= 0.0f)
        {
            Theme::IconText(icon, OrDefault(color, Theme::Silver));
            return;
        }

        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(size, size));
        Theme::DrawIcon(ImGui::GetWindowDrawList(), icon, at, size, OrDefault(color, Theme::Silver));
    }

    bool VertexButton(const char* label, VxButtonStyle style, VxIcon icon, bool enabled, float width)
    {
        const VxPalette& pal = Theme::Palette();
        ImVec4 base;
        ImVec4 hover;
        ImVec4 active;
        ImVec4 text = ImGui::GetStyleColorVec4(ImGuiCol_Text);

        auto v4 = [](const VxColor& c, float a = 1.0f) { return ImGui::ColorConvertU32ToFloat4(Theme::Color(c, a)); };

        switch (style)
        {
        case VxButtonStyle::Primary:
            base = v4(pal.accent.Mix(VxColor{ 0, 0, 0, 255 }, 0.12f));
            hover = v4(pal.accent);
            active = v4(pal.accent.Mix(VxColor{ 0, 0, 0, 255 }, 0.3f));
            text = pal.light ? ImVec4(1, 1, 1, 1) : v4(VxColor{ 4, 14, 22, 255 });
            break;
        case VxButtonStyle::Danger:
            base = v4(pal.error, 0.20f);
            hover = v4(pal.error, 0.45f);
            active = v4(pal.error, 0.65f);
            text = v4(pal.error.Mix(pal.text, 0.35f));
            break;
        case VxButtonStyle::Ghost:
            base = ImVec4(0, 0, 0, 0);
            hover = ImGui::GetStyleColorVec4(ImGuiCol_ButtonHovered);
            active = ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive);
            break;
        case VxButtonStyle::Secondary:
        default:
            base = ImGui::GetStyleColorVec4(ImGuiCol_Button);
            hover = ImGui::GetStyleColorVec4(ImGuiCol_ButtonHovered);
            active = ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive);
            break;
        }

        ImGui::PushStyleColor(ImGuiCol_Button, base);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, hover);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, active);
        ImGui::PushStyleColor(ImGuiCol_Text, text);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, style == VxButtonStyle::Secondary ? 1.0f : 0.0f);
        ImGui::BeginDisabled(!enabled);

        bool clicked = false;

        if (icon == VxIcon::None)
        {
            clicked = ImGui::Button(label, ImVec2(width, 0.0f));
        }
        else
        {
            // Icone + texto no mesmo botao.
            const char* end = std::strstr(label, "##");
            const std::string visible(label, end ? end : label + std::strlen(label));
            const float iconSize = ImGui::GetFontSize();
            const ImVec2 textSize = ImGui::CalcTextSize(visible.c_str());
            const ImGuiStyle& st = ImGui::GetStyle();
            const float gap = visible.empty() ? 0.0f : 6.0f;
            float w = width > 0.0f ? width : st.FramePadding.x * 2.0f + iconSize + gap + textSize.x;
            if (width < 0.0f) w = ImGui::GetContentRegionAvail().x;
            const ImVec2 at = ImGui::GetCursorScreenPos();
            const float h = ImGui::GetFrameHeight();
            clicked = ImGui::Button((std::string("##") + label).c_str(), ImVec2(w, h));
            ImDrawList* draw = ImGui::GetWindowDrawList();
            const float x = at.x + (width != 0.0f ? (w - iconSize - gap - textSize.x) * 0.5f : st.FramePadding.x);
            Theme::DrawIcon(draw, icon, ImVec2(x, at.y + (h - iconSize) * 0.5f), iconSize, ImGui::ColorConvertFloat4ToU32(text));
            draw->AddText(ImVec2(x + iconSize + gap, at.y + (h - textSize.y) * 0.5f), ImGui::ColorConvertFloat4ToU32(text), visible.c_str());
        }

        ImGui::EndDisabled();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(4);
        return clicked && enabled;
    }

    bool VertexIconButton(const char* id, VxIcon icon, const char* tooltip, bool active, bool enabled, std::uint32_t iconColor)
    {
        const float size = ImGui::GetFrameHeight();
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImGui::BeginDisabled(!enabled);
        const bool clicked = ImGui::InvisibleButton(id, ImVec2(size, size));
        const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
        const bool held = ImGui::IsItemActive();
        ImGui::EndDisabled();

        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec2 max(at.x + size, at.y + size);

        if (active)
        {
            draw->AddRectFilled(at, max, Theme::Color(Theme::Palette().selection, 0.35f), 4.0f);
            draw->AddRect(at, max, Theme::Accent, 4.0f, 0, 1.0f);
        }
        else if (held && enabled)
        {
            draw->AddRectFilled(at, max, ImGui::GetColorU32(ImGuiCol_ButtonActive), 4.0f);
        }
        else if (hovered && enabled)
        {
            draw->AddRectFilled(at, max, ImGui::GetColorU32(ImGuiCol_ButtonHovered), 4.0f);
        }

        // Foco do teclado (Tab): contorno ciano.
        if (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible)
        {
            draw->AddRect(ImVec2(at.x - 1, at.y - 1), ImVec2(max.x + 1, max.y + 1), Theme::Accent, 5.0f, 0, 1.5f);
        }

        const float iconSize = size * 0.62f;
        ImU32 color = OrDefault(iconColor, active ? Theme::AccentBright : Theme::Silver);
        if (!enabled) color = Theme::Color(Theme::Palette().textMuted, 0.6f);
        Theme::DrawIcon(draw, icon, ImVec2(at.x + (size - iconSize) * 0.5f, at.y + (size - iconSize) * 0.5f), iconSize, color);

        if (tooltip && *tooltip && hovered)
        {
            ImGui::SetTooltip("%s", tooltip);
        }

        return clicked && enabled;
    }

    bool VertexTab(const char* id, const VxTabItem* items, int count, int& selected, bool iconsOnly)
    {
        ImGui::PushID(id);
        bool changed = false;
        const float h = ImGui::GetFrameHeight();
        const ImVec2 start = ImGui::GetCursorScreenPos();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        float x = start.x;
        std::vector<std::pair<ImVec2, ImVec2>> rects;

        // Fundo unico (as abas ficam "dentro" de uma caixa).
        float total = 0.0f;
        for (int i = 0; i < count; ++i)
        {
            const float w = iconsOnly ? h : ImGui::CalcTextSize(items[i].label).x + ImGui::GetStyle().FramePadding.x * 2.0f +
                                             (items[i].icon != VxIcon::None ? ImGui::GetFontSize() + 6.0f : 0.0f);
            rects.emplace_back(ImVec2(x, start.y), ImVec2(x + w, start.y + h));
            x += w;
            total += w;
        }

        draw->AddRectFilled(start, ImVec2(start.x + total, start.y + h), ImGui::GetColorU32(ImGuiCol_FrameBg), 4.0f);
        draw->AddRect(start, ImVec2(start.x + total, start.y + h), ImGui::GetColorU32(ImGuiCol_Border), 4.0f);

        for (int i = 0; i < count; ++i)
        {
            ImGui::SetCursorScreenPos(rects[i].first);
            ImGui::PushID(i);

            if (ImGui::InvisibleButton("##aba", ImVec2(rects[i].second.x - rects[i].first.x, h)))
            {
                if (selected != i) changed = true;
                selected = i;
            }

            const bool hovered = ImGui::IsItemHovered();
            ImGui::PopID();

            if (selected == i)
            {
                draw->AddRectFilled(rects[i].first, rects[i].second, Theme::Color(Theme::Palette().selection, 0.55f), 4.0f);
            }
            else if (hovered)
            {
                draw->AddRectFilled(rects[i].first, rects[i].second, ImGui::GetColorU32(ImGuiCol_ButtonHovered), 4.0f);
            }

            const ImU32 color = selected == i ? Theme::TextColor : Theme::Silver;
            float cx = rects[i].first.x + ImGui::GetStyle().FramePadding.x;

            if (iconsOnly)
            {
                const float s = h * 0.6f;
                Theme::DrawIcon(draw, items[i].icon, ImVec2(rects[i].first.x + (h - s) * 0.5f, start.y + (h - s) * 0.5f), s, color);
            }
            else
            {
                if (items[i].icon != VxIcon::None)
                {
                    const float s = ImGui::GetFontSize();
                    Theme::DrawIcon(draw, items[i].icon, ImVec2(cx, start.y + (h - s) * 0.5f), s, color);
                    cx += s + 6.0f;
                }

                draw->AddText(ImVec2(cx, start.y + (h - ImGui::GetFontSize()) * 0.5f), color, items[i].label);
            }

            if (hovered && items[i].tooltip)
            {
                ImGui::SetTooltip("%s", items[i].tooltip);
            }
        }

        ImGui::SetCursorScreenPos(ImVec2(start.x + total, start.y));
        ImGui::Dummy(ImVec2(0.0f, h));
        ImGui::PopID();
        return changed;
    }

    // ==================================================================
    // Janela e paineis
    // ==================================================================

    VertexWindow::VertexWindow(const char* title, const char* id, VxIcon icon, bool* open, unsigned flags, std::uint32_t iconColor)
    {
        ImGuiWindowFlags imguiFlags = 0;
        if (flags & VxWindow_NoScroll) imguiFlags |= ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
        if (flags & VxWindow_NoDocking) imguiFlags |= ImGuiWindowFlags_NoDocking;
        if (flags & VxWindow_AutoResize) imguiFlags |= ImGuiWindowFlags_AlwaysAutoResize;
        if (flags & VxWindow_NoCollapse) imguiFlags |= ImGuiWindowFlags_NoCollapse;
        if (flags & VxWindow_MenuBar) imguiFlags |= ImGuiWindowFlags_MenuBar;

        if (flags & VxWindow_NoPadding)
        {
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
            pushedPadding = true;
        }

        const std::string name = std::string(Theme::IconGap()) + title + "###" + id;
        visible = ImGui::Begin(name.c_str(), open, imguiFlags);
        Theme::WindowIcon(icon, OrDefault(iconColor, Theme::Accent));

        if (pushedPadding)
        {
            ImGui::PopStyleVar();
            pushedPadding = false;
        }
    }

    VertexWindow::~VertexWindow()
    {
        ImGui::End();
    }

    std::string VertexPanel::WindowName() const
    {
        return std::string(Theme::IconGap()) + title + "###" + id;
    }

    bool VertexPanel::Begin()
    {
        ImGuiWindowFlags imguiFlags = 0;
        if (flags & VxWindow_NoScroll) imguiFlags |= ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
        if (flags & VxWindow_NoDocking) imguiFlags |= ImGuiWindowFlags_NoDocking;
        if (flags & VxWindow_MenuBar) imguiFlags |= ImGuiWindowFlags_MenuBar;
        if (flags & VxWindow_NoPadding) ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));

        // Painel novo (nunca aberto neste arranjo): entra como aba de outro em vez de flutuar.
        if (!dockWith.empty() && !ImGui::FindWindowByName(WindowName().c_str()))
        {
            const std::string target = std::string(Theme::IconGap()) + "###" + dockWith;

            for (ImGuiWindow* window : ImGui::GetCurrentContext()->Windows)
            {
                const char* hash = std::strstr(window->Name, "###");

                if (hash && dockWith == hash + 3 && window->DockId != 0)
                {
                    ImGui::SetNextWindowDockID(window->DockId, ImGuiCond_Always);
                    break;
                }
            }

            (void)target;
        }

        const bool visible = ImGui::Begin(WindowName().c_str(), closable ? openRef : nullptr, imguiFlags);
        Theme::WindowIcon(icon, OrDefault(iconColor, Theme::Accent));
        if (flags & VxWindow_NoPadding) ImGui::PopStyleVar();
        return visible;
    }

    void VertexPanel::End()
    {
        ImGui::End();
    }

    void VertexPanel::Draw()
    {
        if (!IsOpen())
        {
            return;
        }

        if (Begin())
        {
            DrawContent();
        }

        End();
    }

    VertexPanel* VertexPanelHost::Add(std::unique_ptr<VertexPanel> panel)
    {
        if (!panel || Find(panel->Id()))
        {
            return nullptr;
        }

        panels.push_back(std::move(panel));
        return panels.back().get();
    }

    VertexPanel* VertexPanelHost::Find(const std::string& id) const
    {
        for (const auto& panel : panels)
        {
            if (panel->Id() == id) return panel.get();
        }

        return nullptr;
    }

    void VertexPanelHost::DrawAll()
    {
        for (const auto& panel : panels)
        {
            panel->Draw();

            if (!focusRequest.empty() && panel->Id() == focusRequest)
            {
                ImGui::SetWindowFocus(panel->WindowName().c_str());
                focusRequest.clear();
            }
        }
    }

    void VertexPanelHost::Focus(const std::string& id)
    {
        if (VertexPanel* panel = Find(id))
        {
            panel->SetOpen(true);
            focusRequest = id;
        }
    }

    void VertexPanelHost::SetOpen(const std::string& id, bool open)
    {
        if (VertexPanel* panel = Find(id)) panel->SetOpen(open);
    }

    std::vector<std::pair<std::string, bool>> VertexPanelHost::OpenStates() const
    {
        std::vector<std::pair<std::string, bool>> states;
        // Paineis de ferramenta abrem com a ferramenta: nao entram nas preferencias.
        for (const auto& panel : panels) if (panel->showInWindowMenu) states.emplace_back(panel->Id(), panel->IsOpen());
        return states;
    }

    void VertexPanelHost::ApplyOpenStates(const std::vector<std::pair<std::string, bool>>& states)
    {
        for (const auto& state : states)
        {
            const VertexPanel* panel = Find(state.first);
            if (panel && panel->showInWindowMenu) SetOpen(state.first, state.second);
        }
    }

    // ==================================================================
    // Dockspace
    // ==================================================================

    void VertexDockspace::Draw(const VertexPanelHost& host, const VxDockLayout& defaults)
    {
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        const ImGuiID dockId = ImGui::GetID("VertexEditorDockSpace");

        if (hasPending)
        {
            // Arranjo salvo: o ImGui le o texto e reposiciona as janelas.
            hasPending = false;
            ImGui::LoadIniSettingsFromMemory(pendingLayout.c_str(), pendingLayout.size());
        }

        if (resetRequested || ImGui::DockBuilderGetNode(dockId) == nullptr)
        {
            resetRequested = false;

            auto dock = [&host](const std::vector<std::string>& ids, ImGuiID node)
            {
                for (const std::string& id : ids)
                {
                    if (const VertexPanel* panel = host.Find(id))
                    {
                        ImGui::DockBuilderDockWindow(panel->WindowName().c_str(), node);
                    }
                }
            };

            ImGui::DockBuilderRemoveNode(dockId);
            ImGui::DockBuilderAddNode(dockId, ImGuiDockNodeFlags_DockSpace);
            ImGui::DockBuilderSetNodeSize(dockId, viewport->WorkSize);

            //  Hierarquia | Viewport          | Inspetor
            //             |                   |---------
            //             |-------------------| Console
            //             | Conteudo          |
            // Regiao sem paineis nao e criada (o arranjo do celular so tem
            // centro + baixo, ou centro + direita).
            ImGuiID center = dockId;
            const bool hasLeft = !defaults.left.empty();
            const bool hasRight = !defaults.right.empty() || !defaults.rightBottom.empty();
            const ImGuiID left = hasLeft ? ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, defaults.leftRatio, nullptr, &center) : 0;
            const float rightRatio = hasLeft ? defaults.rightRatio / (1.0f - defaults.leftRatio) : defaults.rightRatio;
            const ImGuiID right = hasRight ? ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, rightRatio, nullptr, &center) : 0;
            ImGuiID rightTop = right;
            ImGuiID rightBottom = 0;

            if (right && !defaults.right.empty() && !defaults.rightBottom.empty())
            {
                rightBottom = ImGui::DockBuilderSplitNode(right, ImGuiDir_Down, defaults.rightBottomRatio, nullptr, &rightTop);
            }
            else if (right && defaults.right.empty())
            {
                rightBottom = right;
                rightTop = 0;
            }

            const ImGuiID bottom = !defaults.bottom.empty() ? ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, defaults.bottomRatio, nullptr, &center) : 0;

            dock(defaults.center, center);
            if (left) dock(defaults.left, left);
            if (rightTop) dock(defaults.right, rightTop);
            if (rightBottom) dock(defaults.rightBottom, rightBottom);
            if (bottom) dock(defaults.bottom, bottom);
            ImGui::DockBuilderFinish(dockId);
        }

        ImGui::DockSpaceOverViewport(dockId, viewport, ImGuiDockNodeFlags_None);
    }

    std::string VertexDockspace::CaptureLayout()
    {
        size_t size = 0;
        const char* text = ImGui::SaveIniSettingsToMemory(&size);
        return std::string(text, size);
    }

    void VertexDockspace::ApplyLayout(const std::string& content)
    {
        ImGui::LoadIniSettingsFromMemory(content.c_str(), content.size());
    }

    bool VertexDockspace::SaveNamed(VxLayoutStore& store, const std::string& name, std::string* error) const
    {
        return store.Save(name, CaptureLayout(), error);
    }

    bool VertexDockspace::LoadNamed(const VxLayoutStore& store, const std::string& name)
    {
        std::string content;

        if (!store.Load(name, content))
        {
            return false;
        }

        // Aplica no comeco do proximo frame (fora do meio das janelas).
        pendingLayout = content;
        hasPending = true;
        return true;
    }

    // ==================================================================
    // Barra de ferramentas
    // ==================================================================

    bool VertexToolbar::BeginMain(const char* id, float height)
    {
        ImGuiViewport* viewport = ImGui::GetMainViewport();
        const float h = height > 0.0f ? height : ImGui::GetFrameHeight() + 12.0f;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 6.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(3.0f, 4.0f));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGui::GetStyleColorVec4(ImGuiCol_MenuBarBg));
        const bool open = ImGui::BeginViewportSideBar(id, viewport, ImGuiDir_Up, h,
                                                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings);
        ImGui::PopStyleColor();

        if (open)
        {
            // Linha fina embaixo da barra.
            const ImVec2 min = ImGui::GetWindowPos();
            const ImVec2 size = ImGui::GetWindowSize();
            ImGui::GetWindowDrawList()->AddLine(ImVec2(min.x, min.y + size.y - 1.0f), ImVec2(min.x + size.x, min.y + size.y - 1.0f), Theme::Border);
        }

        return open;
    }

    void VertexToolbar::EndMain()
    {
        ImGui::End();
        ImGui::PopStyleVar(2);
    }

    void VertexToolbar::BeginInline(const char* id)
    {
        ImGui::PushID(id);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(3.0f, 4.0f));
        ImGui::AlignTextToFramePadding();
    }

    void VertexToolbar::EndInline()
    {
        ImGui::PopStyleVar();
        ImGui::PopID();
    }

    bool VertexToolbar::Button(const char* id, VxIcon icon, const char* tooltip, bool active, bool enabled, std::uint32_t color)
    {
        const bool clicked = VertexIconButton(id, icon, tooltip, active, enabled, color);
        ImGui::SameLine();
        return clicked;
    }

    bool VertexToolbar::Command(VxCommandRegistry& commands, const std::string& commandId, std::uint32_t color)
    {
        VxCommand* command = commands.Find(commandId);

        if (!command)
        {
            return false;
        }

        std::string tip = command->DisplayLabel();
        if (!command->shortcut.IsEmpty()) tip += "  (" + command->shortcut.ToString() + ")";
        const bool clicked = Button(("##cmd_" + commandId).c_str(), static_cast<VxIcon>(command->icon), tip.c_str(),
                                    command->IsChecked(), command->IsEnabled(), color);

        if (clicked)
        {
            commands.Execute(commandId);
        }

        return clicked;
    }

    void VertexToolbar::Separator()
    {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float h = ImGui::GetFrameHeight();
        ImGui::Dummy(ImVec2(9.0f, h));
        ImGui::GetWindowDrawList()->AddLine(ImVec2(at.x + 4.0f, at.y + 4.0f), ImVec2(at.x + 4.0f, at.y + h - 4.0f), Theme::Border, 1.0f);
        ImGui::SameLine();
    }

    void VertexToolbar::Spacing(float width)
    {
        ImGui::Dummy(ImVec2(width, ImGui::GetFrameHeight()));
        ImGui::SameLine();
    }

    bool VertexToolbar::DragValue(const char* id, float& value, float speed, float min, float max, const char* format, float width)
    {
        ImGui::SetNextItemWidth(width);
        const bool changed = ImGui::DragFloat(id, &value, speed, min, max, format, ImGuiSliderFlags_AlwaysClamp);
        ImGui::SameLine();
        return changed;
    }

    bool VertexToolbar::Combo(const char* id, int& selected, const char* const* items, int count, float width, VxIcon icon)
    {
        if (icon != VxIcon::None)
        {
            VertexIcon(icon, 0.0f, Theme::Muted);
            ImGui::SameLine(0.0f, 4.0f);
        }

        float w = width;

        if (w <= 0.0f)
        {
            for (int i = 0; i < count; ++i) w = std::max(w, ImGui::CalcTextSize(items[i]).x);
            w += ImGui::GetFrameHeight() + ImGui::GetStyle().FramePadding.x * 2.0f;
        }

        ImGui::SetNextItemWidth(w);
        const bool changed = ImGui::Combo(id, &selected, items, count);
        ImGui::SameLine();
        return changed;
    }

    void VertexToolbar::Label(const char* text, bool muted)
    {
        ImGui::AlignTextToFramePadding();
        if (muted) ImGui::TextDisabled("%s", text);
        else ImGui::TextUnformatted(text);
        ImGui::SameLine();
    }

    void VertexToolbar::AlignRight(float contentWidth)
    {
        const float target = ImGui::GetWindowContentRegionMax().x - contentWidth;

        if (target > ImGui::GetCursorPosX())
        {
            ImGui::SetCursorPosX(target);
        }
    }

    // ==================================================================
    // Menus e atalhos
    // ==================================================================

    bool VertexMenuBar::CommandItem(VxCommandRegistry& commands, const std::string& commandId)
    {
        VxCommand* command = commands.Find(commandId);

        if (!command)
        {
            return false;
        }

        const std::string label = command->DisplayLabel() + "###" + command->id;
        const std::string shortcut = command->shortcut.ToString();
        const bool clicked = VertexContextMenu::Item(label.c_str(), static_cast<VxIcon>(command->icon), shortcut.empty() ? nullptr : shortcut.c_str(),
                                                     command->IsEnabled(), command->IsChecked());

        if (clicked)
        {
            commands.Execute(commandId);
        }

        return clicked;
    }

    void VertexMenuBar::DrawMenus(VxCommandRegistry& commands, const std::vector<std::string>& order, const std::vector<Extra>& extras, bool compact)
    {
        // Compacto (tela estreita, celular): todos os menus dentro de um so.
        if (compact)
        {
            if (!ImGui::BeginMenu("Menu")) return;
            DrawMenus(commands, order, extras, false);
            ImGui::EndMenu();
            return;
        }

        std::vector<std::string> menus = order;

        for (const std::string& menu : commands.Menus())
        {
            if (std::find(menus.begin(), menus.end(), menu) == menus.end()) menus.push_back(menu);
        }

        for (const Extra& extra : extras)
        {
            if (std::find(menus.begin(), menus.end(), extra.menu) == menus.end()) menus.push_back(extra.menu);
        }

        for (const std::string& menu : menus)
        {
            bool enabled = true;

            for (const Extra& extra : extras)
            {
                if (extra.menu == menu && extra.enabled && !extra.enabled()) enabled = false;
            }

            if (!ImGui::BeginMenu(menu.c_str(), enabled))
            {
                continue;
            }

            bool any = false;

            for (const Extra& extra : extras)
            {
                if (extra.menu == menu && extra.before && extra.draw)
                {
                    extra.draw();
                    any = true;
                }
            }

            std::string group;
            bool first = true;

            for (const VxCommand* command : commands.InMenu(menu))
            {
                if ((!first && command->group != group) || (first && any))
                {
                    ImGui::Separator();
                }

                group = command->group;
                first = false;
                CommandItem(commands, command->id);
            }

            for (const Extra& extra : extras)
            {
                if (extra.menu == menu && !extra.before && extra.draw)
                {
                    if (!first || any) ImGui::Separator();
                    extra.draw();
                }
            }

            ImGui::EndMenu();
        }
    }

    void VertexMenuBar::ProcessShortcuts(VxCommandRegistry& commands, const std::function<bool(const VxCommand&)>& allowed)
    {
        const ImGuiIO& io = ImGui::GetIO();
        const bool typing = io.WantTextInput;
        const bool popup = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);

        // Copia os ids: rodar um comando pode mudar a lista.
        std::vector<std::string> fire;

        for (const VxCommand& command : commands.All())
        {
            if (command.shortcut.IsEmpty() || (typing && !command.allowInText) || popup)
            {
                continue;
            }

            const ImGuiKey key = KeyFromName(command.shortcut.key);

            if (key == ImGuiKey_None || !ImGui::IsKeyPressed(key, command.repeat))
            {
                continue;
            }

            if (io.KeyCtrl != command.shortcut.ctrl || io.KeyShift != command.shortcut.shift || io.KeyAlt != command.shortcut.alt)
            {
                continue;
            }

            if (allowed && !allowed(command))
            {
                continue;
            }

            fire.push_back(command.id);
        }

        for (const std::string& id : fire)
        {
            commands.Execute(id);
        }
    }

    bool VertexMenuBar::CaptureShortcut(VxShortcut& out)
    {
        const ImGuiIO& io = ImGui::GetIO();

        for (const std::string& name : VxShortcut::KnownKeys())
        {
            const ImGuiKey key = KeyFromName(name);

            if (key != ImGuiKey_None && ImGui::IsKeyPressed(key, false))
            {
                out.key = name;
                out.ctrl = io.KeyCtrl;
                out.shift = io.KeyShift;
                out.alt = io.KeyAlt;
                return true;
            }
        }

        return false;
    }

    // ==================================================================
    // Inspetor e propriedades
    // ==================================================================

    bool VertexInspector::BeginComponent(const char* title, VxIcon icon, unsigned flags, VxComponentAction* action)
    {
        if (action) *action = VxComponentAction::None;
        const bool open = Theme::SectionHeader(icon, title, (flags & VxComponent_DefaultOpen) ? ImGuiTreeNodeFlags_DefaultOpen : 0);

        if ((flags & (VxComponent_Removable | VxComponent_Resettable)) && action)
        {
            // Menu do componente: botao direito no cabecalho ou o "..." a direita.
            const ImVec2 max = ImGui::GetItemRectMax();
            const ImVec2 min = ImGui::GetItemRectMin();
            const std::string popupId = std::string("##menu_") + title;

            if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) ImGui::OpenPopup(popupId.c_str());

            const float s = max.y - min.y;
            const ImVec2 dots(max.x - s, min.y);
            const ImVec2 mouse = ImGui::GetIO().MousePos;
            const bool overDots = mouse.x >= dots.x && mouse.x <= max.x && mouse.y >= min.y && mouse.y <= max.y;
            ImDrawList* draw = ImGui::GetWindowDrawList();

            for (int i = -1; i <= 1; ++i)
            {
                draw->AddCircleFilled(ImVec2(dots.x + s * 0.5f + i * 4.0f, min.y + s * 0.5f), 1.6f, overDots ? Theme::AccentBright : Theme::Muted);
            }

            if (overDots && ImGui::IsMouseReleased(ImGuiMouseButton_Left) && ImGui::IsWindowHovered())
            {
                ImGui::OpenPopup(popupId.c_str());
            }

            if (ImGui::BeginPopup(popupId.c_str()))
            {
                if ((flags & VxComponent_Resettable) && VertexContextMenu::Item("Voltar ao padrão", VxIcon::Rotate)) *action = VxComponentAction::Reset;
                if ((flags & VxComponent_Removable) && VertexContextMenu::Item("Remover componente", VxIcon::Trash)) *action = VxComponentAction::Remove;
                ImGui::EndPopup();
            }
        }

        if (open)
        {
            ImGui::PushID(title);
            ImGui::Indent(4.0f);
        }

        return open;
    }

    void VertexInspector::EndComponent()
    {
        ImGui::Unindent(4.0f);
        ImGui::PopID();
        ImGui::Spacing();
    }

    void VertexInspector::Hint(const char* text)
    {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("%s", text);
        ImGui::PopTextWrapPos();
    }

    float VxValidate::Float(float value, float min, float max, float fallback)
    {
        if (!std::isfinite(value))
        {
            value = fallback;
        }

        if (min < max)
        {
            value = std::clamp(value, min, max);
        }

        return value;
    }

    int VxValidate::Int(int value, int min, int max)
    {
        return min < max ? std::clamp(value, min, max) : value;
    }

    std::string VxValidate::Name(const std::string& text, size_t maxLength)
    {
        std::string out;

        for (char c : text)
        {
            if (c != '\n' && c != '\r' && c != '\t') out += c;
        }

        while (!out.empty() && out.front() == ' ') out.erase(out.begin());
        while (!out.empty() && out.back() == ' ') out.pop_back();

        if (out.size() > maxLength)
        {
            // Nao corta no meio de uma letra acentuada (UTF-8).
            size_t cut = maxLength;
            while (cut > 0 && (static_cast<unsigned char>(out[cut]) & 0xC0) == 0x80) --cut;
            out.resize(cut);
        }

        return out;
    }

    void VertexProperty::SetUndoHooks(VxUndoHooks hooks)
    {
        undoHooks = std::move(hooks);
    }

    const VxUndoHooks& VertexProperty::GetUndoHooks()
    {
        return undoHooks;
    }

    bool VertexProperty::Begin(const char* id, float labelWidth)
    {
        const ImGuiTableFlags flags = ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_PadOuterX;

        if (!ImGui::BeginTable(id, 2, flags))
        {
            return false;
        }

        const float width = labelWidth > 0.0f ? labelWidth : std::max(90.0f, ImGui::GetContentRegionAvail().x * 0.36f);
        ImGui::TableSetupColumn("nome", ImGuiTableColumnFlags_WidthFixed, width);
        ImGui::TableSetupColumn("valor", ImGuiTableColumnFlags_WidthStretch);
        return true;
    }

    void VertexProperty::End()
    {
        ImGui::EndTable();
    }

    VxEdit VertexProperty::Float(const char* label, float& value, float speed, float min, float max, const char* format, const char* tooltip)
    {
        PropertyLabel(label, tooltip);
        const float before = value;
        bool changed = ImGui::DragFloat(HiddenId(label).c_str(), &value, speed, min, max, format, min < max ? ImGuiSliderFlags_AlwaysClamp : 0);
        value = VxValidate::Float(value, min, max, before);
        changed = changed && value != before;
        return TrackItem(label, changed);
    }

    VxEdit VertexProperty::Int(const char* label, int& value, float speed, int min, int max, const char* tooltip)
    {
        PropertyLabel(label, tooltip);
        const int before = value;
        bool changed = ImGui::DragInt(HiddenId(label).c_str(), &value, speed, min, max, "%d", min < max ? ImGuiSliderFlags_AlwaysClamp : 0);
        value = VxValidate::Int(value, min, max);
        changed = changed && value != before;
        return TrackItem(label, changed);
    }

    VxEdit VertexProperty::Slider(const char* label, float& value, float min, float max, const char* format, const char* tooltip)
    {
        PropertyLabel(label, tooltip);
        const float before = value;
        bool changed = ImGui::SliderFloat(HiddenId(label).c_str(), &value, min, max, format, ImGuiSliderFlags_AlwaysClamp);
        value = VxValidate::Float(value, min, max, before);
        return TrackItem(label, changed && value != before);
    }

    VxEdit VertexProperty::Vec3(const char* label, float value[3], float speed, const char* format, bool* lock, const char* tooltip)
    {
        PropertyLabel(label, tooltip);
        const float before[3] = { value[0], value[1], value[2] };
        float width = ImGui::GetContentRegionAvail().x;

        if (lock)
        {
            width -= ImGui::GetFrameHeight() + 4.0f;
        }

        ImGui::SetNextItemWidth(width);
        bool changed = Theme::DragVec3(HiddenId(label).c_str(), value, speed, 0.0f, 0.0f, format);

        for (int i = 0; i < 3; ++i)
        {
            value[i] = VxValidate::Float(value[i], 0.0f, 0.0f, before[i]);
        }

        // Proporcao travada (escala): mudar um eixo muda os tres juntos.
        if (lock && *lock && changed)
        {
            for (int i = 0; i < 3; ++i)
            {
                if (value[i] != before[i] && std::fabs(before[i]) > 1e-6f)
                {
                    const float ratio = value[i] / before[i];
                    for (int k = 0; k < 3; ++k) value[k] = before[k] * ratio;
                    break;
                }
            }
        }

        const VxEdit edit = TrackItem(label, changed);

        if (lock)
        {
            ImGui::SameLine(0.0f, 4.0f);
            if (VertexIconButton((std::string("##trava") + label).c_str(), VxIcon::Lock, *lock ? "Proporção travada" : "Travar proporção", *lock))
            {
                *lock = !*lock;
            }
        }

        return edit;
    }

    VxEdit VertexProperty::Color(const char* label, float rgb[3], const char* tooltip)
    {
        PropertyLabel(label, tooltip);
        const bool changed = ImGui::ColorEdit3(HiddenId(label).c_str(), rgb, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_DisplayRGB);
        return TrackItem(label, changed);
    }

    VxEdit VertexProperty::Bool(const char* label, bool& value, const char* tooltip)
    {
        PropertyLabel(label, tooltip);
        return InstantEdit(label, ImGui::Checkbox(HiddenId(label).c_str(), &value));
    }

    VxEdit VertexProperty::Enum(const char* label, int& value, const char* const* names, int count, const char* tooltip)
    {
        PropertyLabel(label, tooltip);
        int chosen = std::clamp(value, 0, std::max(count - 1, 0));
        const bool changed = ImGui::Combo(HiddenId(label).c_str(), &chosen, names, count) && chosen != value;
        if (changed) { if (undoHooks.begin) undoHooks.begin(label); value = chosen; if (undoHooks.commit) undoHooks.commit(); }
        VxEdit edit;
        edit.changed = edit.started = edit.finished = changed;
        return edit;
    }

    VxEdit VertexProperty::Text(const char* label, char* buffer, size_t size, const char* tooltip)
    {
        PropertyLabel(label, tooltip);
        const bool changed = ImGui::InputText(HiddenId(label).c_str(), buffer, size);
        return TrackItem(label, changed);
    }

    VxEdit VertexProperty::Asset(const char* label, std::string& path, const std::function<bool(const std::string&)>& accept,
                                 VxIcon icon, const char* emptyText, const char* tooltip)
    {
        PropertyLabel(label, tooltip);
        VxEdit edit;
        const float h = ImGui::GetFrameHeight();
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float width = ImGui::GetContentRegionAvail().x - (path.empty() ? 0.0f : h + 4.0f);
        ImGui::InvisibleButton(HiddenId(label).c_str(), ImVec2(std::max(width, h), h));
        const bool hovered = ImGui::IsItemHovered();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(at, ImVec2(at.x + width, at.y + h), ImGui::GetColorU32(hovered ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg), 3.0f);
        draw->AddRect(at, ImVec2(at.x + width, at.y + h), Theme::Border, 3.0f);
        const float s = ImGui::GetFontSize();
        Theme::DrawIcon(draw, icon, ImVec2(at.x + 6.0f, at.y + (h - s) * 0.5f), s, path.empty() ? Theme::Muted : Theme::Accent);
        const size_t slash = path.find_last_of("/\\");
        const std::string shown = path.empty() ? std::string(emptyText) : (slash == std::string::npos ? path : path.substr(slash + 1));
        draw->PushClipRect(at, ImVec2(at.x + width - 4.0f, at.y + h), true);
        draw->AddText(ImVec2(at.x + s + 12.0f, at.y + (h - s) * 0.5f), path.empty() ? Theme::Muted : Theme::TextColor, shown.c_str());
        draw->PopClipRect();

        if (hovered && !path.empty()) ImGui::SetTooltip("%s\n(arraste outro arquivo para trocar)", path.c_str());

        if (ImGui::BeginDragDropTarget())
        {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("VTX_ASSET"))
            {
                const std::string dropped(static_cast<const char*>(payload->Data));

                if (!accept || accept(dropped))
                {
                    if (undoHooks.begin) undoHooks.begin(label);
                    path = dropped;
                    if (undoHooks.commit) undoHooks.commit();
                    edit.changed = edit.started = edit.finished = true;
                }
            }

            ImGui::EndDragDropTarget();
        }

        if (!path.empty())
        {
            ImGui::SameLine(0.0f, 4.0f);

            if (VertexIconButton((std::string("##limpar") + label).c_str(), VxIcon::Error, "Tirar"))
            {
                if (undoHooks.begin) undoHooks.begin(label);
                path.clear();
                if (undoHooks.commit) undoHooks.commit();
                edit.changed = edit.started = edit.finished = true;
            }
        }

        return edit;
    }

    VxEdit VertexProperty::Texture(const char* label, std::string& path, std::uintptr_t texture,
                                   const std::function<bool(const std::string&)>& accept, const char* emptyText, const char* tooltip)
    {
        PropertyLabel(label, tooltip);
        VxEdit edit;
        const float rowHeight = std::max(ImGui::GetFrameHeight() * 1.7f, 36.0f);
        const float clearSize = ImGui::GetFrameHeight();
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float width = std::max(ImGui::GetContentRegionAvail().x - (path.empty() ? 0.0f : clearSize + 4.0f), rowHeight);
        ImGui::InvisibleButton(HiddenId(label).c_str(), ImVec2(width, rowHeight));
        const bool hovered = ImGui::IsItemHovered();
        const bool dropping = ImGui::GetDragDropPayload() && ImGui::GetDragDropPayload()->IsDataType("VTX_ASSET") && hovered;
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec2 max(at.x + width, at.y + rowHeight);
        draw->AddRectFilled(at, max, ImGui::GetColorU32(hovered ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg), 4.0f);
        draw->AddRect(at, max, dropping ? Theme::Accent : Theme::Border, 4.0f, 0, dropping ? 2.0f : 1.0f);

        // Miniatura (quadrado a esquerda) ou o icone de imagem.
        const float pad = 3.0f;
        const ImVec2 thumbMin(at.x + pad, at.y + pad);
        const ImVec2 thumbMax(at.x + rowHeight - pad, at.y + rowHeight - pad);
        draw->AddRectFilled(thumbMin, thumbMax, Theme::Color(Theme::Palette().background), 3.0f);

        if (texture)
        {
            draw->AddImageRounded(static_cast<ImTextureID>(texture), thumbMin, thumbMax, ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f), IM_COL32_WHITE, 3.0f);
        }
        else
        {
            const float s = (thumbMax.x - thumbMin.x) * 0.55f;
            Theme::DrawIcon(draw, VxIcon::Image, ImVec2(thumbMin.x + (thumbMax.x - thumbMin.x - s) * 0.5f, thumbMin.y + (thumbMax.y - thumbMin.y - s) * 0.5f),
                            s, Theme::Muted);
        }

        const size_t slash = path.find_last_of("/\\");
        const std::string shown = path.empty() ? std::string(emptyText) : (slash == std::string::npos ? path : path.substr(slash + 1));
        const float textX = thumbMax.x + 8.0f;
        const float lineH = ImGui::GetTextLineHeight();
        draw->PushClipRect(at, ImVec2(max.x - 4.0f, max.y), true);

        if (path.empty())
        {
            draw->AddText(ImVec2(textX, at.y + (rowHeight - lineH) * 0.5f), Theme::Muted, shown.c_str());
        }
        else
        {
            const std::string folder = slash == std::string::npos ? std::string() : path.substr(0, slash);
            draw->AddText(ImVec2(textX, at.y + rowHeight * 0.5f - lineH), Theme::TextColor, shown.c_str());
            draw->AddText(ImVec2(textX, at.y + rowHeight * 0.5f), Theme::Muted, folder.c_str());
        }

        draw->PopClipRect();

        if (hovered && !path.empty() && !dropping) ImGui::SetTooltip("%s\n(arraste outra imagem para trocar)", path.c_str());

        if (ImGui::BeginDragDropTarget())
        {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("VTX_ASSET"))
            {
                const std::string dropped(static_cast<const char*>(payload->Data));

                if (!accept || accept(dropped))
                {
                    if (undoHooks.begin) undoHooks.begin(label);
                    path = dropped;
                    if (undoHooks.commit) undoHooks.commit();
                    edit.changed = edit.started = edit.finished = true;
                }
            }

            ImGui::EndDragDropTarget();
        }

        if (!path.empty())
        {
            ImGui::SameLine(0.0f, 4.0f);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (rowHeight - clearSize) * 0.5f);

            if (VertexIconButton((std::string("##limpar") + label).c_str(), VxIcon::Error, "Tirar a textura"))
            {
                if (undoHooks.begin) undoHooks.begin(label);
                path.clear();
                if (undoHooks.commit) undoHooks.commit();
                edit.changed = edit.started = edit.finished = true;
            }
        }

        return edit;
    }

    // ==================================================================
    // Imagem interativa e arrumacao
    // ==================================================================

    VxImageInput VertexImageView(const char* id, std::uintptr_t texture, float width, float height, float rounding)
    {
        VxImageInput input;
        width = std::max(width, 8.0f);
        height = std::max(height, 8.0f);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const ImVec2 max(at.x + width, at.y + height);
        ImGui::InvisibleButton(id, ImVec2(width, height),
                               ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(at, max, Theme::Color(Theme::Palette().background), rounding);

        if (texture)
        {
            draw->AddImageRounded(static_cast<ImTextureID>(texture), at, max, ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f), IM_COL32_WHITE, rounding);
        }

        draw->AddRect(at, max, Theme::Border, rounding);

        input.hovered = ImGui::IsItemHovered();
        input.x = at.x;
        input.y = at.y;
        const ImGuiIO& io = ImGui::GetIO();
        input.mouseX = io.MousePos.x - at.x;
        input.mouseY = io.MousePos.y - at.y;
        input.pressed = ImGui::IsItemActivated() && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
        input.released = ImGui::IsItemDeactivated() && ImGui::IsMouseReleased(ImGuiMouseButton_Left);
        input.shift = io.KeyShift;
        input.ctrl = io.KeyCtrl;

        if (ImGui::IsItemActive())
        {
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left))
            {
                input.dragging = true;
            }
            else if (ImGui::IsMouseDown(ImGuiMouseButton_Middle) || ImGui::IsMouseDown(ImGuiMouseButton_Right))
            {
                input.panning = true;
            }

            input.dragX = io.MouseDelta.x;
            input.dragY = io.MouseDelta.y;
        }

        if (input.hovered)
        {
            input.wheel = io.MouseWheel;
            input.doubleClicked = ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);

            if (input.wheel != 0.0f)
            {
                ImGui::SetKeyOwner(ImGuiKey_MouseWheelY, ImGui::GetItemID());   // nao rola o painel junto
            }
        }

        if (ImGui::BeginDragDropTarget())
        {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("VTX_ASSET"))
            {
                input.dropped = static_cast<const char*>(payload->Data);
            }

            ImGui::EndDragDropTarget();
        }

        return input;
    }

    void VertexCanvas::Rect(float x0, float y0, float x1, float y1, std::uint32_t color, float thickness)
    {
        ImGui::GetWindowDrawList()->AddRect(ImVec2(x0, y0), ImVec2(x1, y1), color, 0.0f, 0, thickness);
    }

    void VertexCanvas::FilledRect(float x0, float y0, float x1, float y1, std::uint32_t color, float rounding)
    {
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), color, rounding);
    }

    void VertexCanvas::Line(float x0, float y0, float x1, float y1, std::uint32_t color, float thickness)
    {
        ImGui::GetWindowDrawList()->AddLine(ImVec2(x0, y0), ImVec2(x1, y1), color, thickness);
    }

    void VertexCanvas::Text(float x, float y, std::uint32_t color, const char* text)
    {
        ImGui::GetWindowDrawList()->AddText(ImVec2(x, y), color, text);
    }

    void VertexCanvas::PushClip(float x0, float y0, float x1, float y1)
    {
        ImGui::GetWindowDrawList()->PushClipRect(ImVec2(x0, y0), ImVec2(x1, y1), true);
    }

    void VertexCanvas::PopClip()
    {
        ImGui::GetWindowDrawList()->PopClipRect();
    }

    void VertexCanvas::Reserve(float width, float height, float& outX, float& outY)
    {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(std::max(width, 1.0f), std::max(height, 1.0f)));
        outX = at.x;
        outY = at.y;
    }

    bool VertexCanvas::LastHovered()
    {
        return ImGui::IsItemHovered();
    }

    void VertexCanvas::MousePosition(float& x, float& y)
    {
        x = ImGui::GetIO().MousePos.x;
        y = ImGui::GetIO().MousePos.y;
    }

    void VertexCanvas::SetCursor(int kind)
    {
        ImGui::SetMouseCursor(kind == 1 ? ImGuiMouseCursor_ResizeAll : kind == 2 ? ImGuiMouseCursor_ResizeNWSE : ImGuiMouseCursor_Arrow);
    }

    bool VertexCard::Begin(const char* id, float anchorX, float anchorY, float width, float pivotX, float pivotY)
    {
        ImGui::SetNextWindowPos(ImVec2(anchorX, anchorY), ImGuiCond_Always, ImVec2(pivotX, pivotY));
        ImGui::SetNextWindowSize(ImVec2(width, 0.0f), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 12.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, Theme::Color(Theme::Palette().panel, 0.97f));
        ImGui::PushStyleColor(ImGuiCol_Border, Theme::Accent);
        const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                                       ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
        const bool open = ImGui::Begin(id, nullptr, flags);

        if (open)
        {
            // Faixa de destaque em cima.
            const ImVec2 at = ImGui::GetWindowPos();
            ImGui::GetWindowDrawList()->AddRectFilled(at, ImVec2(at.x + ImGui::GetWindowWidth(), at.y + 3.0f), Theme::Accent, 8.0f,
                                                      ImDrawFlags_RoundCornersTop);
        }

        return open;
    }

    void VertexCard::End()
    {
        ImGui::End();
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(3);
    }

    void VertexLayout::SameLine(float spacing) { ImGui::SameLine(0.0f, spacing); }
    float VertexLayout::AvailableWidth() { return ImGui::GetContentRegionAvail().x; }
    float VertexLayout::AvailableHeight() { return ImGui::GetContentRegionAvail().y; }
    float VertexLayout::LineHeight() { return ImGui::GetFrameHeight(); }
    float VertexLayout::FramebufferScale() { return std::max(1.0f, ImGui::GetIO().DisplayFramebufferScale.x); }

    void VertexLayout::Text(const char* text, bool muted)
    {
        if (muted) ImGui::TextDisabled("%s", text);
        else ImGui::TextUnformatted(text);
    }

    void VertexLayout::TextColored(const char* text, std::uint32_t color)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, static_cast<ImU32>(color));
        ImGui::TextUnformatted(text);
        ImGui::PopStyleColor();
    }

    void VertexLayout::TextWrapped(const char* text, bool muted)
    {
        if (muted) ImGui::PushStyleColor(ImGuiCol_Text, Theme::Muted);
        ImGui::TextWrapped("%s", text);
        if (muted) ImGui::PopStyleColor();
    }

    void VertexLayout::Title(const char* text, VxIcon icon)
    {
        ImGui::AlignTextToFramePadding();

        if (icon != VxIcon::None)
        {
            VertexIcon(icon, 0.0f, Theme::Accent);
            ImGui::SameLine(0.0f, 6.0f);
        }

        ImFont* bold = Theme::Bold();
        if (bold) ImGui::PushFont(bold, 0.0f);
        ImGui::TextUnformatted(text);
        if (bold) ImGui::PopFont();
    }

    void VertexLayout::Spacing(float height) { ImGui::Dummy(ImVec2(0.0f, height)); }
    void VertexLayout::NewLine() { ImGui::NewLine(); }
    void VertexLayout::Separator() { ImGui::Separator(); }

    bool VertexLayout::Selectable(const char* label, VxIcon icon, bool selected, std::uint32_t iconColor)
    {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float s = ImGui::GetFontSize();
        const std::string text = icon == VxIcon::None ? std::string(label) : std::string("      ") + label;
        const bool clicked = ImGui::Selectable(text.c_str(), selected);

        if (icon != VxIcon::None)
        {
            Theme::DrawIcon(ImGui::GetWindowDrawList(), icon, ImVec2(at.x + 2.0f, at.y + (ImGui::GetTextLineHeight() - s) * 0.5f), s,
                            OrDefault(iconColor, Theme::Accent));
        }

        return clicked;
    }

    bool VertexLayout::BeginChild(const char* id, float height, bool border, float width)
    {
        return ImGui::BeginChild(id, ImVec2(width, height), border ? ImGuiChildFlags_Borders : ImGuiChildFlags_None);
    }

    void VertexLayout::EndChild() { ImGui::EndChild(); }
    void VertexLayout::PushId(const char* id) { ImGui::PushID(id); }
    void VertexLayout::PopId() { ImGui::PopID(); }

    void VertexLayout::Tooltip(const char* text)
    {
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ImGui::SetTooltip("%s", text);
    }

    bool VertexLayout::ItemDoubleClicked()
    {
        return ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
    }

    bool VertexLayout::WindowFocused()
    {
        return ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
    }

    void VertexLayout::SetCursorX(float x) { ImGui::SetCursorPosX(x); }

    void VertexLayout::Dot(std::uint32_t color, float radius)
    {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float h = ImGui::GetFrameHeight();
        ImGui::Dummy(ImVec2(radius * 2.0f + 2.0f, h));
        ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(at.x + radius + 1.0f, at.y + h * 0.5f), radius, static_cast<ImU32>(color), 16);
    }

    void VertexProperty::ReadOnly(const char* label, const char* text)
    {
        PropertyLabel(label, nullptr);
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%s", text);
    }

    // ==================================================================
    // Avisos
    // ==================================================================

    VxNotificationQueue& VertexNotification::Queue()
    {
        return notifications;
    }

    void VertexNotification::Push(const std::string& text, VxNotifyKind kind, float seconds)
    {
        notifications.Push(text, kind, seconds);
    }

    void VertexNotification::Draw(float deltaTime)
    {
        notifications.Update(deltaTime);
        const auto& items = notifications.Items();

        if (items.empty())
        {
            return;
        }

        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        const float margin = 14.0f;
        float y = viewport->WorkPos.y + viewport->WorkSize.y - margin;
        ImDrawList* draw = ImGui::GetForegroundDrawList();
        const VxPalette& pal = Theme::Palette();

        for (auto it = items.rbegin(); it != items.rend(); ++it)
        {
            const VxNotification& item = *it;
            const float alpha = item.Opacity();
            std::string text = item.text;
            if (item.count > 1) text += "  (x" + std::to_string(item.count) + ")";

            const float iconSize = ImGui::GetFontSize();
            const ImVec2 textSize = ImGui::CalcTextSize(text.c_str(), nullptr, false, 360.0f);
            const float w = textSize.x + iconSize + 36.0f;
            const float h = std::max(textSize.y, iconSize) + 18.0f;
            const ImVec2 max(viewport->WorkPos.x + viewport->WorkSize.x - margin, y);
            const ImVec2 min(max.x - w, y - h);

            const VxColor& tone = item.kind == VxNotifyKind::Error ? pal.error
                                : item.kind == VxNotifyKind::Warning ? pal.warning
                                : item.kind == VxNotifyKind::Success ? pal.success : pal.accent;
            const VxIcon icon = item.kind == VxNotifyKind::Error ? VxIcon::Error
                              : item.kind == VxNotifyKind::Warning ? VxIcon::Warning
                              : item.kind == VxNotifyKind::Success ? VxIcon::Check : VxIcon::Info;

            draw->AddRectFilled(ImVec2(min.x + 2, min.y + 3), ImVec2(max.x + 2, max.y + 3), IM_COL32(0, 0, 0, static_cast<int>(90 * alpha)), 6.0f);
            draw->AddRectFilled(min, max, Theme::Color(pal.panelAlt, alpha), 6.0f);
            draw->AddRect(min, max, Theme::Color(pal.border, alpha), 6.0f);
            draw->AddRectFilled(min, ImVec2(min.x + 3.0f, max.y), Theme::Color(tone, alpha), 6.0f, ImDrawFlags_RoundCornersLeft);
            Theme::DrawIcon(draw, icon, ImVec2(min.x + 12.0f, min.y + (h - iconSize) * 0.5f), iconSize, Theme::Color(tone, alpha));
            draw->AddText(nullptr, 0.0f, ImVec2(min.x + iconSize + 22.0f, min.y + (h - textSize.y) * 0.5f),
                          Theme::Color(pal.text, alpha), text.c_str(), nullptr, 360.0f);
            y = min.y - 8.0f;
        }
    }

    // ==================================================================
    // Modais
    // ==================================================================

    void VertexModal::Open(const char* id)
    {
        ImGui::OpenPopup(id);
    }

    bool VertexModal::Begin(const char* id, const char* title, float width)
    {
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(width, 0.0f), ImGuiCond_Appearing);
        const std::string name = std::string(title) + "###" + id;

        // O id do popup precisa ser o mesmo do Open (sem o titulo).
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 14.0f));
        const bool open = ImGui::BeginPopupModal(id, nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar);
        ImGui::PopStyleVar();

        if (open)
        {
            if (Theme::Bold()) ImGui::PushFont(Theme::Bold(), 0.0f);
            ImGui::TextUnformatted(title);
            if (Theme::Bold()) ImGui::PopFont();
            ImGui::Separator();
            ImGui::Spacing();
        }

        (void)name;
        return open;
    }

    void VertexModal::End()
    {
        ImGui::EndPopup();
    }

    void VertexModal::Close()
    {
        ImGui::CloseCurrentPopup();
    }

    VxModalResult VertexModal::Confirm(const char* id, const char* title, const char* message, const char* okLabel,
                                       const char* cancelLabel, bool danger)
    {
        VxModalResult result = VxModalResult::None;

        if (Begin(id, title))
        {
            ImGui::PushTextWrapPos(380.0f);
            ImGui::TextUnformatted(message);
            ImGui::PopTextWrapPos();
            ImGui::Spacing();
            ImGui::Spacing();

            if (VertexButton(okLabel, danger ? VxButtonStyle::Danger : VxButtonStyle::Primary, VxIcon::None, true, 120.0f) ||
                ImGui::IsKeyPressed(ImGuiKey_Enter, false))
            {
                result = VxModalResult::Ok;
                Close();
            }

            ImGui::SameLine();

            if (VertexButton(cancelLabel, VxButtonStyle::Secondary, VxIcon::None, true, 120.0f) || ImGui::IsKeyPressed(ImGuiKey_Escape, false))
            {
                result = VxModalResult::Cancel;
                Close();
            }

            End();
        }

        return result;
    }

    // ==================================================================
    // Menu de contexto
    // ==================================================================

    bool VertexContextMenu::BeginItem(const char* id)
    {
        return ImGui::BeginPopupContextItem(id);
    }

    bool VertexContextMenu::BeginWindow(const char* id, bool overItems)
    {
        return ImGui::BeginPopupContextWindow(id, ImGuiPopupFlags_MouseButtonRight | (overItems ? 0 : ImGuiPopupFlags_NoOpenOverItems));
    }

    bool VertexContextMenu::BeginPopup(const char* id)
    {
        return ImGui::BeginPopup(id);
    }

    void VertexContextMenu::OpenPopup(const char* id)
    {
        ImGui::OpenPopup(id);
    }

    bool VertexContextMenu::Item(const char* label, VxIcon icon, const char* shortcut, bool enabled, bool checked)
    {
        // Espaco do icone a esquerda (todos os itens alinhados).
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float s = ImGui::GetFontSize();
        const std::string text = std::string(Theme::IconGap()) + label;
        const bool clicked = ImGui::MenuItem(text.c_str(), shortcut, checked, enabled);

        if (icon != VxIcon::None)
        {
            Theme::DrawIcon(ImGui::GetWindowDrawList(), icon, ImVec2(at.x, at.y + (ImGui::GetItemRectSize().y - s) * 0.5f), s,
                            enabled ? Theme::Silver : Theme::Muted);
        }

        return clicked;
    }

    bool VertexContextMenu::BeginSubmenu(const char* label, VxIcon icon, bool enabled)
    {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float s = ImGui::GetFontSize();
        const std::string text = std::string(Theme::IconGap()) + label;
        const bool open = ImGui::BeginMenu(text.c_str(), enabled);

        if (icon != VxIcon::None)
        {
            Theme::DrawIcon(ImGui::GetWindowDrawList(), icon, ImVec2(at.x, at.y + (ImGui::GetItemRectSize().y - s) * 0.5f), s, Theme::Silver);
        }

        return open;
    }

    void VertexContextMenu::EndSubmenu()
    {
        ImGui::EndMenu();
    }

    void VertexContextMenu::Separator()
    {
        ImGui::Separator();
    }

    void VertexContextMenu::End()
    {
        ImGui::EndPopup();
    }

    // ==================================================================
    // Tipos de asset
    // ==================================================================

    VxAssetType VertexAssetBrowser::Classify(const std::string& path, bool isFolder)
    {
        if (isFolder)
        {
            return VxAssetType::Folder;
        }

        const size_t dot = path.find_last_of('.');
        std::string ext = dot == std::string::npos ? std::string() : path.substr(dot);
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

        if (ext == ".obj" || ext == ".gltf" || ext == ".glb") return VxAssetType::Model;
        if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp" || ext == ".tga" || ext == ".gif" || ext == ".qoi") return VxAssetType::Texture;
        if (ext == ".vscene") return VxAssetType::Scene;
        if (ext == ".lua") return VxAssetType::Script;
        if (ext == ".wav" || ext == ".mp3" || ext == ".ogg" || ext == ".flac") return VxAssetType::Sound;
        if (ext == ".vprefab") return VxAssetType::Prefab;
        if (ext == ".ttf" || ext == ".otf") return VxAssetType::Font;
        if (ext == ".vmat") return VxAssetType::Material;
        if (ext == ".vui") return VxAssetType::UIScreen;
        if (ext == ".vgraph") return VxAssetType::VisualScript;
        return VxAssetType::Other;
    }

    const char* VertexAssetBrowser::TypeName(VxAssetType type)
    {
        switch (type)
        {
        case VxAssetType::Folder: return "Pasta";
        case VxAssetType::Model: return "Modelo 3D";
        case VxAssetType::Texture: return "Textura";
        case VxAssetType::Scene: return "Cena";
        case VxAssetType::Script: return "Script Lua";
        case VxAssetType::Sound: return "Som";
        case VxAssetType::Prefab: return "Prefab";
        case VxAssetType::Font: return "Fonte";
        case VxAssetType::Material: return "Material";
        case VxAssetType::UIScreen: return "Tela de UI";
        case VxAssetType::VisualScript: return "Script visual";
        case VxAssetType::Other: return "Arquivo";
        }

        return "Arquivo";
    }

    VxIcon VertexAssetBrowser::TypeIcon(VxAssetType type)
    {
        switch (type)
        {
        case VxAssetType::Folder: return VxIcon::Folder;
        case VxAssetType::Model: return VxIcon::Model;
        case VxAssetType::Texture: return VxIcon::Image;
        case VxAssetType::Scene: return VxIcon::Scene;
        case VxAssetType::Script: return VxIcon::Script;
        case VxAssetType::Sound: return VxIcon::Sound;
        case VxAssetType::Prefab: return VxIcon::Prefab;
        case VxAssetType::Font: return VxIcon::Font;
        case VxAssetType::Material: return VxIcon::Material;
        case VxAssetType::UIScreen: return VxIcon::Layout;
        case VxAssetType::VisualScript: return VxIcon::Link;
        case VxAssetType::Other: return VxIcon::File;
        }

        return VxIcon::File;
    }

    namespace
    {
        // Filtro -> tipo (0 = todos).
        const VxAssetType FilterTypes[] = { VxAssetType::Other, VxAssetType::Model, VxAssetType::Texture, VxAssetType::Material,
                                            VxAssetType::Scene, VxAssetType::Script, VxAssetType::Sound, VxAssetType::Prefab,
                                            VxAssetType::UIScreen };
        const char* const FilterNames[] = { "Todos", "Modelos 3D", "Texturas", "Materiais", "Cenas", "Scripts", "Sons", "Prefabs", "Telas de UI" };
    }

    int VertexAssetBrowser::FilterCount()
    {
        return static_cast<int>(sizeof(FilterNames) / sizeof(FilterNames[0]));
    }

    const char* VertexAssetBrowser::FilterName(int filter)
    {
        return FilterNames[std::clamp(filter, 0, FilterCount() - 1)];
    }

    bool VertexAssetBrowser::PassesFilter(VxAssetType type, int filter)
    {
        if (filter <= 0 || filter >= FilterCount())
        {
            return true;
        }

        // Pastas sempre aparecem (para navegar). "Scripts" mostra tambem os visuais.
        if (FilterTypes[filter] == VxAssetType::Script && type == VxAssetType::VisualScript) return true;
        return type == VxAssetType::Folder || type == FilterTypes[filter];
    }
}
