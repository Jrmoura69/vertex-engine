#include "EditorApp.h"
#include "RHI/RHI.h"
#include "EditorTheme.h"
#include "EditorHub.h"

#include "EditorConsole.h"
#include "EditorPaths.h"
#include "EditorPicking.h"

#include "Core/FileSystem.h"
#include "Platform/AndroidFiles.h"
#include "Scenes/SceneSerializer.h"
#include "Scenes/Prefabs.h"
#include "Core/Profiler.h"
#include "Scenes/StandardBehaviors.h"

#include <SDL3_image/SDL_image.h>

#include <imgui.h>
#include <imgui_internal.h> // DockBuilder (arranjo inicial das janelas)

#include <json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

namespace fs = std::filesystem;

namespace VertexEditor
{
    namespace
    {
        // Nomes fixos das janelas (o que vem depois de ### e o ID).

        constexpr const char* UnsavedPopup = "Alterações não salvas###Unsaved";
        constexpr const char* PathPopup = "Caminho###PathPopup";
        constexpr const char* ShortcutsPopup = "Atalhos do editor###Shortcuts";

        struct DialogRequest
        {
            EditorApp* app;
            int kind;
        };

        void CopyToBuffer(char* buffer, size_t size, const std::string& text)
        {
            if (size == 0)
            {
                return;
            }

            const size_t count = std::min(size - 1, text.size());
            std::memcpy(buffer, text.data(), count);
            buffer[count] = '\0';
        }

        std::string FileStem(const std::string& path)
        {
            return FromPath(ToPath(path).stem());
        }

        bool ReadText(const std::string& path, std::string& out)
        {
            std::ifstream file(ToPath(path), std::ios::binary);

            if (!file)
            {
                return false;
            }

            std::stringstream text;
            text << file.rdbuf();
            out = text.str();
            return true;
        }
    }

    EditorApp::EditorApp()
        : window(nullptr),
          sdlInitialized(false),
          running(false),
          frameCount(0),
          lastTicks(0),
          dirty(false),
          selectedId(0),
          undo(150),
          editPending(false),
          viewX(0.0f), viewY(0.0f), viewWidth(0.0f), viewHeight(0.0f),
          viewHovered(false),
          flying(false),
          flyDeltaX(0.0f), flyDeltaY(0.0f),
          gizmoDragging(false),
          clickStartedInView(false),
          clickStartX(0.0f), clickStartY(0.0f),
          focusAnimating(false),
          focusTime(0.0f),
          orbitDistance(10.0f),
          showHierarchy(true), showInspector(true), showAssets(true), showConsole(true),
          resetLayout(false),
          renamingId(0),
          renameFocus(false),
          assetRefreshTimer(0.0f),
          consoleShowInfo(true), consoleShowWarnings(true), consoleShowErrors(true),
          consoleSeenVersion(0),
          openUnsavedPopup(false),
          runPendingAfterSave(false),
          openShortcutsPopup(false),
          openHub(false),
          openPathPopup(false),
          pathPopupKind(DialogKind::OpenScene),
          dialogOpen(false),
          gameProcess(nullptr)
    {
        renameBuffer[0] = '\0';
        consoleFilter[0] = '\0';
        newProjectName[0] = '\0';
        newProjectParent[0] = '\0';
        pathBuffer[0] = '\0';
    }

    EditorApp::~EditorApp()
    {
        Shutdown();
    }

    // =====================================================================
    // Inicio e fim
    // =====================================================================

    bool EditorApp::Initialize(const Options& newOptions)
    {
        options = newOptions;

        EditorConsole::Get().Install();

        std::cout << "Vertex Editor iniciando...\n";

        if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD))
        {
            std::cerr << "Erro ao iniciar SDL3: " << SDL_GetError() << "\n";
            return false;
        }

        sdlInitialized = true;

        if (char* pref = SDL_GetPrefPath("Vertex", "Editor"))
        {
            prefPath = pref;
            SDL_free(pref);
        }

        const bool firstRun = !std::filesystem::exists(ToPath(prefPath + "editor.json"));
        settings.Load(prefPath + "editor.json");

        SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
        flags |= SDL_WINDOW_FULLSCREEN;   // celular: tela cheia desde o comeco
#endif

        // Abre maximizado (menos nos testes, que precisam de tamanho fixo).
        if (options.frames == 0 && !options.selfTest)
        {
            flags |= SDL_WINDOW_MAXIMIZED;
        }

        // Backend grafico: linha de comando > Preferencias > automatico (Vulkan se der, senao OpenGL).
        Vertex::RHI::Preference graphics = Vertex::RHI::Preference::Auto;
        if (options.graphicsForced) graphics = options.graphics;
        else if (settings.graphics == "vulkan") graphics = Vertex::RHI::Preference::Vulkan;
        else if (settings.graphics == "opengl") graphics = Vertex::RHI::Preference::OpenGL;
        else if (settings.graphics == "gles") graphics = Vertex::RHI::Preference::OpenGLES;
        graphics = Vertex::RHI::ApplyEnvironment(graphics);

        window = renderer.CreateWindowAndDevice("Vertex Editor", options.width, options.height, flags, graphics);

        if (!window && graphics != Vertex::RHI::Preference::Auto)
        {
            // Forcado e nao deu: abre do jeito automatico em vez de nao abrir.
            std::cerr << "Editor: " << Vertex::RHI::PreferenceName(graphics) << " nao abriu; tentando o automatico.\n";
            window = renderer.CreateWindowAndDevice("Vertex Editor", options.width, options.height, flags, Vertex::RHI::Preference::Auto);
        }

        if (!window)
        {
            std::cerr << "Erro ao criar a janela do editor: nenhum backend grafico funcionou.\n";
            return false;
        }

        renderer.SetVSync(options.vsync);

#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
        // Celular: tela cheia (some a barra de status e a de navegacao do sistema).
        SDL_SetWindowFullscreen(window, true);

        // Celular: na primeira vez, o tamanho da interface segue a densidade da tela.
        if (firstRun)
        {
            const float density = SDL_GetWindowDisplayScale(window);
            settings.uiScale = std::clamp(density > 0.0f ? density : 2.0f, 1.0f, 4.0f);
        }
#else
        (void)firstRun;
#endif

        // Logo da Vertex na janela e na barra de tarefas.
        if (SDL_Surface* icon = IMG_Load(Vertex::FileSystem::ResolvePath("Assets/Branding/vertex_icon.png").c_str()))
        {
            SDL_SetWindowIcon(window, icon);
            SDL_DestroySurface(icon);
        }

        ui.SetLayoutFile(prefPath + "editor_layout.ini");
        ui.SetAutoDockSpace(false);

        if (!ui.Initialize(window, renderer.GetGLContext()))
        {
            std::cerr << "Erro ao iniciar o Dear ImGui.\n";
            return false;
        }

        ui.SetVisible(true);
        ApplyTheme(); // paleta da Vertex (ou a das preferencias), icones e negrito
        BuildEditorShell();
        RestoreWindowState();

        // Logo da barra de menus (fora do cache de assets do projeto).
        menuLogo = std::make_unique<Texture>();

        if (!menuLogo->LoadFromFile(Vertex::FileSystem::ResolvePath("Assets/Branding/vertex_icon.png").c_str(), false))
        {
            menuLogo.reset();
        }

        ImGuiIO& io = ImGui::GetIO();
        // Janelas so se movem pela barra de titulo: clicar e arrastar
        // dentro da cena e para a camera e os gizmos.
        io.ConfigWindowsMoveFromTitleBarOnly = true;

        scene.InitializeRenderer(renderer);
        thumbScene.InitializeRenderer(renderer); // miniaturas dos modelos (Assets)
        SetupMaterialPreview();                   // Editor de Material

        // Os mesmos comportamentos do jogo: no Play eles rodam de verdade.
        // Editando, so ficam ligados (o editor nao chama scene.Update).
        Vertex::BehaviorContext behaviors;
        behaviors.audio = &audio;
        behaviors.showMessage = [](const std::string& text) { std::cout << "[jogo] " << text << "\n"; };
        Vertex::RegisterStandardBehaviors(scene, behaviors);

        // Scripts Lua: no Play rodam pelo painel da cena.
        gameUI.Initialize();
        scriptFont.LoadFromFile(Vertex::FileSystem::ResolvePath("Assets/Fonts/DejaVuSans.ttf").c_str(), 32.0f);

        Vertex::ScriptServices services;
        services.input = &gameInput;
        services.audio = &audio;
        services.ui = &gameUI;
        services.font = &scriptFont;
        services.assets = &assets;
        services.viewSize = [this](float& width, float& height)
        {
            const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
            width = viewWidth * scale.x;
            height = viewHeight * scale.y;
        };
        services.mousePosition = [this](float& x, float& y)
        {
            // Mouse da janela -> pixels dentro do painel da cena.
            const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
            x = (gameInput.GetMouseX() - viewX) * scale.x;
            y = (gameInput.GetMouseY() - viewY) * scale.y;
        };
        services.loadScene = [this](const std::string& path) { pendingPlayScene = path; };
        services.quit = [this]() { quitPlayRequested = true; };

        // No editor os saves ficam no projeto (pasta Saves, fora do jogo exportado).
        services.saveFolder = [this]() { return project.IsOpen() ? project.root + "/Saves" : std::string(); };
        services.setFullscreen = [](bool fullscreen)
        {
            std::cout << "Game.SetFullscreen(" << (fullscreen ? "true" : "false") << "): vale no jogo exportado\n";
        };
        scripts.Initialize(scene, services);

        gizmo.SetDrawInWindow(true);

        editorCamera.SetPosition(Vertex::Vector3(0.0f, 4.0f, 9.0f));
        editorCamera.LookAt(Vertex::Vector3(0.0f, 0.0f, 0.0f));
        editorCamera.SetFarPlane(500.0f);

        const char* documents = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS);

        if (!documents)
        {
            documents = SDL_GetUserFolder(SDL_FOLDER_HOME);
        }
        CopyToBuffer(newProjectParent, sizeof(newProjectParent),
                     FromPath(ToPath(documents ? documents : ".") / "Vertex Projetos"));

        // Android: projetos na pasta do app (o usuario ve em Android/data/com.vertex.editor/files).
        if (const std::string phone = Vertex::Android::ProjectsFolder(); !phone.empty())
        {
            CopyToBuffer(newProjectParent, sizeof(newProjectParent), phone);
        }
        CopyToBuffer(newProjectName, sizeof(newProjectName), "MeuJogo");

        running = true;

        if (!options.projectPath.empty())
        {
            OpenProject(options.projectPath);
        }

        if (project.IsOpen() && !options.scenePath.empty())
        {
            OpenScene(options.scenePath);
        }

        if (!options.selectName.empty())
        {
            Select(scene.FindGameObject(options.selectName.c_str()));
        }

        if (!options.assetFolder.empty() && project.IsOpen())
        {
            assetFolder = options.assetFolder;
            RefreshAssets();
        }

        // Linha de comando: exportar e fechar (para automatizar builds).
        if (!options.exportFolder.empty())
        {
            const bool ok = project.IsOpen() && RunExport(options.exportFolder, options.exportPack);
            exitCode = ok ? 0 : 3;
            running = false;
        }

        if (options.startPlay && project.IsOpen())
        {
            StartPlay();
        }

        if (!options.guide.empty())
        {
            OpenGuide(options.guide);
        }

        // Modo toque: --toque, "on" nas preferencias, ou celular/tablet no automatico.
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
        const bool touchDevice = true;
