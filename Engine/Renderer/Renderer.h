#pragma once

#include <SDL3/SDL.h>

#include "../Math/Frustum.h"
#include "../Math/Matrix4.h"
#include "../Math/Transform.h"

#include "../Rendering/Mesh.h"
#include "../Rendering/GPUMesh.h"
#include "../Rendering/Shader.h"
#include "../Rendering/Material.h"
#include "../Rendering/ShadowMap.h"
#include "../Rendering/Texture.h"
#include "../Rendering/RenderTarget.h"
#include "../RHI/RHI.h"
#include "../Scenes/Terrain.h"

#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include "DirectionalLight.h"

namespace Vertex
{
    struct Terrain;
    struct Model;
    class Camera;
    class Scene;
    class GameObject;
}

/*
    Renderer da engine. Desenha pela RHI (Engine/RHI): hoje o backend e o
    OpenGL 3.3; a proxima etapa e o Vulkan pelo SDL_GPU.

    Fluxo por frame (feito pelo Engine):
        renderer.BeginFrame(cor de fundo);
        scene.Render(renderer);   // passe de sombra + passe principal
        renderer.EndFrame();      // troca os buffers
*/
class Renderer
{
public:
    struct FrameStats
    {
        int drawCalls = 0;
        int objectsRendered = 0;
        int objectsCulled = 0;      // fora da camera: nem foram desenhados (frustum culling)
        int shadowCastersCulled = 0; // fora do alcance da sombra (sol, spots, lampadas)
    };

    Renderer();
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    // backend: OpenGL (padrao) ou Vulkan. A janela tem que ter sido criada
    // com RHI::PrepareWindow(backend).
    bool Initialize(SDL_Window* window, Vertex::RHI::Backend backend = Vertex::RHI::Backend::OpenGL);

    // Abre a janela e inicia o renderer, tentando os backends na ordem da
    // preferencia (Auto: Vulkan, depois OpenGL). Se um falhar (sem driver,
    // placa sem Vulkan 1.3, shader sem SPIR-V...), fecha a janela e tenta o
    // proximo. nullptr: nenhum deu. GetFallbackReason() diz por que o
    // primeiro nao foi (vazio se foi).
    SDL_Window* CreateWindowAndDevice(const char* title, int width, int height, unsigned long long extraFlags,
                                      Vertex::RHI::Preference preference);
    const std::string& GetFallbackReason() const { return fallbackReason; }

    void Shutdown();

    void BeginFrame(const Vertex::Vector3& clearColor = Vertex::Vector3(0.05f, 0.05f, 0.08f));

    void EndFrame();

    Shader* GetDefaultShader();
    const Shader* GetDefaultShader() const;

    bool UploadMesh(const Vertex::Mesh& mesh, Vertex::GPUMesh& gpuMesh);

    void DestroyGPUMesh(Vertex::GPUMesh& gpuMesh);

    // Como UploadMesh, mas objetos com a MESMA malha (copias de um modelo,
    // cubos, esferas...) usam os mesmos buffers na placa. A malha e
    // reconhecida pelo conteudo (vertices e indices); DestroyGPUMesh solta a
    // referencia e os buffers saem com a ultima copia.
    bool UploadSharedMesh(const Vertex::Mesh& mesh, Vertex::GPUMesh& gpuMesh);
    int GetSharedMeshCount() const { return static_cast<int>(sharedMeshes.size()); }   // malhas diferentes na placa
    int GetSharedMeshReferences() const;                                                 // objetos usando elas

    // Frustum culling: nao desenha o que esta fora da camera (nem, nas
    // sombras, fora do alcance da luz). Ligado por padrao;
    // VERTEX_NO_CULLING=1 desliga (para comparar imagens).
    void SetFrustumCulling(bool enabled) { frustumCulling = enabled; }
    bool IsFrustumCulling() const { return frustumCulling; }

    // Desenha a cena inteira (sombras + objetos).
    void RenderScene(const Vertex::Scene& scene);

    Vertex::ShadowMap& GetShadowMap();

    // Desenha os colisores da fisica em linhas (para depurar):
    // verde = Static, laranja = Dynamic, azul = Kinematic, amarelo = gatilho.
    void SetDebugDrawColliders(bool enabled);
    bool GetDebugDrawColliders() const;

