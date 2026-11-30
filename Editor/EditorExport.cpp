// Fase 5: configuracoes do jogo (nome, cena inicial, janela, icone) e a
// janela "Exportar jogo".

#include "EditorApp.h"
#include "Core/FileSystem.h"

#include "EditorPaths.h"

#include <imgui.h>

#include <cstring>
#include <filesystem>
#include <iostream>

namespace fs = std::filesystem;

namespace VertexEditor
{
    namespace
    {
        void Copy(char* buffer, size_t size, const std::string& text)
        {
            const size_t count = std::min(size - 1, text.size());
            std::memcpy(buffer, text.data(), count);
            buffer[count] = '\0';
        }

        std::string AcceptAssetPayload()
        {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("VTX_ASSET"))
            {
                return std::string(static_cast<const char*>(payload->Data));
            }

            return std::string();
        }

        std::string Megabytes(std::uint64_t bytes)
        {
            char text[32];
            std::snprintf(text, sizeof(text), "%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
            return text;
        }
    }

    void EditorApp::DrawGameSettingsWindow()
    {
        if (!showGameSettings)
        {
            return;
        }

        ImGui::SetNextWindowSize(ImVec2(520.0f, 0.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));

        if (!ImGui::Begin("Configurações do jogo###GameSettings", &showGameSettings, ImGuiWindowFlags_NoDocking))
        {
            ImGui::End();
            return;
        }

        Vertex::GameManifest& game = project.game;
        bool changed = false;

        ImGui::TextDisabled("Valem para o jogo exportado (Arquivo > Exportar jogo).");
        ImGui::PushItemWidth(-140.0f);

        char name[128];
        Copy(name, sizeof(name), game.name);

        if (ImGui::InputText("Nome do jogo", name, sizeof(name)) && name[0] != '\0')
        {
            game.name = name;
            changed = true;
        }

        ImGui::SetItemTooltip("Aparece no título da janela e vira o nome do .exe");

        char version[32];
        Copy(version, sizeof(version), game.gameVersion);

        if (ImGui::InputText("Versão", version, sizeof(version)))
        {
            game.gameVersion = version;
            changed = true;
        }

        if (ImGui::BeginCombo("Cena inicial", project.startScene.empty() ? "(escolha)" : project.startScene.c_str()))
        {
            for (const std::string& file : sceneFiles)
            {
                if (ImGui::Selectable(file.c_str(), file == project.startScene))
                {
                    project.startScene = file;
                    changed = true;
                }
            }

            ImGui::EndCombo();
        }

        int size[2] = { game.width, game.height };

        if (ImGui::InputInt2("Janela (largura x altura)", size))
        {
            game.width = std::clamp(size[0], 320, 16384);
            game.height = std::clamp(size[1], 240, 16384);
            changed = true;
        }

        changed |= ImGui::Checkbox("Tela cheia", &game.fullscreen);
        ImGui::SameLine();
        changed |= ImGui::Checkbox("VSync (sem rasgos na imagem)", &game.vsync);

        char icon[512];
        Copy(icon, sizeof(icon), game.icon.empty() ? std::string("(arraste um PNG do Assets aqui)") : game.icon);
        ImGui::BeginDisabled();
        ImGui::InputText("Ícone (PNG)", icon, sizeof(icon), ImGuiInputTextFlags_ReadOnly);
        ImGui::EndDisabled();

        if (ImGui::BeginDragDropTarget())
        {
            const std::string asset = AcceptAssetPayload();

            if (!asset.empty() && Vertex::AssetCache::Extension(asset) == ".png")
            {
                game.icon = asset;
                changed = true;
            }

            ImGui::EndDragDropTarget();
        }

        if (!game.icon.empty())
        {
            ImGui::SameLine();

            if (ImGui::SmallButton("Tirar"))
            {
                game.icon.clear();
                changed = true;
            }
        }

        char loading[512];
        Copy(loading, sizeof(loading), game.loadingImage.empty() ? std::string("(opcional: arraste uma imagem)") : game.loadingImage);
        ImGui::BeginDisabled();
        ImGui::InputText("Tela de carregamento", loading, sizeof(loading), ImGuiInputTextFlags_ReadOnly);
        ImGui::EndDisabled();

        if (ImGui::BeginDragDropTarget())
        {
            const std::string asset = AcceptAssetPayload();

            if (!asset.empty() && Vertex::AssetCache::IsTextureFile(asset))
            {
                game.loadingImage = asset;
                changed = true;
            }

            ImGui::EndDragDropTarget();
        }

        if (!game.loadingImage.empty())
        {
            ImGui::SameLine();

            if (ImGui::SmallButton("Tirar##carregando"))
            {
                game.loadingImage.clear();
                changed = true;
            }
        }

        ImGui::TextDisabled("O ícone vai na janela do jogo e, no Windows, no próprio .exe.");
        ImGui::TextDisabled("Sem ícone escolhido, o jogo usa a logo da Vertex.");
        ImGui::PopItemWidth();

        if (changed)
        {
            std::string error;

            if (!project.Save(error))
            {
                std::cerr << "Erro: " << error << "\n";
            }
        }

        ImGui::End();
    }

