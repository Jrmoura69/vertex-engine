#pragma once

#include "../RHI/RHI.h"

#include "ScenePreloader.h"
#include <SDL3/SDL.h>

#include <array>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "../Input/Input.h"
#include "../Renderer/Renderer.h"
#include "../Scenes/Scene.h"
#include "../Scenes/FreeCameraController.h"
#include "../Scenes/SceneSerializer.h"
#include "../Rendering/Texture.h"
#include "../Rendering/Model.h"
#include "../Audio/AudioSystem.h"
#include "../UI/UIRenderer.h"
#include "../Debug/DebugUI.h"
#include "../Debug/TransformGizmo.h"
#include "Settings.h"
#include "AssetCache.h"
#include "../Scripting/ScriptSystem.h"

struct EngineConfig
{
    std::string title = "Vertex Engine";
    int width = 1280;
    int height = 720;
    bool vsync = true;

    // Cena aberta ao iniciar (--scene arquivo.vscene). Se nao puder ser
    // lida, a cena de exemplo e montada pelo codigo (CreateDemoScene).
    std::string scenePath = "Assets/Scenes/demo.vscene";

    // --export-demo arquivo.vscene: monta a cena de exemplo pelo codigo,
    // salva no arquivo e fecha. Foi assim que demo.vscene foi gerada.
    std::string exportDemoPath;

    // Se preenchido (--model arquivo.obj), a cena de exemplo mostra
    // este modelo no centro, ajustado para caber na tela.
    std::string modelPath;

    // Configuracoes salvas (vertex_settings.json). O main.cpp carrega o
    // arquivo aqui antes de iniciar; o Engine grava de volta ao fechar.
    Vertex::Settings settings;
    bool saveSettingsOnExit = true;

    // Abre ja com as ferramentas de depuracao (ImGui) visiveis (--tools).
    bool showTools = false;

    // false = nao inicia o audio (--noaudio).
    bool audio = true;

    // Comeca com o desenho dos colisores ligado (--colliders). F3 alterna.
    bool debugColliders = false;

    // Para testes automaticos: salva uma screenshot e fecha
    // depois de N frames (0 = roda normalmente).
    std::string screenshotPath;

    // Pasta dos saves dos scripts (Save.Write). Vazia = pasta de dados do usuario.
    std::string saveFolder;
    int exitAfterFrames = 0;

    // ---- Jogo exportado (Vertex_Player) ----
    // true: sem a demo (musica, textos de ajuda, camera livre, F1/F3/F5/F9,
    // Esc nao fecha), titulo sem FPS, nao grava configuracoes, e se a
    // cena inicial nao abrir mostra um erro em vez da cena de exemplo.
    bool playerMode = false;
    // Backend grafico. Auto: Vulkan se a placa tiver, senao OpenGL
    // (--gl / --vulkan na linha de comando; VERTEX_BACKEND=gl|vulkan|auto).
    Vertex::RHI::Preference graphics = Vertex::RHI::Preference::Auto;
    bool fullscreen = false;
    std::string iconPath;   // PNG do icone da janela ("" = nenhum)
    std::string loadingImage; // imagem da tela de carregamento ("" = o icone)
};

class Engine
{
public:
    Engine();
    ~Engine();

    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    bool Initialize(const EngineConfig& config = EngineConfig());
    void Run();
    void Shutdown();

    void Quit();

    Vertex::Scene& GetScene();
    Renderer& GetRenderer();
    Vertex::Input& GetInput();
    SDL_Window* GetWindow() const;

    // Som: audio.Play("Assets/Sounds/coin.wav"), audio.PlayMusic(...)
    Vertex::AudioSystem& GetAudio();

    // Texto e retangulos 2D por cima do jogo (placar, menus).
    Vertex::UIRenderer& GetUI();

    // Janelas de ferramentas (Dear ImGui). F1 mostra/esconde.
    Vertex::DebugUI& GetDebugUI();

    /*
        Carrega uma fonte .ttf num tamanho (altura em pixels). Fica
        guardada: pedir a mesma fonte/tamanho devolve a mesma.
        Devolve nullptr se falhar.

            Vertex::Font* fonte = LoadFont("Assets/Fonts/DejaVuSans.ttf", 24.0f);
            ui.Text(*fonte, "Pontos: 10", 20, 20);
    */
    Vertex::Font* LoadFont(const std::string& path, float pixelHeight);

