#pragma once

#include "EditorProject.h"
#include "Autosave.h"
#include "GuideDocument.h"
#include "TouchGestures.h"
#include "MaterialDocument.h"
#include "SmartSetup.h"
#include "GameExporter.h"
#include "UndoStack.h"
#include <array>
#include <map>
#include <set>

#include "Framework/VertexUI.h"
#include "Framework/VxPalette.h"
#include "Framework/VxNodeCanvas.h"
#include "Framework/VxTimelineCanvas.h"

#include "Audio/AudioSystem.h"
#include "Core/AssetCache.h"
#include "Input/Input.h"
#include "Scenes/FreeCameraController.h"
#include "Scripting/ScriptSystem.h"
#include "UI/Font.h"
#include "UI/UIRenderer.h"
#include "UI/UILayout.h"
#include "Scripting/VisualScript.h"
#include "Debug/DebugUI.h"
#include "Debug/TransformGizmo.h"
#include "Renderer/Camera.h"
#include "Renderer/Renderer.h"
#include "Rendering/RenderTarget.h"
#include "Scenes/Scene.h"

#include <SDL3/SDL.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

struct ImVec2;

namespace VertexEditor
{
    /*
        O editor da Vertex (Vertex_Editor.exe): monta as cenas com o mouse.

        E um programa separado do jogo. Usa a mesma engine (VertexCore)
        para desenhar e para ler/gravar cenas, mas o codigo do editor
        (pasta Editor/) nao vai junto no jogo.

        Arquivos:
          EditorApp.cpp      janela, laco principal, menus, atalhos,
                             projetos, salvar/abrir, desfazer
          EditorScene.cpp    painel da cena: camera, grade, clique,
                             contorno, gizmos, arrastar assets
          EditorPanels.cpp   hierarquia, inspetor e console
          EditorShell.cpp    camada Vertex Editor: comandos, menus, barra
                             principal, paineis, arranjos, preferencias
          EditorTools.cpp    ferramentas (terreno, folhagem) como modulos
          EditorContentBrowser.cpp  navegador de conteudo

        Os paineis usam os componentes de Framework/VertexUI.h; so a
        camada Framework/ e o tema falam direto com o Dear ImGui.
    */
    class EditorApp
    {
    public:
        struct Options
        {
            std::string projectPath;     // pasta do projeto (vazio = tela de projetos)
            std::string scenePath;       // cena a abrir (vazio = cena inicial)
            std::string selectName;      // seleciona um objeto ao abrir (testes)
            std::string assetFolder;     // pasta aberta no painel Assets (fotos)
            std::string focusWindow;     // traz uma aba para a frente (fotos): Assets, Console...
            std::string screenshotPath;  // salva a janela e fecha (testes)
            int frames = 0;              // fecha depois de N frames (0 = nunca)
            int width = 1600;
            int height = 900;
            bool vsync = true;
            bool selfTest = false;
            bool startPlay = false;      // ja abre no Play
            bool touch = false;          // --toque: liga o modo toque (fotos e testes no PC)
            std::string exportFolder;    // exporta o jogo para esta pasta e fecha (linha de comando)
            bool exportPack = false;       // --pack: junta os arquivos num Data.vpak
            std::string guide;             // --tutorial / --guia Arquivo.md: abre o guia ao comecar
            int hubPage = -1;              // --pagina novo|aprender (fotos): pagina do Hub
            bool graphicsForced = false;   // --gl / --vulkan / --auto na linha de comando
            Vertex::RHI::Preference graphics = Vertex::RHI::Preference::Auto;
        };

        EditorApp();
        ~EditorApp();

        EditorApp(const EditorApp&) = delete;
        EditorApp& operator=(const EditorApp&) = delete;

        bool Initialize(const Options& options);
        void Run();
        void Shutdown();

    private:
        // -------------------------------------------------- EditorShell.cpp
        void BuildEditorShell();          // paineis, comandos e ferramentas
        void RegisterCommands();
        void RegisterTools();
        void SyncTools();                 // modo terreno <-> ferramenta ativa
        bool terrainPanelOpen = false;
        bool foliagePanelOpen = false;
        friend class TerrainTool;
        friend class FoliageTool;
        bool CommandAllowed(const VxCommand& command) const;
        bool PanelBegin(const char* id);
        void PanelEnd(const char* id);
        void DrawMainToolbar();
        void DrawWindowMenu();
        void SaveWindowState();
        void RestoreWindowState();
        void DrawPreferencesAppearance(bool& changed);
        void DrawPreferencesShortcuts();
        void DrawPreferencesLayouts();
        void Notify(const std::string& text, VxNotifyKind kind = VxNotifyKind::Info);

        VxCommandRegistry commands;
        VxToolRegistry tools;
        VxLayoutStore layouts;
        VertexPanelHost panels;
        VertexDockspace dockspace;
        VxPalette palette = VxPalette::Default();
        std::string rebindingCommand;      // atalho sendo trocado (Preferencias)
        char layoutName[64] = "";
        char shortcutFilter[64] = "";
        int preferencesTab = 0;
        bool openSaveLayout = false;

