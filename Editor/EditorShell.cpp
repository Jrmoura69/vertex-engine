// Vertex Editor - a "casca" do editor: comandos (menus, barra principal e
// atalhos usam a mesma lista), paineis encaixaveis, arranjos salvos com
// nome, preferencias (tema, paleta, atalhos), estado da janela e avisos.

#include "EditorApp.h"
#include "EditorTheme.h"

#include "EditorConsole.h"
#include "EditorPaths.h"
#include "EditorPicking.h"

#include "Core/FileSystem.h"

#include <imgui.h>
#include <imgui_internal.h>
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iostream>

namespace fs = std::filesystem;

namespace VertexEditor
{
    namespace
    {
        VxShortcut Keys(const char* text)
        {
            VxShortcut shortcut;
            VxShortcut::Parse(text, shortcut);
            return shortcut;
        }

    }

    // =====================================================================
    // Montagem: paineis, comandos, ferramentas, preferencias
    // =====================================================================

    void EditorApp::BuildEditorShell()
    {
        // Paineis (a ordem e a do desenho: a cena primeiro, para o mouse).
        auto add = [this](const char* id, const char* title, VxIcon icon, bool* flag, std::function<void()> content, bool closable = true)
        {
            auto panel = std::make_unique<VertexFunctionPanel>(id, title, icon, std::move(content), VxWindow_None, true);
            panel->BindOpenFlag(flag);
            panel->closable = closable;
            panels.Add(std::move(panel));
        };

        add("SceneView", "Viewport", VxIcon::Viewport, &showViewport, [this]() { DrawSceneView(frameDelta); }, false);
        add("Hierarchy", "Hierarquia", VxIcon::Hierarchy, &showHierarchy, [this]() { DrawHierarchy(); });
        add("Inspector", "Inspetor", VxIcon::Inspector, &showInspector, [this]() { DrawInspector(); });
        add("Assets", "Navegador de Conteúdo", VxIcon::Folder, &showAssets, [this]() { DrawAssets(); });
        add("Console", "Console", VxIcon::Console, &showConsole, [this]() { DrawConsole(); });
        add("MaterialEditor", "Editor de Material", VxIcon::Material, &showMaterialEditor, [this]() { DrawMaterialEditor(); });
        add("UIEditor", "Editor de UI", VxIcon::Layout, &showUIEditor, [this]() { DrawUIEditor(); });
        add("Profiler", "Perfilador", VxIcon::Sliders, &showProfiler, [this]() { DrawProfiler(); });
        add("GraphEditor", "Script Visual", VxIcon::Link, &showGraphEditor, [this]() { DrawGraphEditor(); });
        add("Timeline", "Linha do Tempo", VxIcon::Animation, &showTimeline, [this]() { DrawTimeline(); });

        if (VertexPanel* materialPanel = panels.Find("MaterialEditor"))
        {
            materialPanel->dockWith = "Inspector";   // abre como aba ao lado do Inspetor
        }

        if (VertexPanel* uiPanel = panels.Find("UIEditor"))
        {
            uiPanel->dockWith = "SceneView";         // precisa de espaco: aba ao lado do Viewport
        }

        if (VertexPanel* graphPanel = panels.Find("GraphEditor"))
        {
            graphPanel->dockWith = "SceneView";      // aba ao lado do Viewport
        }

        if (VertexPanel* timelinePanel = panels.Find("Timeline"))
        {
            timelinePanel->dockWith = "Assets";       // embaixo, larga (aba ao lado do Navegador)
        }

        if (VertexPanel* profilerPanel = panels.Find("Profiler"))
        {
            profilerPanel->dockWith = "Console";     // aba ao lado do Console
        }

        RegisterCommands();
        RegisterTools();

        // Preferencias salvas: atalhos e paineis abertos.
        commands.ApplyCustomShortcuts(settings.shortcuts);
        panels.ApplyOpenStates(settings.panels);
        showViewport = true;   // a cena nao fecha
        renderer.SetWireframe(settings.wireframe);

        if (!prefPath.empty())
        {
            layouts.SetFolder(prefPath + "layouts");
        }

        InstallSceneUndoHooks();
    }

    bool EditorApp::PanelBegin(const char* id)
    {
        if (VertexPanel* panel = panels.Find(id))
        {
            return panel->Begin();
        }

        return ImGui::Begin(id);
    }

    void EditorApp::PanelEnd(const char* id)
    {
        if (VertexPanel* panel = panels.Find(id))
        {
            panel->End();
            return;
        }

        ImGui::End();
    }

    void EditorApp::Notify(const std::string& text, VxNotifyKind kind)
    {
        VertexNotification::Push(text, kind);

        // Tambem fica no Console (com o nivel certo).
        if (kind == VxNotifyKind::Error) std::cerr << "Erro: " << text << "\n";
        else if (kind == VxNotifyKind::Warning) std::cerr << "Aviso: " << text << "\n";
        else std::cout << text << "\n";
    }

    // =====================================================================
    // Comandos
    // =====================================================================