    bool EditorApp::RunExport(const std::string& folder, bool pack)
    {
        ExportOptions exportOptions;
        exportOptions.projectRoot = project.root;
        exportOptions.outputFolder = project.ToAbsolute(folder);

        const char* base = Vertex::FileSystem::BasePath();
        exportOptions.engineFolder = base ? base : "";

        exportOptions.manifest = project.game;
        exportOptions.manifest.startScene = project.startScene;

        // Sem icone escolhido: o jogo usa a logo da Vertex.
        if (exportOptions.manifest.icon.empty())
        {
            exportOptions.manifest.icon = "Assets/Branding/vertex_icon.png";
        }
        exportOptions.pack = pack;

        std::cout << "Exportando \"" << exportOptions.manifest.name << "\" para " << exportOptions.outputFolder << "...\n";

        lastExport = ExportGame(exportOptions);
        hasExportReport = true;

        if (!lastExport.ok)
        {
            std::cerr << "Erro na exportacao: " << lastExport.error << "\n";
            return false;
        }

        int fromEngine = 0;

        for (const ExportedFile& file : lastExport.files)
        {
            fromEngine += file.fromEngine ? 1 : 0;
        }

        std::cout << "Jogo exportado: " << lastExport.files.size() << " arquivos (" << fromEngine
                  << " vindos da engine), " << Megabytes(lastExport.totalBytes) << " -> " << lastExport.executable << "\n";

        for (const std::string& missing : lastExport.missing)
        {
            std::cout << "Aviso: arquivo citado mas nao encontrado: " << missing << "\n";
        }

        for (const std::string& warning : lastExport.warnings)
        {
            std::cout << "Aviso: " << warning << "\n";
        }

        return true;
    }

    void EditorApp::DrawExportWindow()
    {
        if (!showExport)
        {
            return;
        }

        ImGui::SetNextWindowSize(ImVec2(640.0f, 0.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));

        if (!ImGui::Begin("Exportar jogo###ExportGame", &showExport, ImGuiWindowFlags_NoDocking))
        {
            ImGui::End();
            return;
        }

        ImGui::TextWrapped("Gera uma pasta pronta para distribuir: o executável do jogo, as DLLs, "
                           "as cenas, os scripts e só os arquivos que eles usam. Não precisa compilar nada.");

        ImGui::Spacing();
        ImGui::Text("Jogo: %s  (versão %s)", project.game.name.c_str(), project.game.gameVersion.c_str());
        ImGui::Text("Cena inicial: %s", project.startScene.empty() ? "(nenhuma!)" : project.startScene.c_str());
        ImGui::SameLine();

        if (ImGui::SmallButton("Configurações do jogo..."))
        {
            showGameSettings = true;
        }

        ImGui::Spacing();
        ImGui::SetNextItemWidth(-110.0f);
        ImGui::InputText("##pastaExport", exportFolder, sizeof(exportFolder));
        ImGui::SameLine();

        if (ImGui::Button("Escolher..."))
        {
            ShowFileDialog(DialogKind::ChooseExportFolder);
        }

        ImGui::Checkbox("Juntar os arquivos num só (Data.vpak)", &exportPack);
        ImGui::SetItemTooltip("Em vez de pastas Assets/Scenes soltas, um arquivo único.\n"
                              "Na primeira vez que o jogo abre, ele é extraído para a pasta de dados do usuário.");

        if (dirty)
        {
            ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "A cena aberta tem alterações não salvas (o jogo usa os arquivos salvos).");
            ImGui::SameLine();

            if (ImGui::SmallButton("Salvar agora"))
            {
                SaveScene();
            }
        }

