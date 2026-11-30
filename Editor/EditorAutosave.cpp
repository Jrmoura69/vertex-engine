// Salvamento automatico e janela de recuperacao.
//
// A parte de arquivos (session.lock, copias, o que vale recuperar) fica em
// Autosave.h/.cpp, sem interface, e e testada no cenario 50. Aqui: quando
// gravar (cena com alteracoes, Play, modo prefab) e a janela "Recuperar".

#include "EditorApp.h"
#include "EditorPaths.h"
#include "EditorTheme.h"
#include "Scenes/SceneSerializer.h"

#include <imgui.h>
#include <algorithm>
#include <iostream>

namespace VertexEditor
{
    namespace
    {
        constexpr const char* RecoveryPopup = "recuperarAutosave";
    }

    void EditorApp::UpdateAutosave(float deltaTime)
    {
        if (!project.IsOpen() || !autosave.InSession())
        {
            return;
        }

        if (autosave.Tick(deltaTime, settings.autosaveMinutes))
        {
            AutosaveNow();
        }
    }

    bool EditorApp::AutosaveNow()
    {
        autosave.ResetTimer();

        if (!project.IsOpen() || !autosave.InSession())
        {
            return false;
        }

        // A cena "de verdade" em cada situacao:
        // - no Play: como era antes do Play (o Play nunca e salvo);
        // - no modo prefab: a cena guardada enquanto o prefab esta aberto;
        // - com a previa da linha do tempo: espera (a cena mostra a previa).
        std::string text;
        std::string path;

        if (IsPlaying())
        {
            if (!dirtyBeforePlay) return false;
            text = playSnapshot.scene;
            path = scenePath;
        }
        else if (InPrefabMode())
        {
            if (!prefabSaved.dirty) return false;
            text = prefabSaved.sceneText;
            path = prefabSaved.scenePath;
        }
        else if (timelinePreview)
        {
            return false;
        }
        else
        {
            if (!dirty) return false;
            RefreshAllPrefabOverrides();
            text = Vertex::SceneSerializer::SaveSceneToString(scene);
            path = scenePath;
        }

        const std::string relative = project.ToRelative(path);

        if (!autosave.Write(relative, text))
        {
            std::cerr << "Aviso: o salvamento automatico falhou (" << Autosave::Folder(project.root) << ").\n";
            return false;
        }

        std::cout << "Salvamento automatico: " << (relative.empty() ? std::string("cena nova") : relative) << " ("
                  << Autosave::FormatTime(autosave.LastSave()) << ")\n";
        return true;
    }

    bool EditorApp::RecoverScene(const RecoveryEntry& entry)
    {
        StopPlay();

        if (!OpenScene(entry.autosaveFile))
        {
            Notify("Não foi possível abrir a cópia automática.", VxNotifyKind::Error);
            return false;
        }

        // A cena volta a ser a original, com as alteracoes recuperadas por salvar.
        scenePath = entry.scene.empty() ? std::string() : project.ToAbsolute(entry.scene);
        dirty = true;

        // So uma cena fica aberta: as outras copias saem.
        for (const RecoveryEntry& other : recoveryEntries)
        {
            if (other.autosaveFile != entry.autosaveFile)
            {
                autosave.Remove(other.scene);
            }
        }

        recoveryEntries.clear();
        const std::string name = entry.scene.empty() ? std::string("cena nova") : entry.scene;
        std::cout << "Recuperado: " << name << " (copia de " << Autosave::FormatTime(entry.savedAt) << "); salve para guardar.\n";
        Notify("Recuperado: " + name + ". Salve (Ctrl+S) para guardar.", VxNotifyKind::Success);
        return true;
    }

    void EditorApp::DrawRecoveryPopup()
    {
        if (openRecoveryPopup && !hubScreen)
        {
            VertexModal::Open(RecoveryPopup);
            openRecoveryPopup = false;
        }

        if (!VertexModal::Begin(RecoveryPopup, "Recuperar trabalho não salvo", 520.0f))
        {
            return;
        }

        if (recoveryEntries.empty())   // recuperado ou descartado por outro caminho
        {
            VertexModal::Close();
            VertexModal::End();
            return;
        }

        ImGui::TextWrapped("O editor não fechou direito da última vez. Estas alterações foram salvas automaticamente e não chegaram ao arquivo:");
        ImGui::Spacing();

        for (int i = 0; i < static_cast<int>(recoveryEntries.size()); ++i)
        {
            const RecoveryEntry& entry = recoveryEntries[static_cast<size_t>(i)];
            const std::string label = (entry.scene.empty() ? std::string("Cena nova (nunca salva)") : entry.scene) + "   —   " +
                                      Autosave::FormatTime(entry.savedAt) + "##rec" + std::to_string(i);
            ImGui::RadioButton(label.c_str(), &recoveryChoice, i);
        }

        if (recoveryEntries.size() > 1)
        {
            ImGui::TextDisabled("Só uma cena fica aberta; as outras cópias são apagadas.");
        }

        ImGui::Spacing();

        if (VertexButton("Recuperar", VxButtonStyle::Primary, VxIcon::None, !recoveryEntries.empty(), 120.0f))
        {
            const int last = static_cast<int>(recoveryEntries.size()) - 1;
            const RecoveryEntry chosen = recoveryEntries[static_cast<size_t>(std::clamp(recoveryChoice, 0, last))];
            VertexModal::Close();
            RecoverScene(chosen);
        }

        ImGui::SameLine();

        if (VertexButton("Descartar", VxButtonStyle::Secondary, VxIcon::None, true, 120.0f))
        {
            autosave.RemoveAll();
            recoveryEntries.clear();
            std::cout << "Recuperacao: copias automaticas descartadas.\n";
            VertexModal::Close();
        }

        VertexModal::End();
    }
}