    void EditorApp::RegisterCommands()
    {
        auto hasProject = [this]() { return project.IsOpen(); };
        auto hasSelection = [this]() { return project.IsOpen() && GetSelected() != nullptr; };

        auto add = [this](const char* id, const char* label, const char* menu, const char* group, VxIcon icon, const char* keys,
                          std::function<void()> action, std::function<bool()> enabled = nullptr, std::function<bool()> checked = nullptr)
        {
            VxCommand command;
            command.id = id;
            command.label = label;
            command.menu = menu;
            command.group = group;
            command.icon = static_cast<int>(icon);
            command.defaultShortcut = Keys(keys);
            command.action = std::move(action);
            command.enabled = std::move(enabled);
            command.checked = std::move(checked);
            commands.Register(std::move(command));
        };

        // ---- Arquivo ----
        add("file.new", "Nova cena", "Arquivo", "cena", VxIcon::NewFile, "Ctrl+N",
            [this]() { RunAfterUnsavedCheck([this]() { NewScene(); }); }, hasProject);
        add("file.open", "Abrir cena...", "Arquivo", "cena", VxIcon::FolderOpen, "Ctrl+O",
            [this]() { RunAfterUnsavedCheck([this]() { ShowFileDialog(DialogKind::OpenScene); }); }, hasProject);
        add("file.save", "Salvar", "Arquivo", "cena", VxIcon::Save, "Ctrl+S",
            [this]()
            {
                // Com o Editor de Material em foco, Ctrl+S salva o material.
                if (MaterialEditorFocused()) { SaveMaterialEditor(); return; }
                if (UIEditorFocused()) { SaveUIEditor(); return; }
                if (GraphEditorFocused()) { SaveGraphEditor(); return; }
                if (SaveScene()) Notify("Cena salva", VxNotifyKind::Success);
            },
            hasProject);
        add("file.saveAs", "Salvar como...", "Arquivo", "cena", VxIcon::Save, "Ctrl+Shift+S", [this]() { StartSaveAs(); }, hasProject);
        add("file.import", "Importar arquivos...", "Arquivo", "assets", VxIcon::Import, "Ctrl+I",
            [this]() { ShowFileDialog(DialogKind::ImportAssets); }, hasProject);
        add("file.gameSettings", "Configurações do jogo...", "Arquivo", "jogo", VxIcon::Gear, "", [this]() { showGameSettings = true; }, hasProject);
        add("file.export", "Exportar jogo...", "Arquivo", "jogo", VxIcon::Build, "Ctrl+B", [this]()
        {
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
            Notify("Exportar pelo celular chega na próxima etapa. Por enquanto, exporte pelo PC.", VxNotifyKind::Info);
#else
            showExport = true;
#endif
        }, hasProject);
        add("file.startScene", "Usar como cena inicial do jogo", "Arquivo", "jogo", VxIcon::Star, "",
            [this]()
            {
                project.startScene = project.ToRelative(scenePath);
                std::string error;
                if (project.Save(error)) Notify("Cena inicial do projeto: " + project.startScene, VxNotifyKind::Success);
                else Notify(error, VxNotifyKind::Error);
            },
            [this]() { return project.IsOpen() && !scenePath.empty(); });
        add("file.projects", "Projetos (novo / abrir)...", "Arquivo", "projetos", VxIcon::Project, "", [this]() { openHub = true; });
        add("file.quit", "Sair", "Arquivo", "sair", VxIcon::Error, "", [this]() { RunAfterUnsavedCheck([this]() { running = false; }); });

        // ---- Editar ----
        VxCommand undoCommand;
        undoCommand.id = "edit.undo";
        undoCommand.label = "Desfazer";
        undoCommand.menu = "Editar";
        undoCommand.group = "historico";
        undoCommand.icon = static_cast<int>(VxIcon::Undo);
        undoCommand.defaultShortcut = Keys("Ctrl+Z");
        undoCommand.repeat = true;
        // Com o Editor de Material em foco, desfaz no material.
        undoCommand.action = [this]()
        {
            if (MaterialEditorFocused()) MaterialUndo();
            else if (UIEditorFocused()) UIEditorUndo();
            else if (GraphEditorFocused()) GraphUndo();
            else Undo();
        };
        undoCommand.enabled = [this]()
        {
            if (GraphEditorFocused()) return !graphUndoSteps.empty();
            if (UIEditorFocused()) return !uiUndoSteps.empty();
            return MaterialEditorFocused() ? materialDoc.CanUndo() : undo.CanUndo();
        };
        undoCommand.dynamicLabel = [this]()
        {
            if (GraphEditorFocused()) return graphUndoSteps.empty() ? std::string("Desfazer") : "Desfazer " + graphUndoSteps.back().label;
            if (UIEditorFocused()) return uiUndoSteps.empty() ? std::string("Desfazer") : "Desfazer " + uiUndoSteps.back().label;
            if (MaterialEditorFocused()) return materialDoc.CanUndo() ? "Desfazer " + materialDoc.UndoLabel() : std::string("Desfazer");
            return undo.CanUndo() ? "Desfazer " + undo.GetUndoLabel() : std::string("Desfazer");
        };
        commands.Register(undoCommand);

        VxCommand redoCommand = undoCommand;
        redoCommand.id = "edit.redo";
        redoCommand.label = "Refazer";
        redoCommand.icon = static_cast<int>(VxIcon::Redo);
        redoCommand.defaultShortcut = Keys("Ctrl+Y");
        redoCommand.action = [this]()
        {
            if (MaterialEditorFocused()) MaterialRedo();
            else if (UIEditorFocused()) UIEditorRedo();
            else if (GraphEditorFocused()) GraphRedo();
            else Redo();
        };
        redoCommand.enabled = [this]()
        {
            if (GraphEditorFocused()) return !graphRedoSteps.empty();
            if (UIEditorFocused()) return !uiRedoSteps.empty();
            return MaterialEditorFocused() ? materialDoc.CanRedo() : undo.CanRedo();
        };
        redoCommand.dynamicLabel = [this]()
        {
            if (GraphEditorFocused()) return graphRedoSteps.empty() ? std::string("Refazer") : "Refazer " + graphRedoSteps.back().label;
            if (UIEditorFocused()) return uiRedoSteps.empty() ? std::string("Refazer") : "Refazer " + uiRedoSteps.back().label;
            if (MaterialEditorFocused()) return materialDoc.CanRedo() ? "Refazer " + materialDoc.RedoLabel() : std::string("Refazer");
            return undo.CanRedo() ? "Refazer " + undo.GetRedoLabel() : std::string("Refazer");
        };
        commands.Register(redoCommand);

        // Ctrl+Shift+Z tambem refaz (fora do menu).
        redoCommand.id = "edit.redoAlt";
        redoCommand.menu.clear();
        redoCommand.defaultShortcut = Keys("Ctrl+Shift+Z");
        commands.Register(redoCommand);

        // Com o Editor de UI em foco, duplicar/apagar agem no elemento da tela.
        auto uiOrScene = [this, hasSelection]()
        {
            if (GraphEditorFocused()) return graphSelected > 0;
            return UIEditorFocused() ? uiSelected >= 0 : hasSelection();
        };
        add("edit.duplicate", "Duplicar", "Editar", "objeto", VxIcon::Copy, "Ctrl+D",
            [this]()
            {
                if (GraphEditorFocused()) GraphDuplicateSelected();
                else if (UIEditorFocused()) UIEditorDuplicate();
                else DuplicateSelected();
            }, uiOrScene);
        add("edit.delete", "Apagar", "Editar", "objeto", VxIcon::Trash, "Delete",
            [this]()
            {
                if (GraphEditorFocused()) GraphDeleteSelected();
                else if (UIEditorFocused()) UIEditorDelete();
                else DeleteSelected();
            }, uiOrScene);
        add("edit.rename", "Renomear", "Editar", "objeto", VxIcon::Pencil, "F2",
            [this]()
            {
                if (Vertex::GameObject* selected = GetSelected())
                {
                    renamingId = selectedId;
                    renameFocus = true;
                    std::snprintf(renameBuffer, sizeof(renameBuffer), "%s", selected->GetName());
                }
            },
            hasSelection);
        add("edit.focus", "Focar no selecionado", "Editar", "objeto", VxIcon::Search, "F", [this]() { FocusSelected(); }, hasSelection);
        add("edit.selectAll", "Selecionar tudo", "Editar", "selecao", VxIcon::List, "Ctrl+A", [this]() { SelectAll(); }, hasProject);
        add("edit.deselect", "Tirar seleção", "Editar", "selecao", VxIcon::Error, "", [this]() { Select(nullptr); }, hasSelection);
        add("edit.hide", "Esconder / mostrar", "Editar", "selecao", VxIcon::EyeOff, "H",
            [this]()
            {
                const std::vector<Vertex::GameObject*> objects = SelectedObjects();
                if (objects.empty()) return;
                const bool show = !objects.front()->IsActive();
                RecordUndo(show ? "Mostrar objeto" : "Esconder objeto");
                for (Vertex::GameObject* object : objects) object->SetActive(show);
            },
            hasSelection);
        add("edit.lock", "Travar / destravar seleção na cena", "Editar", "selecao", VxIcon::Lock, "Ctrl+L",
            [this]()
            {
                const std::vector<Vertex::GameObject*> objects = SelectedObjects();
                if (objects.empty()) return;
                const bool lock = !objects.front()->IsLocked();
                RecordUndo(lock ? "Travar objeto" : "Destravar objeto");
                for (Vertex::GameObject* object : objects) object->SetLocked(lock);
                Notify(lock ? "Travado: não seleciona mais clicando na cena" : "Destravado");
            },
            hasSelection);
        add("edit.preferences", "Preferências...", "Editar", "preferencias", VxIcon::Gear, "Ctrl+Comma", [this]() { showPreferences = true; });

        // ---- Cena (Play) ----
        add("scene.play", "Play / Parar", "Cena", "play", VxIcon::Play, "Ctrl+P",
            [this]() { if (IsPlaying()) StopPlay(); else StartPlay(); }, hasProject, [this]() { return IsPlaying(); });
        if (VxCommand* play = commands.Find("scene.play"))
        {
            play->dynamicLabel = [this]() { return std::string(IsPlaying() ? "Parar" : "Play"); };
        }
        add("scene.pause", "Pausar / continuar", "Cena", "play", VxIcon::Pause, "Ctrl+Shift+P", [this]() { TogglePause(); },
            [this]() { return IsPlaying(); }, [this]() { return playState == PlayState::Paused; });
        add("scene.step", "Avançar um frame", "Cena", "play", VxIcon::Step, "Ctrl+Alt+P", [this]() { StepFrame(); }, [this]() { return IsPlaying(); });
        add("scene.testGame", "Testar em janela separada", "Cena", "jogo", VxIcon::Gamepad, "F5", [this]() { TestInGame(); }, hasProject);

        // ---- Viewport ----
        using Op = Vertex::TransformGizmo::Operation;
        auto gizmoFree = [this]() { return project.IsOpen() && !gizmoDragging && !TerrainModeActive(); };
        add("view.translate", "Mover", "Viewport", "gizmo", VxIcon::Move, "W", [this]() { gizmo.SetOperation(Op::Translate); }, gizmoFree,
            [this]() { return gizmo.GetOperation() == Op::Translate; });
        add("view.rotate", "Girar", "Viewport", "gizmo", VxIcon::Rotate, "E", [this]() { gizmo.SetOperation(Op::Rotate); }, gizmoFree,
            [this]() { return gizmo.GetOperation() == Op::Rotate; });
        add("view.scale", "Escalar", "Viewport", "gizmo", VxIcon::Scale, "R", [this]() { gizmo.SetOperation(Op::Scale); }, gizmoFree,
            [this]() { return gizmo.GetOperation() == Op::Scale; });
        add("view.space", "Eixos do objeto (local)", "Viewport", "gizmo", VxIcon::Local, "X",
            [this]()
            {
                const bool local = gizmo.GetSpace() == Vertex::TransformGizmo::Space::Local;
                gizmo.SetSpace(local ? Vertex::TransformGizmo::Space::World : Vertex::TransformGizmo::Space::Local);
            },
            hasProject, [this]() { return gizmo.GetSpace() == Vertex::TransformGizmo::Space::Local; });
        add("view.snap", "Encaixe (passos fixos)", "Viewport", "gizmo", VxIcon::Magnet, "", [this]() { settings.snap = !settings.snap; }, hasProject,
            [this]() { return settings.snap; });
        add("view.grid", "Grade", "Viewport", "exibir", VxIcon::Grid, "G", [this]() { settings.showGrid = !settings.showGrid; }, hasProject,
            [this]() { return settings.showGrid; });
        add("view.shaded", "Sombreado", "Viewport", "modo", VxIcon::Lit, "Alt+4",
            [this]() { settings.wireframe = false; renderer.SetWireframe(false); }, hasProject, [this]() { return !settings.wireframe; });
        add("view.wireframe", "Arame (wireframe)", "Viewport", "modo", VxIcon::Wireframe, "Alt+2",
            [this]() { settings.wireframe = true; renderer.SetWireframe(true); }, hasProject, [this]() { return settings.wireframe; });

        // ---- Janela ----
        add("window.resetLayout", "Restaurar arranjo padrão", "", "", VxIcon::Layout, "",
            [this]()
            {
                dockspace.ResetToDefault();
                for (const auto& panel : panels.All()) panel->SetOpen(true);
                Notify("Arranjo padrão restaurado");
            });
        add("window.saveLayout", "Salvar arranjo...", "", "", VxIcon::Save, "", [this]() { openSaveLayout = true; });

        // ---- Ajuda ----
        add("help.shortcuts", "Atalhos do editor", "Ajuda", "ajuda", VxIcon::Keyboard, "F1",
            [this]() { showPreferences = true; preferencesTab = 1; });
        add("help.tutorial", "Tutorial: seu primeiro jogo", "Ajuda", "tutorial aprender", VxIcon::Play, "",
            [this]() { OpenGuide("Tutorial.md"); });
        add("help.guides", "Guias e tutoriais", "Ajuda", "aprender guia manual documentacao", VxIcon::File, "",
            [this]() { OpenGuide(guideFile.empty() ? "Tutorial.md" : guideFile); });
        add("help.about", "Sobre a Vertex Engine", "Ajuda", "sobre", VxIcon::Info, "", [this]() { openAboutPopup = true; });
    }

