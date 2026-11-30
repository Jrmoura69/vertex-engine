#include "EditorTheme.h"

#include "Core/FileSystem.h"

#include <imgui_internal.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>

namespace VertexEditor
{
    namespace Theme
    {
        namespace
        {
            ImFont* boldFont = nullptr;

            // Desenho em uma grade de 16 x 16 unidades.
            struct Pen
            {
                ImDrawList* draw;
                ImVec2 min;
                float unit;
                ImU32 color;
                float thick;

                ImVec2 P(float x, float y) const { return ImVec2(min.x + x * unit, min.y + y * unit); }
                float U(float v) const { return v * unit; }

                void Line(float x0, float y0, float x1, float y1, float scale = 1.0f) const
                {
                    draw->AddLine(P(x0, y0), P(x1, y1), color, thick * scale);
                }

                void Rect(float x0, float y0, float x1, float y1, float round = 0.0f) const
                {
                    draw->AddRect(P(x0, y0), P(x1, y1), color, U(round), 0, thick);
                }

                void Fill(float x0, float y0, float x1, float y1, float round = 0.0f, ImU32 c = 0) const
                {
                    draw->AddRectFilled(P(x0, y0), P(x1, y1), c ? c : color, U(round));
                }

                void Circle(float x, float y, float r, int segments = 0) const
                {
                    draw->AddCircle(P(x, y), U(r), color, segments, thick);
                }

                void Disc(float x, float y, float r, ImU32 c = 0) const
                {
                    draw->AddCircleFilled(P(x, y), U(r), c ? c : color);
                }

                void Tri(float x0, float y0, float x1, float y1, float x2, float y2, bool filled = true) const
                {
                    if (filled) draw->AddTriangleFilled(P(x0, y0), P(x1, y1), P(x2, y2), color);
                    else draw->AddTriangle(P(x0, y0), P(x1, y1), P(x2, y2), color, thick);
                }

                void Poly(const ImVec2* points, int count, bool closed, bool filled = false, ImU32 c = 0) const
                {
                    ImVec2 p[16];
                    count = std::min(count, 16);
                    for (int i = 0; i < count; ++i) p[i] = P(points[i].x, points[i].y);
                    if (filled) draw->AddConvexPolyFilled(p, count, c ? c : color);
                    else draw->AddPolyline(p, count, c ? c : color, closed ? ImDrawFlags_Closed : 0, thick);
                }

                void Arc(float x, float y, float r, float a0, float a1) const
                {
                    draw->PathArcTo(P(x, y), U(r), a0, a1, 24);
                    draw->PathStroke(color, 0, thick);
                }

                void Ellipse(float x, float y, float rx, float ry, bool filled = false) const
                {
                    if (filled) draw->AddEllipseFilled(P(x, y), ImVec2(U(rx), U(ry)), color);
                    else draw->AddEllipse(P(x, y), ImVec2(U(rx), U(ry)), color, 0.0f, 0, thick);
                }

                ImU32 Faded(float alpha) const
                {
                    ImVec4 c = ImGui::ColorConvertU32ToFloat4(color);
                    c.w *= alpha;
                    return ImGui::ColorConvertFloat4ToU32(c);
                }

                // Ponta de seta em (x, y) apontando para (dx, dy).
                void ArrowHead(float x, float y, float dx, float dy, float length = 3.2f) const
                {
                    const float n = std::sqrt(dx * dx + dy * dy);
                    dx /= n; dy /= n;
                    Tri(x + dx * 0.6f, y + dy * 0.6f,
                        x - dx * length + dy * length * 0.7f, y - dy * length - dx * length * 0.7f,
                        x - dx * length - dy * length * 0.7f, y - dy * length + dx * length * 0.7f);
                }

                void IsoCube(bool filled) const
                {
                    const ImVec2 top[] = { {8, 1.8f}, {14, 4.9f}, {8, 8}, {2, 4.9f} };
                    const ImVec2 left[] = { {2, 4.9f}, {8, 8}, {8, 14.6f}, {2, 11.4f} };
                    const ImVec2 right[] = { {8, 8}, {14, 4.9f}, {14, 11.4f}, {8, 14.6f} };

                    if (filled)
                    {
                        Poly(top, 4, true, true, Faded(1.0f));
                        Poly(left, 4, true, true, Faded(0.55f));
                        Poly(right, 4, true, true, Faded(0.78f));
                    }
                    else
                    {
                        Poly(top, 4, true);
                        Poly(left, 4, true);
                        Poly(right, 4, true);
                    }
                }

                void Gear(float x, float y, float r) const
                {
                    for (int i = 0; i < 8; ++i)
                    {
                        const float a = i * 3.14159265f / 4.0f;
                        draw->AddLine(P(x + std::cos(a) * r * 0.75f, y + std::sin(a) * r * 0.75f),
                                      P(x + std::cos(a) * r * 1.18f, y + std::sin(a) * r * 1.18f), color, U(2.3f));
                    }

                    Circle(x, y, r * 0.8f);
                    Circle(x, y, r * 0.32f);
                }

                void Mountains(float baseY) const
                {
                    const ImVec2 left[] = { {1.5f, baseY}, {6, baseY - 6.5f}, {10.5f, baseY} };
                    const ImVec2 right[] = { {7, baseY}, {11, baseY - 4.5f}, {14.8f, baseY} };
                    Poly(right, 3, true, true, Faded(0.6f));
                    Poly(left, 3, true, true);
                }
            };
        }

        namespace
        {
            ImVec4 V4(const VxColor& c, float alphaScale = 1.0f)
            {
                return ImVec4(c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, c.a / 255.0f * alphaScale);
            }

            ImVec4 Mix(const ImVec4& a, const ImVec4& b, float t)
            {
                return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t);
            }

            ImVec4 Alpha(ImVec4 c, float a)
            {
                c.w = a;
                return c;
            }

            ImU32 U32(const ImVec4& c)
            {
                return ImGui::ColorConvertFloat4ToU32(c);
            }

            Options current;
        }

        const Options& GetOptions()
        {
            return current;
        }

        const VxPalette& Palette()
        {
            return current.palette;
        }

        ImU32 Color(const VxColor& color, float alphaScale)
        {
            return U32(V4(color, alphaScale));
        }

