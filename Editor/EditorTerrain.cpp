// Modo terreno do editor: barra de ferramentas sobre a cena, pinceis,
// atalhos, contorno do pincel e o inspetor do terreno (camadas, relevo).

#include "EditorApp.h"
#include "EditorTheme.h"

#include <SDL3_image/SDL_image.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>

namespace VertexEditor
{
    namespace
    {
        using Brush = Vertex::Terrain::Brush;

        struct ToolInfo
        {
            Brush brush;
            Theme::Icon icon;
            const char* name;
            const char* help;
            const char* key;
        };

        // Ordem da barra (e dos atalhos 1 a 0).
        const ToolInfo Tools[] = {
            { Brush::Raise,   Theme::Icon::TerrainRaise,   "Subir",    "Levanta o chão (Ctrl: desce)", "1" },
            { Brush::Lower,   Theme::Icon::TerrainLower,   "Descer",   "Afunda o chão (Ctrl: sobe)", "2" },
            { Brush::Smooth,  Theme::Icon::TerrainSmooth,  "Suavizar", "Arredonda e alisa (ou segure Shift com qualquer pincel)", "3" },
            { Brush::Flatten, Theme::Icon::TerrainFlatten, "Nivelar",  "Deixa na altura de onde o traço começou", "4" },
            { Brush::Ramp,    Theme::Icon::TerrainRamp,    "Rampa",    "Arraste de um ponto a outro: estrada reta", "5" },
            { Brush::Noise,   Theme::Icon::TerrainNoise,   "Ruído",    "Rugosidade natural (Ctrl: inverte)", "6" },
            { Brush::Terrace, Theme::Icon::TerrainTerrace, "Terraços", "Degraus de altura fixa", "7" },
            { Brush::Erode,   Theme::Icon::TerrainErode,   "Erosão",   "A terra escorre morro abaixo (aparência natural)", "8" },
            { Brush::Hole,    Theme::Icon::TerrainHole,    "Buraco",   "Abre um buraco no terreno (Ctrl: tapa)", "9" },
            { Brush::Paint,   Theme::Icon::TerrainPaint,   "Pintar",   "Pinta a camada de textura escolhida (Ctrl: apaga)", "0" },
            { Brush::Foliage, Theme::Icon::TerrainFoliage, "Folhagem", "Planta grama, árvores e pedras (Ctrl: arranca)", "-" },
        };

        constexpr int ToolCount = static_cast<int>(sizeof(Tools) / sizeof(Tools[0]));
        constexpr float ToolButton = 34.0f;
        constexpr float ToolGap = 3.0f;
        constexpr float ToolPad = 5.0f;

        // Separadores depois destes indices (grupos da barra).
        bool GapAfter(int index)
        {
            return index == 4 || index == 7 || index == 8;
        }

        const ToolInfo* FindTool(int brush)
        {
            for (const ToolInfo& tool : Tools)
            {
                if (static_cast<int>(tool.brush) == brush) return &tool;
            }

            return &Tools[0];
        }

        ImU32 ToolColor(int brush, bool invert)
        {
            switch (static_cast<Brush>(brush))
            {
            case Brush::Raise:   return invert ? IM_COL32(255, 120, 95, 255) : IM_COL32(120, 235, 140, 255);
            case Brush::Lower:   return invert ? IM_COL32(120, 235, 140, 255) : IM_COL32(255, 120, 95, 255);
            case Brush::Smooth:
            case Brush::Erode:   return IM_COL32(120, 190, 255, 255);
            case Brush::Flatten:
            case Brush::Terrace: return IM_COL32(255, 212, 95, 255);
            case Brush::Hole:    return invert ? IM_COL32(120, 235, 140, 255) : IM_COL32(255, 95, 95, 255);
            case Brush::Ramp:    return IM_COL32(255, 160, 70, 255);
            case Brush::Paint:   return invert ? IM_COL32(255, 140, 120, 255) : IM_COL32(240, 240, 255, 255);
            case Brush::Foliage: return invert ? IM_COL32(255, 140, 120, 255) : IM_COL32(130, 230, 120, 255);
            default:             return IM_COL32(230, 235, 245, 255);
            }
        }

        // Le uma imagem do projeto como RGBA (para mascara e alturas).
        bool LoadImageRGBA(const std::string& path, std::vector<unsigned char>& pixels, int& width, int& height)
        {
            SDL_Surface* loaded = IMG_Load(path.c_str());
            SDL_Surface* rgba = loaded ? SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_RGBA32) : nullptr;

            if (!rgba)
            {
                if (loaded) SDL_DestroySurface(loaded);
                return false;
            }

            width = rgba->w;
            height = rgba->h;
            pixels.resize(static_cast<size_t>(width) * static_cast<size_t>(height) * 4);

            for (int row = 0; row < height; ++row)
            {
                std::memcpy(&pixels[static_cast<size_t>(row) * static_cast<size_t>(width) * 4],
                            static_cast<const unsigned char*>(rgba->pixels) + static_cast<size_t>(row) * static_cast<size_t>(rgba->pitch),
                            static_cast<size_t>(width) * 4);
            }

            SDL_DestroySurface(rgba);
            SDL_DestroySurface(loaded);
            return true;
        }

        // Arquivo arrastado do painel Assets (mesmo nome usado la).
        std::string AcceptAsset()
        {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("VTX_ASSET"))
            {
                return std::string(static_cast<const char*>(payload->Data));
            }

