// Vertex Editor - Perfilador: tempo de cada parte da engine por frame,
// grafico dos ultimos frames, contadores e memoria. As medidas vem do
// Vertex::Profiler (Engine/Core/Profiler.h); aqui e so a janela.

#include "EditorApp.h"
#include "EditorTheme.h"
#include "Core/Profiler.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace VertexEditor
{
    namespace
    {
        std::string Ms(float value)
        {
            char text[32];
            std::snprintf(text, sizeof(text), value < 10.0f ? "%.2f ms" : "%.1f ms", value);
            return text;
        }

        // Dica para a parte mais pesada.
        const char* Advice(const std::string& name)
        {
            if (name == "Física") return "Muitos corpos ou colisores de malha? Prefira caixa, esfera e cápsula; desligue o que está longe.";
            if (name == "Render da cena") return "Muitos objetos, draw calls ou sombras grandes. Junte peças, diminua a área da sombra ou use LOD.";
            if (name == "Scripts (Lua)") return "Algum Update está pesado. Evite procurar objetos (Scene.Find) todo frame; guarde em variável.";
            if (name == "Partículas") return "Diminua a quantidade ou o tempo de vida das partículas.";
            if (name == "Animações") return "Muitos bonecos animados ao mesmo tempo; desligue os que estão longe.";
            if (name == "Vida e navegação") return "Muitos agentes andando; diminua a frequência ou o número de inimigos ativos.";
            if (name == "Telas de UI") return "Telas com muitos elementos ou imagens grandes.";
            if (name.rfind("Editor:", 0) == 0) return "É o próprio editor (painéis abertos). No jogo exportado isto não existe.";
            return "";
        }
    }

    void EditorApp::DrawProfiler()
    {
        if (!PanelBegin("Profiler"))
        {
            PanelEnd("Profiler");
            return;
        }

        Vertex::Profiler& profiler = Vertex::Profiler::Get();
        const float frame = profiler.AverageFrame();
        const float fps = frame > 0.0001f ? 1000.0f / frame : 0.0f;

        // ---- Cabecalho ----
        char head[96];
        std::snprintf(head, sizeof(head), "%.0f FPS   %s por frame", fps, Ms(frame).c_str());
        VertexLayout::Title(head, VxIcon::Sliders);
        VertexLayout::Text(("último " + Ms(profiler.LastFrame()) + "   pico " + Ms(profiler.PeakFrame()) +
                            (IsPlaying() ? "   (jogando)" : "   (editando: aperte Play para medir o jogo)")).c_str(), true);

        if (VertexButton(profilerFrozen ? "Continuar##perf" : "Pausar gráfico##perf", VxButtonStyle::Secondary,
                         profilerFrozen ? VxIcon::Play : VxIcon::Pause))
        {
            profilerFrozen = !profilerFrozen;
            if (profilerFrozen)
            {
                // Copia em ordem: do mais antigo para o mais novo.
                const auto& frames = profiler.FrameHistory();
                for (size_t i = 0; i < frames.size(); ++i) profilerFrozenFrames[i] = frames[(profiler.HistoryCursor() + i) % frames.size()];
            }
        }

        VertexLayout::SameLine();
        if (VertexButton("Zerar picos##perf", VxButtonStyle::Ghost, VxIcon::Undo)) profiler.ResetPeaks();
        VertexLayout::Spacing(4.0f);

        // ---- Grafico do tempo de cada frame ----
        {
            const float width = VertexLayout::AvailableWidth();
            const float height = 96.0f;
            float x = 0.0f, y = 0.0f;
            VertexCanvas::Reserve(width, height, x, y);
            const bool hovered = VertexCanvas::LastHovered();
            VertexCanvas::FilledRect(x, y, x + width, y + height, Theme::Tile, 4.0f);

            const size_t count = Vertex::Profiler::HistorySize;
            std::array<float, Vertex::Profiler::HistorySize> values{};
            const auto& frames = profiler.FrameHistory();
            for (size_t i = 0; i < count; ++i)
                values[i] = profilerFrozen ? profilerFrozenFrames[i] : frames[(profiler.HistoryCursor() + i) % count];

            float top = 40.0f;
            for (float v : values) top = std::max(top, v * 1.15f);
            top = std::min(top, 200.0f);

            auto lineAt = [&](float ms, const char* label, std::uint32_t color)
            {
                if (ms > top) return;
                const float ly = y + height - (ms / top) * height;
                VertexCanvas::Line(x, ly, x + width, ly, color, 1.0f);
                VertexCanvas::Text(x + 6.0f, ly - 16.0f, color, label);
            };

            lineAt(1000.0f / 60.0f, "60 FPS", IM_COL32(61, 214, 140, 150));
            lineAt(1000.0f / 30.0f, "30 FPS", IM_COL32(255, 181, 71, 150));

            const float step = width / static_cast<float>(count - 1);
            for (size_t i = 0; i < count; ++i)
            {
                const float v = std::min(values[i], top);
                if (v <= 0.0f) continue;
                const float bx = x + step * static_cast<float>(i);
                const std::uint32_t color = values[i] > 33.4f ? Theme::ErrorColor : values[i] > 16.8f ? Theme::WarningColor : Theme::Accent;
                VertexCanvas::Line(bx, y + height, bx, y + height - (v / top) * height, color, std::max(1.0f, step - 0.5f));
            }

            VertexCanvas::Rect(x, y, x + width, y + height, Theme::Border, 1.0f);

            if (hovered && width > 0.0f)
            {
                // Valor embaixo do mouse.
                float mouseX = 0.0f, mouseY = 0.0f;
                VertexCanvas::MousePosition(mouseX, mouseY);
                const size_t index = std::min(count - 1, static_cast<size_t>(std::max(0.0f, (mouseX - x) / step + 0.5f)));
                const float hx = x + step * static_cast<float>(index);
                VertexCanvas::Line(hx, y, hx, y + height, IM_COL32(255, 255, 255, 120), 1.0f);
                VertexLayout::Tooltip(Ms(values[index]).c_str());
            }
        }

        VertexLayout::Spacing(6.0f);

        // ---- Partes da engine (mais pesada primeiro) ----
        std::vector<const Vertex::Profiler::Section*> sections;
        for (const auto& section : profiler.Sections()) sections.push_back(&section);
        std::sort(sections.begin(), sections.end(), [](const auto* a, const auto* b) { return a->average > b->average; });

        {
            const float width = VertexLayout::AvailableWidth();
            const float rowHeight = VertexLayout::LineHeight() + 2.0f;
            const float nameColumn = std::min(230.0f, width * 0.42f);
            const float numberColumn = 76.0f;
            float x = 0.0f, y = 0.0f;

            VertexCanvas::Reserve(width, rowHeight, x, y);
            VertexCanvas::Text(x + 4.0f, y + 3.0f, Theme::Muted, "PARTE");
            VertexCanvas::Text(x + nameColumn, y + 3.0f, Theme::Muted, "MÉDIA");
            VertexCanvas::Text(x + nameColumn + numberColumn, y + 3.0f, Theme::Muted, "PICO");
            VertexCanvas::Text(x + nameColumn + numberColumn * 2.0f, y + 3.0f, Theme::Muted, "% DO FRAME");

            for (const auto* section : sections)
            {
                VertexCanvas::Reserve(width, rowHeight, x, y);
                const float share = frame > 0.0001f ? std::clamp(section->average / frame, 0.0f, 1.0f) : 0.0f;
                const bool idle = section->average < 0.005f;
                const std::uint32_t textColor = idle ? Theme::Muted : Theme::TextColor;

                if (VertexCanvas::LastHovered())
                {
                    VertexCanvas::FilledRect(x, y, x + width, y + rowHeight, Theme::TileHover, 3.0f);
                    const std::string tip = section->name + ": " + std::to_string(section->calls) + " vez(es) no último frame" +
                                            (*Advice(section->name) ? std::string("\n") + Advice(section->name) : std::string());
                    VertexLayout::Tooltip(tip.c_str());
                }

                VertexCanvas::Text(x + 4.0f, y + 3.0f, textColor, section->name.c_str());
                VertexCanvas::Text(x + nameColumn, y + 3.0f, textColor, Ms(section->average).c_str());
                VertexCanvas::Text(x + nameColumn + numberColumn, y + 3.0f, Theme::Muted, Ms(section->peak).c_str());

                const float barX = x + nameColumn + numberColumn * 2.0f;
                const float barWidth = std::max(20.0f, width - (barX - x) - 46.0f);
                VertexCanvas::FilledRect(barX, y + 5.0f, barX + barWidth, y + rowHeight - 5.0f, Theme::Tile, 3.0f);
                const std::uint32_t barColor = share > 0.5f ? Theme::ErrorColor : share > 0.25f ? Theme::WarningColor : Theme::Accent;
                if (share > 0.0f) VertexCanvas::FilledRect(barX, y + 5.0f, barX + barWidth * share, y + rowHeight - 5.0f, barColor, 3.0f);
                char percent[16];
                std::snprintf(percent, sizeof(percent), "%.0f%%", share * 100.0f);
                VertexCanvas::Text(barX + barWidth + 6.0f, y + 3.0f, Theme::Muted, percent);
            }
        }

        // Dica da parte mais pesada (sem contar o proprio editor).
        for (const auto* section : sections)
        {
            if (section->name.rfind("Editor:", 0) == 0 || section->average < 0.05f) continue;
            if (*Advice(section->name))
            {
                VertexLayout::Spacing(4.0f);
                VertexInspector::Hint(("Mais pesado: " + section->name + ". " + Advice(section->name)).c_str());
            }
            break;
        }

        VertexLayout::Spacing(6.0f);
        VertexLayout::Separator();

        // ---- Contadores e memoria ----
        int withPhysics = 0, lights = 0, emitters = 0;
        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
        {
            const Vertex::GameObject* object = scene.GetGameObject(i);
            if (object->HasCollider()) ++withPhysics;
            if (object->HasLight()) ++lights;
            if (object->HasParticles()) ++emitters;
        }

        if (VertexProperty::Begin("##perfContadores", 150.0f))
        {
            char text[64];
            VertexProperty::ReadOnly("Objetos na cena", std::to_string(scene.GetGameObjectCount()).c_str());
            VertexProperty::ReadOnly("Desenhados", std::to_string(sceneObjectsDrawn).c_str());
            VertexProperty::ReadOnly("Draw calls", std::to_string(sceneDrawCalls).c_str());
            VertexProperty::ReadOnly("Com colisor", std::to_string(withPhysics).c_str());
            VertexProperty::ReadOnly("Luzes / partículas", (std::to_string(lights) + " / " + std::to_string(emitters)).c_str());
            VertexProperty::ReadOnly("Scripts rodando", IsPlaying() ? std::to_string(scripts.GetInstanceCount()).c_str() : "(só no Play)");
            std::snprintf(text, sizeof(text), "%.0f MB", Vertex::Profiler::ProcessMemoryMB());
            VertexProperty::ReadOnly("Memória do programa", text);
            std::snprintf(text, sizeof(text), "%.0f KB", scripts.GetLuaMemoryKB());
            VertexProperty::ReadOnly("Memória do Lua", text);
            VertexProperty::End();
        }

        PanelEnd("Profiler");
    }
}
