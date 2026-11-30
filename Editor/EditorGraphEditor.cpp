// Vertex Editor - Script Visual: blocos ligados por fios (.vgraph).
//
//   [Salvar][Desfazer][Refazer][Centralizar][Ver Lua]   sem erros
//   +-------------+----------------------------------+----------------+
//   | Blocos      |  [Ao tocar]--->[Se]--sim-->[...] | Bloco          |
//   |  Eventos    |                                  |  valores       |
//   |  Ações ...  |  (roda: zoom; botão do meio:     |  sem fio       |
//   |             |   mover a vista)                 |                |
//   +-------------+----------------------------------+----------------+
//
// O grafico e traduzido para Lua pela engine (Scripting/VisualScript); a
// area dos blocos e o VertexNodeCanvas do framework.

#include "EditorApp.h"
#include "EditorPaths.h"
#include "EditorTheme.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>

namespace fs = std::filesystem;

namespace VertexEditor
{
    namespace
    {
        constexpr const char* PanelId = "GraphEditor";
        constexpr const char* AddMenu = "grafoAdicionar";
        constexpr const char* NodeMenu = "grafoBloco";
        constexpr const char* ConfirmModal = "##grafoSalvarAntes";

        bool ReadAll(const std::string& path, std::string& out)
        {
            std::ifstream file(ToPath(path), std::ios::binary);
            if (!file) return false;
            std::ostringstream buffer;
            buffer << file.rdbuf();
            out = buffer.str();
            return true;
        }

        bool WriteAll(const std::string& path, const std::string& text)
        {
            std::error_code error;
            fs::create_directories(ToPath(path).parent_path(), error);
            std::ofstream file(ToPath(path), std::ios::binary | std::ios::trunc);
            if (!file) return false;
            file << text;
            return static_cast<bool>(file);
        }

        std::uint32_t PinColor(Vertex::PinKind kind)
        {
            switch (kind)
            {
            case Vertex::PinKind::Flow: return IM_COL32(235, 240, 245, 255);
            case Vertex::PinKind::Number: return IM_COL32(110, 220, 130, 255);
            case Vertex::PinKind::Bool: return IM_COL32(240, 110, 110, 255);
            case Vertex::PinKind::Text: return IM_COL32(240, 140, 220, 255);
            case Vertex::PinKind::Vector: return IM_COL32(240, 210, 90, 255);
            case Vertex::PinKind::Object: return IM_COL32(90, 180, 255, 255);
            case Vertex::PinKind::Any: return IM_COL32(180, 185, 195, 255);
            }
            return IM_COL32(200, 200, 200, 255);
        }

        std::uint32_t CategoryColor(const std::string& category)
        {
            if (category == "Eventos") return IM_COL32(170, 52, 52, 255);
            if (category == "Fluxo") return IM_COL32(88, 92, 108, 255);
            if (category == "Ações") return IM_COL32(36, 98, 168, 255);
            if (category == "Valores") return IM_COL32(38, 124, 78, 255);
            if (category == "Matemática") return IM_COL32(32, 118, 128, 255);
            return IM_COL32(108, 70, 150, 255);   // Logica
        }

        VxIcon CategoryIcon(const std::string& category)
        {
            if (category == "Eventos") return VxIcon::Play;
            if (category == "Fluxo") return VxIcon::Route;
            if (category == "Ações") return VxIcon::Hand;
            if (category == "Valores") return VxIcon::Sliders;
            if (category == "Matemática") return VxIcon::Plus;
            return VxIcon::Link;
        }

        // Valor curto para aparecer no bloco.
        std::string Short(const Vertex::PinDef& pin, const std::string& value)
        {
            if (pin.kind == Vertex::PinKind::Object) return value.empty() ? "este" : value;
            std::string text = value;
            if (pin.kind == Vertex::PinKind::Text || pin.kind == Vertex::PinKind::Any)
            {
                const size_t slash = text.find_last_of('/');
                if (!pin.editor.empty() && slash != std::string::npos) text = text.substr(slash + 1);
                if (pin.kind == Vertex::PinKind::Text && pin.editor.empty()) text = "\"" + text + "\"";
            }
            if (pin.kind == Vertex::PinKind::Bool) text = (value == "false" || value == "0") ? "não" : "sim";
            if (text.size() > 18) text = text.substr(0, 16) + "…";
            return text;
        }

        std::string FormatNumber(float value)
        {
            char text[32];
            std::snprintf(text, sizeof(text), "%g", value);
            return text;
        }

