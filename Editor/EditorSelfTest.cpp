// Autoteste do editor (Vertex_Editor <projeto> --selftest).
//
// Usa a interface DE VERDADE: os cliques e teclas sao eventos do SDL
// colocados na fila, exatamente como os do mouse e do teclado. Serve para
// conferir, sem ninguem na frente do PC, que clicar na cena seleciona,
// que Ctrl+D / Delete / Ctrl+Z / Ctrl+Y funcionam, que arrastar a seta do
// gizmo move o objeto e que salvar/abrir mantem tudo.
//
// Espera a cena inicial de um projeto novo (objetos "Chao" e "Cubo").

#include "EditorApp.h"
#include "Core/FileSystem.h"
#include "Renderer/SkyModel.h"
#include "Scripting/Reactions.h"
#include "EditorTheme.h"

#include "EditorConsole.h"
#include "Core/AssetPack.h"
#include "EditorPicking.h"
#include "EditorPaths.h"
#include "EditorHub.h"
#include "GameExporter.h"
#include "Scenes/SceneSerializer.h"
#include "Scenes/Prefabs.h"
#include "Core/Profiler.h"
#include "RHI/RHI.h"

#include <imgui.h>
#include <imgui_internal.h>
#include <cstring>

#include <chrono>
#include <cstdio>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace fs = std::filesystem;

namespace VertexEditor
{
    void EditorApp::SelfTestCheck(bool ok, const char* what)
    {
        ++selfTestChecks;

        if (ok)
        {
            std::cout << "[autoteste] ok    " << what << "\n";
        }
        else
        {
            ++selfTestFailures;
            std::cout << "[autoteste] FALHA " << what << "\n";
        }
    }

    void EditorApp::PushMouseMove(float x, float y)
    {
        SDL_Event event{};
        event.type = SDL_EVENT_MOUSE_MOTION;
        event.motion.windowID = SDL_GetWindowID(window);
        event.motion.x = x;
        event.motion.y = y;
        SDL_PushEvent(&event);
    }

    void EditorApp::PushMouseButton(bool down, float x, float y)
    {
        SDL_Event event{};
        event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        event.button.windowID = SDL_GetWindowID(window);
        event.button.button = SDL_BUTTON_LEFT;
        event.button.down = down;
        event.button.clicks = 1;
        event.button.x = x;
        event.button.y = y;
        SDL_PushEvent(&event);
    }

    void EditorApp::PushKey(SDL_Keycode key, SDL_Scancode scancode, SDL_Keymod mod, bool down)
    {
        SDL_Event event{};
        event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        event.key.windowID = SDL_GetWindowID(window);
        event.key.key = key;
        event.key.scancode = scancode;
        event.key.mod = mod;
        event.key.down = down;
        SDL_PushEvent(&event);
    }

