// Ferramentas do Vertex Editor como modulos (VxTool): Editor de Terreno e
// Editor de Folhagem. Cada uma tem o seu painel, os seus comandos (com
// atalhos que o usuario pode trocar em Preferencias > Atalhos), entra no
// menu Ferramentas e na barra principal, e cuida do mouse no viewport
// enquanto esta ativa. Uma ferramenta nova segue o mesmo molde.

#include "EditorApp.h"
#include "EditorTheme.h"

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <string>

namespace VertexEditor
{
    using Brush = Vertex::Terrain::Brush;

    namespace
    {
        // Primeiro terreno da cena (para ligar a ferramenta sem nada selecionado).
        Vertex::GameObject* FirstTerrain(Vertex::Scene& scene)
        {
            for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
            {
                Vertex::GameObject* object = scene.GetGameObject(i);
                if (object && object->HasTerrain()) return object;
            }

            return nullptr;
        }
    }

    // =====================================================================
    // Editor de Terreno
    // =====================================================================

    class TerrainTool : public VxTool
    {
    public:
        explicit TerrainTool(EditorApp& app) : app(app) {}

        const char* Id() const override { return "terrain"; }
        const char* Name() const override { return "Editor de Terreno"; }
        int Icon() const override { return static_cast<int>(VxIcon::Terrain); }
        const char* Description() const override { return "Esculpir, pintar camadas, buracos e rampas com pincéis na cena."; }

        bool CanActivate() const override
        {
            if (!app.project.IsOpen() || app.IsPlaying()) return false;
            const Vertex::GameObject* selected = const_cast<EditorApp&>(app).GetSelected();
            return (selected && selected->HasTerrain()) || FirstTerrain(const_cast<EditorApp&>(app).scene) != nullptr;
        }

        void OnActivate() override
        {
            Vertex::GameObject* selected = app.GetSelected();

            if (!selected || !selected->HasTerrain())
            {
                app.Select(FirstTerrain(app.scene));
            }

            if (static_cast<Brush>(app.terrainBrush) == Brush::Foliage)
            {
                app.terrainBrush = static_cast<int>(Brush::Raise);
            }

            if (!app.terrainSculpt) app.SetTerrainMode(true);
            app.terrainPanelOpen = true;
        }

        void OnDeactivate() override
        {
            app.terrainPanelOpen = false;

            // Trocar para a folhagem nao desliga o modo de pinceis.
            if (app.terrainSculpt && static_cast<Brush>(app.terrainBrush) != Brush::Foliage)
            {
                app.SetTerrainMode(false);
            }
        }

        bool StillValid() const override
        {
            return app.TerrainModeActive() && static_cast<Brush>(app.terrainBrush) != Brush::Foliage;
        }

        bool HasPanel() const override { return true; }

        void DrawPanel() override
        {
            if (Vertex::GameObject* object = app.GetSelected(); object && object->HasTerrain())
            {
                app.DrawTerrainInspector(*object);
            }
            else
            {
                VertexInspector::Hint("Selecione um terreno.");
            }
        }

        bool HandleViewport(const VxViewportContext& context) override
        {
            app.UpdateTerrainSculpt(context.deltaTime, context.mouseX, context.mouseY, context.hovered);
            return app.sculpting || app.brushHover;
        }

        void DrawViewportOverlay(const VxViewportContext& context) override
        {
            app.DrawTerrainOverlay(context.hovered);
        }

        void RegisterCommands(VxCommandRegistry& commands) override
        {
            EditorApp* self = &app;
            auto active = [self]() { return self->TerrainModeActive(); };

            auto add = [&commands, &active](const std::string& id, const std::string& label, const char* keys, std::function<void()> action, bool repeat = false)
            {
                VxCommand command;
                command.id = id;
                command.label = label;
                command.icon = static_cast<int>(VxIcon::Brush);
                VxShortcut::Parse(keys, command.defaultShortcut);
                command.action = std::move(action);
                command.enabled = active;
                command.repeat = repeat;
                commands.Register(std::move(command));
            };

            add("terrain.radiusUp", "Terreno: pincel maior", "]", [self]() { self->brushRadius = std::min(200.0f, self->brushRadius * 1.15f); }, true);
            add("terrain.radiusDown", "Terreno: pincel menor", "[", [self]() { self->brushRadius = std::max(0.5f, self->brushRadius / 1.15f); }, true);
            add("terrain.strengthUp", "Terreno: mais força", "Shift+]", [self]() { self->brushStrength = std::min(50.0f, self->brushStrength * 1.2f); }, true);
            add("terrain.strengthDown", "Terreno: menos força", "Shift+[", [self]() { self->brushStrength = std::max(0.2f, self->brushStrength / 1.2f); }, true);
            add("terrain.exit", "Terreno: sair do modo", "Escape", [self]() { self->SetTerrainMode(false); });

            // Um comando por pincel (1 a 0 e -), na ordem da barra.
            for (int i = 0; i < EditorApp::TerrainToolCount(); ++i)
            {
                const int brush = EditorApp::TerrainToolBrush(i);
                add("terrain.brush." + std::to_string(i), std::string("Pincel: ") + EditorApp::TerrainToolName(brush), EditorApp::TerrainToolKey(i),
                    [self, brush]() { self->terrainBrush = brush; self->rampDragging = false; });
            }

            VxCommand toggle;
            toggle.id = "tools.terrain";
            toggle.label = "Editor de Terreno";
            toggle.icon = Icon();
            VxShortcut::Parse("Shift+2", toggle.defaultShortcut);
            toggle.action = [self]()
            {
                if (self->tools.IsActive("terrain")) self->tools.Deactivate();
                else if (!self->tools.Activate("terrain")) self->Notify("Crie ou selecione um terreno primeiro (Objeto > Terreno)", VxNotifyKind::Warning);
            };
            toggle.checked = [self]() { return self->tools.IsActive("terrain"); };
            commands.Register(std::move(toggle));
        }