        void Apply(const Options& options)
        {
            current = options;
            current.scale = std::clamp(current.scale, 0.75f, 2.0f);
            const VxPalette& pal = current.palette;
            const bool light = pal.light;

            ImGuiStyle& style = ImGui::GetStyle();
            const float fontBase = style.FontSizeBase;
            style = ImGuiStyle();
            style.FontSizeBase = fontBase;

            if (light) ImGui::StyleColorsLight(&style);
            else ImGui::StyleColorsDark(&style);

            // Formas: cantos discretos, espacamento padrao de 4/8 px, bordas finas.
            style.WindowPadding = ImVec2(10.0f, 8.0f);
            style.FramePadding = ImVec2(8.0f, 4.0f);
            style.ItemSpacing = ImVec2(8.0f, 5.0f);
            style.ItemInnerSpacing = ImVec2(6.0f, 4.0f);
            style.CellPadding = ImVec2(6.0f, 3.0f);
            style.IndentSpacing = 16.0f;
            style.ScrollbarSize = 11.0f;
            style.GrabMinSize = 10.0f;
            style.WindowRounding = 4.0f;
            style.ChildRounding = 4.0f;
            style.FrameRounding = 3.0f;
            style.PopupRounding = 5.0f;
            style.ScrollbarRounding = 6.0f;
            style.GrabRounding = 3.0f;
            style.TabRounding = 4.0f;
            style.WindowBorderSize = 1.0f;
            style.ChildBorderSize = 1.0f;
            style.PopupBorderSize = 1.0f;
            style.FrameBorderSize = 1.0f;
            style.TabBorderSize = 0.0f;
            style.TabBarBorderSize = 1.0f;
            style.TabBarOverlineSize = 2.0f;
            style.WindowTitleAlign = ImVec2(0.0f, 0.5f);
            style.WindowMenuButtonPosition = ImGuiDir_None; // sem o triangulo na aba
            style.SeparatorTextBorderSize = 1.0f;
            style.SeparatorTextPadding = ImVec2(10.0f, 4.0f);
            style.DockingSeparatorSize = 3.0f;
            style.SelectableTextAlign = ImVec2(0.0f, 0.5f);

            // Modo toque: tudo com folga para o dedo (alvo de ~44 pontos com a fonte).
            if (current.touch)
            {
                style.WindowPadding = ImVec2(12.0f, 10.0f);
                style.FramePadding = ImVec2(12.0f, 9.0f);
                style.ItemSpacing = ImVec2(10.0f, 12.0f);
                style.ItemInnerSpacing = ImVec2(8.0f, 6.0f);
                style.CellPadding = ImVec2(8.0f, 6.0f);
                style.IndentSpacing = 22.0f;
                style.ScrollbarSize = 18.0f;
                style.GrabMinSize = 22.0f;
                style.TouchExtraPadding = ImVec2(4.0f, 4.0f);
                style.DockingSeparatorSize = 6.0f;
                // Dedo parado depois de tocar nao deve abrir dica toda hora.
                style.HoverDelayShort = 0.6f;
                style.HoverDelayNormal = 1.2f;
            }
            else
            {
                style.TouchExtraPadding = ImVec2(0.0f, 0.0f);

            }

            ImVec4* c = style.Colors;

            const ImVec4 background = V4(pal.background);
            const ImVec4 panel = V4(pal.panel);
            const ImVec4 panelAlt = V4(pal.panelAlt);
            const ImVec4 text = V4(pal.text);
            const ImVec4 muted = V4(pal.textMuted);
            const ImVec4 line = V4(pal.border);
            const ImVec4 accent = V4(pal.accent);
            const ImVec4 selection = V4(pal.selection);
            const ImVec4 white(1, 1, 1, 1);
            const ImVec4 black(0, 0, 0, 1);
            const ImVec4 hover = Mix(panelAlt, text, light ? 0.06f : 0.07f);
            const ImVec4 pressed = Mix(panelAlt, accent, 0.25f);
            const ImVec4 accentHover = Mix(accent, white, 0.18f);
            const ImVec4 accentActive = Mix(accent, black, 0.22f);
            const ImVec4 accentBright = light ? Mix(accent, black, 0.15f) : Mix(accent, white, 0.35f);
            const ImVec4 field = light ? Mix(panel, white, 0.6f) : Mix(background, panelAlt, 0.55f);

            c[ImGuiCol_Text] = text;
            c[ImGuiCol_TextDisabled] = muted;
            c[ImGuiCol_TextLink] = light ? accentActive : accent;
            c[ImGuiCol_TextSelectedBg] = Alpha(selection, 0.40f);
            c[ImGuiCol_InputTextCursor] = accent;

            c[ImGuiCol_WindowBg] = panel;
            c[ImGuiCol_ChildBg] = Alpha(black, 0.0f);
            c[ImGuiCol_PopupBg] = Alpha(Mix(panel, panelAlt, 0.5f), 0.99f);
            c[ImGuiCol_Border] = line;
            c[ImGuiCol_BorderShadow] = Alpha(black, 0.0f);

            // Campos: mais fundos que o painel, com borda fina; foco = borda ciano.
            c[ImGuiCol_FrameBg] = field;
            c[ImGuiCol_FrameBgHovered] = Mix(field, text, 0.06f);
            c[ImGuiCol_FrameBgActive] = Mix(field, accent, 0.18f);

            c[ImGuiCol_TitleBg] = background;
            c[ImGuiCol_TitleBgActive] = background;
            c[ImGuiCol_TitleBgCollapsed] = background;
            c[ImGuiCol_MenuBarBg] = background;

            c[ImGuiCol_ScrollbarBg] = Alpha(black, 0.0f);
            c[ImGuiCol_ScrollbarGrab] = Mix(panelAlt, text, 0.10f);
            c[ImGuiCol_ScrollbarGrabHovered] = Mix(panelAlt, text, 0.20f);
            c[ImGuiCol_ScrollbarGrabActive] = accentActive;

            c[ImGuiCol_CheckMark] = accent;
            c[ImGuiCol_SliderGrab] = accent;
            c[ImGuiCol_SliderGrabActive] = accentHover;

            c[ImGuiCol_Button] = panelAlt;
            c[ImGuiCol_ButtonHovered] = hover;
            c[ImGuiCol_ButtonActive] = pressed;   // ferramenta escolhida

            // Linhas escolhidas e cabecalhos das secoes.
            c[ImGuiCol_Header] = Alpha(selection, light ? 0.30f : 0.42f);
            c[ImGuiCol_HeaderHovered] = Alpha(selection, light ? 0.18f : 0.24f);
            c[ImGuiCol_HeaderActive] = Alpha(selection, light ? 0.40f : 0.55f);

            c[ImGuiCol_Separator] = line;
            c[ImGuiCol_SeparatorHovered] = accentActive;
            c[ImGuiCol_SeparatorActive] = accent;

            c[ImGuiCol_ResizeGrip] = Alpha(accent, 0.12f);
            c[ImGuiCol_ResizeGripHovered] = Alpha(accent, 0.5f);
            c[ImGuiCol_ResizeGripActive] = accent;

            // Abas: a escolhida no tom do painel, com a linha ciano em cima.
            c[ImGuiCol_Tab] = background;
            c[ImGuiCol_TabHovered] = hover;
            c[ImGuiCol_TabSelected] = panel;
            c[ImGuiCol_TabSelectedOverline] = accent;
            c[ImGuiCol_TabDimmed] = background;
            c[ImGuiCol_TabDimmedSelected] = Mix(panel, background, 0.35f);
            c[ImGuiCol_TabDimmedSelectedOverline] = Alpha(accent, 0.35f);

            c[ImGuiCol_DockingPreview] = Alpha(accent, 0.45f);
            c[ImGuiCol_DockingEmptyBg] = background;

            c[ImGuiCol_PlotLines] = accent;
            c[ImGuiCol_PlotLinesHovered] = accentHover;
            c[ImGuiCol_PlotHistogram] = accent;
            c[ImGuiCol_PlotHistogramHovered] = accentHover;

            c[ImGuiCol_TableHeaderBg] = panelAlt;
            c[ImGuiCol_TableBorderStrong] = line;
            c[ImGuiCol_TableBorderLight] = Mix(line, panel, 0.4f);
            c[ImGuiCol_TableRowBg] = Alpha(black, 0.0f);
            c[ImGuiCol_TableRowBgAlt] = light ? Alpha(black, 0.03f) : Alpha(white, 0.02f);

            c[ImGuiCol_TreeLines] = line;
            c[ImGuiCol_DragDropTarget] = accent;
            c[ImGuiCol_NavCursor] = accent;
            c[ImGuiCol_NavWindowingHighlight] = Alpha(white, 0.7f);
            c[ImGuiCol_NavWindowingDimBg] = Alpha(black, 0.5f);
            c[ImGuiCol_ModalWindowDimBg] = light ? ImVec4(0.12f, 0.16f, 0.22f, 0.35f) : Alpha(V4(pal.background), 0.72f);

            // Cores usadas pelos icones e paineis.
            Accent = U32(accent);
            AccentBright = U32(accentBright);
            AccentHover = U32(accentHover);
            AccentDark = U32(accentActive);
            Silver = U32(Mix(text, muted, 0.15f));
            Muted = U32(muted);
            PlayGreen = U32(V4(pal.success));
            WarningColor = U32(V4(pal.warning));
            ErrorColor = U32(V4(pal.error));
            Hole = U32(light ? panel : background);
            Tile = U32(panelAlt);
            TileHover = U32(hover);
            Selection = U32(Alpha(selection, light ? 0.30f : 0.50f));
            SelectionHover = U32(Alpha(selection, light ? 0.16f : 0.26f));
            Background = U32(background);
            Panel = U32(panel);
            PanelAlt = U32(panelAlt);
            Border = U32(line);
            TextColor = U32(text);

            // Tamanho da interface (fonte e espacos juntos).
            style.ScaleAllSizes(current.scale);
            // Modo toque: abas com o nome inteiro; as que nao cabem rolam (setas na
            // barra de abas). Depois do ScaleAllSizes (FLT_MAX nao pode ser escalado).
            style.TabMinWidthShrink = current.touch ? FLT_MAX : ImGuiStyle().TabMinWidthShrink * current.scale;
            style.FontScaleMain = current.scale;

            // Negrito para os titulos.
            const std::string boldPath = Vertex::FileSystem::ResolvePath("Assets/Fonts/DejaVuSans-Bold.ttf");

            if (!boldFont && Vertex::FileSystem::Exists(boldPath))
            {
                boldFont = ImGui::GetIO().Fonts->AddFontFromFileTTF(boldPath.c_str(), 16.0f);
            }
        }