        // Selecao multipla (Ctrl+clique). selectedId continua sendo o principal.
        std::vector<std::uint64_t> selection;
        bool IsSelected(std::uint64_t id) const;
        std::vector<const Vertex::GameObject*> SelectionOutline(const Vertex::GameObject& primary);
        bool showViewport = true;
        bool scaleLocked = false;        // Inspetor: escala proporcional
        std::vector<std::uint64_t> hierarchyOrder;          // ordem visivel (Shift+clique)
        std::vector<std::uint64_t> hierarchyOrderPrevious;
        float frameDelta = 0.0f;
        float flyTravel = 0.0f;          // quanto o mouse andou voando (botao direito)
        bool flyMovedKeys = false;
        bool openViewportMenu = false;   // clique rapido com o botao direito

        bool touchUI = false;                    // modo toque ligado
        TouchGestures touch;
        TouchGestures::Frame touchFrame;         // gestos deste quadro
        double touchClock = 0.0;
        bool touchStartedInView = false;         // o gesto comecou em cima da cena
        bool touchSuppressClick = false;         // gesto (2 dedos, segurar) nao vira clique
        int lastLayoutKey = 0;                   // 0 = PC, 1 = celular deitado, 2 = celular em pe
        int phoneTabFocus = 0;
        int touchRightClick = 0;                 // segurar fora da cena = botao direito (2 quadros)
        float touchBarRect[4] = {};              // onde ficou a barra de toque (x0, y0, x1, y1)
        float gizmoBarRect[4] = {};              // celular: a coluna de botoes do gizmo
        void ToggleSelection(Vertex::GameObject* object);
        void AddToSelection(Vertex::GameObject* object);
        std::vector<Vertex::GameObject*> SelectedObjects();
        void SelectAll();

        // ---------------------------------------------------- EditorApp.cpp
        void ProcessEvents();
        void BeginUI();
        void DrawMenuBar();
        void DrawDockSpace();
        void DrawPopups();
        void DrawRecoveryPopup();

        // Aprender: guias e tutoriais (docs/*.md) lidos dentro do editor.
        bool OpenGuide(const std::string& file);
        void DrawGuideWindow();
        void DrawGuideBlocks(float width);

        // Salvamento automatico (Editor/Autosave.h): copia da cena com
        // alteracoes a cada N minutos e recuperacao depois de uma queda.
        void UpdateAutosave(float deltaTime);
        bool AutosaveNow();
        bool RecoverScene(const RecoveryEntry& entry);
        void HandleShortcuts();
        void UpdateWindowTitle();
        void RenderFrame();

        // Projetos
        bool OpenProject(const std::string& folder);
        bool CreateProject(const std::string& parent, const std::string& name, int templateIndex = 0);
        // Copia a cena de exemplo do modelo (e tudo o que ela usa) para o projeto.
        bool ApplyProjectTemplate(EditorProject& created, int templateIndex, std::string& error);
        void DrawProjectHub();

        // Fase 5: configuracoes do jogo e exportar
        void DrawGameSettingsWindow();
        void DrawExportWindow();
        bool RunExport(const std::string& folder, bool pack);

        // Cenas
        void NewScene();
        bool OpenScene(const std::string& path);
        bool SaveScene();
        bool SaveSceneAs(const std::string& path);
        void StartSaveAs();
        void TestInGame();
        void PreRegisterBehaviors(const std::string& sceneText);
        void ImportDroppedFile(const std::string& path);

        // Pede confirmacao se houver alteracoes nao salvas.
        void RunAfterUnsavedCheck(std::function<void()> action);

        // Desfazer / refazer
        UndoStack::State CaptureState(const std::string& label) const;
        void RestoreState(const UndoStack::State& state);
        void RecordUndo(const std::string& label);   // ANTES de mudar algo
        void BeginEdit(const std::string& label);
        void CommitEdit();
        void TrackLastItem(const std::string& label); // depois de um campo do ImGui
        void Undo();
        void Redo();
        void MarkDirty();

        // Selecao e acoes em objetos
        Vertex::GameObject* GetSelected();
        void Select(Vertex::GameObject* object);
        int SelectionIndex() const;
        void SelectIndex(int index);
        Vertex::GameObject* CreatePrimitive(const char* kind, Vertex::GameObject* parent = nullptr);
        Vertex::GameObject* SpawnAsset(const std::string& relativePath, const Vertex::Vector3* position);
        void DuplicateSelected();
        void DeleteSelected();
        bool Reparent(Vertex::GameObject& object, Vertex::GameObject* newParent);
        Vertex::Vector3 DefaultSpawnPoint();
        void ApplyTexture(Vertex::GameObject& object, const std::string& relativePath);

        // Dialogos de arquivo (nativos do sistema; com reserva em texto)
        enum class DialogKind
        {
            OpenScene,
            SaveSceneAs,
            OpenProject,
            ChooseProjectParent,
            ChooseExportFolder,
            ImportAssets
        };