    // Modo arame: so as arestas dos triangulos (o editor usa no viewport).
    void SetWireframe(bool enabled) { wireframe = enabled; }
    bool GetWireframe() const { return wireframe; }

    // Salva o que foi desenhado neste frame em PNG.
    // Chame depois de RenderScene() e antes de EndFrame().
    bool SaveScreenshot(const char* path);

    /*
        Onde desenhar: nullptr = a janela (padrao); ou uma imagem
        (RenderTarget), usada pelo editor para mostrar a cena num painel.
        BeginFrame/RenderScene/DrawLines usam o tamanho do destino.
    */
    void SetRenderTarget(Vertex::RenderTarget* target);
    Vertex::RenderTarget* GetRenderTarget() const;

    // Tamanho de onde se esta desenhando agora (janela ou RenderTarget).
    void GetTargetSize(int& width, int& height) const;

    // Linhas coloridas (pares de pontos), para grade, eixos e ajudas
    // visuais. fadeDistance > 0: as linhas somem aos poucos longe da
    // camera (usado na grade do chao).
    struct LineVertex
    {
        Vertex::Vector3 position;
        float r = 1.0f, g = 1.0f, b = 1.0f, a = 1.0f;
    };

    void DrawLines(
        const std::vector<LineVertex>& vertices,
        const Vertex::Camera& camera,
        bool depthTest = true,
        float fadeDistance = 0.0f
    );

    // Contorno colorido em volta dos objetos (selecao do editor).
    // Chame depois de RenderScene, com o mesmo destino ligado.
    void DrawOutline(
        const std::vector<const Vertex::GameObject*>& objects,
        const Vertex::Camera& camera,
        const Vertex::Vector3& color,
        int thicknessPixels = 2
    );

    void SetVSync(bool enabled);

    void GetDrawableSize(int& width, int& height) const;

    const FrameStats& GetStats() const;

    // Contexto nativo para a interface do editor (Dear ImGui ainda desenha em OpenGL).
    SDL_GLContext GetGLContext() const;

private:
    bool LoadShaders();

    void RenderShadowPass(const Vertex::Scene& scene);

    // transparent = false: solidos e recortes; true: translucidos (de tras para frente).
    void RenderMainPass(const Vertex::Scene& scene, bool transparent);

    // Desenha um objeto com o shader padrao (material, ossos, lados).
    void DrawLitObject(const Shader& shader, const Vertex::GameObject& object);

    // Terreno com camadas: liga as texturas e o mapa de pintura.
    bool BindTerrainLayers(const Shader& shader, const Vertex::GameObject& object);

    // Mapa de pintura de cada terreno na GPU (reenviado quando muda).
    struct TerrainSplatGPU
    {
        Vertex::RHI::TextureHandle texture;           // pesos das camadas 1-4 (RGBA)
        Vertex::RHI::TextureHandle texture2;          // pesos das camadas 5-8
        unsigned int version = 0;
        int resolution = 0;
        unsigned long long lastUsed = 0;

        // Texturas das camadas juntas (uma "pilha" de cor e outra de relevo).
        Vertex::RHI::TextureHandle albedoArray;
        Vertex::RHI::TextureHandle normalArray;
        int arraySize = 0;
        std::vector<const void*> signature;   // quais texturas estao na pilha
    };

    std::unordered_map<const Vertex::GameObject*, TerrainSplatGPU> terrainSplats;
    std::vector<unsigned char> splatScratch;
    Vertex::RHI::FramebufferHandle terrainBlitFramebuffers[2];
    bool terrainArraysSupported = true;
    void UpdateTerrainArrays(TerrainSplatGPU& gpu, const Vertex::Terrain& terrain);

    // ---- Folhagem (RendererFoliage.cpp) ----
    struct FoliageCell
    {
        unsigned int first = 0;
        unsigned int count = 0;
        Vertex::Vector3 center;
        float radius = 0.0f;
    };

    struct FoliageTypeGPU
    {
        Vertex::RHI::BufferHandle instanceBuffer;
        std::vector<FoliageCell> cells;
        size_t instances = 0;
    };

