#include "Engine.h"
#include "../RHI/RHI.h"

#include <SDL3_image/SDL_image.h>

#include "../Renderer/Camera.h"
#include "FileSystem.h"
#include "GameManifest.h"
#include "../Rendering/Mesh.h"
#include "../Scenes/StandardBehaviors.h"

#include <imgui.h>

#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>

#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <iostream>
#include <memory>
#include <string>

Engine::Engine()
    : window(nullptr),
      selectedObjectId(0),
      showImGuiDemo(false),
      vsyncEnabled(true),
      sdlInitialized(false),
      running(false),
      frameCount(0),
      screenshotCounter(0),
      titleTimer(0.0f),
      titleFrames(0),
      currentFps(0.0f),
      demoFont(nullptr),
      demoFontBig(nullptr),
      demoHudVisible(true),
      demoMessageTime(0.0f)
{
    scenePathBuffer.fill('\0');
}

Engine::~Engine()
{
    Shutdown();
}

bool Engine::Initialize(const EngineConfig& newConfig)
{
    config = newConfig;

    std::cout << "Inicializando Vertex Engine...\n";

    // GAMEPAD: liga o suporte a controles (Xbox, PlayStation...).
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD))
    {
        std::cerr << "Erro ao iniciar SDL3: " << SDL_GetError() << "\n";
        return false;
    }

    sdlInitialized = true;

    // Qualquer falha daqui pra frente: Shutdown() limpa o que foi criado.
    if (!CreateWindowAndContext())
    {
        Shutdown();
        return false;
    }

    renderer.SetVSync(config.vsync);
    renderer.SetDebugDrawColliders(config.debugColliders);

    // Interface 2D e audio nao sao essenciais: se falharem, o jogo
    // continua (sem texto / sem som).
    if (!ui.Initialize())
    {
        std::cerr << "Aviso: interface 2D indisponivel.\n";
    }

    if (config.audio)
    {
        audio.Initialize();
        audio.SetMasterVolume(config.settings.masterVolume);
    }

    // Ferramentas de depuracao (F1). Tambem opcional. O jogo exportado nao tem.
    if (!config.playerMode && debugUI.Initialize(window, renderer.GetGLContext()))
    {
        debugUI.SetVisible(config.showTools);
    }

    vsyncEnabled = config.vsync;
    demoHudVisible = config.settings.showHud;

    RegisterDemoBehaviors();

    // A musica e os sons da demo nao vao para um jogo exportado.
    if (!config.playerMode)
    {
        SetupDemoAssets();
    }

    // Scripts Lua: tem que estar pronto antes de abrir a primeira cena.
    {
        scriptFont = LoadFont("Assets/Fonts/DejaVuSans.ttf", 32.0f);

        Vertex::ScriptServices services;
        services.input = &input;
        services.audio = &audio;
        services.ui = &ui;
        services.font = scriptFont;
        services.assets = &assets;
        services.viewSize = [this](float& width, float& height)
        {
            int w = 0, h = 0;
            renderer.GetDrawableSize(w, h);
            width = static_cast<float>(w);
            height = static_cast<float>(h);
        };
        services.mousePosition = [this](float& x, float& y)
        {
            // Mouse vem em pontos da janela; a interface usa pixels reais.
            int windowWidth = 0, windowHeight = 0, pixelWidth = 0, pixelHeight = 0;
            SDL_GetWindowSize(window, &windowWidth, &windowHeight);
            renderer.GetDrawableSize(pixelWidth, pixelHeight);
            const float scale = windowWidth > 0 ? static_cast<float>(pixelWidth) / static_cast<float>(windowWidth) : 1.0f;
            x = input.GetMouseX() * scale;
            y = input.GetMouseY() * scale;
        };
        services.loadScene = [this](const std::string& path) { ChangeScene(path); };
        services.quit = [this]() { Quit(); };

        // Saves: pasta de dados do usuario (no Windows, %APPDATA%\VertexGames\<jogo>\saves).
        std::string saveFolder = config.saveFolder;

        if (saveFolder.empty())
        {
            if (char* pref = SDL_GetPrefPath("VertexGames", Vertex::GameManifest::SafeFileName(config.title).c_str()))
            {
                saveFolder = std::string(pref) + "saves";
                SDL_free(pref);
            }
        }

        services.saveFolder = [saveFolder]() { return saveFolder; };

        services.setFullscreen = [this](bool fullscreen) { SDL_SetWindowFullscreen(window, fullscreen); };
        services.isFullscreen = [this]() { return (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0; };

        scripts.Initialize(scene, services);
    }

    // Cena inicial: o arquivo, ou a de exemplo montada pelo codigo.
    const bool useFile = config.modelPath.empty() && config.exportDemoPath.empty() && !config.scenePath.empty();

    // Jogo exportado: a cena inicial abre pela tela de carregamento.
    std::string startText;

    if (config.playerMode && useFile && Vertex::FileSystem::ReadTextFile(config.scenePath, startText))
    {
        ChangeScene(config.scenePath);
    }
    else if (!useFile || !LoadScene(config.scenePath))
    {
        if (config.playerMode)
        {
            const std::string message = "Nao foi possivel abrir a cena inicial do jogo:\n" + config.scenePath;
            std::cerr << message << "\n";
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, config.title.c_str(), message.c_str(), window);
            Shutdown();
            return false;
        }

        if (useFile)
        {
            std::cerr << "Aviso: usando a cena de exemplo montada pelo codigo.\n";
        }

        CreateDemoScene();
    }

    if (!config.exportDemoPath.empty())
    {
        Vertex::SceneSerializer::SaveScene(scene, config.exportDemoPath);
    }

    if (!scene.InitializeRenderer(renderer))
    {
        std::cerr << "Erro ao enviar a cena para a GPU.\n";
        Shutdown();
        return false;
    }

    running = true;

    std::cout << "Scene criada. GameObjects: " << scene.GetGameObjectCount() << "\n"
              << "Vertex Engine inicializado!\n";

    if (config.playerMode)
    {
        return true; // jogo exportado: sem a lista de teclas da demo
    }

    std::cout << "Controles: botao direito + mouse = olhar | WASD = mover | E/Q = subir/descer\n"
              << "           Shift = rapido | rodinha = velocidade | F11 = tela cheia\n"
              << "           F12 = screenshot | Esc = sair\n"
              << "Fisica:    F = arremessar bola | clique esquerdo = empurrar objeto\n"
              << "           F3 = mostrar colisores | M = musica | H = esconder textos\n"
              << "Cenas:     F5 = salvar rapido | F9 = carregar rapido | 1/2 = trocar de cena | P = prefab\n"
              << "Outros:    F1 = ferramentas (janelas encaixaveis; G/R/T = mover/girar/escalar o selecionado)\n";

    return true;
}