        void ShowFileDialog(DialogKind kind);
        void HandleDialogResult(DialogKind kind, const std::string& path);
        void ProcessDialogResults();
        static void SDLCALL OnDialogResult(void* userdata, const char* const* files, int filter);

        // -------------------------------------------------- EditorScene.cpp
        void DrawSceneView(float deltaTime);
        void DrawSceneToolbar();
        void UpdateEditorCamera(float deltaTime, bool hovered);

        // ---- Modo toque (Editor/EditorTouch.cpp): celular, tablet, tela de toque ----
        void SetTouchUI(bool enabled);           // interface maior + gestos
        void HandleTouchEvent(const SDL_Event& event);
        void UpdateTouch(float deltaTime);       // gestos do quadro (antes de desenhar)
        void UpdateTouchCamera(bool hovered);    // 1 dedo gira, 2 arrastam e dao zoom
        void ApplyTouchScroll();                 // arrastar o dedo rola as listas
        void DrawTouchBar();                     // botoes grandes sobre o viewport
        void DrawPhoneToolbar();                 // celular: botoes da barra principal dentro do menu
        bool PhoneLayout() const;                // tela estreita ou em pe: um painel por vez
        void ApplySafeArea();                    // celular: fora do entalhe/cantos arredondados
        void HandleBackButton();                 // botao "voltar" do Android
        void FocusSelected();
        void RenderSceneView();
        void DrawLightProbeInspector(Vertex::GameObject& object);
        void DrawReactionsInspector(Vertex::GameObject& object);
        void DrawMovementInspector(Vertex::GameObject& object);   // EditorMovement.cpp
        bool OpenReactionsAsBlocks(Vertex::GameObject& object);
        bool DrawPinValueField(const Vertex::PinDef& pin, std::string& value, const std::string& key);
        int reactionOpen = -1;          // reacao aberta na aba (indice)
        std::uint64_t reactionOpenObject = 0;
        void DrawLodInspector(Vertex::GameObject& object);
        void BuildGridLines(std::vector<Renderer::LineVertex>& lines) const;
        void BuildGameCameraLines(std::vector<Renderer::LineVertex>& lines) const;
        bool ScreenRay(float mouseX, float mouseY, Vertex::Vector3& origin, Vertex::Vector3& direction) const;
        Vertex::Vector3 DropPoint(float mouseX, float mouseY);

        // ------------------------------------------------- EditorPanels.cpp
        void DrawHierarchy();
        using ChildMap = std::unordered_map<const Vertex::GameObject*, std::vector<Vertex::GameObject*>>;
        void DrawHierarchyNode(Vertex::GameObject& object, const ChildMap& children);
        char hierarchyFilter[64] = {};   // busca na hierarquia
        char assetFilter[64] = {};       // busca nos Assets (no projeto inteiro)
        std::vector<std::string> assetAllFiles; // todos os arquivos (para a busca)
        bool showPreferences = false;
        bool showGuide = false;
        bool guideFocus = false;
        std::string guideFile;                 // "Tutorial.md"
        std::string guidePath;                 // caminho completo
        GuideDocument guideDoc;
        std::vector<float> guideHeadingY;      // onde cada bloco ficou (para o indice)
        int guideJump = -1;                    // bloco para onde rolar
        std::map<std::string, std::unique_ptr<Texture>> guideImages;
        std::unique_ptr<Texture> menuLogo; // logo da barra de menus
        void DrawPreferences();
        void ApplyTheme();               // aplica as preferencias de visual
        // Miniatura 3D de um modelo (renderizada uma vez e guardada).
        const Vertex::RenderTarget* ModelThumbnail(const std::string& relativePath);
        Vertex::Scene thumbScene;
        std::unordered_map<std::string, std::unique_ptr<Vertex::RenderTarget>> modelThumbs;
        int thumbsThisFrame = 0;

        // ---- Smart Setup (EditorSmartSetup.cpp; analise em SmartSetup.cpp) ----
        void OfferSmartSetup(Vertex::GameObject& object, bool fromDrop);
        Vertex::GameObject* SmartTarget();
        bool ApplySmartProfile(SmartProfile profile);
        void DrawSmartSetupCard();

