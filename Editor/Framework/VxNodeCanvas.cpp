#include "Framework/VxNodeCanvas.h"
#include "EditorTheme.h"
#include <imgui.h>
#include <imgui_internal.h>   // SetKeyOwner (a roda do mouse nao rola o painel)
#include <algorithm>
#include <cmath>
#include <set>

namespace VertexEditor
{
    namespace
    {
        constexpr float HeaderHeight = 26.0f;
        constexpr float RowHeight = 22.0f;
        constexpr float PadX = 12.0f;
        constexpr float MinWidth = 150.0f;
        constexpr float PinHit = 9.0f;

        struct PinSpot
        {
            int node;
            std::string pin;
            bool output;
            bool flow;
            std::uint32_t color;
            ImVec2 position;    // tela
        };

        float NodeWidth(const VxNodeView& node)
        {
            float inputs = 0.0f, outputs = 0.0f;
            for (const VxPinView& pin : node.inputs)
            {
                std::string text = pin.label;
                if (!pin.valueText.empty()) text += " = " + pin.valueText;
                inputs = std::max(inputs, ImGui::CalcTextSize(text.c_str()).x);
            }
            for (const VxPinView& pin : node.outputs) outputs = std::max(outputs, ImGui::CalcTextSize(pin.label.c_str()).x);
            const float title = ImGui::CalcTextSize(node.title.c_str()).x + PadX * 2.0f;
            return std::min(380.0f, std::max({ MinWidth, title, inputs + outputs + PadX * 2.0f + 36.0f }));
        }

        float NodeHeight(const VxNodeView& node)
        {
            const size_t rows = std::max<size_t>(1, std::max(node.inputs.size(), node.outputs.size()));
            return HeaderHeight + RowHeight * static_cast<float>(rows) + 6.0f;
        }
    }

    void VertexNodeCanvas::Frame(State& state, const std::vector<VxNodeView>& nodes, float width, float height)
    {
        if (nodes.empty())
        {
            state.panX = 40.0f;
            state.panY = 40.0f;
            state.zoom = 1.0f;
            return;
        }

        float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
        for (const VxNodeView& node : nodes)
        {
            minX = std::min(minX, node.x);
            minY = std::min(minY, node.y);
            maxX = std::max(maxX, node.x + NodeWidth(node));
            maxY = std::max(maxY, node.y + NodeHeight(node));
        }

        const float margin = 40.0f;
        state.zoom = std::clamp(std::min(width / (maxX - minX + margin * 2.0f), height / (maxY - minY + margin * 2.0f)), 0.6f, 1.2f);
        state.panX = (width / state.zoom - (maxX - minX)) * 0.5f - minX;
        state.panY = (height / state.zoom - (maxY - minY)) * 0.5f - minY;
    }