        ImFont* Bold()
        {
            return boldFont;
        }

        void DrawIcon(ImDrawList* draw, Icon icon, ImVec2 min, float size, ImU32 color)
        {
            Pen p{ draw, min, size / 16.0f, color, std::max(1.2f, size / 11.0f) };

            switch (icon)
            {
            case Icon::None:
                break;

            case Icon::Play:
                p.Tri(4, 2.5f, 13.5f, 8, 4, 13.5f);
                break;

            case Icon::Pause:
                p.Fill(3.5f, 2.5f, 6.8f, 13.5f, 1.0f);
                p.Fill(9.2f, 2.5f, 12.5f, 13.5f, 1.0f);
                break;

            case Icon::Stop:
                p.Fill(3, 3, 13, 13, 1.5f);
                break;

            case Icon::Step:
                p.Tri(2.5f, 2.5f, 10.5f, 8, 2.5f, 13.5f);
                p.Fill(11, 2.5f, 13.8f, 13.5f, 1.0f);
                break;

            case Icon::Plus:
                p.Line(8, 2.5f, 8, 13.5f, 1.3f);
                p.Line(2.5f, 8, 13.5f, 8, 1.3f);
                break;

            case Icon::Move:
                p.Line(8, 2.5f, 8, 13.5f);
                p.Line(2.5f, 8, 13.5f, 8);
                p.ArrowHead(8, 1.2f, 0, -1, 2.8f);
                p.ArrowHead(8, 14.8f, 0, 1, 2.8f);
                p.ArrowHead(1.2f, 8, -1, 0, 2.8f);
                p.ArrowHead(14.8f, 8, 1, 0, 2.8f);
                break;

            case Icon::Rotate:
                p.Arc(8, 8, 5.5f, 3.14159265f * 0.15f, 3.14159265f * 1.75f);
                p.ArrowHead(12.5f, 4.0f, 0.75f, 1.0f, 3.0f);
                p.Disc(8, 8, 1.4f);
                break;

            case Icon::Scale:
                p.Rect(2, 7, 9, 14, 1.0f);
                p.Line(7, 9, 13, 3);
                p.Line(9.5f, 2.5f, 13.5f, 2.5f);
                p.Line(13.5f, 2.5f, 13.5f, 6.5f);
                break;

            case Icon::Local:
                p.Line(3, 13, 3, 3);
                p.Line(3, 13, 13, 13);
                p.Line(3, 13, 9, 7);
                p.ArrowHead(3, 2, 0, -1, 2.5f);
                p.ArrowHead(14, 13, 1, 0, 2.5f);
                break;

            case Icon::Magnet:
            {
                p.draw->PathArcTo(p.P(8, 8), p.U(4.6f), 0.0f, 3.14159265f, 16);
                p.draw->PathStroke(color, 0, p.U(3.0f));
                p.Fill(1.9f, 2.5f, 4.9f, 8.3f, 0.0f);
                p.Fill(11.1f, 2.5f, 14.1f, 8.3f, 0.0f);
                p.Fill(1.9f, 2.5f, 4.9f, 4.6f, 0.0f, IM_COL32(230, 235, 245, 255));
                p.Fill(11.1f, 2.5f, 14.1f, 4.6f, 0.0f, IM_COL32(230, 235, 245, 255));
                break;
            }

            case Icon::Grid:
                p.Rect(2, 2, 14, 14, 1.0f);
                p.Line(6, 2, 6, 14, 0.7f);
                p.Line(10, 2, 10, 14, 0.7f);
                p.Line(2, 6, 14, 6, 0.7f);
                p.Line(2, 10, 14, 10, 0.7f);
                break;

            case Icon::Gamepad:
                p.Fill(1, 4.5f, 15, 12.5f, 3.6f);
                p.Fill(3.2f, 7.9f, 7.2f, 9.1f, 0.0f, Hole);
                p.Fill(4.6f, 6.5f, 5.8f, 10.5f, 0.0f, Hole);
                p.Disc(10.6f, 9.4f, 1.0f, Hole);
                p.Disc(12.4f, 7.6f, 1.0f, Hole);
                break;

            case Icon::Camera:
                p.Fill(1.5f, 4.5f, 10.5f, 12, 1.5f);
                p.Tri(10, 8.2f, 14.8f, 4.8f, 14.8f, 11.7f);
                p.Disc(4.5f, 3.6f, 1.6f);
                p.Disc(8.0f, 3.6f, 1.6f);
                break;

            case Icon::Search:
                p.Circle(6.8f, 6.8f, 4.3f);
                p.Line(10, 10, 14, 14, 1.4f);
                break;

            case Icon::Folder:
            case Icon::FolderOpen:
            {
                const ImVec2 tab[] = { {1.5f, 3}, {6, 3}, {7.5f, 4.8f}, {1.5f, 4.8f} };
                p.Poly(tab, 4, true, true);
                p.Fill(1.5f, 4.4f, 14.5f, 13, 1.2f, p.Faded(icon == Icon::FolderOpen ? 0.6f : 1.0f));

                if (icon == Icon::FolderOpen)
                {
                    const ImVec2 front[] = { {3.5f, 7}, {15.5f, 7}, {14.5f, 13}, {1.5f, 13} };
                    p.Poly(front, 4, true, true);
                }
                else
                {
                    p.Line(1.8f, 6.3f, 14.2f, 6.3f, 0.6f);
                }
                break;
            }

            case Icon::File:
            {
                const ImVec2 page[] = { {3, 1.5f}, {9.5f, 1.5f}, {13, 5}, {13, 14.5f}, {3, 14.5f} };
                p.Poly(page, 5, true);
                p.Line(9.5f, 1.5f, 9.5f, 5);
                p.Line(9.5f, 5, 13, 5);
                break;
            }

            case Icon::Scene:
                // claquete
                p.Fill(1.5f, 6.5f, 14.5f, 14, 1.2f);
                {
                    const ImVec2 top[] = { {1.5f, 3.8f}, {13.8f, 1.6f}, {14.3f, 4.2f}, {2.0f, 6.4f} };
                    p.Poly(top, 4, true, true, p.Faded(0.75f));
                }
                p.Line(4.5f, 3.5f, 5.7f, 5.9f, 0.8f);
                p.Line(8.5f, 2.8f, 9.7f, 5.2f, 0.8f);
                break;

            case Icon::Model:
                p.IsoCube(true);
                break;

            case Icon::Prefab:
                p.IsoCube(true);
                p.Disc(12.5f, 12.5f, 3.2f, Hole);
                p.Disc(12.5f, 12.5f, 2.2f, IM_COL32(120, 200, 255, 255));
                break;

            case Icon::Image:
                p.Rect(1.5f, 2.5f, 14.5f, 13.5f, 1.2f);
                p.Disc(10.8f, 6, 1.5f);
                {
                    const ImVec2 hill[] = { {2.5f, 12.5f}, {6.5f, 7}, {10.5f, 12.5f} };
                    p.Poly(hill, 3, true, true);
                    const ImVec2 hill2[] = { {8, 12.5f}, {11, 9}, {13.5f, 12.5f} };
                    p.Poly(hill2, 3, true, true, p.Faded(0.65f));
                }
                break;

            case Icon::Sound:
            {
                const ImVec2 speaker[] = { {1.5f, 6}, {4.5f, 6}, {8.5f, 2.5f}, {8.5f, 13.5f}, {4.5f, 10}, {1.5f, 10} };
                p.Poly(speaker, 6, true, true);
                p.Arc(9, 8, 2.8f, -0.9f, 0.9f);
                p.Arc(9, 8, 5.4f, -0.85f, 0.85f);
                break;
            }

            case Icon::Script:
                p.Line(5.5f, 3.5f, 1.8f, 8, 1.2f);
                p.Line(1.8f, 8, 5.5f, 12.5f, 1.2f);
                p.Line(10.5f, 3.5f, 14.2f, 8, 1.2f);
                p.Line(14.2f, 8, 10.5f, 12.5f, 1.2f);
                p.Line(9.3f, 2.5f, 6.7f, 13.5f, 1.0f);
                break;

            case Icon::Font:
                p.Line(2, 14, 6.5f, 2.5f, 1.2f);
                p.Line(6.5f, 2.5f, 11, 14, 1.2f);
                p.Line(3.8f, 9.8f, 9.2f, 9.8f);
                p.Line(13.5f, 8, 13.5f, 14);
                break;

            case Icon::Project:
            case Icon::Gear:
                p.Gear(8, 8, 5.3f);
                break;

            case Icon::Empty:
                p.Circle(8, 8, 5.5f);
                p.Disc(8, 8, 1.6f);
                break;

            case Icon::Cube:
                p.IsoCube(false);
                break;

            case Icon::Sphere:
                p.Circle(8, 8, 6.2f);
                p.Ellipse(8, 8, 6.2f, 2.3f);
                p.Ellipse(8, 8, 2.3f, 6.2f);
                break;

            case Icon::Plane:
            {
                const ImVec2 quad[] = { {5, 4}, {15, 4}, {11, 12}, {1, 12} };
                p.Poly(quad, 4, true, true, p.Faded(0.35f));
                p.Poly(quad, 4, true);
                break;
            }

            case Icon::Cylinder:
                p.Ellipse(8, 4, 5.5f, 2.2f);
                p.Line(2.5f, 4, 2.5f, 12);
                p.Line(13.5f, 4, 13.5f, 12);
                p.Arc(8, 12, 5.5f, 0.0f, 3.14159265f);
                {
                    // meia elipse de baixo
                    p.draw->PathClear();
                    for (int i = 0; i <= 16; ++i)
                    {
                        const float a = 3.14159265f * i / 16.0f;
                        p.draw->PathLineTo(p.P(8 + std::cos(a) * 5.5f, 12 + std::sin(a) * 2.2f));
                    }
                    p.draw->PathStroke(color, 0, p.thick);
                }
                break;

            case Icon::Triangle:
                p.Tri(8, 2.5f, 14, 13.5f, 2, 13.5f, false);
                break;

            case Icon::Light:
                p.Disc(8, 6.5f, 4.8f);
                p.Fill(5.8f, 10, 10.2f, 12.3f, 0.5f);
                p.Fill(6.4f, 12.9f, 9.6f, 14.5f, 0.8f, p.Faded(0.7f));
                break;

            case Icon::Sun:
                p.Disc(8, 8, 3.3f);
                for (int i = 0; i < 8; ++i)
                {
                    const float a = i * 3.14159265f / 4.0f;
                    p.Line(8 + std::cos(a) * 5.0f, 8 + std::sin(a) * 5.0f, 8 + std::cos(a) * 7.0f, 8 + std::sin(a) * 7.0f);
                }
                break;

            case Icon::Spot:
            {
                const ImVec2 cone[] = { {6, 2}, {10, 2}, {14.5f, 13}, {1.5f, 13} };
                p.Poly(cone, 4, true, true, p.Faded(0.3f));
                p.Fill(5.5f, 1.5f, 10.5f, 4.5f, 1.0f);
                p.Ellipse(8, 13, 6.5f, 1.6f, true);
                break;
            }

            case Icon::Terrain:
                p.Mountains(13.5f);
                p.Line(1, 14, 15, 14, 0.8f);
                break;

            case Icon::Car:
            {
                const ImVec2 cabin[] = { {4.5f, 7}, {6.2f, 3.8f}, {10.5f, 3.8f}, {12.3f, 7} };
                p.Poly(cabin, 4, true, true, p.Faded(0.65f));
                p.Fill(1.5f, 6.6f, 14.5f, 11.2f, 2.0f);
                p.Disc(4.7f, 11.4f, 2.4f, Hole);
                p.Disc(11.3f, 11.4f, 2.4f, Hole);
                p.Disc(4.7f, 11.4f, 1.6f);
                p.Disc(11.3f, 11.4f, 1.6f);
                break;
            }

            case Icon::Particles:
            {
                auto star = [&](float x, float y, float r)
                {
                    const ImVec2 s[] = { {x, y - r}, {x + r * 0.28f, y - r * 0.28f}, {x + r, y}, {x + r * 0.28f, y + r * 0.28f},
                                         {x, y + r}, {x - r * 0.28f, y + r * 0.28f}, {x - r, y}, {x - r * 0.28f, y - r * 0.28f} };
                    ImVec2 q[8];
                    for (int i = 0; i < 8; ++i) q[i] = p.P(s[i].x, s[i].y);
                    p.draw->AddConcavePolyFilled(q, 8, color);
                };
                star(6, 9, 5.2f);
                star(12.3f, 3.8f, 2.8f);
                p.Disc(12.5f, 12.5f, 1.3f);
                break;
            }

            case Icon::Joint:
                p.draw->AddRect(p.P(1.5f, 5.5f), p.P(9.5f, 10.5f), color, p.U(2.5f), 0, p.thick * 1.1f);
                p.draw->AddRect(p.P(6.5f, 5.5f), p.P(14.5f, 10.5f), color, p.U(2.5f), 0, p.thick * 1.1f);
                break;

            case Icon::Material:
                p.Disc(8, 8, 6.2f, p.Faded(0.55f));
                p.Disc(7, 7, 4.4f, p.Faded(0.8f));
                p.Disc(5.8f, 5.8f, 1.8f, IM_COL32(240, 246, 255, 230));
                break;

            case Icon::Collider:
            {
                // caixa tracejada
                const float d = 2.2f;
                for (float x = 2; x < 14; x += d * 2) { p.Line(x, 2, std::min(x + d, 14.0f), 2); p.Line(x, 14, std::min(x + d, 14.0f), 14); }
                for (float y = 2; y < 14; y += d * 2) { p.Line(2, y, 2, std::min(y + d, 14.0f)); p.Line(14, y, 14, std::min(y + d, 14.0f)); }
                p.Fill(5, 5, 11, 11, 1.0f, p.Faded(0.7f));
                break;
            }

            case Icon::Body:
            {
                // peso
                p.Circle(8, 4, 2.2f);
                const ImVec2 weight[] = { {4.5f, 6.5f}, {11.5f, 6.5f}, {14, 14}, {2, 14} };
                p.Poly(weight, 4, true, true);
                break;
            }

            case Icon::Animation:
                p.Rect(1.5f, 3, 14.5f, 13, 1.5f);
                p.Tri(6.3f, 5.5f, 11, 8, 6.3f, 10.5f);
                break;

            case Icon::List:
                for (int i = 0; i < 3; ++i)
                {
                    const float y = 4.0f + i * 4.0f;
                    p.Disc(2.8f, y, 1.2f);
                    p.Line(6, y, 14, y);
                }
                break;

            case Icon::Globe:
                p.Circle(8, 8, 6.2f);
                p.Ellipse(8, 8, 2.7f, 6.2f);
                p.Line(1.8f, 8, 14.2f, 8, 0.8f);
                p.Line(3, 4.5f, 13, 4.5f, 0.6f);
                p.Line(3, 11.5f, 13, 11.5f, 0.6f);
                break;

            case Icon::Shadow:
                p.Circle(8, 8, 6.0f);
                p.draw->PathArcTo(p.P(8, 8), p.U(6.0f), -3.14159265f * 0.5f, 3.14159265f * 0.5f, 20);
                p.draw->PathFillConvex(color);
                break;

            case Icon::Sky:
                p.Disc(5.5f, 9.5f, 3.2f);
                p.Disc(9.5f, 7.5f, 4.2f);
                p.Disc(12.4f, 10.2f, 2.6f);
                p.Fill(3.5f, 9.5f, 13.5f, 12.8f, 1.5f);
                break;

            case Icon::Fog:
                for (int i = 0; i < 3; ++i)
                {
                    const float y = 4.0f + i * 4.0f;
                    p.draw->PathClear();
                    for (int k = 0; k <= 12; ++k)
                    {
                        const float x = 1.5f + k * (13.0f / 12.0f);
                        p.draw->PathLineTo(p.P(x, y + std::sin(k * 0.9f + i) * 0.9f));
                    }
                    p.draw->PathStroke(p.Faded(1.0f - i * 0.25f), 0, p.thick);
                }
                break;

            case Icon::Sliders:
                p.Line(2, 4, 14, 4, 0.8f);
                p.Line(2, 8, 14, 8, 0.8f);
                p.Line(2, 12, 14, 12, 0.8f);
                p.Fill(9, 2.3f, 11.5f, 5.7f, 0.8f);
                p.Fill(4, 6.3f, 6.5f, 9.7f, 0.8f);
                p.Fill(10.5f, 10.3f, 13, 13.7f, 0.8f);
                break;

            case Icon::Hierarchy:
                p.Fill(1.5f, 2, 6.5f, 5.5f, 1.0f);
                p.Fill(7.5f, 7, 14.5f, 10, 1.0f, p.Faded(0.8f));
                p.Fill(7.5f, 11.8f, 14.5f, 14.8f, 1.0f, p.Faded(0.8f));
                p.Line(4, 5.5f, 4, 13.3f, 0.8f);
                p.Line(4, 8.5f, 7.5f, 8.5f, 0.8f);
                p.Line(4, 13.3f, 7.5f, 13.3f, 0.8f);
                break;

            case Icon::Inspector:
                p.Circle(8, 8, 6.3f);
                p.Disc(8, 4.8f, 1.2f);
                p.Fill(7, 7, 9, 12, 0.5f);
                break;

            case Icon::Console:
                p.Rect(1.5f, 2.5f, 14.5f, 13.5f, 1.5f);
                p.Line(4, 6, 6.8f, 8.2f);
                p.Line(6.8f, 8.2f, 4, 10.4f);
                p.Line(8, 10.6f, 12, 10.6f);
                break;

            case Icon::Eye:
            case Icon::EyeOff:
            {
                p.draw->PathClear();
                for (int i = 0; i <= 12; ++i)
                {
                    const float t = i / 12.0f;
                    p.draw->PathLineTo(p.P(1.5f + t * 13.0f, 8 - std::sin(t * 3.14159265f) * 4.6f));
                }
                for (int i = 12; i >= 0; --i)
                {
                    const float t = i / 12.0f;
                    p.draw->PathLineTo(p.P(1.5f + t * 13.0f, 8 + std::sin(t * 3.14159265f) * 4.6f));
                }
                p.draw->PathStroke(color, ImDrawFlags_Closed, p.thick);
                p.Disc(8, 8, 2.3f);

                if (icon == Icon::EyeOff)
                {
                    p.Line(2.5f, 13.5f, 13.5f, 2.5f, 1.1f);
                }
                break;
            }

            case Icon::Info:
                p.Disc(8, 8, 6.5f);
                p.Disc(8, 4.8f, 1.1f, Hole);
                p.Fill(7.1f, 7, 8.9f, 12, 0.4f, Hole);
                break;

            case Icon::Warning:
                p.Tri(8, 1.5f, 15, 14, 1, 14);
                p.Fill(7.1f, 5.5f, 8.9f, 10.3f, 0.4f, Hole);
                p.Disc(8, 12, 1.0f, Hole);
                break;

            case Icon::Error:
                p.Disc(8, 8, 6.5f);
                p.draw->AddLine(p.P(5.3f, 5.3f), p.P(10.7f, 10.7f), Hole, p.U(2.0f));
                p.draw->AddLine(p.P(10.7f, 5.3f), p.P(5.3f, 10.7f), Hole, p.U(2.0f));
                break;

            case Icon::TerrainRaise:
            {
                p.draw->PathArcTo(p.P(8, 14), p.U(6.0f), 3.14159265f, 2.0f * 3.14159265f, 16);
                p.draw->PathFillConvex(p.Faded(0.55f));
                p.Line(8, 9.5f, 8, 2.8f, 1.1f);
                p.ArrowHead(8, 1.5f, 0, -1, 3.0f);
                p.Line(1, 14.2f, 15, 14.2f, 0.8f);
                break;
            }

            case Icon::TerrainLower:
            {
                const ImVec2 ground[] = { {1, 6}, {4, 6}, {8, 12.5f}, {12, 6}, {15, 6} };
                p.Poly(ground, 5, false);
                p.Line(8, 1.5f, 8, 7.5f, 1.1f);
                p.ArrowHead(8, 8.8f, 0, 1, 3.0f);
                break;
            }

            case Icon::TerrainSmooth:
            {
                p.draw->PathClear();
                for (int k = 0; k <= 14; ++k)
                {
                    const float x = 1.5f + k * (13.0f / 14.0f);
                    p.draw->PathLineTo(p.P(x, 5.0f + ((k % 2) ? -2.0f : 2.0f)));
                }
                p.draw->PathStroke(p.Faded(0.55f), 0, p.thick);
                p.draw->PathClear();
                for (int k = 0; k <= 16; ++k)
                {
                    const float x = 1.5f + k * (13.0f / 16.0f);
                    p.draw->PathLineTo(p.P(x, 11.5f + std::sin(k * 0.4f) * 1.3f));
                }
                p.draw->PathStroke(color, 0, p.thick * 1.15f);
                break;
            }

            case Icon::TerrainFlatten:
            {
                const ImVec2 hill[] = { {1.5f, 14}, {5, 7}, {11, 7}, {14.5f, 14} };
                p.Poly(hill, 4, true, true, p.Faded(0.55f));
                p.Line(0.8f, 7, 15.2f, 7, 1.1f);
                p.ArrowHead(8, 4.6f, 0, 1, 2.2f);
                p.Line(8, 1.5f, 8, 4.0f);
                break;
            }

            case Icon::TerrainNoise:
            {
                const ImVec2 jag[] = { {1, 13}, {3, 8}, {4.5f, 10}, {6.5f, 4}, {8.5f, 9}, {10, 6.5f}, {12, 11}, {13.5f, 7}, {15, 13} };
                p.Poly(jag, 9, false);
                p.Line(1, 14, 15, 14, 0.8f);
                break;
            }

            case Icon::TerrainTerrace:
            {
                const ImVec2 steps[] = { {1, 14}, {1, 11}, {5, 11}, {5, 7.5f}, {9, 7.5f}, {9, 4}, {13, 4}, {13, 1.8f}, {15, 1.8f}, {15, 14} };
                p.Poly(steps, 10, true, true, p.Faded(0.55f));
                p.Poly(steps, 9, false);
                break;
            }

            case Icon::TerrainErode:
            {
                const ImVec2 hill[] = { {1, 14.5f}, {7, 3}, {13, 14.5f} };
                p.Poly(hill, 3, true, true, p.Faded(0.55f));
                p.Disc(12.5f, 4.0f, 1.4f, AccentBright);
                p.Tri(12.5f, 1.2f, 11.2f, 3.6f, 13.8f, 3.6f);
                p.Disc(14.2f, 9.5f, 1.1f, AccentBright);
                break;
            }

            case Icon::TerrainHole:
                p.Line(0.8f, 9, 15.2f, 9, 0.9f);
                p.Ellipse(8, 9, 5.5f, 2.6f, true);
                p.Ellipse(8, 9.6f, 4.0f, 1.7f, false);
                break;

            case Icon::TerrainPaint:
                p.Fill(2, 9.5f, 7, 14.5f, 1.0f, IM_COL32(110, 190, 90, 255));
                p.Fill(7, 9.5f, 12, 14.5f, 1.0f, IM_COL32(150, 120, 85, 255));
                p.Line(14.5f, 1.5f, 9.0f, 7.0f, 1.6f);
                p.Disc(7.6f, 8.3f, 2.0f);
                break;

            case Icon::TerrainRamp:
            {
                const ImVec2 wedge[] = { {1, 14}, {15, 14}, {15, 4} };
                p.Poly(wedge, 3, true, true, p.Faded(0.55f));
                p.Line(1, 14, 15, 4, 1.1f);
                p.Disc(1.8f, 13.4f, 1.3f);
                p.Disc(14.2f, 4.6f, 1.3f);
                break;
            }

            case Icon::TerrainFoliage:
            {
                // Pinheiro + tufo de grama.
                const ImVec2 top[] = { {6, 1}, {10, 6.5f}, {2, 6.5f} };
                const ImVec2 low[] = { {6, 4}, {11, 11}, {1, 11} };
                p.Poly(low, 3, true, true, IM_COL32(80, 170, 95, 255));
                p.Poly(top, 3, true, true, IM_COL32(110, 200, 120, 255));
                p.Fill(5.2f, 11, 6.8f, 14.5f, 0.0f, IM_COL32(150, 110, 75, 255));
                p.Line(11, 14.5f, 12, 9.5f, 0.9f);
                p.Line(13, 14.5f, 13.4f, 8.5f, 0.9f);
                p.Line(15, 14.5f, 14.6f, 10, 0.9f);
                p.Line(1, 14.6f, 15, 14.6f, 0.8f);
                break;
            }

            case Icon::Water:
            {
                for (int row = 0; row < 3; ++row)
                {
                    const float y = 4.0f + row * 4.0f;
                    ImVec2 wave[9];

                    for (int k = 0; k < 9; ++k)
                    {
                        const float x = 1.0f + k * 1.75f;
                        wave[k] = ImVec2(x, y + std::sin(k * 1.5708f) * 1.3f);
                    }

                    p.Poly(wave, 9, false, false, row == 0 ? AccentBright : 0);
                }

                break;
            }

            case Icon::Undo:
            case Icon::Redo:
            {
                const bool redo = icon == Icon::Redo;
                const float sx = redo ? -1.0f : 1.0f;
                auto X = [sx](float x) { return sx > 0 ? x : 16.0f - x; };
                p.Arc(X(9.0f), 9.0f, 4.5f, redo ? 3.14159265f * 0.0f - 0.2f : 3.14159265f * 1.0f + 0.2f, redo ? -3.14159265f * 1.0f : 3.14159265f * 2.0f);
                p.Line(X(4.5f), 9.0f, X(4.5f), 9.0f);
                p.ArrowHead(X(3.0f), 6.5f, -sx * 0.2f, 1.0f, 3.0f);
                break;
            }

            case Icon::Save:
                p.Rect(2.5f, 2.5f, 13.5f, 13.5f, 1.5f);
                p.Fill(5, 2.5f, 11, 6.5f, 0.5f);
                p.Fill(4.5f, 9, 11.5f, 13.5f, 0.5f, p.Faded(0.5f));
                break;

            case Icon::NewFile:
            {
                const ImVec2 page[] = { {3.5f, 1.5f}, {9.5f, 1.5f}, {12.5f, 4.5f}, {12.5f, 14.5f}, {3.5f, 14.5f} };
                p.Poly(page, 5, true);
                p.Line(8, 7, 8, 12.5f, 1.1f);
                p.Line(5.25f, 9.75f, 10.75f, 9.75f, 1.1f);
                break;
            }

            case Icon::Import:
                p.Line(8, 1.5f, 8, 9.5f, 1.2f);
                p.ArrowHead(8, 10.8f, 0, 1, 3.2f);
                p.Line(2.5f, 10, 2.5f, 14, 1.0f);
                p.Line(2.5f, 14, 13.5f, 14, 1.0f);
                p.Line(13.5f, 14, 13.5f, 10, 1.0f);
                break;

            case Icon::Build:
                p.IsoCube(false);
                p.Line(8, 8, 8, 14.6f);
                break;

            case Icon::Lock:
            case Icon::Unlock:
                p.Fill(3, 7.5f, 13, 14.5f, 1.5f);
                if (icon == Icon::Lock) p.Arc(8, 7.5f, 3.4f, 3.14159265f, 2.0f * 3.14159265f);
                else p.Arc(10.5f, 6.0f, 3.0f, 3.14159265f * 1.05f, 2.0f * 3.14159265f);
                p.Disc(8, 11, 1.2f, Hole);
                break;

            case Icon::Wireframe:
            {
                const ImVec2 top[] = { {8, 1.8f}, {14, 4.9f}, {8, 8}, {2, 4.9f} };
                p.Poly(top, 4, true);
                p.Line(2, 4.9f, 2, 11.4f); p.Line(14, 4.9f, 14, 11.4f); p.Line(8, 8, 8, 14.6f);
                p.Line(2, 11.4f, 8, 14.6f); p.Line(14, 11.4f, 8, 14.6f);
                p.Line(2, 4.9f, 14, 11.4f, 0.6f); p.Line(14, 4.9f, 2, 11.4f, 0.6f);
                break;
            }

            case Icon::Lit:
                p.Disc(8, 8, 5.5f, p.Faded(0.35f));
                p.Disc(6.6f, 6.6f, 3.0f);
                break;

            case Icon::ListView:
                for (int row = 0; row < 3; ++row)
                {
                    const float y = 3.5f + row * 4.5f;
                    p.Fill(2, y - 1, 4, y + 1, 0.4f);
                    p.Line(6, y, 14, y, 1.1f);
                }
                break;

            case Icon::GridView:
                p.Fill(2, 2, 7, 7, 1.0f); p.Fill(9, 2, 14, 7, 1.0f);
                p.Fill(2, 9, 7, 14, 1.0f); p.Fill(9, 9, 14, 14, 1.0f);
                break;

            case Icon::ArrowLeft:
                p.Line(13, 8, 4, 8, 1.2f);
                p.ArrowHead(2.8f, 8, -1, 0, 3.6f);
                break;

            case Icon::ArrowRight:
                p.Line(3, 8, 12, 8, 1.2f);
                p.ArrowHead(13.2f, 8, 1, 0, 3.6f);
                break;

            case Icon::ChevronRight:
            {
                const ImVec2 chevron[] = { {6, 3.5f}, {10.5f, 8}, {6, 12.5f} };
                p.Poly(chevron, 3, false);
                break;
            }

            case Icon::Tools:
                p.Line(3, 13, 10, 6, 1.6f);
                p.Circle(11, 5, 2.8f);
                p.Fill(9.8f, 1.2f, 12.2f, 4.2f, 0.0f, Hole);
                break;

            case Icon::Layout:
                p.Rect(1.5f, 2.5f, 14.5f, 13.5f, 1.2f);
                p.Line(6, 2.5f, 6, 13.5f);
                p.Line(6, 9.5f, 14.5f, 9.5f);
                break;

            case Icon::Trash:
                p.Line(2.5f, 4, 13.5f, 4, 1.1f);
                p.Line(6.5f, 4, 6.5f, 2.2f); p.Line(6.5f, 2.2f, 9.5f, 2.2f); p.Line(9.5f, 2.2f, 9.5f, 4);
                {
                    const ImVec2 bin[] = { {3.8f, 4.5f}, {12.2f, 4.5f}, {11.2f, 14.5f}, {4.8f, 14.5f} };
                    p.Poly(bin, 4, true);
                }
                p.Line(6.6f, 7, 6.9f, 12, 0.8f); p.Line(9.4f, 7, 9.1f, 12, 0.8f);
                break;

            case Icon::Copy:
                p.Rect(5, 5, 14, 14, 1.2f);
                p.Line(2, 11, 2, 2); p.Line(2, 2, 11, 2);
                break;

            case Icon::Pencil:
                p.Line(3, 13, 12, 4, 2.0f);
                p.Tri(1.8f, 14.2f, 2.4f, 11.6f, 4.4f, 13.6f);
                break;

            case Icon::Viewport:
                p.Rect(1.5f, 3, 14.5f, 13, 1.2f);
                p.Mountains(11.5f);
                p.Disc(11.5f, 6, 1.3f);
                break;

            case Icon::Keyboard:
                p.Rect(1.5f, 4, 14.5f, 12, 1.2f);
                for (int i = 0; i < 4; ++i) p.Fill(3.5f + i * 2.6f, 6, 4.9f + i * 2.6f, 7.4f, 0.3f);
                p.Fill(4.5f, 9.2f, 11.5f, 10.4f, 0.3f);
                break;

            case Icon::Palette:
                p.Circle(8, 8, 6);
                p.Disc(5.3f, 6.5f, 1.2f, IM_COL32(255, 92, 108, 255));
                p.Disc(8.2f, 4.8f, 1.2f, IM_COL32(61, 214, 140, 255));
                p.Disc(11, 6.6f, 1.2f, IM_COL32(0, 184, 255, 255));
                p.Disc(10.2f, 10.6f, 1.6f, Hole);
                break;

            case Icon::Check:
            {
                const ImVec2 mark[] = { {2.5f, 8.5f}, {6.3f, 12.2f}, {13.5f, 3.8f} };
                p.Poly(mark, 3, false);
                break;
            }

            case Icon::Star:
            {
                ImVec2 star[10];
                for (int i = 0; i < 10; ++i)
                {
                    const float a = -3.14159265f / 2.0f + i * 3.14159265f / 5.0f;
                    const float r = i % 2 == 0 ? 6.5f : 2.7f;
                    star[i] = p.P(8 + std::cos(a) * r, 8.4f + std::sin(a) * r);
                }
                p.draw->AddConcavePolyFilled(star, 10, color);
                break;
            }

            // ---- Mecanicas ----
            case Icon::Mechanic:   // peca de quebra-cabeca
                p.Fill(2.5f, 5.0f, 11.0f, 13.5f, 1.2f);
                p.Disc(6.75f, 4.2f, 2.0f);
                p.Disc(11.8f, 9.25f, 2.0f);
                p.Disc(2.6f, 9.25f, 1.6f, Hole);
                break;

            case Icon::Door:
                p.Rect(3.5f, 1.8f, 12.5f, 14.5f, 1.0f);
                p.Fill(5.2f, 3.4f, 10.8f, 14.5f, 0.6f);
                p.Disc(9.4f, 9.0f, 0.9f, Hole);
                break;

            case Icon::Hand:
                p.Fill(4.0f, 7.5f, 12.0f, 14.5f, 2.5f);
                p.Fill(4.0f, 4.5f, 5.8f, 9.0f, 0.9f);
                p.Fill(6.3f, 2.2f, 8.1f, 8.0f, 0.9f);
                p.Fill(8.6f, 2.8f, 10.4f, 8.0f, 0.9f);
                p.Fill(10.9f, 4.2f, 12.7f, 9.0f, 0.9f);
                break;

            case Icon::Coin:
                p.Disc(8, 8, 6.2f);
                p.Circle(8, 8, 4.2f);
                p.Fill(7.2f, 5.0f, 8.8f, 11.0f, 0.4f, Hole);
                break;

            case Icon::Bag:
                p.Fill(2.5f, 5.5f, 13.5f, 14.5f, 2.0f);
                p.Arc(8, 5.5f, 2.8f, 3.14159265f, 2.0f * 3.14159265f);
                p.Fill(5.5f, 8.5f, 10.5f, 9.6f, 0.3f, Hole);
                break;

            case Icon::Zone:
                for (int i = 0; i < 4; ++i)
                {
                    const float x0 = i % 2 == 0 ? 2.0f : 10.5f;
                    const float y0 = i < 2 ? 2.0f : 10.5f;
                    p.Line(x0, y0 + (i < 2 ? 0.0f : 3.5f), x0 + 3.5f, y0 + (i < 2 ? 0.0f : 3.5f));
                    p.Line(x0 + (i % 2 == 0 ? 0.0f : 3.5f), y0, x0 + (i % 2 == 0 ? 0.0f : 3.5f), y0 + 3.5f);
                }
                p.Disc(8, 8, 2.2f);
                break;

            case Icon::Power:
                p.Arc(8, 8.8f, 5.2f, -3.14159265f * 0.3f, 3.14159265f * 1.3f);
                p.Line(8, 2.0f, 8, 8.2f, 1.2f);
                break;

            case Icon::Link:
                p.Rect(1.8f, 5.8f, 9.0f, 10.2f, 2.2f);
                p.Rect(7.0f, 5.8f, 14.2f, 10.2f, 2.2f);
                break;

            case Icon::Heart:
                p.Disc(5.4f, 6.0f, 3.1f);
                p.Disc(10.6f, 6.0f, 3.1f);
                p.Tri(2.4f, 7.0f, 13.6f, 7.0f, 8.0f, 14.0f);
                break;

            case Icon::Enemy:   // carinha com chifres
                p.Disc(8, 9.0f, 5.2f);
                p.Tri(3.2f, 5.6f, 2.4f, 1.6f, 5.8f, 4.2f);
                p.Tri(12.8f, 5.6f, 13.6f, 1.6f, 10.2f, 4.2f);
                p.Disc(6.1f, 8.4f, 1.0f, Hole);
                p.Disc(9.9f, 8.4f, 1.0f, Hole);
                p.Fill(5.8f, 11.0f, 10.2f, 11.9f, 0.3f, Hole);
                break;

            case Icon::Damage:  // estrela de impacto
                p.Disc(8, 8, 3.4f);
                for (int k = 0; k < 6; ++k)
                {
                    const float a = static_cast<float>(k) * 1.0471976f - 1.5707963f;
                    const float b = 0.32f;
                    p.Tri(8 + std::cos(a) * 7.0f, 8 + std::sin(a) * 7.0f, 8 + std::cos(a - b) * 3.0f, 8 + std::sin(a - b) * 3.0f,
                          8 + std::cos(a + b) * 3.0f, 8 + std::sin(a + b) * 3.0f);
                }
                break;

            case Icon::Route:   // dois pontos ligados por um caminho
                p.Disc(3.2f, 12.6f, 2.0f);
                p.Disc(12.8f, 3.4f, 2.0f);
                p.Line(3.2f, 12.6f, 8.0f, 11.0f);
                p.Line(8.0f, 11.0f, 7.0f, 6.0f);
                p.Line(7.0f, 6.0f, 12.8f, 3.4f);
                break;

            case Icon::Player:   // bonequinho
                p.Disc(8, 3.4f, 2.2f);
                p.Fill(5.0f, 6.4f, 11.0f, 11.0f, 1.6f);
                p.Fill(5.4f, 10.0f, 7.6f, 15.0f, 0.8f);
                p.Fill(8.4f, 10.0f, 10.6f, 15.0f, 0.8f);
                p.Fill(2.6f, 6.8f, 4.6f, 11.0f, 0.8f);
                p.Fill(11.4f, 6.8f, 13.4f, 11.0f, 0.8f);
                break;

            case Icon::Brush:
                p.Line(13.5f, 2.5f, 7.5f, 8.5f, 1.6f);
                p.Disc(5.2f, 10.8f, 3.0f);
                p.Tri(2.2f, 13.8f, 3.0f, 10.2f, 5.8f, 13.0f);
                break;
            }
        }

