// Play / Pause / Stop dentro do editor, e a camera do jogo como objeto.
//
// Play:  guarda a cena inteira como texto (o mesmo JSON do .vscene),
//        recarrega a partir dele (comportamentos e fisica comecam do zero)
//        e passa a rodar scene.Update() todo frame, pela camera do jogo.
// Stop:  recarrega o texto guardado. Tudo o que aconteceu no jogo (e tudo
//        o que foi mexido no inspetor durante o Play) volta a ser como era.

#include "EditorApp.h"
#include "EditorTheme.h"

#include "EditorConsole.h"

#include "Scenes/SceneSerializer.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <iostream>

namespace VertexEditor
{
    const Vertex::Camera& EditorApp::ViewCamera() const
    {
        // No Play a cena e vista pela camera do JOGO; editando, pela do editor.
        return IsPlaying() ? scene.GetCamera() : editorCamera;
    }

    void EditorApp::StartPlay()
    {
        if (!project.IsOpen() || IsPlaying())
        {
            return;
        }

        StopTimelinePreview();   // o Play guarda a cena como ela e (sem a previa)

        if (InPrefabMode())
        {
            Notify("Volte à cena para testar (o prefab sozinho não roda).", VxNotifyKind::Warning);
            return;
        }

        editPending = false;

        // A pre-visualizacao do editor nao pode "vazar" para o jogo.
        StopAnimationPreview();

        playSnapshot = CaptureState("");
        dirtyBeforePlay = dirty;

        if (!audioTried)
        {
            audioTried = true;
            audioReady = audio.Initialize();

            if (!audioReady)
            {
                std::cout << "Aviso: sem saida de som; o Play roda em silencio.\n";
            }
        }

        // Recarrega: os comportamentos e a fisica comecam do zero, igual
        // ao jogo abrindo a cena.
        if (!Vertex::SceneSerializer::LoadSceneFromString(scene, playSnapshot.scene, assets, "play"))
        {
            std::cerr << "Erro: nao foi possivel iniciar o Play.\n";
            return;
        }

        const bool camera = cameraSelected;
        SelectIndex(playSnapshot.selection);

        if (camera)
        {
            SelectGameCamera();
        }

        gameInput.ReleaseAll();
        gameCameraController = Vertex::FreeCameraController();
        pendingPlayScene.clear();
        quitPlayRequested = false;

        // Scripts: Start em todos (igual ao jogo abrindo a cena). Um Play
        // novo e um jogo novo: o save atual e Game.data comecam vazios.
        scripts.ResetGameData();
        scripts.Start();

        if (flying)
        {
            flying = false;
            SDL_SetWindowRelativeMouseMode(window, false);
        }

        playState = PlayState::Playing;
        playTime = 0.0f;
        stepRequested = false;
        wantSceneFocus = true;

        std::cout << "Play: o jogo esta rodando no painel da cena (Ctrl+P para parar).\n";
    }

    void EditorApp::StopPlay()
    {
        if (!IsPlaying())
        {
            return;
        }

        if (audioReady)
        {
            audio.StopAllSounds();
        }

        SDL_SetWindowRelativeMouseMode(window, false);
        gameInput.ReleaseAll();

        scripts.Stop();
        pendingPlayScene.clear();
        quitPlayRequested = false;

        playState = PlayState::Editing;
        stepRequested = false;

        const bool camera = cameraSelected;
        RestoreState(playSnapshot);
        dirty = dirtyBeforePlay;

        if (camera)
        {
            SelectGameCamera();
        }
        playSnapshot = UndoStack::State();

        std::cout << "Stop: a cena voltou a ser como era antes do Play (" << playTime << " s de jogo).\n";
    }

    void EditorApp::TogglePause()
    {
        if (playState == PlayState::Playing)
        {
            playState = PlayState::Paused;
            SDL_SetWindowRelativeMouseMode(window, false);
            gameInput.ReleaseAll();
            std::cout << "Pausado (Ctrl+Alt+P avanca um frame).\n";
        }
        else if (playState == PlayState::Paused)
        {
            playState = PlayState::Playing;
            wantSceneFocus = true;
            std::cout << "Continuando.\n";
        }
    }

    void EditorApp::StepFrame()
    {
        if (playState == PlayState::Editing)
        {
            return;
        }

        playState = PlayState::Paused;
        stepRequested = true;
    }

    void EditorApp::StopAnimationPreview()
    {
        if (!previewAnimations)
        {
            return;
        }

        previewAnimations = false;

        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
        {
            Vertex::GameObject* object = scene.GetGameObject(i);

            if (object && object->HasAnimator())
            {
                object->GetAnimator().Reset();
            }

            if (object && object->HasParticles())
            {
                object->GetParticles().Reset();
            }
        }
    }