bool Engine::CreateWindowAndContext()
{
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;

    if (config.fullscreen)
    {
        flags |= SDL_WINDOW_FULLSCREEN;
    }

    // Janela + renderer: tenta o Vulkan e, se nao der, abre com OpenGL.
    window = renderer.CreateWindowAndDevice(config.title.c_str(), config.width, config.height, flags,
                                            Vertex::RHI::ApplyEnvironment(config.graphics));

    if (!window)
    {
        std::cerr << "Erro ao abrir a janela: nenhum backend grafico funcionou.\n";
        return false;
    }

    // Icone da janela (e da barra de tarefas).
    if (!config.iconPath.empty())
    {
        if (SDL_Surface* icon = IMG_Load(Vertex::FileSystem::ResolvePath(config.iconPath).c_str()))
        {
            SDL_SetWindowIcon(window, icon);
            SDL_DestroySurface(icon);
        }
        else
        {
            std::cerr << "Aviso: icone nao carregado (" << config.iconPath << "): " << SDL_GetError() << "\n";
        }
    }

    return true;
}

Texture* Engine::LoadTexture(const std::string& path, bool srgb)
{
    return assets.LoadTexture(path, srgb);
}

Texture* Engine::LoadTextureFromMemory(
    const std::string& name,
    const unsigned char* data,
    size_t size,
    bool srgb
)
{
    return assets.LoadTextureFromMemory(name, data, size, srgb);
}

Vertex::Font* Engine::LoadFont(const std::string& path, float pixelHeight)
{
    const std::string key = path + "@" + std::to_string(static_cast<int>(pixelHeight * 10.0f));

    auto it = fonts.find(key);

    if (it != fonts.end())
    {
        return it->second.get();
    }

    auto font = std::make_unique<Vertex::Font>();

    if (!font->LoadFromFile(path.c_str(), pixelHeight))
    {
        return nullptr;
    }

    Vertex::Font* result = font.get();
    fonts.emplace(key, std::move(font));

    return result;
}

const Vertex::Model* Engine::LoadModel(const std::string& path)
{
    return assets.LoadModel(path);
}

Vertex::GameObject* Engine::SpawnModel(const std::string& path, const char* name)
{
    return assets.SpawnModel(scene, path, name);
}

void Engine::RegisterDemoBehaviors()
{
    // Comportamentos das cenas de exemplo (o editor registra os mesmos).
    Vertex::BehaviorContext context;
    context.audio = &audio;
    context.showMessage = [this](const std::string& text) { ShowDemoMessage(text); };

    Vertex::RegisterStandardBehaviors(scene, context);
}

void Engine::SetupDemoAssets()
{
    // Fontes e sons da demo: valem para qualquer cena.
    demoFont = LoadFont("Assets/Fonts/DejaVuSans.ttf", 18.0f);
    demoFontBig = LoadFont("Assets/Fonts/DejaVuSans-Bold.ttf", 40.0f);

    // Carrega os efeitos agora para nao engasgar no primeiro uso.
    audio.Preload("Assets/Sounds/bounce.wav");
    audio.Preload("Assets/Sounds/coin.wav");
    audio.Preload("Assets/Sounds/throw.wav");

    audio.PlayMusic("Assets/Sounds/music.wav", config.settings.musicVolume);

    if (!config.settings.musicOn)
    {
        audio.SetMusicPaused(true);
    }
}