        ImGui::Spacing();

        ImGui::BeginDisabled(IsPlaying());

        if (ImGui::Button("Exportar", ImVec2(160.0f, 0.0f)))
        {
            RunExport(exportFolder, exportPack);
        }

        ImGui::EndDisabled();

        if (hasExportReport)
        {
            ImGui::Separator();

            if (!lastExport.ok)
            {
                ImGui::PushTextWrapPos(0.0f);
                ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1.0f), "Não exportou: %s", lastExport.error.c_str());
                ImGui::PopTextWrapPos();
            }
            else
            {
                int fromEngine = 0;

                for (const ExportedFile& file : lastExport.files)
                {
                    fromEngine += file.fromEngine ? 1 : 0;
                }

                ImGui::TextColored(ImVec4(0.5f, 1.0f, 0.55f, 1.0f), "Pronto! %zu arquivos, %s no total.",
                                   lastExport.files.size(), Megabytes(lastExport.totalBytes).c_str());
                ImGui::TextDisabled("%d deles vieram da engine (shaders, fonte, sons de exemplo).", fromEngine);
                ImGui::TextWrapped("Executável: %s", lastExport.executable.c_str());

                if (ImGui::Button("Abrir a pasta"))
                {
                    const std::string url = "file:///" + FromPath(ToPath(lastExport.executable).parent_path());
                    SDL_OpenURL(url.c_str());
                }

                ImGui::SameLine();

                if (ImGui::Button("Jogar agora"))
                {
                    const char* arguments[] = { lastExport.executable.c_str(), nullptr };

                    if (SDL_Process* process = SDL_CreateProcess(arguments, false))
                    {
                        SDL_DestroyProcess(process); // nao espera: o jogo segue sozinho
                    }
                    else
                    {
                        std::cerr << "Erro ao abrir o jogo: " << SDL_GetError() << "\n";
                    }
                }

                if (!lastExport.installerScript.empty())
                {
                    ImGui::SameLine();

                    if (ImGui::Button("Script do instalador"))
                    {
                        const std::string url = "file:///" + FromPath(ToPath(lastExport.installerScript));
                        SDL_OpenURL(url.c_str());
                    }

                    ImGui::SetItemTooltip("Abra no Inno Setup (gratuito) e clique em Compilar:\n"
                                          "sai um Instalar_%s.exe com atalhos e desinstalador.",
                                          Vertex::GameManifest::SafeFileName(project.game.name).c_str());
                }

                if (!lastExport.missing.empty())
                {
                    ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "Citados mas não encontrados (confira os caminhos):");

                    for (const std::string& missing : lastExport.missing)
                    {
                        ImGui::BulletText("%s", missing.c_str());
                    }
                }

                ImGui::PushTextWrapPos(0.0f);

                for (const std::string& warning : lastExport.warnings)
                {
                    ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "Aviso: %s", warning.c_str());
                }

                ImGui::PopTextWrapPos();

                if (ImGui::TreeNode("Arquivos incluídos"))
                {
                    for (const ExportedFile& file : lastExport.files)
                    {
                        ImGui::Text("%s%s", file.name.c_str(), file.fromEngine ? "   (engine)" : "");
                    }

                    ImGui::TreePop();
                }
            }
        }

        ImGui::End();
    }
}