        // Prefabs ligados (EditorPrefabs.cpp)
        std::string ReadPrefabText(const std::string& relative) const;
        std::vector<std::uint64_t> PrefabInstanceIds(const std::string& relative);   // "" = todas as copias
        Vertex::GameObject* FindById(std::uint64_t id);
        int PropagatePrefab(const std::string& relative, const std::string& oldText, const std::string& newText, std::uint64_t except);
        int RefreshLinkedPrefabs();
        void RefreshAllPrefabOverrides();
        void LinkSpawnedPrefab(Vertex::GameObject& root, const std::string& relative, const std::string& text);
        bool SaveObjectAsPrefab(Vertex::GameObject& object);
        bool ApplyPrefabInstance(Vertex::GameObject& root);
        bool RevertPrefabInstance(Vertex::GameObject& root);
        void UnlinkPrefabInstance(Vertex::GameObject& root);
        bool EnterPrefabMode(const std::string& relative);
        Vertex::GameObject* PrefabModeRoot();
        bool SavePrefabMode();
        void ExitPrefabMode();
        void RequestExitPrefabMode();
        void DrawPrefabBar(Vertex::GameObject& object);
        void RunPendingPrefabActions();
        bool InPrefabMode() const { return !prefabEditPath.empty(); }
        void DrawSmartSetupDialogs();
        void DrawSmartSetupInspector(Vertex::GameObject& object);
        std::uint64_t smartObject = 0;
        SmartAnalysis smartAnalysis;
        bool smartCardOpen = false;
        bool bakeProbesRequested = false;   // calcula as sondas de luz no proximo desenho da cena
        int lastProbesBaked = -1;
        int smartDialog = -1;                 // perfil com a janela de opcoes aberta (-1 = nenhum)
        PlayableOptions smartPlayable;
        EnemyOptions smartEnemy;
        VehicleOptions smartVehicle;
        DoorOptions smartDoor;
        CollectibleOptions smartCollectible;
        bool DrawSmartSetupObjectDialog();      // veiculo, porta, coletavel (true = desenhou)

        // ---- Vida, agente e navegacao (EditorGameplay.cpp) ----
        void DrawGameplayComponents(Vertex::GameObject& object);
        void DrawNavigationSettings();
        void DrawNavigationOverlay(float viewX, float viewY, float viewWidth, float viewHeight);
        bool showNavigation = false;

        // ---- Gameplay Composer (EditorMechanics.cpp) ----
        void DrawMechanicsInspector(Vertex::GameObject& object);
        void RefreshMechanicLibrary();
        bool AddMechanic(Vertex::GameObject& object, const Vertex::MechanicInfo& info);
        bool CustomizeMechanic(Vertex::GameObject& object, size_t index);
        std::vector<Vertex::MechanicInfo> mechanicLibrary;
        double mechanicLibraryTime = -100.0;

        // ---- Editor de Material (EditorMaterialEditor.cpp) ----
        void DrawMaterialEditor();
        void DrawMaterialEditorContent(bool dirty);
        void SetupMaterialPreview();
        void ShutdownMaterialEditor();
        void OnAssetMoved(const std::string& oldPath, const std::string& newPath);
        void OnAssetDeleted(const std::string& path);
        bool OpenMaterialEditor(const std::string& relativePath);   // abre (pergunta se ha mudancas)
        bool OpenMaterialNow(const std::string& relativePath);
        bool SaveMaterialEditor();
        void CloseMaterialEditor(bool discard);
        void MaterialUndo();
        void MaterialRedo();
        bool MaterialEditorFocused() const { return showMaterialEditor && materialPanelFocused && materialDoc.IsOpen(); }
        void SetMaterialShape(int shape);
        void RenderMaterialPreview(int size);
        void SyncMaterialPreviewToScene(bool force);
        int RefreshLinkedMaterials();                 // objetos ligados a .vmat pegam os valores do arquivo
        bool CreateMaterialAsset(const std::string& folder, std::string* createdPath = nullptr);
        void ApplyMaterialTextureSlot(int slot, const std::string& path);
        const Vertex::RenderTarget* MaterialThumbnail(const std::string& relativePath);
        void ForgetMaterialThumbnail(const std::string& relativePath);
        void InstallMaterialUndoHooks();
        void InstallSceneUndoHooks();

        bool showMaterialEditor = false;

        // ---- Script Visual (EditorGraphEditor.cpp): blocos .vgraph ----
        void DrawGraphEditor();
        void DrawGraphEditorContent();
        bool OpenGraphEditor(const std::string& relative);
        void OpenGraphEditorNow(const std::string& relative);
        bool SaveGraphEditor();
        bool CreateGraphAsset(const std::string& folder, std::string* created);
        void GraphRecord(const std::string& label, const std::string& before);
        void GraphUndo();
        void GraphRedo();
        void GraphDeleteSelected();
        void GraphDuplicateSelected();
        int GraphAddNode(const std::string& type, float x, float y);
        void DrawGraphNodeProperties(Vertex::GraphNode& node);
        bool GraphDirty() const { return !graphPath.empty() && graph.SaveToString() != graphSavedText; }
        bool GraphEditorFocused() const { return showGraphEditor && graphPanelFocused && !graphPath.empty(); }
        struct GraphUndoStep { std::string text; std::string label; int selected = 0; };
        bool showGraphEditor = false;
        bool graphPanelFocused = false;
        std::string graphPath;
        Vertex::VisualGraph graph;
        std::string graphSavedText;
        Vertex::CompileResult graphCompiled;
        std::string graphCompiledFrom;
        std::vector<GraphUndoStep> graphUndoSteps;
        std::vector<GraphUndoStep> graphRedoSteps;
        std::string graphFrameSnapshot;
        std::string graphMoveBefore;
        int graphSelected = 0;
        VertexNodeCanvas::State graphView;
        bool graphFramePending = false;
        char graphSearch[64] = {};
        std::map<std::string, std::array<char, 256>> graphFields;   // "no:pino" -> texto sendo digitado
        int graphFieldsFor = -1;
        float graphMenuX = 0.0f, graphMenuY = 0.0f;
        int graphPendingNode = 0;             // fio solto no vazio: ligar no bloco novo
        std::string graphPendingPin;
        bool graphPendingFromOutput = true;
        bool graphShowLua = false;
        std::string graphPendingOpen;
        std::vector<std::string> graphFiles;
        double graphFilesTime = -100.0;