        void IconText(Icon icon, ImU32 color)
        {
            const float size = ImGui::GetFontSize();
            const ImVec2 pos = ImGui::GetCursorScreenPos();
            ImGui::Dummy(ImVec2(size, ImGui::GetTextLineHeight()));
            DrawIcon(ImGui::GetWindowDrawList(), icon, ImVec2(pos.x, pos.y + (ImGui::GetTextLineHeight() - size) * 0.5f),
                     size, color ? color : Silver);
        }

        bool IconButton(Icon icon, const char* label, bool active, ImU32 iconColor)
        {
            const ImGuiStyle& style = ImGui::GetStyle();
            const float iconSize = ImGui::GetFontSize();
            const char* labelEnd = ImGui::FindRenderedTextEnd(label);
            const bool hasText = labelEnd != label;
            const ImVec2 textSize = ImGui::CalcTextSize(label, labelEnd);
            const float width = style.FramePadding.x * 2.0f + iconSize + (hasText ? style.ItemInnerSpacing.x + textSize.x : 0.0f);
            const float height = ImGui::GetFrameHeight();

            if (active)
            {
                ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::ColorConvertU32ToFloat4(AccentDark));
            }

            ImGui::PushID(label);
            const bool clicked = ImGui::Button("##icone", ImVec2(width, height));
            ImGui::PopID();