void Engine::CreateDemoScene()
{
    /*
        ============================================================
        CENA DE EXEMPLO montada pelo codigo.

        Normalmente a engine abre Assets/Scenes/demo.vscene, que foi
        gerada a partir desta funcao (--export-demo). Ela continua aqui
        como exemplo de montar uma cena em C++ e como reserva caso o
        arquivo nao exista.
        ============================================================
    */
    scripts.Stop();
    scene.Clear();
    currentScenePath.clear();

    // ---------------- Camera ----------------
    Vertex::Camera& camera = scene.GetCamera();
    camera.SetPosition(Vertex::Vector3(0.0f, 4.0f, 9.0f));
    camera.LookAt(Vertex::Vector3(0.0f, 1.0f, 0.0f));
    camera.SetFOV(60.0f);
    camera.SetNearPlane(0.1f);
    camera.SetFarPlane(500.0f);

    // ---------------- Luz e ambiente ----------------
    Vertex::DirectionalLight& sun = scene.GetDirectionalLight();
    sun.SetDirection(Vertex::Vector3(0.6f, -1.0f, -0.45f)); // raios descendo da esquerda/frente
    sun.SetColor(Vertex::Vector3(1.0f, 0.95f, 0.88f));
    sun.SetIntensity(2.4f);

    scene.SetAmbientColor(Vertex::Vector3(0.30f, 0.36f, 0.45f));
    scene.SetBackgroundColor(Vertex::Vector3(0.38f, 0.48f, 0.62f));
    scene.SetShadowArea(Vertex::Vector3(0.0f, 0.0f, 0.0f), 12.0f);
    scene.GetPhysics().SetGravity(Vertex::Vector3(0.0f, -9.81f, 0.0f));

    // ---------------- Chao ----------------
    Vertex::GameObject& floor = scene.CreateGameObject("Floor");
    floor.SetPrimitive(Vertex::MeshSource::Plane(24.0f));
    floor.GetMaterial().SetBaseColor(Vertex::Vector3(0.32f, 0.33f, 0.35f));
    floor.GetMaterial().SetRoughness(0.9f);

    // Colisor: caixa de 1 de espessura logo abaixo do plano. Sem
    // SetBodyType o corpo e Static (nao se move).
    floor.SetBoxCollider(Vertex::Vector3(12.0f, 0.5f, 12.0f), Vertex::Vector3(0.0f, -0.5f, 0.0f));

    // ---------------- Centro da cena ----------------
    Vertex::GameObject* viewed = nullptr;

    if (!config.modelPath.empty())
    {
        // Modo visualizador: --model arquivo.obj
        viewed = SpawnModel(config.modelPath, "ViewedModel");

        if (!viewed)
        {
            std::cerr << "Aviso: nao foi possivel carregar " << config.modelPath << "\n";
        }
    }

    if (viewed)
    {
        // Ajusta o modelo para ~3 unidades e apoia a base no chao.
        const Vertex::Model* model = LoadModel(config.modelPath);
        const Vertex::Vector3 size = model->GetSize();
        const Vertex::Vector3 center = model->GetCenter();

        const float largest = std::max(size.x, std::max(size.y, size.z));
        const float scale = largest > 0.0f ? 3.0f / largest : 1.0f;

        viewed->GetTransform().SetScale(Vertex::Vector3(scale, scale, scale));
        viewed->GetTransform().SetPosition(Vertex::Vector3(
            -center.x * scale,
            -model->boundsMin.y * scale,
            -center.z * scale));

        viewed->SetBoxCollider(size * 0.5f, center);
    }
    else
    {
        // Cubo com textura
        Vertex::GameObject& cube = scene.CreateGameObject("Cube");
        cube.SetPrimitive(Vertex::MeshSource::Cube());
        cube.GetTransform().SetPosition(Vertex::Vector3(0.0f, 1.0f, 0.0f));
        cube.FitBoxColliderToMesh(); // colisor do tamanho exato da malha
        cube.GetMaterial().SetRoughness(0.6f);

        if (Texture* texture = LoadTexture("Assets/Textures/test.png"))
        {
            cube.GetMaterial().SetTexture(texture);
        }
        else
        {
            std::cerr << "Aviso: textura nao encontrada, usando so a cor.\n";
            cube.GetMaterial().SetBaseColor(Vertex::Vector3(0.9f, 0.5f, 0.2f));
        }
    }

    // ---------------- Esfera metalica que cai e quica ----------------
    Vertex::GameObject& sphere = scene.CreateGameObject("Sphere");
    sphere.SetPrimitive(Vertex::MeshSource::Sphere(48, 24));
    sphere.GetTransform().SetPosition(Vertex::Vector3(-3.2f, 5.0f, 0.5f));
    sphere.GetMaterial().SetBaseColor(Vertex::Vector3(0.95f, 0.75f, 0.3f));
    sphere.GetMaterial().SetMetallic(1.0f);
    sphere.GetMaterial().SetRoughness(0.25f);

    sphere.SetSphereCollider(1.0f);
    sphere.SetBodyType(Vertex::BodyType::Dynamic);
    sphere.GetBody().mass = 5.0f;
    sphere.GetBody().restitution = 0.6f;

    // Comportamento com nome: vai para o arquivo junto com as propriedades.
    sphere.SetProperty("volume", 1.0f);
    sphere.SetProperty("pitch", 0.8f);
    scene.AddBehavior(sphere, "ImpactSound");

    // ---------------- Pilha de caixotes ----------------
    for (int i = 0; i < 4; ++i)
    {
        Vertex::GameObject& crate = scene.CreateGameObject("Crate");
        crate.SetPrimitive(Vertex::MeshSource::Cube());
        crate.GetTransform().SetScale(Vertex::Vector3(0.4f, 0.4f, 0.4f));
        crate.GetTransform().SetPosition(Vertex::Vector3(-4.6f, 0.4f + 0.85f * static_cast<float>(i), 3.0f));
        crate.GetMaterial().SetBaseColor(Vertex::Vector3(0.75f, 0.52f, 0.28f));
        crate.GetMaterial().SetRoughness(0.8f);

        crate.FitBoxColliderToMesh();
        crate.SetBodyType(Vertex::BodyType::Dynamic);

        crate.SetProperty("volume", 0.5f);
        crate.SetProperty("pitch", 1.3f);
        scene.AddBehavior(crate, "ImpactSound");
    }

    // ---------------- Objeto que orbita (Kinematic) ----------------
    Vertex::GameObject& orbiter = scene.CreateGameObject("Orbiter");
    orbiter.SetPrimitive(Vertex::MeshSource::Cube());
    orbiter.GetTransform().SetScale(Vertex::Vector3(0.35f, 0.35f, 0.35f));
    orbiter.GetMaterial().SetBaseColor(Vertex::Vector3(0.85f, 0.15f, 0.12f));
    orbiter.GetMaterial().SetRoughness(0.4f);

    // Kinematic: quem move e o comportamento; ele empurra os corpos
    // Dynamic que encontrar mas nada o empurra.
    orbiter.FitBoxColliderToMesh();
    orbiter.SetBodyType(Vertex::BodyType::Kinematic);

    orbiter.SetProperty("radius", 3.0f);
    orbiter.SetProperty("phase", 2.5f);
    scene.AddBehavior(orbiter, "Orbiter");

    // ---------------- Modelos .obj ----------------
    // Casa: 3 materiais, entao vira um objeto "House" com 3 filhos.
    if (Vertex::GameObject* house = SpawnModel("Assets/Models/house.obj", "House"))
    {
        house->GetTransform().SetPosition(Vertex::Vector3(4.2f, 0.0f, -2.0f));
        house->GetTransform().SetRotation(Vertex::Vector3(0.0f, Vertex::Radians(-30.0f), 0.0f));

        if (const Vertex::Model* model = LoadModel("Assets/Models/house.obj"))
        {
            house->SetBoxCollider(model->GetSize() * 0.5f, model->GetCenter());
        }
    }

    // Torus com textura do .mtl. Gatilho: nao bloqueia, so avisa.
    if (Vertex::GameObject* torus = SpawnModel("Assets/Models/torus.obj", "Torus"))
    {
        torus->GetTransform().SetPosition(Vertex::Vector3(1.6f, 1.1f, 4.0f));
        torus->GetTransform().SetScale(Vertex::Vector3(0.7f, 0.7f, 0.7f));
        torus->SetRotationSpeed(Vertex::Vector3(0.7f, 0.4f, 0.0f));

        torus->FitSphereColliderToMesh();
        torus->SetTrigger(true);

        scene.AddBehavior(*torus, "TriggerFeedback");
    }

    // ---------------- Modelos glTF ----------------
    if (Vertex::GameObject* robot = SpawnModel("Assets/Models/robot.glb", "Robot"))
    {
        robot->GetTransform().SetPosition(Vertex::Vector3(-1.4f, 0.0f, 3.4f));
        robot->GetTransform().SetRotation(Vertex::Vector3(0.0f, Vertex::Radians(15.0f), 0.0f));

        if (const Vertex::Model* model = LoadModel("Assets/Models/robot.glb"))
        {
            robot->SetBoxCollider(model->GetSize() * 0.5f, model->GetCenter());
        }
    }

    if (Vertex::GameObject* crate = SpawnModel("Assets/Models/crate.gltf", "GltfCrate"))
    {
        crate->GetTransform().SetPosition(Vertex::Vector3(4.2f, 0.5f, 2.6f));
        crate->FitBoxColliderToMesh();
        crate->SetBodyType(Vertex::BodyType::Dynamic);
        scene.AddBehavior(*crate, "ImpactSound");
    }

    OnSceneChanged();
}

void Engine::OnSceneChanged()
{
    // Ponteiros e selecoes da cena anterior nao valem mais.
    demoBalls.clear();
    selectedObjectId = 0;

    std::snprintf(scenePathBuffer.data(), scenePathBuffer.size(), "%s",
                  currentScenePath.empty() ? "Assets/Scenes/minha_cena.vscene" : currentScenePath.c_str());

    // Scripts da cena nova: Start em todos.
    scripts.Start();
}

bool Engine::WriteWithProjectCopy(const std::string& path, const std::function<bool(const std::string&)>& write)
{
    namespace fs = std::filesystem;

    // Onde o arquivo ja existe (ou o proprio caminho, se for novo).
    const std::string target = Vertex::FileSystem::ResolveWritePath(path);

    if (!write(target))
    {
        return false;
    }

#ifdef VERTEX_PROJECT_DIR
    // Copia na pasta do projeto: o build copia Assets/ por cima da pasta
    // do executavel, e sem isto o arquivo salvo seria apagado.
    std::error_code error;

    const fs::path project(VERTEX_PROJECT_DIR);

    if (fs::path(path).is_relative() && fs::exists(project / "CMakeLists.txt", error))
    {
        const fs::path copy = project / path;

        if (!fs::exists(copy, error) || !fs::equivalent(copy, fs::path(target), error))
        {
            write(copy.string());
        }
    }
#endif

    return true;
}