    /*
        ============================================================
        CENAS E PREFABS EM ARQUIVO
        ============================================================
            SaveScene("Assets/Scenes/fase1.vscene");
            LoadScene("Assets/Scenes/fase1.vscene");   // fora dos callbacks
            ChangeScene("Assets/Scenes/fase2.vscene"); // de qualquer lugar,
                                                       // troca no proximo frame
            SpawnPrefab("Assets/Prefabs/crate.vprefab");

        Salvar um caminho relativo (Assets/...) grava tambem na pasta do
        projeto, ao lado do CMakeLists.txt; assim a cena nao e apagada
        quando o build copia Assets/ de novo para junto do executavel.
    */
    bool SaveScene(const std::string& path);
    bool LoadScene(const std::string& path);
    void ChangeScene(const std::string& path);

    // Caminho da ultima cena salva/carregada ("" = montada pelo codigo).
    const std::string& GetScenePath() const;

    Vertex::GameObject* SpawnPrefab(const std::string& path);
    bool SavePrefab(const Vertex::GameObject& root, const std::string& path);

    // Atalho para Scene::RegisterBehavior.
    void RegisterBehavior(const std::string& name, Vertex::Scene::BehaviorSetup setup);

    /*
        Carrega uma textura uma unica vez e guarda no Engine.
        Pedir o mesmo arquivo de novo devolve a mesma textura.
        As texturas sao liberadas no Shutdown(), antes do contexto
        OpenGL ser destruido. Devolve nullptr se falhar.
    */
    Texture* LoadTexture(const std::string& path, bool srgb = true);

    // Igual, mas a partir dos bytes de um PNG/JPG ja na memoria.
    // 'name' e a chave do cache (qualquer texto unico).
    Texture* LoadTextureFromMemory(
        const std::string& name,
        const unsigned char* data,
        size_t size,
        bool srgb = true
    );

    /*
        Le um modelo .obj do disco (uma unica vez; fica guardado).
        Use quando precisar dos dados, ex.: tamanho do modelo.
        Devolve nullptr se falhar.
    */
    const Vertex::Model* LoadModel(const std::string& path);

    /*
        Coloca um modelo .obj na cena, ja com cores e texturas do .mtl.

        Devolve o objeto que controla o modelo inteiro: mova, gire ou
        escale ESSE objeto. Se o modelo tiver varios materiais, cada
        parte vira um filho dele. Devolve nullptr se falhar.

        Pode chamar varias vezes com o mesmo arquivo para criar copias.
    */
    Vertex::GameObject* SpawnModel(const std::string& path, const char* name);

private:
    bool CreateWindowAndContext();
    void CreateDemoScene();
    void RegisterDemoBehaviors();
    void SetupDemoAssets();
    void OnSceneChanged();
    bool WriteWithProjectCopy(const std::string& path, const std::function<bool(const std::string&)>& write);
    void UpdateDemo();
    void DrawDemoHud(float deltaTime);
    void DrawDebugPanels();
    void SaveSettings();
    void ShowDemoMessage(const std::string& text);
    void ProcessEvents();
    void UpdateWindowTitle(float deltaTime);

    EngineConfig config;

    SDL_Window* window;

    Renderer renderer;

    Vertex::Scene scene;

    Vertex::Input input;

    Vertex::FreeCameraController cameraController;

    Vertex::AudioSystem audio;

    Vertex::UIRenderer ui;

    Vertex::DebugUI debugUI;
    Vertex::TransformGizmo gizmo;
    std::uint64_t selectedObjectId;
    bool showImGuiDemo;
    bool vsyncEnabled;

    std::unordered_map<std::string, std::unique_ptr<Vertex::Font>> fonts;

    // Texturas e modelos carregados (cache) e ponte com o leitor de cenas.
    Vertex::AssetCache assets;

    // Scripts Lua dos objetos (Start/Update/OnCollisionEnter...).
    Vertex::ScriptSystem scripts;
    Vertex::Font* scriptFont = nullptr;



    std::string currentScenePath;
    std::string pendingScenePath;

    // Tela de carregamento: le modelos e imagens numa thread enquanto
    // desenha "Carregando..." (troca de cena e cena inicial do jogo).
    Vertex::ScenePreloader preloader;
    std::string loadingScenePath;
    void DrawLoadingScreen();
    std::array<char, 260> scenePathBuffer;

    // Bolas arremessadas na cena de exemplo (tecla F).
    std::vector<Vertex::GameObject*> demoBalls;
    Vertex::Mesh demoBallMesh;

    bool sdlInitialized;
    bool running;

    Uint64 frameCount;
    int screenshotCounter;

    float titleTimer;
    int titleFrames;
    float currentFps;

    // Interface da cena de exemplo.
    Vertex::Font* demoFont;
    Vertex::Font* demoFontBig;
    bool demoHudVisible;
    std::string demoMessage;
    float demoMessageTime;
};
