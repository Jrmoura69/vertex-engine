#include "Framework/VxTimelineCanvas.h"
#include "EditorTheme.h"
#include <imgui.h>
#include <imgui_internal.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace VertexEditor
{
    namespace
    {
        constexpr float RulerHeight = 24.0f;
        constexpr float RowHeight = 26.0f;
        constexpr float KeyRadius = 6.0f;

        ImU32 Fade(ImU32 color, float alpha)
        {
            ImVec4 c = ImGui::ColorConvertU32ToFloat4(color);
            c.w *= alpha;
            return ImGui::ColorConvertFloat4ToU32(c);
        }

        // Passo da regua que fica legivel no zoom atual.
        float RulerStep(float pixelsPerSecond)
        {
            const float steps[] = { 0.05f, 0.1f, 0.25f, 0.5f, 1.0f, 2.0f, 5.0f, 10.0f, 30.0f, 60.0f };
            for (float s : steps) if (s * pixelsPerSecond >= 60.0f) return s;
            return 120.0f;
        }
    }

    void VertexTimelineCanvas::Fit(State& state, float length, float width, float labelWidth)
    {
        const float area = std::max(width - labelWidth - 24.0f, 50.0f);
        state.pixelsPerSecond = std::clamp(area / std::max(length, 0.1f), 10.0f, 2000.0f);
        state.scroll = 0.0f;
    }

    VxTimelineCanvasResult VertexTimelineCanvas::Draw(const char* id, float width, float height, State& state,
                                                      const std::vector<VxTimelineRowView>& rows, float length, float labelWidth)
    {
        VxTimelineCanvasResult result;
        width = std::max(width, labelWidth + 80.0f);
        height = std::max(height, RulerHeight + RowHeight);

        const ImVec2 origin = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton(id, ImVec2(width, height), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
        const bool hovered = ImGui::IsItemHovered();
        const ImGuiID itemId = ImGui::GetItemID();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImGuiIO& io = ImGui::GetIO();

        const float laneX = origin.x + labelWidth;
        auto toX = [&](float t) { return laneX + (t - state.scroll) * state.pixelsPerSecond; };
        auto toTime = [&](float x) { return state.scroll + (x - laneX) / state.pixelsPerSecond; };

        // Fundo
        draw->AddRectFilled(origin, ImVec2(origin.x + width, origin.y + height), IM_COL32(16, 21, 28, 255));
        draw->AddRectFilled(origin, ImVec2(laneX, origin.y + height), Theme::Panel);
        draw->PushClipRect(origin, ImVec2(origin.x + width, origin.y + height), true);

        // Regua
        const ImU32 textColor = Theme::TextColor;
        const ImU32 muted = Theme::Muted;
        const ImU32 grid = Fade(muted, 0.18f);
        draw->AddRectFilled(ImVec2(laneX, origin.y), ImVec2(origin.x + width, origin.y + RulerHeight), Theme::Panel);
        const float step = RulerStep(state.pixelsPerSecond);
        const float firstTick = std::floor(state.scroll / step) * step;

        draw->PushClipRect(ImVec2(laneX, origin.y), ImVec2(origin.x + width, origin.y + height), true);
        for (float t = firstTick; toX(t) < origin.x + width; t += step)
        {
            const float x = toX(t);
            if (x < laneX - 1.0f) continue;
            char label[32];
            std::snprintf(label, sizeof(label), step < 1.0f ? "%.2fs" : "%.0fs", t + 0.00001f);
            draw->AddLine(ImVec2(x, origin.y + RulerHeight - 7.0f), ImVec2(x, origin.y + RulerHeight), muted);
            draw->AddText(ImVec2(x + 3.0f, origin.y + 4.0f), muted, label);
            draw->AddLine(ImVec2(x, origin.y + RulerHeight), ImVec2(x, origin.y + height), grid);
        }

        // Fim da linha do tempo (area depois escurecida)
        const float endX = toX(length);
        if (endX < origin.x + width)
            draw->AddRectFilled(ImVec2(std::max(endX, laneX), origin.y + RulerHeight), ImVec2(origin.x + width, origin.y + height), IM_COL32(0, 0, 0, 70));
        draw->PopClipRect();

        // Linhas e quadros
        int hoverRow = -1, hoverKey = -1;
        const ImVec2 mouse = io.MousePos;

        for (size_t r = 0; r < rows.size(); ++r)
        {
            const VxTimelineRowView& row = rows[r];
            const float y0 = origin.y + RulerHeight + static_cast<float>(r) * RowHeight;
            const float cy = y0 + RowHeight * 0.5f;
            if (y0 > origin.y + height) break;

            if (static_cast<int>(r) == state.selectedRow)
                draw->AddRectFilled(ImVec2(origin.x, y0), ImVec2(origin.x + width, y0 + RowHeight), Fade(Theme::Accent, 0.12f));
            draw->AddLine(ImVec2(origin.x, y0 + RowHeight), ImVec2(origin.x + width, y0 + RowHeight), grid);

            // Nome da trilha
            draw->AddRectFilled(ImVec2(origin.x + 6.0f, cy - 5.0f), ImVec2(origin.x + 10.0f, cy + 5.0f), row.color);
            draw->PushClipRect(ImVec2(origin.x, y0), ImVec2(laneX - 4.0f, y0 + RowHeight), true);
            draw->AddText(ImVec2(origin.x + 16.0f, cy - ImGui::GetFontSize() * 0.5f), row.dimmed ? muted : textColor, row.label.c_str());
            draw->PopClipRect();

            draw->PushClipRect(ImVec2(laneX, y0), ImVec2(origin.x + width, y0 + RowHeight), true);

            // Faixa entre quadros
            if (row.connect && row.keys.size() >= 2)
                draw->AddLine(ImVec2(toX(row.keys.front().time), cy), ImVec2(toX(row.keys.back().time), cy), Fade(row.color, row.dimmed ? 0.2f : 0.45f), 2.0f);

            for (size_t k = 0; k < row.keys.size(); ++k)
            {
                const VxTimelineKeyView& key = row.keys[k];
                const float x = toX(key.time);
                const bool selected = static_cast<int>(r) == state.selectedRow && static_cast<int>(k) == state.selectedKey;
                const bool near = std::fabs(mouse.x - x) <= KeyRadius + 2.0f && std::fabs(mouse.y - cy) <= KeyRadius + 3.0f;
                if (near && hovered) { hoverRow = static_cast<int>(r); hoverKey = static_cast<int>(k); }
                const ImU32 fill = selected ? IM_COL32(255, 255, 255, 255) : Fade(row.color, row.dimmed ? 0.4f : 1.0f);
                const float rad = KeyRadius + (near ? 1.5f : 0.0f);

                if (key.step)
                    draw->AddRectFilled(ImVec2(x - rad * 0.8f, cy - rad * 0.8f), ImVec2(x + rad * 0.8f, cy + rad * 0.8f), fill);
                else
                    draw->AddQuadFilled(ImVec2(x, cy - rad), ImVec2(x + rad, cy), ImVec2(x, cy + rad), ImVec2(x - rad, cy), fill);
                if (selected) draw->AddQuad(ImVec2(x, cy - rad - 2), ImVec2(x + rad + 2, cy), ImVec2(x, cy + rad + 2), ImVec2(x - rad - 2, cy),
                                            Theme::Accent, 2.0f);
                if (!key.label.empty()) draw->AddText(ImVec2(x + rad + 4.0f, cy - ImGui::GetFontSize() * 0.5f), muted, key.label.c_str());
            }

            draw->PopClipRect();
        }

        if (rows.empty())
            draw->AddText(ImVec2(laneX + 12.0f, origin.y + RulerHeight + 8.0f), muted, "Sem trilhas: use \"+ Trilha\" ou aperte Gravar e mexa num objeto.");

        // Agulha
        const float needleX = toX(state.time);
        if (needleX >= laneX - 1.0f)
        {
            const ImU32 needle = IM_COL32(255, 90, 80, 255);
            draw->AddLine(ImVec2(needleX, origin.y), ImVec2(needleX, origin.y + height), needle, 2.0f);
            draw->AddTriangleFilled(ImVec2(needleX - 6.0f, origin.y), ImVec2(needleX + 6.0f, origin.y), ImVec2(needleX, origin.y + 9.0f), needle);
        }

        draw->PopClipRect();

        // ---- Mouse ----
        const bool inRuler = mouse.y < origin.y + RulerHeight && mouse.x >= laneX;
        const bool inLanes = mouse.x >= laneX && mouse.y >= origin.y + RulerHeight;
        const int rowUnderMouse = static_cast<int>((mouse.y - origin.y - RulerHeight) / RowHeight);
        const float lengthClamp = std::max(length, 0.01f);

        if (hovered)
        {
            ImGui::SetKeyOwner(ImGuiKey_MouseWheelY, itemId);
            if (io.MouseWheel != 0.0f)
            {
                if (io.KeyCtrl || io.KeyShift)
                {
                    state.scroll = std::max(0.0f, state.scroll - io.MouseWheel * 30.0f / state.pixelsPerSecond);
                }
                else
                {
                    // Zoom em volta do mouse
                    const float before = toTime(mouse.x);
                    state.pixelsPerSecond = std::clamp(state.pixelsPerSecond * (io.MouseWheel > 0.0f ? 1.15f : 1.0f / 1.15f), 10.0f, 2000.0f);
                    state.scroll = std::max(0.0f, before - (mouse.x - laneX) / state.pixelsPerSecond);
                }
            }

            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            {
                if (hoverKey >= 0)
                {
                    result.selectionChanged = state.selectedRow != hoverRow || state.selectedKey != hoverKey;
                    state.selectedRow = hoverRow;
                    state.selectedKey = hoverKey;
                    state.draggingKey = true;
                    state.dragOffset = rows[static_cast<size_t>(hoverRow)].keys[static_cast<size_t>(hoverKey)].time - toTime(mouse.x);
                }
                else if (inRuler || (inLanes && !(rowUnderMouse >= 0 && rowUnderMouse < static_cast<int>(rows.size()))))
                {
                    state.draggingTime = true;
                }
                else if (inLanes)
                {
                    // Clique numa linha: escolhe a trilha e leva a agulha.
                    result.selectionChanged = state.selectedRow != rowUnderMouse || state.selectedKey != -1;
                    state.selectedRow = rowUnderMouse;
                    state.selectedKey = -1;
                    state.draggingTime = true;
                }
                else if (mouse.x < laneX && rowUnderMouse >= 0 && rowUnderMouse < static_cast<int>(rows.size()))
                {
                    result.selectionChanged = state.selectedRow != rowUnderMouse;
                    state.selectedRow = rowUnderMouse;
                    state.selectedKey = -1;
                }
            }

            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && hoverKey < 0 && inLanes && rowUnderMouse >= 0 &&
                rowUnderMouse < static_cast<int>(rows.size()))
            {
                result.addKey = true;
                result.addRow = rowUnderMouse;
                result.addTime = std::clamp(toTime(mouse.x), 0.0f, lengthClamp);
            }

            if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) && rowUnderMouse >= 0 && rowUnderMouse < static_cast<int>(rows.size()) &&
                mouse.y >= origin.y + RulerHeight)
            {
                result.rowContext = true;
                result.contextRow = rowUnderMouse;
                result.contextKey = hoverKey >= 0 && hoverRow == rowUnderMouse ? hoverKey : -1;
                state.selectedRow = rowUnderMouse;
                if (result.contextKey >= 0) state.selectedKey = result.contextKey;
            }
        }

        if (state.draggingTime)
        {
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left))
            {
                const float t = std::clamp(toTime(mouse.x), 0.0f, lengthClamp);
                if (t != state.time) { state.time = t; result.timeChanged = true; }
                result.scrubbing = true;
            }
            else
            {
                state.draggingTime = false;
            }
        }

        if (state.draggingKey)
        {
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left))
            {
                if (std::fabs(io.MouseDelta.x) > 0.0f || ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.0f))
                {
                    float t = std::clamp(toTime(mouse.x) + state.dragOffset, 0.0f, lengthClamp);
                    if (!io.KeyAlt)
                    {
                        // Gruda em 0,05 s e na agulha.
                        t = std::round(t / 0.05f) * 0.05f;
                        if (std::fabs(toX(t) - toX(state.time)) < 6.0f) t = state.time;
                    }
                    result.keyMoved = true;
                    result.moveTime = t;
                }
            }
            else
            {
                state.draggingKey = false;
                result.moveFinished = true;
            }
        }

        if ((hovered || ImGui::IsWindowFocused()) && state.selectedKey >= 0 && ImGui::IsKeyPressed(ImGuiKey_Delete, false))
        {
            result.deleteKey = true;
        }

        return result;
    }
}