bool Engine::SaveScene(const std::string& path)
{
    const bool saved = WriteWithProjectCopy(path, [this](const std::string& file)
    {
        return Vertex::SceneSerializer::SaveScene(scene, file);
    });

    if (saved)
    {
        currentScenePath = path;
    }

    return saved;
}

bool Engine::LoadScene(const std::string& path)
{
    // No meio do Update (callback, comportamento): troca no proximo frame.
    if (scene.IsUpdating())
    {
        ChangeScene(path);
        return true;
    }

    // Os scripts param antes: a cena antiga vai sumir.
    scripts.Stop();

    if (!Vertex::SceneSerializer::LoadScene(scene, path, assets))
    {
        scripts.Start(); // continua na cena que estava
        return false;
    }

    currentScenePath = path;
    OnSceneChanged();

    return true;
}

void Engine::DrawLoadingScreen()
{
    int width = 0;
    int height = 0;
    renderer.GetDrawableSize(width, height);

    renderer.SetRenderTarget(nullptr);
    renderer.BeginFrame(Vertex::Vector3(0.03f, 0.035f, 0.05f));

    const float w = static_cast<float>(width);
    const float h = static_cast<float>(height);

    // Imagem (a do jogo ou o icone) no meio, de no maximo 40% da altura.
    const std::string imagePath = !config.loadingImage.empty() ? config.loadingImage : config.iconPath;

    if (!imagePath.empty())
    {
        if (::Texture* texture = assets.LoadTexture(imagePath, true))
        {
            const float aspect = texture->GetHeight() > 0 ? static_cast<float>(texture->GetWidth()) / static_cast<float>(texture->GetHeight()) : 1.0f;
            float imageHeight = h * 0.4f;
            float imageWidth = imageHeight * aspect;

            if (imageWidth > w * 0.8f)
            {
                imageWidth = w * 0.8f;
                imageHeight = imageWidth / aspect;
            }

            ui.Image(*texture, (w - imageWidth) * 0.5f, h * 0.42f - imageHeight * 0.5f, imageWidth, imageHeight);
        }
    }

    const float barWidth = std::min(w * 0.5f, 520.0f);
    const float barX = (w - barWidth) * 0.5f;
    const float barY = h * 0.75f;
    const float progress = preloader.GetProgress();

    if (scriptFont && scriptFont->IsValid())
    {
        const float scale = 26.0f / scriptFont->GetSize();
        ui.TextCentered(*scriptFont, "Carregando...", w * 0.5f, barY - 44.0f, Vertex::Color(0.85f, 0.88f, 0.95f, 1.0f), scale);
    }

    ui.Rect(barX, barY, barWidth, 10.0f, Vertex::Color(0.12f, 0.13f, 0.18f, 1.0f));
    ui.Rect(barX, barY, barWidth * progress, 10.0f, Vertex::Color(1.0f, 0.78f, 0.3f, 1.0f));

    ui.Flush(width, height);
    renderer.EndFrame();

    SDL_Delay(1); // a thread de leitura trabalha; aqui so desenha
}

void Engine::ChangeScene(const std::string& path)
{
    pendingScenePath = path;
}

const std::string& Engine::GetScenePath() const
{
    return currentScenePath;
}

Vertex::GameObject* Engine::SpawnPrefab(const std::string& path)
{
    return Vertex::SceneSerializer::InstantiatePrefab(scene, path, assets);
}

bool Engine::SavePrefab(const Vertex::GameObject& root, const std::string& path)
{
    return WriteWithProjectCopy(path, [this, &root](const std::string& file)
    {
        return Vertex::SceneSerializer::SavePrefab(scene, root, file);
    });
}

void Engine::RegisterBehavior(const std::string& name, Vertex::Scene::BehaviorSetup setup)
{
    scene.RegisterBehavior(name, std::move(setup));
}

void Engine::UpdateDemo()
{
    /*
        Interacoes da cena de exemplo. Mostram como usar a fisica
        a partir do teclado e do mouse.
    */
    const Vertex::Camera& camera = scene.GetCamera();

    // ---- F3: liga/desliga o desenho dos colisores ----
    if (input.WasKeyPressed(SDL_SCANCODE_F3))
    {
        renderer.SetDebugDrawColliders(!renderer.GetDebugDrawColliders());
    }

    // ---- M: pausa/continua a musica.  H: mostra/esconde os textos ----
    if (input.WasKeyPressed(SDL_SCANCODE_M))
    {
        audio.SetMusicPaused(audio.IsMusicPlaying());
    }

    if (input.WasKeyPressed(SDL_SCANCODE_H))
    {
        demoHudVisible = !demoHudVisible;
    }

    // ---- Cenas: F5 salva rapido, F9 carrega, 1/2 trocam, P cria prefab ----
    const std::string quickSave = Vertex::FileSystem::UserDataPath("quicksave.vscene");

    if (input.WasKeyPressed(SDL_SCANCODE_F5))
    {
        // Caminho absoluto (pasta do executavel): nao vai para o projeto.
        if (Vertex::SceneSerializer::SaveScene(scene, quickSave))
        {
            ShowDemoMessage("Cena salva (F9 volta para ela)");
        }
    }

    if (input.WasKeyPressed(SDL_SCANCODE_F9))
    {
        if (Vertex::FileSystem::Exists(quickSave))
        {
            ChangeScene(quickSave);
            ShowDemoMessage("Cena carregada");
        }
        else
        {
            ShowDemoMessage("Nada salvo ainda: aperte F5");
        }
    }

    if (input.WasKeyPressed(SDL_SCANCODE_1))
    {
        ChangeScene("Assets/Scenes/demo.vscene");
    }

    if (input.WasKeyPressed(SDL_SCANCODE_2))
    {
        ChangeScene("Assets/Scenes/arena.vscene");
    }

    // 3 / 4: cenas feitas com scripts Lua (o jogo de plataforma e o menu).
    if (input.WasKeyPressed(SDL_SCANCODE_3))
    {
        ChangeScene("Assets/Scenes/plataforma.vscene");
    }

    if (input.WasKeyPressed(SDL_SCANCODE_4))
    {
        ChangeScene("Assets/Scenes/menu.vscene");
    }

    if (input.WasKeyPressed(SDL_SCANCODE_P))
    {
        // Um prefab vira uma copia nova a cada vez.
        if (Vertex::GameObject* crate = SpawnPrefab("Assets/Prefabs/crate.vprefab"))
        {
            crate->GetTransform().SetPosition(camera.GetPosition() + camera.GetForward() * 3.0f);
            crate->GetBody().velocity = camera.GetForward() * 4.0f;
        }
    }

    // ---- F (ou botao A/X do controle): arremessa uma bola ----
    if (input.WasKeyPressed(SDL_SCANCODE_F) ||
        input.WasGamepadButtonPressed(SDL_GAMEPAD_BUTTON_SOUTH))
    {
        input.RumbleGamepad(0.2f, 0.6f, 120); // vibra de leve

        if (demoBallMesh.IsEmpty())
        {
            demoBallMesh = Vertex::Mesh::CreateSphere(20, 10);
        }

        Vertex::GameObject& ball = scene.CreateGameObject("Ball");
        ball.SetMesh(demoBallMesh, Vertex::MeshSource::Sphere(20, 10));
        ball.GetTransform().SetScale(Vertex::Vector3(0.3f, 0.3f, 0.3f));
        ball.GetTransform().SetPosition(camera.GetPosition() + camera.GetForward() * 1.0f);
        ball.GetMaterial().SetBaseColor(Vertex::Vector3(0.2f, 0.45f, 0.95f));
        ball.GetMaterial().SetRoughness(0.35f);

        ball.SetSphereCollider(1.0f); // raio 1 x escala 0.3 = 0.3
        ball.SetBodyType(Vertex::BodyType::Dynamic);
        ball.GetBody().restitution = 0.5f;
        ball.GetBody().velocity = camera.GetForward() * 16.0f;

        ball.SetProperty("volume", 0.6f);
        ball.SetProperty("pitch", 1.8f);
        scene.AddBehavior(ball, "ImpactSound");

        audio.Play("Assets/Sounds/throw.wav", 0.7f);

        demoBalls.push_back(&ball);

        // No maximo 25 bolas: remove a mais antiga.
        if (demoBalls.size() > 25)
        {
            scene.DestroyGameObject(demoBalls.front());
            demoBalls.erase(demoBalls.begin());
        }
    }

    // ---- Clique esquerdo: raycast pelo cursor, empurra o que acertar ----
    if (input.WasMouseButtonPressed(SDL_BUTTON_LEFT))
    {
        int width = 0;
        int height = 0;
        SDL_GetWindowSize(window, &width, &height);

        if (width > 0 && height > 0)
        {
            // Pixel -> faixa de -1 a 1 (com Y para cima).
            const float x = 2.0f * input.GetMouseX() / static_cast<float>(width) - 1.0f;
            const float y = 1.0f - 2.0f * input.GetMouseY() / static_cast<float>(height);

            const Vertex::Vector3 direction = camera.GetRayDirection(x, y);

            Vertex::RaycastHit hit;

            if (scene.Raycast(camera.GetPosition(), direction, 200.0f, hit))
            {
                std::cout << "Clique acertou '" << hit.object->GetName()
                          << "' a " << hit.distance << " m\n";

                // AddImpulse so afeta corpos Dynamic.
                const float mass = hit.object->GetBody().mass;
                hit.object->AddImpulse((direction * 4.0f + Vertex::Vector3(0.0f, 5.0f, 0.0f)) * mass);
            }
        }
    }
}