    struct TerrainFoliageGPU
    {
        unsigned int version = ~0u;
        Vertex::Matrix4 world;
        std::vector<FoliageTypeGPU> types;
        unsigned long long lastUsed = 0;
    };

    std::unordered_map<const Vertex::GameObject*, TerrainFoliageGPU> terrainFoliage;
    Vertex::GPUMesh builtinFoliage[7];
    float builtinFoliageHeight[7] = {};
    std::unordered_map<const Vertex::Model*, std::vector<Vertex::GPUMesh>> foliageModels;
    size_t lastFoliageInstances = 0;

    const Vertex::GPUMesh* GetBuiltinFoliage(int shape, float& height);
    std::vector<Vertex::GPUMesh>* GetFoliageModel(const Vertex::Model* model);
    void UpdateFoliage(TerrainFoliageGPU& gpu, const Vertex::GameObject& object);
    // frustum: so as celulas que encostam nele (nullptr = sem frustum culling).
    void DrawFoliage(const Vertex::Scene& scene, const Shader& shader, bool shadowPass, const Vertex::Frustum* frustum = nullptr);
    void DrawFoliageInstances(const Vertex::GPUMesh& mesh, const FoliageTypeGPU& type, const Vertex::Vector3& eye,
                              const Vertex::Vector3& forward, float minDistance, float maxDistance, bool shadowPass, bool impostor = false, const Vertex::Frustum* frustum = nullptr);
    void ReleaseFoliage(bool all);

    // ---- Agua ----
    void CopyWaterDepth(int width, int height);
    bool BindWater(const Shader& shader, const Vertex::GameObject& object);
    Vertex::RHI::FramebufferHandle waterDepthFramebuffer;
    Vertex::RHI::TextureHandle waterDepthTexture;
    int waterDepthWidth = 0;
    int waterDepthHeight = 0;
    bool waterDepthReady = false;
    float frameTime = 0.0f;
    int frameWidth = 0;
    int frameHeight = 0;

    void ReleaseUnusedTerrainSplats(bool all);

    // ---- Efeitos (RendererEffects.cpp) ----
    struct PostTargets
    {
        int width = 0;
        int height = 0;
        Vertex::RHI::FramebufferHandle hdrFramebuffer;
        Vertex::RHI::TextureHandle hdrColor;          // RGBA16F: luz sem limite
        Vertex::RHI::TextureHandle hdrDepth;          // profundidade (copiada para o destino no fim)
        Vertex::RHI::FramebufferHandle ldrFramebuffer;
        Vertex::RHI::TextureHandle ldrColor;          // imagem final antes do FXAA

        struct Mip { Vertex::RHI::FramebufferHandle framebuffer; Vertex::RHI::TextureHandle texture; int width = 0; int height = 0; };
        std::vector<Mip> bloom;

        Vertex::RHI::FramebufferHandle aoFramebuffer;     // SSAO (metade do tamanho)
        Vertex::RHI::TextureHandle aoTexture;
        int aoWidth = 0;
        int aoHeight = 0;

        unsigned long long lastUsed = 0;
    };

    struct FrameLight
    {
        const Vertex::GameObject* object = nullptr;
        int shadowSlot = -1;   // -1 sem sombra; 0-3 spot; 4-5 lampada
    };

    bool LoadEffectShaders();
    PostTargets* GetPostTargets(int width, int height);
    void DestroyPostTargets(PostTargets& targets);
    void DestroyEffects();

    void SelectLights(const Vertex::Scene& scene);
    bool EnsureLocalShadowMaps();
    void RenderLocalShadows(const Vertex::Scene& scene);
    void DrawShadowCasters(const Vertex::Scene& scene, const Vertex::Matrix4& lightSpace);   // lightSpace: para cortar o que a luz nao alcanca

    void RenderSky(const Vertex::Scene& scene);
    void RenderParticles(const Vertex::Scene& scene);
    void RenderPostProcess(const Vertex::Scene& scene, PostTargets& targets);

    void RenderColliderDebug(const Vertex::Scene& scene);

    void ApplyFrameUniforms(const Shader& shader, const Vertex::Scene& scene);

    // Envia os ossos do animador (se a malha tiver esqueleto).
    void ApplySkinning(const Shader& shader, const Vertex::GameObject& object);