            return std::string();
        }

        std::string FileName(const std::string& path)
        {
            const size_t slash = path.find_last_of("/\\");
            return slash == std::string::npos ? path : path.substr(slash + 1);
        }
    }

    int EditorApp::TerrainToolCount()
    {
        return ToolCount;
    }

    int EditorApp::TerrainToolBrush(int index)
    {
        return static_cast<int>(Tools[std::clamp(index, 0, ToolCount - 1)].brush);
    }

    const char* EditorApp::TerrainToolKey(int index)
    {
        return Tools[std::clamp(index, 0, ToolCount - 1)].key;
    }

    const char* EditorApp::TerrainToolName(int tool)
    {
        return FindTool(tool)->name;
    }

    bool EditorApp::TerrainModeActive() const
    {
        const Vertex::GameObject* object = const_cast<EditorApp*>(this)->GetSelected();
        return terrainSculpt && object && object->HasTerrain() && !IsPlaying();
    }

    void EditorApp::SetTerrainMode(bool on)
    {
        terrainSculpt = on;
        sculpting = false;
        rampDragging = false;

        if (on)
        {
            std::cout << "Modo terreno: escolha um pincel na barra da cena (1 a 0 e -), [ ] muda o tamanho, Esc sai.\n";
        }
    }

    int EditorApp::EffectiveTerrainTool() const
    {
        // Shift com um pincel de relevo: suaviza (como na Unity e na Unreal).
        const Brush tool = static_cast<Brush>(terrainBrush);
        const bool sculptTool = tool != Brush::Paint && tool != Brush::Hole && tool != Brush::Ramp && tool != Brush::Foliage;
        return ImGui::GetIO().KeyShift && sculptTool ? static_cast<int>(Brush::Smooth) : terrainBrush;
    }

    EditorApp::ScreenRect EditorApp::TerrainToolbarRect() const
    {
        float height = ToolPad * 2.0f;

        for (int i = 0; i < ToolCount; ++i)
        {
            height += ToolButton + (i + 1 < ToolCount ? ToolGap : 0.0f) + (GapAfter(i) ? 6.0f : 0.0f);
        }

        height += 6.0f + ToolButton; // botao de sair
        const float x = viewX + 8.0f;
        const float y = viewY + 8.0f;
        return ScreenRect{ x, y, x + ToolButton + ToolPad * 2.0f, y + height };
    }

    // Raio contra o terreno: anda pelo raio ate passar para baixo do chao.
    bool EditorApp::RayTerrain(const Vertex::GameObject& object, const Vertex::Vector3& origin,
                               const Vertex::Vector3& direction, Vertex::Vector3& hit) const
    {
        const float step = std::max(object.GetTerrain().Spacing() * 0.5f, 0.05f);
        Vertex::Vector3 previous = origin;
        float ground = 0.0f;
        bool wasAbove = !object.GetTerrainHeight(origin.x, origin.z, ground) || origin.y > ground;

        for (float t = step; t < 3000.0f; t += step)
        {
            const Vertex::Vector3 point = origin + direction * t;

            if (object.GetTerrainHeight(point.x, point.z, ground))
            {
                if (point.y <= ground && wasAbove)
                {
                    // Refina entre o ponto de cima e o de baixo.
                    Vertex::Vector3 a = previous;
                    Vertex::Vector3 b = point;

                    for (int i = 0; i < 12; ++i)
                    {
                        const Vertex::Vector3 middle = (a + b) * 0.5f;
                        float h = 0.0f;
                        object.GetTerrainHeight(middle.x, middle.z, h);
                        (middle.y > h ? a : b) = middle;
                    }

                    hit = (a + b) * 0.5f;
                    return true;
                }

                wasAbove = point.y > ground;
            }

            previous = point;
        }

        return false;
    }

    void EditorApp::UpdateTerrainSculpt(float deltaTime, float mouseX, float mouseY, bool viewHovered)
    {
        brushHover = false;
        Vertex::GameObject* object = GetSelected();

        if (!TerrainModeActive())
        {
            sculpting = false;
            rampDragging = false;
            return;
        }

        // Em cima da barra de ferramentas o mouse e da barra.
        const ScreenRect bar = TerrainToolbarRect();
        const bool overBar = mouseX >= bar.x0 && mouseX <= bar.x1 && mouseY >= bar.y0 && mouseY <= bar.y1;

        Vertex::Vector3 origin;
        Vertex::Vector3 direction;
        Vertex::Vector3 hit;

        if (overBar || !viewHovered || !ScreenRay(mouseX, mouseY, origin, direction) || !RayTerrain(*object, origin, direction, hit))
        {
            if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
            {
                sculpting = false;
                rampDragging = false;
            }

            return;
        }

        brushHover = true;
        brushPoint = hit;

        Vertex::Terrain& terrain = object->GetTerrain();
        const Vertex::Vector3 position = object->GetWorldPosition();
        const Vertex::Vector3 scale = object->GetWorldScale();
        const float sx = std::fabs(scale.x) > 1e-6f ? scale.x : 1.0f;
        const float sy = std::fabs(scale.y) > 1e-6f ? scale.y : 1.0f;
        const float sz = std::fabs(scale.z) > 1e-6f ? scale.z : 1.0f;
        const float localX = (hit.x - position.x) / sx;
        const float localZ = (hit.z - position.z) / sz;
        const ImGuiIO& io = ImGui::GetIO();
        const int tool = EffectiveTerrainTool();

        // ---- Rampa: arrasta de um ponto a outro e solta ----
        if (static_cast<Brush>(terrainBrush) == Brush::Ramp)
        {
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            {
                rampDragging = true;
                rampStart = hit;
            }

            if (rampDragging && ImGui::IsMouseReleased(ImGuiMouseButton_Left))
            {
                rampDragging = false;
                const Vertex::Vector3 a((rampStart.x - position.x) / sx, (rampStart.y - position.y) / sy, (rampStart.z - position.z) / sz);
                const Vertex::Vector3 b(localX, (hit.y - position.y) / sy, localZ);

                if ((a - b).Length() > terrain.Spacing())
                {
                    RecordUndo("Terreno: rampa");
                    terrain.ApplyRamp(a, b, rampWidth / std::fabs(sx), brushFalloff);
                    object->RebuildTerrainMesh();
                }
            }

            return;
        }

        // ---- Folhagem: planta (ou arranca com Ctrl) enquanto segura ----
        if (static_cast<Brush>(tool) == Brush::Foliage)
        {
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            {
                sculpting = true;
                RecordUndo(io.KeyCtrl ? "Folhagem: arrancar" : "Folhagem: plantar");

                if (terrain.foliageTypes.empty())
                {
                    std::cout << "Aviso: escolha o que plantar em Inspetor > Terreno > Folhagem (+ Folhagem).\n";
                }
            }

            if (sculpting && ImGui::IsMouseDown(ImGuiMouseButton_Left))
            {
                const float radius = brushRadius / std::fabs(sx);
                foliageType = std::clamp(foliageType, 0, std::max(static_cast<int>(terrain.foliageTypes.size()) - 1, 0));

                if (io.KeyCtrl)
                {
                    // Shift+Ctrl arranca de todos os tipos.
                    terrain.EraseFoliage(io.KeyShift ? -1 : foliageType, localX, localZ, radius);
                }
                else if (!terrain.foliageTypes.empty())
                {
                    const float amount = std::clamp(brushStrength * std::min(deltaTime, 0.05f) * 0.5f, 0.02f, 1.0f);
                    terrain.PaintFoliage(foliageType, localX, localZ, radius, amount, foliageSeed++);
                }

                dirty = true;
            }
            else if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
            {
                sculpting = false;
            }

            return;
        }

        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        {
            RecordUndo(std::string("Terreno: ") + TerrainToolName(tool));
            sculpting = true;
            flattenTarget = terrain.maxHeight > 0.0f ? terrain.HeightAt(localX, localZ) / terrain.maxHeight : 0.0f;

            if (static_cast<Brush>(tool) == Brush::Paint && terrain.layers.empty())
            {
                std::cout << "Aviso: o terreno ainda nao tem camadas. Adicione uma em Inspetor > Terreno > Camadas.\n";
            }
        }

        if (sculpting && ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            Vertex::Terrain::BrushSettings settings;
            settings.radius = brushRadius / std::fabs(sx);
            settings.strength = brushStrength;
            settings.falloff = brushFalloff;
            settings.square = brushSquare;
            settings.rotation = brushRotation;
            settings.mask = brushMask.IsValid() ? &brushMask : nullptr;
            settings.flattenTarget01 = flattenTarget;
            settings.terraceStep = terraceStep;
            settings.noiseScale = noiseScale;
            settings.noiseSeed = static_cast<unsigned int>(noiseSeed);
            settings.paintLayer = paintLayer;
            settings.invert = io.KeyCtrl;

            terrain.ApplyBrush(static_cast<Brush>(tool), localX, localZ, settings, std::min(deltaTime, 0.05f));

            // Pintar nao muda a forma (so a imagem do chao).
            if (static_cast<Brush>(tool) != Brush::Paint)
            {
                object->RebuildTerrainMesh();
            }

            dirty = true;
        }
        else if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            sculpting = false;
        }
    }

    void EditorApp::DrawTerrainOverlay(bool viewHovered)
    {
        Vertex::GameObject* object = GetSelected();

        if (!TerrainModeActive() || !object)
        {
            return;
        }

        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->PushClipRect(ImVec2(viewX, viewY), ImVec2(viewX + viewWidth, viewY + viewHeight), true);
        const bool invert = ImGui::GetIO().KeyCtrl;
        const int tool = EffectiveTerrainTool();
        const ImU32 color = ToolColor(tool, invert);

        // ---- Contorno do pincel, deitado no relevo ----
        auto groundPoint = [&](float x, float z, ImVec2& out)
        {
            float y = brushPoint.y;
            object->GetTerrainHeight(x, z, y);
            return ProjectToView(Vertex::Vector3(x, y + 0.04f, z), out.x, out.y);
        };

        auto outline = [&](const std::vector<ImVec2>& points, ImU32 lineColor, float thickness, bool closed)
        {
            if (points.size() < 2) return;
            // Sombra escura por baixo: aparece em chao claro e escuro.
            draw->AddPolyline(points.data(), static_cast<int>(points.size()), IM_COL32(0, 0, 0, 150), closed ? ImDrawFlags_Closed : 0, thickness + 2.5f);
            draw->AddPolyline(points.data(), static_cast<int>(points.size()), lineColor, closed ? ImDrawFlags_Closed : 0, thickness);
        };

        auto shapePoints = [&](float radius, std::vector<ImVec2>& points)
        {
            points.clear();
            const bool square = brushSquare || brushMask.IsValid();
            const float angle = brushRotation * 3.14159265f / 180.0f;
            const int segments = 72;

            for (int k = 0; k < segments; ++k)
            {
                float u;
                float v;

                if (square)
                {
                    // Perimetro do quadrado, girado.
                    const float t = static_cast<float>(k) / segments * 4.0f;
                    const int side = static_cast<int>(t);
                    const float f = (t - static_cast<float>(side)) * 2.0f - 1.0f;
                    u = side == 0 ? f : (side == 1 ? 1.0f : (side == 2 ? -f : -1.0f));
                    v = side == 0 ? -1.0f : (side == 1 ? f : (side == 2 ? 1.0f : -f));
                }
                else
                {
                    const float a = 6.2831853f * static_cast<float>(k) / segments;
                    u = std::cos(a);
                    v = std::sin(a);
                }

                const float dx = (u * std::cos(angle) - v * std::sin(angle)) * radius;
                const float dz = (u * std::sin(angle) + v * std::cos(angle)) * radius;
                ImVec2 screen;

                if (groundPoint(brushPoint.x + dx, brushPoint.z + dz, screen))
                {
                    points.push_back(screen);
                }
            }
        };

        std::vector<ImVec2> points;

        if (rampDragging)
        {
            // Faixa da rampa: do ponto inicial ate o mouse.
            const Vertex::Vector3 delta = brushPoint - rampStart;
            Vertex::Vector3 side(-delta.z, 0.0f, delta.x);
            side = side.Length() > 1e-4f ? side.Normalized() * (rampWidth * 0.5f) : Vertex::Vector3(rampWidth * 0.5f, 0.0f, 0.0f);
            const Vertex::Vector3 corners[] = { rampStart + side, brushPoint + side, brushPoint - side, rampStart - side };
            std::vector<ImVec2> band;

            for (const Vertex::Vector3& corner : corners)
            {
                ImVec2 screen;
                if (ProjectToView(corner, screen.x, screen.y)) band.push_back(screen);
            }

            outline(band, color, 2.5f, true);
            ImVec2 a;
            ImVec2 b;

            if (ProjectToView(rampStart, a.x, a.y) && ProjectToView(brushPoint, b.x, b.y))
            {
                draw->AddLine(a, b, IM_COL32(0, 0, 0, 150), 4.0f);
                draw->AddLine(a, b, color, 1.5f);
                draw->AddCircleFilled(a, 5.0f, color);
                draw->AddCircleFilled(b, 5.0f, color);
            }
        }
        else if (brushHover)
        {
            const float radius = static_cast<Brush>(terrainBrush) == Brush::Ramp ? rampWidth * 0.5f : brushRadius;
            shapePoints(radius, points);
            outline(points, color, 2.5f, true);

            // Circulo de dentro: ate onde o pincel tem forca total.
            const float inner = radius * (1.0f - std::clamp(brushFalloff, 0.0f, 1.0f));

            if (inner > radius * 0.08f && inner < radius * 0.97f)
            {
                shapePoints(inner, points);
                draw->AddPolyline(points.data(), static_cast<int>(points.size()), (color & 0x00FFFFFF) | 0x99000000, ImDrawFlags_Closed, 1.3f);
            }

            ImVec2 center;

            if (ProjectToView(brushPoint, center.x, center.y))
            {
                draw->AddCircleFilled(center, 4.5f, IM_COL32(0, 0, 0, 160));
                draw->AddCircleFilled(center, 3.0f, color);
            }
        }

        // ---- Barra de ferramentas (icones) ----
        const ScreenRect bar = TerrainToolbarRect();
        draw->AddRectFilled(ImVec2(bar.x0, bar.y0), ImVec2(bar.x1, bar.y1), IM_COL32(8, 12, 20, 225), 8.0f);
        draw->AddRect(ImVec2(bar.x0, bar.y0), ImVec2(bar.x1, bar.y1), IM_COL32(60, 75, 95, 200), 8.0f);
        float y = bar.y0 + ToolPad;
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        const bool mouseOnBar = mouse.x >= bar.x0 && mouse.x <= bar.x1 && mouse.y >= bar.y0 && mouse.y <= bar.y1;

        auto toolButton = [&](const char* id, Theme::Icon icon, bool active, ImU32 iconColor, const char* tooltip) -> bool
        {
            const ImVec2 min(bar.x0 + ToolPad, y);
            const ImVec2 max(min.x + ToolButton, min.y + ToolButton);
            ImGui::SetCursorScreenPos(min);
            ImGui::PushID(id);
            const bool clicked = ImGui::InvisibleButton("##ferramenta", ImVec2(ToolButton, ToolButton));
            const bool hovered = ImGui::IsItemHovered();
            ImGui::PopID();

            if (active)
            {
                draw->AddRectFilled(min, max, Theme::AccentDark, 6.0f);
                draw->AddRect(min, max, Theme::AccentBright, 6.0f, 0, 1.5f);
            }
            else if (hovered)
            {
                draw->AddRectFilled(min, max, IM_COL32(40, 52, 72, 255), 6.0f);
            }

            const float iconSize = 20.0f;
            Theme::DrawIcon(draw, icon, ImVec2(min.x + (ToolButton - iconSize) * 0.5f, min.y + (ToolButton - iconSize) * 0.5f), iconSize,
                            active ? IM_COL32(255, 255, 255, 255) : iconColor);

            if (hovered)
            {
                ImGui::SetTooltip("%s", tooltip);
            }

            y += ToolButton + ToolGap;
            return clicked;
        };

        for (int i = 0; i < ToolCount; ++i)
        {
            const ToolInfo& info = Tools[i];
            char tooltip[160];
            std::snprintf(tooltip, sizeof(tooltip), "%s  (%s)\n%s", info.name, info.key, info.help);

            if (toolButton(info.name, info.icon, terrainBrush == static_cast<int>(info.brush), IM_COL32(205, 212, 224, 255), tooltip))
            {
                terrainBrush = static_cast<int>(info.brush);
                rampDragging = false;
            }

            if (GapAfter(i))
            {
                draw->AddLine(ImVec2(bar.x0 + 8.0f, y + 1.0f), ImVec2(bar.x1 - 8.0f, y + 1.0f), IM_COL32(60, 75, 95, 200), 1.0f);
                y += 6.0f;
            }
        }

        draw->AddLine(ImVec2(bar.x0 + 8.0f, y + 1.0f), ImVec2(bar.x1 - 8.0f, y + 1.0f), IM_COL32(60, 75, 95, 200), 1.0f);
        y += 6.0f;

        if (toolButton("sair", Theme::Icon::Error, false, IM_COL32(160, 170, 185, 255), "Sair do modo terreno  (Esc)"))
        {
            SetTerrainMode(false);
        }

        // ---- Ajuda embaixo: pincel atual e atalhos ----
        const Brush current = static_cast<Brush>(tool);
        char line[256];

        if (static_cast<Brush>(terrainBrush) == Brush::Ramp)
        {
            std::snprintf(line, sizeof(line), "Rampa  ·  largura %.1f m  ·  arraste de um ponto a outro  ·  Esc sai", rampWidth);
        }
        else
        {
            const char* layerName = "";
            std::string layerText;

            if (current == Brush::Foliage)
            {
                const Vertex::Terrain& terrain = object->GetTerrain();

                if (foliageType >= 0 && foliageType < static_cast<int>(terrain.foliageTypes.size()))
                {
                    layerText = "  ·  " + terrain.foliageTypes[static_cast<size_t>(foliageType)].name + "  ·  " +
                                std::to_string(terrain.FoliageCount(-1)) + " plantas";
                }
                else
                {
                    layerText = "  ·  nada para plantar (Inspetor > Terreno > Folhagem)";
                }

                layerName = layerText.c_str();
            }
            else if (current == Brush::Paint)
            {
                const Vertex::Terrain& terrain = object->GetTerrain();

                if (paintLayer >= 0 && paintLayer < static_cast<int>(terrain.layers.size()))
                {
                    layerText = "  ·  camada " + std::to_string(paintLayer + 1) + ": " +
                                (terrain.layers[static_cast<size_t>(paintLayer)].texture.empty() ? std::string("(cor)") : FileName(terrain.layers[static_cast<size_t>(paintLayer)].texture));
                }
                else
                {
                    layerText = "  ·  sem camadas (Inspetor > Terreno > Camadas)";
                }

                layerName = layerText.c_str();
            }

            if (current == Brush::Foliage)
            {
                std::snprintf(line, sizeof(line), "%s%s  ·  raio %.1f m  [ ]  ·  rapidez %.1f  Shift+[ ]  ·  Ctrl arranca  ·  Esc sai",
                              TerrainToolName(tool), layerName, brushRadius, brushStrength);
            }
            else
            {
                std::snprintf(line, sizeof(line), "%s%s  ·  raio %.1f m  [ ]  ·  força %.1f  Shift+[ ]  ·  Shift suaviza  ·  Ctrl inverte  ·  Esc sai",
                              TerrainToolName(tool), layerName, brushRadius, brushStrength);
            }
        }

        const ImVec2 textSize = ImGui::CalcTextSize(line);
        const ImVec2 hudMin(viewX + 8.0f, viewY + viewHeight - textSize.y - 18.0f);
        draw->AddRectFilled(hudMin, ImVec2(hudMin.x + textSize.x + 20.0f, hudMin.y + textSize.y + 10.0f), IM_COL32(8, 12, 20, 210), 6.0f);
        draw->AddCircleFilled(ImVec2(hudMin.x + 9.0f, hudMin.y + 5.0f + textSize.y * 0.5f), 3.5f, color);
        draw->AddText(ImVec2(hudMin.x + 16.0f, hudMin.y + 5.0f), IM_COL32(225, 230, 240, 255), line);

        draw->PopClipRect();
        (void)viewHovered;
        (void)mouseOnBar;
    }

    void EditorApp::LoadBrushMask(const std::string& asset)
    {
        std::vector<unsigned char> pixels;
        int width = 0;
        int height = 0;

        if (asset.empty())
        {
            brushMask = Vertex::Terrain::BrushMask();
            brushMaskPath.clear();
            return;
        }

        if (!LoadImageRGBA(project.ToAbsolute(asset), pixels, width, height))
        {
            std::cerr << "Erro: nao foi possivel ler a imagem do pincel " << asset << "\n";
            return;
        }

        brushMask.FromImage(pixels.data(), width, height);
        brushMaskPath = asset;
        std::cout << "Formato do pincel: " << asset << " (" << brushMask.width << "x" << brushMask.height << ")\n";
    }

    // Camadas de textura: lista, arrastar imagem, repeticao, tom, pintura automatica.
    void EditorApp::DrawTerrainLayers(Vertex::GameObject& object)
    {
        Vertex::Terrain& terrain = object.GetTerrain();
        const int count = static_cast<int>(terrain.layers.size());
        int toRemove = -1;

        if (count == 0)
        {
            ImGui::TextDisabled("Nenhuma camada: o chao usa o Material.");
        }

        paintLayer = std::clamp(paintLayer, 0, std::max(count - 1, 0));

        for (int i = 0; i < count; ++i)
        {
            Vertex::Terrain::Layer& layer = terrain.layers[static_cast<size_t>(i)];
            ImGui::PushID(i);

            const bool chosen = paintLayer == i;
            const float thumb = 44.0f;
            const ImVec2 rowMin = ImGui::GetCursorScreenPos();
            const float rowWidth = ImGui::GetContentRegionAvail().x;
            ImDrawList* draw = ImGui::GetWindowDrawList();

            // Fundo da linha escolhida: desenhado por baixo depois (a altura so se sabe no fim).
            draw->ChannelsSplit(2);
            draw->ChannelsSetCurrent(1);

            // Miniatura (alvo para soltar a imagem).
            ImGui::SetCursorScreenPos(ImVec2(rowMin.x + 4.0f, rowMin.y + 4.0f));
            ImGui::InvisibleButton("##miniatura", ImVec2(thumb, thumb));

            if (ImGui::IsItemClicked())
            {
                paintLayer = i;
                terrainBrush = static_cast<int>(Brush::Paint);
            }

            ImGui::SetItemTooltip("Arraste uma imagem do painel Assets para ca");

            if (ImGui::BeginDragDropTarget())
            {
                const std::string asset = AcceptAsset();

                if (!asset.empty() && Vertex::AssetCache::IsTextureFile(asset))
                {
                    RecordUndo("Textura da camada");
                    layer.texture = asset;
                    layer.textureRef = assets.LoadTexture(asset, true);
                    terrain.TouchSplat();
                }

                ImGui::EndDragDropTarget();
            }

            const ImVec2 tMin = ImGui::GetItemRectMin();
            const ImVec2 tMax = ImGui::GetItemRectMax();
            const ImU32 tint = ImGui::ColorConvertFloat4ToU32(ImVec4(layer.tint.x, layer.tint.y, layer.tint.z, 1.0f));

            if (layer.textureRef && layer.textureRef->IsValid())
            {
                draw->AddImageRounded(static_cast<ImTextureID>(static_cast<std::uintptr_t>(layer.textureRef->GetID())), tMin, tMax,
                                      ImVec2(0, 1), ImVec2(1, 0), tint, 5.0f);
            }
            else
            {
                draw->AddRectFilled(tMin, tMax, tint, 5.0f);
                Theme::DrawIcon(draw, Theme::Icon::Image, ImVec2(tMin.x + 12.0f, tMin.y + 12.0f), 20.0f, IM_COL32(0, 0, 0, 120));
            }

            draw->AddRect(tMin, tMax, chosen ? Theme::AccentBright : ImGui::GetColorU32(ImGuiCol_Border), 5.0f, 0, chosen ? 2.0f : 1.0f);

            // Nome, repeticao e cor ao lado.
            ImGui::SetCursorScreenPos(ImVec2(tMax.x + 8.0f, rowMin.y + 3.0f));
            ImGui::BeginGroup();
            const std::string name = std::to_string(i + 1) + ". " + (layer.texture.empty() ? std::string("(só cor)") : FileName(layer.texture));

            if (ImGui::Selectable(name.c_str(), false, 0, ImVec2(rowWidth - thumb - 46.0f, 0.0f)))
            {
                paintLayer = i;
                terrainBrush = static_cast<int>(Brush::Paint);
            }

            ImGui::SetNextItemWidth(std::max(60.0f, (rowWidth - thumb - 50.0f) * 0.55f));
            ImGui::DragFloat("##tiling", &layer.tiling, 0.1f, 0.5f, 200.0f, "%.1f m");
            TrackLastItem("Repetição da camada");
            ImGui::SetItemTooltip("Metros que a imagem cobre (menor = mais repetida)");
            ImGui::SameLine();
            float color[3] = { layer.tint.x, layer.tint.y, layer.tint.z };

            if (ImGui::ColorEdit3("##tom", color, ImGuiColorEditFlags_NoInputs))
            {
                layer.tint = Vertex::Vector3(color[0], color[1], color[2]);
            }

            TrackLastItem("Cor da camada");

            // Relevo da camada (normal map): soltar uma imagem no botao.
            const std::string normalLabel = layer.normalMap.empty() ? std::string("Relevo...") : "Relevo: " + FileName(layer.normalMap);
            ImGui::SmallButton(normalLabel.c_str());
            ImGui::SetItemTooltip("Arraste um normal map (relevo) do painel Assets");

            if (ImGui::BeginDragDropTarget())
            {
                const std::string asset = AcceptAsset();

                if (!asset.empty() && Vertex::AssetCache::IsTextureFile(asset))
                {
                    RecordUndo("Relevo da camada");
                    layer.normalMap = asset;
                    layer.normalRef = assets.LoadTexture(asset, false);
                }

                ImGui::EndDragDropTarget();
            }

            if (!layer.normalMap.empty())
            {
                ImGui::SameLine();
                ImGui::SetNextItemWidth(55.0f);
                ImGui::DragFloat("##relevo", &layer.normalStrength, 0.02f, 0.0f, 4.0f, "%.1f");
                TrackLastItem("Força do relevo");
                ImGui::SameLine();

                if (ImGui::SmallButton("x##relevo"))
                {
                    RecordUndo("Tirar relevo");
                    layer.normalMap.clear();
                    layer.normalRef = nullptr;
                }
            }

            ImGui::EndGroup();
            const float groupBottom = ImGui::GetItemRectMax().y;

            // Remover.
            ImGui::SetCursorScreenPos(ImVec2(rowMin.x + rowWidth - 26.0f, rowMin.y + 4.0f));

            if (ImGui::SmallButton("x"))
            {
                toRemove = i;
            }

            ImGui::SetItemTooltip("Tirar esta camada");
            const float rowBottom = std::max(rowMin.y + thumb + 10.0f, groupBottom + 6.0f);
            draw->ChannelsSetCurrent(0);

            if (chosen)
            {
                draw->AddRectFilled(rowMin, ImVec2(rowMin.x + rowWidth, rowBottom - 2.0f), Theme::Selection, 6.0f);
            }

            draw->ChannelsMerge();
            ImGui::SetCursorScreenPos(ImVec2(rowMin.x, rowBottom));
            ImGui::Dummy(ImVec2(0.0f, 0.0f));
            ImGui::PopID();
        }

        if (toRemove >= 0)
        {
            RecordUndo("Tirar camada");
            terrain.RemoveLayer(toRemove);
            paintLayer = std::clamp(paintLayer, 0, std::max(static_cast<int>(terrain.layers.size()) - 1, 0));
        }

        if (count < Vertex::Terrain::MaxLayers)
        {
            if (Theme::IconButton(Theme::Icon::Plus, "Camada", false, Theme::AccentBright))
            {
                RecordUndo("Nova camada");

                // A primeira camada aproveita a textura do Material.
                std::string texture;

                if (count == 0 && object.GetMaterial().GetTexture())
                {
                    texture = object.GetMaterial().GetTextureSource();
                }

                const int index = terrain.AddLayer(texture, 8.0f);

                if (index >= 0)
                {
                    Vertex::Terrain::Layer& layer = terrain.layers[static_cast<size_t>(index)];

                    if (!layer.texture.empty())
                    {
                        layer.textureRef = assets.LoadTexture(layer.texture, true);
                    }
                    else
                    {
                        // Sem textura: uma cor diferente para cada camada.
                        const Vertex::Vector3 colors[] = { { 0.42f, 0.55f, 0.32f }, { 0.5f, 0.48f, 0.45f }, { 0.78f, 0.7f, 0.5f }, { 0.45f, 0.33f, 0.22f },
                                                           { 0.85f, 0.88f, 0.9f }, { 0.3f, 0.4f, 0.2f }, { 0.6f, 0.35f, 0.25f }, { 0.35f, 0.35f, 0.4f } };
                        layer.tint = colors[index % 8];
                    }

                    paintLayer = index;
                }
            }

            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("até 8 (grama, terra, pedra, areia, neve...)");
        }

        if (terrain.layers.empty())
        {
            return;
        }

        if (ImGui::Button("Cobrir tudo com a camada escolhida"))
        {
            RecordUndo("Cobrir com camada");
            terrain.FillLayer(paintLayer);
        }

        ImGui::SetNextItemWidth(120.0f);
        ImGui::SliderFloat("Mistura pela altura", &terrain.heightBlend, 0.0f, 1.0f, "%.2f");
        TrackLastItem("Mistura pela altura");
        ImGui::SetItemTooltip("0 = as camadas se esfumaçam\n1 = a textura mais clara (pedra) aparece nas frestas da outra");
        ImGui::Checkbox("Quebrar repetição", &terrain.antiTiling);
        TrackLastItem("Quebrar repetição");
        ImGui::SetItemTooltip("Mistura uma segunda leitura girada da textura: some o padrão de azulejo de longe");

        if (ImGui::TreeNode("Pintura automática (pela altura e inclinação)"))
        {
            const int layers = static_cast<int>(terrain.layers.size());
            std::vector<std::string> names = { "(nenhuma)" };

            for (int i = 0; i < layers; ++i)
            {
                names.push_back(std::to_string(i + 1) + ". " + (terrain.layers[static_cast<size_t>(i)].texture.empty()
                    ? std::string("cor") : FileName(terrain.layers[static_cast<size_t>(i)].texture)));
            }

            auto layerCombo = [&](const char* label, int& layer)
            {
                int index = layer + 1;
                const char* preview = names[static_cast<size_t>(std::clamp(index, 0, layers))].c_str();
                ImGui::SetNextItemWidth(150.0f);

                if (ImGui::BeginCombo(label, preview))
                {
                    for (int i = 0; i <= layers; ++i)
                    {
                        if (ImGui::Selectable(names[static_cast<size_t>(i)].c_str(), i == index)) layer = i - 1;
                    }

                    ImGui::EndCombo();
                }
            };

            autoPaint.baseLayer = std::clamp(autoPaint.baseLayer, 0, layers - 1);
            layerCombo("Base (resto)", autoPaint.baseLayer);
            if (autoPaint.baseLayer < 0) autoPaint.baseLayer = 0;
            layerCombo("Encostas", autoPaint.slopeLayer);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(90.0f);
            ImGui::DragFloat("##graus", &autoPaint.slopeDegrees, 0.5f, 5.0f, 80.0f, "> %.0f°");
            layerCombo("Partes baixas", autoPaint.lowLayer);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(90.0f);
            ImGui::DragFloat("##baixo", &autoPaint.lowHeight, 0.05f, 0.0f, terrain.maxHeight, "< %.1f m");
            layerCombo("Partes altas", autoPaint.highLayer);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(90.0f);
            ImGui::DragFloat("##alto", &autoPaint.highHeight, 0.05f, 0.0f, terrain.maxHeight, "> %.1f m");
            ImGui::SliderFloat("Transição", &autoPaint.blend, 0.05f, 1.0f, "%.2f");

            if (ImGui::Button("Pintar sozinho"))
            {
                RecordUndo("Pintura automática");
                terrain.AutoPaint(autoPaint);
            }

            ImGui::SameLine();
            ImGui::TextDisabled("refaz a pintura do terreno todo");
            ImGui::TreePop();
        }
    }

    // Terreno: modo de pinceis, camadas, tamanho e relevo.
    void EditorApp::DrawTerrainInspector(Vertex::GameObject& object)
    {
        if (!Theme::SectionHeader(Theme::Icon::Terrain, "Terreno", ImGuiTreeNodeFlags_DefaultOpen))
        {
            return;
        }

        Vertex::Terrain& terrain = object.GetTerrain();
        bool rebuild = false;
        const bool active = TerrainModeActive();

        // ---- Botao grande do modo terreno ----
        if (!active) Theme::PushPrimary();

        if (Theme::IconButton(active ? Theme::Icon::Error : Theme::Icon::Brush,
                              active ? "Sair do modo terreno (Esc)" : "Editar terreno (pincéis)", false,
                              active ? Theme::Muted : IM_COL32(255, 255, 255, 255)))
        {
            SetTerrainMode(!active);
        }

        if (!active) Theme::PopPrimary();

        if (!active)
        {
            ImGui::TextDisabled("Esculpa e pinte com o mouse direto na cena.");
        }
        else
        {
            // ---- Ajustes do pincel atual ----
            const Brush tool = static_cast<Brush>(terrainBrush);
            ImGui::SeparatorText(TerrainToolName(terrainBrush));

            // Linha de icones (o mesmo da barra da cena).
            for (int i = 0; i < ToolCount; ++i)
            {
                // Duas linhas de 6 (cabem no inspetor estreito).
                if (i % 6 != 0) ImGui::SameLine(0.0f, 2.0f);
                char id[32];
                std::snprintf(id, sizeof(id), "##ferr%d", i);

                if (Theme::IconButton(Tools[i].icon, id, terrainBrush == static_cast<int>(Tools[i].brush)))
                {
                    terrainBrush = static_cast<int>(Tools[i].brush);
                }

                ImGui::SetItemTooltip("%s  (%s)\n%s", Tools[i].name, Tools[i].key, Tools[i].help);
            }

            if (tool == Brush::Ramp)
            {
                ImGui::SliderFloat("Largura", &rampWidth, 1.0f, 60.0f, "%.1f m");
            }
            else
            {
                ImGui::SliderFloat("Raio", &brushRadius, 0.5f, 100.0f, "%.1f m", ImGuiSliderFlags_Logarithmic);
                ImGui::SetItemTooltip("Atalho: [ e ]");

                if (tool != Brush::Hole)
                {
                    ImGui::SliderFloat(tool == Brush::Foliage ? "Rapidez" : "Força", &brushStrength, 0.2f, 50.0f, "%.1f", ImGuiSliderFlags_Logarithmic);
                    ImGui::SetItemTooltip("Atalho: Shift+[ e Shift+]");
                }
            }

            ImGui::SliderFloat("Borda suave", &brushFalloff, 0.0f, 1.0f, "%.2f");
            ImGui::SetItemTooltip("0 = borda dura (degrau), 1 = some aos poucos desde o centro");

            if (tool != Brush::Ramp)
            {
                int shape = brushSquare ? 1 : 0;
                ImGui::RadioButton("Círculo", &shape, 0);
                ImGui::SameLine();
                ImGui::RadioButton("Quadrado", &shape, 1);
                brushSquare = shape == 1;

                // Formato tirado de uma imagem.
                const std::string maskLabel = brushMask.IsValid() ? "Imagem: " + FileName(brushMaskPath) : std::string("Imagem (solte aqui)");
                ImGui::Button(maskLabel.c_str());
                ImGui::SetItemTooltip("Arraste uma imagem: o claro vira a forma do pincel\n(cratera, montanha, pegada...)");

                if (ImGui::BeginDragDropTarget())
                {
                    const std::string asset = AcceptAsset();

                    if (!asset.empty() && Vertex::AssetCache::IsTextureFile(asset))
                    {
                        LoadBrushMask(asset);
                    }

                    ImGui::EndDragDropTarget();
                }

                if (brushMask.IsValid())
                {
                    ImGui::SameLine();

                    if (ImGui::SmallButton("x##mascara"))
                    {
                        LoadBrushMask(std::string());
                    }
                }

                if (brushSquare || brushMask.IsValid())
                {
                    ImGui::SliderFloat("Giro", &brushRotation, -180.0f, 180.0f, "%.0f°");
                }
            }

            switch (tool)
            {
            case Brush::Terrace:
                ImGui::DragFloat("Altura do degrau", &terraceStep, 0.05f, 0.1f, 50.0f, "%.2f m");
                break;
            case Brush::Noise:
                ImGui::DragFloat("Tamanho das ondas", &noiseScale, 0.1f, 0.5f, 200.0f, "%.1f m");
                ImGui::DragInt("Semente##ruido", &noiseSeed, 1.0f, 0, 100000);
                break;
            case Brush::Flatten:
                ImGui::TextDisabled("Nivela na altura de onde o traço começa.");
                break;
            case Brush::Ramp:
                ImGui::TextDisabled("Clique onde a rampa começa e arraste até o fim.");
                break;
            case Brush::Hole:
                ImGui::TextDisabled("Buraco tira o chão e a colisão. Ctrl tapa.");
                break;
            case Brush::Paint:
                ImGui::TextDisabled("Escolha a camada abaixo. Ctrl apaga.");
                break;
            case Brush::Foliage:
                ImGui::TextDisabled("Escolha o tipo em Folhagem, abaixo. Ctrl arranca;\nCtrl+Shift arranca de todos os tipos.");
                break;
            default:
                break;
            }
        }

        // ---- Camadas (texturas pintadas) ----
        ImGui::SeparatorText("Camadas de textura");
        DrawTerrainLayers(object);

        // ---- Folhagem ----
        ImGui::SeparatorText("Folhagem");
        DrawTerrainFoliage(object);

        // ---- Agua ----
        ImGui::SeparatorText("Água");
        ImGui::SetNextItemWidth(110.0f);
        ImGui::DragFloat("##nivel", &waterLevel, 0.05f, -100.0f, terrain.maxHeight + 100.0f, "%.2f m");
        ImGui::SameLine();

        if (Theme::IconButton(Theme::Icon::Water, "Encher com água", false, Theme::AccentBright))
        {
            CreateWaterFor(&object, waterLevel);
        }

        ImGui::SetItemTooltip("Cria um lago nesta altura do tamanho do terreno.\nOnde o chão fica abaixo, vira água; o resto some embaixo da terra.");

        // ---- Tamanho e relevo ----
        ImGui::Spacing();

        if (ImGui::TreeNode("Tamanho e relevo"))
        {
            int resolutionIndex = terrain.resolution <= 65 ? 0 : (terrain.resolution <= 129 ? 1 : 2);
            const char* resolutions[] = { "65 x 65 (leve)", "129 x 129", "257 x 257 (detalhado)" };

            if (ImGui::Combo("Pontos", &resolutionIndex, resolutions, 3))
            {
                const int wanted = resolutionIndex == 0 ? 65 : (resolutionIndex == 1 ? 129 : 257);

                if (wanted != terrain.resolution)
                {
                    RecordUndo("Pontos do terreno");
                    terrain.Resize(wanted);
                    rebuild = true;
                }
            }

            rebuild |= ImGui::DragFloat("Tamanho (m)", &terrain.size, 0.5f, 4.0f, 4000.0f, "%.0f");
            TrackLastItem("Tamanho do terreno");
            rebuild |= ImGui::DragFloat("Altura máxima (m)", &terrain.maxHeight, 0.1f, 0.1f, 1000.0f, "%.1f");
            TrackLastItem("Altura do terreno");

            ImGui::SetNextItemWidth(120.0f);
            ImGui::DragFloat("##plano", &flatHeight, 0.05f, 0.0f, terrain.maxHeight, "%.1f m");
            ImGui::SameLine();

            if (ImGui::Button("Aplainar nesta altura"))
            {
                RecordUndo("Aplainar terreno");
                terrain.Flatten(terrain.maxHeight > 0.0f ? flatHeight / terrain.maxHeight : 0.0f);
                rebuild = true;
            }

            ImGui::SetItemTooltip("Deixa tudo plano. Acima de 0 sobra espaço para cavar.");

            ImGui::DragInt("Semente", &terrainSeed, 1.0f, 0, 1000000);
            ImGui::SliderFloat("Aspereza", &terrainRoughness, 0.0f, 1.0f, "%.2f");

            if (ImGui::Button("Gerar morros"))
            {
                RecordUndo("Gerar morros");
                terrain.GenerateHills(static_cast<unsigned int>(terrainSeed), terrainRoughness);
                rebuild = true;
            }

            ImGui::SameLine();

            if (terrain.HasHoles() && ImGui::Button("Tapar buracos"))
            {
                RecordUndo("Tapar buracos");
                terrain.holes.clear();
                rebuild = true;
            }

            // Mapa de alturas em tons de cinza (claro = alto).
            ImGui::Button("Importar alturas de uma imagem (solte aqui)");

            if (ImGui::BeginDragDropTarget())
            {
                const std::string asset = AcceptAsset();
                std::vector<unsigned char> pixels;
                int width = 0;
                int height = 0;

                if (!asset.empty() && Vertex::AssetCache::IsTextureFile(asset))
                {
                    if (LoadImageRGBA(project.ToAbsolute(asset), pixels, width, height))
                    {
                        RecordUndo("Importar alturas");
                        terrain.FromImage(pixels.data(), width, height);
                        rebuild = true;
                        std::cout << "Alturas importadas de " << asset << " (" << width << "x" << height << ")\n";
                    }
                    else
                    {
                        std::cerr << "Erro: nao foi possivel ler a imagem " << asset << "\n";
                    }
                }

                ImGui::EndDragDropTarget();
            }

            ImGui::TreePop();
        }

        if (rebuild)
        {
            object.RebuildTerrainMesh();
        }

        if (ImGui::SmallButton("Remover terreno"))
        {
            RecordUndo("Remover terreno");
            object.RemoveTerrain();
            object.SetMesh(Vertex::Mesh(), Vertex::MeshSource());
            object.RemoveCollider();
            SetTerrainMode(false);
        }
    }

    // Folhagem: tipos (o que plantar), ajustes e preencher/limpar.
    void EditorApp::DrawTerrainFoliage(Vertex::GameObject& object)
    {
        using Shape = Vertex::Terrain::FoliageShape;
        Vertex::Terrain& terrain = object.GetTerrain();
        const int count = static_cast<int>(terrain.foliageTypes.size());
        foliageType = std::clamp(foliageType, 0, std::max(count - 1, 0));
        int toRemove = -1;

        if (count == 0)
        {
            ImGui::TextDisabled("Nada plantado. Adicione grama, árvores ou pedras:");
        }

        for (int i = 0; i < count; ++i)
        {
            Vertex::Terrain::FoliageType& type = terrain.foliageTypes[static_cast<size_t>(i)];
            ImGui::PushID(1000 + i);
            const bool chosen = foliageType == i;
            const std::string label = type.name + "  (" + std::to_string(terrain.FoliageCount(i)) + ")";
            Theme::IconText(type.shape == Shape::Rock ? Theme::Icon::Sphere : (type.shape == Shape::Model ? Theme::Icon::Model : Theme::Icon::TerrainFoliage),
                            chosen ? Theme::AccentBright : 0);
            ImGui::SameLine();

            if (ImGui::Selectable(label.c_str(), chosen, 0, ImVec2(ImGui::GetContentRegionAvail().x - 28.0f, 0.0f)))
            {
                foliageType = i;
                terrainBrush = static_cast<int>(Brush::Foliage);
            }

            ImGui::SameLine();

            if (ImGui::SmallButton("x"))
            {
                toRemove = i;
            }

            ImGui::SetItemTooltip("Tirar este tipo (e as plantas dele)");
            ImGui::PopID();
        }

        if (toRemove >= 0)
        {
            RecordUndo("Tirar folhagem");
            terrain.RemoveFoliageType(toRemove);
            foliageType = std::clamp(foliageType, 0, std::max(static_cast<int>(terrain.foliageTypes.size()) - 1, 0));
        }

        auto addType = [&](Shape shape, const std::string& model)
        {
            RecordUndo("Nova folhagem");
            const int index = terrain.AddFoliageType(shape, model);

            if (index < 0)
            {
                return;
            }

            Vertex::Terrain::FoliageType& type = terrain.foliageTypes[static_cast<size_t>(index)];

            if (!model.empty())
            {
                type.name = FileName(model);
                type.modelRef = assets.LoadModel(model);

                if (type.modelRef)
                {
                    for (const Vertex::ModelPart& part : type.modelRef->parts)
                    {
                        type.partTextures.push_back(part.texturePath.empty() ? nullptr : assets.LoadTexture(part.texturePath, true));
                    }
                }
            }

            foliageType = index;
            terrainBrush = static_cast<int>(Brush::Foliage);

            if (!TerrainModeActive())
            {
                SetTerrainMode(true);
            }
        };

        if (count < 32)
        {
            if (Theme::IconButton(Theme::Icon::Plus, "Folhagem", false, Theme::AccentBright))
            {
                ImGui::OpenPopup("nova_folhagem");
            }

            if (ImGui::BeginPopup("nova_folhagem"))
            {
                const struct { Shape shape; const char* label; } options[] = {
                    { Shape::Grass, "Grama" }, { Shape::Flower, "Flores" }, { Shape::Bush, "Arbusto" },
                    { Shape::Pine, "Pinheiro" }, { Shape::Tree, "Árvore" }, { Shape::Rock, "Pedra" },
                };

                for (const auto& option : options)
                {
                    if (ImGui::MenuItem(option.label)) addType(option.shape, std::string());
                }

                ImGui::Separator();
                ImGui::TextDisabled("Modelo: arraste um .glb/.obj\nno botão \"Modelo\" ao lado.");
                ImGui::EndPopup();
            }

            ImGui::SameLine();
            ImGui::Button("Modelo (solte aqui)");
            ImGui::SetItemTooltip("Arraste um modelo do painel Assets: ele vira uma folhagem\n(árvore, cerca, poste...) desenhada em lote");

            if (ImGui::BeginDragDropTarget())
            {
                const std::string asset = AcceptAsset();

                if (!asset.empty() && Vertex::AssetCache::IsModelFile(asset))
                {
                    addType(Shape::Model, asset);
                }

                ImGui::EndDragDropTarget();
            }
        }

        if (terrain.foliageTypes.empty())
        {
            return;
        }

        // ---- Ajustes do tipo escolhido ----
        Vertex::Terrain::FoliageType& type = terrain.foliageTypes[static_cast<size_t>(foliageType)];
        bool changed = false;
        ImGui::PushID("ajustes_folhagem");
        ImGui::Spacing();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Theme::AccentBright), "%s", type.name.c_str());
        changed |= ImGui::DragFloat("Densidade", &type.density, type.density * 0.02f + 0.001f, 0.001f, 50.0f, "%.3f por m²");
        TrackLastItem("Densidade da folhagem");
        ImGui::SetItemTooltip("Plantas por metro quadrado (pincel e preencher)");
        float scale[2] = { type.minScale, type.maxScale };

        if (ImGui::DragFloat2("Tamanho (mín, máx)", scale, 0.01f, 0.05f, 20.0f, "%.2f"))
        {
            type.minScale = std::min(scale[0], scale[1]);
            type.maxScale = std::max(scale[0], scale[1]);
        }

        TrackLastItem("Tamanho da folhagem");
        ImGui::SetItemTooltip("Cada planta ganha um tamanho sorteado entre os dois (vale para as novas)");
        ImGui::DragFloat("Inclinação máx.", &type.maxSlope, 0.5f, 0.0f, 90.0f, "%.0f°");
        TrackLastItem("Inclinação da folhagem");
        changed |= ImGui::Checkbox("Deitar com o chão", &type.alignToSlope);
        TrackLastItem("Deitar com o chão");
        ImGui::SameLine();
        changed |= ImGui::Checkbox("Vento", &type.wind);
        TrackLastItem("Vento");
        changed |= ImGui::Checkbox("Faz sombra", &type.castShadows);
        TrackLastItem("Sombra da folhagem");
        ImGui::SameLine();
        changed |= ImGui::Checkbox("Sólido", &type.collision);
        TrackLastItem("Colisão da folhagem");
        ImGui::SetItemTooltip("Tronco que bloqueia o carro e o personagem (física Jolt)");

        if (type.collision)
        {
            changed |= ImGui::DragFloat("Raio do tronco", &type.collisionRadius, 0.01f, 0.05f, 5.0f, "%.2f m");
            TrackLastItem("Raio do tronco");
            changed |= ImGui::DragFloat("Altura do tronco", &type.collisionHeight, 0.05f, 0.2f, 30.0f, "%.1f m");
            TrackLastItem("Altura do tronco");
        }

        float tint[3] = { type.tint.x, type.tint.y, type.tint.z };

        if (ImGui::ColorEdit3("Tom", tint))
        {
            type.tint = Vertex::Vector3(tint[0], tint[1], tint[2]);
        }

        TrackLastItem("Tom da folhagem");
        changed |= ImGui::DragFloat("Some depois de", &type.drawDistance, 1.0f, 10.0f, 2000.0f, "%.0f m");
        TrackLastItem("Distância da folhagem");
        if (type.shape != Vertex::Terrain::FoliageShape::Grass && type.shape != Vertex::Terrain::FoliageShape::Flower)
        {
            changed |= ImGui::DragFloat("Vira impostor depois de", &type.impostorDistance, 1.0f, 0.0f, 2000.0f,
                                        type.impostorDistance <= 0.0f ? "nunca" : "%.0f m");
            TrackLastItem("Impostor da folhagem");
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("LOD: longe da câmera a planta vira uma foto dela mesma (impostor),\ncom luz e sombra. Bem mais leve. 0 = sempre a malha.");
        }

        // Preencher o terreno todo (opcional: so onde uma camada esta pintada).
        std::vector<std::string> names = { "o terreno todo" };

        for (size_t i = 0; i < terrain.layers.size(); ++i)
        {
            names.push_back("camada " + std::to_string(i + 1) + ": " + (terrain.layers[i].texture.empty() ? std::string("cor") : FileName(terrain.layers[i].texture)));
        }

        foliageFillLayer = std::clamp(foliageFillLayer, -1, static_cast<int>(terrain.layers.size()) - 1);

        if (Theme::IconButton(Theme::Icon::TerrainFoliage, "Preencher", false))
        {
            RecordUndo("Preencher folhagem");
            const int added = terrain.FillFoliage(foliageType, foliageFillLayer, foliageSeed++);
            std::cout << "Folhagem: " << added << " " << type.name << " plantadas.\n";
            dirty = true;
        }

        ImGui::SameLine();
        ImGui::SetNextItemWidth(std::max(80.0f, ImGui::GetContentRegionAvail().x));

        if (ImGui::BeginCombo("##onde", names[static_cast<size_t>(foliageFillLayer + 1)].c_str()))
        {
            for (int i = 0; i < static_cast<int>(names.size()); ++i)
            {
                if (ImGui::Selectable(names[static_cast<size_t>(i)].c_str(), i == foliageFillLayer + 1)) foliageFillLayer = i - 1;
            }

            ImGui::EndCombo();
        }

        if (ImGui::Button("Limpar este tipo"))
        {
            RecordUndo("Limpar folhagem");
            terrain.ClearFoliage(foliageType);
            dirty = true;
        }

        ImGui::SameLine();
        ImGui::TextDisabled("%zu plantas no total", terrain.FoliageCount(-1));
        ImGui::PopID();

        if (changed)
        {
            terrain.TouchFoliage();
            dirty = true;
        }
    }

    Vertex::GameObject* EditorApp::CreateWaterFor(Vertex::GameObject* terrainObject, float height)
    {
        if (!project.IsOpen())
        {
            return nullptr;
        }

        RecordUndo("Criar água");
        Vertex::GameObject& water = scene.CreateGameObject("Água");
        float size = 40.0f;
        Vertex::Vector3 position = DefaultSpawnPoint();

        if (terrainObject && terrainObject->HasTerrain())
        {
            const Vertex::Vector3 scale = terrainObject->GetWorldScale();
            size = terrainObject->GetTerrain().size * std::max(std::fabs(scale.x), std::fabs(scale.z));
            position = terrainObject->GetWorldPosition();
            position.y += height;
        }

        water.AddWater(size);
        water.GetTransform().SetPosition(position);
        Select(&water);
        SetTerrainMode(false);
        dirty = true;
        std::cout << "Água criada na altura " << position.y << " m (" << size << " m de lado).\n";
        return &water;
    }

    void EditorApp::DrawWaterInspector(Vertex::GameObject& object)
    {
        if (!Theme::SectionHeader(Theme::Icon::Water, "Água", ImGuiTreeNodeFlags_DefaultOpen))
        {
            return;
        }

        Vertex::Water& water = object.GetWater();
        ImGui::PushID("agua");

        float y = object.GetTransform().position.y;

        if (ImGui::DragFloat("Altura", &y, 0.02f, -1000.0f, 1000.0f, "%.2f m"))
        {
            Vertex::Vector3 position = object.GetTransform().position;
            position.y = y;
            object.GetTransform().SetPosition(position);
        }

        TrackLastItem("Altura da água");
        ImGui::SetItemTooltip("O terreno acima desta altura fica seco; abaixo vira lago");

        if (ImGui::DragFloat("Tamanho", &water.size, 0.5f, 1.0f, 4000.0f, "%.0f m"))
        {
            object.RebuildWaterMesh();
        }

        TrackLastItem("Tamanho da água");

        auto color = [&](const char* label, Vertex::Vector3& value)
        {
            float c[3] = { value.x, value.y, value.z };
            if (ImGui::ColorEdit3(label, c)) value = Vertex::Vector3(c[0], c[1], c[2]);
            TrackLastItem(label);
        };

        color("Cor rasa", water.shallowColor);
        color("Cor funda", water.deepColor);
        ImGui::DragFloat("Transparência", &water.clarity, 0.05f, 0.05f, 50.0f, "%.1f m");
        TrackLastItem("Transparência da água");
        ImGui::SetItemTooltip("Até quantos metros de fundo dá para ver");
        ImGui::SeparatorText("Ondas");
        ImGui::DragFloat("Altura##onda", &water.waveHeight, 0.005f, 0.0f, 3.0f, "%.2f m");
        TrackLastItem("Altura das ondas");
        ImGui::DragFloat("Tamanho##onda", &water.waveScale, 0.1f, 0.2f, 200.0f, "%.1f m");
        TrackLastItem("Tamanho das ondas");
        ImGui::DragFloat("Velocidade", &water.waveSpeed, 0.02f, 0.0f, 10.0f, "%.2f");
        TrackLastItem("Velocidade das ondas");
        ImGui::SeparatorText("Superfície");
        ImGui::SliderFloat("Reflexo do céu", &water.reflection, 0.0f, 1.0f, "%.2f");
        TrackLastItem("Reflexo da água");
        ImGui::SliderFloat("Espuma na beira", &water.foam, 0.0f, 1.0f, "%.2f");
        TrackLastItem("Espuma da água");

        if (ImGui::SmallButton("Remover água"))
        {
            RecordUndo("Remover água");
            object.RemoveWater();
            object.SetMesh(Vertex::Mesh(), Vertex::MeshSource());
        }

        ImGui::PopID();
    }
}