void Engine::ShowDemoMessage(const std::string& text)
{
    demoMessage = text;
    demoMessageTime = 2.5f;
}

void Engine::DrawDemoHud(float deltaTime)
{
    /*
        Textos da cena de exemplo. E assim que se faz placar, vida,
        menus: chamar ui.Rect / ui.Text todo frame.
    */
    // Com scripts rodando, a tela e do jogo (os scripts desenham a deles).
    if (!demoHudVisible || !demoFont || scripts.HasRunningScripts() || config.playerMode)
    {
        return;
    }

    int width = 0;
    int height = 0;
    renderer.GetDrawableSize(width, height);

    const Vertex::Color white(1.0f, 1.0f, 1.0f);
    const Vertex::Color gray(0.78f, 0.82f, 0.88f);
    const Vertex::Color yellow(1.0f, 0.85f, 0.3f);

    // Painel semitransparente no canto.
    const std::string help =
        "F: arremessar bola    Clique: empurrar\n"
        "F1: ferramentas    F3: colisores    M: música\n"
        "F5/F9: salvar/carregar    1/2: trocar cena\n"
        "3: jogo de plataforma (Lua)    4: menu (Lua)";

    const float panelWidth = demoFont->MeasureWidth(help) + 28.0f;
    const float line = demoFont->GetLineHeight();

    ui.Rect(12.0f, 12.0f, panelWidth, line * 7.0f + 22.0f, Vertex::Color(0.0f, 0.0f, 0.0f, 0.55f));

    ui.Text(*demoFont,
            "Vertex Engine   |   " + std::to_string(static_cast<int>(currentFps + 0.5f)) + " FPS",
            26.0f, 20.0f, yellow);

    ui.Text(*demoFont,
            "Objetos: " + std::to_string(scene.GetGameObjectCount()) +
            "    Bolas: " + std::to_string(demoBalls.size()) +
            "    Sons: " + std::to_string(audio.GetActiveSoundCount()),
            26.0f, 20.0f + line, white);

    const std::string sceneName = currentScenePath.empty()
        ? std::string("(montada pelo código)")
        : std::filesystem::path(currentScenePath).filename().string();

    ui.Text(*demoFont,
            "Cena: " + sceneName + "    Física: " + Vertex::PhysicsWorld::GetBackendName() +
            (input.IsGamepadConnected() ? "    Controle: conectado" : ""),
            26.0f, 20.0f + line * 2.0f, white);

    ui.Text(*demoFont, help, 26.0f, 24.0f + line * 3.0f, gray);

    // Mensagem grande no centro, que some aos poucos.
    if (demoMessageTime > 0.0f && demoFontBig)
    {
        const float alpha = demoMessageTime < 0.5f ? demoMessageTime / 0.5f : 1.0f;
        const float centerX = static_cast<float>(width) * 0.5f;
        const float y = static_cast<float>(height) * 0.18f;

        ui.TextCentered(*demoFontBig, demoMessage, centerX + 2.0f, y + 2.0f,
                        Vertex::Color(0.0f, 0.0f, 0.0f, 0.7f * alpha));
        ui.TextCentered(*demoFontBig, demoMessage, centerX, y,
                        Vertex::Color(0.4f, 1.0f, 0.5f, alpha));

        demoMessageTime -= deltaTime;
    }
}

