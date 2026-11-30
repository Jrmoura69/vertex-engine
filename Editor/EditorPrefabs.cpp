// Prefabs no editor: copias ligadas ao .vprefab, barra no Inspetor
// (Abrir, Aplicar, Reverter, Desligar) e o modo de edicao do prefab
// (o prefab sozinho na cena, sem o resto; ao voltar, as copias mudam).
//
// A logica de comparar e remontar fica na engine (Scenes/Prefabs.h);
// aqui so a interface e o que fazer com os arquivos.

#include "EditorApp.h"
#include "EditorPaths.h"
#include "EditorTheme.h"
#include <imgui.h>
#include "Scenes/Prefabs.h"
#include "Scenes/SceneSerializer.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

namespace fs = std::filesystem;

namespace VertexEditor
{
    namespace
    {
        bool ReadFileText(const std::string& path, std::string& out)
        {
            std::ifstream file(ToPath(path), std::ios::binary);
            if (!file) return false;
            std::ostringstream buffer;
            buffer << file.rdbuf();
            out = buffer.str();
            return true;
        }

        bool WriteFileText(const std::string& path, const std::string& text)
        {
            std::error_code error;
            fs::create_directories(ToPath(path).parent_path(), error);
            std::ofstream file(ToPath(path), std::ios::binary | std::ios::trunc);
            if (!file) return false;
            file << text;
            return static_cast<bool>(file);
        }

        std::string FileName(const std::string& path)
        {
            return FromPath(ToPath(path).filename());
        }
    }

    std::string EditorApp::ReadPrefabText(const std::string& relative) const
    {
        std::string text;
        ReadFileText(project.ToAbsolute(relative), text);
        return text;
    }

    std::vector<std::uint64_t> EditorApp::PrefabInstanceIds(const std::string& relative)
    {
        std::vector<std::uint64_t> ids;

        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
        {
            const Vertex::GameObject* object = scene.GetGameObject(i);
            if (object && !object->GetPrefabSource().empty() && (relative.empty() || object->GetPrefabSource() == relative)) ids.push_back(object->GetId());
        }

        return ids;
    }

    Vertex::GameObject* EditorApp::FindById(std::uint64_t id)
    {
        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
        {
            if (scene.GetGameObject(i)->GetId() == id) return scene.GetGameObject(i);
        }
        return nullptr;
    }

    int EditorApp::PropagatePrefab(const std::string& relative, const std::string& oldText, const std::string& newText,
                                   std::uint64_t except)
    {
        const Vertex::GameObject* selected = GetSelected();
        const Vertex::GameObject* selectedRoot = selected ? Vertex::Prefabs::FindInstanceRoot(*selected) : nullptr;
        const std::uint64_t selectedRootId = selectedRoot ? selectedRoot->GetId() : 0;
        int updated = 0;

        for (const std::uint64_t id : PrefabInstanceIds(relative))
        {
            Vertex::GameObject* root = FindById(id);

            if (!root || id == except)
            {
                continue;
            }

            if (!oldText.empty())
            {
                Vertex::Prefabs::RefreshOverrides(scene, *root, oldText);
            }

            if (Vertex::GameObject* fresh = Vertex::Prefabs::Sync(scene, *root, newText, assets))
            {
                ++updated;

                if (id == selectedRootId)
                {
                    Select(fresh);
                }
            }
        }

        return updated;
    }

    int EditorApp::RefreshLinkedPrefabs()
    {
        // Cena aberta: cada copia pega o prefab como ele esta no disco agora
        // (pode ter mudado com a cena fechada), mantendo os overrides.
        int changed = 0;

        for (const std::uint64_t id : PrefabInstanceIds(std::string()))
        {
            Vertex::GameObject* root = FindById(id);
            if (!root) continue;

            const std::string source = root->GetPrefabSource();
            const std::string text = ReadPrefabText(source);

            if (text.empty())
            {
                std::cerr << "Aviso: o prefab " << source << " de '" << root->GetName() << "' não foi encontrado; a cópia fica como está.\n";
                continue;
            }

            const std::string before = Vertex::SceneSerializer::SavePrefabToString(scene, *root);

            if (Vertex::GameObject* fresh = Vertex::Prefabs::Sync(scene, *root, text, assets))
            {
                if (Vertex::SceneSerializer::SavePrefabToString(scene, *fresh) != before) ++changed;
            }
        }

        return changed;
    }

    void EditorApp::RefreshAllPrefabOverrides()
    {
        for (const std::uint64_t id : PrefabInstanceIds(std::string()))
        {
            if (Vertex::GameObject* root = FindById(id))
            {
                const std::string text = ReadPrefabText(root->GetPrefabSource());
                if (!text.empty()) Vertex::Prefabs::RefreshOverrides(scene, *root, text);
            }
        }
    }