        int NodeIdFromError(const std::string& error)
        {
            const size_t open = error.find("' (");
            if (open == std::string::npos) return 0;
            return std::atoi(error.c_str() + open + 3);
        }

        Vertex::VisualGraph StarterGraph()
        {
            Vertex::VisualGraph g;
            g.nodes.push_back({ 1, "event.start", 40, 40, {}, "" });
            g.nodes.push_back({ 2, "action.log", 300, 40, { { "texto", "Olá do script visual!" } }, "" });
            g.nodes.push_back({ 3, "event.update", 40, 180, {}, "" });
            g.nodes.push_back({ 4, "action.rotate", 300, 180, { { "graus", "0,45,0" } }, "" });
            g.links.push_back({ 1, "then", 2, "in" });
            g.links.push_back({ 3, "then", 4, "in" });
            return g;
        }
    }

    // ---------------------------------------------------------------------
    // Arquivo
    // ---------------------------------------------------------------------

    bool EditorApp::CreateGraphAsset(const std::string& folder, std::string* created)
    {
        if (!project.IsOpen()) return false;

        const std::string base = folder.empty() ? std::string("Scripts") : folder;
        std::string relative = base + "/NovoScriptVisual.vgraph";
        std::error_code error;

        for (int n = 2; fs::exists(ToPath(project.ToAbsolute(relative)), error); ++n)
        {
            relative = base + "/NovoScriptVisual" + std::to_string(n) + ".vgraph";
        }

        if (!WriteAll(project.ToAbsolute(relative), StarterGraph().SaveToString()))
        {
            Notify("Não foi possível criar " + relative, VxNotifyKind::Error);
            return false;
        }

        RefreshAssets();
        Notify("Script visual criado: " + relative + " (ligue num objeto no Inspetor, seção Script)", VxNotifyKind::Success);
        if (created) *created = relative;
        return true;
    }

    bool EditorApp::OpenGraphEditor(const std::string& relative)
    {
        if (relative == graphPath)
        {
            showGraphEditor = true;
            panels.Focus(PanelId);
            return true;
        }

        if (GraphDirty())
        {
            graphPendingOpen = relative;
            showGraphEditor = true;
            panels.Focus(PanelId);
            VertexModal::Open(ConfirmModal);
            return false;
        }

        OpenGraphEditorNow(relative);
        return !graphPath.empty();
    }

    void EditorApp::OpenGraphEditorNow(const std::string& relative)
    {
        std::string text, error;
        Vertex::VisualGraph loaded;

        if (!ReadAll(project.ToAbsolute(relative), text) || !loaded.LoadFromString(text, error))
        {
            Notify("Não foi possível abrir " + relative + (error.empty() ? std::string() : ": " + error), VxNotifyKind::Error);
            return;
        }

        graph = std::move(loaded);
        graphPath = relative;
        graphSavedText = graph.SaveToString();
        graphUndoSteps.clear();
        graphRedoSteps.clear();
        graphSelected = 0;
        graphFieldsFor = -1;
        graphCompiledFrom.clear();
        graphFramePending = true;
        showGraphEditor = true;
        panels.Focus(PanelId);
        std::cout << "Script Visual: " << relative << "\n";
    }

    bool EditorApp::SaveGraphEditor()
    {
        if (graphPath.empty()) return false;
        const std::string text = graph.SaveToString();

        if (!WriteAll(project.ToAbsolute(graphPath), text))
        {
            Notify("Não foi possível salvar " + graphPath, VxNotifyKind::Error);
            return false;
        }

        graphSavedText = text;
        const Vertex::CompileResult result = Vertex::CompileToLua(graph, FromPath(ToPath(graphPath).stem()));
        Notify(result.ok ? "Script visual salvo: " + FromPath(ToPath(graphPath).filename())
                         : "Salvo, mas com erro: " + result.errors.front(),
               result.ok ? VxNotifyKind::Success : VxNotifyKind::Warning);
        return true;
    }

    // ---------------------------------------------------------------------
    // Edicao
    // ---------------------------------------------------------------------

    void EditorApp::GraphRecord(const std::string& label, const std::string& before)
    {
        if (before == graph.SaveToString()) return;
        graphUndoSteps.push_back({ before, label, graphSelected });
        if (graphUndoSteps.size() > 200) graphUndoSteps.erase(graphUndoSteps.begin());
        graphRedoSteps.clear();
    }