    void EditorApp::UpdatePlay(float deltaTime)
    {
        if (playState == PlayState::Editing)
        {
            // Editando: so mexe as animacoes se a pre-visualizacao estiver ligada.
            if (previewAnimations)
            {
                scene.UpdateAnimations(deltaTime);
                scene.UpdateParticles(deltaTime);
            }

            return;
        }

        // Game.Quit() no Play: para o Play.
        if (quitPlayRequested)
        {
            quitPlayRequested = false;
            StopPlay();
            return;
        }

        // Scene.Load(...) de um script: troca a cena so dentro do Play
        // (o Stop volta para a cena que estava aberta no editor).
        if (!pendingPlayScene.empty())
        {
            const std::string path = pendingPlayScene;
            pendingPlayScene.clear();

            scripts.Stop();

            if (Vertex::SceneSerializer::LoadScene(scene, project.ToAbsolute(path), assets))
            {
                selectedId = 0;
                std::cout << "Play: cena trocada para " << path << " (o Stop volta para a cena do editor)\n";
            }

            scripts.Start();
        }

        if (playState == PlayState::Paused && !stepRequested)
        {
            return;
        }

        // "Avancar um frame" usa um passo fixo de 1/60 s.
        const float step = stepRequested ? 1.0f / 60.0f : deltaTime;
        stepRequested = false;

        Vertex::Camera& camera = scene.GetCamera();

        if (viewWidth > 1.0f && viewHeight > 1.0f)
        {
            camera.SetAspectRatio(viewWidth / viewHeight);
        }

        // Sem scripts, o "jogador" e a camera livre (igual ao Vertex_Engine).
        // Com scripts, eles mandam. Teclado/mouse/controle so chegam com o
        // painel da cena em foco.
        if (playState == PlayState::Playing && sceneFocused && !scripts.HasRunningScripts())
        {
            gameCameraController.Update(camera, gameInput, window, step);
        }

        scripts.Update(step);
        scene.Update(step * scripts.GetTimeScale()); // Game.SetPaused / Time.SetScale
        playTime += step;

        if (audioReady)
        {
            audio.SetListener(camera.GetPosition(), camera.GetForward(), camera.GetUp());
            audio.Update();
        }
    }

    void EditorApp::RouteGameEvent(const SDL_Event& event)
    {
        switch (event.type)
        {
        // Ligar/desligar controle vale sempre.
        case SDL_EVENT_GAMEPAD_ADDED:
        case SDL_EVENT_GAMEPAD_REMOVED:
            gameInput.ProcessEvent(event);
            return;

        default:
            break;
        }

        // O resto so chega ao jogo no Play com o painel da cena em foco.
        if (playState != PlayState::Playing || !sceneFocused)
        {
            return;
        }

        switch (event.type)
        {
        case SDL_EVENT_KEY_DOWN:
            if (event.key.key == SDLK_ESCAPE)
            {
                return; // Esc solta o foco (tratado no painel)
            }
            gameInput.ProcessEvent(event);
            break;

        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            // Clique fora do painel (em outra janela) nao e do jogo.
            if (viewHovered)
            {
                gameInput.ProcessEvent(event);
            }
            break;

        case SDL_EVENT_KEY_UP:
        case SDL_EVENT_MOUSE_BUTTON_UP:
        case SDL_EVENT_MOUSE_MOTION:
        case SDL_EVENT_MOUSE_WHEEL:
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        case SDL_EVENT_GAMEPAD_BUTTON_UP:
        case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            gameInput.ProcessEvent(event);
            break;

        default:
            break;
        }
    }