        // ---- Perfilador (EditorProfiler.cpp) ----
        void DrawProfiler();
        bool showProfiler = false;
        bool showTimeline = false;

        // ---- Linha do Tempo (EditorTimeline.cpp) ----
        struct TimelineSnap
        {
            Vertex::Transform transform;
            bool active = true;
            Vertex::Vector3 color;
            bool hasLight = false;
            float lightIntensity = 0.0f;
            Vertex::Vector3 lightColor;
        };
        std::uint64_t timelineOwner = 0;
        int timelineIndex = 0;
        VertexTimelineCanvas::State timelineView;
        bool timelinePreview = false;      // a cena mostra a linha do tempo na hora da agulha
        bool timelinePlaying = false;      // tocando no editor
        bool timelineRecording = false;    // mexer nos objetos grava quadros
        bool timelineViewCamera = false;   // a vista do editor segue a camera do jogo
        bool timelineFitPending = true;
        std::map<std::uint64_t, TimelineSnap> timelineSnapshot;
        bool timelineCameraSaved = false;
        Vertex::Camera timelineCameraSnap;
        std::map<std::string, Vertex::Vector3> timelineApplied;   // ultimo valor posto por propriedade
        std::set<std::string> timelineTouched;                    // "id:propriedade" que a previa mexeu (so essas voltam)
        double timelineUndoTime = -10.0;
        int timelineRecorded = 0;          // quadros gravados (testes)
        char timelineNameBuffer[64] = {};
        std::uint64_t timelineNameFor = 0;
        int timelineNameIndex = -1;

        void DrawTimeline();
        void UpdateTimelineEditor(float deltaTime);
        void StartTimelinePreview();
        void StopTimelinePreview();
        Vertex::GameObject* TimelineOwner();
        Vertex::Timeline* CurrentTimeline();
        void SnapshotForTimeline(Vertex::GameObject* object);
        void RecordTimelineChanges(Vertex::GameObject& owner, Vertex::Timeline& timeline);
        void ApplyTimelinePreview(Vertex::GameObject& owner, Vertex::Timeline& timeline);
        bool profilerFrozen = false;
        std::array<float, 240> profilerFrozenFrames{};