    VxNodeCanvasResult VertexNodeCanvas::Draw(const char* id, float width, float height, State& state, const std::vector<VxNodeView>& nodes,
                                              const std::vector<VxLinkView>& links)
    {
        VxNodeCanvasResult result;
        width = std::max(width, 50.0f);
        height = std::max(height, 50.0f);

        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const ImVec2 end(origin.x + width, origin.y + height);
        ImGui::InvisibleButton(id, ImVec2(width, height),
                               ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
        result.hovered = ImGui::IsItemHovered();
        const bool active = ImGui::IsItemActive();
        const ImGuiIO& io = ImGui::GetIO();
        const ImVec2 mouse = io.MousePos;
        float& zoom = state.zoom;

        auto toScreen = [&](float gx, float gy) { return ImVec2(origin.x + (gx + state.panX) * zoom, origin.y + (gy + state.panY) * zoom); };
        auto toGraphX = [&](float sx) { return (sx - origin.x) / zoom - state.panX; };
        auto toGraphY = [&](float sy) { return (sy - origin.y) / zoom - state.panY; };
        result.graphX = toGraphX(mouse.x);
        result.graphY = toGraphY(mouse.y);

        // Zoom na roda, no ponto do mouse.
        if (result.hovered && io.MouseWheel != 0.0f)
        {
            ImGui::SetKeyOwner(ImGuiKey_MouseWheelY, ImGui::GetItemID());
            const float gx = toGraphX(mouse.x), gy = toGraphY(mouse.y);
            zoom = std::clamp(zoom * (1.0f + 0.12f * io.MouseWheel), 0.35f, 2.0f);
            state.panX = (mouse.x - origin.x) / zoom - gx;
            state.panY = (mouse.y - origin.y) / zoom - gy;
        }

        // Onde ficam os pinos e os blocos (antes do mouse, para acertar o clique).
        struct Box { const VxNodeView* node; ImVec2 min, max; };
        std::vector<Box> boxes;
        std::vector<PinSpot> pins;
        std::set<std::pair<int, std::string>> connectedIn, connectedOut;
        for (const VxLinkView& link : links)
        {
            connectedOut.insert({ link.fromNode, link.fromPin });
            connectedIn.insert({ link.toNode, link.toPin });
        }

        for (const VxNodeView& node : nodes)
        {
            const float w = NodeWidth(node), h = NodeHeight(node);
            const ImVec2 min = toScreen(node.x, node.y);
            const ImVec2 max = toScreen(node.x + w, node.y + h);
            boxes.push_back({ &node, min, max });

            for (size_t i = 0; i < node.inputs.size(); ++i)
            {
                const ImVec2 p = toScreen(node.x, node.y + HeaderHeight + RowHeight * (static_cast<float>(i) + 0.5f));
                pins.push_back({ node.id, node.inputs[i].id, false, node.inputs[i].flow, node.inputs[i].color, p });
            }

            for (size_t i = 0; i < node.outputs.size(); ++i)
            {
                const ImVec2 p = toScreen(node.x + w, node.y + HeaderHeight + RowHeight * (static_cast<float>(i) + 0.5f));
                pins.push_back({ node.id, node.outputs[i].id, true, node.outputs[i].flow, node.outputs[i].color, p });
            }
        }

        auto pinAt = [&](ImVec2 p) -> const PinSpot*
        {
            const float radius = std::max(PinHit, PinHit * zoom);
            for (const PinSpot& pin : pins)
            {
                const float dx = p.x - pin.position.x, dy = p.y - pin.position.y;
                if (dx * dx + dy * dy <= radius * radius) return &pin;
            }
            return nullptr;
        };

        auto nodeAt = [&](ImVec2 p) -> const VxNodeView*
        {
            for (auto it = boxes.rbegin(); it != boxes.rend(); ++it)
            {
                if (p.x >= it->min.x && p.y >= it->min.y && p.x <= it->max.x && p.y <= it->max.y) return it->node;
            }
            return nullptr;
        };

        // ---- Mouse ----
        if (ImGui::IsItemActivated() && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        {
            if (const PinSpot* pin = pinAt(mouse))
            {
                if (io.KeyAlt)
                {
                    result.unlinkRequested = true;
                    result.unlinkNode = pin->node;
                    result.unlinkPin = pin->pin;
                    result.unlinkInput = !pin->output;
                }
                else
                {
                    state.linking = true;
                    state.linkNode = pin->node;
                    state.linkPin = pin->pin;
                    state.linkFromOutput = pin->output;
                    state.linkColor = pin->color;
                }
            }
            else if (const VxNodeView* node = nodeAt(mouse))
            {
                result.clickedNode = node->id;
                state.draggingNode = node->id;
            }
            else
            {
                result.clickedEmpty = true;
            }
        }

        if (result.hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
        {
            if (const VxNodeView* node = nodeAt(mouse)) result.doubleClickedNode = node->id;
        }

        if (active && ImGui::IsMouseDown(ImGuiMouseButton_Left) && state.draggingNode >= 0 && (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f))
        {
            result.movingNode = state.draggingNode;
            result.moveX = io.MouseDelta.x / zoom;
            result.moveY = io.MouseDelta.y / zoom;
        }

        // Arrastar com o botao do meio (ou o direito) move a vista.
        if (active && (ImGui::IsMouseDown(ImGuiMouseButton_Middle) || ImGui::IsMouseDown(ImGuiMouseButton_Right)))
        {
            if (std::fabs(io.MouseDelta.x) + std::fabs(io.MouseDelta.y) > 0.0f)
            {
                state.panX += io.MouseDelta.x / zoom;
                state.panY += io.MouseDelta.y / zoom;
                if (ImGui::IsMouseDragging(ImGuiMouseButton_Right, 4.0f)) state.rightMoved = true;
            }
        }

        if (ImGui::IsMouseReleased(ImGuiMouseButton_Right) && result.hovered)
        {
            if (!state.rightMoved)
            {
                result.rightClicked = true;
                const VxNodeView* node = nodeAt(mouse);
                result.rightClickedNode = node ? node->id : -1;
            }
            state.rightMoved = false;
        }

        if (ImGui::IsMouseReleased(ImGuiMouseButton_Left))
        {
            if (state.linking)
            {
                const PinSpot* pin = pinAt(mouse);

                if (pin && pin->output != state.linkFromOutput && pin->node != state.linkNode)
                {
                    result.linkRequested = true;
                    if (state.linkFromOutput)
                    {
                        result.fromNode = state.linkNode; result.fromPin = state.linkPin;
                        result.toNode = pin->node; result.toPin = pin->pin;
                    }
                    else
                    {
                        result.fromNode = pin->node; result.fromPin = pin->pin;
                        result.toNode = state.linkNode; result.toPin = state.linkPin;
                    }
                }
                else if (!pin && !nodeAt(mouse) && result.hovered)
                {
                    result.linkDroppedEmpty = true;
                    result.pendingNode = state.linkNode;
                    result.pendingPin = state.linkPin;
                    result.pendingFromOutput = state.linkFromOutput;
                }

                state.linking = false;
            }

            if (state.draggingNode >= 0)
            {
                result.moveFinished = true;
                state.draggingNode = -1;
            }
        }

        // ---- Desenho ----
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->PushClipRect(origin, end, true);
        draw->AddRectFilled(origin, end, IM_COL32(16, 21, 28, 255), 4.0f);

        const float minor = 24.0f * zoom;
        if (minor > 6.0f)
        {
            const float startX = std::fmod(state.panX * zoom, minor);
            const float startY = std::fmod(state.panY * zoom, minor);
            int index = static_cast<int>(std::floor(-state.panX * zoom / minor));
            for (float x = origin.x + startX; x < end.x; x += minor, ++index)
                draw->AddLine(ImVec2(x, origin.y), ImVec2(x, end.y), (index % 5 == 0) ? IM_COL32(255, 255, 255, 18) : IM_COL32(255, 255, 255, 7));
            index = static_cast<int>(std::floor(-state.panY * zoom / minor));
            for (float y = origin.y + startY; y < end.y; y += minor, ++index)
                draw->AddLine(ImVec2(origin.x, y), ImVec2(end.x, y), (index % 5 == 0) ? IM_COL32(255, 255, 255, 18) : IM_COL32(255, 255, 255, 7));
        }

        auto findPin = [&](int node, const std::string& pin, bool output) -> const PinSpot*
        {
            for (const PinSpot& spot : pins) if (spot.node == node && spot.pin == pin && spot.output == output) return &spot;
            return nullptr;
        };

        auto curve = [&](ImVec2 a, ImVec2 b, std::uint32_t color, float thickness)
        {
            const float bend = std::max(40.0f * zoom, std::fabs(b.x - a.x) * 0.5f);
            draw->AddBezierCubic(a, ImVec2(a.x + bend, a.y), ImVec2(b.x - bend, b.y), b, color, thickness);
        };

        for (const VxLinkView& link : links)
        {
            const PinSpot* a = findPin(link.fromNode, link.fromPin, true);
            const PinSpot* b = findPin(link.toNode, link.toPin, false);
            if (a && b) curve(a->position, b->position, link.color, (link.flow ? 3.0f : 2.2f) * std::max(0.6f, zoom));
        }

        if (state.linking)
        {
            if (const PinSpot* from = findPin(state.linkNode, state.linkPin, state.linkFromOutput))
            {
                if (state.linkFromOutput) curve(from->position, mouse, state.linkColor, 2.5f);
                else curve(mouse, from->position, state.linkColor, 2.5f);
            }
        }

        const bool text = zoom >= 0.45f;
        ImFont* font = ImGui::GetFont();
        const float fontSize = ImGui::GetFontSize() * zoom;
        ImFont* bold = Theme::Bold();

        for (const Box& box : boxes)
        {
            const VxNodeView& node = *box.node;
            const float rounding = 7.0f * zoom;
            draw->AddRectFilled(ImVec2(box.min.x + 3.0f, box.min.y + 4.0f), ImVec2(box.max.x + 3.0f, box.max.y + 4.0f), IM_COL32(0, 0, 0, 90), rounding);
            draw->AddRectFilled(box.min, box.max, IM_COL32(30, 38, 50, 245), rounding);
            draw->AddRectFilled(box.min, ImVec2(box.max.x, box.min.y + HeaderHeight * zoom), node.headerColor, rounding, ImDrawFlags_RoundCornersTop);

            if (text)
            {
                draw->AddText(bold ? bold : font, fontSize, ImVec2(box.min.x + PadX * zoom, box.min.y + (HeaderHeight * zoom - fontSize) * 0.5f),
                              IM_COL32(255, 255, 255, 255), node.title.c_str());
            }

            const std::uint32_t border = node.error ? Theme::ErrorColor : node.selected ? Theme::AccentBright : IM_COL32(60, 74, 92, 255);
            draw->AddRect(box.min, box.max, border, rounding, 0, node.selected || node.error ? 2.0f : 1.0f);

            const float w = box.max.x - box.min.x;

            for (size_t i = 0; i < node.inputs.size(); ++i)
            {
                const VxPinView& pin = node.inputs[i];
                const ImVec2 p(box.min.x, box.min.y + (HeaderHeight + RowHeight * (static_cast<float>(i) + 0.5f)) * zoom);
                const bool connected = connectedIn.count({ node.id, pin.id }) > 0;
                const float r = 5.0f * zoom;

                if (pin.flow)
                {
                    draw->AddTriangleFilled(ImVec2(p.x - r, p.y - r), ImVec2(p.x + r, p.y), ImVec2(p.x - r, p.y + r), connected ? pin.color : IM_COL32(150, 150, 150, 255));
                }
                else if (connected)
                {
                    draw->AddCircleFilled(p, r, pin.color, 12);
                }
                else
                {
                    draw->AddCircle(p, r, pin.color, 12, 1.8f);
                }

                if (text)
                {
                    const ImVec2 at(p.x + 10.0f * zoom, p.y - fontSize * 0.5f);
                    draw->AddText(font, fontSize, at, IM_COL32(215, 225, 235, 255), pin.label.c_str());
                    if (!connected && !pin.valueText.empty())
                    {
                        const float lw = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, pin.label.c_str()).x;
                        draw->AddText(font, fontSize, ImVec2(at.x + lw, at.y), IM_COL32(140, 200, 255, 255), (" = " + pin.valueText).c_str());
                    }
                }
            }

            for (size_t i = 0; i < node.outputs.size(); ++i)
            {
                const VxPinView& pin = node.outputs[i];
                const ImVec2 p(box.min.x + w, box.min.y + (HeaderHeight + RowHeight * (static_cast<float>(i) + 0.5f)) * zoom);
                const bool connected = connectedOut.count({ node.id, pin.id }) > 0;
                const float r = 5.0f * zoom;

                if (pin.flow)
                {
                    draw->AddTriangleFilled(ImVec2(p.x - r, p.y - r), ImVec2(p.x + r, p.y), ImVec2(p.x - r, p.y + r), connected ? pin.color : IM_COL32(150, 150, 150, 255));
                }
                else if (connected)
                {
                    draw->AddCircleFilled(p, r, pin.color, 12);
                }
                else
                {
                    draw->AddCircle(p, r, pin.color, 12, 1.8f);
                }

                if (text && !pin.label.empty())
                {
                    const float lw = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, pin.label.c_str()).x;
                    draw->AddText(font, fontSize, ImVec2(p.x - 10.0f * zoom - lw, p.y - fontSize * 0.5f), IM_COL32(215, 225, 235, 255), pin.label.c_str());
                }
            }
        }

        // Pino embaixo do mouse aceso.
        if (result.hovered)
        {
            if (const PinSpot* pin = pinAt(mouse))
            {
                draw->AddCircle(pin->position, 8.0f * std::max(0.7f, zoom), IM_COL32(255, 255, 255, 160), 16, 1.5f);
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            }
        }

        draw->AddRect(origin, end, Theme::Border, 4.0f);
        draw->PopClipRect();
        return result;
    }
}