        void DrawMenuItems() override
        {
            VertexContextMenu::Item("  Atalhos: 1-0 pincéis, [ ] tamanho, Esc sai", VxIcon::None, nullptr, false);
        }

    private:
        EditorApp& app;
    };

    // =====================================================================
    // Editor de Folhagem
    // =====================================================================

    class FoliageTool : public VxTool
    {
    public:
        explicit FoliageTool(EditorApp& app) : app(app) {}

        const char* Id() const override { return "foliage"; }
        const char* Name() const override { return "Editor de Folhagem"; }
        int Icon() const override { return static_cast<int>(VxIcon::TerrainFoliage); }
        const char* Description() const override { return "Plantar grama, árvores, arbustos e pedras com o pincel; preencher por camada."; }

        bool CanActivate() const override
        {
            if (!app.project.IsOpen() || app.IsPlaying()) return false;
            const Vertex::GameObject* selected = const_cast<EditorApp&>(app).GetSelected();
            return (selected && selected->HasTerrain()) || FirstTerrain(const_cast<EditorApp&>(app).scene) != nullptr;
        }

        void OnActivate() override
        {
            Vertex::GameObject* selected = app.GetSelected();

            if (!selected || !selected->HasTerrain())
            {
                app.Select(FirstTerrain(app.scene));
            }

            app.terrainBrush = static_cast<int>(Brush::Foliage);
            if (!app.terrainSculpt) app.SetTerrainMode(true);
            app.foliagePanelOpen = true;
        }

        void OnDeactivate() override
        {
            app.foliagePanelOpen = false;

            if (app.terrainSculpt && static_cast<Brush>(app.terrainBrush) == Brush::Foliage)
            {
                app.SetTerrainMode(false);
            }
        }

        bool StillValid() const override
        {
            return app.TerrainModeActive() && static_cast<Brush>(app.terrainBrush) == Brush::Foliage;
        }

        bool HasPanel() const override { return true; }

        void DrawPanel() override
        {
            Vertex::GameObject* object = app.GetSelected();

            if (!object || !object->HasTerrain())
            {
                VertexInspector::Hint("Selecione um terreno.");
                return;
            }

            if (VertexProperty::Begin("##pincelFolhagem"))
            {
                VertexProperty::Slider("Raio", app.brushRadius, 0.5f, 100.0f, "%.1f m", "Atalho: [ e ]");
                VertexProperty::Slider("Rapidez", app.brushStrength, 0.2f, 50.0f, "%.1f", "Atalho: Shift+[ e Shift+]");
                VertexProperty::End();
            }

            VertexInspector::Hint("Arraste na cena para plantar. Ctrl arranca; Ctrl+Shift arranca de todos os tipos.");
            ImGui::Spacing();
            app.DrawTerrainFoliage(*object);
        }

        bool HandleViewport(const VxViewportContext& context) override
        {
            app.UpdateTerrainSculpt(context.deltaTime, context.mouseX, context.mouseY, context.hovered);
            return app.sculpting || app.brushHover;
        }

        void DrawViewportOverlay(const VxViewportContext& context) override
        {
            app.DrawTerrainOverlay(context.hovered);
        }

        void RegisterCommands(VxCommandRegistry& commands) override
        {
            EditorApp* self = &app;
            VxCommand toggle;
            toggle.id = "tools.foliage";
            toggle.label = "Editor de Folhagem";
            toggle.icon = Icon();
            VxShortcut::Parse("Shift+3", toggle.defaultShortcut);
            toggle.action = [self]()
            {
                if (self->tools.IsActive("foliage")) self->tools.Deactivate();
                else if (!self->tools.Activate("foliage")) self->Notify("Crie ou selecione um terreno primeiro (Objeto > Terreno)", VxNotifyKind::Warning);
            };
            toggle.checked = [self]() { return self->tools.IsActive("foliage"); };
            commands.Register(std::move(toggle));
        }