    void EditorApp::LinkSpawnedPrefab(Vertex::GameObject& root, const std::string& relative, const std::string& text)
    {
        root.SetPrefabSource(relative);

        // Prefab antigo (sem numeros): numera e regrava o arquivo, para a copia poder ligar.
        bool numbered = text.find("\"prefabNode\"") != std::string::npos;

        if (!numbered)
        {
            const std::string upgraded = Vertex::Prefabs::MakePrefabText(scene, root);

            if (!upgraded.empty() && WriteFileText(project.ToAbsolute(relative), upgraded))
            {
                std::cout << "Prefab " << relative << " atualizado para o formato com ligação.\n";
            }
        }
    }

    bool EditorApp::SaveObjectAsPrefab(Vertex::GameObject& object)
    {
        if (!project.IsOpen())
        {
            return false;
        }

        // Nome livre em Prefabs/ (nao sobrescreve outro prefab).
        std::string base = object.GetName();
        for (char& c : base) if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') c = '_';
        if (base.empty()) base = "Prefab";
        std::string relative = "Prefabs/" + base + ".vprefab";
        std::error_code error;

        for (int n = 2; fs::exists(ToPath(project.ToAbsolute(relative)), error); ++n)
        {
            relative = "Prefabs/" + base + " " + std::to_string(n) + ".vprefab";
        }

        RecordUndo("Salvar como prefab");
        Vertex::Prefabs::Unlink(scene, object);   // prefab dentro de prefab vira objetos comuns
        const std::string text = Vertex::Prefabs::MakePrefabText(scene, object);

        if (text.empty() || !WriteFileText(project.ToAbsolute(relative), text))
        {
            Notify("Não foi possível gravar " + relative, VxNotifyKind::Error);
            return false;
        }

        object.SetPrefabSource(relative);
        Vertex::Prefabs::RefreshOverrides(scene, object, text);
        RefreshAssets();
        Notify("Prefab criado: " + relative + " (o objeto ficou ligado a ele)", VxNotifyKind::Success);
        return true;
    }

    bool EditorApp::ApplyPrefabInstance(Vertex::GameObject& root)
    {
        const std::string source = root.GetPrefabSource();
        const std::string oldText = ReadPrefabText(source);

        if (oldText.empty())
        {
            Notify("Prefab não encontrado: " + source, VxNotifyKind::Error);
            return false;
        }

        RecordUndo("Aplicar no prefab");

        // As outras copias guardam o que tinham de diferente ANTES do arquivo mudar.
        for (const std::uint64_t id : PrefabInstanceIds(source))
        {
            if (Vertex::GameObject* other = FindById(id); other && other != &root) Vertex::Prefabs::RefreshOverrides(scene, *other, oldText);
        }

        const std::string newText = Vertex::Prefabs::ApplyText(scene, root, oldText);

        if (newText.empty() || !WriteFileText(project.ToAbsolute(source), newText))
        {
            Notify("Não foi possível gravar " + source, VxNotifyKind::Error);
            return false;
        }

        Vertex::Prefabs::RefreshOverrides(scene, root, newText);
        const int others = PropagatePrefab(source, std::string(), newText, root.GetId());
        Notify("Aplicado em " + FileName(source) + (others > 0 ? " e em mais " + std::to_string(others) + " cópia(s)" : std::string()),
               VxNotifyKind::Success);
        return true;
    }

    bool EditorApp::RevertPrefabInstance(Vertex::GameObject& root)
    {
        const std::string text = ReadPrefabText(root.GetPrefabSource());

        if (text.empty())
        {
            Notify("Prefab não encontrado: " + root.GetPrefabSource(), VxNotifyKind::Error);
            return false;
        }

        RecordUndo("Reverter prefab");

        if (Vertex::GameObject* fresh = Vertex::Prefabs::Revert(scene, root, text, assets))
        {
            Select(fresh);
            return true;
        }

        return false;
    }

    void EditorApp::UnlinkPrefabInstance(Vertex::GameObject& root)
    {
        RecordUndo("Desfazer ligação com o prefab");
        Vertex::Prefabs::Unlink(scene, root);
    }

    // ---------------------------------------------------------------------
    // Modo prefab
    // ---------------------------------------------------------------------