    void DrawGPUMesh(const Vertex::GPUMesh& mesh);

    void RestoreViewport();

    bool EnsureDebugShader();

    SDL_Window* window;

    bool deviceReady = false;

    Shader defaultShader;

    Shader shadowShader;

    Vertex::ShadowMap shadowMap;

    // Sombras do sol em cascata (seguem a camera): 3 faixas.
    static constexpr int CascadeCount = 3;
    Vertex::ShadowMap cascadeMaps[CascadeCount];
    float cascadeSplits[CascadeCount] = {};
    bool cascadesActive = false;
    bool cascadesFailed = false;

    // Recursos do desenho de colisores (criados no primeiro uso).
    Shader debugShader;
    Vertex::GPUMesh debugCube;
    Vertex::GPUMesh debugSphere;
    bool debugDrawColliders;
    bool wireframe = false;

    Vertex::RenderTarget* renderTarget;

    // Linhas (DrawLines).
    Shader lineShader;
    Vertex::RHI::VertexInputHandle lineVao;
    Vertex::RHI::BufferHandle lineVbo;
    size_t lineCapacity;

    // Contorno (DrawOutline).
    Vertex::RenderTarget outlineMask;
    Shader outlineShader;
    Vertex::RHI::VertexInputHandle emptyVao;

    FrameStats stats;

    // ---- Efeitos ----
    Shader skyShader;
    Shader postShader;
    Shader fxaaShader;
    Shader bloomDownShader;
    Shader bloomUpShader;
    Shader particleShader;
    bool effectsReady = false;

    std::vector<PostTargets> postTargets;
    unsigned long long frameCounter = 0;

    std::vector<FrameLight> frameLights;

    static constexpr int MaxSpotShadows = 4;
    static constexpr int MaxPointShadows = 2;
    static constexpr int SpotShadowSize = 1024;
    static constexpr int PointShadowSize = 512;

    Vertex::RHI::FramebufferHandle spotShadowFramebuffers[MaxSpotShadows];
    Vertex::RHI::TextureHandle spotShadowTextures[MaxSpotShadows];
    Vertex::Matrix4 spotShadowMatrices[MaxSpotShadows];
    Vertex::RHI::FramebufferHandle pointShadowFramebuffer;
    Vertex::RHI::TextureHandle pointShadowTextures[MaxPointShadows];
    bool localShadowsReady = false;
    bool localShadowsFailed = false;

    Vertex::RHI::VertexInputHandle particleVao;
    Vertex::RHI::BufferHandle particleVbo;
    size_t particleCapacity = 0;
    Texture defaultParticleTexture;
    std::vector<float> particleVertices;

    // ---- Iluminacao indireta, ceu fisico e LOD (RendererLighting.cpp) ----
    struct ProbeGPU
    {
        Vertex::RHI::TextureHandle cube;              // reflexo (cubo 64x64 com mipmaps)
        bool baked = false;
    };

    struct FrameProbe
    {
        const Vertex::GameObject* object = nullptr;
        Vertex::Vector3 position;
        float radius = 0.0f;
        Vertex::Vector3 sh[9];
        Vertex::RHI::TextureHandle cube;
    };

    struct LodGPU
    {
        Vertex::GPUMesh levels[2];
        size_t sourceVertices = 0;
        size_t sourceIndices = 0;
        float quality[2] = { 0.0f, 0.0f };
        unsigned long long lastUsed = 0;
    };

    struct ImpostorGPU
    {
        Vertex::RHI::TextureHandle color;             // fotos em volta da planta (RGBA16F)
        Vertex::RHI::TextureHandle normal;            // normais vistas de cada lado
        Vertex::Vector3 size;           // largura, altura e base (y minimo)
        bool ok = false;
    };

    static constexpr int ImpostorFrames = 8;
    static constexpr int ImpostorFrameSize = 128;