void Engine::ProcessEvents()
{
    input.BeginFrame();

    SDL_Event event;

    while (SDL_PollEvent(&event))
    {
        debugUI.ProcessEvent(event);

        // Se o clique/tecla foi numa janela de ferramentas, o jogo ignora
        // (senao clicar num botao tambem empurraria um objeto da cena).
        const bool isMouse =
            event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
            event.type == SDL_EVENT_MOUSE_WHEEL;

        // F1 sempre chega ao jogo: e a tecla que fecha as ferramentas.
        const bool isKeyboard =
            event.type == SDL_EVENT_KEY_DOWN && event.key.scancode != SDL_SCANCODE_F1;

        // Clique em cima do gizmo (setas/aneis) e do gizmo, nao do jogo.
        const bool onGizmo = isMouse && debugUI.IsVisible() && selectedObjectId != 0 && gizmo.IsOver();

        const bool usedByTools =
            (isMouse && debugUI.WantsMouse()) ||
            (isKeyboard && debugUI.WantsKeyboard()) ||
            onGizmo;

        if (!usedByTools)
        {
            input.ProcessEvent(event);
        }

        if (event.type == SDL_EVENT_QUIT)
        {
            running = false;
        }
    }

    // No jogo exportado o Esc e do jogo (menus); fecha pela janela ou Game.Quit().
    if (!config.playerMode && input.WasKeyPressed(SDL_SCANCODE_ESCAPE))
    {
        running = false;
    }

    if (!config.playerMode && input.WasKeyPressed(SDL_SCANCODE_F1))
    {
        debugUI.SetVisible(!debugUI.IsVisible());
    }

    // Gizmo (com as ferramentas abertas): G mover, R girar, T escalar.
    // Nao usa W/E/R como a Unity porque W e E ja movem a camera.
    if (debugUI.IsVisible())
    {
        if (input.WasKeyPressed(SDL_SCANCODE_G)) gizmo.SetOperation(Vertex::TransformGizmo::Operation::Translate);
        if (input.WasKeyPressed(SDL_SCANCODE_R)) gizmo.SetOperation(Vertex::TransformGizmo::Operation::Rotate);
        if (input.WasKeyPressed(SDL_SCANCODE_T)) gizmo.SetOperation(Vertex::TransformGizmo::Operation::Scale);
    }

    if (input.WasKeyPressed(SDL_SCANCODE_F11))
    {
        const bool fullscreen = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
        SDL_SetWindowFullscreen(window, !fullscreen);
    }
}

void Engine::UpdateWindowTitle(float deltaTime)
{
    titleTimer += deltaTime;
    ++titleFrames;

    if (titleTimer >= 0.5f)
    {
        const float fps = static_cast<float>(titleFrames) / titleTimer;
        currentFps = fps;

        // Jogo exportado: so o nome do jogo no titulo.
        if (!config.playerMode)
        {
            const std::string title =
                config.title + "  |  " + std::to_string(static_cast<int>(fps + 0.5f)) + " FPS  |  " +
                std::to_string(renderer.GetStats().drawCalls) + " draw calls";

            SDL_SetWindowTitle(window, title.c_str());
        }

        titleTimer = 0.0f;
        titleFrames = 0;
    }
}

void Engine::Run()
{
    if (!running)
    {
        return;
    }

    std::cout << "Game Loop iniciado!\n";

    // Contador de alta precisao (SDL_GetTicks so tem milissegundos).
    const double frequency = static_cast<double>(SDL_GetPerformanceFrequency());
    Uint64 previousCounter = SDL_GetPerformanceCounter();

    while (running)
    {
        const Uint64 currentCounter = SDL_GetPerformanceCounter();

        float deltaTime = static_cast<float>(
            static_cast<double>(currentCounter - previousCounter) / frequency
        );

        previousCounter = currentCounter;

        // Evita "teleporte" depois de travadas (ex.: arrastar a janela).
        if (deltaTime > 0.1f)
        {
            deltaTime = 0.1f;
        }

        // VERTEX_FIXED_TIME=1: cada frame vale 1/60 s (imagens iguais entre execucoes e backends).
        static const bool fixedTime = std::getenv("VERTEX_FIXED_TIME") != nullptr;
        if (fixedTime)
        {
            deltaTime = 1.0f / 60.0f;
        }

        ProcessEvents();

        if (!running)
        {
            break;
        }

        // Troca de cena pedida no frame anterior (ChangeScene): feita aqui,
        // fora do Update, onde apagar todos os objetos e seguro.
        if (!pendingScenePath.empty() && !preloader.IsRunning())
        {
            const std::string path = pendingScenePath;
            pendingScenePath.clear();

            // Primeiro le os arquivos numa thread (tela de carregamento).
            if (preloader.Start(path, assets))
            {
                loadingScenePath = path;
            }
            else if (!LoadScene(path))
            {
                ShowDemoMessage("Nao foi possivel abrir " + path);
            }
        }

        if (preloader.IsRunning())
        {
            if (!preloader.IsDone())
            {
                DrawLoadingScreen();
                continue;
            }

            preloader.Finish(assets);

            if (!LoadScene(loadingScenePath))
            {
                ShowDemoMessage("Nao foi possivel abrir " + loadingScenePath);
            }
        }

        // Aspect ratio sempre igual ao tamanho real da janela.
        int width = 0;
        int height = 0;
        renderer.GetDrawableSize(width, height);

        if (width > 0 && height > 0)
        {
            scene.GetCamera().SetAspectRatio(static_cast<float>(width) / static_cast<float>(height));
        }

        // Cena com scripts: eles mandam (camera, jogador...). Sem scripts:
        // camera livre e as interacoes da demo, para testar a cena.
        if (config.playerMode)
        {
            // Jogo exportado: so os scripts.
        }
        else if (scripts.HasRunningScripts())
        {
            if (input.WasKeyPressed(SDL_SCANCODE_F3))
            {
                renderer.SetDebugDrawColliders(!renderer.GetDebugDrawColliders());
            }
        }
        else
        {
            cameraController.Update(scene.GetCamera(), input, window, deltaTime);
            UpdateDemo();
        }

        scripts.Update(deltaTime);
        scene.Update(deltaTime * scripts.GetTimeScale()); // Game.SetPaused / Time.SetScale

        // O "ouvinte" dos sons 3D acompanha a camera.
        {
            const Vertex::Camera& camera = scene.GetCamera();
            audio.SetListener(camera.GetPosition(), camera.GetForward(), camera.GetUp());
            audio.Update();
        }

        renderer.BeginFrame(scene.GetBackgroundColor());
        scene.Render(renderer);

        // Interface 2D por cima da cena 3D.
        DrawDemoHud(deltaTime);
        ui.Flush(width, height);

        // Ferramentas de depuracao (Dear ImGui), por cima de tudo.
        if (debugUI.IsVisible())
        {
            debugUI.BeginFrame();
            DrawDebugPanels();
            debugUI.EndFrame();
        }

        ++frameCount;

        if (!config.playerMode && input.WasKeyPressed(SDL_SCANCODE_F12))
        {
            const std::string path = "screenshot_" + std::to_string(++screenshotCounter) + ".png";
            renderer.SaveScreenshot(path.c_str());
        }

        const bool autoExit =
            config.exitAfterFrames > 0 &&
            frameCount >= static_cast<Uint64>(config.exitAfterFrames);

        if (autoExit && !config.screenshotPath.empty())
        {
            renderer.SaveScreenshot(config.screenshotPath.c_str());

            // Numeros do quadro salvo (para comparar versoes e backends).
            const Renderer::FrameStats& frame = renderer.GetStats();
            std::cout << "Quadro: " << frame.objectsRendered << " objetos desenhados, " << frame.objectsCulled
                      << " fora da camera, " << frame.shadowCastersCulled << " fora das sombras, " << frame.drawCalls
                      << " draw calls; " << renderer.GetSharedMeshReferences() << " objetos em " << renderer.GetSharedMeshCount()
                      << " malhas divididas; " << renderer.GetLastFoliageCount() << " plantas\n";
        }

        renderer.EndFrame();

        UpdateWindowTitle(deltaTime);

        if (autoExit)
        {
            running = false;
        }
    }

    std::cout << "Game Loop encerrado (" << frameCount << " frames).\n";
}