    bool EditorApp::CommandAllowed(const VxCommand& command) const
    {
        // Voando com a camera: o teclado e da camera.
        if (flying)
        {
            return false;
        }

        // Jogando com a cena em foco: o teclado e do jogo (menos os do Play).
        if (playState == PlayState::Playing && sceneFocused)
        {
            return command.id.rfind("scene.", 0) == 0;
        }

        // Atalhos de uma ferramenta so com ela ativa (o enabled ja diz).
        return true;
    }

    void EditorApp::HandleShortcuts()
    {
        VertexMenuBar::ProcessShortcuts(commands, [this](const VxCommand& command) { return CommandAllowed(command); });
    }

    // =====================================================================
    // Barra de menus e barra principal
    // =====================================================================

    void EditorApp::DrawWindowMenu()
    {
        for (const auto& panel : panels.All())
        {
            if (!panel->showInWindowMenu) continue;
            bool open = panel->IsOpen();
            const std::string label = panel->Title() + "###janela_" + panel->Id();

            if (VertexContextMenu::Item(label.c_str(), panel->GetIcon(), nullptr, panel->closable || !open, open))
            {
                panel->SetOpen(!open);
                if (!open) panels.Focus(panel->Id());
            }
        }

        VertexContextMenu::Separator();

        if (VertexContextMenu::BeginSubmenu("Arranjos", VxIcon::Layout))
        {
            VertexMenuBar::CommandItem(commands, "window.saveLayout");
            VertexMenuBar::CommandItem(commands, "window.resetLayout");
            const std::vector<std::string> saved = layouts.List();

            if (!saved.empty())
            {
                VertexContextMenu::Separator();
            }

            for (const std::string& name : saved)
            {
                if (VertexContextMenu::Item(name.c_str(), VxIcon::Layout, nullptr, true, name == settings.lastLayout))
                {
                    if (dockspace.LoadNamed(layouts, name))
                    {
                        settings.lastLayout = name;
                        Notify("Arranjo \"" + name + "\" aplicado");
                    }
                }
            }

            VertexContextMenu::EndSubmenu();
        }
    }

    void EditorApp::DrawMenuBar()
    {
        const bool compact = PhoneLayout();
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, touchUI ? ImVec2(14.0f, 11.0f) : ImVec2(10.0f, 7.0f));

        if (!ImGui::BeginMainMenuBar())
        {
            ImGui::PopStyleVar();
            return;
        }