    void EditorApp::GraphUndo()
    {
        if (graphUndoSteps.empty()) return;
        GraphUndoStep step = graphUndoSteps.back();
        graphUndoSteps.pop_back();
        graphRedoSteps.push_back({ graph.SaveToString(), step.label, graphSelected });
        std::string error;
        graph.LoadFromString(step.text, error);
        graphSelected = graph.Find(step.selected) ? step.selected : 0;
        graphFieldsFor = -1;
    }

    void EditorApp::GraphRedo()
    {
        if (graphRedoSteps.empty()) return;
        GraphUndoStep step = graphRedoSteps.back();
        graphRedoSteps.pop_back();
        graphUndoSteps.push_back({ graph.SaveToString(), step.label, graphSelected });
        std::string error;
        graph.LoadFromString(step.text, error);
        graphSelected = graph.Find(step.selected) ? step.selected : 0;
        graphFieldsFor = -1;
    }

    int EditorApp::GraphAddNode(const std::string& type, float x, float y)
    {
        const std::string before = graph.SaveToString();
        Vertex::GraphNode node;
        node.id = graph.NextId();
        node.type = type;
        node.x = std::round(x);
        node.y = std::round(y);
        graph.nodes.push_back(node);
        graphSelected = node.id;
        graphFieldsFor = -1;
        const Vertex::NodeDef* def = Vertex::FindNodeDef(type);
        GraphRecord("Adicionar " + (def ? def->title : type), before);
        return node.id;
    }

    void EditorApp::GraphDeleteSelected()
    {
        if (!graph.Find(graphSelected)) return;
        const std::string before = graph.SaveToString();
        graph.Remove(graphSelected);
        graphSelected = 0;
        GraphRecord("Apagar bloco", before);
    }

    void EditorApp::GraphDuplicateSelected()
    {
        const Vertex::GraphNode* original = graph.Find(graphSelected);
        if (!original) return;
        const std::string before = graph.SaveToString();
        Vertex::GraphNode copy = *original;
        copy.id = graph.NextId();
        copy.x += 30.0f;
        copy.y += 30.0f;
        graph.nodes.push_back(copy);
        graphSelected = copy.id;
        graphFieldsFor = -1;
        GraphRecord("Duplicar bloco", before);
    }

    // ---------------------------------------------------------------------
    // Painel
    // ---------------------------------------------------------------------

    void EditorApp::DrawGraphEditor()
    {
        VertexPanel* panel = panels.Find(PanelId);
        const bool open = !graphPath.empty();
        const bool dirty = GraphDirty();

        if (panel)
        {
            panel->SetTitle(open ? "Blocos: " + FromPath(ToPath(graphPath).stem()) + (dirty ? " *" : "") : std::string("Script Visual"));
            panel->closable = !dirty;
        }

        const bool visible = PanelBegin(PanelId);
        graphPanelFocused = visible && VertexLayout::WindowFocused();

        if (visible)
        {
            if (!open)
            {
                VertexLayout::Spacing(4.0f);
                VertexLayout::Title("Nenhum script visual aberto", VxIcon::Link);
                VertexLayout::TextWrapped("Scripts visuais são blocos ligados por fios (eventos, ações e valores), sem digitar código. "
                                          "Crie um, ligue num objeto (Inspetor, seção Script) e aperte Play.", true);
                VertexLayout::Spacing(4.0f);

                if (VertexButton("Novo script visual", VxButtonStyle::Primary, VxIcon::Plus, project.IsOpen()))
                {
                    std::string created;
                    if (CreateGraphAsset(assetFolder.empty() ? std::string("Scripts") : assetFolder, &created)) OpenGraphEditorNow(created);
                }

                const double now = static_cast<double>(SDL_GetTicks()) / 1000.0;

                if (project.IsOpen() && now - graphFilesTime > 3.0)
                {
                    graphFilesTime = now;
                    graphFiles.clear();
                    std::error_code error;
                    const fs::path root = ToPath(project.ToAbsolute(""));

                    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, error), end; it != end && !error;
                         it.increment(error))
                    {
                        if (it->is_regular_file(error) && it->path().extension() == ".vgraph") graphFiles.push_back(project.ToRelative(FromPath(it->path())));
                    }

                    std::sort(graphFiles.begin(), graphFiles.end());
                }

                VertexLayout::Spacing(6.0f);
                for (const std::string& file : graphFiles)
                {
                    if (VertexLayout::Selectable(file.c_str(), VxIcon::Link)) OpenGraphEditorNow(file);
                }
            }
            else
            {
                DrawGraphEditorContent();
            }