#else
        const bool touchDevice = false;
#endif
        if (options.touch || settings.touchMode == "on" || (settings.touchMode == "auto" && touchDevice))
        {
            SetTouchUI(true);
        }

        std::cout << "Vertex Editor pronto.\n";

        return true;
    }

    void EditorApp::Shutdown()
    {
        if (!sdlInitialized)
        {
            return;
        }

        SaveWindowState();

        // Fechou direito: sem session.lock e sem copias automaticas.
        autosave.EndSession(true);

        if (!prefPath.empty())
        {
            settings.Save(prefPath + "editor.json");
        }

        if (gameProcess)
        {
            SDL_DestroyProcess(gameProcess);  // nao fecha o jogo, so solta o controle
            gameProcess = nullptr;
        }

        if (flying && window)
        {
            SDL_SetWindowRelativeMouseMode(window, false);
        }

        if (IsPlaying())
        {
            playState = PlayState::Editing;
        }

        scripts.Shutdown();
        scene.ShutdownRenderer(renderer);
        ShutdownMaterialEditor();
        thumbScene.Clear();
        thumbScene.ShutdownRenderer(renderer);

        for (auto& thumb : modelThumbs)
        {
            if (thumb.second) thumb.second->Destroy();
        }

        modelThumbs.clear();
        scene.Clear();
        assets.Clear();
        sceneTarget.Destroy();
        previewTarget.Destroy();
        scriptFont.Destroy();
        gameUI.Shutdown();
        audio.Shutdown();
        gameInput.Shutdown();

        menuLogo.reset();
        guideImages.clear();
        ui.Shutdown();
        renderer.Shutdown();

        if (window)
        {
            SDL_DestroyWindow(window);
            window = nullptr;
        }

        SDL_Quit();
        sdlInitialized = false;

        EditorConsole::Get().Uninstall();
    }

    void EditorApp::Run()
    {
        lastTicks = SDL_GetTicksNS();

        // VERTEX_FIXED_TIME=1: cada frame vale 1/60 s (imagens iguais entre builds).
        const bool fixedTime = std::getenv("VERTEX_FIXED_TIME") != nullptr;

        while (running)
        {
            const Uint64 now = SDL_GetTicksNS();
            const float deltaTime = fixedTime ? 1.0f / 60.0f : std::min(static_cast<float>(now - lastTicks) / 1e9f, 0.1f);
            lastTicks = now;

            // Perfilador: mede so com o painel aberto.
            Vertex::Profiler::Get().SetEnabled(showProfiler && project.IsOpen());
            Vertex::Profiler::Get().BeginFrame();

            gameInput.BeginFrame();
            ProcessEvents();
            UpdateTouch(deltaTime);
            ProcessDialogResults();
            UpdatePlay(deltaTime);
            UpdateTimelineEditor(deltaTime);
            UpdateAutosave(deltaTime);

            // Editando: .lua salvos sao relidos (variaveis novas no inspetor).
            // No Play quem confere e o proprio ScriptSystem.
            scriptReloadTimer += deltaTime;

            if (!IsPlaying() && scriptReloadTimer > 0.5f)
            {
                scriptReloadTimer = 0.0f;
                scripts.ReloadChangedScripts();
            }

            if (gameProcess)
            {
                int exitCode = 0;

                if (SDL_WaitProcess(gameProcess, false, &exitCode))
                {
                    std::cout << "Teste no jogo encerrado (codigo " << exitCode << ").\n";
                    SDL_DestroyProcess(gameProcess);
                    gameProcess = nullptr;
                }
            }

            frameDelta = deltaTime;
            ui.BeginFrame();
            ApplySafeArea();

            // Sem projeto (ou com o Hub aberto) so a tela inicial aparece:
            // nada do editor por tras dela.
            hubScreen = !project.IsOpen() || hubVisible || openHub;

            if (!hubScreen)
            {
                VERTEX_PROFILE("Editor: painéis");
                DrawMenuBar();
                DrawMainToolbar();
                DrawStatusBar();
                DrawDockSpace();
                SyncTools();

                panels.DrawAll();
                DrawTouchBar();
                ApplyTouchScroll();
                DrawSmartSetupCard();
                DrawSmartSetupDialogs();

                if (!options.focusWindow.empty() && frameCount == 3)
                {
                    ImGui::SetWindowFocus((std::string("###") + options.focusWindow).c_str());
                }
            }

            DrawPopups();
            if (hubScreen) ApplyTouchScroll();   // Hub no celular: rolar com o dedo
            DrawPreferences();
            RunPendingPrefabActions();

            if (!hubScreen)
            {
                HandleShortcuts();
            }
            VertexNotification::Draw(deltaTime);
            UpdateWindowTitle();

            if (options.selfTest)
            {
                SelfTestStep();
            }

            RenderFrame();
            Vertex::Profiler::Get().EndFrame();

            ++frameCount;

            if (options.frames > 0 && frameCount >= options.frames)
            {
                running = false;
            }
        }
    }

    void EditorApp::ProcessEvents()
    {
        SDL_Event event;

        while (SDL_PollEvent(&event))
        {
            // Botao "voltar" do Android: fecha o menu/janela aberta, para o Play.
            if (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == SDL_SCANCODE_AC_BACK && !event.key.repeat)
            {
                HandleBackButton();
                continue;
            }

            ui.ProcessEvent(event);
            RouteGameEvent(event);

            switch (event.type)
            {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                RunAfterUnsavedCheck([this]() { running = false; });
                break;

            // Celular (versao futura): o sistema pode fechar o app em segundo
            // plano sem avisar; a copia automatica sai na hora.
            case SDL_EVENT_WILL_ENTER_BACKGROUND:
            case SDL_EVENT_TERMINATING:
            case SDL_EVENT_LOW_MEMORY:
                AutosaveNow();
                break;

            case SDL_EVENT_MOUSE_MOTION:
                if (flying)
                {
                    flyDeltaX += event.motion.xrel;
                    flyDeltaY += event.motion.yrel;
                }
                break;

            case SDL_EVENT_FINGER_DOWN:
            case SDL_EVENT_FINGER_MOTION:
            case SDL_EVENT_FINGER_UP:
            case SDL_EVENT_FINGER_CANCELED:
                HandleTouchEvent(event);
                break;

            case SDL_EVENT_DROP_FILE:
                if (event.drop.data)
                {
                    ImportDroppedFile(event.drop.data);
                }
                break;

            default:
                break;
            }
        }
    }

    void EditorApp::RenderFrame()
    {
        if (!hubScreen)
        {
            VERTEX_PROFILE("Render da cena");
            RenderSceneView();
        }

        renderer.SetRenderTarget(nullptr);
        renderer.BeginFrame(Vertex::Vector3(0.06f, 0.06f, 0.07f));

        {
            VERTEX_PROFILE("Editor: desenhar");
            ui.EndFrame();
        }

        if (!options.screenshotPath.empty() && options.frames > 0 && frameCount + 1 == options.frames)
        {
            renderer.SaveScreenshot(options.screenshotPath.c_str());
        }

        renderer.EndFrame();
    }

    void EditorApp::UpdateWindowTitle()
    {
        std::string title = "Vertex Editor";

        if (project.IsOpen())
        {
            title += " - " + project.name + " - ";
            title += InPrefabMode() ? "Prefab: " + prefabEditPath
                                    : scenePath.empty() ? std::string("(cena nova)") : project.ToRelative(scenePath);

            if (dirty)
            {
                title += " *";
            }

            if (IsPlaying())
            {
                title += playState == PlayState::Paused ? "  [PAUSADO]" : "  [JOGANDO]";
            }
        }

        if (title != lastTitle)
        {
            SDL_SetWindowTitle(window, title.c_str());
            lastTitle = title;
        }
    }

    // =====================================================================
    // Menus, encaixe das janelas e atalhos
    // =====================================================================

    void EditorApp::DrawStatusBar()
    {
        // Barra fina embaixo: estado, cena, ultima mensagem, avisos e numeros.
        ImGuiViewport* viewport = ImGui::GetMainViewport();
        const float height = ImGui::GetFrameHeight() + 2.0f;
        const ImGuiWindowFlags flags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_MenuBar;

        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 3.0f));

        if (ImGui::BeginViewportSideBar("##barraDeStatus", viewport, ImGuiDir_Down, height, flags))
        {
            if (ImGui::BeginMenuBar())
            {
                // ---- esquerda: marca e versao ----
                if (Texture* logo = menuLogo.get())
                {
                    const float size = ImGui::GetTextLineHeight();
                    ImGui::Image(static_cast<ImTextureID>(static_cast<std::uintptr_t>(logo->GetID())), ImVec2(size, size), ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f));
                    ImGui::SameLine(0.0f, 6.0f);
                }

#ifndef VERTEX_VERSION
#define VERTEX_VERSION "dev"
#endif
                const bool phone = PhoneLayout();
                if (!phone)
                {
                    ImGui::TextDisabled("Vertex Engine v%s · Developer Build", VERTEX_VERSION);
                    ImGui::SameLine(0.0f, 20.0f);
                }

                const bool playing = IsPlaying();
                const bool paused = playState == PlayState::Paused;

                if (playing)
                {
                    Theme::IconText(paused ? Theme::Icon::Pause : Theme::Icon::Play, paused ? Theme::Silver : Theme::PlayGreen);
                    ImGui::SameLine(0.0f, 6.0f);
                    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Theme::AccentBright), paused ? "Pausado  %.1f s" : "Jogando  %.1f s", playTime);
                }
                else
                {
                    Theme::IconText(Theme::Icon::Scene, Theme::AccentBright);
                    ImGui::SameLine(0.0f, 6.0f);

                    if (project.IsOpen())
                    {
                        const std::string scene = InPrefabMode() ? "Prefab: " + prefabEditPath : scenePath.empty() ? std::string("(cena nova)") : project.ToRelative(scenePath);
                        ImGui::Text("%s%s", scene.c_str(), dirty ? " *" : "");
                        ImGui::SetItemTooltip(dirty ? "Alterações não salvas (Ctrl+S)" : "Tudo salvo");
                    }
                    else
                    {
                        ImGui::TextDisabled("Nenhum projeto aberto");
                    }
                }

                // ---- direita (medida antes, para alinhar) ----
                EditorConsole& console = EditorConsole::Get();
                const int warnings = console.GetCount(EditorConsole::Level::Warning);
                const int errors = console.GetCount(EditorConsole::Level::Error);

                char numbers[200];
                if (phone)
                    std::snprintf(numbers, sizeof(numbers), "%zu objetos", scene.GetGameObjectCount());
                else
                    std::snprintf(numbers, sizeof(numbers), "%zu objetos   %d desenhados   %d fora da câmera   %d draw calls   Projeto: %s",
                                  scene.GetGameObjectCount(), sceneObjectsDrawn, sceneObjectsCulled, sceneDrawCalls,
                                  project.IsOpen() ? project.name.c_str() : "-");
                char warnText[16];
                char errorText[16];
                std::snprintf(warnText, sizeof(warnText), "%d", warnings);
                std::snprintf(errorText, sizeof(errorText), "%d", errors);

                const float icon = ImGui::GetFontSize();
                const float gap = ImGui::GetStyle().ItemSpacing.x;
                const float rightWidth = icon * 2.0f + ImGui::CalcTextSize(warnText).x + ImGui::CalcTextSize(errorText).x +
                                         ImGui::CalcTextSize(numbers).x + gap * 2.0f + 6.0f * 2.0f + 24.0f + 8.0f + 22.0f;
                const float rightStart = ImGui::GetWindowWidth() - rightWidth;

                // ---- meio: ultima mensagem do console ----
                EditorConsole::Entry last;

                if (console.GetLast(last))
                {
                    ImGui::SameLine(0.0f, 24.0f);
                    const float space = rightStart - ImGui::GetCursorPosX() - 16.0f;

                    if (space > 60.0f)
                    {
                        const ImVec4 color = last.level == EditorConsole::Level::Error ? ImVec4(1.0f, 0.45f, 0.45f, 1.0f)
                                           : last.level == EditorConsole::Level::Warning ? ImVec4(1.0f, 0.8f, 0.35f, 1.0f)
                                           : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
                        const ImVec2 at = ImGui::GetCursorScreenPos();
                        ImGui::PushClipRect(at, ImVec2(at.x + space, at.y + ImGui::GetFrameHeight()), true);
                        ImGui::TextColored(color, "%s", last.text.c_str());
                        ImGui::PopClipRect();
                    }
                }

                ImGui::SameLine(std::max(rightStart, ImGui::GetCursorPosX() + 16.0f));

                // Avisos e erros: clicar abre o console.
                const ImVec2 countsStart = ImGui::GetCursorScreenPos();
                Theme::IconText(Theme::Icon::Warning, warnings > 0 ? IM_COL32(255, 200, 80, 255) : Theme::Muted);
                ImGui::SameLine(0.0f, 6.0f);
                ImGui::TextUnformatted(warnText);
                ImGui::SameLine();
                Theme::IconText(Theme::Icon::Error, errors > 0 ? IM_COL32(255, 95, 95, 255) : Theme::Muted);
                ImGui::SameLine(0.0f, 6.0f);
                ImGui::TextUnformatted(errorText);

                const ImVec2 countsEnd(ImGui::GetItemRectMax().x, ImGui::GetItemRectMax().y);

                if (ImGui::IsMouseHoveringRect(countsStart, countsEnd))
                {
                    ImGui::SetTooltip("Avisos e erros (clique para abrir o console)");

                    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                    {
                        showConsole = true;
                        ImGui::SetWindowFocus("###Console");
                    }
                }

                ImGui::SameLine(0.0f, 24.0f);
                ImGui::TextDisabled("%s", numbers);

                // Bolinha: verde = tudo salvo, laranja = alteracoes nao salvas.
                ImGui::SameLine(0.0f, 10.0f);
                const ImVec2 dot = ImGui::GetCursorScreenPos();
                const float r = ImGui::GetTextLineHeight() * 0.3f;
                ImGui::Dummy(ImVec2(r * 2.0f + 2.0f, ImGui::GetTextLineHeight()));
                ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(dot.x + r + 1.0f, dot.y + ImGui::GetTextLineHeight() * 0.5f + 1.0f), r,
                                                            dirty ? Theme::WarningColor : Theme::PlayGreen);
                if (dirty && autosave.LastSave() > 0)
                    ImGui::SetItemTooltip("Alterações não salvas (Ctrl+S)\nCópia automática: %s", Autosave::FormatTime(autosave.LastSave()).c_str());
                else
                    ImGui::SetItemTooltip(dirty ? "Alterações não salvas (Ctrl+S)" : "Tudo salvo");

                ImGui::EndMenuBar();
            }
        }

        ImGui::End();
        ImGui::PopStyleVar();
    }

    // =====================================================================
    // Janelas de dialogo do editor
    // =====================================================================

    void EditorApp::DrawPopups()
    {
        if (!project.IsOpen() || openHub)
        {
            if (!hubVisible)
            {
                ImGui::SetNextWindowFocus();
                hubPage = settings.recentProjects.empty() ? 1 : 0;   // primeira vez: direto em "Novo projeto"
                if (options.hubPage >= 0) hubPage = options.hubPage;
                options.hubPage = -1;
                hubSearch[0] = '\0';
            }

            hubVisible = true;
            openHub = false;
        }

        DrawProjectHub();
        DrawGuideWindow();

        if (project.IsOpen())
        {
            DrawGameSettingsWindow();
            DrawExportWindow();
        }

        DrawRecoveryPopup();

        if (openUnsavedPopup)
        {
            ImGui::OpenPopup(UnsavedPopup);
            openUnsavedPopup = false;
        }

        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

        if (ImGui::BeginPopupModal(UnsavedPopup, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::Text(InPrefabMode() ? "O prefab tem alterações que não foram salvas." : "A cena tem alterações que não foram salvas.");
            ImGui::Text("Salvar antes de continuar?");
            ImGui::Spacing();

            if (ImGui::Button("Salvar", ImVec2(120, 0)))
            {
                if (SaveScene())
                {
                    if (pendingAction) pendingAction();
                    pendingAction = nullptr;
                }
                else if (scenePath.empty())
                {
                    runPendingAfterSave = true; // continua depois do "Salvar como"
                }

                ImGui::CloseCurrentPopup();
            }

            ImGui::SameLine();

            if (ImGui::Button("Não salvar", ImVec2(120, 0)))
            {
                if (!InPrefabMode()) autosave.Remove(project.ToRelative(scenePath));   // descartou: a copia tambem
                std::function<void()> action = pendingAction;
                pendingAction = nullptr;
                ImGui::CloseCurrentPopup();

                if (action) action();
            }

            ImGui::SameLine();

            if (ImGui::Button("Cancelar", ImVec2(120, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
            {
                pendingAction = nullptr;
                ImGui::CloseCurrentPopup();
            }

            ImGui::EndPopup();
        }

        // Caminho digitado (quando o dialogo do sistema nao abre).
        if (openPathPopup)
        {
            ImGui::OpenPopup(PathPopup);
            openPathPopup = false;
        }

        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

        if (ImGui::BeginPopupModal(PathPopup, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            const char* what = "Arquivo";

            switch (pathPopupKind)
            {
            case DialogKind::OpenScene: what = "Cena a abrir (.vscene)"; break;
            case DialogKind::SaveSceneAs: what = "Salvar a cena como (.vscene)"; break;
            case DialogKind::OpenProject: what = "Pasta do projeto"; break;
            case DialogKind::ChooseProjectParent: what = "Pasta onde criar o projeto"; break;
            case DialogKind::ChooseExportFolder: what = "Pasta do jogo exportado"; break;
            case DialogKind::ImportAssets: what = "Arquivo a importar (caminho completo)"; break;
            }

            ImGui::Text("%s", what);
            ImGui::TextDisabled("Relativo ao projeto ou caminho completo.");

            ImGui::SetNextItemWidth(520.0f);

            if (ImGui::IsWindowAppearing())
            {
                ImGui::SetKeyboardFocusHere();
            }

            const bool enter = ImGui::InputText("##caminho", pathBuffer, sizeof(pathBuffer), ImGuiInputTextFlags_EnterReturnsTrue);

            if (ImGui::Button("OK", ImVec2(120, 0)) || enter)
            {
                ImGui::CloseCurrentPopup();
                HandleDialogResult(pathPopupKind, pathBuffer);
            }

            ImGui::SameLine();

            if (ImGui::Button("Cancelar", ImVec2(120, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
            {
                runPendingAfterSave = false;
                ImGui::CloseCurrentPopup();
            }

            ImGui::EndPopup();
        }

        if (openAboutPopup)
        {
            ImGui::OpenPopup("Sobre###About");
            openAboutPopup = false;
        }

        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

        if (ImGui::BeginPopupModal("Sobre###About", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            // Logo (cache de texturas: carrega uma vez).
            if (Texture* logo = assets.LoadTexture(Vertex::FileSystem::ResolvePath("Assets/Branding/vertex_logo.png"), false))
            {
                const float size = 280.0f;
                ImGui::SetCursorPosX((ImGui::GetContentRegionAvail().x - size) * 0.5f + ImGui::GetCursorPosX());
                ImGui::Image(static_cast<ImTextureID>(static_cast<std::uintptr_t>(logo->GetID())), ImVec2(size, size),
                             ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f));
            }

            ImGui::TextUnformatted("Vertex Engine: motor 3D com editor, scripts Lua e exportação.");
            ImGui::TextDisabled("C++20, SDL3, OpenGL 3.3, Jolt Physics, Dear ImGui, Lua 5.4.");

            if (ImGui::Button("Fechar", ImVec2(120, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
            {
                ImGui::CloseCurrentPopup();
            }

            ImGui::EndPopup();
        }

        if (openShortcutsPopup)
        {
            ImGui::OpenPopup(ShortcutsPopup);
            openShortcutsPopup = false;
        }

        if (ImGui::BeginPopupModal(ShortcutsPopup, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            const char* rows[][2] = {
                { "Botão direito + mouse", "Olhar em volta" },
                { "Botão direito + W A S D / Q E", "Voar pela cena (Shift = rápido)" },
                { "Botão do meio + arrastar", "Arrastar a vista" },
                { "Alt + botão esquerdo", "Girar em volta do selecionado" },
                { "Rodinha", "Aproximar / afastar" },
                { "Clique", "Selecionar objeto" },
                { "W / E / R", "Mover / girar / escalar" },
                { "Ctrl (segurando)", "Encaixe temporário ao arrastar" },
                { "F", "Focar no selecionado" },
                { "F2", "Renomear" },
                { "Ctrl+D", "Duplicar" },
                { "Delete", "Apagar" },
                { "Ctrl+Z / Ctrl+Y", "Desfazer / refazer" },
                { "Ctrl+S / Ctrl+Shift+S", "Salvar / salvar como" },
                { "Ctrl+N / Ctrl+O", "Nova cena / abrir cena" },
                { "Ctrl+P", "Play / parar (a cena volta como era)" },
                { "Ctrl+Shift+P / Ctrl+Alt+P", "Pausar / avançar um frame" },
                { "Esc (no Play)", "Solta o teclado do jogo" },
                { "F5", "Testar em janela separada" },
            };

            if (ImGui::BeginTable("atalhos", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV))
            {
                for (const auto& row : rows)
                {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(row[0]);
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(row[1]);
                }

                ImGui::EndTable();
            }

            if (ImGui::Button("Fechar", ImVec2(120, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
            {
                ImGui::CloseCurrentPopup();
            }

            ImGui::EndPopup();
        }
    }

    // =====================================================================
    // Projetos (a tela inicial fica em EditorHub.cpp)
    // =====================================================================

    bool EditorApp::ApplyProjectTemplate(EditorProject& created, int templateIndex, std::string& error)
    {
        const std::vector<ProjectTemplate>& templates = ProjectTemplates();

        if (templateIndex <= 0 || templateIndex >= static_cast<int>(templates.size()))
        {
            return true; // vazio: a cena inicial ja foi criada
        }

        const ProjectTemplate& chosen = templates[templateIndex];
        const char* base = Vertex::FileSystem::BasePath();
        const fs::path engine = ToPath(base ? base : "");
        const fs::path root = ToPath(created.root);
        std::error_code fsError;

        // 1) As cenas do modelo.
        for (const char* sceneName : chosen.scenes)
        {
            const fs::path from = engine / ToPath(sceneName);
            const fs::path to = root / ToPath(sceneName);
            fs::create_directories(to.parent_path(), fsError);
            fs::copy_file(from, to, fs::copy_options::overwrite_existing, fsError);

            if (fsError)
            {
                error = "nao foi possivel copiar " + std::string(sceneName) + ": " + fsError.message();
                return false;
            }
        }

        // 2) Tudo o que elas usam (modelos, texturas, sons, outras cenas
        //    citadas pelos scripts): a mesma lista que a exportacao faz.
        ExportOptions options;
        options.projectRoot = created.root;
        options.engineFolder = base ? base : "";
        std::vector<std::string> missing;
        int copied = 0;

        for (int pass = 0; pass < 3; ++pass) // cenas citadas trazem mais arquivos
        {
            bool any = false;

            for (const ExportedFile& file : CollectGameFiles(options, missing))
            {
                if (!file.fromEngine || file.name.rfind("Assets/", 0) != 0)
                {
                    continue; // shaders e afins continuam vindo da engine
                }

                const fs::path to = root / ToPath(file.name);

                if (fs::exists(to, fsError))
                {
                    continue;
                }

                fs::create_directories(to.parent_path(), fsError);
                fs::copy_file(ToPath(file.source), to, fs::copy_options::skip_existing, fsError);

                if (!fsError)
                {
                    ++copied;
                    any = true;
                }
            }

            if (!any) break;
        }

        created.startScene = chosen.startScene;

        if (!created.Save(error))
        {
            return false;
        }

        std::cout << "Modelo \"" << chosen.name << "\": " << chosen.scenes.size() << " cena(s) e " << copied << " arquivo(s) copiados.\n";
        return true;
    }

    bool EditorApp::CreateProject(const std::string& parent, const std::string& name, int templateIndex)
    {
        EditorProject created;
        std::string error;

        if (!EditorProject::Create(parent, name, created, error) || !ApplyProjectTemplate(created, templateIndex, error))
        {
            hubError = "Não foi possível criar o projeto: " + error;
            std::cerr << "Erro: " << hubError << "\n";
            return false;
        }

        std::cout << "Projeto criado: " << created.root << "\n";
        return OpenProject(created.root);
    }

    bool EditorApp::OpenProject(const std::string& folder)
    {
        EditorProject opened;
        std::string error;

        if (!EditorProject::Open(folder, opened, error))
        {
            hubError = "Não foi possível abrir o projeto: " + error;
            std::cerr << "Erro: " << hubError << "\n";
            return false;
        }

        // Os caminhos das cenas ("Assets/...") passam a valer a partir da
        // pasta do projeto. Shaders e fontes da engine continuam vindo da
        // pasta do editor (FileSystem::ResolvePath procura nas duas).
        std::error_code fsError;
        fs::current_path(ToPath(opened.root), fsError);

        if (fsError)
        {
            hubError = "Não foi possível entrar na pasta " + opened.root + ": " + fsError.message();
            std::cerr << "Erro: " << hubError << "\n";
            return false;
        }

        hubError.clear();

        // Texturas e modelos do projeto anterior.
        scene.Clear();
        assets.Clear();

        autosave.EndSession(true);   // o projeto anterior fechou direito
        project = opened;
        settings.AddRecent(project.root);
        settings.Save(prefPath + "editor.json");

        std::cout << "Projeto aberto: " << project.name << " (" << project.root << ")\n";

        assetFolder.clear();
        RefreshAssets();

        CopyToBuffer(exportFolder, sizeof(exportFolder),
                     project.root + "/Build/" + Vertex::GameManifest::SafeFileName(project.game.name));
        hasExportReport = false;

        std::error_code existsError;

        if (!project.startScene.empty() && fs::exists(ToPath(project.ToAbsolute(project.startScene)), existsError))
        {
            if (!OpenScene(project.startScene))
            {
                NewScene();
            }
        }
        else
        {
            NewScene();
        }

        // Salvamento automatico: copias de uma sessao que caiu sao oferecidas.
        recoveryEntries.clear();

        if (autosave.BeginSession(project.root))
        {
            recoveryEntries = Autosave::FindRecoverable(project.root);
            recoveryChoice = 0;
            openRecoveryPopup = !recoveryEntries.empty();

            if (openRecoveryPopup)
            {
                std::cout << "Recuperacao: " << recoveryEntries.size() << " copia(s) automatica(s) de uma sessao que nao fechou direito.\n";
            }
        }
        else if (autosave.OtherEditorRunning())
        {
            std::cout << "Aviso: este projeto esta aberto em outro Vertex Editor; o salvamento automatico fica desligado nesta janela.\n";
            Notify("Este projeto está aberto em outro editor. Salvamento automático desligado aqui.", VxNotifyKind::Warning);
        }

        return true;
    }

    // =====================================================================
    // Cenas
    // =====================================================================

    void EditorApp::NewScene()
    {
        timelineSnapshot.clear();          // a cena vai embora: nada para devolver
        timelineCameraSaved = false;
        StopTimelinePreview();
        timelineOwner = 0;
        if (InPrefabMode() && !enteringPrefab)
        {
            ExitPrefabMode();
        }

        scene.Clear();

        // Mesmo ambiente da cena inicial de um projeto novo.
        scene.SetBackgroundColor(Vertex::Vector3(0.42f, 0.55f, 0.72f));
        scene.SetAmbientColor(Vertex::Vector3(0.32f, 0.36f, 0.44f));
        scene.GetDirectionalLight().SetDirection(Vertex::Vector3(0.5f, -1.0f, -0.4f));
        scene.GetDirectionalLight().SetIntensity(2.4f);
        scene.SetShadowArea(Vertex::Vector3(0.0f, 0.0f, 0.0f), 20.0f);

        Vertex::Camera camera;
        camera.SetPosition(Vertex::Vector3(0.0f, 3.0f, 8.0f));
        camera.LookAt(Vertex::Vector3(0.0f, 0.5f, 0.0f));
        scene.SetCamera(camera);

        editorCamera.SetPosition(camera.GetPosition() + Vertex::Vector3(0.0f, 1.0f, 2.0f));
        editorCamera.LookAt(Vertex::Vector3(0.0f, 0.0f, 0.0f));

        scenePath.clear();
        undo.Clear();
        editPending = false;
        dirty = false;
        selectedId = 0;
        cameraSelected = false;

        std::cout << "Cena nova.\n";
    }

    void EditorApp::PreRegisterBehaviors(const std::string& sceneText)
    {
        // Comportamentos sao codigo C++ do JOGO; o editor nao os executa.
        // Registra-los vazios evita avisos e mantem os nomes no arquivo.
        const nlohmann::json json = nlohmann::json::parse(sceneText, nullptr, false);

        if (json.is_discarded() || !json.is_object() || !json.contains("objects") || !json["objects"].is_array())
        {
            return;
        }

        for (const nlohmann::json& object : json["objects"])
        {
            if (!object.is_object() || !object.contains("behaviors") || !object["behaviors"].is_array())
            {
                continue;
            }

            for (const nlohmann::json& name : object["behaviors"])
            {
                if (name.is_string() && !scene.IsBehaviorRegistered(name.get<std::string>()))
                {
                    scene.RegisterBehavior(name.get<std::string>(), [](Vertex::GameObject&) {});
                }
            }
        }
    }

    bool EditorApp::OpenScene(const std::string& path)
    {
        StopTimelinePreview();             // devolve a cena antes de trocar
        timelineOwner = 0;
        if (InPrefabMode())
        {
            ExitPrefabMode();
        }

        const std::string absolute = project.ToAbsolute(path);
        std::string text;

        if (!ReadText(absolute, text))
        {
            std::cerr << "Erro: nao foi possivel abrir " << absolute << "\n";
            return false;
        }

        PreRegisterBehaviors(text);

        const std::string label = project.ToRelative(absolute);

        if (!Vertex::SceneSerializer::LoadSceneFromString(scene, text, assets, label))
        {
            return false;
        }

        scenePath = absolute;
        undo.Clear();
        editPending = false;
        dirty = false;
        selectedId = 0;
        cameraSelected = false;

        // A vista do editor comeca onde esta a camera do jogo.
        editorCamera.SetPosition(scene.GetCamera().GetPosition());
        editorCamera.SetRotation(scene.GetCamera().GetRotation());

        // Objetos ligados a um .vmat pegam os valores atuais do arquivo.
        if (const int refreshed = RefreshLinkedMaterials())
        {
            dirty = true;
            std::cout << refreshed << " objeto(s) atualizados a partir dos materiais (.vmat); salve a cena para guardar.\n";
        }

        // Copias de prefab pegam o prefab como esta no disco (mantendo o que mudou nelas).
        if (const int refreshed = RefreshLinkedPrefabs())
        {
            dirty = true;
            std::cout << refreshed << " cópia(s) de prefab atualizadas; salve a cena para guardar.\n";
        }

        std::cout << "Cena aberta: " << label << " (" << scene.GetGameObjectCount() << " objetos)\n";
        return true;
    }

    bool EditorApp::SaveSceneAs(const std::string& path)
    {
        StopTimelinePreview();             // salva a cena de verdade, sem a previa da linha do tempo
        if (path.empty())
        {
            return false;
        }

        std::string absolute = project.ToAbsolute(path);

        if (ToPath(absolute).extension() != ".vscene")
        {
            absolute += ".vscene";
        }

        std::error_code error;
        fs::create_directories(ToPath(absolute).parent_path(), error);

        // O que cada copia de prefab tem de diferente vai junto no arquivo.
        RefreshAllPrefabOverrides();

        if (!Vertex::SceneSerializer::SaveScene(scene, absolute))
        {
            std::cerr << "Erro ao salvar a cena em " << absolute << "\n";
            return false;
        }

        // Salva de verdade: a copia automatica (da cena antiga ou da nova) sai.
        autosave.Remove(project.ToRelative(scenePath));
        autosave.Remove(project.ToRelative(absolute));
        autosave.ResetTimer();
        scenePath = absolute;
        dirty = false;

        // Primeira cena salva de um projeto vira a cena inicial do jogo.
        std::error_code existsError;

        if (project.startScene.empty() || !fs::exists(ToPath(project.ToAbsolute(project.startScene)), existsError))
        {
            project.startScene = project.ToRelative(absolute);
            std::string saveError;
            project.Save(saveError);
        }

        std::cout << "Cena salva: " << project.ToRelative(absolute) << "\n";
        RefreshAssets();
        return true;
    }

    bool EditorApp::SaveScene()
    {
        if (!project.IsOpen())
        {
            return false;
        }

        if (IsPlaying())
        {
            std::cout << "Aviso: pare o Play (Ctrl+P) antes de salvar; o que mudou no Play nao e salvo.\n";
            return false;
        }

        if (InPrefabMode())
        {
            return SavePrefabMode();   // Ctrl+S no modo prefab grava o prefab
        }

        if (scenePath.empty())
        {
            StartSaveAs();
            return false;
        }

        return SaveSceneAs(scenePath);
    }

    void EditorApp::StartSaveAs()
    {
        if (IsPlaying())
        {
            std::cout << "Aviso: pare o Play (Ctrl+P) antes de salvar.\n";
            return;
        }

        if (project.IsOpen())
        {
            ShowFileDialog(DialogKind::SaveSceneAs);
        }
    }

    void EditorApp::RunAfterUnsavedCheck(std::function<void()> action)
    {
        // Trocar de cena/projeto ou fechar: sai do Play antes.
        StopPlay();

        // No modo prefab: primeiro o prefab (salvar?), depois volta para a
        // cena e pergunta da cena.
        if (InPrefabMode())
        {
            std::function<void()> original = std::move(action);
            action = [this, original]() { ExitPrefabMode(); RunAfterUnsavedCheck(original); };
        }

        if (!dirty || !project.IsOpen())
        {
            action();
            return;
        }

        pendingAction = std::move(action);
        openUnsavedPopup = true;
    }

    void EditorApp::TestInGame()
    {
        if (!project.IsOpen())
        {
            return;
        }

#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
        // No celular nao ha "outra janela": o Play do editor ja roda o jogo.
        Notify("No celular use o Play (▶). Testar em janela separada é só no PC.", VxNotifyKind::Info);
        return;
#endif

        // Grava a cena como esta agora (mesmo sem salvar) num arquivo a parte.
        const std::string testScene = project.root + "/.vertex/teste_do_editor.vscene";
        std::error_code error;
        fs::create_directories(ToPath(testScene).parent_path(), error);

        // No Play, testa a cena como era antes do Play.
        bool prepared = false;

        if (IsPlaying())
        {
            std::ofstream file(ToPath(testScene), std::ios::binary);
            file << playSnapshot.scene;
            prepared = static_cast<bool>(file);
        }
        else
        {
            prepared = Vertex::SceneSerializer::SaveScene(scene, testScene);
        }

        if (!prepared)
        {
            std::cerr << "Erro: nao foi possivel preparar a cena de teste.\n";
            return;
        }

        const char* base = Vertex::FileSystem::BasePath();
#if defined(_WIN32)
        const std::string game = std::string(base ? base : "") + "Vertex_Engine.exe";
#else
        const std::string game = std::string(base ? base : "") + "Vertex_Engine";
#endif

        if (!fs::exists(ToPath(game), error))
        {
            std::cerr << "Erro: o jogo (" << game << ") nao foi encontrado ao lado do editor.\n";
            return;
        }

        if (gameProcess)
        {
            SDL_KillProcess(gameProcess, false);
            SDL_DestroyProcess(gameProcess);
            gameProcess = nullptr;
        }

        const char* arguments[] = { game.c_str(), "--scene", testScene.c_str(), nullptr };

        // O jogo herda a pasta atual (a do projeto): os caminhos
        // "Assets/..." da cena funcionam igual.
        gameProcess = SDL_CreateProcess(arguments, false);

        if (gameProcess)
        {
            std::cout << "Testando a cena no jogo (feche a janela do jogo para voltar).\n";
        }
        else
        {
            std::cerr << "Erro ao abrir o jogo: " << SDL_GetError() << "\n";
        }
    }

    void EditorApp::ImportDroppedFile(const std::string& path)
    {
        if (!project.IsOpen())
        {
            return;
        }

        // Arquivo arrastado do Explorer para a janela: copia para a pasta
        // aberta no painel Assets (ou para Assets/).
        const std::string folderRelative = assetFolder.empty() ? std::string("Assets") : assetFolder;
        const fs::path destinationFolder = ToPath(project.ToAbsolute(folderRelative));
        const fs::path source = ToPath(path);
        const fs::path destination = destinationFolder / source.filename();

        std::error_code error;

        if (fs::equivalent(source.parent_path(), destinationFolder, error))
        {
            return; // ja esta la
        }

        fs::create_directories(destinationFolder, error);

        if (fs::is_directory(source, error))
        {
            fs::copy(source, destination, fs::copy_options::recursive | fs::copy_options::overwrite_existing, error);
        }
        else
        {
            fs::copy_file(source, destination, fs::copy_options::overwrite_existing, error);
        }

        if (error)
        {
            std::cerr << "Erro ao importar " << path << ": " << error.message() << "\n";
            return;
        }

        std::cout << "Importado: " << project.ToRelative(FromPath(destination)) << "\n";
        RefreshAssets();
    }

    // =====================================================================
    // Desfazer / refazer
    // =====================================================================

    UndoStack::State EditorApp::CaptureState(const std::string& label) const
    {
        UndoStack::State state;
        state.scene = Vertex::SceneSerializer::SaveSceneToString(scene);
        state.selection = SelectionIndex();
        state.label = label;
        return state;
    }

    void EditorApp::RestoreState(const UndoStack::State& state)
    {
        if (!Vertex::SceneSerializer::LoadSceneFromString(scene, state.scene, assets, "desfazer"))
        {
            std::cerr << "Erro: nao foi possivel desfazer.\n";
            return;
        }

        SelectIndex(state.selection);
    }

    void EditorApp::RecordUndo(const std::string& label)
    {
        // No Play nada entra no desfazer: tudo volta sozinho no Stop.
        if (IsPlaying())
        {
            return;
        }

        undo.Push(CaptureState(label));
        MarkDirty();
    }

    void EditorApp::BeginEdit(const std::string& label)
    {
        if (IsPlaying())
        {
            return;
        }

        pendingEdit = CaptureState(label);
        editPending = true;
    }

    void EditorApp::CommitEdit()
    {
        if (!editPending)
        {
            return;
        }

        undo.Push(pendingEdit);
        editPending = false;
        MarkDirty();
    }

    void EditorApp::TrackLastItem(const std::string& label)
    {
        if (ImGui::IsItemActivated())
        {
            BeginEdit(label);
        }

        if (ImGui::IsItemDeactivatedAfterEdit())
        {
            CommitEdit();
        }
        else if (ImGui::IsItemDeactivated())
        {
            editPending = false; // clicou mas nao mudou nada
        }
    }

    void EditorApp::Undo()
    {
        if (IsPlaying())
        {
            std::cout << "Aviso: no Play nao ha desfazer; o Stop volta tudo.\n";
            return;
        }

        if (!undo.CanUndo())
        {
            return;
        }

        const std::string label = undo.GetUndoLabel();
        RestoreState(undo.Undo(CaptureState("")));
        MarkDirty();
        std::cout << "Desfeito: " << label << "\n";
    }

    void EditorApp::Redo()
    {
        if (IsPlaying())
        {
            return;
        }

        if (!undo.CanRedo())
        {
            return;
        }

        const std::string label = undo.GetRedoLabel();
        RestoreState(undo.Redo(CaptureState("")));
        MarkDirty();
        std::cout << "Refeito: " << label << "\n";
    }

    void EditorApp::MarkDirty()
    {
        if (IsPlaying())
        {
            return;
        }

        dirty = true;
    }

    // =====================================================================
    // Selecao e acoes
    // =====================================================================

    Vertex::GameObject* EditorApp::GetSelected()
    {
        if (selectedId == 0)
        {
            return nullptr;
        }

        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
        {
            Vertex::GameObject* object = scene.GetGameObject(i);

            if (object && object->GetId() == selectedId)
            {
                return object;
            }
        }

        return nullptr;
    }

    void EditorApp::Select(Vertex::GameObject* object)
    {
        selection.clear();
        selectedId = object ? object->GetId() : 0;
        cameraSelected = false;

        if (renamingId != 0 && renamingId != selectedId)
        {
            renamingId = 0;
        }
    }

    int EditorApp::SelectionIndex() const
    {
        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
        {
            const Vertex::GameObject* object = scene.GetGameObject(i);

            if (object && object->GetId() == selectedId)
            {
                return static_cast<int>(i);
            }
        }

        return -1;
    }

    void EditorApp::SelectIndex(int index)
    {
        Select(index >= 0 ? scene.GetGameObject(static_cast<size_t>(index)) : nullptr);
    }

    Vertex::Vector3 EditorApp::DefaultSpawnPoint()
    {
        // No meio da vista: onde o raio bate, ou no chao, ou a frente.
        Vertex::Vector3 point = editorCamera.GetPosition() + editorCamera.GetForward() * 6.0f;
        Vertex::Vector3 origin;
        Vertex::Vector3 direction;

        if (viewWidth > 0.0f && ScreenRay(viewX + viewWidth * 0.5f, viewY + viewHeight * 0.5f, origin, direction))
        {
            point = DropPoint(viewX + viewWidth * 0.5f, viewY + viewHeight * 0.5f);
        }

        return point;
    }

    Vertex::GameObject* EditorApp::CreatePrimitive(const char* kind, Vertex::GameObject* parent)
    {
        if (!project.IsOpen())
        {
            return nullptr;
        }

        const std::string type = kind;
        const char* name = "Vazio";

        if (type == "cube") name = "Cubo";
        else if (type == "sphere") name = "Esfera";
        else if (type == "plane") name = "Plano";
        else if (type == "cylinder") name = "Cilindro";
        else if (type == "terrain") name = "Terreno";
        else if (type == "water") name = "Água";
        else if (type == "car") name = "Carro";
        else if (type == "pointlight") name = "Luz";
        else if (type == "spotlight") name = "Spot";
        else if (type == "lightprobe") name = "Sonda de luz";
        else if (type.rfind("particles:", 0) == 0) name = "Particulas";

        RecordUndo(std::string("Criar ") + name);

        Vertex::GameObject& object = scene.CreateGameObject(name);

        if (type == "cube")
        {
            object.SetPrimitive(Vertex::MeshSource::Cube());
            object.FitBoxColliderToMesh();
        }
        else if (type == "sphere")
        {
            object.SetPrimitive(Vertex::MeshSource::Sphere());
            object.FitSphereColliderToMesh();
        }
        else if (type == "plane")
        {
            object.SetPrimitive(Vertex::MeshSource::Plane(10.0f));
            object.SetBoxCollider(Vertex::Vector3(5.0f, 0.05f, 5.0f), Vertex::Vector3(0.0f, -0.05f, 0.0f));
        }
        else if (type == "cylinder")
        {
            object.SetPrimitive(Vertex::MeshSource::Cylinder());
            object.SetCylinderCollider(1.0f, 1.0f);
        }
        else if (type == "car")
        {
            // Caixa do carro + cabine + 4 rodas (cilindros, sem colisor).
            object.SetPrimitive(Vertex::MeshSource::Cube());
            object.GetTransform().SetScale(Vertex::Vector3(0.9f, 0.35f, 2.0f));
            object.SetBoxCollider(Vertex::Vector3(1.0f, 1.0f, 1.0f));
            object.SetBodyType(Vertex::BodyType::Dynamic);
            object.GetBody().mass = 1200.0f;
            object.GetMaterial().SetBaseColor(Vertex::Vector3(0.85f, 0.15f, 0.12f));
            object.GetMaterial().SetMetallic(0.6f);
            object.GetMaterial().SetRoughness(0.35f);

            Vertex::VehicleSettings vehicle;
            const char* wheelNames[] = { "RodaFE", "RodaFD", "RodaTE", "RodaTD" };

            // Nomes unicos (dois carros na cena nao trocam as rodas).
            int number = 1;

            while (scene.FindGameObject((std::string(wheelNames[0]) + (number > 1 ? std::to_string(number) : "")).c_str()))
            {
                ++number;
            }

            const std::string suffix = number > 1 ? std::to_string(number) : "";

            for (const char* baseName : wheelNames)
            {
                const std::string wheelName = baseName + suffix;
                Vertex::GameObject& wheel = scene.CreateGameObject(wheelName.c_str());
                wheel.SetPrimitive(Vertex::MeshSource::Cylinder());
                wheel.GetTransform().SetScale(Vertex::Vector3(0.4f, 0.15f, 0.4f));
                wheel.GetMaterial().SetBaseColor(Vertex::Vector3(0.08f, 0.08f, 0.09f));
                wheel.GetMaterial().SetRoughness(0.9f);
                vehicle.wheelObjects.push_back(wheelName);
            }

            Vertex::GameObject& cabin = scene.CreateGameObject("Cabine");
            cabin.SetPrimitive(Vertex::MeshSource::Cube());
            cabin.SetParent(&object);
            cabin.GetTransform().SetPosition(Vertex::Vector3(0.0f, 1.8f, -0.15f));
            cabin.GetTransform().SetScale(Vertex::Vector3(0.85f, 0.8f, 0.45f));
            cabin.GetMaterial().SetBaseColor(Vertex::Vector3(0.6f, 0.8f, 1.0f));
            cabin.GetMaterial().GetSurface().alphaMode = Vertex::AlphaMode::Blend;
            cabin.GetMaterial().GetSurface().opacity = 0.55f;

            object.SetVehicle(vehicle);
            object.SetScript("Assets/Scripts/DirigirCarro.lua");
        }
        else if (type == "terrain")
        {
            // Terreno plano (um pouco acima de 0, para dar para cavar) e o
            // modo de pinceis ja ligado: e so desenhar.
            Vertex::Terrain& terrain = object.AddTerrain(129, 64.0f, 8.0f);
            terrain.Flatten(1.5f / 8.0f);
            object.RebuildTerrainMesh();
            terrainSculpt = true;
            terrainBrush = static_cast<int>(Vertex::Terrain::Brush::Raise);
            object.GetMaterial().SetBaseColor(Vertex::Vector3(0.42f, 0.55f, 0.32f));
            object.GetMaterial().SetRoughness(0.95f);
            object.GetMaterial().GetSurface().tilingU = 16.0f;
            object.GetMaterial().GetSurface().tilingV = 16.0f;
        }
        else if (type == "water")
        {
            object.AddWater(40.0f);
        }
        else if (type == "pointlight" || type == "spotlight")
        {
            Vertex::Light light;

            if (type == "spotlight")
            {
                light.type = Vertex::LightType::Spot;
                light.range = 12.0f;
                light.intensity = 12.0f;
                // Aponta para baixo e um pouco para a frente.
                object.GetTransform().rotation = Vertex::Vector3(Vertex::Radians(60.0f), 0.0f, 0.0f);
            }

            object.SetLight(light);
        }
        else if (type == "lightprobe")
        {
            object.SetLightProbe(Vertex::LightProbe());
        }
        else if (type.rfind("particles:", 0) == 0)
        {
            const std::string preset = type.substr(10);
            object.AddParticles(Vertex::ParticleEmitter::Preset(preset));
            object.SetName(("Particulas (" + preset + ")").c_str());

            // Chuva nasce no alto e cai.
            if (preset == "chuva")
            {
                object.GetTransform().position.y += 8.0f;
            }
        }

        if (parent)
        {
            object.SetParent(parent);
        }
        else
        {
            Vertex::Vector3 position = DefaultSpawnPoint();

            // Cubo e esfera ficam APOIADOS no ponto, nao enterrados; luzes um pouco acima.
            if (type == "cube" || type == "sphere" || type == "cylinder")
            {
                position.y += type == "cylinder" ? 1.0f : 0.5f;
            }
            else if (type == "terrain")
            {
                position = Vertex::Vector3(0.0f, 0.0f, 0.0f); // terreno: no centro do mundo
            }
            else if (type == "car")
            {
                position.y += 1.2f;
            }
            else if (type == "pointlight" || type == "spotlight" || type == "lightprobe")
            {
                position.y += type == "lightprobe" ? 1.5f : 2.5f;
            }
            else if (type == "particles:chuva")
            {
                position.y += 8.0f;
            }

            object.GetTransform().SetPosition(position);
        }

        Select(&object);
        return &object;
    }

    Vertex::GameObject* EditorApp::SpawnAsset(const std::string& relativePath, const Vertex::Vector3* position)
    {
        const std::string extension = Vertex::AssetCache::Extension(relativePath);
        Vertex::GameObject* root = nullptr;

        // Tela de UI: um objeto com o componente (ativo = a tela aparece no jogo).
        if (extension == ".vui")
        {
            RecordUndo("Adicionar tela " + FileStem(relativePath));
            Vertex::GameObject& screen = scene.CreateGameObject(("Tela: " + FileStem(relativePath)).c_str());
            screen.SetUIScreen(relativePath);
            Select(&screen);
            Notify("Tela \"" + FileStem(relativePath) + "\" na cena: aparece no Play (desligue o objeto para esconder).", VxNotifyKind::Success);
            return &screen;
        }

        if (Vertex::AssetCache::IsModelFile(relativePath))
        {
            RecordUndo("Adicionar " + FileStem(relativePath));
            root = assets.SpawnModel(scene, relativePath, FileStem(relativePath).c_str());
        }
        else if (extension == ".vprefab")
        {
            std::string text;

            if (ReadText(project.ToAbsolute(relativePath), text))
            {
                PreRegisterBehaviors(text);
                RecordUndo("Adicionar " + FileStem(relativePath));
                root = Vertex::SceneSerializer::InstantiatePrefabFromString(scene, text, assets, relativePath);

                if (root)
                {
                    LinkSpawnedPrefab(*root, relativePath, text);   // a copia fica ligada ao arquivo
                }
            }
        }

        if (!root)
        {
            std::cerr << "Erro: nao foi possivel adicionar " << relativePath << "\n";
            return nullptr;
        }

        root->GetTransform().SetPosition(position ? *position : DefaultSpawnPoint());
        Select(root);

        // Modelo novo: a Vertex olha e oferece perfis (Smart Setup).
        if (Vertex::AssetCache::IsModelFile(relativePath))
        {
            OfferSmartSetup(*root, true);
        }

        return root;
    }

    void EditorApp::DuplicateSelected()
    {
        Vertex::GameObject* selected = GetSelected();

        if (!selected)
        {
            return;
        }

        // Selecao multipla: duplica os de cima (os filhos vao junto).
        std::vector<Vertex::GameObject*> roots;

        for (Vertex::GameObject* object : SelectedObjects())
        {
            bool insideAnother = false;
            for (const Vertex::GameObject* parent = object->GetParent(); parent && !insideAnother; parent = parent->GetParent())
                insideAnother = IsSelected(parent->GetId());
            if (!insideAnother) roots.push_back(object);
        }

        RecordUndo(roots.size() > 1 ? "Duplicar " + std::to_string(roots.size()) + " objetos" : std::string("Duplicar ") + selected->GetName());
        std::vector<Vertex::GameObject*> copies;

        for (Vertex::GameObject* original : roots)
        {
            // A copia passa pelo mesmo caminho dos prefabs: leva filhos,
            // material, colisor, comportamentos e propriedades.
            const std::string text = Vertex::SceneSerializer::SavePrefabToString(scene, *original);
            Vertex::GameObject* copy = Vertex::SceneSerializer::InstantiatePrefabFromString(scene, text, assets, "duplicar");

            if (copy)
            {
                copy->SetParent(original->GetParent());

                // Copia de uma PARTE de uma copia de prefab: vira objeto acrescentado
                // (numero 0), senao teria o mesmo numero da parte original.
                if (copy->GetPrefabSource().empty() && Vertex::Prefabs::FindInstanceRoot(*copy))
                {
                    Vertex::Prefabs::Unlink(scene, *copy);
                }

                copies.push_back(copy);
            }
        }

        if (copies.empty())
        {
            return;
        }

        Select(copies.front());
        for (size_t i = 1; i < copies.size(); ++i) AddToSelection(copies[i]);
    }

    void EditorApp::DeleteSelected()
    {
        Vertex::GameObject* selected = GetSelected();

        if (!selected)
        {
            return;
        }

        const std::vector<Vertex::GameObject*> objects = SelectedObjects();
        RecordUndo(objects.size() > 1 ? "Apagar " + std::to_string(objects.size()) + " objetos" : std::string("Apagar ") + selected->GetName());

        // Apaga pelo id (apagar um pai ja apaga os filhos).
        std::vector<std::uint64_t> ids;
        for (Vertex::GameObject* object : objects) ids.push_back(object->GetId());

        for (std::uint64_t id : ids)
        {
            for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
            {
                Vertex::GameObject* object = scene.GetGameObject(i);

                if (object && object->GetId() == id)
                {
                    scene.DestroyGameObject(object);
                    break;
                }
            }
        }

        selection.clear();
        selectedId = 0;
    }

    bool EditorApp::Reparent(Vertex::GameObject& object, Vertex::GameObject* newParent)
    {
        if (object.GetParent() == newParent)
        {
            return false;
        }

        // Nao pode virar filho de si mesmo nem de um descendente.
        if (newParent && EditorPicking::IsDescendantOf(*newParent, object))
        {
            return false;
        }

        RecordUndo(std::string("Mover ") + object.GetName() + " na hierarquia");

        // Continua no mesmo lugar do mundo.
        const Vertex::Matrix4 world = object.GetWorldMatrix();
        object.SetParent(newParent);
        Vertex::TransformGizmo::ApplyWorldMatrix(object, world);

        return true;
    }

    void EditorApp::ApplyTexture(Vertex::GameObject& object, const std::string& relativePath)
    {
        Texture* texture = assets.LoadTexture(relativePath, true);

        if (!texture)
        {
            std::cerr << "Erro: nao foi possivel carregar a textura " << relativePath << "\n";
            return;
        }

        RecordUndo(std::string("Textura em ") + object.GetName());
        object.GetMaterial().SetTexture(texture);
        object.GetMaterial().SetTextureSource(relativePath);
    }

    // =====================================================================
    // Dialogos de arquivo
    // =====================================================================

    void SDLCALL EditorApp::OnDialogResult(void* userdata, const char* const* files, int)
    {
        // Pode ser chamado de outra thread: so guarda o resultado.
        DialogRequest* request = static_cast<DialogRequest*>(userdata);
        EditorApp* app = request->app;

        DialogResult result;
        result.kind = static_cast<DialogKind>(request->kind);
        result.failed = files == nullptr;
        result.path = (files && files[0]) ? files[0] : "";

        delete request;

        if (!result.failed && result.path.empty())
        {
            // Cancelado.
        }

        std::lock_guard<std::mutex> lock(app->dialogMutex);
        app->dialogResults.push_back(result);

        // Importar aceita varios arquivos de uma vez: um resultado por arquivo.
        if (result.kind == DialogKind::ImportAssets && files)
        {
            for (int i = 1; files[i]; ++i)
            {
                DialogResult more = result;
                more.path = files[i];
                app->dialogResults.push_back(more);
            }
        }
    }

    void EditorApp::ShowFileDialog(DialogKind kind)
    {
        if (dialogOpen)
        {
            return;
        }

        static const SDL_DialogFileFilter sceneFilter[] = { { "Cena da Vertex", "vscene" } };

        const std::string scenesFolder = project.IsOpen() ? project.root + "/Scenes" : std::string();
        DialogRequest* request = new DialogRequest{ this, static_cast<int>(kind) };

        dialogOpen = true;

        switch (kind)
        {
        case DialogKind::OpenScene:
            SDL_ShowOpenFileDialog(OnDialogResult, request, window, sceneFilter, 1, scenesFolder.c_str(), false);
            break;

        case DialogKind::SaveSceneAs:
        {
            const std::string suggestion = scenePath.empty() ? scenesFolder + "/nova.vscene" : scenePath;
            SDL_ShowSaveFileDialog(OnDialogResult, request, window, sceneFilter, 1, suggestion.c_str());
            break;
        }

        case DialogKind::OpenProject:
            SDL_ShowOpenFolderDialog(OnDialogResult, request, window, nullptr, false);
            break;

        case DialogKind::ChooseProjectParent:
            SDL_ShowOpenFolderDialog(OnDialogResult, request, window, newProjectParent, false);
            break;

        case DialogKind::ChooseExportFolder:
            SDL_ShowOpenFolderDialog(OnDialogResult, request, window, project.root.c_str(), false);
            break;

        case DialogKind::ImportAssets:
        {
            static const SDL_DialogFileFilter importFilter[] = {
                { "Modelos, texturas, sons, scripts e cenas", "obj;gltf;glb;png;jpg;jpeg;bmp;tga;wav;ogg;mp3;flac;lua;vscene;vprefab;vmat;ttf;otf" },
                { "Todos os arquivos", "*" }
            };
            SDL_ShowOpenFileDialog(OnDialogResult, request, window, importFilter, 2, nullptr, true);
            break;
        }
        }
    }

    void EditorApp::ProcessDialogResults()
    {
        std::vector<DialogResult> results;

        {
            std::lock_guard<std::mutex> lock(dialogMutex);
            results.swap(dialogResults);
        }

        for (const DialogResult& result : results)
        {
            dialogOpen = false;

            if (result.failed)
            {
                // Sem dialogo do sistema (ex.: Linux sem zenity/portal):
                // pede o caminho numa caixa de texto.
                std::cout << "Dialogo de arquivos do sistema indisponivel (" << SDL_GetError() << "); digite o caminho.\n";

                pathPopupKind = result.kind;

                switch (result.kind)
                {
                case DialogKind::OpenScene: CopyToBuffer(pathBuffer, sizeof(pathBuffer), "Scenes/"); break;
                case DialogKind::SaveSceneAs:
                    CopyToBuffer(pathBuffer, sizeof(pathBuffer), scenePath.empty() ? "Scenes/nova.vscene" : project.ToRelative(scenePath));
                    break;
                case DialogKind::OpenProject: CopyToBuffer(pathBuffer, sizeof(pathBuffer), newProjectParent); break;
                case DialogKind::ChooseProjectParent: CopyToBuffer(pathBuffer, sizeof(pathBuffer), newProjectParent); break;
                case DialogKind::ChooseExportFolder: CopyToBuffer(pathBuffer, sizeof(pathBuffer), exportFolder); break;
                case DialogKind::ImportAssets: CopyToBuffer(pathBuffer, sizeof(pathBuffer), ""); break;
                }

                openPathPopup = true;
                continue;
            }

            if (result.path.empty())
            {
                runPendingAfterSave = false; // cancelado
                continue;
            }

            HandleDialogResult(result.kind, result.path);
        }
    }

    void EditorApp::HandleDialogResult(DialogKind kind, const std::string& path)
    {
        if (path.empty())
        {
            return;
        }

        switch (kind)
        {
        case DialogKind::OpenScene:
            OpenScene(path);
            break;

        case DialogKind::SaveSceneAs:
            if (SaveSceneAs(path) && runPendingAfterSave && pendingAction)
            {
                std::function<void()> action = pendingAction;
                pendingAction = nullptr;
                action();
            }

            runPendingAfterSave = false;
            break;

        case DialogKind::OpenProject:
            RunAfterUnsavedCheck([this, path]()
            {
                if (OpenProject(path))
                {
                    hubVisible = false;
                }
            });
            break;

        case DialogKind::ChooseProjectParent:
            CopyToBuffer(newProjectParent, sizeof(newProjectParent), path);
            break;

        case DialogKind::ChooseExportFolder:
        {
            // Escolheu a pasta "mae": o jogo vai numa subpasta com o nome dele.
            std::string folder = path;
            std::error_code error;

            if (fs::exists(ToPath(folder), error) && !fs::is_empty(ToPath(folder), error) &&
                !fs::exists(ToPath(folder) / Vertex::GameManifest::FileName, error))
            {
                folder = FromPath(ToPath(folder) / Vertex::GameManifest::SafeFileName(project.game.name));
            }

            CopyToBuffer(exportFolder, sizeof(exportFolder), folder);
            break;
        }

        case DialogKind::ImportAssets:
            ImportDroppedFile(path);
            break;
        }
    }
}