void Engine::Quit()
{
    running = false;
}

void Engine::Shutdown()
{
    if (!sdlInitialized)
    {
        return;
    }

    running = false;

    if (window)
    {
        SDL_SetWindowRelativeMouseMode(window, false);
    }

    // Ordem importa: tudo que e da GPU sai ANTES do contexto OpenGL.
    demoBalls.clear();

    scripts.Shutdown();

    scene.ShutdownRenderer(renderer);
    scene.Clear();

    if (config.saveSettingsOnExit && window)
    {
        SaveSettings();
    }

    input.Shutdown();
    audio.Shutdown();
    debugUI.Shutdown();

    demoFont = nullptr;
    demoFontBig = nullptr;
    fonts.clear();
    ui.Shutdown();

    assets.Clear();

    renderer.Shutdown();

    if (window)
    {
        SDL_DestroyWindow(window);
        window = nullptr;
    }

    SDL_Quit();
    sdlInitialized = false;

    std::cout << "Vertex Engine encerrado.\n";
}

Vertex::DebugUI& Engine::GetDebugUI()
{
    return debugUI;
}

void Engine::SaveSettings()
{
    Vertex::Settings& settings = config.settings;

    // Tamanho da janela (fora da tela cheia, que tem o tamanho do monitor).
    if ((SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) == 0)
    {
        SDL_GetWindowSize(window, &settings.windowWidth, &settings.windowHeight);
    }

    settings.vsync = vsyncEnabled;
    settings.masterVolume = audio.GetMasterVolume();
    settings.musicOn = audio.IsMusicPlaying() || !config.audio;
    settings.showColliders = renderer.GetDebugDrawColliders();
    settings.showHud = demoHudVisible;

    settings.Save(Vertex::Settings::DefaultPath());
}