            if (VertexModal::Begin(ConfirmModal, "Script visual com mudanças", 440.0f))
            {
                VertexLayout::TextWrapped(("\"" + FromPath(ToPath(graphPath).filename()) + "\" tem mudanças que não foram salvas.").c_str());
                VertexLayout::Spacing(8.0f);

                if (VertexButton("Salvar", VxButtonStyle::Primary, VxIcon::Save))
                {
                    if (SaveGraphEditor()) OpenGraphEditorNow(graphPendingOpen);
                    graphPendingOpen.clear();
                    VertexModal::Close();
                }

                VertexLayout::SameLine();

                if (VertexButton("Não salvar", VxButtonStyle::Danger))
                {
                    OpenGraphEditorNow(graphPendingOpen);
                    graphPendingOpen.clear();
                    VertexModal::Close();
                }

                VertexLayout::SameLine();

                if (VertexButton("Cancelar", VxButtonStyle::Ghost))
                {
                    graphPendingOpen.clear();
                    VertexModal::Close();
                }

                VertexModal::End();
            }
        }

        PanelEnd(PanelId);
    }

    void EditorApp::DrawGraphEditorContent()
    {
        graphFrameSnapshot = graph.SaveToString();
        const bool dirty = graphFrameSnapshot != graphSavedText;

        // Traduz de novo quando o grafico muda (mostra os erros na hora).
        if (graphCompiledFrom != graphFrameSnapshot)
        {
            graphCompiled = Vertex::CompileToLua(graph, FromPath(ToPath(graphPath).stem()));
            graphCompiledFrom = graphFrameSnapshot;
        }

        // ---- Barra ----
        VertexToolbar::BeginInline("##barraGrafo");
        if (VertexToolbar::Button("##grafoSalvar", VxIcon::Save, "Salvar (Ctrl+S com o painel em foco)", false, dirty)) SaveGraphEditor();
        const std::string undoTip = graphUndoSteps.empty() ? std::string("Nada para desfazer") : "Desfazer " + graphUndoSteps.back().label + " (Ctrl+Z)";
        const std::string redoTip = graphRedoSteps.empty() ? std::string("Nada para refazer") : "Refazer " + graphRedoSteps.back().label + " (Ctrl+Y)";
        if (VertexToolbar::Button("##grafoDesfazer", VxIcon::Undo, undoTip.c_str(), false, !graphUndoSteps.empty())) GraphUndo();
        if (VertexToolbar::Button("##grafoRefazer", VxIcon::Redo, redoTip.c_str(), false, !graphRedoSteps.empty())) GraphRedo();
        VertexToolbar::Separator();
        if (VertexToolbar::Button("##grafoCentralizar", VxIcon::Viewport, "Centralizar a vista nos blocos", false)) graphFramePending = true;
        if (VertexToolbar::Button("##grafoLua", VxIcon::Script, "Ver o Lua gerado (para aprender ou conferir)", graphShowLua)) graphShowLua = !graphShowLua;
        VertexToolbar::Separator();

        if (!graphCompiled.ok)
        {
            VertexToolbar::Label((std::to_string(graphCompiled.errors.size()) + " erro(s)").c_str(), false);
            std::string list;
            for (const std::string& e : graphCompiled.errors) list += e + "\n";
            VertexLayout::Tooltip(list.c_str());
        }
        else
        {
            VertexToolbar::Label(graphCompiled.warnings.empty() ? "sem erros" : (std::to_string(graphCompiled.warnings.size()) + " aviso(s)").c_str());
            if (!graphCompiled.warnings.empty())
            {
                std::string list;
                for (const std::string& w : graphCompiled.warnings) list += w + "\n";
                VertexLayout::Tooltip(list.c_str());
            }
        }

        VertexToolbar::EndInline();
        VertexLayout::NewLine();

        const float available = VertexLayout::AvailableWidth();
        const float totalHeight = std::max(200.0f, VertexLayout::AvailableHeight());
        const float luaHeight = graphShowLua ? std::min(220.0f, totalHeight * 0.35f) : 0.0f;
        const float height = totalHeight - luaHeight - (graphShowLua ? 6.0f : 0.0f);
        const float paletteWidth = std::clamp(available * 0.16f, 150.0f, 220.0f);
        const float propsWidth = std::clamp(available * 0.24f, 230.0f, 320.0f);
        const float canvasWidth = std::max(150.0f, available - paletteWidth - propsWidth - 16.0f);

        // ---- Blocos (paleta) ----
        if (VertexLayout::BeginChild("##grafoPaleta", height, true, paletteWidth))
        {
            Theme::SearchField("##grafoBusca", graphSearch, sizeof(graphSearch), "Procurar bloco...", VertexLayout::AvailableWidth());
            VertexLayout::Spacing(2.0f);
            std::string category;

            for (const Vertex::NodeDef& def : Vertex::VisualNodeCatalog())
            {
                if (graphSearch[0] && !Theme::Matches(def.title.c_str(), graphSearch) && !Theme::Matches(def.help.c_str(), graphSearch)) continue;

                if (def.category != category)
                {
                    category = def.category;
                    VertexLayout::Spacing(4.0f);
                    VertexLayout::Text(category.c_str(), true);
                }

                VertexLayout::PushId(def.type.c_str());
                if (VertexLayout::Selectable(def.title.c_str(), CategoryIcon(def.category), false, CategoryColor(def.category) | 0xFF000000))
                {
                    // No meio da vista.
                    const float cx = canvasWidth * 0.5f / graphView.zoom - graphView.panX - 80.0f;
                    const float cy = height * 0.5f / graphView.zoom - graphView.panY - 30.0f;
                    GraphAddNode(def.type, cx + static_cast<float>(graph.nodes.size() % 5) * 16.0f, cy + static_cast<float>(graph.nodes.size() % 5) * 16.0f);
                }
                VertexLayout::Tooltip(def.help.c_str());
                VertexLayout::PopId();
            }
        }
        VertexLayout::EndChild();
        VertexLayout::SameLine();

        // ---- Area dos blocos ----
        std::vector<VxNodeView> views;
        std::set<int> broken;
        for (const std::string& e : graphCompiled.errors) broken.insert(NodeIdFromError(e));

        for (const Vertex::GraphNode& node : graph.nodes)
        {
            const Vertex::NodeDef* def = Vertex::FindNodeDef(node.type);
            VxNodeView view;
            view.id = node.id;
            view.x = node.x;
            view.y = node.y;
            view.selected = node.id == graphSelected;
            view.error = broken.count(node.id) > 0;

            if (!def)
            {
                view.title = "? " + node.type;
                view.headerColor = IM_COL32(120, 40, 40, 255);
                views.push_back(view);
                continue;
            }

            view.title = def->title;
            view.headerColor = CategoryColor(def->category);

            for (const Vertex::PinDef& pin : def->inputs)
            {
                VxPinView p;
                p.id = pin.id;
                p.label = pin.label;
                p.flow = pin.kind == Vertex::PinKind::Flow;
                p.color = PinColor(pin.kind);
                if (!p.flow) p.valueText = Short(pin, graph.Value(node, pin.id));
                view.inputs.push_back(p);
            }

            for (const Vertex::PinDef& pin : def->outputs)
            {
                VxPinView p;
                p.id = pin.id;
                p.label = pin.label;
                p.flow = pin.kind == Vertex::PinKind::Flow;
                p.color = PinColor(pin.kind);
                view.outputs.push_back(p);
            }

            views.push_back(view);
        }

        std::vector<VxLinkView> wires;
        for (const Vertex::GraphLink& link : graph.links)
        {
            const Vertex::GraphNode* from = graph.Find(link.fromNode);
            const Vertex::NodeDef* def = from ? Vertex::FindNodeDef(from->type) : nullptr;
            const Vertex::PinDef* pin = def ? def->Output(link.fromPin) : nullptr;
            VxLinkView wire;
            wire.fromNode = link.fromNode;
            wire.fromPin = link.fromPin;
            wire.toNode = link.toNode;
            wire.toPin = link.toPin;
            wire.flow = pin && pin->kind == Vertex::PinKind::Flow;
            wire.color = pin ? PinColor(pin->kind) : IM_COL32(200, 200, 200, 255);
            wires.push_back(wire);
        }

        if (VertexLayout::BeginChild("##grafoArea", height, false, canvasWidth))
        {
            const float areaW = VertexLayout::AvailableWidth();
            const float areaH = VertexLayout::AvailableHeight() - VertexLayout::LineHeight() - 4.0f;

            if (graphFramePending)
            {
                VertexNodeCanvas::Frame(graphView, views, areaW, areaH);
                graphFramePending = false;
            }

            const VxNodeCanvasResult r = VertexNodeCanvas::Draw("##grafo", areaW, areaH, graphView, views, wires);

            if (r.clickedNode >= 0)
            {
                graphSelected = r.clickedNode;
                graphMoveBefore = graphFrameSnapshot;
            }

            if (r.clickedEmpty) graphSelected = 0;

            if (r.movingNode >= 0)
            {
                if (Vertex::GraphNode* node = graph.Find(r.movingNode))
                {
                    node->x += r.moveX;
                    node->y += r.moveY;
                }
            }

            if (r.moveFinished)
            {
                if (Vertex::GraphNode* node = graph.Find(graphSelected))
                {
                    node->x = std::round(node->x / 8.0f) * 8.0f;   // encaixe leve
                    node->y = std::round(node->y / 8.0f) * 8.0f;
                }
                GraphRecord("Mover bloco", graphMoveBefore);
            }

            if (r.linkRequested)
            {
                std::string why;
                const std::string before = graph.SaveToString();
                if (graph.Link(r.fromNode, r.fromPin, r.toNode, r.toPin, &why)) GraphRecord("Ligar", before);
                else Notify("Não liga: " + why, VxNotifyKind::Warning);
            }

            if (r.unlinkRequested)
            {
                const std::string before = graph.SaveToString();
                graph.Unlink(r.unlinkNode, r.unlinkPin, r.unlinkInput);
                GraphRecord("Tirar fio", before);
            }

            if (r.rightClicked)
            {
                graphMenuX = r.graphX;
                graphMenuY = r.graphY;
                graphPendingNode = 0;

                if (r.rightClickedNode >= 0)
                {
                    graphSelected = r.rightClickedNode;
                    VertexContextMenu::OpenPopup(NodeMenu);
                }
                else
                {
                    VertexContextMenu::OpenPopup(AddMenu);
                }
            }

            if (r.linkDroppedEmpty)
            {
                graphMenuX = r.graphX;
                graphMenuY = r.graphY;
                graphPendingNode = r.pendingNode;
                graphPendingPin = r.pendingPin;
                graphPendingFromOutput = r.pendingFromOutput;
                VertexContextMenu::OpenPopup(AddMenu);
            }

            // Menu de adicionar (botao direito no vazio ou fio solto no vazio).
            if (VertexContextMenu::BeginPopup(AddMenu))
            {
                std::string category;
                bool open = false;

                for (const Vertex::NodeDef& def : Vertex::VisualNodeCatalog())
                {
                    if (def.category != category)
                    {
                        if (open) VertexContextMenu::EndSubmenu();
                        category = def.category;
                        open = VertexContextMenu::BeginSubmenu(category.c_str(), CategoryIcon(category));
                    }

                    if (open && VertexContextMenu::Item(def.title.c_str(), VxIcon::None))
                    {
                        const int created = GraphAddNode(def.type, graphMenuX, graphMenuY);

                        // Fio solto: liga no primeiro pino que combina.
                        if (graphPendingNode != 0)
                        {
                            const std::string before = graph.SaveToString();
                            bool linked = false;
                            if (graphPendingFromOutput)
                            {
                                for (const Vertex::PinDef& pin : def.inputs)
                                    if (!linked && graph.Link(graphPendingNode, graphPendingPin, created, pin.id)) linked = true;
                            }
                            else
                            {
                                for (const Vertex::PinDef& pin : def.outputs)
                                    if (!linked && graph.Link(created, pin.id, graphPendingNode, graphPendingPin)) linked = true;
                            }
                            if (linked) GraphRecord("Ligar", before);
                            graphPendingNode = 0;
                        }
                    }
                }

                if (open) VertexContextMenu::EndSubmenu();
                VertexContextMenu::End();
            }

            if (VertexContextMenu::BeginPopup(NodeMenu))
            {
                if (VertexContextMenu::Item("Duplicar", VxIcon::Copy, "Ctrl+D")) GraphDuplicateSelected();
                if (VertexContextMenu::Item("Apagar", VxIcon::Trash, "Delete")) GraphDeleteSelected();
                VertexContextMenu::End();
            }

            VertexLayout::Text("Arraste de um pino até outro para ligar; Alt+clique tira o fio. Botão direito: adicionar. Roda: zoom; botão do meio: mover.", true);
        }
        VertexLayout::EndChild();
        VertexLayout::SameLine();

        // ---- Propriedades do bloco ----
        if (VertexLayout::BeginChild("##grafoProps", height, true, propsWidth))
        {
            Vertex::GraphNode* node = graph.Find(graphSelected);

            if (!node)
            {
                VertexLayout::Text("Bloco", true);
                VertexLayout::TextWrapped("Clique num bloco para ver e mudar os valores das entradas sem fio.", true);
                VertexLayout::Spacing(8.0f);
                VertexLayout::Text("Cores dos fios:", true);
                VertexLayout::TextColored("  branco: fluxo (a ordem)", PinColor(Vertex::PinKind::Flow));
                VertexLayout::TextColored("  azul: objeto", PinColor(Vertex::PinKind::Object));
                VertexLayout::TextColored("  verde: número", PinColor(Vertex::PinKind::Number));
                VertexLayout::TextColored("  vermelho: sim/não", PinColor(Vertex::PinKind::Bool));
                VertexLayout::TextColored("  rosa: texto", PinColor(Vertex::PinKind::Text));
                VertexLayout::TextColored("  amarelo: vetor", PinColor(Vertex::PinKind::Vector));
            }
            else
            {
                DrawGraphNodeProperties(*node);
            }
        }
        VertexLayout::EndChild();

        // ---- Lua gerado ----
        if (graphShowLua)
        {
            VertexLayout::Spacing(6.0f);
            if (VertexLayout::BeginChild("##grafoLuaTexto", luaHeight, true))
            {
                VertexLayout::Text("Lua gerado (só leitura): é isto que roda no jogo.", true);
                VertexLayout::Text(graphCompiled.lua.c_str());
            }
            VertexLayout::EndChild();
        }
    }

    // Campo do valor de um pino (numero, sim/nao, vetor, tecla, arquivo, texto).
    // Usado pelo painel de blocos e pela aba Reacoes. key: identifica o texto em edicao.
    bool EditorApp::DrawPinValueField(const Vertex::PinDef& pin, std::string& value, const std::string& key)
    {
            bool changed = false;

            if (pin.kind == Vertex::PinKind::Number)
            {
                float number = static_cast<float>(std::atof(value.c_str()));
                if (VertexProperty::Float(pin.label.c_str(), number, 0.1f, 0.0f, 0.0f, "%g")) { value = FormatNumber(number); changed = true; }
            }
            else if (pin.kind == Vertex::PinKind::Bool)
            {
                bool flag = !(value == "false" || value == "0");
                if (VertexProperty::Bool(pin.label.c_str(), flag)) { value = flag ? "true" : "false"; changed = true; }
            }
            else if (pin.kind == Vertex::PinKind::Vector)
            {
                float v[3] = { 0.0f, 0.0f, 0.0f };
                std::sscanf(value.c_str(), "%f,%f,%f", &v[0], &v[1], &v[2]);
                if (VertexProperty::Vec3(pin.label.c_str(), v, 0.1f, "%g"))
                {
                    value = FormatNumber(v[0]) + "," + FormatNumber(v[1]) + "," + FormatNumber(v[2]);
                    changed = true;
                }
            }
            else if (pin.editor == "compare")
            {
                static const char* const ops[] = { ">", "<", ">=", "<=", "==", "~=" };
                static const char* const names[] = { "maior (>)", "menor (<)", "maior ou igual (>=)", "menor ou igual (<=)", "igual (==)", "diferente (~=)" };
                int chosen = 0;
                for (int i = 0; i < 6; ++i) if (value == ops[i]) chosen = i;
                if (VertexProperty::Enum(pin.label.c_str(), chosen, names, 6)) { value = ops[chosen]; changed = true; }
            }
            else if (pin.editor == "ease")
            {
                static const char* ids[] = { "suave", "linear", "entrada", "saida", "voltar", "mola", "quicar", "pular" };
                static const char* names[] = { "Suave", "Linear", "Começar devagar", "Terminar devagar", "Passar e voltar", "Mola", "Quicar",
                                               "Pular (sem caminho)" };
                int index = 0;
                for (int k = 0; k < 8; ++k) if (value == ids[k]) index = k;
                if (VertexProperty::Enum(pin.label.c_str(), index, names, 8, "Como o movimento anda").changed)
                {
                    value = ids[index];
                    changed = true;
                }
            }
            else if (pin.editor == "key")
            {
                static const char* const keys[] = { "E", "F", "Q", "R", "Space", "Return", "Escape", "Left Shift", "W", "A", "S", "D",
                                                    "Up", "Down", "Left", "Right", "1", "2", "3", "Tab" };
                int chosen = -1;
                for (int i = 0; i < 20; ++i) if (value == keys[i]) chosen = i;
                if (chosen < 0) chosen = 0;
                if (VertexProperty::Enum(pin.label.c_str(), chosen, keys, 20)) { value = keys[chosen]; changed = true; }
            }
            else if (pin.editor == "scene" || pin.editor == "sound" || pin.editor == "prefab" || pin.editor == "screen")
            {
                const std::string kind = pin.editor;
                auto accept = [kind](const std::string& path)
                {
                    const VxAssetType type = VertexAssetBrowser::Classify(path, false);
                    if (kind == "scene") return type == VxAssetType::Scene;
                    if (kind == "sound") return type == VxAssetType::Sound;
                    if (kind == "screen") return type == VxAssetType::UIScreen;
                    return type == VxAssetType::Prefab || type == VxAssetType::Model;
                };
                const VxIcon icon = kind == "scene" ? VxIcon::Scene : kind == "sound" ? VxIcon::Sound : kind == "screen" ? VxIcon::Layout : VxIcon::Prefab;
                if (VertexProperty::Asset(pin.label.c_str(), value, accept, icon, "(arraste do Navegador)")) changed = true;
            }
            else
            {
                auto found = graphFields.find(key);
                if (found == graphFields.end())
                {
                    std::array<char, 256> buffer{};
                    const size_t n = std::min(buffer.size() - 1, value.size());
                    std::copy(value.begin(), value.begin() + static_cast<std::ptrdiff_t>(n), buffer.begin());
                    found = graphFields.emplace(key, buffer).first;
                }
                auto& field = found->second;
                const char* tip = pin.kind == Vertex::PinKind::Object ? "Nome do objeto na cena (vazio = este objeto)" : nullptr;
                if (VertexProperty::Text(pin.label.c_str(), field.data(), field.size(), tip)) { value = field.data(); changed = true; }
            }

            return changed;
    }

    void EditorApp::DrawGraphNodeProperties(Vertex::GraphNode& node)
    {
        const Vertex::NodeDef* def = Vertex::FindNodeDef(node.type);

        if (!def)
        {
            VertexLayout::TextWrapped(("Bloco desconhecido: " + node.type).c_str());
            if (VertexButton("Apagar##grafoDesconhecido", VxButtonStyle::Danger, VxIcon::Trash)) GraphDeleteSelected();
            return;
        }

        if (graphFieldsFor != node.id)
        {
            graphFields.clear();
            graphFieldsFor = node.id;
        }

        VertexLayout::Title(def->title.c_str(), CategoryIcon(def->category));
        VertexLayout::TextWrapped(def->help.c_str(), true);
        VertexLayout::Spacing(4.0f);

        VertexProperty::SetUndoHooks(VxUndoHooks{
            [this](const std::string& label) { GraphRecord(label, graphFrameSnapshot); },
            []() {},
            [this]() { if (!graphUndoSteps.empty() && graphUndoSteps.back().text == graph.SaveToString()) graphUndoSteps.pop_back(); },
        });

        if (VertexProperty::Begin("##grafoCampos", 92.0f))
        {
            bool any = false;

            for (const Vertex::PinDef& pin : def->inputs)
            {
                if (pin.kind == Vertex::PinKind::Flow) continue;
                any = true;
                VertexLayout::PushId(pin.id.c_str());

                if (graph.LinkInto(node.id, pin.id))
                {
                    VertexProperty::ReadOnly(pin.label.c_str(), "(ligado por fio)");
                    VertexLayout::PopId();
                    continue;
                }

                std::string value = graph.Value(node, pin.id);
                const std::string key = std::to_string(node.id) + ":" + pin.id;
                const bool changed = DrawPinValueField(pin, value, key);

                if (changed) node.values[pin.id] = value;
                VertexLayout::PopId();
            }

            if (!any) VertexProperty::ReadOnly("Entradas", "(nenhuma para preencher)");
            VertexProperty::End();
        }

        InstallSceneUndoHooks();

        if (!def->outputs.empty())
        {
            std::string outs;
            for (const Vertex::PinDef& pin : def->outputs)
                if (pin.kind != Vertex::PinKind::Flow) outs += (outs.empty() ? "" : ", ") + pin.label + " (" + Vertex::PinKindName(pin.kind) + ")";
            if (!outs.empty()) VertexInspector::Hint(("Saídas: " + outs).c_str());
        }

        VertexLayout::Spacing(6.0f);
        if (VertexButton("Duplicar##grafoDup", VxButtonStyle::Ghost, VxIcon::Copy)) GraphDuplicateSelected();
        VertexLayout::SameLine();
        if (VertexButton("Apagar##grafoApagar", VxButtonStyle::Danger, VxIcon::Trash)) GraphDeleteSelected();
    }
}