    bool EditorApp::ProjectToView(const Vertex::Vector3& p, float& outX, float& outY) const
    {
        const Vertex::Matrix4 m = editorCamera.GetProjectionMatrix() * editorCamera.GetViewMatrix();

        const float x = m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12];
        const float y = m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13];
        const float w = m.m[3] * p.x + m.m[7] * p.y + m.m[11] * p.z + m.m[15];

        if (w <= 0.0001f)
        {
            return false;
        }

        outX = viewX + (x / w * 0.5f + 0.5f) * viewWidth;
        outY = viewY + (1.0f - (y / w * 0.5f + 0.5f)) * viewHeight;
        return true;
    }

    void EditorApp::SelfTestStep()
    {
        const int f = ++selfTestFrame;

        auto object = [this](size_t index) { return scene.GetGameObject(index); };
        const SDL_Keymod ctrl = SDL_KMOD_LCTRL;

        // Paineis que viram abas por cima do Viewport (preferencias de outra
        // rodada podem te-los deixado abertos): comeca sem eles.
        if (f == 1)
        {
            showUIEditor = showGraphEditor = showProfiler = false;
            panels.Focus("SceneView");
        }

        // ---- Preparacao: camera olhando para o Cubo ----
        if (f == 3)
        {
            if (!project.IsOpen() || !scene.FindGameObject("Cubo") || scene.GetGameObjectCount() != 2)
            {
                SelfTestCheck(false, "projeto aberto com a cena inicial (Chao + Cubo)");
                running = false;
                return;
            }

            editorCamera.SetPosition(Vertex::Vector3(0.0f, 1.6f, 4.5f));
            editorCamera.LookAt(scene.FindGameObject("Cubo")->GetWorldPosition());
            Select(nullptr);
        }

        // ---- Clique na cena seleciona o objeto ----
        if (f == 5)
        {
            ProjectToView(scene.FindGameObject("Cubo")->GetWorldPosition(), selfTestX, selfTestY);
            PushMouseMove(selfTestX, selfTestY);
        }

        if (f == 7) PushMouseButton(true, selfTestX, selfTestY);
        if (f == 8) PushMouseButton(false, selfTestX, selfTestY);

        if (f == 10)
        {
            SelfTestCheck(GetSelected() == scene.FindGameObject("Cubo"), "clique na cena seleciona o Cubo");
        }

        // ---- Ctrl+D duplica ----
        if (f == 11) PushKey(SDLK_D, SDL_SCANCODE_D, ctrl, true);
        if (f == 12) PushKey(SDLK_D, SDL_SCANCODE_D, SDL_KMOD_NONE, false);

        if (f == 14)
        {
            Vertex::GameObject* copy = GetSelected();
            SelfTestCheck(scene.GetGameObjectCount() == 3 && copy && copy != object(1) && std::string(copy->GetName()) == "Cubo",
                          "Ctrl+D duplica o selecionado (e seleciona a copia)");
        }

        // ---- Colocar dentro de outro (mesma acao do arrastar na hierarquia) ----
        if (f == 15 && scene.GetGameObjectCount() == 3)
        {
            Vertex::GameObject* copy = object(2);
            copy->GetTransform().SetPosition(Vertex::Vector3(2.0f, 0.5f, -1.0f));
            const Vertex::Vector3 before = copy->GetWorldPosition();

            const bool moved = Reparent(*copy, object(1));
            const float drift = (copy->GetWorldPosition() - before).Length();

            SelfTestCheck(moved && copy->GetParent() == object(1) && drift < 1e-4f,
                          "colocar um objeto dentro de outro mantem a posicao no mundo");
            SelfTestCheck(!Reparent(*object(1), copy), "nao deixa colocar o pai dentro do proprio filho");
        }

        // ---- Ctrl+Z / Ctrl+Y ----
        if (f == 16) PushKey(SDLK_Z, SDL_SCANCODE_Z, ctrl, true);
        if (f == 17) PushKey(SDLK_Z, SDL_SCANCODE_Z, SDL_KMOD_NONE, false);

        if (f == 19)
        {
            SelfTestCheck(scene.GetGameObjectCount() == 3 && object(2)->GetParent() == nullptr, "Ctrl+Z desfaz (volta a ficar sem pai)");
        }

        if (f == 20) PushKey(SDLK_Y, SDL_SCANCODE_Y, ctrl, true);
        if (f == 21) PushKey(SDLK_Y, SDL_SCANCODE_Y, SDL_KMOD_NONE, false);

        if (f == 23)
        {
            SelfTestCheck(scene.GetGameObjectCount() == 3 && object(2)->GetParent() == object(1), "Ctrl+Y refaz");
        }

        // ---- Delete apaga, Ctrl+Z traz de volta ----
        if (f == 24)
        {
            Select(object(2));
            PushKey(SDLK_DELETE, SDL_SCANCODE_DELETE, SDL_KMOD_NONE, true);
        }

        if (f == 25) PushKey(SDLK_DELETE, SDL_SCANCODE_DELETE, SDL_KMOD_NONE, false);

        if (f == 27)
        {
            SelfTestCheck(scene.GetGameObjectCount() == 2 && GetSelected() == nullptr, "Delete apaga o selecionado");
        }

        if (f == 28) PushKey(SDLK_Z, SDL_SCANCODE_Z, ctrl, true);
        if (f == 29) PushKey(SDLK_Z, SDL_SCANCODE_Z, SDL_KMOD_NONE, false);

        if (f == 31)
        {
            SelfTestCheck(scene.GetGameObjectCount() == 3 && GetSelected() == object(2), "Ctrl+Z traz o objeto apagado de volta (selecionado)");
        }

        // ---- Criar esfera e focar com F ----
        if (f == 32)
        {
            Vertex::GameObject* sphere = CreatePrimitive("sphere");
            SelfTestCheck(sphere && scene.GetGameObjectCount() == 4 && sphere->HasCollider(), "criar esfera (com colisor)");
            editorCamera.SetPosition(Vertex::Vector3(15.0f, 9.0f, 15.0f));
        }

        if (f == 33) PushKey(SDLK_F, SDL_SCANCODE_F, SDL_KMOD_NONE, true);
        if (f == 34) PushKey(SDLK_F, SDL_SCANCODE_F, SDL_KMOD_NONE, false);

        if (f == 60)
        {
            Vertex::GameObject* sphere = GetSelected();
            float distance = 1000.0f;
            Vertex::Vector3 boundsMin, boundsMax;

            if (sphere && EditorPicking::WorldBounds(scene, *sphere, boundsMin, boundsMax))
            {
                distance = (editorCamera.GetPosition() - (boundsMin + boundsMax) * 0.5f).Length();
            }

            SelfTestCheck(!focusAnimating && distance > 0.8f && distance < 4.0f, "F aproxima a camera do selecionado");
        }

        // ---- Arrastar a seta X do gizmo ----
        if (f == 61)
        {
            Vertex::GameObject* cube = object(1);
            Select(cube);
            gizmo.SetOperation(Vertex::TransformGizmo::Operation::Translate);
            gizmo.SetSpace(Vertex::TransformGizmo::Space::World);
            settings.snap = false;

            editorCamera.SetPosition(Vertex::Vector3(0.5f, 2.5f, 6.0f));
            editorCamera.LookAt(cube->GetWorldPosition());
            selfTestValue = cube->GetTransform().position.x;
        }

        if (f == 63)
        {
            const Vertex::Vector3 origin = object(1)->GetWorldPosition();
            float ox = 0.0f, oy = 0.0f, ax = 0.0f, ay = 0.0f;

            ProjectToView(origin, ox, oy);
            ProjectToView(origin + Vertex::Vector3(0.5f, 0.0f, 0.0f), ax, ay);

            const float length = std::sqrt((ax - ox) * (ax - ox) + (ay - oy) * (ay - oy));
            selfTestDirX = length > 0.0f ? (ax - ox) / length : 1.0f;
            selfTestDirY = length > 0.0f ? (ay - oy) / length : 0.0f;
            selfTestX = ox;
            selfTestY = oy;
            selfTestCandidate = 0;
        }

        // Procura um ponto em cima da seta (3 frames por tentativa).
        if (f >= 64 && f < 64 + 3 * 10)
        {
            const int phase = (f - 64) % 3;
            const float distance = 20.0f + 10.0f * static_cast<float>(selfTestCandidate);

            if (phase == 0)
            {
                PushMouseMove(selfTestX + selfTestDirX * distance, selfTestY + selfTestDirY * distance);
            }
            else if (phase == 2)
            {
                if (gizmo.IsOver())
                {
                    selfTestX += selfTestDirX * distance;
                    selfTestY += selfTestDirY * distance;
                    selfTestFrame = 99; // vai para o arrasto
                    return;
                }

                ++selfTestCandidate;
            }
        }

        if (f == 64 + 3 * 10)
        {
            SelfTestCheck(false, "achar a seta X do gizmo com o mouse");
            selfTestFrame = 109;
        }

        if (f == 100) PushMouseButton(true, selfTestX, selfTestY);
        if (f == 102) PushMouseMove(selfTestX + selfTestDirX * 40.0f, selfTestY + selfTestDirY * 40.0f);
        if (f == 104) PushMouseMove(selfTestX + selfTestDirX * 90.0f, selfTestY + selfTestDirY * 90.0f);
        if (f == 106) PushMouseButton(false, selfTestX + selfTestDirX * 90.0f, selfTestY + selfTestDirY * 90.0f);

        if (f == 108)
        {
            const float x = object(1)->GetTransform().position.x;
            SelfTestCheck(x > selfTestValue + 0.2f, "arrastar a seta X do gizmo move o objeto");
            SelfTestCheck(undo.GetUndoLabel() == "Mover Cubo", "o arrasto do gizmo entra no desfazer (\"Mover Cubo\")");
        }

        // ---- Salvar, cena nova, abrir de novo ----
        if (f == 110)
        {
            const size_t count = scene.GetGameObjectCount();
            const bool saved = SaveSceneAs("Scenes/autoteste.vscene");
            SelfTestCheck(saved && !dirty, "salvar como Scenes/autoteste.vscene");

            NewScene();
            SelfTestCheck(scene.GetGameObjectCount() == 0 && !dirty, "cena nova fica vazia");

            const bool opened = OpenScene("Scenes/autoteste.vscene");
            SelfTestCheck(opened && scene.GetGameObjectCount() == count && object(2)->GetParent() == object(1),
                          "abrir a cena salva traz todos os objetos e a hierarquia");
        }

        // ================= Fase 3: Play / Pause / Stop =================
        if (f == 112)
        {
            // Tira a copia filha e deixa o Cubo no alto (vai cair no Play).
            Select(object(2));
            DeleteSelected();

            Vertex::GameObject* cube = scene.FindGameObject("Cubo");
            RecordUndo("Subir o cubo");
            cube->GetTransform().SetPosition(Vertex::Vector3(0.0f, 4.0f, 0.0f));
            cube->GetMaterial().SetBaseColor(Vertex::Vector3(0.9f, 0.45f, 0.2f));

            selfTestCount = static_cast<int>(scene.GetGameObjectCount());
            selfTestDirty = dirty;
            editorCamera.SetPosition(Vertex::Vector3(0.0f, 3.0f, 9.0f));
            editorCamera.LookAt(Vertex::Vector3(0.0f, 1.0f, 0.0f));
        }

        if (f == 113) PushKey(SDLK_P, SDL_SCANCODE_P, ctrl, true);
        if (f == 114) PushKey(SDLK_P, SDL_SCANCODE_P, SDL_KMOD_NONE, false);

        if (f == 116)
        {
            SelfTestCheck(playState == PlayState::Playing, "Ctrl+P liga o Play");
            SelfTestCheck(sceneFocused, "o painel da cena ganha o foco ao dar Play");
        }

        if (f == 160)
        {
            const Vertex::GameObject* cube = scene.FindGameObject("Cubo");
            SelfTestCheck(cube && cube->GetWorldPosition().y < 3.5f, "no Play a fisica roda (o cubo caiu)");

            // Mexer durante o Play (como pelo inspetor): sera perdido no Stop.
            Vertex::GameObject* moved = scene.FindGameObject("Cubo");
            moved->GetMaterial().SetBaseColor(Vertex::Vector3(0.1f, 0.9f, 0.1f));

            Vertex::GameObject* falling = CreatePrimitive("cube");
            falling->SetBodyType(Vertex::BodyType::Dynamic);
            falling->GetTransform().SetPosition(Vertex::Vector3(3.0f, 30.0f, 0.0f));
            falling->SetName("CaixaNoAr");

            selfTestValue = scene.GetCamera().GetPosition().z;
        }

        // Teclado com o painel em foco: W anda com a camera do jogo.
        if (f == 162) PushKey(SDLK_W, SDL_SCANCODE_W, SDL_KMOD_NONE, true);
        if (f == 172) PushKey(SDLK_W, SDL_SCANCODE_W, SDL_KMOD_NONE, false);

        if (f == 174)
        {
            const float z = scene.GetCamera().GetPosition().z;
            SelfTestCheck(std::fabs(z - selfTestValue) > 0.2f, "com a cena em foco, W move a camera do jogo");

            ImGui::SetWindowFocus("Hierarquia###Hierarchy");
        }

        // Sem foco: o mesmo W nao chega ao jogo.
        if (f == 176)
        {
            selfTestValue = scene.GetCamera().GetPosition().z;
            PushKey(SDLK_W, SDL_SCANCODE_W, SDL_KMOD_NONE, true);
        }

        if (f == 186) PushKey(SDLK_W, SDL_SCANCODE_W, SDL_KMOD_NONE, false);

        if (f == 188)
        {
            const float z = scene.GetCamera().GetPosition().z;
            SelfTestCheck(!sceneFocused && std::fabs(z - selfTestValue) < 1e-4f, "sem foco na cena, o teclado nao chega ao jogo");
        }

        // Pausar congela; avancar um frame anda um pouco.
        if (f == 189) PushKey(SDLK_P, SDL_SCANCODE_P, static_cast<SDL_Keymod>(SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT), true);
        if (f == 190) PushKey(SDLK_P, SDL_SCANCODE_P, SDL_KMOD_NONE, false);

        if (f == 192)
        {
            SelfTestCheck(playState == PlayState::Paused, "Ctrl+Shift+P pausa");
            selfTestValue = scene.FindGameObject("CaixaNoAr")->GetWorldPosition().y;
        }

        if (f == 202)
        {
            const float y = scene.FindGameObject("CaixaNoAr")->GetWorldPosition().y;
            SelfTestCheck(std::fabs(y - selfTestValue) < 1e-5f, "pausado, nada se mexe");
            selfTestValue = y;
            selfTestPlayTime = playTime;
            PushKey(SDLK_P, SDL_SCANCODE_P, static_cast<SDL_Keymod>(SDL_KMOD_LCTRL | SDL_KMOD_LALT), true);
        }

        if (f == 203) PushKey(SDLK_P, SDL_SCANCODE_P, SDL_KMOD_NONE, false);

        if (f == 205)
        {
            const float y = scene.FindGameObject("CaixaNoAr")->GetWorldPosition().y;
            // A caixa pode estar caindo, quicando ou ja parada no chao (depende da
            // velocidade dos frames): o que importa e o jogo andar 1/60 s.
            (void)y;
            SelfTestCheck(std::fabs(playTime - selfTestPlayTime - 1.0f / 60.0f) < 1e-4f &&
                          playState == PlayState::Paused, "Ctrl+Alt+P avanca um frame (e continua pausado)");
        }

        // Stop: tudo volta.
        if (f == 206) PushKey(SDLK_P, SDL_SCANCODE_P, ctrl, true);
        if (f == 207) PushKey(SDLK_P, SDL_SCANCODE_P, SDL_KMOD_NONE, false);

        if (f == 209)
        {
            const Vertex::GameObject* cube = scene.FindGameObject("Cubo");
            const bool positionBack = cube && std::fabs(cube->GetWorldPosition().y - 4.0f) < 1e-4f;
            const bool colorBack = cube && std::fabs(cube->GetMaterial().GetBaseColor().y - 0.45f) < 1e-4f;

            SelfTestCheck(!IsPlaying(), "Ctrl+P de novo para o Play");
            SelfTestCheck(positionBack && colorBack && !scene.FindGameObject("CaixaNoAr") &&
                          static_cast<int>(scene.GetGameObjectCount()) == selfTestCount,
                          "Stop volta a cena exatamente como era (posicao, cor, objetos criados somem)");
            SelfTestCheck(dirty == selfTestDirty && undo.GetUndoLabel() == "Subir o cubo", "o Play nao mexe no desfazer nem no \"nao salvo\"");
        }

        // Camera do jogo como objeto: clique na piramide seleciona.
        if (f == 210)
        {
            Select(nullptr);
            Vertex::Camera& camera = scene.GetCamera();
            camera.SetPosition(Vertex::Vector3(0.0f, 2.0f, 4.0f));
            camera.LookAt(Vertex::Vector3(0.0f, 0.0f, 0.0f));
            editorCamera.SetPosition(Vertex::Vector3(4.0f, 3.0f, 8.0f));
            editorCamera.LookAt(camera.GetPosition());
        }

        if (f == 212)
        {
            ProjectToView(scene.GetCamera().GetPosition(), selfTestX, selfTestY);
            PushMouseMove(selfTestX, selfTestY);
        }

        if (f == 214) PushMouseButton(true, selfTestX, selfTestY);
        if (f == 215) PushMouseButton(false, selfTestX, selfTestY);

        if (f == 218)
        {
            SelfTestCheck(cameraSelected, "clicar na piramide seleciona a camera do jogo");
            SelfTestCheck(previewTarget.IsValid(), "camera selecionada mostra a previa no canto");
        }

        if (f == 219)
        {
            // Play usa a camera do jogo, nao a do editor.
            StartPlay();
        }

        if (f == 221)
        {
            const float distance = (ViewCamera().GetPosition() - Vertex::Vector3(0.0f, 2.0f, 4.0f)).Length();
            SelfTestCheck(distance < 1e-3f && (&ViewCamera() == &scene.GetCamera()), "o Play mostra a cena pela camera do jogo");
            StopPlay();
            SelfTestCheck(cameraSelected, "a camera continua selecionada depois do Stop");
        }

        // ================= Fase 4: scripts Lua =================
        const std::string scriptFile = project.ToAbsolute("Assets/Scripts/Sobe.lua");

        auto writeScript = [&scriptFile](const std::string& text, int secondsAhead)
        {
            std::filesystem::create_directories(std::filesystem::path(scriptFile).parent_path());
            {
                std::ofstream file(scriptFile, std::ios::binary);
                file << text;
            }
            std::error_code error;
            std::filesystem::last_write_time(scriptFile, std::filesystem::file_time_type::clock::now() + std::chrono::seconds(secondsAhead), error);
        };

        if (f == 223)
        {
            Select(nullptr);
            writeScript(
                "local Sobe = { props = { velocidade = 1.0, cor = Vec3(1, 0, 0) } }\n"
                "function Sobe:Update(dt)\n"
                "    self.object.position = self.object.position + Vec3(0, self.velocidade * dt, 0)\n"
                "    UI.Text('Sobe: ' .. string.format('%.1f', self.object.position.y), 20, 20, 24)\n"
                "end\n"
                "return Sobe\n", 0);

            Vertex::GameObject* cube = scene.FindGameObject("Cubo");
            cube->SetBodyType(Vertex::BodyType::Static); // sem gravidade puxando
            AssignScript(*cube, "Assets/Scripts/Sobe.lua");

            std::vector<Vertex::ScriptProperty> vars;
            std::string error;
            SelfTestCheck(scripts.GetScriptProperties("Assets/Scripts/Sobe.lua", vars, error) && vars.size() == 2 && vars[1].name == "velocidade",
                          "o inspetor le as variaveis do script (props)");

            cube->SetProperty("velocidade", 3.0f); // como se mudasse no inspetor
            selfTestValue = cube->GetWorldPosition().y;
        }

        if (f == 225) StartPlay();

        if (f == 227)
        {
            SelfTestCheck(scripts.HasRunningScripts(), "no Play o script do objeto roda");
        }

        if (f == 257)
        {
            const float y = scene.FindGameObject("Cubo")->GetWorldPosition().y;
            // 30 frames a 3 m/s: ~1,5 m (o tempo real do frame varia um pouco).
            SelfTestCheck(y > selfTestValue + 0.5f, "Update do script move o objeto, com o valor do inspetor (velocidade = 3)");

            // Salvar o .lua durante o Play: recarrega sem parar.
            writeScript(
                "local Sobe = { props = { velocidade = 1.0, cor = Vec3(1, 0, 0) } }\n"
                "function Sobe:Update(dt)\n"
                "    self.object.position = self.object.position + Vec3(self.velocidade * dt, 0, 0)\n"
                "end\n"
                "return Sobe\n", 5);
            selfTestValue = scene.FindGameObject("Cubo")->GetWorldPosition().x;
        }

        if (f == 300)
        {
            SelfTestCheck(scene.FindGameObject("Cubo")->GetWorldPosition().x > selfTestValue + 0.3f,
                          "salvar o script durante o Play recarrega na hora (agora anda em X)");

            selfTestCount = scripts.GetErrorCount();
            writeScript(
                "local Sobe = {}\n"
                "function Sobe:Update(dt)\n"
                "    local nada = nil\n"
                "    nada.x = 1\n"
                "end\n"
                "return Sobe\n", 10);
        }

        if (f == 340)
        {
            bool found = false;

            for (const EditorConsole::Entry& entry : EditorConsole::Get().GetEntries())
            {
                if (entry.level == EditorConsole::Level::Error && entry.text.find("Sobe.lua:4:") != std::string::npos)
                {
                    found = true;
                }
            }

            SelfTestCheck(found && scripts.GetErrorCount() > selfTestCount && IsPlaying(),
                          "erro no script aparece no console com a linha (Sobe.lua:4) e o editor continua");

            StopPlay();
            SelfTestCheck(std::fabs(scene.FindGameObject("Cubo")->GetWorldPosition().y - 4.0f) < 1e-3f,
                          "Stop desfaz o que o script fez");
        }

        // ================= Fase 5: exportar o jogo =================
        if (f == 342)
        {
            // Script volta a funcionar e salva a cena (a exportacao usa o disco).
            writeScript(
                "local Sobe = { props = { velocidade = 1.0 } }\n"
                "function Sobe:Update(dt)\n"
                "    UI.Text('Exportado!', 20, 20, 32)\n"
                "    Audio.Play('Assets/Sounds/coin.wav', 0.0)\n"
                "end\n"
                "return Sobe\n", 15);

            SaveSceneAs("Scenes/autoteste.vscene");
            project.startScene = "Scenes/autoteste.vscene";
            project.game.name = "Teste Exportado";
            project.game.width = 800;
            project.game.height = 600;

            const std::string folder = project.root + "/Build/TesteExportado";
            const bool ok = RunExport(folder, false);

            namespace fsys = std::filesystem;
            const fsys::path out(folder);
#if defined(_WIN32)
            const bool exe = fsys::exists(out / "Teste_Exportado.exe");
#else
            const bool exe = fsys::exists(out / "Teste_Exportado");
#endif
            SelfTestCheck(ok && exe && fsys::exists(out / "game.vgame"), "exportar gera o executavel com o nome do jogo e o game.vgame");
            SelfTestCheck(fsys::exists(out / "Scenes/autoteste.vscene") && fsys::exists(out / "Assets/Scripts/Sobe.lua") &&
                          fsys::exists(out / "Shaders/basic.frag"), "a exportacao leva cenas, scripts e shaders");
            SelfTestCheck(fsys::exists(out / "Assets/Sounds/coin.wav") && !fsys::exists(out / "Assets/Sounds/music.wav"),
                          "leva o som citado pelo script (da engine) e deixa de fora o que ninguem usa");
            SelfTestCheck(fsys::exists(out.parent_path() / "TesteExportado_instalador.iss"), "gera o script do instalador (Inno Setup)");

            const bool packed = RunExport(project.root + "/Build/TesteEmpacotado", true);
            std::vector<Vertex::AssetPack::Entry> entries;
            std::string error;
            const bool listed = Vertex::AssetPack::List(project.root + "/Build/TesteEmpacotado/Data.vpak", entries, error);
            bool hasScene = false;

            for (const auto& entry : entries)
            {
                hasScene = hasScene || entry.name == "Scenes/autoteste.vscene";
            }

            SelfTestCheck(packed && listed && hasScene && !fsys::exists(project.root + "/Build/TesteEmpacotado/Scenes"),
                          "com 'juntar num so', tudo vai para o Data.vpak");

            SelfTestCheck(!RunExport(project.root, false), "nao deixa exportar por cima da pasta do projeto");
        }

        // ================= Fase 6: luzes, animacao, colisores, personagem =================
        if (f == 344)
        {
            Vertex::GameObject* lamp = CreatePrimitive("pointlight");
            SelfTestCheck(lamp && lamp->HasLight() && lamp->GetLight().type == Vertex::LightType::Point, "cria luz pontual pelo menu");

            Vertex::GameObject* boneco = assets.SpawnModel(scene, "Assets/Models/boneco.glb", "Boneco");
            int skinnedParts = 0;

            for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
            {
                const Vertex::GameObject* part = scene.GetGameObject(i);

                if (part && part->GetParent() == boneco && part->GetMesh() && part->GetMesh()->IsSkinned() &&
                    part->FindAnimatorInParents() == &boneco->GetAnimator())
                {
                    ++skinnedParts;
                }
            }

            SelfTestCheck(boneco && boneco->HasAnimator() && skinnedParts == 2 && boneco->GetAnimator().defaultClip == "Idle",
                          "modelo com esqueleto ganha animador; as partes usam os ossos do pai");

            Vertex::GameObject& heroi = scene.CreateGameObject("Heroi");
            heroi.SetCapsuleCollider(0.3f, 0.5f);
            heroi.SetBodyType(Vertex::BodyType::Character);
            heroi.GetTransform().SetPosition(Vertex::Vector3(4.0f, 3.0f, 0.0f));

            if (boneco)
            {
                boneco->GetTransform().SetPosition(Vertex::Vector3(-3.0f, 0.0f, 0.0f));
                previewAnimations = true;
                boneco->GetAnimator().Reset();
                boneco->GetAnimator().Play("Walk", 0.0f);
            }
        }

        if (f == 360)
        {
            Vertex::GameObject* boneco = scene.FindGameObject("Boneco");
            const bool moving = boneco && boneco->GetAnimator().GetBoneMatrices().size() == 7 && boneco->GetAnimator().GetTime() > 0.0f;
            StopAnimationPreview();
            SelfTestCheck(moving && boneco->GetAnimator().GetBoneMatrices().empty(),
                          "pre-visualizar anima no editor; parar volta a pose de descanso");

            SaveSceneAs("Scenes/fase6.vscene");
            StartPlay();
        }

        if (f == 420)
        {
            Vertex::GameObject* boneco = scene.FindGameObject("Boneco");
            Vertex::GameObject* heroi = scene.FindGameObject("Heroi");

            SelfTestCheck(boneco && boneco->HasAnimator() && boneco->GetAnimator().GetCurrentName() == "Idle",
                          "no Play a animacao inicial toca sozinha (salva e lida da cena)");
            SelfTestCheck(heroi && heroi->GetBody().grounded && heroi->GetWorldPosition().y < 1.5f,
                          "personagem (Character + capsula) cai e para no chao");

            StopPlay();
            SelfTestCheck(scene.FindGameObject("Heroi") && std::fabs(scene.FindGameObject("Heroi")->GetWorldPosition().y - 3.0f) < 1e-3f,
                          "Stop devolve o personagem para onde estava");
        }

        // ================= Fase 6, parte 2: visual =================
        if (f == 422)
        {
            // Cena escura com ceu em gradiente, nevoa, neon, vidro, spot com sombra e fogo.
            NewScene();
            while (Vertex::RHI::Get().PopError() != 0) {} // zera erros antigos

            scene.GetSky().mode = Vertex::SkyMode::Gradient;
            scene.GetSky().topColor = Vertex::Vector3(0.05f, 0.15f, 0.9f);
            scene.GetSky().horizonColor = Vertex::Vector3(0.1f, 0.3f, 1.0f);
            scene.GetFog().enabled = true;
            scene.GetDirectionalLight().SetIntensity(0.2f);

            Vertex::GameObject* floor = CreatePrimitive("plane");
            floor->GetTransform().SetPosition(Vertex::Vector3(0.0f, 0.0f, 0.0f));

            Vertex::GameObject* neon = CreatePrimitive("cube");
            neon->GetTransform().SetPosition(Vertex::Vector3(0.0f, 1.0f, 0.0f));
            neon->GetMaterial().SetBaseColor(Vertex::Vector3(0.0f, 0.0f, 0.0f));
            neon->GetMaterial().GetSurface().emissionColor = Vertex::Vector3(1.0f, 0.2f, 0.1f);
            neon->GetMaterial().GetSurface().emissionStrength = 8.0f;

            Vertex::GameObject* glass = CreatePrimitive("cube");
            glass->GetTransform().SetPosition(Vertex::Vector3(2.5f, 1.0f, 0.0f));
            glass->GetMaterial().GetSurface().alphaMode = Vertex::AlphaMode::Blend;
            glass->GetMaterial().GetSurface().opacity = 0.3f;

            Vertex::GameObject* spot = CreatePrimitive("spotlight");
            Vertex::Light light = spot->GetLight();
            light.castShadows = true;
            spot->SetLight(light);

            Vertex::GameObject* lamp = CreatePrimitive("pointlight");
            light = lamp->GetLight();
            light.castShadows = true;
            lamp->SetLight(light);

            Vertex::GameObject* fire = CreatePrimitive("particles:fogo");
            fire->GetTransform().SetPosition(Vertex::Vector3(-2.5f, 0.2f, 0.0f));

            SelfTestCheck(fire->HasParticles() && fire->GetParticles().settings.rate > 0.0f && spot->GetLight().castShadows,
                          "cria efeito de particulas (fogo) e luzes com sombra pelo menu");

            previewAnimations = true; // particulas andam no editor
            Select(nullptr);
            editorCamera.SetPosition(Vertex::Vector3(0.0f, 1.2f, 9.0f));
            editorCamera.LookAt(Vertex::Vector3(0.0f, 1.2f, 0.0f));
        }

        if (f == 440)
        {
            unsigned int error = Vertex::RHI::Get().PopError();
            int errors = 0;

            while (error != 0 && errors < 16)
            {
                std::cout << "[autoteste] erro grafico 0x" << std::hex << error << std::dec << "\n";
                ++errors;
                error = Vertex::RHI::Get().PopError();
            }

            SelfTestCheck(errors == 0, "sombras de spot/lampada, ceu, transparencia, particulas e pos-processamento sem erro de OpenGL");
            SelfTestCheck(renderer.GetLastParticleCount() > 10, "as particulas do fogo aparecem (pre-visualizacao no editor)");

            // Le a imagem da cena: topo = ceu azul; centro = neon estourando (bloom).
            unsigned char top[4] = {};
            unsigned char middle[4] = {};
            Vertex::RHI::Device& gpu = Vertex::RHI::Get();
            gpu.ReadPixels(sceneTarget.GetFramebuffer(), 0, sceneTarget.GetWidth() / 2, sceneTarget.GetHeight() - 3, 1, 1,
                           Vertex::RHI::PixelLayout::RGBA, Vertex::RHI::PixelType::UByte, top);
            gpu.ReadPixels(sceneTarget.GetFramebuffer(), 0, sceneTarget.GetWidth() / 2, sceneTarget.GetHeight() / 2, 1, 1,
                           Vertex::RHI::PixelLayout::RGBA, Vertex::RHI::PixelType::UByte, middle);
            gpu.BindFramebuffer({});

            std::cout << "[autoteste] pixel do ceu " << int(top[0]) << "," << int(top[1]) << "," << int(top[2])
                      << "  pixel do neon " << int(middle[0]) << "," << int(middle[1]) << "," << int(middle[2]) << "\n";

            SelfTestCheck(top[2] > top[0] + 40 && top[2] > 80, "o ceu em gradiente aparece no alto da cena");
            SelfTestCheck(middle[0] > 200, "o neon (brilho proprio) aparece forte no centro");

            StopAnimationPreview();
            SelfTestCheck(scene.FindGameObject("Particulas (fogo)") && scene.FindGameObject("Particulas (fogo)")->GetParticles().GetCount() == 0,
                          "parar a pre-visualizacao apaga as particulas");
        }

        // ================= Fase 6, parte 3: terreno, carro, juntas =================
        if (f == 442)
        {
            NewScene();
            Vertex::GameObject* terrain = CreatePrimitive("terrain");
            terrain->GetTerrain().Flatten(0.2f);
            terrain->RebuildTerrainMesh();
            SelfTestCheck(terrain->HasTerrain() && terrain->HasMesh() && terrain->GetCollider().shape == Vertex::ColliderShape::Mesh,
                          "cria terreno pelo menu (com malha e colisor)");

            Select(terrain);
            terrainSculpt = true;
            terrainBrush = 0;
            brushRadius = 6.0f;
            brushStrength = 10.0f;
            editorCamera.SetPosition(Vertex::Vector3(0.0f, 25.0f, 12.0f));
            editorCamera.LookAt(Vertex::Vector3(0.0f, 0.0f, 0.0f));
            selfTestValue = terrain->GetTerrain().HeightAt(0.0f, 0.0f);
        }

        if (f == 444)
        {
            ProjectToView(Vertex::Vector3(0.0f, 1.2f, 0.0f), selfTestX, selfTestY);
            PushMouseMove(selfTestX, selfTestY);
        }

        if (f == 446) PushMouseButton(true, selfTestX, selfTestY);
        if (f == 476) PushMouseButton(false, selfTestX, selfTestY);

        if (f == 478)
        {
            Vertex::GameObject* terrain = scene.FindGameObject("Terreno");
            const float raised = terrain ? terrain->GetTerrain().HeightAt(0.0f, 0.0f) : 0.0f;
            std::cout << "[autoteste] pincel: altura no centro " << selfTestValue << " -> " << raised << "\n";
            SelfTestCheck(raised > selfTestValue + 0.5f && undo.CanUndo(), "o pincel de terreno sobe o chao arrastando o mouse (e entra no desfazer)");
            terrainSculpt = false;

            // Carro pelo menu, em cima do terreno.
            Vertex::GameObject* car = CreatePrimitive("car");
            car->GetTransform().SetPosition(Vertex::Vector3(8.0f, 4.0f, 8.0f));
            SelfTestCheck(car->HasVehicle() && car->GetVehicle().wheelObjects.size() == 4 && scene.FindGameObject("RodaTD"),
                          "cria carro pelo menu (veiculo + 4 rodas)");

            // Porta numa dobradica (como pelo inspetor).
            Vertex::GameObject* door = CreatePrimitive("cube");
            door->GetTransform().SetPosition(Vertex::Vector3(-8.0f, 4.0f, -8.0f));
            door->SetBodyType(Vertex::BodyType::Dynamic);
            Vertex::JointSettings hinge;
            hinge.anchor = Vertex::Vector3(-1.0f, 0.0f, 0.0f);
            door->SetJoint(hinge);
            door->SetName("PortaTeste");

            SaveSceneAs("Scenes/fase6_parte3.vscene");
            StartPlay();
        }

        if (f == 560)
        {
            Vertex::GameObject* car = scene.FindGameObject("Carro");
            Vertex::GameObject* wheel = scene.FindGameObject("RodaTE");
            (void)wheel;
            Vertex::GameObject* door = scene.FindGameObject("PortaTeste");
            float ground = 0.0f;
            const bool onGround = car && scene.FindGameObject("Terreno")->GetTerrainHeight(car->GetWorldPosition().x, car->GetWorldPosition().z, ground);

#ifdef VERTEX_USE_JOLT
            SelfTestCheck(onGround && car->GetWorldPosition().y < ground + 2.0f && wheel &&
                          wheel->GetWorldPosition().y < car->GetWorldPosition().y && (wheel->GetWorldPosition() - car->GetWorldPosition()).Length() < 3.0f,
                          "no Play o carro assenta no terreno e as rodas acompanham");
            SelfTestCheck(door && std::fabs((door->GetWorldPosition() - Vertex::Vector3(-9.0f, 4.0f, -8.0f)).Length() - 1.0f) < 0.15f,
                          "a porta fica presa na dobradica (nao cai)");
#else
            SelfTestCheck(onGround && car->GetWorldPosition().y < ground + 2.5f, "no Play o carro (fisica simples: so a caixa) para no terreno");
            SelfTestCheck(door != nullptr, "porta com junta carrega (juntas precisam da Jolt)");
#endif
            StopPlay();
        }

        // ---- Visual do editor: busca, olho, barra de status ----
        if (f == 562)
        {
            SelfTestCheck(Theme::Matches("Câmera do jogo", "CAMERA") && Theme::Matches("RodaFE", "roda") && !Theme::Matches("Caixa1", "roda"),
                          "a busca ignora maiusculas e acentos");
            std::snprintf(hierarchyFilter, sizeof(hierarchyFilter), "roda");
        }

        if (f == 565)
        {
            SelfTestCheck(hierarchyFound == 4, "buscar \"roda\" na hierarquia acha as 4 rodas");
            std::snprintf(hierarchyFilter, sizeof(hierarchyFilter), "carro");
            Select(nullptr);
        }

        if (f == 568) PushMouseMove(selfTestEyeX, selfTestEyeY);
        if (f == 570) PushMouseButton(true, selfTestEyeX, selfTestEyeY);
        if (f == 571) PushMouseButton(false, selfTestEyeX, selfTestEyeY);

        if (f == 574)
        {
            Vertex::GameObject* car = scene.FindGameObject("Carro");
            SelfTestCheck(selfTestEyeX > 0.0f && car && !car->IsActive() && undo.GetUndoLabel() == "Esconder objeto",
                          "clicar no olho esconde o objeto (e entra no desfazer)");
            Undo(); // o desfazer recria os objetos: buscar de novo
            car = scene.FindGameObject("Carro");
            SelfTestCheck(car && car->IsActive(), "desfazer mostra o objeto de novo");
            SelfTestCheck(sceneDrawCalls > 0 && sceneObjectsDrawn > 0, "a barra de status recebe os numeros da cena");
            hierarchyFilter[0] = '\0';
            showAssets = true;
            std::snprintf(assetFilter, sizeof(assetFilter), "PARTE3");
            ImGui::SetWindowFocus("###Assets");
        }

        if (f == 578)
        {
            SelfTestCheck(assetFound == 1, "a busca dos Assets acha a cena salva em outra pasta");
            assetFilter[0] = '\0';

            // Modelos de projeto (sem abrir o projeto criado).
            std::error_code fsError;
            const std::filesystem::path temp = std::filesystem::temp_directory_path() / "vertex_modelos_autoteste";
            std::filesystem::remove_all(temp, fsError);
            std::filesystem::create_directories(temp, fsError);

            EditorProject platform;
            EditorProject car;
            std::string error;
            const bool platformOk = EditorProject::Create(temp.string(), "Plataforma", platform, error) && ApplyProjectTemplate(platform, 1, error);
            const bool carOk = EditorProject::Create(temp.string(), "Carro", car, error) && ApplyProjectTemplate(car, 2, error);

            SelfTestCheck(platformOk && platform.startScene == "Assets/Scenes/menu.vscene" &&
                          std::filesystem::exists(std::filesystem::path(platform.root) / "Assets/Scenes/plataforma.vscene") &&
                          std::filesystem::exists(std::filesystem::path(platform.root) / "Assets/Sounds/coin.wav"),
                          "modelo Plataforma: menu, fase e os sons que os scripts usam");
            SelfTestCheck(carOk && car.startScene == "Assets/Scenes/mundo.vscene" &&
                          std::filesystem::exists(std::filesystem::path(car.root) / "Assets/Textures/grama.png"),
                          "modelo Carro: cena do mundo e a textura do terreno");
            std::filesystem::remove_all(temp, fsError);
        }

        // ---- Editor de cenario: modo terreno, atalhos, pintura, buraco, barra ----
        if (f == 582)
        {
            NewScene();
            Vertex::GameObject* terrain = CreatePrimitive("terrain");
            const Vertex::Terrain& t = terrain->GetTerrain();
            SelfTestCheck(TerrainModeActive() && terrainBrush == static_cast<int>(Vertex::Terrain::Brush::Raise) &&
                          std::fabs(t.HeightAt(10.0f, -7.0f) - t.HeightAt(-20.0f, 15.0f)) < 1e-5f,
                          "criar terreno: vem plano e ja no modo de pinceis");
            editorCamera.SetPosition(Vertex::Vector3(0.0f, 30.0f, 14.0f));
            editorCamera.LookAt(Vertex::Vector3(0.0f, 0.0f, 0.0f));
            brushRadius = 5.0f;
            selfTestValue = brushRadius;
        }

        if (f == 584) PushKey(SDLK_RIGHTBRACKET, SDL_SCANCODE_RIGHTBRACKET, SDL_KMOD_NONE, true);
        if (f == 585) PushKey(SDLK_RIGHTBRACKET, SDL_SCANCODE_RIGHTBRACKET, SDL_KMOD_NONE, false);
        if (f == 587) PushKey(SDLK_0, SDL_SCANCODE_0, SDL_KMOD_NONE, true);
        if (f == 588) PushKey(SDLK_0, SDL_SCANCODE_0, SDL_KMOD_NONE, false);

        if (f == 590)
        {
            SelfTestCheck(brushRadius > selfTestValue + 0.3f, "] aumenta o pincel");
            SelfTestCheck(terrainBrush == static_cast<int>(Vertex::Terrain::Brush::Paint), "a tecla 0 escolhe Pintar");
            Vertex::GameObject* terrain = scene.FindGameObject("Terreno");
            terrain->GetTerrain().AddLayer("", 8.0f);
            terrain->GetTerrain().AddLayer("", 8.0f);
            paintLayer = 1;
            brushStrength = 30.0f;
            brushRadius = 6.0f;
            float y = 0.0f;
            terrain->GetTerrainHeight(0.0f, 0.0f, y);
            ProjectToView(Vertex::Vector3(0.0f, y, 0.0f), selfTestX, selfTestY);
            PushMouseMove(selfTestX, selfTestY);
        }

        if (f == 592) PushMouseButton(true, selfTestX, selfTestY);
        if (f == 612) PushMouseButton(false, selfTestX, selfTestY);

        if (f == 614)
        {
            const Vertex::GameObject* terrain = scene.FindGameObject("Terreno");
            SelfTestCheck(terrain && terrain->GetTerrain().DominantLayer(0.0f, 0.0f) == 1 && terrain->GetTerrain().DominantLayer(25.0f, 25.0f) == 0 &&
                          undo.GetUndoLabel() == "Terreno: Pintar", "pintar arrastando o mouse muda a camada (e entra no desfazer)");
            SelfTestCheck(brushHover && std::fabs(brushPoint.x) < 1.0f && std::fabs(brushPoint.z) < 1.0f,
                          "o contorno do pincel fica no ponto do chao embaixo do mouse");
        }

        if (f == 615) PushKey(SDLK_Z, SDL_SCANCODE_Z, ctrl, true);
        if (f == 616) PushKey(SDLK_Z, SDL_SCANCODE_Z, SDL_KMOD_NONE, false);

        if (f == 618)
        {
            const Vertex::GameObject* terrain = scene.FindGameObject("Terreno");
            SelfTestCheck(terrain && terrain->GetTerrain().layers.size() == 2u && terrain->GetTerrain().DominantLayer(0.0f, 0.0f) == 0,
                          "Ctrl+Z desfaz a pincelada de pintura");
            selfTestValue = terrain ? static_cast<float>(terrain->GetMesh() ? terrain->GetMesh()->GetIndexCount() : 0) : 0.0f;
        }

        if (f == 619) PushKey(SDLK_9, SDL_SCANCODE_9, SDL_KMOD_NONE, true);
        if (f == 620) PushKey(SDLK_9, SDL_SCANCODE_9, SDL_KMOD_NONE, false);
        if (f == 622) PushMouseButton(true, selfTestX, selfTestY);
        if (f == 626) PushMouseButton(false, selfTestX, selfTestY);

        if (f == 628)
        {
            const Vertex::GameObject* terrain = scene.FindGameObject("Terreno");
            const float indices = terrain && terrain->GetMesh() ? static_cast<float>(terrain->GetMesh()->GetIndexCount()) : 0.0f;
            SelfTestCheck(terrainBrush == static_cast<int>(Vertex::Terrain::Brush::Hole) && terrain && terrain->GetTerrain().IsHole(0.3f, 0.3f) &&
                          indices < selfTestValue, "a tecla 9 escolhe Buraco e o clique abre um buraco (menos triangulos)");

            // Clique no primeiro botao da barra de ferramentas (Subir).
            const ScreenRect bar = TerrainToolbarRect();
            selfTestX = bar.x0 + 22.0f;
            selfTestY = bar.y0 + 22.0f;
            PushMouseMove(selfTestX, selfTestY);
        }

        if (f == 630) PushMouseButton(true, selfTestX, selfTestY);
        if (f == 631) PushMouseButton(false, selfTestX, selfTestY);

        if (f == 633)
        {
            const Vertex::GameObject* terrain = scene.FindGameObject("Terreno");
            SelfTestCheck(terrainBrush == static_cast<int>(Vertex::Terrain::Brush::Raise) && terrain && undo.GetUndoLabel() == "Terreno: Buraco",
                          "clicar no icone da barra troca o pincel (sem pintar o chao embaixo)");
        }

        if (f == 635) PushKey(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, SDL_KMOD_NONE, true);
        if (f == 636) PushKey(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, SDL_KMOD_NONE, false);

        if (f == 638)
        {
            SelfTestCheck(!terrainSculpt && GetSelected() && GetSelected()->HasTerrain(), "Esc sai do modo terreno (o terreno continua selecionado)");
        }

        // ---- Folhagem (tecla -, pincel, desfazer) e agua ----
        if (f == 640)
        {
            Vertex::GameObject* terrain = scene.FindGameObject("Terreno");
            SetTerrainMode(true);
            terrain->GetTerrain().AddFoliageType(Vertex::Terrain::FoliageShape::Grass);
            foliageType = 0;
            brushRadius = 4.0f;
            brushStrength = 20.0f;
            float y = 0.0f;
            terrain->GetTerrainHeight(12.0f, 6.0f, y);
            ProjectToView(Vertex::Vector3(12.0f, y, 6.0f), selfTestX, selfTestY);
            PushMouseMove(selfTestX, selfTestY);
        }

        if (f == 641) PushKey(SDLK_MINUS, SDL_SCANCODE_MINUS, SDL_KMOD_NONE, true);
        if (f == 642) PushKey(SDLK_MINUS, SDL_SCANCODE_MINUS, SDL_KMOD_NONE, false);
        if (f == 644) PushMouseButton(true, selfTestX, selfTestY);
        if (f == 660) PushMouseButton(false, selfTestX, selfTestY);

        if (f == 662)
        {
            const Vertex::GameObject* terrain = scene.FindGameObject("Terreno");
            const size_t planted = terrain ? terrain->GetTerrain().FoliageCount(0) : 0;
            bool near = planted > 0;
            if (terrain) for (const auto& plant : terrain->GetTerrain().foliage) near = near && std::fabs(plant.x - 12.0f) < 5.0f && std::fabs(plant.z - 6.0f) < 5.0f;
            SelfTestCheck(terrainBrush == static_cast<int>(Vertex::Terrain::Brush::Foliage) && near && undo.GetUndoLabel() == "Folhagem: plantar",
                          "a tecla - escolhe Folhagem e arrastar planta grama embaixo do mouse");
            SelfTestCheck(renderer.GetLastFoliageCount() > 0, "a grama plantada aparece na cena (desenho em lote)");
            selfTestValue = static_cast<float>(planted);
        }

        if (f == 663) PushKey(SDLK_Z, SDL_SCANCODE_Z, ctrl, true);
        if (f == 664) PushKey(SDLK_Z, SDL_SCANCODE_Z, SDL_KMOD_NONE, false);

        if (f == 666)
        {
            Vertex::GameObject* terrain = scene.FindGameObject("Terreno");
            SelfTestCheck(terrain && terrain->GetTerrain().foliage.empty() && terrain->GetTerrain().foliageTypes.size() == 1u,
                          "Ctrl+Z tira a grama plantada");
            Vertex::GameObject* water = CreateWaterFor(terrain, 1.0f);
            float level = 0.0f;
            SelfTestCheck(water && GetSelected() == water && water->HasWater() && water->GetWaterHeight(10.0f, 10.0f, level) &&
                          std::fabs(level - (terrain->GetWorldPosition().y + 1.0f)) < 1e-4f && std::fabs(water->GetWater().size - terrain->GetTerrain().size) < 1e-3f,
                          "Encher com água cria um lago do tamanho do terreno na altura escolhida");
        }

        if (f == 670)
        {
            const Vertex::GameObject* water = scene.FindGameObject("Água");
            SelfTestCheck(water && water->HasGPUMesh() && !terrainSculpt, "a água vai para a GPU e o modo terreno fecha");
        }

        // ---- Vertex Editor: comandos, modo arame, selecao multipla, travar, ferramentas, arranjos, avisos ----
        if (f == 672)
        {
            NewScene();
            Vertex::GameObject* a = CreatePrimitive("cube");
            a->SetName("CuboA");
            a->GetTransform().SetPosition(Vertex::Vector3(-1.5f, 0.5f, 0.0f));
            Vertex::GameObject* b = CreatePrimitive("cube");
            b->SetName("CuboB");
            b->GetTransform().SetPosition(Vertex::Vector3(1.5f, 0.5f, 0.0f));
            editorCamera.SetPosition(Vertex::Vector3(0.0f, 2.5f, 8.0f));
            editorCamera.LookAt(Vertex::Vector3(0.0f, 0.5f, 0.0f));
            Select(a);
            SelfTestCheck(commands.Find("file.save") && commands.Find("tools.terrain") && commands.Find("terrain.brush.0") && commands.Conflicts().empty(),
                          "comandos do editor e das ferramentas registrados, sem atalhos repetidos");
        }

        if (f == 673) PushKey(SDLK_2, SDL_SCANCODE_2, SDL_KMOD_LALT, true);
        if (f == 674) PushKey(SDLK_2, SDL_SCANCODE_2, SDL_KMOD_NONE, false);

        if (f == 676)
        {
            SelfTestCheck(renderer.GetWireframe() && settings.wireframe, "Alt+2 liga o modo arame no viewport");
            commands.Execute("view.shaded");
            SelfTestCheck(!renderer.GetWireframe(), "comando Sombreado volta ao normal");

            // Ctrl+clique no CuboB junta na selecao.
            ProjectToView(Vertex::Vector3(1.5f, 0.5f, 0.0f), selfTestX, selfTestY);
            PushMouseMove(selfTestX, selfTestY);
        }

        if (f == 677) PushKey(SDLK_LCTRL, SDL_SCANCODE_LCTRL, SDL_KMOD_LCTRL, true);
        if (f == 678) PushMouseButton(true, selfTestX, selfTestY);
        if (f == 679) PushMouseButton(false, selfTestX, selfTestY);
        if (f == 680) PushKey(SDLK_LCTRL, SDL_SCANCODE_LCTRL, SDL_KMOD_NONE, false);

        if (f == 682)
        {
            const std::vector<Vertex::GameObject*> chosen = SelectedObjects();
            SelfTestCheck(chosen.size() == 2u && GetSelected() && std::string(GetSelected()->GetName()) == "CuboB",
                          "Ctrl+clique na cena junta o segundo objeto na selecao");
        }

        if (f == 683) PushKey(SDLK_DELETE, SDL_SCANCODE_DELETE, SDL_KMOD_NONE, true);
        if (f == 684) PushKey(SDLK_DELETE, SDL_SCANCODE_DELETE, SDL_KMOD_NONE, false);

        if (f == 686)
        {
            SelfTestCheck(!scene.FindGameObject("CuboA") && !scene.FindGameObject("CuboB") && SelectedObjects().empty(),
                          "Delete apaga todos os selecionados");
        }

        if (f == 687) PushKey(SDLK_Z, SDL_SCANCODE_Z, ctrl, true);
        if (f == 688) PushKey(SDLK_Z, SDL_SCANCODE_Z, SDL_KMOD_NONE, false);

        if (f == 690)
        {
            Vertex::GameObject* b = scene.FindGameObject("CuboB");
            SelfTestCheck(scene.FindGameObject("CuboA") && b, "Ctrl+Z traz os dois de volta");

            // Travado: clicar nele na cena nao seleciona.
            if (b) b->SetLocked(true);
            Select(nullptr);
            ProjectToView(Vertex::Vector3(1.5f, 0.5f, 0.0f), selfTestX, selfTestY);
            PushMouseMove(selfTestX, selfTestY);
        }

        if (f == 691) PushMouseButton(true, selfTestX, selfTestY);
        if (f == 692) PushMouseButton(false, selfTestX, selfTestY);

        if (f == 694)
        {
            SelfTestCheck(GetSelected() == nullptr, "objeto travado não é selecionado clicando na cena");
            Vertex::GameObject* b = scene.FindGameObject("CuboB");
            if (b) b->SetLocked(false);
            CreatePrimitive("terrain");   // liga o modo terreno (ferramenta Terreno)
        }

        if (f == 696)
        {
            SelfTestCheck(tools.IsActive("terrain") && terrainPanelOpen, "criar terreno ativa a ferramenta Editor de Terreno (com o painel dela)");
        }

        if (f == 697) PushKey(SDLK_3, SDL_SCANCODE_3, SDL_KMOD_LSHIFT, true);
        if (f == 698) PushKey(SDLK_3, SDL_SCANCODE_3, SDL_KMOD_NONE, false);

        if (f == 700)
        {
            SelfTestCheck(tools.IsActive("foliage") && foliagePanelOpen && !terrainPanelOpen &&
                          terrainBrush == static_cast<int>(Vertex::Terrain::Brush::Foliage), "Shift+3 troca para o Editor de Folhagem");
        }

        if (f == 701) PushKey(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, SDL_KMOD_NONE, true);
        if (f == 702) PushKey(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, SDL_KMOD_NONE, false);

        if (f == 704)
        {
            SelfTestCheck(!tools.Active() && !terrainSculpt && !foliagePanelOpen, "Esc desliga a ferramenta (o comando dela)");

            // Arranjo com nome: salvar, listar, aplicar e apagar.
            const std::string name = "autoteste arranjo";
            const bool saved = dockspace.SaveNamed(layouts, name);
            const std::vector<std::string> listed = layouts.List();
            const bool loaded = dockspace.LoadNamed(layouts, name);
            SelfTestCheck(saved && std::find(listed.begin(), listed.end(), name) != listed.end() && loaded,
                          "salvar e aplicar um arranjo de painéis com nome");
            layouts.Remove(name);

            // Fechar e reabrir um painel pelo host (menu Janela).
            panels.SetOpen("Console", false);
        }

        if (f == 706)
        {
            SelfTestCheck(!showConsole, "fechar o Console pelo menu Janela");
            panels.Focus("Console");
            SaveSceneAs(project.ToAbsolute("Scenes/autoteste_editor.vscene"));
            VertexNotification::Queue().Clear();
            commands.Execute("file.save");
        }

        if (f == 708)
        {
            bool notified = false;
            for (const VxNotification& item : VertexNotification::Queue().Items()) notified = notified || item.text.find("salva") != std::string::npos;
            SelfTestCheck(showConsole && notified, "reabrir o Console e o aviso \"Cena salva\" aparece");

            // Tema: trocar a paleta muda as cores do editor; volta ao padrao.
            settings.theme = "Vertex Claro";
            ApplyTheme();
            const bool light = Theme::Palette().light;
            settings.theme = VxPalette::Default().name;
            ApplyTheme();
            SelfTestCheck(light && !Theme::Palette().light && Theme::Palette().accent.ToHex() == "#00B8FF", "trocar o tema e voltar à paleta da Vertex");
        }

        // ---- Editor de Material ----
        if (f == 710)
        {
            NewScene();
            Vertex::GameObject* box = CreatePrimitive("cube");
            box->SetName("CaixaMaterial");
            Vertex::GameObject* other = CreatePrimitive("sphere");
            other->SetName("BolaPropria");
            other->GetTransform().SetPosition(Vertex::Vector3(2.0f, 0.5f, 0.0f));
            std::string created;
            const bool made = CreateMaterialAsset("Assets/Materials", &created);
            selfTestText = created;
            const bool opened = made && OpenMaterialNow(created);
            SelfTestCheck(made && opened && showMaterialEditor && materialDoc.IsOpen() && materialDoc.Path() == created &&
                          fs::exists(ToPath(project.ToAbsolute(created))) && !materialDoc.IsDirty(materialObject->GetMaterial()),
                          "Material novo cria o .vmat e abre no Editor de Material");
            SelfTestCheck(ApplyMaterialAsset(*box, created) && box->GetMaterial().GetAssetSource() == created && CountMaterialUsers(scene, created) == 1,
                          "aplicar o .vmat liga o objeto ao arquivo");
        }

        if (f == 712)
        {
            // Mexer no material (como um campo do painel faz) muda o objeto ligado ao vivo.
            Vertex::Material& working = materialObject->GetMaterial();
            materialDoc.BeginEdit(working, "Cor");
            working.SetBaseColor(Vertex::Vector3(0.9f, 0.1f, 0.1f));
            materialCommitPending = true;
            panels.Focus("MaterialEditor");
        }

        if (f == 715)
        {
            const Vertex::GameObject* box = scene.FindGameObject("CaixaMaterial");
            const Vertex::GameObject* ball = scene.FindGameObject("BolaPropria");
            const VertexPanel* panel = panels.Find("MaterialEditor");
            SelfTestCheck(box && box->GetMaterial().GetBaseColor() == Vertex::Vector3(0.9f, 0.1f, 0.1f) && ball &&
                          !(ball->GetMaterial().GetBaseColor() == Vertex::Vector3(0.9f, 0.1f, 0.1f)),
                          "a cor nova aparece na hora no objeto ligado (e só nele)");
            SelfTestCheck(materialDoc.CanUndo() && materialDoc.IsDirty(materialObject->GetMaterial()) && panel && !panel->closable &&
                          panel->Title().find('*') != std::string::npos, "material com mudança: aba com * e não fecha sem salvar/descartar");
            SelfTestCheck(materialTarget.IsValid() && materialTarget.GetWidth() > 64 && materialPreviewSize > 64.0f, "pré-visualização 3D desenhada no painel");
            SelfTestCheck(MaterialEditorFocused(), "painel do Editor de Material em foco");

            // Arrastar na previa gira a vista.
            selfTestValue = materialYaw;
            selfTestX = materialPreviewX + materialPreviewSize * 0.5f;
            selfTestY = materialPreviewY + materialPreviewSize * 0.5f;
            PushMouseMove(selfTestX, selfTestY);
        }

        if (f == 716) PushMouseButton(true, selfTestX, selfTestY);
        if (f >= 717 && f <= 720) PushMouseMove(selfTestX + 20.0f * static_cast<float>(f - 716), selfTestY);
        if (f == 721) PushMouseButton(false, selfTestX + 80.0f, selfTestY);

        if (f == 723)
        {
            SelfTestCheck(materialYaw < selfTestValue - 0.4f, "arrastar a pré-visualização gira o material");
        }

        if (f == 724) PushKey(SDLK_Z, SDL_SCANCODE_Z, ctrl, true);
        if (f == 725) PushKey(SDLK_Z, SDL_SCANCODE_Z, SDL_KMOD_NONE, false);

        if (f == 727)
        {
            const Vertex::GameObject* box = scene.FindGameObject("CaixaMaterial");
            SelfTestCheck(box && box->GetMaterial().GetBaseColor() == Vertex::Vector3(0.8f, 0.8f, 0.8f) && !materialDoc.IsDirty(materialObject->GetMaterial()) &&
                          materialDoc.CanRedo() && scene.FindGameObject("BolaPropria"),
                          "Ctrl+Z com o painel em foco desfaz no material (e o objeto acompanha), não na cena");
        }

        if (f == 728) PushKey(SDLK_Y, SDL_SCANCODE_Y, ctrl, true);
        if (f == 729) PushKey(SDLK_Y, SDL_SCANCODE_Y, SDL_KMOD_NONE, false);
        if (f == 731) PushKey(SDLK_S, SDL_SCANCODE_S, ctrl, true);
        if (f == 732) PushKey(SDLK_S, SDL_SCANCODE_S, SDL_KMOD_NONE, false);

        if (f == 734)
        {
            const std::string path = selfTestText;
            Vertex::Material check;
            std::ifstream in(ToPath(project.ToAbsolute(path)), std::ios::binary);
            const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            SelfTestCheck(Vertex::SceneSerializer::LoadMaterialInto(check, text, assets, path) && check.GetBaseColor() == Vertex::Vector3(0.9f, 0.1f, 0.1f) &&
                          !materialDoc.IsDirty(materialObject->GetMaterial()) && dirty,
                          "Ctrl+Y refaz e Ctrl+S salva o .vmat (a cena fica para salvar a cópia)");

            thumbsThisFrame = 0;
            const Vertex::RenderTarget* thumb = MaterialThumbnail(path);
            int glErrors = 0;
            while (Vertex::RHI::Get().PopError() != 0 && glErrors < 16) ++glErrors;
            SelfTestCheck(thumb && thumb->IsValid() && thumb->GetWidth() == 128 && glErrors == 0,
                          "miniatura do material desenhada (esfera com o material)");

            // Abrir outro com mudanças pendentes pergunta antes.
            materialDoc.BeginEdit(materialObject->GetMaterial(), "Metal");
            materialObject->GetMaterial().SetMetallic(1.0f);
            materialDoc.CommitEdit(materialObject->GetMaterial());
            std::string second;
            CreateMaterialAsset("Assets/Materials", &second);
            SelfTestCheck(!OpenMaterialEditor(second) && materialPendingOpen == second && materialDoc.Path() == path,
                          "abrir outro material com mudanças pergunta (salvar / descartar)");
            materialPendingOpen.clear();
            CloseMaterialEditor(true);
            const Vertex::GameObject* box = scene.FindGameObject("CaixaMaterial");
            SelfTestCheck(!materialDoc.IsOpen() && box && box->GetMaterial().GetMetallic() == 0.0f, "descartar volta os objetos ao que está no arquivo");
            selfTestText2 = second;
        }

        if (f == 736)
        {
            // Renomear o arquivo: os objetos seguem o novo nome.
            const std::string path = selfTestText;
            const std::string renamed = "Assets/Materials/M_Vermelho.vmat";
            std::error_code error;
            fs::rename(ToPath(project.ToAbsolute(path)), ToPath(project.ToAbsolute(renamed)), error);
            OnAssetMoved(path, renamed);
            const Vertex::GameObject* box = scene.FindGameObject("CaixaMaterial");
            SelfTestCheck(!error && box && box->GetMaterial().GetAssetSource() == renamed, "renomear o .vmat no navegador mantém os objetos ligados");

            // Salvar a cena, mudar o arquivo "por fora" e reabrir: o objeto pega o valor novo.
            SaveSceneAs(project.ToAbsolute("Scenes/autoteste_material.vscene"));
            Vertex::Material blue;
            blue.SetBaseColor(Vertex::Vector3(0.1f, 0.2f, 0.9f));
            { std::ofstream out(ToPath(project.ToAbsolute(renamed)), std::ios::binary); out << MaterialDocument::Serialize(blue); }
            OpenScene("Scenes/autoteste_material.vscene");
            box = scene.FindGameObject("CaixaMaterial");
            SelfTestCheck(box && box->GetMaterial().GetBaseColor() == Vertex::Vector3(0.1f, 0.2f, 0.9f) && box->GetMaterial().GetAssetSource() == renamed && dirty,
                          "reabrir a cena atualiza os objetos com o .vmat do disco");

            // Apagar o arquivo: o objeto fica com a cópia, sem ligação.
            OpenMaterialNow(renamed);
            fs::remove(ToPath(project.ToAbsolute(renamed)), error);
            OnAssetDeleted(renamed);
            SelfTestCheck(!materialDoc.IsOpen() && box && box->GetMaterial().GetAssetSource().empty() &&
                          box->GetMaterial().GetBaseColor() == Vertex::Vector3(0.1f, 0.2f, 0.9f), "apagar o .vmat fecha o editor e desliga os objetos");
            fs::remove(ToPath(project.ToAbsolute(selfTestText2)), error);
        }

        // ---- Gameplay Composer: mecanicas no inspetor, arquivo e Play ----
        if (f == 740)
        {
            NewScene();
            panels.Focus("Inspector");
            RefreshMechanicLibrary();
            auto find = [this](const std::string& name) -> const Vertex::MechanicInfo*
            {
                for (const Vertex::MechanicInfo& info : mechanicLibrary) if (info.name == name) return &info;
                return nullptr;
            };
            const Vertex::MechanicInfo* inter = find("Interagível");
            const Vertex::MechanicInfo* door = find("Porta");
            const Vertex::MechanicInfo* coin = find("Coletável");
            const Vertex::MechanicInfo* bag = find("Inventário");
            const Vertex::MechanicInfo* power = find("Ligar/Desligar");
            SelfTestCheck(inter && door && coin && bag && power && find("Área de gatilho") && mechanicLibrary.size() >= 6u,
                          "biblioteca de mecânicas encontrada (Interagível, Porta, Coletável, Inventário, Área de gatilho, Ligar/Desligar)");

            if (inter && door && coin && bag && power)
            {
                Vertex::GameObject* porta = CreatePrimitive("cube");
                porta->SetName("PortaTeste");
                porta->GetTransform().SetPosition(Vertex::Vector3(4.0f, 1.0f, 0.0f));
                porta->GetTransform().SetScale(Vertex::Vector3(0.2f, 2.0f, 1.2f));
                const bool added = AddMechanic(*porta, *inter) && AddMechanic(*porta, *door) && !AddMechanic(*porta, *door);
                SelfTestCheck(added && porta->GetMechanics().size() == 2u && porta->GetMechanics()[1].type == "Porta",
                              "adicionar Interagível + Porta (a mesma mecânica duas vezes não)");
                porta->GetMechanics()[1].params["trancada"] = true;
                porta->GetMechanics()[1].params["chave"] = std::string("Chave Vermelha");
                porta->GetMechanics()[1].params["tempo"] = 0.2f;
                porta->GetMechanics()[1].connections.push_back({ "Abriu", "LampadaTeste", "Ligar/Desligar", "Ligar", "" });

                Vertex::GameObject* lampada = CreatePrimitive("sphere");
                lampada->SetName("LampadaTeste");
                lampada->GetTransform().SetPosition(Vertex::Vector3(4.0f, 3.5f, 0.0f));
                AddMechanic(*lampada, *power);
                lampada->GetMechanics()[0].params["modo"] = std::string("objeto inteiro");
                lampada->GetMechanics()[0].params["comecaLigado"] = false;

                Vertex::GameObject* chave = CreatePrimitive("cube");
                chave->SetName("ChaveTeste");
                chave->GetTransform().SetPosition(Vertex::Vector3(-4.0f, 0.5f, 0.0f));
                chave->GetTransform().SetScale(Vertex::Vector3(0.3f, 0.3f, 0.3f));
                AddMechanic(*chave, *coin);
                chave->GetMechanics()[0].params["item"] = std::string("Chave Vermelha");

                Vertex::GameObject* jogador = CreatePrimitive("sphere");
                jogador->SetName("JogadorTeste");
                jogador->GetTransform().SetPosition(Vertex::Vector3(0.0f, 0.5f, 6.0f));
                AddMechanic(*jogador, *bag);
                Select(porta);
            }
        }

        if (f == 741) PushKey(SDLK_Z, SDL_SCANCODE_Z, ctrl, true);
        if (f == 742) PushKey(SDLK_Z, SDL_SCANCODE_Z, SDL_KMOD_NONE, false);

        if (f == 744)
        {
            const Vertex::GameObject* jogador = scene.FindGameObject("JogadorTeste");
            SelfTestCheck(jogador && jogador->GetMechanics().empty(), "Ctrl+Z desfaz a mecânica adicionada");
            PushKey(SDLK_Y, SDL_SCANCODE_Y, ctrl, true);
        }

        if (f == 745) PushKey(SDLK_Y, SDL_SCANCODE_Y, SDL_KMOD_NONE, false);

        if (f == 747)
        {
            const Vertex::GameObject* jogador = scene.FindGameObject("JogadorTeste");
            SelfTestCheck(jogador && jogador->FindMechanic("Inventário"), "Ctrl+Y refaz");

            // Arquivo: salvar e abrir de novo mantém mecânicas, parâmetros e conexões.
            SaveSceneAs(project.ToAbsolute("Scenes/autoteste_mecanicas.vscene"));
            OpenScene("Scenes/autoteste_mecanicas.vscene");
            const Vertex::GameObject* porta = scene.FindGameObject("PortaTeste");
            const Vertex::Mechanic* door = porta ? porta->FindMechanic("Porta") : nullptr;
            SelfTestCheck(door && door->connections.size() == 1u && door->connections[0].target == "LampadaTeste" &&
                          std::get<std::string>(door->params.at("chave")) == "Chave Vermelha" && porta->FindMechanic("Interagível"),
                          "mecânicas, parâmetros e conexões voltam do arquivo");
            Select(scene.FindGameObject("PortaTeste"));
            panels.Focus("Inspector");
            selfTestCount = scripts.GetErrorCount();
        }

        if (f == 749) StartPlay();

        if (f == 752)
        {
            const Vertex::GameObject* lampada = scene.FindGameObject("LampadaTeste");
            SelfTestCheck(IsPlaying() && lampada && !lampada->IsActive(), "no Play a lâmpada (Ligar/Desligar) começa desligada");
            std::string error;
            const bool locked = scripts.RunString("local p = Scene.Find('PortaTeste'):GetMechanic('Porta'); p:Abrir(Scene.Find('JogadorTeste')); assert(p.trancada and not p.aberta)",
                                                  "autoteste", error);
            SelfTestCheck(locked, "sem a chave a porta não abre");
            if (Vertex::GameObject* jogador = scene.FindGameObject("JogadorTeste")) jogador->GetTransform().SetPosition(Vertex::Vector3(-4.0f, 0.5f, 0.0f));
        }

        if (f == 756)
        {
            const Vertex::GameObject* chave = scene.FindGameObject("ChaveTeste");
            std::string error;
            const bool has = scripts.RunString("assert(Scene.Find('JogadorTeste'):GetMechanic('Inventário'):Has('Chave Vermelha'))", "autoteste", error);
            SelfTestCheck(chave && !chave->IsActive() && has, "encostar na chave: ela some e vai para o Inventário");
            if (Vertex::GameObject* jogador = scene.FindGameObject("JogadorTeste")) jogador->GetTransform().SetPosition(Vertex::Vector3(3.0f, 0.5f, 0.0f));
        }

        if (f == 758)
        {
            std::string error;
            scripts.RunString("Scene.Find('PortaTeste'):GetMechanic('Porta'):Abrir(Scene.Find('JogadorTeste'))", "autoteste", error);
        }

        if (f == 772)
        {
            const Vertex::GameObject* porta = scene.FindGameObject("PortaTeste");
            const Vertex::GameObject* lampada = scene.FindGameObject("LampadaTeste");
            SelfTestCheck(porta && std::fabs(porta->GetTransform().rotation.y - 1.5707963f) < 0.01f && lampada && lampada->IsActive() &&
                          scripts.GetErrorCount() == selfTestCount,
                          "com a chave a porta gira 90° e a conexão acende a lâmpada (sem erro de script)");
            StopPlay();
        }

        if (f == 774)
        {
            const Vertex::GameObject* porta = scene.FindGameObject("PortaTeste");
            const Vertex::GameObject* chave = scene.FindGameObject("ChaveTeste");
            SelfTestCheck(!IsPlaying() && porta && std::fabs(porta->GetTransform().rotation.y) < 1e-4f && chave && chave->IsActive(),
                          "Stop volta a porta e a chave ao que eram");
        }

        // ---- Vida, navegacao e inimigo (no Play, de verdade) ----
        if (f == 780)
        {
            NewScene();
            Vertex::GameObject* chao = CreatePrimitive("plane");
            chao->SetName("ChaoNav");
            chao->GetTransform().SetScale(Vertex::Vector3(2.0f, 1.0f, 2.0f));
            Vertex::GameObject* parede = CreatePrimitive("cube");
            parede->SetName("ParedeNav");
            parede->GetTransform().SetPosition(Vertex::Vector3(0.0f, 1.0f, 0.0f));
            parede->GetTransform().SetScale(Vertex::Vector3(4.0f, 1.0f, 0.2f));   // cubo de 2 m: parede de 8 x 2 m
            parede->FitBoxColliderToMesh();

            Vertex::GameObject* jogador = CreatePrimitive("sphere");
            jogador->SetName("JogadorNav");
            jogador->GetTransform().SetPosition(Vertex::Vector3(7.0f, 0.5f, 6.0f));
            jogador->RemoveCollider();
            Select(jogador);
            RecordUndo("Adicionar Vida");
            jogador->AddHealth(Vertex::HealthSettings());
            jogador->GetHealth().invulnerableTime = 0.0f;

            Vertex::GameObject* inimigo = CreatePrimitive("cube");
            inimigo->SetName("InimigoNav");
            inimigo->GetTransform().SetPosition(Vertex::Vector3(2.0f, 0.5f, -6.0f));
            inimigo->GetTransform().SetScale(Vertex::Vector3(0.3f, 0.5f, 0.3f));
            inimigo->RemoveCollider();
            inimigo->AddHealth(Vertex::HealthSettings());
            RefreshMechanicLibrary();

            for (const Vertex::MechanicInfo& info : mechanicLibrary)
            {
                if (info.name == "Inimigo") AddMechanic(*inimigo, info);
                if (info.name == "Inventário") AddMechanic(*jogador, info);
                if (info.name == "Barra de vida") AddMechanic(*jogador, info);
            }

            if (Vertex::Mechanic* m = inimigo->FindMechanic("Inimigo"))
            {
                m->params["visao"] = 40.0f;
                m->params["angulo"] = 360.0f;
                m->params["intervalo"] = 0.3f;
            }

            SelfTestCheck(inimigo->FindMechanic("Inimigo") && jogador->FindMechanic("Inventário") && jogador->HasHealth(),
                          "mecânicas Inimigo e Barra de vida na biblioteca; Vida adicionada");
            Select(jogador);
        }

        if (f == 781) PushKey(SDLK_Z, SDL_SCANCODE_Z, ctrl, true);
        if (f == 782) PushKey(SDLK_Z, SDL_SCANCODE_Z, SDL_KMOD_NONE, false);

        if (f == 784)
        {
            // O Ctrl+Z desfaz o ultimo passo gravado (a mecanica "Inventário", ultima da biblioteca).
            const Vertex::GameObject* jogador = scene.FindGameObject("JogadorNav");
            SelfTestCheck(jogador && !jogador->FindMechanic("Inventário") && jogador->FindMechanic("Barra de vida"), "Ctrl+Z desfaz a última mecânica adicionada");
            PushKey(SDLK_Y, SDL_SCANCODE_Y, ctrl, true);
        }

        if (f == 785) PushKey(SDLK_Y, SDL_SCANCODE_Y, SDL_KMOD_NONE, false);

        if (f == 787)
        {
            Vertex::GameObject* jogador = scene.FindGameObject("JogadorNav");
            if (jogador && jogador->HasHealth()) jogador->GetHealth().invulnerableTime = 0.0f;
            SelfTestCheck(jogador && jogador->FindMechanic("Inventário") && jogador->HasHealth(), "Ctrl+Y refaz");

            scene.GetNavigationSettings().cellSize = 0.3f;
            const bool built = scene.BuildNavigation();
            const Vertex::NavigationGrid& nav = scene.GetNavigation();
            SelfTestCheck(built && nav.GetWalkableCount() > 1000 && nav.IsWalkable(Vertex::Vector3(6.0f, 0.0f, -6.0f)) &&
                          !nav.IsWalkable(Vertex::Vector3(0.0f, 0.0f, 0.0f)) && nav.IsWalkable(Vertex::Vector3(7.0f, 0.0f, 6.0f)),
                          "navegação gerada: chão andável, parede não (personagens sem colisor não bloqueiam)");
            std::vector<Vertex::Vector3> path;
            SelfTestCheck(nav.FindPath(Vertex::Vector3(0.0f, 0.0f, -6.0f), Vertex::Vector3(0.0f, 0.0f, 6.0f), path) && path.size() >= 2u,
                          "caminho contorna a parede");
            showNavigation = true;
            Select(nullptr);
            panels.Focus("Inspector");
            selfTestCount = scripts.GetErrorCount();
            selfTestValue = 0.0f;
        }

        if (f == 790) StartPlay();

        if (f > 800 && f < 1150 && selfTestValue == 0.0f)
        {
            const Vertex::GameObject* jogador = scene.FindGameObject("JogadorNav");
            if (jogador && jogador->HasHealth() && jogador->GetHealthState().current < 100.0f) selfTestValue = static_cast<float>(f);
        }


        if (f == 1150)
        {
            const Vertex::GameObject* inimigo = scene.FindGameObject("InimigoNav");
            SelfTestCheck(selfTestValue > 0.0f && inimigo && inimigo->HasNavAgent() && scripts.GetErrorCount() == selfTestCount,
                          "no Play o inimigo vê o jogador, contorna a parede pela navegação e ataca (sem erro de script)");
            StopPlay();
        }

        if (f == 1152)
        {
            const Vertex::GameObject* jogador = scene.FindGameObject("JogadorNav");
            const Vertex::GameObject* inimigo = scene.FindGameObject("InimigoNav");
            SelfTestCheck(!IsPlaying() && jogador && jogador->GetHealthState().current == 100.0f && inimigo &&
                          (inimigo->GetTransform().position - Vertex::Vector3(2.0f, 0.5f, -6.0f)).Length() < 1e-3f,
                          "Stop volta a vida e a posição do inimigo");
            showNavigation = false;
        }

        // ---- Smart Setup: soltar o boneco, montar o Personagem Jogavel, desfazer, jogar com o teclado ----
        if (f == 1160)
        {
            NewScene();
            Vertex::GameObject* chao = CreatePrimitive("plane");
            chao->SetName("ChaoSmart");
            chao->GetTransform().SetScale(Vertex::Vector3(3.0f, 1.0f, 3.0f));
            const Vertex::Vector3 at(0.0f, 0.0f, 0.0f);
            Vertex::GameObject* boneco = SpawnAsset("Assets/Models/boneco.glb", &at);
            SelfTestCheck(boneco && smartCardOpen && smartObject == boneco->GetId() && smartAnalysis.Suggests(SmartProfile::PlayableCharacter) &&
                          smartAnalysis.Role(SmartRole::Walk) == "Walk" && smartAnalysis.suggestions.front().profile == SmartProfile::PlayableCharacter,
                          "soltar o boneco na cena: a Vertex detecta o personagem e oferece Criar Personagem Jogável");
        }

        if (f == 1164)
        {
            // Cartao desenhado no viewport -> o botao abre as opcoes com o que foi detectado.
            smartPlayable = DefaultPlayableOptions(smartAnalysis);
            smartDialog = static_cast<int>(SmartProfile::PlayableCharacter);
            VertexModal::Open("##smartOpcoes");
        }

        if (f == 1167)
        {
            SelfTestCheck(smartPlayable.roles[static_cast<int>(SmartRole::Idle)] == "Idle" && smartPlayable.capsuleHeight > 1.0f,
                          "janela de opções com animações e cápsula medidas no modelo");
            const bool applied = ApplySmartProfile(SmartProfile::PlayableCharacter);
            Vertex::GameObject* jogador = scene.FindGameObject("Jogador");
            Vertex::GameObject* boneco = scene.FindGameObject("boneco");
            SelfTestCheck(applied && jogador && GetSelected() == jogador && boneco && boneco->GetParent() == jogador &&
                          jogador->GetBody().type == Vertex::BodyType::Character && jogador->FindMechanic("Controle de Personagem") &&
                          scene.FindGameObject("Câmera do jogador") && !smartCardOpen && undo.GetUndoLabel() == "Smart Setup: Personagem Jogável",
                          "Criar Personagem Jogável: cápsula, corpo Character, controle, câmera, Vida e Inventário num passo só");
        }

        if (f == 1168) PushKey(SDLK_Z, SDL_SCANCODE_Z, ctrl, true);
        if (f == 1169) PushKey(SDLK_Z, SDL_SCANCODE_Z, SDL_KMOD_NONE, false);

        if (f == 1171)
        {
            const Vertex::GameObject* boneco = scene.FindGameObject("boneco");
            SelfTestCheck(!scene.FindGameObject("Jogador") && !scene.FindGameObject("Câmera do jogador") && boneco && !boneco->GetParent(),
                          "um Ctrl+Z desfaz o Smart Setup inteiro");
            PushKey(SDLK_Y, SDL_SCANCODE_Y, ctrl, true);
        }

        if (f == 1172) PushKey(SDLK_Y, SDL_SCANCODE_Y, SDL_KMOD_NONE, false);

        if (f == 1174)
        {
            SelfTestCheck(scene.FindGameObject("Jogador") && scene.FindGameObject("Câmera do jogador"), "Ctrl+Y refaz");
            selfTestCount = scripts.GetErrorCount();
            StartPlay();
            panels.Focus("SceneView");
        }

        if (f == 1185)
        {
            const Vertex::GameObject* jogador = scene.FindGameObject("Jogador");
            selfTestX = jogador ? jogador->GetWorldPosition().x : 0.0f;
            selfTestY = jogador ? jogador->GetWorldPosition().z : 0.0f;
            PushKey(SDLK_W, SDL_SCANCODE_W, SDL_KMOD_NONE, true);
        }

        if (f == 1225) PushKey(SDLK_W, SDL_SCANCODE_W, SDL_KMOD_NONE, false);

        if (f == 1230)
        {
            const Vertex::GameObject* jogador = scene.FindGameObject("Jogador");
            const Vertex::GameObject* boneco = scene.FindGameObject("boneco");
            const float moved = jogador ? std::hypot(jogador->GetWorldPosition().x - selfTestX, jogador->GetWorldPosition().z - selfTestY) : 0.0f;
            SelfTestCheck(IsPlaying() && sceneFocused && moved > 0.8f && boneco && boneco->HasAnimator() && scripts.GetErrorCount() == selfTestCount,
                          "no Play, W (teclado de verdade) anda com o personagem montado, sem erro de script");
            std::cout << "[autoteste] personagem andou " << moved << " m com W\n";
            StopPlay();
        }

        if (f == 1232)
        {
            const Vertex::GameObject* jogador = scene.FindGameObject("Jogador");
            SelfTestCheck(!IsPlaying() && jogador && std::hypot(jogador->GetWorldPosition().x, jogador->GetWorldPosition().z) < 0.05f,
                          "Stop volta o personagem ao lugar");
        }

        // ---- Smart Setup: carrinho (Veiculo), porta e moeda ----
        if (f == 1240)
        {
            NewScene();
            Vertex::GameObject* chao = CreatePrimitive("plane");
            chao->SetName("ChaoCarro");
            chao->GetTransform().SetScale(Vertex::Vector3(4.0f, 1.0f, 4.0f));
            const Vertex::Vector3 at(0.0f, 0.0f, 0.0f);
            Vertex::GameObject* carro = SpawnAsset("Assets/Models/carrinho.gltf", &at);
            SelfTestCheck(carro && smartCardOpen && smartObject == carro->GetId() && smartAnalysis.wheelIds.size() == 4u &&
                          smartAnalysis.wheelNames[0].find("Roda_") != std::string::npos && smartAnalysis.suggestions.front().profile == SmartProfile::Vehicle &&
                          !smartAnalysis.Suggests(SmartProfile::PlayableCharacter),
                          "soltar o carrinho na cena: a Vertex acha as 4 rodas e oferece Criar Veículo");
        }

        if (f == 1244)
        {
            smartVehicle = DefaultVehicleOptions(smartAnalysis);
            smartDialog = static_cast<int>(SmartProfile::Vehicle);
            VertexModal::Open("##smartOpcoes");
        }

        if (f == 1247)
        {
            SelfTestCheck(smartVehicle.frontAxis == 0 && smartVehicle.mass > 500.0f && smartVehicle.addCamera, "janela de opções do veículo");
            const bool applied = ApplySmartProfile(SmartProfile::Vehicle);
            Vertex::GameObject* veiculo = scene.FindGameObject("Veículo");
            const Vertex::GameObject* carro = scene.FindGameObject("carrinho");
            const Vertex::GameObject* roda = scene.FindGameObject("carrinho/Roda_FE");
            const Vertex::GameObject* pivo = scene.FindGameObject("Roda FE");
            SelfTestCheck(applied && veiculo && veiculo->HasVehicle() && GetSelected() == veiculo && carro && carro->GetParent() == veiculo && pivo &&
                          pivo->GetParent() == veiculo && roda && roda->GetParent() == pivo && veiculo->FindMechanic("Controle de Veículo") &&
                          scene.FindGameObject("Câmera do jogador") && undo.GetUndoLabel() == "Smart Setup: Veículo",
                          "Criar Veículo: corpo, rodas com pivô, física de carro, controle e câmera num passo só");
        }

        if (f == 1248) PushKey(SDLK_Z, SDL_SCANCODE_Z, ctrl, true);
        if (f == 1249) PushKey(SDLK_Z, SDL_SCANCODE_Z, SDL_KMOD_NONE, false);

        if (f == 1251)
        {
            const Vertex::GameObject* carro = scene.FindGameObject("carrinho");
            const Vertex::GameObject* roda = scene.FindGameObject("carrinho/Roda_FE");
            SelfTestCheck(!scene.FindGameObject("Veículo") && carro && !carro->GetParent() && roda && roda->GetParent() == carro,
                          "Ctrl+Z desfaz o veículo inteiro (rodas de volta no modelo)");
            PushKey(SDLK_Y, SDL_SCANCODE_Y, ctrl, true);
        }

        if (f == 1252) PushKey(SDLK_Y, SDL_SCANCODE_Y, SDL_KMOD_NONE, false);

        if (f == 1254)
        {
            SelfTestCheck(scene.FindGameObject("Veículo") && scene.FindGameObject("Roda FE"), "Ctrl+Y refaz o veículo");
#ifdef VERTEX_USE_JOLT
            selfTestCount = scripts.GetErrorCount();
            StartPlay();
            panels.Focus("SceneView");
#endif
        }

#ifdef VERTEX_USE_JOLT
        if (f == 1270)
        {
            const Vertex::GameObject* veiculo = scene.FindGameObject("Veículo");
            selfTestY = veiculo ? veiculo->GetWorldPosition().z : 0.0f;
            PushKey(SDLK_W, SDL_SCANCODE_W, SDL_KMOD_NONE, true);
        }

        if (f == 1330) PushKey(SDLK_W, SDL_SCANCODE_W, SDL_KMOD_NONE, false);

        if (f == 1332)
        {
            const Vertex::GameObject* veiculo = scene.FindGameObject("Veículo");
            const float moved = veiculo ? veiculo->GetWorldPosition().z - selfTestY : 0.0f;
            SelfTestCheck(IsPlaying() && moved > 0.5f && scripts.GetErrorCount() == selfTestCount,
                          "no Play, W acelera o veículo montado para a frente, sem erro de script");
            std::cout << "[autoteste] veiculo andou " << moved << " m com W\n";
            StopPlay();
        }
#endif

        if (f == 1336)
        {
            Vertex::GameObject* placa = CreatePrimitive("cube");
            placa->SetName("porta_madeira");
            placa->GetTransform().SetPosition(Vertex::Vector3(5.0f, 1.0f, 0.0f));
            placa->GetTransform().SetScale(Vertex::Vector3(0.6f, 1.0f, 0.05f));
            OfferSmartSetup(*placa, false);
            SelfTestCheck(!IsPlaying() && smartCardOpen && smartAnalysis.suggestions.front().profile == SmartProfile::Door, "uma placa fina e alta é reconhecida como porta");
            smartDoor = DefaultDoorOptions(smartAnalysis);
            const bool applied = ApplySmartProfile(SmartProfile::Door);
            const Vertex::GameObject* porta = scene.FindGameObject("Porta");
            SelfTestCheck(applied && porta && placa->GetParent() == porta && porta->FindMechanic("Porta") && porta->FindMechanic("Interagível") &&
                          (porta->GetWorldPosition() - Vertex::Vector3(4.4f, 0.0f, 0.0f)).Length() < 1e-3f,
                          "Criar Porta: dobradiça na ponta, colisor, Interagível e Porta");
        }

        if (f == 1340)
        {
            Vertex::GameObject* moeda = CreatePrimitive("cylinder");
            moeda->SetName("moeda");
            moeda->GetTransform().SetPosition(Vertex::Vector3(-5.0f, 0.5f, 0.0f));
            moeda->GetTransform().SetScale(Vertex::Vector3(0.25f, 0.04f, 0.25f));
            OfferSmartSetup(*moeda, false);
            SelfTestCheck(smartCardOpen && smartAnalysis.suggestions.front().profile == SmartProfile::Collectible && smartAnalysis.itemName == "Moeda",
                          "uma moeda pequena é reconhecida como coletável");
            smartCollectible = DefaultCollectibleOptions(smartAnalysis);
            SelfTestCheck(ApplySmartProfile(SmartProfile::Collectible) && moeda->FindMechanic("Coletável") && undo.GetUndoLabel() == "Smart Setup: Coletável",
                          "Criar Coletável: a moeda vira item do inventário");
        }

        // ---- Prefabs ligados ----
        if (f == 1350)
        {
            Vertex::GameObject* caixote = CreatePrimitive("cube");
            caixote->SetName("Caixote");
            caixote->GetTransform().SetPosition(Vertex::Vector3(0.0f, 0.5f, -6.0f));
            Vertex::GameObject* tampa = CreatePrimitive("sphere");
            tampa->SetName("Tampa");
            tampa->SetParent(caixote);
            tampa->GetTransform().SetPosition(Vertex::Vector3(0.0f, 1.2f, 0.0f));
            std::error_code error;
            const bool saved = SaveObjectAsPrefab(*caixote);
            SelfTestCheck(saved && caixote->GetPrefabSource() == "Prefabs/Caixote.vprefab" && fs::exists(ToPath(project.ToAbsolute("Prefabs/Caixote.vprefab")), error) &&
                          tampa->GetPrefabNode() != 0 && Vertex::Prefabs::FindInstanceRoot(*tampa) == caixote,
                          "Salvar como prefab grava o arquivo e liga o objeto a ele");
            const Vertex::Vector3 at(4.0f, 0.5f, -6.0f);
            Vertex::GameObject* copia = SpawnAsset("Prefabs/Caixote.vprefab", &at);
            SelfTestCheck(copia && copia->GetPrefabSource() == "Prefabs/Caixote.vprefab" && PrefabInstanceIds("Prefabs/Caixote.vprefab").size() == 2u,
                          "arrastar o prefab cria uma cópia ligada");
            if (copia) { copia->SetName("Caixote copia"); copia->GetMaterial().SetBaseColor(Vertex::Vector3(0.1f, 0.8f, 0.3f)); }
            prefabBarTimer = 0.0f;
        }

        if (f == 1354)
        {
            Vertex::GameObject* copia = scene.FindGameObject("Caixote copia");
            SelfTestCheck(copia && GetSelected() == copia && prefabBarRoot == copia->GetId() && prefabBarCount == 1,
                          "a barra de prefab no Inspetor mostra 1 mudança na cópia");
            pendingPrefabRoot = copia ? copia->GetId() : 0;
            pendingPrefabAction = 1;   // Aplicar
        }

        if (f == 1356)
        {
            const Vertex::GameObject* original = scene.FindGameObject("Caixote");
            const Vertex::GameObject* copia = scene.FindGameObject("Caixote copia");
            SelfTestCheck(original && copia && (original->GetMaterial().GetBaseColor() - Vertex::Vector3(0.1f, 0.8f, 0.3f)).Length() < 1e-3f &&
                          (copia->GetTransform().position - Vertex::Vector3(4.0f, 0.5f, -6.0f)).Length() < 1e-3f &&
                          ReadPrefabText("Prefabs/Caixote.vprefab").find("Caixote copia") == std::string::npos &&
                          undo.GetUndoLabel() == "Aplicar no prefab",
                          "Aplicar grava a cor no prefab e a outra cópia muda junto (o lugar e o nome ficam)");
            selfTestCount = static_cast<int>(scene.GetGameObjectCount());
            pendingPrefabOpen = "Prefabs/Caixote.vprefab";   // dois cliques no Assets
        }

        if (f == 1358)
        {
            SelfTestCheck(InPrefabMode() && scene.GetGameObjectCount() == 2u && PrefabModeRoot() && std::string(PrefabModeRoot()->GetName()) == "Caixote" &&
                          !dirty && lastTitle.find("Prefab: Prefabs/Caixote.vprefab") != std::string::npos,
                          "abrir o prefab mostra só ele (modo prefab)");
            RecordUndo("Escala");
            PrefabModeRoot()->GetTransform().SetScale(Vertex::Vector3(2.0f, 2.0f, 2.0f));
            PushKey(SDLK_S, SDL_SCANCODE_S, ctrl, true);
        }

        if (f == 1359) PushKey(SDLK_S, SDL_SCANCODE_S, SDL_KMOD_NONE, false);

        if (f == 1361)
        {
            SelfTestCheck(InPrefabMode() && !dirty && prefabSavedOnce && ReadPrefabText("Prefabs/Caixote.vprefab").find("2.0") != std::string::npos,
                          "Ctrl+S no modo prefab grava o prefab");
            RequestExitPrefabMode();
        }

        if (f == 1363)
        {
            const Vertex::GameObject* original = scene.FindGameObject("Caixote");
            const Vertex::GameObject* copia = scene.FindGameObject("Caixote copia");
            SelfTestCheck(!InPrefabMode() && static_cast<int>(scene.GetGameObjectCount()) == selfTestCount && scene.FindGameObject("ChaoCarro") && original &&
                          copia && std::fabs(original->GetTransform().scale.x - 2.0f) < 1e-3f && std::fabs(copia->GetTransform().scale.x - 2.0f) < 1e-3f &&
                          (copia->GetTransform().position - Vertex::Vector3(4.0f, 0.5f, -6.0f)).Length() < 1e-3f && dirty,
                          "voltar à cena: a cena volta inteira e as duas cópias pegam a escala nova");
            if (Vertex::GameObject* c = scene.FindGameObject("Caixote copia")) { c->GetMaterial().SetBaseColor(Vertex::Vector3(1, 0, 0)); Select(c); }
            pendingPrefabRoot = copia ? copia->GetId() : 0;
            pendingPrefabAction = 2;   // Reverter
        }

        if (f == 1365)
        {
            const Vertex::GameObject* copia = scene.FindGameObject("Caixote copia");
            SelfTestCheck(copia && (copia->GetMaterial().GetBaseColor() - Vertex::Vector3(0.1f, 0.8f, 0.3f)).Length() < 1e-3f && GetSelected() == copia,
                          "Reverter devolve a cor do prefab");
            PushKey(SDLK_Z, SDL_SCANCODE_Z, ctrl, true);
        }

        if (f == 1366) PushKey(SDLK_Z, SDL_SCANCODE_Z, SDL_KMOD_NONE, false);

        if (f == 1368)
        {
            const Vertex::GameObject* copia = scene.FindGameObject("Caixote copia");
            SelfTestCheck(copia && (copia->GetMaterial().GetBaseColor() - Vertex::Vector3(1, 0, 0)).Length() < 1e-3f, "Ctrl+Z desfaz o Reverter");
            // Tela inicial: sem o editor por tras.
            openHub = true;
        }

        if (f == 1371)
        {
            ImGuiWindow* hierarchy = ImGui::FindWindowByName("###Hierarchy");
            ImGuiWindow* hub = ImGui::FindWindowByName("###ProjectHub");
            SelfTestCheck(hubVisible && hubScreen && hub && hub->Active && (!hierarchy || !hierarchy->Active),
                          "a tela de projetos ocupa a janela, sem o editor atrás");
            PushKey(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, SDL_KMOD_NONE, true);
        }

        if (f == 1372) PushKey(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, SDL_KMOD_NONE, false);

        if (f == 1375)
        {
            ImGuiWindow* hierarchy = ImGui::FindWindowByName("###Hierarchy");
            SelfTestCheck(!hubVisible && !hubScreen && hierarchy && hierarchy->Active, "Esc na tela de projetos volta ao editor");
        }

        // ---- Editor de UI ----
        if (f == 1380)
        {
            std::string created;
            const bool made = CreateUIAsset("Telas", &created);
            if (made) OpenUIEditorNow(created);
            SelfTestCheck(made && created == "Telas/Nova tela.vui" && uiDocPath == created && uiDoc.elements.size() == 2u && showUIEditor,
                          "Nova tela de UI abre no Editor de UI com um exemplo (pontos e vida)");
            UIEditorAdd(Vertex::UIElementType::Button);
            uiDoc.elements.back().name = "Jogar";
            uiDoc.elements.back().action = Vertex::UIAction::Event;
            SelfTestCheck(uiDoc.elements.size() == 3u && uiSelected == 2 && !uiUndoSteps.empty() && UIEditorDirty(), "adicionar botão na tela");
            selfTestCount = static_cast<int>(undo.CanUndo());
            panels.Focus("UIEditor");
        }

        if (f == 1383) PushKey(SDLK_Z, SDL_SCANCODE_Z, ctrl, true);
        if (f == 1384) PushKey(SDLK_Z, SDL_SCANCODE_Z, SDL_KMOD_NONE, false);

        if (f == 1386)
        {
            SelfTestCheck(uiPanelFocused && uiDoc.elements.size() == 2u && uiRedoSteps.size() == 1u, "Ctrl+Z com o Editor de UI em foco desfaz na tela (não na cena)");
            UIEditorRedo();
            const bool saved = SaveUIEditor();
            std::string text;
            std::error_code error;
            SelfTestCheck(saved && !UIEditorDirty() && fs::exists(ToPath(project.ToAbsolute("Telas/Nova tela.vui")), error), "salvar a tela (.vui)");
            Vertex::GameObject* screen = SpawnAsset("Telas/Nova tela.vui", nullptr);
            SelfTestCheck(screen && screen->GetUIScreen() == "Telas/Nova tela.vui", "arrastar a tela para a cena cria o objeto com a Tela de UI");
            selfTestCount = scripts.GetErrorCount();
            StartPlay();
        }

        if (f == 1392)
        {
            std::string error;
            const bool shown = scripts.RunString("assert(UI.IsShown('Telas/Nova tela.vui'))", "autoteste", error);
            SelfTestCheck(IsPlaying() && shown && scripts.GetErrorCount() == selfTestCount, "no Play a tela aparece (UI.IsShown) sem erro");
            StopPlay();
        }

        // ---- Script Visual ----
        if (f == 1395)
        {
            std::string created;
            const bool made = CreateGraphAsset("Scripts", &created);
            if (made) OpenGraphEditorNow(created);
            SelfTestCheck(made && graphPath == created && graph.nodes.size() == 4u && graph.links.size() == 2u && showGraphEditor,
                          "novo script visual abre com um exemplo (Ao começar, A cada frame)");
            const int data = GraphAddNode("action.setData", 560.0f, 40.0f);
            graph.Find(data)->values["chave"] = "visual";
            graph.Find(data)->values["valor"] = "7";
            const std::string before = graph.SaveToString();
            graph.Link(2, "then", data, "in");
            GraphRecord("Ligar", before);
            SelfTestCheck(graphSelected == data && graphUndoSteps.size() == 2u && GraphDirty(), "adicionar e ligar um bloco");
        }

        if (f == 1398)
        {
            SelfTestCheck(graphCompiled.ok && graphCompiled.lua.find("Game.data[\"visual\"] = 7") != std::string::npos,
                          "o painel traduz para Lua na hora (sem erros)");
            const bool saved = SaveGraphEditor();
            Vertex::GameObject* cube = CreatePrimitive("cube");
            cube->SetName("Cubo visual");
            AssignScript(*cube, graphPath);
            SelfTestCheck(saved && !GraphDirty() && cube->GetScript() == graphPath, "salvar e ligar o script visual num objeto");
            selfTestY = cube->GetTransform().rotation.y;
            selfTestCount = scripts.GetErrorCount();
            StartPlay();
        }

        if (f == 1410)
        {
            std::string error;
            const bool ran = scripts.RunString("assert(Game.data.visual == 7)", "autoteste", error);
            const Vertex::GameObject* cube = scene.FindGameObject("Cubo visual");
            SelfTestCheck(IsPlaying() && ran && cube && cube->GetTransform().rotation.y != selfTestY && scripts.GetErrorCount() == selfTestCount,
                          "no Play o script visual roda: guardou o valor e girou o cubo");
            StopPlay();
        }

        // ---- Perfilador ----
        if (f == 1413)
        {
            showProfiler = true;
            panels.Focus("Profiler");
            StartPlay();
        }

        if (f == 1430)
        {
            const Vertex::Profiler& profiler = Vertex::Profiler::Get();
            bool physics = false, render = false, lua = false;
            for (const auto& section : profiler.Sections())
            {
                if (section.name == "Física" && section.calls > 0) physics = true;
                if (section.name == "Render da cena" && section.calls > 0) render = true;
                if (section.name == "Scripts (Lua)" && section.calls > 0) lua = true;
            }
            const VertexPanel* panel = panels.Find("Profiler");
            SelfTestCheck(profiler.IsEnabled() && profiler.FramesMeasured() >= 10 && physics && render && lua && panel && panel->IsOpen(),
                          "Perfilador no Play mede física, scripts e render por frame");
            StopPlay();
            showProfiler = false;
        }

        if (f == 1433)
        {
            SelfTestCheck(!Vertex::Profiler::Get().IsEnabled(), "fechar o Perfilador para de medir");
            showUIEditor = showGraphEditor = false;   // nao deixa abas por cima do Viewport nas preferencias
        }

        // ---- Ceu fisico, luz ambiente do ceu, sonda de luz, SSAO, LOD e impostores ----
        if (f == 1440)
        {
            NewScene();
            while (Vertex::RHI::Get().PopError() != 0) {}
            Vertex::SkySettings& sky = scene.GetSky();
            sky.mode = Vertex::SkyMode::Physical;
            sky.timeOfDay = 12.0f;
            sky.ambientFromSky = true;
            sky.drivesSun = true;
            scene.ApplySkyTime();
            scene.GetPostProcess().ssao = true;

            Vertex::GameObject* terrain = CreatePrimitive("terrain");
            Vertex::Terrain& t = terrain->GetTerrain();
            t.AddFoliageType(Vertex::Terrain::FoliageShape::Pine);
            t.foliageTypes.back().impostorDistance = 6.0f;
            for (int i = 0; i < 40; ++i)
            {
                Vertex::Terrain::FoliageInstance plant;
                plant.x = -25.0f + static_cast<float>(i % 8) * 6.0f;
                plant.z = -25.0f + static_cast<float>(i / 8) * 6.0f;
                plant.type = static_cast<std::uint8_t>(t.foliageTypes.size() - 1);
                t.foliage.push_back(plant);
            }
            t.TouchFoliage();

            Vertex::GameObject* far = CreatePrimitive("sphere");
            far->SetName("Esfera longe");
            far->GetTransform().position = Vertex::Vector3(0.0f, 1.0f, -20.0f);
            far->GetLod().enabled = true;
            far->GetLod().distance1 = 5.0f;
            far->GetLod().distance2 = 10.0f;

            Vertex::GameObject* probe = CreatePrimitive("lightprobe");
            probe->GetTransform().position = Vertex::Vector3(0.0f, 2.0f, 0.0f);
            Select(nullptr);

            focusAnimating = false;
            editorCamera.SetPosition(Vertex::Vector3(0.0f, 12.0f, 40.0f));
            editorCamera.LookAt(Vertex::Vector3(0.0f, 0.0f, 0.0f));
        }

        if (f == 1446)
        {
            Vertex::Vector3 sh[9];
            const bool ready = renderer.GetSkySH(sh);
            const Vertex::Vector3 up = Vertex::SkyModel::EvaluateSH(sh, Vertex::Vector3(0.0f, 1.0f, 0.0f));
            const Vertex::Vector3 down = Vertex::SkyModel::EvaluateSH(sh, Vertex::Vector3(0.0f, -1.0f, 0.0f));
            SelfTestCheck(ready && up.z > up.x && up.x + up.y + up.z > down.x + down.y + down.z,
                          "céu físico ao meio-dia: luz ambiente azulada e mais forte de cima");
            selfTestValue = up.x + up.y + up.z;
            const Vertex::GameObject* probe = scene.FindGameObject("Sonda de luz");
            SelfTestCheck(probe && probe->HasLightProbe() && probe->GetLightProbe().baked && probe->GetLightProbe().sh[0].Length() > 0.0f,
                          "sonda de luz nova é calculada sozinha (luz indireta do lugar)");
            SelfTestCheck(renderer.GetImpostorCount() > 0 && renderer.GetLastImpostorCount() > 0 && renderer.GetLastLodDraws() > 0,
                          "LOD: pinheiros longe viram impostores e a esfera longe usa a malha simplificada");
            int glErrors = 0;
            for (unsigned int e = Vertex::RHI::Get().PopError(); e != 0 && glErrors < 16; e = Vertex::RHI::Get().PopError())
            {
                ++glErrors;
                std::cout << "[autoteste] erro de OpenGL 0x" << std::hex << e << std::dec << "\n";
            }
            SelfTestCheck(glErrors == 0, "céu físico, nuvens, SSAO, sonda e impostores sem erro de OpenGL");
            scene.GetSky().timeOfDay = 0.5f;
            scene.ApplySkyTime();
        }

        if (f == 1452)
        {
            Vertex::Vector3 sh[9];
            renderer.GetSkySH(sh);
            const Vertex::Vector3 up = Vertex::SkyModel::EvaluateSH(sh, Vertex::Vector3(0.0f, 1.0f, 0.0f));
            SelfTestCheck(up.x + up.y + up.z < selfTestValue * 0.2f && scene.GetDirectionalLight().GetIntensity() < 0.5f,
                          "meia-noite: céu escuro, luz fraca da lua");
            bakeProbesRequested = true;
            lastProbesBaked = -1;
        }

        if (f == 1456)
        {
            SelfTestCheck(lastProbesBaked == 1 && !bakeProbesRequested, "Ferramentas > Calcular sondas de luz recalcula a sonda");
        }

        // ---- Reacoes (Quando... -> Fazer...) ----
        if (f == 1462)
        {
            NewScene();
            RefreshMechanicLibrary();
            const Vertex::MechanicInfo* door = nullptr;
            for (const Vertex::MechanicInfo& info : mechanicLibrary) if (info.name == "Porta") door = &info;
            Vertex::GameObject* porta = CreatePrimitive("cube");
            porta->SetName("PortaReacao");
            if (door) AddMechanic(*porta, *door);
            porta->GetMechanics()[0].params["abrirAoInteragir"] = false;
            Vertex::GameObject* luz = CreatePrimitive("pointlight");
            luz->SetName("LuzReacao");
            luz->SetActive(false);

            const auto suggestions = Vertex::Reactions::Suggest(*porta, scene, mechanicLibrary);
            const Vertex::Reactions::Suggestion* light = nullptr;
            for (const auto& sgt : suggestions) if (sgt.label.find("LuzReacao") != std::string::npos) light = &sgt;
            SelfTestCheck(door && suggestions.size() >= 4u && light, "Reações: sugestões pela Porta (acender a luz mais perto, som, trancada...)");
            if (light) porta->GetReactions().push_back(light->reaction);
            Vertex::Reaction start;
            start.when = "event.start";
            start.steps.push_back({ "action.addData", { { "chave", "reacaoInicio" }, { "quantidade", "1" } } });
            start.steps.push_back({ "action.message", { { "texto", "Começou!" } } });
            porta->GetReactions().push_back(start);
            Select(porta);
        }

        if (f == 1465)
        {
            StartPlay();
        }

        if (f == 1469)
        {
            std::string error;
            scripts.RunString("Scene.Find('PortaReacao'):Send('Abrir')", "autoteste", error);
        }

        if (f == 1472)
        {
            std::string error;
            const Vertex::GameObject* luz = scene.FindGameObject("LuzReacao");
            const bool data = scripts.RunString("assert(Game.data.reacaoInicio == 1)", "autoteste", error);
            SelfTestCheck(luz && luz->IsActive() && data, "Reações no Play: porta abriu → a luz acendeu; Ao começar → somou o valor");
            StopPlay();
        }

        if (f == 1475)
        {
            Vertex::GameObject* porta = scene.FindGameObject("PortaReacao");
            const bool opened = porta && OpenReactionsAsBlocks(*porta);
            const bool converted = opened && porta->GetReactions().empty() && porta->GetScript().find("_Reacoes.vgraph") != std::string::npos;
            const Vertex::CompileResult compiled = Vertex::CompileToLua(graph, "Teste");
            SelfTestCheck(converted && graph.nodes.size() >= 4u && compiled.ok && compiled.lua.find("OnWorldEvent") != std::string::npos,
                          "Reações → Abrir em blocos: vira um script visual que compila");
            showGraphEditor = false;
        }

        // ---- Linha do Tempo: gravar mexendo na cena, previa que volta, tocar no Play ----
        if (f == 1482)
        {
            NewScene();
            Vertex::GameObject* box = CreatePrimitive("cube");
            box->SetName("CaixaAnimada");
            box->GetTransform().position = Vertex::Vector3(1.0f, 0.5f, 0.0f);
            Select(box);
            showTimeline = true;
        }

        if (f == 1484)
        {
            Vertex::GameObject* box = scene.FindGameObject("CaixaAnimada");
            box->GetTimelines().push_back(Vertex::Timeline());
            box->GetTimelines()[0].name = "Subir";
            box->GetTimelines()[0].playOnStart = true;
            timelineOwner = box->GetId();
            timelineIndex = 0;
            StartTimelinePreview();
            timelineRecording = true;
            timelineView.time = 2.0f;
            timelineRecorded = 0;
        }

        if (f == 1486)
        {
            // "Mexer na cena" com o Gravar ligado (como o gizmo faz).
            scene.FindGameObject("CaixaAnimada")->GetTransform().position = Vertex::Vector3(1.0f, 4.5f, 0.0f);
        }

        if (f == 1488)
        {
            Vertex::GameObject* box = scene.FindGameObject("CaixaAnimada");
            const Vertex::TimelineTrack* track = box->GetTimelines()[0].FindTrack("", Vertex::TimelineProperty::Position);
            SelfTestCheck(track && track->keys.size() == 2u && track->keys[0].time == 0.0f && std::fabs(track->keys[0].value.y - 0.5f) < 1e-4f &&
                              std::fabs(track->keys[1].time - 2.0f) < 1e-4f && std::fabs(track->keys[1].value.y - 4.5f) < 1e-4f && timelineRecorded > 0,
                          "Linha do Tempo: Gravar + mover o objeto cria os quadros (de onde estava até a agulha)");
            timelineRecording = false;
            timelineView.time = 1.0f;
        }

        if (f == 1490)
        {
            const float y = scene.FindGameObject("CaixaAnimada")->GetTransform().position.y;
            SelfTestCheck(y > 1.0f && y < 4.0f, "Linha do Tempo: arrastar a agulha mostra a cena naquela hora");
            StopTimelinePreview();
            const float back = scene.FindGameObject("CaixaAnimada")->GetTransform().position.y;
            SelfTestCheck(std::fabs(back - 0.5f) < 1e-4f && !timelinePreview, "Linha do Tempo: parar devolve a cena como era (nada estragado)");
            StartPlay();
        }

        if (f == 1497)
        {
            // Tocar ao começar: no Play a caixa ja subiu um pouco.
            const float y = scene.FindGameObject("CaixaAnimada")->GetTransform().position.y;
            SelfTestCheck(y > 0.6f, "Linha do Tempo no Play: \"Tocar ao começar\" anima o objeto");
            StopPlay();
            showTimeline = false;
        }

        // ---- Salvamento automatico e recuperacao depois de uma "queda" ----
        if (f == 1500)
        {
            NewScene();
            Vertex::GameObject* box = CreatePrimitive("cube");
            box->SetName("SalvoSozinho");
            MarkDirty();
            const bool wrote = AutosaveNow();
            SelfTestCheck(wrote && fs::exists(ToPath(Autosave::Folder(project.root) + "/_cena_nova.vscene")) && fs::exists(ToPath(Autosave::LockPath(project.root))),
                          "Salvamento automático: cena com alterações vai para .vertex/autosave (com session.lock)");
        }

        if (f == 1502)
        {
            // "Queda": o editor some sem fechar a sessao; o projeto e aberto de novo.
            autosave.EndSession(false);
            OpenProject(project.root);
            SelfTestCheck(openRecoveryPopup && recoveryEntries.size() == 1u && recoveryEntries[0].scene.empty() && !scene.FindGameObject("SalvoSozinho"),
                          "Recuperação: ao reabrir depois de uma queda o editor oferece a cópia automática");
        }

        if (f == 1506)
        {
            SelfTestCheck(ImGui::IsPopupOpen("recuperarAutosave"),
                          "Recuperação: janela \"Recuperar trabalho não salvo\" aberta");
            const bool recovered = !recoveryEntries.empty() && RecoverScene(recoveryEntries[0]);
            SelfTestCheck(recovered && scene.FindGameObject("SalvoSozinho") && dirty && scenePath.empty(),
                          "Recuperação: Recuperar devolve a cena (com alterações por salvar)");
        }

        if (f == 1508)
        {
            SelfTestCheck(!ImGui::IsPopupOpen("recuperarAutosave"), "Recuperação: a janela fecha");
            autosave.RemoveAll();
            const float saved = settings.autosaveMinutes;
            settings.autosaveMinutes = 1.0f;
            UpdateAutosave(30.0f);
            const bool early = fs::exists(ToPath(Autosave::Folder(project.root) + "/_cena_nova.vscene"));
            UpdateAutosave(31.0f);
            const bool onTime = fs::exists(ToPath(Autosave::Folder(project.root) + "/_cena_nova.vscene"));
            settings.autosaveMinutes = saved;
            SelfTestCheck(!early && onTime, "Salvamento automático: grava sozinho quando chega a hora (1 minuto)");
        }

        if (f == 1510)
        {
            const bool saved = SaveSceneAs("Scenes/recuperada.vscene");
            SelfTestCheck(saved && !dirty && !fs::exists(ToPath(Autosave::Folder(project.root) + "/_cena_nova.vscene")) && Autosave::FindRecoverable(project.root).empty(),
                          "Salvamento automático: salvar de verdade apaga a cópia");
            // No Play com alteracoes: a copia e a cena de antes do Play.
            scene.FindGameObject("SalvoSozinho")->SetName("AntesDoPlay");
            MarkDirty();
            StartPlay();
            scene.FindGameObject("AntesDoPlay")->SetName("MudouNoPlay");
            const bool wrote = AutosaveNow();
            std::ifstream copy(ToPath(Autosave::Folder(project.root) + "/Scenes_recuperada.vscene"), std::ios::binary);
            const std::string text((std::istreambuf_iterator<char>(copy)), std::istreambuf_iterator<char>());
            SelfTestCheck(wrote && text.find("AntesDoPlay") != std::string::npos && text.find("MudouNoPlay") == std::string::npos,
                          "Salvamento automático no Play: grava a cena de antes do Play");
            StopPlay();
            SaveScene();
        }

        // ---- Modelos novos (mundo aberto, fisica, materiais) e os guias do Aprender ----
        if (f == 1514)
        {
            std::error_code fsError;
            const std::filesystem::path temp = std::filesystem::temp_directory_path() / "vertex_modelos_autoteste2";
            std::filesystem::remove_all(temp, fsError);
            std::filesystem::create_directories(temp, fsError);
            const std::vector<ProjectTemplate>& templates = ProjectTemplates();
            int good = 0;
            std::string problems;

            for (int i = 1; i < static_cast<int>(templates.size()); ++i)
            {
                EditorProject created;
                std::string error;
                const std::string name = "Modelo" + std::to_string(i);
                bool ok = EditorProject::Create(temp.string(), name, created, error) && ApplyProjectTemplate(created, i, error);
                ok = ok && std::filesystem::exists(ToPath(created.ToAbsolute(created.startScene)));

                // Tudo o que a cena usa veio junto (nada faltando).
                ExportOptions options;
                options.projectRoot = created.root;
                const char* base = Vertex::FileSystem::BasePath();
                options.engineFolder = base ? base : "";
                std::vector<std::string> missing;
                if (ok) CollectGameFiles(options, missing);
                ok = ok && missing.empty();
                if (ok) ++good;
                else problems += std::string(" ") + templates[static_cast<size_t>(i)].name + (missing.empty() ? " (" + error + ")" : " (falta " + missing[0] + ")");
            }

            std::filesystem::remove_all(temp, fsError);
            SelfTestCheck(good == static_cast<int>(templates.size()) - 1 && templates.size() >= 8u,
                          ("modelos de projeto: todos criam o projeto com a cena inicial e nada faltando" + problems).c_str());

            const bool opened = OpenGuide("Tutorial.md");
            SelfTestCheck(opened && showGuide && guideDoc.title.find("primeiro jogo") != std::string::npos && guideDoc.Headings().size() >= 10u,
                          "Aprender: o tutorial abre dentro do editor");
        }

        if (f == 1517)
        {
            // Desenhou o guia: os blocos ganharam posicao; o link para outro guia abre.
            const bool drawn = !guideHeadingY.empty() && guideHeadingY.back() > 1000.0f;
            const bool linked = OpenGuide("docs/Reacoes.md#exemplo");
            SelfTestCheck(drawn && linked && guideFile == "Reacoes.md", "Aprender: o guia é desenhado e os links levam a outro guia");
            int jumpTo = guideDoc.Headings().size() > 2 ? guideDoc.Headings()[2] : 0;
            guideJump = jumpTo;
            selfTestValue = static_cast<float>(jumpTo);
        }

        if (f == 1520)
        {
            SelfTestCheck(guideJump == -1, "Aprender: \"Ir para\" rola até o título");
            showGuide = false;
        }

        // ---- Modo toque: gestos de dedo (eventos de verdade do SDL, como no celular) ----
        auto finger = [this](Uint32 type, SDL_FingerID id, float x, float y, bool mouse)
        {
            int w = 0, h = 0;
            SDL_GetWindowSize(window, &w, &h);
            SDL_Event e{};
            e.type = type;
            e.tfinger.touchID = 77;
            e.tfinger.fingerID = id;
            e.tfinger.x = x / static_cast<float>(w);
            e.tfinger.y = y / static_cast<float>(h);
            e.tfinger.windowID = SDL_GetWindowID(window);
            SDL_PushEvent(&e);
            if (!mouse) return;
            // O SDL transforma o 1o dedo em mouse (which = SDL_TOUCH_MOUSEID).
            SDL_Event m{};
            if (type == SDL_EVENT_FINGER_MOTION)
            {
                m.type = SDL_EVENT_MOUSE_MOTION;
                m.motion.which = SDL_TOUCH_MOUSEID;
                m.motion.windowID = SDL_GetWindowID(window);
                m.motion.x = x;
                m.motion.y = y;
                m.motion.state = SDL_BUTTON_LMASK;
            }
            else
            {
                SDL_Event move{};
                move.type = SDL_EVENT_MOUSE_MOTION;
                move.motion.which = SDL_TOUCH_MOUSEID;
                move.motion.windowID = SDL_GetWindowID(window);
                move.motion.x = x;
                move.motion.y = y;
                SDL_PushEvent(&move);
                m.type = type == SDL_EVENT_FINGER_DOWN ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
                m.button.which = SDL_TOUCH_MOUSEID;
                m.button.windowID = SDL_GetWindowID(window);
                m.button.button = SDL_BUTTON_LEFT;
                m.button.down = type == SDL_EVENT_FINGER_DOWN;
                m.button.clicks = 1;
                m.button.x = x;
                m.button.y = y;
            }
            SDL_PushEvent(&m);
        };
        // A lista do Console (janela filha "mensagens").
        auto consoleList = [this]() -> ImGuiWindow*
        {
            const VertexPanel* console = panels.Find("Console");
            ImGuiWindow* parent = console ? ImGui::FindWindowByName(console->WindowName().c_str()) : nullptr;
            for (ImGuiWindow* w : ImGui::GetCurrentContext()->Windows)
                if (parent && w->ParentWindow == parent && std::strstr(w->Name, "mensagens")) return w;
            return nullptr;
        };
        const float cx = viewX + viewWidth * 0.5f;
        const float cy = viewY + viewHeight * 0.5f;

        if (f == 1524)
        {
            SetTouchUI(true);
            touch.longPressTime = 0.08;   // o autoteste nao espera meio segundo
            Select(nullptr);
            SelfTestCheck(touchUI && ImGui::GetStyle().TouchExtraPadding.x > 0.0f && ImGui::GetIO().ConfigWindowsMoveFromTitleBarOnly,
                          "Modo toque: interface maior e arrastar no painel nao move a janela");
            selfTestValue = editorCamera.GetRotation().y;
            finger(SDL_EVENT_FINGER_DOWN, 1, cx, cy, true);
        }

        if (f >= 1525 && f <= 1529) finger(SDL_EVENT_FINGER_MOTION, 1, cx + 8.0f + 25.0f * static_cast<float>(f - 1524), cy, true);
        if (f == 1530) finger(SDL_EVENT_FINGER_UP, 1, cx + 133.0f, cy, true);

        if (f == 1532)
        {
            const float turned = editorCamera.GetRotation().y - selfTestValue;
            SelfTestCheck(std::fabs(turned) > 0.1f && GetSelected() == nullptr, "Modo toque: 1 dedo arrastando gira a câmera (e não seleciona nada)");
            selfTestVector = editorCamera.GetPosition();
            selfTestValue = orbitDistance;
            finger(SDL_EVENT_FINGER_DOWN, 1, cx - 40.0f, cy, true);
            finger(SDL_EVENT_FINGER_DOWN, 2, cx + 40.0f, cy, false);
        }

        if (f >= 1533 && f <= 1536)
        {
            const float d = 40.0f + 20.0f * static_cast<float>(f - 1532);
            finger(SDL_EVENT_FINGER_MOTION, 1, cx - d, cy + 6.0f * static_cast<float>(f - 1532), true);
            finger(SDL_EVENT_FINGER_MOTION, 2, cx + d, cy + 6.0f * static_cast<float>(f - 1532), false);
        }

        if (f == 1537)
        {
            finger(SDL_EVENT_FINGER_UP, 2, cx + 120.0f, cy + 24.0f, false);
            finger(SDL_EVENT_FINGER_UP, 1, cx - 120.0f, cy + 24.0f, true);
        }

        if (f == 1539)
        {
            const Vertex::Vector3 moved = editorCamera.GetPosition() - selfTestVector;
            SelfTestCheck(moved.Dot(editorCamera.GetForward()) > 0.05f && orbitDistance < selfTestValue && GetSelected() == nullptr,
                          "Modo toque: 2 dedos abrindo aproximam (pinça) e soltar não seleciona");
            finger(SDL_EVENT_FINGER_DOWN, 1, cx, cy, true);   // segurar parado
        }

        if (f == 1546)
        {
            SelfTestCheck(ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel),
                          "Modo toque: segurar o dedo na cena abre o menu (como o botão direito)");
            finger(SDL_EVENT_FINGER_UP, 1, cx, cy, true);
        }

        if (f == 1548)
        {
            ImGui::ClosePopupsExceptModals();
            SelfTestCheck(GetSelected() == nullptr && !touchSuppressClick, "Modo toque: soltar depois de segurar não vira clique");
            // Celular em pe: a cena em cima, os paineis em abas embaixo.
            SDL_SetWindowSize(window, 540, 1000);
        }

        if (f == 1554)
        {
            const VertexPanel* hierarchy = panels.Find("Hierarchy");
            const VertexPanel* inspector = panels.Find("Inspector");
            const VertexPanel* scenePanel = panels.Find("SceneView");
            ImGuiWindow* wh = hierarchy ? ImGui::FindWindowByName(hierarchy->WindowName().c_str()) : nullptr;
            ImGuiWindow* wi = inspector ? ImGui::FindWindowByName(inspector->WindowName().c_str()) : nullptr;
            ImGuiWindow* ws = scenePanel ? ImGui::FindWindowByName(scenePanel->WindowName().c_str()) : nullptr;
            const bool tabs = wh && wi && ws && wh->DockNode && wh->DockNode == wi->DockNode && ws->DockNode != wh->DockNode;
            const bool sceneOnTop = ws && wh && ws->Pos.y < wh->Pos.y;
            SelfTestCheck(PhoneLayout() && lastLayoutKey == 2 && tabs && sceneOnTop, "Modo toque: celular em pé = cena em cima e um painel por vez (abas) embaixo");
            panels.Focus("Console");
        }

        if (f == 1557)
        {
            // Rolar o Console arrastando o dedo (sem barra de rolagem).
            ImGuiWindow* wc = consoleList();
            selfTestValue = wc ? wc->Scroll.y : -1.0f;
            const float x = wc ? wc->Pos.x + wc->Size.x * 0.5f : 0.0f;
            const float y = wc ? wc->Pos.y + wc->Size.y * 0.6f : 0.0f;
            selfTestVector = Vertex::Vector3(x, y, 0.0f);
            finger(SDL_EVENT_FINGER_DOWN, 1, x, y, true);
        }

        if (f >= 1558 && f <= 1562) finger(SDL_EVENT_FINGER_MOTION, 1, selfTestVector.x, selfTestVector.y + 14.0f + 30.0f * static_cast<float>(f - 1557), true);
        if (f == 1563) finger(SDL_EVENT_FINGER_UP, 1, selfTestVector.x, selfTestVector.y + 170.0f, true);

        if (f == 1565)
        {
            ImGuiWindow* wc = consoleList();
            SelfTestCheck(wc && selfTestValue >= 0.0f && wc->Scroll.y < selfTestValue - 20.0f, "Modo toque: arrastar o dedo rola a lista (Console)");
            SDL_SetWindowSize(window, options.width, options.height);
        }

        if (f == 1570)
        {
            SelfTestCheck(lastLayoutKey == 0 && !PhoneLayout(), "Modo toque: janela grande volta ao arranjo de PC");
            SetTouchUI(false);
            touch.longPressTime = 0.5;
            SelfTestCheck(!touchUI && ImGui::GetStyle().TouchExtraPadding.x == 0.0f, "Modo toque: desligado volta ao normal");
        }

        if (f == 1574)
        {
            std::cout << "[autoteste] " << (selfTestChecks - selfTestFailures) << " de " << selfTestChecks << " verificacoes ok\n";
            running = false;
        }
    }
}