    bool EnsureLightingResources();
    void ReleaseLighting();
    void UpdateEnvironment(const Vertex::Scene& scene);
    void ApplyIndirectFrameUniforms(const Shader& shader, const Vertex::Scene& scene);
    void ApplyIndirectObjectUniforms(const Shader& shader, const Vertex::GameObject* object);
    void SetPhysicalSkyUniforms(const Shader& shader, const Vertex::Scene& scene);
    void GatherProbes(const Vertex::Scene& scene);
    void RenderSSAO(const Vertex::Scene& scene, PostTargets& targets);
    const Vertex::GPUMesh& SelectLodMesh(const Vertex::GameObject& object);
    bool IsLodCulled(const Vertex::GameObject& object) const;
    const ImpostorGPU* GetImpostor(const Vertex::Terrain::FoliageType& type);
    bool CaptureImpostor(ImpostorGPU& out, const std::vector<const Vertex::Mesh*>& meshes, const std::vector<const Texture*>& textures,
                         const std::vector<Vertex::Vector3>& colors);

    Shader ssaoShader;
    Shader impostorCaptureShader;
    bool lightingTried = false;
    bool lightingReady = false;
    Vertex::RHI::TextureHandle atmosphereTexture;
    Vertex::RHI::FramebufferHandle atmosphereFramebuffer;
    Vertex::RHI::TextureHandle environmentTexture;
    Vertex::RHI::FramebufferHandle environmentFramebuffer;
    bool environmentReady = false;
    std::string environmentKey;
    unsigned long long environmentSHFrame = 0;
    Vertex::Vector3 skySH[9];
    Vertex::Vector3 skyHorizon;          // cor do ceu no horizonte (nevoa do ceu fisico)
    bool skySHReady = false;
    Vertex::Vector3 frameSH[9];         // luz ambiente padrao deste frame
    bool frameUsesSH = false;
    bool objectSHChanged = false;
    std::unordered_map<const Vertex::GameObject*, ProbeGPU> probeCubes;
    std::vector<FrameProbe> frameProbes;
    bool bakingProbes = false;
    // LOD guardado pela malha: copias do mesmo modelo dividem as versoes simplificadas.
    struct MeshKey
    {
        unsigned long long a = 0, b = 0;
        bool operator==(const MeshKey& other) const { return a == other.a && b == other.b; }
    };
    struct MeshKeyHash
    {
        size_t operator()(const MeshKey& key) const { return static_cast<size_t>(key.a ^ (key.b * 0x9E3779B97F4A7C15ull)); }
    };
    std::unordered_map<MeshKey, LodGPU, MeshKeyHash> lodMeshes;

    struct SharedMesh
    {
        Vertex::GPUMesh mesh;
        int references = 0;
    };
    std::unordered_map<MeshKey, SharedMesh, MeshKeyHash> sharedMeshes;
    bool frustumCulling = true;

    // Caixa do objeto no mundo encosta no frustum? (sem malha/bounds: sim)
    bool IsInFrustum(const Vertex::GameObject& object, const Vertex::Frustum& frustum) const;
    std::map<std::string, ImpostorGPU> impostors;
    Vertex::GPUMesh impostorQuad;
    Vertex::RHI::FramebufferHandle probeFramebuffer;
    Vertex::RHI::TextureHandle probeColor;
    Vertex::RHI::TextureHandle probeDepth;
    Vertex::Vector3 lastEye;

public:
    // Calcula as sondas de luz da cena (luz indireta e reflexo de cada uma).
    // Devolve quantas foram calculadas. Precisa do contexto OpenGL.
    int BakeLightProbes(Vertex::Scene& scene);
    // Luz ambiente do ceu em harmonicos esfericos (testes e depuracao).
    bool GetSkySH(Vertex::Vector3 out[9]) const;
    // Impostores prontos (testes).
    size_t GetImpostorCount() const { return impostors.size(); }
    size_t GetLastImpostorCount() const { return lastImpostorInstances; }
    size_t lastImpostorInstances = 0;
    // Objetos desenhados com uma versao simplificada (LOD) no ultimo frame.
    size_t GetLastLodDraws() const { return lastLodDraws; }
    size_t lastLodDraws = 0;

public:
    // Quantas particulas foram desenhadas no ultimo frame (depuracao/testes).
    size_t GetLastParticleCount() const { return lastParticleCount; }
    // Plantas desenhadas no ultimo frame (depuracao/testes).
    size_t GetLastFoliageCount() const { return lastFoliageInstances; }

private:
    size_t lastParticleCount = 0;
    std::string fallbackReason;
};