        // Logo + nome da engine (a marca fica no canto, como nos softwares 3D).
        if (Texture* logo = menuLogo.get())
        {
            const float size = ImGui::GetFrameHeight() - 6.0f;
            ImGui::SetCursorPosY((ImGui::GetWindowHeight() - size) * 0.5f);
            ImGui::Image(static_cast<ImTextureID>(static_cast<std::uintptr_t>(logo->GetID())), ImVec2(size, size),
                         ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f));
            ImGui::SameLine(0.0f, 6.0f);
        }

        if (!compact)
        {
            if (Theme::Bold()) ImGui::PushFont(Theme::Bold(), 0.0f);
            ImGui::SetCursorPosY((ImGui::GetWindowHeight() - ImGui::GetTextLineHeight()) * 0.5f);
            ImGui::TextUnformatted("VERTEX");
            ImGui::SameLine(0.0f, 5.0f);
            ImGui::SetCursorPosY((ImGui::GetWindowHeight() - ImGui::GetTextLineHeight()) * 0.5f);
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Theme::Accent), "ENGINE");
            if (Theme::Bold()) ImGui::PopFont();
            ImGui::SameLine(0.0f, 18.0f);
        }

        const bool hasProject = project.IsOpen();

        std::vector<VertexMenuBar::Extra> extras;

        // Arquivo: projetos recentes (lista que muda).
        extras.push_back({ "Arquivo", false, [this]()
        {
            if (VertexContextMenu::BeginSubmenu("Projetos recentes", VxIcon::Project, !settings.recentProjects.empty()))
            {
                const std::vector<std::string> recent = settings.recentProjects;

                for (const std::string& path : recent)
                {
                    if (VertexContextMenu::Item(path.c_str()))
                    {
                        RunAfterUnsavedCheck([this, path]() { OpenProject(path); });
                    }
                }

                VertexContextMenu::EndSubmenu();
            }
        }, nullptr });

        // Objeto: criar (cubo, luz, terreno, agua...).
        extras.push_back({ "Objeto", true, [this]() { DrawCreateMenuItems(nullptr); }, [hasProject]() { return hasProject; } });

        // Ferramentas: cada modulo registrado.
        extras.push_back({ "Ferramentas", true, [this]()
        {
            for (const auto& tool : tools.All())
            {
                const bool active = tools.Active() == tool.get();
                const std::string label = std::string(tool->Name()) + "###ferramenta_" + tool->Id();
                const VxCommand* command = commands.Find(std::string("tools.") + tool->Id());
                const std::string keys = command ? command->shortcut.ToString() : std::string();

                if (VertexContextMenu::Item(label.c_str(), static_cast<VxIcon>(tool->Icon()), keys.empty() ? nullptr : keys.c_str(),
                                            active || tool->CanActivate(), active))
                {
                    commands.Execute(std::string("tools.") + tool->Id());
                }

                if (*tool->Description() && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
                {
                    ImGui::SetTooltip("%s", tool->Description());
                }

                if (active) tool->DrawMenuItems();
            }

            ImGui::Separator();

            if (VertexContextMenu::Item("Calcular sondas de luz", VxIcon::Light, nullptr, true, false))
            {
                bakeProbesRequested = true;
            }
        }, [hasProject]() { return hasProject; } });

        extras.push_back({ "Janela", true, [this]() { DrawWindowMenu(); }, nullptr });

        VertexMenuBar::DrawMenus(commands, { "Arquivo", "Editar", "Objeto", "Cena", "Viewport", "Ferramentas", "Janela", "Ajuda" }, extras, compact);

        // Celular: os botoes da barra principal aqui, e o nome da cena no fim.
        if (compact)
        {
            ImGui::SameLine(0.0f, 12.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 6.0f));
            DrawPhoneToolbar();
            ImGui::PopStyleVar();
            const std::string name = scenePath.empty() ? std::string("Cena nova") : FromPath(ToPath(scenePath).stem());
            ImGui::TextDisabled("%s%s", name.c_str(), dirty ? " *" : "");
            ImGui::EndMainMenuBar();
            ImGui::PopStyleVar();
            return;
        }

        // Direita: FPS e o objeto/cena atual.
        char fps[64];
        std::snprintf(fps, sizeof(fps), "%.0f FPS", ImGui::GetIO().Framerate);
        const float width = ImGui::CalcTextSize(fps).x + 16.0f;
        ImGui::SameLine(ImGui::GetWindowWidth() - width);
        ImGui::TextDisabled("%s", fps);

        ImGui::EndMainMenuBar();
        ImGui::PopStyleVar();
    }

    // Celular deitado: menu + botoes numa linha so (sobra altura para a cena).
    void EditorApp::DrawPhoneToolbar()
    {
        VertexToolbar::Command(commands, "edit.undo");
        VertexToolbar::Command(commands, "edit.redo");
        VertexToolbar::Command(commands, "file.save");

        if (VertexToolbar::Button("##criar", VxIcon::Cube, "Criar objeto", false, project.IsOpen()))
        {
            VertexContextMenu::OpenPopup("criarObjetoBarra");
        }
        if (VertexContextMenu::BeginPopup("criarObjetoBarra"))
        {
            DrawCreateMenuItems(nullptr);
            VertexContextMenu::End();
        }
        ImGui::SameLine();

        VertexToolbar::Separator();
        const bool playing = IsPlaying();
        VertexToolbar::Command(commands, "scene.play", playing ? Theme::ErrorColor : Theme::PlayGreen);
        if (VxCommand* play = commands.Find("scene.play")) play->icon = static_cast<int>(playing ? VxIcon::Stop : VxIcon::Play);
        VertexToolbar::Command(commands, "scene.pause");
        VertexToolbar::Separator();

        if (VertexToolbar::Button("##mais", VxIcon::List, "Mais", false, true))
        {
            VertexContextMenu::OpenPopup("barraMais");
        }
        if (VertexContextMenu::BeginPopup("barraMais"))
        {
            for (const char* id : { "file.new", "file.open", "file.import", "scene.step", "scene.testGame", "file.export", "file.gameSettings", "edit.preferences" })
            {
                VertexMenuBar::CommandItem(commands, id);
            }
            ImGui::Separator();
            for (const auto& tool : tools.All())
            {
                const bool enabled = project.IsOpen() && (tools.Active() == tool.get() || tool->CanActivate());
                if (VertexContextMenu::Item(tool->Name(), static_cast<VxIcon>(tool->Icon()), nullptr, enabled, tools.Active() == tool.get())) commands.Execute(std::string("tools.") + tool->Id());
            }
            VertexContextMenu::End();
        }
    }

    void EditorApp::DrawMainToolbar()
    {
        // Celular: os botoes ficam na mesma linha do menu (DrawPhoneToolbar).
        if (PhoneLayout())
        {
            return;
        }

        if (!VertexToolbar::BeginMain("##barraPrincipal"))
        {
            VertexToolbar::EndMain();
            return;
        }


        VertexToolbar::Command(commands, "edit.undo");
        VertexToolbar::Command(commands, "edit.redo");
        VertexToolbar::Separator();
        VertexToolbar::Command(commands, "file.save");
        VertexToolbar::Command(commands, "file.new");
        VertexToolbar::Command(commands, "file.open");
        VertexToolbar::Command(commands, "file.import");
        VertexToolbar::Separator();

        // Criar objeto (o mesmo menu Objeto, num botao).
        if (VertexToolbar::Button("##criar", VxIcon::Cube, "Criar objeto", false, project.IsOpen()))
        {
            VertexContextMenu::OpenPopup("criarObjetoBarra");
        }

        if (VertexContextMenu::BeginPopup("criarObjetoBarra"))
        {
            DrawCreateMenuItems(nullptr);
            VertexContextMenu::End();
        }

        ImGui::SameLine();

        // Ferramentas (terreno, folhagem...).
        for (const auto& tool : tools.All())
        {
            const std::string id = std::string("##ferramenta_") + tool->Id();
            const VxCommand* command = commands.Find(std::string("tools.") + tool->Id());
            std::string tip = tool->Name();
            if (command && !command->shortcut.IsEmpty()) tip += "  (" + command->shortcut.ToString() + ")";
            if (*tool->Description()) tip += std::string("\n") + tool->Description();

            if (VertexToolbar::Button(id.c_str(), static_cast<VxIcon>(tool->Icon()), tip.c_str(), tools.Active() == tool.get(),
                                      project.IsOpen() && (tools.Active() == tool.get() || tool->CanActivate())))
            {
                commands.Execute(std::string("tools.") + tool->Id());
            }
        }

        VertexToolbar::Separator();

        // Play / Pausar / Frame no meio.
        const float playWidth = ImGui::GetFrameHeight() * 3.0f + 12.0f + 120.0f;
        const float center = ImGui::GetWindowWidth() * 0.5f - playWidth * 0.5f;
        if (ImGui::GetCursorPosX() < center) ImGui::SetCursorPosX(center);

        const bool playing = IsPlaying();
        VertexToolbar::Command(commands, "scene.play", playing ? Theme::ErrorColor : Theme::PlayGreen);
        if (VxCommand* play = commands.Find("scene.play")) play->icon = static_cast<int>(playing ? VxIcon::Stop : VxIcon::Play);
        VertexToolbar::Command(commands, "scene.pause");
        VertexToolbar::Command(commands, "scene.step");

        if (playing)
        {
            VertexToolbar::Label((std::string(playState == PlayState::Paused ? "PAUSADO  " : "JOGANDO  ") + std::to_string(static_cast<int>(playTime)) + " s").c_str(), false);
        }

        // Modo prefab: o que esta sendo editado e como voltar.
        if (InPrefabMode())
        {
            VertexToolbar::Separator();
            VertexToolbar::Label(("PREFAB: " + FromPath(ToPath(prefabEditPath).filename()) + (dirty ? " *" : "")).c_str(), false);

            if (VertexToolbar::Button("##salvarPrefab", VxIcon::Save, "Salvar o prefab (Ctrl+S)", false, true, Theme::AccentBright))
            {
                SavePrefabMode();
            }

            if (VertexToolbar::Button("##voltarCena", VxIcon::ArrowLeft, "Voltar à cena (as cópias do prefab são atualizadas)", false, true,
                                      Theme::AccentBright))
            {
                RequestExitPrefabMode();
            }
        }

        VertexToolbar::Separator();
        VertexToolbar::Command(commands, "scene.testGame", Theme::Accent);
        VertexToolbar::Command(commands, "file.export");
        VertexToolbar::Command(commands, "file.gameSettings");

        // Direita: plataforma do build (a do computador atual) e preferencias.
#if defined(_WIN32)
        const char* platform = "Plataforma: Windows";
#elif defined(__APPLE__)
        const char* platform = "Plataforma: macOS";
#else
        const char* platform = "Plataforma: Linux";
#endif
        const float right = ImGui::CalcTextSize(platform).x + ImGui::GetFrameHeight() + 24.0f;
        VertexToolbar::AlignRight(right);
        VertexToolbar::Label(platform);
        ImGui::SetItemTooltip("Exportar gera o jogo para o sistema em que o editor está rodando.");
        VertexToolbar::Command(commands, "edit.preferences");

        VertexToolbar::EndMain();
    }

    void EditorApp::DrawDockSpace()
    {
        VxDockLayout defaults;

        // Celular: a cena e, embaixo (em pe) ou do lado (deitado), uma aba por painel.
        const ImVec2 size = ImGui::GetMainViewport()->Size;
        const int key = PhoneLayout() ? (size.y > size.x ? 2 : 1) : 0;

        if (key != lastLayoutKey)
        {
            lastLayoutKey = key;
            dockspace.ResetToDefault();
            phoneTabFocus = key != 0 ? 4 : 0;   // a aba da frente no celular (depois do encaixe montado)
        }

        if (phoneTabFocus > 0 && --phoneTabFocus == 0)
        {
            panels.Focus("Hierarchy");
        }

        std::vector<std::string> tabs = { "Hierarchy", "Inspector", "Assets", "Console" };
        for (const auto& panel : panels.All())
        {
            const std::string& id = panel->Id();
            if (id.rfind("tool.", 0) == 0) tabs.push_back(id);
        }

        if (key == 2)
        {
            defaults.center = { "SceneView" };
            defaults.bottom = tabs;
            defaults.bottomRatio = 0.5f;
        }
        else if (key == 1)
        {
            defaults.center = { "SceneView" };
            defaults.right = tabs;
            defaults.rightRatio = 0.42f;
        }
        else
        {
            defaults.center = { "SceneView" };
            defaults.left = { "Hierarchy" };
            defaults.right = { "Inspector" };
            defaults.rightBottom = { "Console" };
            defaults.bottom = { "Assets" };

            // Paineis das ferramentas vao junto com o Inspetor.
            for (size_t i = 4; i < tabs.size(); ++i) defaults.right.push_back(tabs[i]);
        }

        dockspace.Draw(panels, defaults);

        // Celular: a cena sem a aba "Viewport" em cima (mais altura para ela).
        if (const VertexPanel* scenePanel = panels.Find("SceneView"))
        {
            if (ImGuiWindow* window = ImGui::FindWindowByName(scenePanel->WindowName().c_str()); window && window->DockNode)
            {
                if (key != 0) window->DockNode->LocalFlags |= ImGuiDockNodeFlags_HiddenTabBar;
                else window->DockNode->LocalFlags &= ~ImGuiDockNodeFlags_HiddenTabBar;
            }
        }

        // Celular: sem o X do grupo de abas (fechar a Hierarquia sem querer).
        if (const VertexPanel* hierarchyPanel = panels.Find("Hierarchy"))
        {
            if (ImGuiWindow* window = ImGui::FindWindowByName(hierarchyPanel->WindowName().c_str()); window && window->DockNode)
            {
                if (key != 0) window->DockNode->LocalFlags |= ImGuiDockNodeFlags_NoCloseButton;
                else window->DockNode->LocalFlags &= ~ImGuiDockNodeFlags_NoCloseButton;
            }
        }
    }

    // =====================================================================
    // Estado da janela
    // =====================================================================

    void EditorApp::RestoreWindowState()
    {
        if (!window || options.frames > 0 || options.selfTest)
        {
            return;   // testes e fotos usam o tamanho da linha de comando
        }

        if (settings.windowWidth >= 640 && settings.windowHeight >= 400)
        {
            SDL_SetWindowSize(window, settings.windowWidth, settings.windowHeight);
        }

        if (settings.windowX != -1 && settings.windowY != -1)
        {
            // So se o ponto ainda estiver numa tela (monitor desligado = centro).
            int count = 0;
            SDL_DisplayID* displays = SDL_GetDisplays(&count);
            bool visible = false;

            for (int i = 0; displays && i < count; ++i)
            {
                SDL_Rect bounds;

                if (SDL_GetDisplayBounds(displays[i], &bounds) && settings.windowX >= bounds.x - 50 && settings.windowY >= bounds.y - 50 &&
                    settings.windowX < bounds.x + bounds.w - 100 && settings.windowY < bounds.y + bounds.h - 100)
                {
                    visible = true;
                }
            }

            SDL_free(displays);

            if (visible)
            {
                SDL_SetWindowPosition(window, settings.windowX, settings.windowY);
            }
        }

        if (settings.windowMaximized || settings.windowWidth == 0)
        {
            SDL_MaximizeWindow(window);
        }
    }

    void EditorApp::SaveWindowState()
    {
        if (window && options.frames == 0 && !options.selfTest)
        {
            const SDL_WindowFlags flags = SDL_GetWindowFlags(window);
            settings.windowMaximized = (flags & SDL_WINDOW_MAXIMIZED) != 0;

            if (!settings.windowMaximized && !(flags & SDL_WINDOW_MINIMIZED))
            {
                SDL_GetWindowPosition(window, &settings.windowX, &settings.windowY);
                SDL_GetWindowSize(window, &settings.windowWidth, &settings.windowHeight);
            }
        }

        settings.panels = panels.OpenStates();
        settings.shortcuts = commands.CustomShortcuts();
    }

    // =====================================================================
    // Tema e preferencias
    // =====================================================================

    void EditorApp::ApplyTheme()
    {
        const VxPalette* base = VxPalette::FindPreset(settings.theme);
        palette = base ? *base : VxPalette::Default();
        palette.FromPairs(settings.paletteOverrides);
        if (base) palette.light = base->light;

        Theme::Options options;
        options.scale = settings.uiScale;
        options.touch = touchUI;
        options.palette = palette;
        Theme::Apply(options);
    }

    void EditorApp::DrawPreferencesAppearance(bool& changed)
    {
        ImGui::SeparatorText("Gráficos");
        {
            const char* ids[] = { "auto", "vulkan", "opengl", "gles" };
            const char* names[] = { "Automático (Vulkan se der, senão OpenGL)", "Vulkan", "OpenGL 3.3", "OpenGL ES 3.0 (como no celular)" };
            int current = 0;
            for (int i = 0; i < 4; ++i) if (settings.graphics == ids[i]) current = i;
            ImGui::SetNextItemWidth(320.0f);
            if (ImGui::Combo("##graficos", &current, names, 4))
            {
                settings.graphics = ids[current];
                changed = true;
            }
            const Vertex::RHI::DeviceInfo& gpu = Vertex::RHI::Get().GetInfo();
            ImGui::TextDisabled("Agora: %s — %s", gpu.version.c_str(), gpu.device.c_str());
            if (!renderer.GetFallbackReason().empty())
            {
                ImGui::TextDisabled("Vulkan indisponível aqui: %s", renderer.GetFallbackReason().c_str());
            }
            ImGui::TextDisabled("A troca vale ao abrir o editor de novo.");
        }


        ImGui::SeparatorText("Salvamento automático");
        {
            const float choices[] = { 0.0f, 1.0f, 3.0f, 5.0f, 10.0f };
            const char* names[] = { "Desligado", "A cada 1 minuto", "A cada 3 minutos", "A cada 5 minutos", "A cada 10 minutos" };
            int current = 2;
            for (int i = 0; i < 5; ++i) if (std::fabs(settings.autosaveMinutes - choices[i]) < 0.01f) current = i;
            ImGui::SetNextItemWidth(320.0f);
            if (ImGui::Combo("##autosave", &current, names, 5))
            {
                settings.autosaveMinutes = choices[current];
                autosave.ResetTimer();
                changed = true;
            }
            ImGui::TextDisabled("Uma cópia da cena com alterações vai para .vertex/autosave; o arquivo da cena só muda com Ctrl+S.");
        }

        ImGui::SeparatorText("Modo toque");
        {
            const char* ids[] = { "auto", "on", "off" };
            const char* names[] = { "Automático (liga ao tocar na tela; no celular sempre)", "Ligado", "Desligado" };
            int current = 0;
            for (int i = 0; i < 3; ++i) if (settings.touchMode == ids[i]) current = i;
            ImGui::SetNextItemWidth(380.0f);
            if (ImGui::Combo("##toque", &current, names, 3))
            {
                settings.touchMode = ids[current];
                SetTouchUI(settings.touchMode == "on" || (settings.touchMode == "auto" && touchUI));
                changed = true;
            }
            ImGui::TextDisabled("Botões maiores, 1 dedo gira a cena, 2 dedos arrastam e dão zoom, segurar abre o menu.");
        }

        ImGui::SeparatorText("Tamanho da interface");
        const float sizes[] = { 0.85f, 1.0f, 1.15f, 1.3f, 1.5f };
        const char* sizeNames[] = { "Pequeno", "Normal", "Médio", "Grande", "Enorme" };

        for (int i = 0; i < 5; ++i)
        {
            if (i > 0) ImGui::SameLine();
            const bool chosen = std::fabs(settings.uiScale - sizes[i]) < 0.01f;

            if (VertexButton(sizeNames[i], chosen ? VxButtonStyle::Primary : VxButtonStyle::Secondary))
            {
                settings.uiScale = sizes[i];
                changed = true;
            }
        }

        float percent = settings.uiScale * 100.0f;
        ImGui::SetNextItemWidth(260.0f);
        if (ImGui::SliderFloat("##escala", &percent, 75.0f, 300.0f, "%.0f%%")) settings.uiScale = percent / 100.0f;
        if (ImGui::IsItemDeactivatedAfterEdit()) changed = true;   // so ao soltar (senao a barra foge)

        ImGui::SeparatorText("Tema");

        for (const VxPalette& preset : VxPalette::Presets())
        {
            ImGui::PushID(preset.name.c_str());
            const bool chosen = settings.theme == preset.name;
            const ImVec2 at = ImGui::GetCursorScreenPos();
            const float w = 118.0f;
            const float h = 66.0f;

            if (ImGui::InvisibleButton("##tema", ImVec2(w, h)))
            {
                settings.theme = preset.name;
                settings.paletteOverrides.clear();
                changed = true;
            }

            // Miniatura do tema: fundo, paineis, destaque e texto.
            ImDrawList* draw = ImGui::GetWindowDrawList();
            draw->AddRectFilled(at, ImVec2(at.x + w, at.y + h), Theme::Color(preset.background), 6.0f);
            draw->AddRectFilled(ImVec2(at.x + 6, at.y + 14), ImVec2(at.x + 40, at.y + h - 6), Theme::Color(preset.panel), 3.0f);
            draw->AddRectFilled(ImVec2(at.x + 44, at.y + 14), ImVec2(at.x + w - 6, at.y + 34), Theme::Color(preset.panelAlt), 3.0f);
            draw->AddRectFilled(ImVec2(at.x + 44, at.y + 38), ImVec2(at.x + 80, at.y + 48), Theme::Color(preset.accent), 3.0f);
            draw->AddRectFilled(ImVec2(at.x + 10, at.y + 20), ImVec2(at.x + 36, at.y + 26), Theme::Color(preset.selection), 2.0f);
            draw->AddText(ImVec2(at.x + 8, at.y + 1), Theme::Color(preset.text), preset.name.c_str());
            draw->AddRect(at, ImVec2(at.x + w, at.y + h), chosen ? Theme::Accent : Theme::Border, 6.0f, 0, chosen ? 2.0f : 1.0f);
            ImGui::PopID();
            ImGui::SameLine();
        }

        ImGui::NewLine();
        ImGui::SeparatorText("Paleta (ajuste fino)");
        VertexInspector::Hint("Mude uma cor e o editor inteiro acompanha. As cores mudadas ficam salvas por cima do tema.");

        int count = 0;
        const char* const* roles = VxPalette::RoleNames(count);
        const char* labels[] = { "Fundo principal", "Painéis", "Painéis secundários", "Destaque (ciano)", "Seleção", "Texto",
                                 "Texto apagado", "Bordas", "Sucesso", "Aviso", "Erro" };

        if (VertexProperty::Begin("##paleta", 170.0f))
        {
            for (int i = 0; i < count; ++i)
            {
                VxColor* color = palette.Role(roles[i]);
                float rgb[3] = { color->r / 255.0f, color->g / 255.0f, color->b / 255.0f };
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(labels[i]);
                ImGui::TableSetColumnIndex(1);
                ImGui::PushID(i);

                if (ImGui::ColorEdit3("##cor", rgb, ImGuiColorEditFlags_NoInputs))
                {
                    color->r = static_cast<std::uint8_t>(std::lround(rgb[0] * 255.0f));
                    color->g = static_cast<std::uint8_t>(std::lround(rgb[1] * 255.0f));
                    color->b = static_cast<std::uint8_t>(std::lround(rgb[2] * 255.0f));
                }

                if (ImGui::IsItemDeactivatedAfterEdit())
                {
                    // Guarda so o que difere do tema escolhido.
                    const VxPalette* base = VxPalette::FindPreset(settings.theme);
                    VxPalette reference = base ? *base : VxPalette::Default();
                    settings.paletteOverrides.clear();

                    for (int k = 0; k < count; ++k)
                    {
                        if (*palette.Role(roles[k]) != *reference.Role(roles[k]))
                        {
                            settings.paletteOverrides.emplace_back(roles[k], palette.Role(roles[k])->ToHex());
                        }
                    }

                    changed = true;
                }

                ImGui::SameLine();
                ImGui::TextDisabled("%s", color->ToHex().c_str());
                ImGui::PopID();
            }

            VertexProperty::End();
        }

        if (VertexButton("Voltar à paleta do tema", VxButtonStyle::Secondary, VxIcon::Rotate, !settings.paletteOverrides.empty()))
        {
            settings.paletteOverrides.clear();
            changed = true;
        }
    }

    void EditorApp::DrawPreferencesShortcuts()
    {
        VertexInspector::Hint("Clique no atalho e aperte a nova combinação (Esc cancela, Backspace tira o atalho). "
                              "Se outro comando usava a mesma tecla, ele fica sem atalho.");
        Theme::SearchField("##buscaAtalho", shortcutFilter, sizeof(shortcutFilter), "Buscar comando...", 260.0f);
        ImGui::SameLine();

        if (VertexButton("Restaurar todos", VxButtonStyle::Secondary, VxIcon::Rotate))
        {
            commands.ResetAllShortcuts();
            settings.shortcuts = commands.CustomShortcuts();
            Notify("Atalhos padrão restaurados");
        }

        // Trocando um atalho: a proxima tecla apertada vira o atalho.
        if (!rebindingCommand.empty())
        {
            VxShortcut captured;

            if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
            {
                rebindingCommand.clear();
            }
            else if (ImGui::IsKeyPressed(ImGuiKey_Backspace, false))
            {
                commands.SetShortcut(rebindingCommand, VxShortcut());
                rebindingCommand.clear();
                settings.shortcuts = commands.CustomShortcuts();
            }
            else if (VertexMenuBar::CaptureShortcut(captured))
            {
                std::string displaced;
                commands.SetShortcut(rebindingCommand, captured, &displaced);

                if (!displaced.empty())
                {
                    const VxCommand* other = commands.Find(displaced);
                    Notify("\"" + (other ? other->label : displaced) + "\" ficou sem atalho (" + captured.ToString() + " agora é deste comando)",
                           VxNotifyKind::Warning);
                }

                rebindingCommand.clear();
                settings.shortcuts = commands.CustomShortcuts();
            }
        }

        const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp;

        if (ImGui::BeginTable("##atalhos", 4, flags, ImVec2(0.0f, 380.0f)))
        {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn("Menu", ImGuiTableColumnFlags_WidthStretch, 0.8f);
            ImGui::TableSetupColumn("Comando", ImGuiTableColumnFlags_WidthStretch, 2.0f);
            ImGui::TableSetupColumn("Atalho", ImGuiTableColumnFlags_WidthStretch, 1.2f);
            ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 28.0f);
            ImGui::TableHeadersRow();

            for (const VxCommand& command : commands.All())
            {
                if (shortcutFilter[0] && !Theme::Matches(command.label.c_str(), shortcutFilter) && !Theme::Matches(command.id.c_str(), shortcutFilter))
                {
                    continue;
                }

                ImGui::PushID(command.id.c_str());
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::AlignTextToFramePadding();
                ImGui::TextDisabled("%s", command.menu.empty() ? (command.id.rfind("tool", 0) == 0 || command.id.rfind("terrain", 0) == 0 ? "Ferramenta" : "-") : command.menu.c_str());
                ImGui::TableSetColumnIndex(1);
                VertexIcon(static_cast<VxIcon>(command.icon), 0.0f, Theme::Muted);
                ImGui::SameLine();
                ImGui::TextUnformatted(command.label.c_str());
                ImGui::TableSetColumnIndex(2);

                const bool editing = rebindingCommand == command.id;
                const std::string text = editing ? std::string("aperte as teclas...") : (command.shortcut.IsEmpty() ? std::string("—") : command.shortcut.ToString());

                if (VertexButton((text + "##atalho").c_str(), editing ? VxButtonStyle::Primary : VxButtonStyle::Secondary, VxIcon::None, true, -1.0f))
                {
                    rebindingCommand = command.id;
                }

                ImGui::TableSetColumnIndex(3);

                if (command.shortcut != command.defaultShortcut)
                {
                    if (VertexIconButton("##padrao", VxIcon::Rotate, ("Voltar ao padrão: " + (command.defaultShortcut.IsEmpty() ? std::string("sem atalho") : command.defaultShortcut.ToString())).c_str()))
                    {
                        commands.ResetShortcut(command.id);
                        settings.shortcuts = commands.CustomShortcuts();
                    }
                }

                ImGui::PopID();
            }

            ImGui::EndTable();
        }

        const auto conflicts = commands.Conflicts();

        if (!conflicts.empty())
        {
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Theme::WarningColor), "%zu atalho(s) repetido(s).", conflicts.size());
        }
    }

    void EditorApp::DrawPreferencesLayouts()
    {
        VertexInspector::Hint("O arranjo atual (onde cada painel está, tamanhos e abas) é salvo sozinho ao fechar. "
                              "Aqui você guarda arranjos com nome para trocar rápido (ex.: \"Modelagem\", \"Scripts\").");
        ImGui::SetNextItemWidth(240.0f);
        ImGui::InputTextWithHint("##nomeArranjo", "Nome do arranjo", layoutName, sizeof(layoutName));
        ImGui::SameLine();

        const std::string clean = VxLayoutStore::SanitizeName(layoutName);

        if (VertexButton("Salvar o atual", VxButtonStyle::Primary, VxIcon::Save, !clean.empty()))
        {
            std::string error;

            if (dockspace.SaveNamed(layouts, clean, &error))
            {
                settings.lastLayout = clean;
                Notify("Arranjo \"" + clean + "\" salvo", VxNotifyKind::Success);
                layoutName[0] = '\0';
            }
            else
            {
                Notify(error, VxNotifyKind::Error);
            }
        }

        ImGui::Spacing();
        const std::vector<std::string> saved = layouts.List();

        if (saved.empty())
        {
            ImGui::TextDisabled("Nenhum arranjo salvo.");
        }

        for (const std::string& name : saved)
        {
            ImGui::PushID(name.c_str());
            VertexIcon(VxIcon::Layout, 0.0f, name == settings.lastLayout ? Theme::Accent : Theme::Muted);
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(name.c_str());
            ImGui::SameLine(300.0f);

            if (VertexButton("Aplicar", VxButtonStyle::Secondary) && dockspace.LoadNamed(layouts, name))
            {
                settings.lastLayout = name;
                Notify("Arranjo \"" + name + "\" aplicado");
            }

            ImGui::SameLine();

            if (VertexButton("Apagar", VxButtonStyle::Danger))
            {
                layouts.Remove(name);
                if (settings.lastLayout == name) settings.lastLayout.clear();
            }

            ImGui::PopID();
        }

        ImGui::Spacing();
        ImGui::Separator();

        if (VertexButton("Restaurar arranjo padrão", VxButtonStyle::Secondary, VxIcon::Layout))
        {
            commands.Execute("window.resetLayout");
        }
    }

    void EditorApp::DrawPreferences()
    {
        // Salvar arranjo (Janela > Arranjos > Salvar arranjo...).
        if (openSaveLayout)
        {
            openSaveLayout = false;
            VertexModal::Open("salvarArranjo");
        }

        if (VertexModal::Begin("salvarArranjo", "Salvar arranjo"))
        {
            if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
            ImGui::SetNextItemWidth(300.0f);
            const bool enter = ImGui::InputTextWithHint("##nome", "Nome (ex.: Terreno)", layoutName, sizeof(layoutName), ImGuiInputTextFlags_EnterReturnsTrue);
            const std::string clean = VxLayoutStore::SanitizeName(layoutName);
            ImGui::Spacing();

            if ((VertexButton("Salvar", VxButtonStyle::Primary, VxIcon::Save, !clean.empty(), 110.0f) || (enter && !clean.empty())))
            {
                std::string error;
                if (dockspace.SaveNamed(layouts, clean, &error)) { settings.lastLayout = clean; Notify("Arranjo \"" + clean + "\" salvo", VxNotifyKind::Success); }
                else Notify(error, VxNotifyKind::Error);
                layoutName[0] = '\0';
                VertexModal::Close();
            }

            ImGui::SameLine();
            if (VertexButton("Cancelar", VxButtonStyle::Secondary, VxIcon::None, true, 110.0f) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) VertexModal::Close();
            VertexModal::End();
        }

        if (!showPreferences)
        {
            rebindingCommand.clear();
            return;
        }

        ImGui::SetNextWindowSize(ImVec2(720.0f, 560.0f), ImGuiCond_Appearing);
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        bool changed = false;

        {
            VertexWindow window("Preferências", "Preferences", VxIcon::Gear, &showPreferences, VxWindow_NoDocking | VxWindow_NoCollapse);

            if (window)
            {
                const VxTabItem tabs[] = { { "Aparência", VxIcon::Palette }, { "Atalhos", VxIcon::Keyboard }, { "Arranjos", VxIcon::Layout } };
                VertexTab("abasPreferencias", tabs, 3, preferencesTab);
                ImGui::Spacing();
                ImGui::BeginChild("conteudoPreferencias", ImVec2(0.0f, -ImGui::GetFrameHeightWithSpacing() - 4.0f));

                if (preferencesTab == 0) DrawPreferencesAppearance(changed);
                else if (preferencesTab == 1) DrawPreferencesShortcuts();
                else DrawPreferencesLayouts();

                ImGui::EndChild();
                ImGui::Separator();

                if (VertexButton("Voltar tudo ao padrão", VxButtonStyle::Secondary, VxIcon::Rotate))
                {
                    settings.uiScale = 1.0f;
                    settings.theme = VxPalette::Default().name;
                    settings.paletteOverrides.clear();
                    commands.ResetAllShortcuts();
                    changed = true;
                }

                ImGui::SameLine();
                ImGui::TextDisabled("Tudo fica salvo em %s", (prefPath + "editor.json").c_str());
            }
        }

        if (changed)
        {
            ApplyTheme();
            SaveWindowState();

            if (!prefPath.empty())
            {
                settings.Save(prefPath + "editor.json");
            }
        }
    }

    // =====================================================================
    // Selecao multipla
    // =====================================================================

    bool EditorApp::IsSelected(std::uint64_t id) const
    {
        return id != 0 && (id == selectedId || std::find(selection.begin(), selection.end(), id) != selection.end());
    }

    void EditorApp::AddToSelection(Vertex::GameObject* object)
    {
        if (!object)
        {
            return;
        }

        if (selectedId == 0)
        {
            Select(object);
            return;
        }

        if (!IsSelected(object->GetId()))
        {
            if (std::find(selection.begin(), selection.end(), selectedId) == selection.end()) selection.push_back(selectedId);
            selection.push_back(object->GetId());
        }

        selectedId = object->GetId();   // o ultimo clicado vira o principal (gizmo, inspetor)
        cameraSelected = false;
    }

    void EditorApp::ToggleSelection(Vertex::GameObject* object)
    {
        if (!object)
        {
            return;
        }

        const std::uint64_t id = object->GetId();

        if (!IsSelected(id))
        {
            AddToSelection(object);
            return;
        }

        // Tira da selecao; o principal passa para outro.
        if (std::find(selection.begin(), selection.end(), selectedId) == selection.end() && selectedId != 0) selection.push_back(selectedId);
        selection.erase(std::remove(selection.begin(), selection.end(), id), selection.end());
        selectedId = selection.empty() ? 0 : selection.back();

        if (selection.size() <= 1)
        {
            selection.clear();
        }
    }

    std::vector<Vertex::GameObject*> EditorApp::SelectedObjects()
    {
        std::vector<Vertex::GameObject*> objects;

        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
        {
            Vertex::GameObject* object = scene.GetGameObject(i);

            if (object && IsSelected(object->GetId()))
            {
                objects.push_back(object);
            }
        }

        return objects;
    }

    std::vector<const Vertex::GameObject*> EditorApp::SelectionOutline(const Vertex::GameObject& primary)
    {
        std::vector<const Vertex::GameObject*> outline = EditorPicking::CollectWithChildren(scene, primary);

        for (Vertex::GameObject* object : SelectedObjects())
        {
            if (object == &primary) continue;
            const auto more = EditorPicking::CollectWithChildren(scene, *object);
            outline.insert(outline.end(), more.begin(), more.end());
        }

        return outline;
    }

    void EditorApp::SelectAll()
    {
        selection.clear();
        Vertex::GameObject* last = nullptr;

        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
        {
            Vertex::GameObject* object = scene.GetGameObject(i);

            if (object && !object->GetParent())
            {
                selection.push_back(object->GetId());
                last = object;
            }
        }

        selectedId = last ? last->GetId() : 0;
        cameraSelected = false;

        if (selection.size() <= 1)
        {
            selection.clear();
        }
    }
}