    void EditorApp::DrawPlayControls()
    {
        // Botoes no meio da barra de menus, como na Unity.
        if (!project.IsOpen())
        {
            return;
        }

        const float width = 260.0f;
        const float center = ImGui::GetWindowWidth() * 0.5f;

        if (ImGui::GetCursorPosX() < center - width * 0.5f)
        {
            ImGui::SetCursorPosX(center - width * 0.5f);
        }

        const bool playing = IsPlaying();
        const bool paused = playState == PlayState::Paused;

        if (playing)
        {
            Theme::PushPrimary();
        }

        if (Theme::IconButton(playing ? Theme::Icon::Stop : Theme::Icon::Play, playing ? "Parar" : "Play", false,
                              playing ? IM_COL32(255, 255, 255, 255) : Theme::PlayGreen))
        {
            if (playing) StopPlay(); else StartPlay();
        }

        if (playing)
        {
            Theme::PopPrimary();
        }

        ImGui::SetItemTooltip("Ctrl+P");

        ImGui::BeginDisabled(!playing);

        if (Theme::IconButton(paused ? Theme::Icon::Play : Theme::Icon::Pause, paused ? "Continuar" : "Pausar", paused))
        {
            TogglePause();
        }

        ImGui::SetItemTooltip("Ctrl+Shift+P");

        if (Theme::IconButton(Theme::Icon::Step, "Frame"))
        {
            StepFrame();
        }

        ImGui::SetItemTooltip("Avança um frame (Ctrl+Alt+P)");
        ImGui::EndDisabled();

        if (playing)
        {
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Theme::AccentBright), paused ? "PAUSADO  %.1f s" : "JOGANDO  %.1f s", playTime);
        }
    }

    // =====================================================================
    // Camera do jogo como objeto
    // =====================================================================

    void EditorApp::SelectGameCamera()
    {
        selectedId = 0;
        renamingId = 0;
        cameraSelected = true;
    }

    Vertex::Matrix4 EditorApp::CameraMatrix(const Vertex::Camera& camera)
    {
        // Colunas: direita, cima, tras (a camera olha para -Z) e posicao.
        const Vertex::Vector3 right = camera.GetRight();
        const Vertex::Vector3 up = camera.GetUp();
        const Vertex::Vector3 back = camera.GetForward() * -1.0f;
        const Vertex::Vector3 position = camera.GetPosition();

        Vertex::Matrix4 world = Vertex::Matrix4::Identity();
        world.m[0] = right.x; world.m[1] = right.y; world.m[2] = right.z;
        world.m[4] = up.x;    world.m[5] = up.y;    world.m[6] = up.z;
        world.m[8] = back.x;  world.m[9] = back.y;  world.m[10] = back.z;
        world.m[12] = position.x; world.m[13] = position.y; world.m[14] = position.z;
        return world;
    }

    void EditorApp::ApplyCameraMatrix(Vertex::Camera& camera, const Vertex::Matrix4& world)
    {
        camera.SetPosition(Vertex::Vector3(world.m[12], world.m[13], world.m[14]));

        const Vertex::Vector3 forward = Vertex::Vector3(-world.m[8], -world.m[9], -world.m[10]).Normalized();

        if (forward.LengthSquared() < 1e-6f)
        {
            return;
        }

        // Inverso de Camera::GetForward (sem inclinacao lateral).
        const float pitch = std::asin(std::clamp(forward.y, -1.0f, 1.0f));
        const float yaw = std::atan2(forward.x, -forward.z);
        camera.SetRotation(Vertex::Vector3(pitch, yaw, 0.0f));
    }

    bool EditorApp::PickGameCamera(const Vertex::Vector3& origin, const Vertex::Vector3& direction, float& distance) const
    {
        // Esfera de 0,4 m em volta da "ponta" da piramide.
        const Vertex::Vector3 toCenter = scene.GetCamera().GetPosition() - origin;
        const float along = toCenter.Dot(direction);

        if (along <= 0.0f)
        {
            return false;
        }

        const float radius = 0.4f;
        const float distanceSquared = toCenter.LengthSquared() - along * along;

        if (distanceSquared > radius * radius)
        {
            return false;
        }

        distance = along - std::sqrt(radius * radius - distanceSquared);
        return true;
    }

    void EditorApp::DrawCameraInspector()
    {
        Vertex::Camera& camera = scene.GetCamera();

        ImGui::Text("Câmera do jogo");
        ImGui::TextDisabled("O Play e o jogo exportado mostram a cena por ela.");

        ImGui::PushItemWidth(-130.0f);

        Vertex::Vector3 position = camera.GetPosition();

        if (Theme::DragVec3("Posição##camera", &position.x, 0.05f))
        {
            camera.SetPosition(position);
        }

        TrackLastItem("Mover câmera do jogo");

        float angles[2] = { Vertex::Degrees(camera.GetRotation().x), Vertex::Degrees(camera.GetRotation().y) };

        if (ImGui::DragFloat2("Olhar (°)", angles, 0.5f))
        {
            camera.SetRotation(Vertex::Vector3(Vertex::Radians(angles[0]), Vertex::Radians(angles[1]), 0.0f));
        }

        ImGui::SetItemTooltip("Para cima/baixo e para os lados, em graus");
        TrackLastItem("Girar câmera do jogo");

        float fov = camera.GetFOV();

        if (ImGui::SliderFloat("Campo de visão", &fov, 20.0f, 110.0f, "%.0f°"))
        {
            camera.SetFOV(fov);
        }

        TrackLastItem("Campo de visão");

        float planes[2] = { camera.GetNearPlane(), camera.GetFarPlane() };

        if (ImGui::DragFloat2("Perto / longe", planes, 0.05f, 0.01f, 100000.0f, "%.2f"))
        {
            camera.SetNearPlane(std::max(planes[0], 0.01f));
            camera.SetFarPlane(std::max(planes[1], camera.GetNearPlane() + 0.1f));
        }

        TrackLastItem("Planos da câmera");

        ImGui::PopItemWidth();

        ImGui::BeginDisabled(IsPlaying());

        if (ImGui::Button("Usar a vista do editor"))
        {
            RecordUndo("Câmera do jogo = vista do editor");
            camera.SetPosition(editorCamera.GetPosition());
            camera.SetRotation(editorCamera.GetRotation());
        }

        ImGui::SameLine();

        if (ImGui::Button("Ver pela câmera do jogo"))
        {
            editorCamera.SetPosition(camera.GetPosition());
            editorCamera.SetRotation(camera.GetRotation());
        }

        ImGui::EndDisabled();

        ImGui::TextDisabled("Na cena: W mover, E girar (o canto mostra a prévia).");
    }
}