void Engine::DrawDebugPanels()
{
    /*
        Janelas de ferramentas feitas com Dear ImGui. Cada widget
        mostra um valor e, se voce mexer nele, devolve true.
    */

    // ================= Janela principal =================
    ImGui::SetNextWindowPos(ImVec2(12.0f, 120.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(330.0f, 0.0f), ImGuiCond_FirstUseEver);

    if (ImGui::Begin("Vertex Engine - Ferramentas (F1)"))
    {
        ImGui::Text("%.0f FPS  |  %d draw calls  |  %d objetos",
                    currentFps, renderer.GetStats().drawCalls,
                    static_cast<int>(scene.GetGameObjectCount()));

        if (input.IsGamepadConnected())
        {
            ImGui::Text("Controle: %s", input.GetGamepadName());
        }
        else
        {
            ImGui::TextDisabled("Nenhum controle conectado");
        }

        ImGui::SeparatorText("Cena");

        ImGui::TextWrapped("Atual: %s", currentScenePath.empty() ? "(montada pelo código)" : currentScenePath.c_str());

        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputText("##arquivo", scenePathBuffer.data(), scenePathBuffer.size());

        if (ImGui::Button("Salvar"))
        {
            if (SaveScene(scenePathBuffer.data()))
            {
                ShowDemoMessage("Cena salva");
            }
        }

        ImGui::SameLine();

        if (ImGui::Button("Abrir"))
        {
            ChangeScene(scenePathBuffer.data());
        }

        ImGui::SameLine();

        if (ImGui::Button("Recarregar") && !currentScenePath.empty())
        {
            ChangeScene(currentScenePath);
        }

        if (ImGui::Button("Demo (1)"))
        {
            ChangeScene("Assets/Scenes/demo.vscene");
        }

        ImGui::SameLine();

        if (ImGui::Button("Arena (2)"))
        {
            ChangeScene("Assets/Scenes/arena.vscene");
        }

        ImGui::SeparatorText("Gizmo (objeto selecionado)");

        int operation = static_cast<int>(gizmo.GetOperation());
        ImGui::RadioButton("Mover (G)", &operation, 0); ImGui::SameLine();
        ImGui::RadioButton("Girar (R)", &operation, 1); ImGui::SameLine();
        ImGui::RadioButton("Escalar (T)", &operation, 2);
        gizmo.SetOperation(static_cast<Vertex::TransformGizmo::Operation>(operation));

        bool local = gizmo.GetSpace() == Vertex::TransformGizmo::Space::Local;

        if (ImGui::Checkbox("Eixos do objeto", &local))
        {
            gizmo.SetSpace(local ? Vertex::TransformGizmo::Space::Local : Vertex::TransformGizmo::Space::World);
        }

        ImGui::SameLine();

        bool snap = gizmo.GetSnap();

        if (ImGui::Checkbox("Encaixe", &snap))
        {
            gizmo.SetSnap(snap);
        }

        ImGui::SeparatorText("Exibição");

        bool colliders = renderer.GetDebugDrawColliders();

        if (ImGui::Checkbox("Mostrar colisores (F3)", &colliders))
        {
            renderer.SetDebugDrawColliders(colliders);
        }

        if (ImGui::Checkbox("VSync", &vsyncEnabled))
        {
            renderer.SetVSync(vsyncEnabled);
        }

        ImGui::Checkbox("Textos do jogo (H)", &demoHudVisible);

        ImGui::SeparatorText("Luz e ambiente");

        Vertex::DirectionalLight& sun = scene.GetDirectionalLight();

        Vertex::Vector3 direction = sun.GetDirection();

        if (ImGui::DragFloat3("Direção do sol", &direction.x, 0.01f, -1.0f, 1.0f))
        {
            sun.SetDirection(direction);
        }

        float intensity = sun.GetIntensity();

        if (ImGui::SliderFloat("Intensidade", &intensity, 0.0f, 10.0f))
        {
            sun.SetIntensity(intensity);
        }

        Vertex::Vector3 color = sun.GetColor();

        if (ImGui::ColorEdit3("Cor do sol", &color.x))
        {
            sun.SetColor(color);
        }

        color = scene.GetAmbientColor();

        if (ImGui::ColorEdit3("Luz ambiente", &color.x))
        {
            scene.SetAmbientColor(color);
        }

        color = scene.GetBackgroundColor();

        if (ImGui::ColorEdit3("Cor do fundo", &color.x))
        {
            scene.SetBackgroundColor(color);
        }

        ImGui::SeparatorText("Física e som");

        Vertex::Vector3 gravity = scene.GetPhysics().GetGravity();

        if (ImGui::DragFloat3("Gravidade", &gravity.x, 0.1f, -50.0f, 50.0f))
        {
            scene.GetPhysics().SetGravity(gravity);
        }

        float volume = audio.GetMasterVolume();

        if (ImGui::SliderFloat("Volume geral", &volume, 0.0f, 1.5f))
        {
            audio.SetMasterVolume(volume);
        }

        ImGui::Separator();

        if (ImGui::Button("Salvar configurações"))
        {
            SaveSettings();
        }

        ImGui::SameLine();
        ImGui::Checkbox("Demo do ImGui", &showImGuiDemo);
    }

    ImGui::End();

    // ================= Lista de objetos + inspetor =================
    const ImGuiViewport* viewport = ImGui::GetMainViewport();

    ImGui::SetNextWindowPos(ImVec2(viewport->Size.x - 352.0f, 12.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(340.0f, 520.0f), ImGuiCond_FirstUseEver);

    if (ImGui::Begin("Objetos da cena"))
    {
        Vertex::GameObject* selected = nullptr;

        ImGui::BeginChild("lista", ImVec2(0.0f, 170.0f), ImGuiChildFlags_Borders);

        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
        {
            Vertex::GameObject* object = scene.GetGameObject(i);

            // PushID: nomes repetidos ("Crate", "Ball") precisam de
            // identificadores diferentes para o ImGui.
            ImGui::PushID(static_cast<int>(object->GetId()));

            const bool isSelected = object->GetId() == selectedObjectId;

            if (ImGui::Selectable(object->GetName(), isSelected))
            {
                selectedObjectId = object->GetId();
            }

            if (object->GetId() == selectedObjectId)
            {
                selected = object;
            }

            ImGui::PopID();
        }

        ImGui::EndChild();

        if (!selected)
        {
            ImGui::TextDisabled("Clique num objeto da lista para editar.");
        }
        else
        {
            ImGui::SeparatorText(selected->GetName());

            bool active = selected->IsActive();

            if (ImGui::Checkbox("Ativo", &active))
            {
                selected->SetActive(active);
            }

            Vertex::Transform& transform = selected->GetTransform();

            ImGui::DragFloat3("Posição", &transform.position.x, 0.05f);

            // A engine guarda radianos; para editar, graus sao mais faceis.
            Vertex::Vector3 degrees(
                Vertex::Degrees(transform.rotation.x),
                Vertex::Degrees(transform.rotation.y),
                Vertex::Degrees(transform.rotation.z));

            if (ImGui::DragFloat3("Rotação (graus)", &degrees.x, 1.0f))
            {
                transform.rotation = Vertex::Vector3(
                    Vertex::Radians(degrees.x),
                    Vertex::Radians(degrees.y),
                    Vertex::Radians(degrees.z));
            }

            ImGui::DragFloat3("Escala", &transform.scale.x, 0.02f, 0.01f, 100.0f);

            if (selected->HasMesh())
            {
                Vertex::Material& material = selected->GetMaterial();

                Vertex::Vector3 baseColor = material.GetBaseColor();

                if (ImGui::ColorEdit3("Cor", &baseColor.x))
                {
                    material.SetBaseColor(baseColor);
                }

                float metallic = material.GetMetallic();

                if (ImGui::SliderFloat("Metallic", &metallic, 0.0f, 1.0f))
                {
                    material.SetMetallic(metallic);
                }

                float roughness = material.GetRoughness();

                if (ImGui::SliderFloat("Roughness", &roughness, 0.05f, 1.0f))
                {
                    material.SetRoughness(roughness);
                }
            }

            if (selected->HasCollider())
            {
                Vertex::RigidBody& body = selected->GetBody();

                const char* types[] = { "Static (parado)", "Dynamic (física)", "Kinematic (código)" };
                int type = static_cast<int>(body.type);

                if (ImGui::Combo("Corpo", &type, types, 3))
                {
                    selected->SetBodyType(static_cast<Vertex::BodyType>(type));
                }

                ImGui::DragFloat("Massa", &body.mass, 0.1f, 0.01f, 1000.0f);
                ImGui::SliderFloat("Quique", &body.restitution, 0.0f, 1.0f);
                ImGui::SliderFloat("Atrito", &body.friction, 0.0f, 1.0f);
                ImGui::DragFloat3("Velocidade", &body.velocity.x, 0.1f);
                ImGui::Text("No chão: %s", body.grounded ? "sim" : "não");
            }

            if (!selected->GetBehaviors().empty() || !selected->GetProperties().empty())
            {
                ImGui::SeparatorText("Comportamentos");

                for (const std::string& behavior : selected->GetBehaviors())
                {
                    if (scene.IsBehaviorRegistered(behavior))
                    {
                        ImGui::BulletText("%s", behavior.c_str());
                    }
                    else
                    {
                        ImGui::BulletText("%s (não registrado)", behavior.c_str());
                    }
                }

                // Propriedades editaveis (os comportamentos leem estes valores).
                for (auto& entry : selected->GetProperties())
                {
                    Vertex::PropertyValue& value = entry.second;
                    const char* label = entry.first.c_str();

                    if (float* number = std::get_if<float>(&value))
                    {
                        ImGui::DragFloat(label, number, 0.05f);
                    }
                    else if (bool* flag = std::get_if<bool>(&value))
                    {
                        ImGui::Checkbox(label, flag);
                    }
                    else if (Vertex::Vector3* vector = std::get_if<Vertex::Vector3>(&value))
                    {
                        ImGui::DragFloat3(label, &vector->x, 0.05f);
                    }
                    else if (const std::string* text = std::get_if<std::string>(&value))
                    {
                        ImGui::Text("%s: %s", label, text->c_str());
                    }
                }
            }

            if (ImGui::Button("Salvar como prefab"))
            {
                const std::string path = std::string("Assets/Prefabs/") + selected->GetName() + ".vprefab";

                if (SavePrefab(*selected, path))
                {
                    ShowDemoMessage("Prefab salvo: " + path);
                }
            }

            ImGui::SameLine();

            if (ImGui::Button("Destruir objeto"))
            {
                // Tira da lista de bolas da demo, se for uma delas.
                demoBalls.erase(std::remove(demoBalls.begin(), demoBalls.end(), selected), demoBalls.end());

                scene.DestroyGameObject(selected);
                selectedObjectId = 0;
            }
        }
    }

    ImGui::End();

    if (showImGuiDemo)
    {
        ImGui::ShowDemoWindow(&showImGuiDemo);
    }

    // Gizmo sobre o objeto selecionado na lista.
    if (selectedObjectId != 0)
    {
        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
        {
            Vertex::GameObject* object = scene.GetGameObject(i);

            if (object->GetId() == selectedObjectId)
            {
                const ImVec2 size = ImGui::GetIO().DisplaySize;
                gizmo.Manipulate(*object, scene.GetCamera(), 0.0f, 0.0f, size.x, size.y);
                break;
            }
        }
    }
}

Vertex::AudioSystem& Engine::GetAudio()
{
    return audio;
}

Vertex::UIRenderer& Engine::GetUI()
{
    return ui;
}

Vertex::Scene& Engine::GetScene()
{
    return scene;
}

Renderer& Engine::GetRenderer()
{
    return renderer;
}

Vertex::Input& Engine::GetInput()
{
    return input;
}

SDL_Window* Engine::GetWindow() const
{
    return window;
}