        // ---- Editor de UI (EditorUIEditor.cpp): telas .vui ----
        void DrawUIEditor();
        void DrawUIEditorContent();
        bool OpenUIEditor(const std::string& relative);
        void OpenUIEditorNow(const std::string& relative);
        bool SaveUIEditor();
        bool CreateUIAsset(const std::string& folder, std::string* created);
        void UIEditorRecord(const std::string& label, const std::string& before);
        void UIEditorUndo();
        void UIEditorRedo();
        void UIEditorDelete();
        void UIEditorDuplicate();
        void UIEditorAdd(Vertex::UIElementType type);
        void RenderUIPreview(int width, int height, float displayWidth, float displayHeight);
        void DrawUIScreenInspector(Vertex::GameObject& object);
        bool UIEditorDirty() const { return !uiDocPath.empty() && uiDoc.SaveToString() != uiDocSavedText; }
        bool UIEditorFocused() const { return showUIEditor && uiPanelFocused && !uiDocPath.empty(); }
        struct UIUndoStep { std::string text; std::string label; int selected = -1; };
        bool showUIEditor = false;
        bool uiPanelFocused = false;
        std::string uiDocPath;                 // "" = nenhuma tela aberta
        Vertex::UILayout uiDoc;
        std::string uiDocSavedText;
        std::vector<UIUndoStep> uiUndoSteps;
        std::vector<UIUndoStep> uiRedoSteps;
        std::string uiFrameSnapshot;           // a tela no comeco do frame (para o desfazer dos campos)
        int uiSelected = -1;
        int uiResolution = 0;                  // 0 1280x720, 1 1920x1080, 2 1024x768, 3 720x1280
        int uiDrag = 0;                        // 0 nada, 1 movendo, 2 redimensionando
        float uiDragStartX = 0.0f, uiDragStartY = 0.0f;
        Vertex::UIRect uiDragStartRect;
        std::string uiDragBefore;
        int uiFieldsFor = -2;                  // elemento cujos textos estao nos campos
        char uiNameField[128] = {};
        char uiTextField[512] = {};
        char uiTargetField[256] = {};
        char uiValueField[128] = {};
        std::string uiPendingOpen;             // pergunta "salvar?" antes de abrir outra
        Vertex::RenderTarget uiTarget;
        Vertex::UIRenderer uiPreviewUI;
        bool uiPreviewReady = false;
        std::vector<std::string> uiFiles;
        double uiFilesTime = -100.0;
        bool materialPanelFocused = false;
        MaterialDocument materialDoc;
        Vertex::Scene materialScene;                  // so a pre-visualizacao (esfera, cubo...)
        Vertex::GameObject* materialObject = nullptr; // o material de trabalho mora nele
        Vertex::RenderTarget materialTarget;
        int materialShape = 0;                        // 0 esfera, 1 cubo, 2 plano, 3 cilindro
        float materialYaw = 0.65f;
        float materialPitch = 0.38f;
        float materialDistance = 2.8f;
        bool materialAutoRotate = true;
        bool materialSkyBackground = true;
        bool materialCommitPending = false;
        float materialPreviewX = 0.0f, materialPreviewY = 0.0f, materialPreviewSize = 0.0f;   // onde a previa esta na tela
        std::string materialLastSynced;               // texto ja copiado para os objetos da cena
        std::string materialPendingOpen;              // esperando "salvar/descartar" para abrir outro
        std::vector<std::string> materialFiles;       // .vmat do projeto (tela vazia)
        double materialFilesTime = -100.0;
        std::unordered_map<std::string, std::unique_ptr<Vertex::RenderTarget>> materialThumbs;
        void DrawStatusBar();
        int sceneObjectsDrawn = 0;       // numeros da cena (barra de status)
        int sceneObjectsCulled = 0;      // fora da camera (frustum culling)
        int sceneDrawCalls = 0;
        int hierarchyFound = 0;          // resultados da busca (autoteste)
        int assetFound = -1;
        float selfTestEyeX = -1.0f;      // olho do "Carro" na hierarquia (autoteste)
        float selfTestEyeY = -1.0f;
        void DrawCreateMenuItems(Vertex::GameObject* parent);
        void DrawInspector();
        void DrawObjectInspector(Vertex::GameObject& object);
        void DrawScriptInspector(Vertex::GameObject& object);
        void AssignScript(Vertex::GameObject& object, const std::string& relativePath);
        std::string CreateScriptFile(const std::string& name);
        void DrawSceneSettings();
        struct AssetEntry
        {
            std::string name;
            std::string relativePath;
            bool isFolder = false;
        };
        void DrawAssets();                // EditorContentBrowser.cpp
        void DrawConsole();
        void RefreshAssets();
        // Navegador de conteudo
        std::vector<std::string> assetHistory;     // pastas visitadas (voltar/avancar)
        int assetHistoryIndex = -1;
        void OpenAssetFolder(const std::string& folder, bool record = true);
        void DrawAssetFolderTree(const std::string& folder, int depth);
        void DrawAssetList(const std::vector<AssetEntry>& entries, std::string& open, std::string& action);
        void AssetContextMenu(const AssetEntry& entry, std::string& action);
        void ImportAssets(const std::vector<std::string>& files);
        bool ApplyMaterialAsset(Vertex::GameObject& object, const std::string& relativePath, bool recordUndo = true);
        bool SaveMaterialAsset(const Vertex::GameObject& object, const std::string& folder);
        std::string renamingAsset;                 // arquivo sendo renomeado
        char assetRenameBuffer[128] = "";
        std::string deletingAsset;                 // confirmacao de apagar
        std::string previewAsset;                  // painel de pre-visualizacao

        // ---------------------------------------------------- EditorPlay.cpp
        // Play / Pause / Stop dentro do editor.
        enum class PlayState
        {
            Editing,
            Playing,
            Paused
        };

        bool IsPlaying() const { return playState != PlayState::Editing; }
        void StartPlay();
        void StopPlay();
        void TogglePause();
        void StepFrame();
        void UpdatePlay(float deltaTime);
        void RouteGameEvent(const SDL_Event& event);
        void DrawPlayControls();
        const Vertex::Camera& ViewCamera() const;

        // Camera do jogo como "objeto" (selecionar, gizmo, previa).
        void SelectGameCamera();
        void DrawCameraInspector();
        static Vertex::Matrix4 CameraMatrix(const Vertex::Camera& camera);
        static void ApplyCameraMatrix(Vertex::Camera& camera, const Vertex::Matrix4& world);
        bool PickGameCamera(const Vertex::Vector3& origin, const Vertex::Vector3& direction, float& distance) const;

        // ------------------------------------------------ EditorSelfTest.cpp
        // Autoteste: usa a interface de verdade, com eventos de mouse e
        // teclado falsos (clicar na cena, Ctrl+D, Ctrl+Z, arrastar o gizmo).
        void SelfTestStep();
        void SelfTestCheck(bool ok, const char* what);
        void PushMouseMove(float x, float y);
        void PushMouseButton(bool down, float x, float y);
        void PushKey(SDL_Keycode key, SDL_Scancode scancode, SDL_Keymod mod, bool down);
        bool ProjectToView(const Vertex::Vector3& world, float& outX, float& outY) const;