            if (active)
            {
                ImGui::PopStyleColor(2);
            }

            const ImVec2 min = ImGui::GetItemRectMin();
            const bool disabled = (ImGui::GetItemFlags() & ImGuiItemFlags_Disabled) != 0;
            ImDrawList* draw = ImGui::GetWindowDrawList();

            ImU32 color = iconColor ? iconColor : (active ? IM_COL32(255, 255, 255, 255) : Silver);

            if (disabled)
            {
                color = (color & 0x00FFFFFF) | (static_cast<ImU32>(ImGui::GetStyle().DisabledAlpha * 255.0f) << 24);
            }

            DrawIcon(draw, icon, ImVec2(min.x + style.FramePadding.x, min.y + (height - iconSize) * 0.5f), iconSize, color);

            if (hasText)
            {
                const ImU32 textColor = ImGui::GetColorU32(active ? ImVec4(1, 1, 1, 1) : ImGui::GetStyleColorVec4(ImGuiCol_Text));
                draw->AddText(ImVec2(min.x + style.FramePadding.x + iconSize + style.ItemInnerSpacing.x, min.y + style.FramePadding.y),
                              textColor, label, labelEnd);
            }

            return clicked;
        }

        void PushPrimary()
        {
            ImGui::PushStyleColor(ImGuiCol_Button, ImGui::ColorConvertU32ToFloat4(AccentDark));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::ColorConvertU32ToFloat4(Accent));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImGui::ColorConvertU32ToFloat4(AccentDark));
            // Texto escuro no ciano (contraste); branco no tema claro.
            ImGui::PushStyleColor(ImGuiCol_Text, current.palette.light ? ImVec4(1, 1, 1, 1) : ImVec4(0.016f, 0.055f, 0.086f, 1.0f));
        }

        void PopPrimary()
        {
            ImGui::PopStyleColor(4);
        }

        const char* IconGap()
        {
            // ~1 icone + espaco, em espacos da fonte (a DejaVu tem espaco de ~5 px).
            return "     ";
        }

        void TreeNodeIcon(ImVec2 cursor, Icon icon, ImU32 color, bool framed)
        {
            const ImGuiStyle& style = ImGui::GetStyle();
            const float size = ImGui::GetFontSize();
            const float textX = cursor.x + size + style.FramePadding.x * (framed ? 3.0f : 2.0f);
            const ImVec2 rectMin = ImGui::GetItemRectMin();
            const ImVec2 rectMax = ImGui::GetItemRectMax();
            const float y = (rectMin.y + rectMax.y) * 0.5f - size * 0.5f;
            DrawIcon(ImGui::GetWindowDrawList(), icon, ImVec2(textX, y), size, color);
        }

        bool DragVec3(const char* label, float v[3], float speed, float min, float max, const char* format, ImGuiSliderFlags flags)
        {
            const ImGuiStyle& style = ImGui::GetStyle();
            const float full = ImGui::CalcItemWidth();
            const ImVec2 start = ImGui::GetCursorScreenPos();

            const bool changed = ImGui::DragFloat3(label, v, speed, min, max, format, flags);

            // Mesma divisao de larguras que o ImGui usa (PushMultiItemsWidths).
            const float spacing = style.ItemInnerSpacing.x;
            const float one = std::max(1.0f, std::floor((full - spacing * 2.0f) / 3.0f));
            const float height = ImGui::GetFrameHeight();
            const ImU32 colors[3] = { IM_COL32(226, 70, 70, 255), IM_COL32(95, 200, 85, 255), IM_COL32(60, 135, 255, 255) };
            ImDrawList* draw = ImGui::GetWindowDrawList();

            for (int i = 0; i < 3; ++i)
            {
                const float x = start.x + (one + spacing) * static_cast<float>(i);
                draw->AddRectFilled(ImVec2(x, start.y), ImVec2(x + 3.0f, start.y + height), colors[i],
                                    style.FrameRounding, ImDrawFlags_RoundCornersLeft);
            }

            return changed;
        }

        void WindowIcon(Icon icon, ImU32 color)
        {
            ImGuiWindow* window = ImGui::GetCurrentWindow();

            if (!window)
            {
                return;
            }

            const ImGuiStyle& style = ImGui::GetStyle();
            const float size = ImGui::GetFontSize();

            // Encaixada: desenha na aba, na lista de desenho da janela que
            // segura as abas (fica por baixo de menus e popups).
            if (window->DockIsActive && window->DockNode && window->DockNode->TabBar && window->DockNode->HostWindow)
            {
                ImGuiTabBar* bar = window->DockNode->TabBar;
                const ImGuiTabItem* tab = ImGui::TabBarFindTabByID(bar, window->TabId);

                if (!tab || window->DockNode->IsHiddenTabBar() || window->DockNode->IsNoTabBar())
                {
                    return;
                }

                const float x = bar->BarRect.Min.x + tab->Offset - bar->ScrollingAnim + style.FramePadding.x;
                const float y = (bar->BarRect.Min.y + bar->BarRect.Max.y) * 0.5f - size * 0.5f + 1.0f;

                if (x + size > bar->BarRect.Max.x)
                {
                    return;
                }

                ImDrawList* draw = window->DockNode->HostWindow->DrawList;
                draw->PushClipRect(bar->BarRect.Min, bar->BarRect.Max, false);
                const bool selected = bar->SelectedTabId == window->TabId;
                DrawIcon(draw, icon, ImVec2(x, y), size, selected ? color : ((color & 0x00FFFFFF) | 0x99000000));
                draw->PopClipRect();
                return;
            }

            // Solta: na barra de titulo.
            if (!(window->Flags & ImGuiWindowFlags_NoTitleBar))
            {
                const ImRect title = window->TitleBarRect();
                ImDrawList* draw = window->DrawList;
                draw->PushClipRect(title.Min, title.Max, false);
                DrawIcon(draw, icon, ImVec2(title.Min.x + style.FramePadding.x, (title.Min.y + title.Max.y - size) * 0.5f), size, color);
                draw->PopClipRect();
            }
        }

        bool SearchField(const char* id, char* buffer, size_t size, const char* hint, float width)
        {
            const ImGuiStyle& style = ImGui::GetStyle();
            const float iconSize = ImGui::GetFontSize() - 2.0f;
            const ImVec2 start = ImGui::GetCursorScreenPos();

            ImGui::SetNextItemWidth(width);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(style.FramePadding.x + iconSize + 6.0f, style.FramePadding.y));
            const bool changed = ImGui::InputTextWithHint(id, hint, buffer, size);
            ImGui::PopStyleVar();

            const float height = ImGui::GetFrameHeight();
            DrawIcon(ImGui::GetWindowDrawList(), Icon::Search, ImVec2(start.x + style.FramePadding.x, start.y + (height - iconSize) * 0.5f),
                     iconSize, buffer[0] ? AccentBright : Muted);

            // X para limpar.
            if (buffer[0])
            {
                ImGui::SameLine(0.0f, 0.0f);
                ImGui::SetCursorScreenPos(ImVec2(start.x + width - height, start.y));
                ImGui::PushID(id);

                if (ImGui::InvisibleButton("##limpar", ImVec2(height, height)))
                {
                    buffer[0] = '\0';
                    ImGui::PopID();
                    return true;
                }

                const ImU32 xColor = ImGui::IsItemHovered() ? Silver : Muted;
                const ImVec2 c(start.x + width - height * 0.5f, start.y + height * 0.5f);
                const float r = height * 0.18f;
                ImGui::GetWindowDrawList()->AddLine(ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), xColor, 1.6f);
                ImGui::GetWindowDrawList()->AddLine(ImVec2(c.x + r, c.y - r), ImVec2(c.x - r, c.y + r), xColor, 1.6f);
                ImGui::PopID();
            }

            return changed;
        }

        namespace
        {
            // Minuscula e sem acento (UTF-8 latino comum) para comparar.
            std::string Fold(const char* text)
            {
                std::string out;

                for (const unsigned char* p = reinterpret_cast<const unsigned char*>(text); *p; ++p)
                {
                    if (*p == 0xC3 && p[1])
                    {
                        const unsigned char c = static_cast<unsigned char>(p[1] | 0x20); // maiuscula -> minuscula
                        ++p;
                        char base = '?';
                        if (c >= 0xA0 && c <= 0xA5) base = 'a';
                        else if (c == 0xA7) base = 'c';
                        else if (c >= 0xA8 && c <= 0xAB) base = 'e';
                        else if (c >= 0xAC && c <= 0xAF) base = 'i';
                        else if (c == 0xB1) base = 'n';
                        else if (c >= 0xB2 && c <= 0xB6) base = 'o';
                        else if (c >= 0xB9 && c <= 0xBC) base = 'u';
                        out += base;
                        continue;
                    }

                    out += static_cast<char>(std::tolower(*p));
                }

                return out;
            }
        }

        bool Matches(const char* text, const char* filter)
        {
            if (!filter || !filter[0])
            {
                return true;
            }

            return Fold(text).find(Fold(filter)) != std::string::npos;
        }

        bool SectionHeader(Icon icon, const char* label, ImGuiTreeNodeFlags flags)
        {
            const ImVec2 cursor = ImGui::GetCursorScreenPos();
            const std::string text = std::string(IconGap()) + label + "###" + label;

            if (boldFont)
            {
                ImGui::PushFont(boldFont, 0.0f);
            }

            // Cabecalho discreto (painel secundario) com uma linha ciano a esquerda.
            const VxPalette& pal = current.palette;
            ImGui::PushStyleColor(ImGuiCol_Header, ImGui::ColorConvertU32ToFloat4(Color(pal.panelAlt)));
            ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImGui::ColorConvertU32ToFloat4(Color(pal.panelAlt.Mix(pal.text, 0.06f))));
            ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImGui::ColorConvertU32ToFloat4(Color(pal.panelAlt.Mix(pal.accent, 0.18f))));
            const bool open = ImGui::CollapsingHeader(text.c_str(), flags);
            ImGui::PopStyleColor(3);

            if (boldFont)
            {
                ImGui::PopFont();
            }

            const ImVec2 min = ImGui::GetItemRectMin();
            const ImVec2 max = ImGui::GetItemRectMax();
            ImGui::GetWindowDrawList()->AddRectFilled(min, ImVec2(min.x + 2.0f, max.y), open ? Accent : Border);
            TreeNodeIcon(cursor, icon, Accent, true);
            return open;
        }
    }
}