    bool EditorApp::EnterPrefabMode(const std::string& relative)
    {
        if (!project.IsOpen() || IsPlaying())
        {
            Notify("Pare o Play antes de editar um prefab.", VxNotifyKind::Warning);
            return false;
        }

        const std::string text = ReadPrefabText(relative);

        if (text.empty())
        {
            Notify("Não foi possível abrir " + relative, VxNotifyKind::Error);
            return false;
        }

        if (InPrefabMode())
        {
            ExitPrefabMode();
        }

        // Guarda a cena como esta (mesmo sem salvar) para voltar depois.
        prefabSaved.sceneText = Vertex::SceneSerializer::SaveSceneToString(scene);
        prefabSaved.scenePath = scenePath;
        prefabSaved.dirty = dirty;
        prefabSaved.selection = CaptureState("").selection;
        prefabSaved.cameraPosition = editorCamera.GetPosition();
        prefabSaved.cameraRotation = editorCamera.GetRotation();
        std::swap(prefabSaved.undo, undo);

        enteringPrefab = true;
        NewScene();
        enteringPrefab = false;
        PreRegisterBehaviors(text);
        Vertex::GameObject* root = Vertex::SceneSerializer::InstantiatePrefabFromString(scene, text, assets, relative);

        if (!root)
        {
            prefabEditPath = relative;   // para ExitPrefabMode restaurar
            ExitPrefabMode();
            Notify("Prefab quebrado: " + relative, VxNotifyKind::Error);
            return false;
        }

        prefabEditPath = relative;
        prefabEnterText = text;
        prefabSavedOnce = false;
        dirty = false;
        undo.Clear();
        Select(root);
        FocusSelected();
        Notify("Editando o prefab " + FileName(relative) + ". Ctrl+S salva; \"Voltar à cena\" atualiza as cópias.");
        std::cout << "Modo prefab: " << relative << "\n";
        return true;
    }

    Vertex::GameObject* EditorApp::PrefabModeRoot()
    {
        // O primeiro objeto sem pai e o prefab.
        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
        {
            Vertex::GameObject* object = scene.GetGameObject(i);
            if (object && !object->GetParent()) return object;
        }
        return nullptr;
    }

    bool EditorApp::SavePrefabMode()
    {
        Vertex::GameObject* root = PrefabModeRoot();

        if (!root)
        {
            Notify("O prefab ficou vazio; nada foi gravado.", VxNotifyKind::Warning);
            return false;
        }

        int roots = 0;
        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i) if (!scene.GetGameObject(i)->GetParent()) ++roots;

        if (roots > 1)
        {
            Notify("Só \"" + std::string(root->GetName()) + "\" e os filhos dele entram no prefab; ponha os outros objetos dentro dele.",
                   VxNotifyKind::Warning);
        }

        Vertex::Prefabs::Unlink(scene, *root);   // sem prefab dentro de prefab (mantem os numeros abaixo)
        const std::string text = Vertex::Prefabs::MakePrefabText(scene, *root);

        if (text.empty() || !WriteFileText(project.ToAbsolute(prefabEditPath), text))
        {
            Notify("Não foi possível gravar " + prefabEditPath, VxNotifyKind::Error);
            return false;
        }