    public:
        int GetSelfTestFailures() const { return selfTestFailures; }
        int GetExitCode() const { return exitCode; }

    private:
        // ----------------------------------------------------------- estado
        Options options;

        SDL_Window* window;
        Renderer renderer;
        Vertex::DebugUI ui;
        Vertex::Scene scene;
        Vertex::AssetCache assets;

        bool sdlInitialized;
        bool running;
        int frameCount;
        Uint64 lastTicks;

        std::string prefPath;           // preferencias do editor
        EditorSettings settings;
        EditorProject project;

        std::string lastTitle;
        std::string scenePath;          // absoluto ("" = cena nova, nunca salva)
        bool dirty;

        std::uint64_t selectedId;

        // Desfazer
        UndoStack undo;
        UndoStack::State pendingEdit;
        bool editPending;

        // Painel da cena
        Vertex::RenderTarget sceneTarget;
        Vertex::Camera editorCamera;
        Vertex::TransformGizmo gizmo;
        float viewX, viewY, viewWidth, viewHeight;
        bool viewHovered;
        bool flying;
        float flyDeltaX, flyDeltaY;
        bool gizmoDragging;
        bool clickStartedInView;
        bool clickOnGizmo = false;
        bool panning = false;
        bool orbiting = false;
        float clickStartX, clickStartY;
        bool focusAnimating;
        Vertex::Vector3 focusFrom, focusTo;
        float focusTime;
        float orbitDistance;

        // Painéis
        bool showHierarchy, showInspector, showAssets, showConsole;
        bool resetLayout;
        std::uint64_t renamingId;
        char renameBuffer[128];
        bool renameFocus;
        std::function<void()> deferredAction;   // acao da hierarquia (roda depois de desenhar a arvore)

        // Inspetor: campos de texto para adicionar propriedade/comportamento.
        char newPropertyName[64] = "";
        int newPropertyType = 1;
        char newBehaviorName[64] = "";

        // Assets

        std::string assetFolder;        // relativo ao projeto ("" = raiz)
        std::vector<AssetEntry> assetEntries;
        void DrawAssetGrid(const std::vector<AssetEntry>& entries, std::string& open, std::string& action);
        std::vector<std::string> assetFolders; // todas as pastas (arvore)
        float assetRefreshTimer;

        // Console
        bool consoleShowInfo, consoleShowWarnings, consoleShowErrors;
        char consoleFilter[128];
        unsigned long long consoleSeenVersion;

        // Popups e dialogos
        std::function<void()> pendingAction;     // depois de "salvar alteracoes?"
        bool openUnsavedPopup;
        Autosave autosave;
        std::vector<RecoveryEntry> recoveryEntries;   // copias oferecidas ao abrir o projeto
        int recoveryChoice = 0;
        bool openRecoveryPopup = false;
        bool runPendingAfterSave;
        bool openShortcutsPopup;
        bool openAboutPopup = false;

        // Pre-visualizacao de animacoes no editor (fora do Play).
        void DrawSurfaceInspector(Vertex::GameObject& object);
        void DrawTerrainInspector(Vertex::GameObject& object);   // painel do Editor de Terreno
        void DrawTerrainComponent(Vertex::GameObject& object);   // resumo no Inspetor
        void DrawJointInspector(Vertex::GameObject& object);
        void DrawVehicleInspector(Vertex::GameObject& object);

        // ---- Modo terreno: pinceis na cena (EditorTerrain.cpp) ----
        bool terrainSculpt = false;    // modo terreno ligado
        int terrainBrush = 0;          // Terrain::Brush da ferramenta escolhida
        float brushRadius = 4.0f;
        float brushStrength = 4.0f;
        float brushFalloff = 0.5f;
        bool brushSquare = false;
        float brushRotation = 0.0f;
        std::string brushMaskPath;
        Vertex::Terrain::BrushMask brushMask;
        float terraceStep = 1.0f;
        float noiseScale = 4.0f;
        int noiseSeed = 7;
        float rampWidth = 4.0f;
        bool rampDragging = false;
        Vertex::Vector3 rampStart;
        int paintLayer = 0;
        float flatHeight = 1.5f;
        Vertex::Terrain::AutoPaintRules autoPaint;
        int foliageType = 0;            // tipo de folhagem do pincel
        unsigned int foliageSeed = 1;   // muda a cada pincelada
        int foliageFillLayer = -1;      // preencher: so nesta camada (-1 = tudo)
        float waterLevel = 1.0f;        // altura da agua criada pelo terreno
        int terrainSeed = 1;
        float terrainRoughness = 0.5f;
        bool brushHover = false;
        bool sculpting = false;
        float flattenTarget = 0.0f;
        Vertex::Vector3 brushPoint;
        bool RayTerrain(const Vertex::GameObject& object, const Vertex::Vector3& origin, const Vertex::Vector3& direction, Vertex::Vector3& hit) const;
        void UpdateTerrainSculpt(float deltaTime, float mouseX, float mouseY, bool viewHovered);
        bool TerrainModeActive() const;
        void SetTerrainMode(bool on);
        int EffectiveTerrainTool() const;   // com Shift: suavizar
        struct ScreenRect { float x0 = 0, y0 = 0, x1 = 0, y1 = 0; };
        ScreenRect TerrainToolbarRect() const;  // barra de ferramentas sobre a cena
        void DrawTerrainOverlay(bool viewHovered);
        void LoadBrushMask(const std::string& asset);
        void DrawTerrainLayers(Vertex::GameObject& object);
        void DrawTerrainFoliage(Vertex::GameObject& object);
        void DrawWaterInspector(Vertex::GameObject& object);
        Vertex::GameObject* CreateWaterFor(Vertex::GameObject* terrain, float height);
        static const char* TerrainToolName(int tool);
        static int TerrainToolCount();            // pinceis na ordem da barra
        static int TerrainToolBrush(int index);
        static const char* TerrainToolKey(int index);
        void DrawParticlesInspector(Vertex::GameObject& object);
        void DrawLookSettings();
        bool previewAnimations = false;
        void StopAnimationPreview();
        bool openHub;