    private:
        EditorApp& app;
    };

    // =====================================================================
    // Registro e sincronia
    // =====================================================================

    void EditorApp::RegisterTools()
    {
        tools.Register(std::make_unique<TerrainTool>(*this), &commands);
        tools.Register(std::make_unique<FoliageTool>(*this), &commands);

        // Painel de cada ferramenta (aparece com ela ativa, encaixado com o Inspetor).
        auto addPanel = [this](VxTool* tool, bool* flag)
        {
            auto panel = std::make_unique<VertexFunctionPanel>(std::string("tool.") + tool->Id(), tool->Name(), static_cast<VxIcon>(tool->Icon()),
                                                               [tool]() { tool->DrawPanel(); });
            panel->BindOpenFlag(flag);
            panel->showInWindowMenu = false;   // abre pelo menu Ferramentas
            panel->dockWith = "Inspector";
            panels.Add(std::move(panel));
        };

        addPanel(tools.Find("terrain"), &terrainPanelOpen);
        addPanel(tools.Find("foliage"), &foliagePanelOpen);
    }

    void EditorApp::SyncTools()
    {
        // O modo de pinceis pode ser ligado por outros caminhos (criar terreno,
        // botao do inspetor, autoteste): a ferramenta ativa acompanha.
        if (terrainSculpt && TerrainModeActive())
        {
            const char* wanted = static_cast<Brush>(terrainBrush) == Brush::Foliage ? "foliage" : "terrain";

            if (!tools.IsActive(wanted))
            {
                tools.Activate(wanted);
            }
        }
        else if (tools.Active())
        {
            tools.Deactivate();
        }

        // Painel aberto sem a ferramenta (arranjo antigo): fecha.
        if (!tools.IsActive("terrain")) terrainPanelOpen = false;
        if (!tools.IsActive("foliage")) foliagePanelOpen = false;

        // Fechou o painel pelo x: desliga a ferramenta.
        if ((tools.IsActive("terrain") && !terrainPanelOpen) || (tools.IsActive("foliage") && !foliagePanelOpen))
        {
            SetTerrainMode(false);
            tools.Deactivate();
        }
    }

    // Componente Terreno no Inspetor: o resumo e o botao que liga a ferramenta
    // (os pinceis, camadas e folhagem ficam no painel da ferramenta).
    void EditorApp::DrawTerrainComponent(Vertex::GameObject& object)
    {
        VxComponentAction action = VxComponentAction::None;

        if (!VertexInspector::BeginComponent("Terreno", VxIcon::Terrain, VxComponent_DefaultOpen | VxComponent_Removable, &action))
        {
            if (action == VxComponentAction::Remove) goto remove;
            return;
        }

        {
            Vertex::Terrain& terrain = object.GetTerrain();
            bool rebuild = false;

            if (VertexProperty::Begin("##terreno"))
            {
                rebuild |= VertexProperty::Float("Tamanho", terrain.size, 0.5f, 4.0f, 4000.0f, "%.0f m").changed;
                rebuild |= VertexProperty::Float("Altura máxima", terrain.maxHeight, 0.1f, 0.1f, 1000.0f, "%.1f m").changed;
                char info[96];
                std::snprintf(info, sizeof(info), "%d x %d pontos", terrain.resolution, terrain.resolution);
                VertexProperty::ReadOnly("Resolução", info);
                std::snprintf(info, sizeof(info), "%zu camadas  ·  %zu plantas", terrain.layers.size(), terrain.FoliageCount(-1));
                VertexProperty::ReadOnly("Pintura", info);
                VertexProperty::End();
            }

            if (rebuild)
            {
                object.RebuildTerrainMesh();
            }

            const float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;

            if (VertexButton(tools.IsActive("terrain") ? "Sair do terreno##editar" : "Editar Terreno", tools.IsActive("terrain") ? VxButtonStyle::Secondary : VxButtonStyle::Primary,
                             VxIcon::Terrain, true, half))
            {
                if (selectedId != object.GetId()) Select(&object);
                commands.Execute("tools.terrain");
            }

            ImGui::SameLine();

            if (VertexButton(tools.IsActive("foliage") ? "Sair da folhagem##folhagem" : "Folhagem", VxButtonStyle::Secondary, VxIcon::TerrainFoliage, true, half))
            {
                if (selectedId != object.GetId()) Select(&object);
                commands.Execute("tools.foliage");
            }

            VertexInspector::EndComponent();
        }

        if (action != VxComponentAction::Remove)
        {
            return;
        }

    remove:
        RecordUndo("Remover terreno");
        object.RemoveTerrain();
        object.SetMesh(Vertex::Mesh(), Vertex::MeshSource());
        object.RemoveCollider();
        SetTerrainMode(false);
    }
}