        dirty = false;
        prefabSavedOnce = true;
        Notify("Prefab salvo: " + FileName(prefabEditPath), VxNotifyKind::Success);
        return true;
    }

    void EditorApp::ExitPrefabMode()
    {
        if (!InPrefabMode())
        {
            return;
        }

        const std::string relative = prefabEditPath;
        const std::string enterText = prefabEnterText;
        prefabEditPath.clear();
        prefabEnterText.clear();

        PreRegisterBehaviors(prefabSaved.sceneText);
        Vertex::SceneSerializer::LoadSceneFromString(scene, prefabSaved.sceneText, assets, "cena");
        scenePath = prefabSaved.scenePath;
        std::swap(prefabSaved.undo, undo);
        prefabSaved.undo.Clear();
        dirty = prefabSaved.dirty;
        editorCamera.SetPosition(prefabSaved.cameraPosition);
        editorCamera.SetRotation(prefabSaved.cameraRotation);
        SelectIndex(prefabSaved.selection);
        prefabSaved.sceneText.clear();

        const std::string now = ReadPrefabText(relative);

        if (prefabSavedOnce && !now.empty() && now != enterText)
        {
            const int updated = PropagatePrefab(relative, enterText, now, 0);

            if (updated > 0)
            {
                dirty = true;
                Notify(std::to_string(updated) + " cópia(s) de " + FileName(relative) + " atualizadas nesta cena.", VxNotifyKind::Success);
            }
        }

        RefreshAssets();
        std::cout << "Voltou para a cena.\n";
    }

    void EditorApp::RequestExitPrefabMode()
    {
        // Mudancas nao salvas no prefab: pergunta (Salvar grava o prefab).
        // Sem passar por RunAfterUnsavedCheck, que perguntaria da cena depois.
        StopPlay();

        if (!dirty)
        {
            ExitPrefabMode();
            return;
        }

        pendingAction = [this]() { ExitPrefabMode(); };
        openUnsavedPopup = true;
    }

    // ---------------------------------------------------------------------
    // Inspetor: barra do prefab
    // ---------------------------------------------------------------------

    void EditorApp::DrawPrefabBar(Vertex::GameObject& object)
    {
        Vertex::GameObject* root = Vertex::Prefabs::FindInstanceRoot(object);

        if (!root || InPrefabMode())
        {
            return;
        }

        // Conta as mudancas de vez em quando (comparar a copia toda custa).
        if (prefabBarRoot != root->GetId() || prefabBarTimer <= 0.0f)
        {
            const std::string text = ReadPrefabText(root->GetPrefabSource());
            prefabBarMissing = text.empty();
            prefabBarCount = prefabBarMissing ? 0 : Vertex::Prefabs::RefreshOverrides(scene, *root, text);
            prefabBarRoot = root->GetId();
            prefabBarTimer = 0.5f;
        }

        prefabBarTimer -= frameDelta;

        const std::string source = root->GetPrefabSource();
        const std::uint32_t prefabColor = IM_COL32(100, 180, 255, 255);
        const float lines = root != &object ? 3.0f : 2.0f;

        if (VertexLayout::BeginChild("##prefabBar", VertexLayout::LineHeight() * lines + 22.0f, true))
        {
            VertexIcon(VxIcon::Prefab, 0.0f, prefabColor);
            VertexLayout::SameLine();
            VertexLayout::TextColored(("Prefab: " + FileName(source)).c_str(), prefabColor);
            VertexLayout::Tooltip(source.c_str());
            VertexLayout::SameLine();

            if (prefabBarMissing)
            {
                VertexLayout::TextColored("  arquivo não encontrado", Theme::ErrorColor);
            }
            else if (prefabBarCount == 0)
            {
                VertexLayout::Text("  igual ao prefab", true);
            }
            else
            {
                VertexLayout::TextColored(("  " + std::to_string(prefabBarCount) + (prefabBarCount == 1 ? " mudança" : " mudanças")).c_str(),
                                          Theme::WarningColor);
                std::string list;
                for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
                {
                    const Vertex::GameObject* o = scene.GetGameObject(i);
                    if (Vertex::Prefabs::FindInstanceRoot(*o) != root) continue;
                    for (const std::string& field : o->GetPrefabOverrides()) list += std::string(o->GetName()) + ": " + field + "\n";
                }
                VertexLayout::Tooltip(list.c_str());
            }

            if (root != &object)
            {
                VertexLayout::Text(("Parte da cópia \"" + std::string(root->GetName()) + "\"").c_str(), true);
            }

            VertexLayout::Spacing(4.0f);
            const bool canEdit = !IsPlaying() && !prefabBarMissing;

            if (VertexButton("Abrir##prefab", VxButtonStyle::Secondary, VxIcon::Pencil, canEdit))
            {
                const std::string path = source;
                pendingPrefabOpen = path;   // abre no fim do frame (troca a cena)
            }
            VertexLayout::Tooltip("Edita o prefab sozinho; ao voltar, todas as cópias mudam.");
            VertexLayout::SameLine();

            if (VertexButton("Aplicar##prefab", VxButtonStyle::Primary, VxIcon::Check, canEdit && prefabBarCount > 0))
            {
                pendingPrefabAction = 1;
            }
            VertexLayout::Tooltip("Grava as mudanças desta cópia no prefab (e nas outras cópias).");
            VertexLayout::SameLine();

            if (VertexButton("Reverter##prefab", VxButtonStyle::Secondary, VxIcon::Undo, canEdit && prefabBarCount > 0))
            {
                pendingPrefabAction = 2;
            }
            VertexLayout::Tooltip("Volta esta cópia a ser igual ao prefab (o lugar dela fica).");
            VertexLayout::SameLine();

            if (VertexButton("Desligar##prefab", VxButtonStyle::Ghost, VxIcon::Link, !IsPlaying()))
            {
                pendingPrefabAction = 3;
            }
            VertexLayout::Tooltip("Vira objetos comuns; mudanças no prefab não chegam mais aqui.");

            pendingPrefabRoot = root->GetId();
        }

        VertexLayout::EndChild();
        VertexLayout::Spacing(4.0f);
    }

    void EditorApp::RunPendingPrefabActions()
    {
        if (!pendingPrefabOpen.empty())
        {
            const std::string path = pendingPrefabOpen;
            pendingPrefabOpen.clear();
            EnterPrefabMode(path);
        }

        if (pendingPrefabAction != 0)
        {
            const int action = pendingPrefabAction;
            pendingPrefabAction = 0;

            if (Vertex::GameObject* root = FindById(pendingPrefabRoot))
            {
                if (action == 1) ApplyPrefabInstance(*root);
                else if (action == 2) RevertPrefabInstance(*root);
                else if (action == 3) UnlinkPrefabInstance(*root);
            }

            prefabBarTimer = 0.0f;
        }
    }
}