        bool showGameSettings = false;
        bool showExport = false;
        char exportFolder[512] = "";
        bool exportPack = false;
        bool hasExportReport = false;
        ExportReport lastExport;
        std::vector<std::string> sceneFiles;  // .vscene do projeto (cena inicial)
        bool hubVisible = false;
        // Modo prefab: o prefab sozinho na cena; a cena de verdade fica guardada.
        struct PrefabSavedScene
        {
            std::string sceneText;
            std::string scenePath;
            bool dirty = false;
            int selection = -1;
            Vertex::Vector3 cameraPosition;
            Vertex::Vector3 cameraRotation;
            UndoStack undo;
        };
        std::string prefabEditPath;      // "" = editando a cena
        std::string prefabEnterText;     // como o prefab era ao entrar
        bool prefabSavedOnce = false;
        bool enteringPrefab = false;
        PrefabSavedScene prefabSaved;
        std::uint64_t prefabBarRoot = 0;
        float prefabBarTimer = 0.0f;
        int prefabBarCount = 0;
        bool prefabBarMissing = false;
        std::string pendingPrefabOpen;
        int pendingPrefabAction = 0;     // 1 aplicar, 2 reverter, 3 desligar
        std::uint64_t pendingPrefabRoot = 0;
        bool hubScreen = false;          // so a tela inicial nesta frame (editor escondido)
        int hubPage = 0;                 // 0 projetos, 1 novo projeto
        char hubSearch[128] = {};
        char newProjectName[128];
        int newProjectTemplate = 0;      // 0 vazio, 1 plataforma, 2 carro, 3 personagem
        char newProjectParent[512];
        std::string hubError;

        // Reserva quando o dialogo nativo nao esta disponivel.
        bool openPathPopup;
        DialogKind pathPopupKind;
        char pathBuffer[512];

        struct DialogResult
        {
            DialogKind kind;
            std::string path;
            bool failed;
        };

        std::mutex dialogMutex;
        std::vector<DialogResult> dialogResults;
        bool dialogOpen;

        SDL_Process* gameProcess;

        // Play
        PlayState playState = PlayState::Editing;
        UndoStack::State playSnapshot;
        bool dirtyBeforePlay = false;
        bool stepRequested = false;
        float playTime = 0.0f;
        Vertex::Input gameInput;
        Vertex::FreeCameraController gameCameraController;
        Vertex::AudioSystem audio;
        bool audioTried = false;
        bool audioReady = false;
        bool sceneFocused = false;
        bool wantSceneFocus = false;
        int focusAttempts = 0;

        // Scripts Lua (rodam no Play; editando, so leem as variaveis).
        Vertex::ScriptSystem scripts;
        Vertex::UIRenderer gameUI;
        Vertex::Font scriptFont;
        std::string pendingPlayScene;   // Scene.Load pedido por um script no Play
        bool quitPlayRequested = false; // Game.Quit no Play = parar
        float scriptReloadTimer = 0.0f;
        std::vector<std::string> scriptFiles; // .lua do projeto (para escolher no inspetor)
        char newScriptName[64] = "";

        // Camera do jogo selecionada (em vez de um objeto) e a previa dela.
        bool cameraSelected = false;
        Vertex::RenderTarget previewTarget;
        float previewWidth = 0.0f, previewHeight = 0.0f;

        // Autoteste
        int selfTestFrame = 0;
        int selfTestFailures = 0;
        int exitCode = 0;
        int selfTestChecks = 0;
        int selfTestCandidate = 0;
        float selfTestX = 0.0f, selfTestY = 0.0f;
        float selfTestDirX = 1.0f, selfTestDirY = 0.0f;
        float selfTestValue = 0.0f;
        Vertex::Vector3 selfTestVector;
        std::string selfTestText, selfTestText2;
        float selfTestPlayTime = 0.0f;
        std::uint64_t selfTestId = 0;
        int selfTestCount = 0;
        bool selfTestDirty = false;
    };
}
