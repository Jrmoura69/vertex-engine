#include "Renderer.h"

#include <cstdlib>

#include "Camera.h"
#include "DirectionalLight.h"

#include "RendererRHI.h"
#include "../Scenes/Scene.h"
#include "../Scenes/GameObject.h"
#include "../Physics/PhysicsWorld.h"

#include <SDL3_image/SDL_image.h>

#include <cstddef>
#include <algorithm>
#include <cmath>
#include <string>
#include <cstring>
#include <iostream>
#include <vector>

namespace
{
    // Unidades de textura usadas pelo shader padrao.
    constexpr unsigned int AlbedoTextureUnit = 0;
    constexpr unsigned int ShadowTextureUnit = 1;
    constexpr unsigned int NormalTextureUnit = 2;
    constexpr unsigned int MetalRoughTextureUnit = 3;
    constexpr unsigned int EmissionTextureUnit = 4;
    constexpr unsigned int SkyTextureUnit = 5;
    constexpr unsigned int SpotShadowTextureUnit = 6;   // 6, 7, 8, 9
    constexpr unsigned int PointShadowTextureUnit = 10; // 10, 11
    constexpr unsigned int CascadeTextureUnit = 12;     // 12, 13 (a primeira usa a 1)
    // 14-16: terreno pintado e 3/4 reaproveitados (ver RendererFoliage.cpp).

    Vertex::Vector3 ToLinear(const Vertex::Vector3& c)
    {
        return Vertex::Vector3(std::pow(std::max(c.x, 0.0f), 2.2f),
                               std::pow(std::max(c.y, 0.0f), 2.2f),
                               std::pow(std::max(c.z, 0.0f), 2.2f));
    }
}

Renderer::Renderer()
    : window(nullptr),
      debugDrawColliders(false),
      renderTarget(nullptr),
      lineCapacity(0)
{
}

Renderer::~Renderer()
{
    Shutdown();
}

bool Renderer::Initialize(SDL_Window* newWindow, RHI::Backend backend)
{
    if (!newWindow)
    {
        std::cerr << "Renderer: janela invalida.\n";
        return false;
    }

    window = newWindow;

    // O dispositivo grafico (RHI). A janela foi criada com RHI::PrepareWindow.
    if (!RHI::CreateDevice(backend, window))
    {
        std::cerr << "Renderer: erro ao criar o dispositivo grafico.\n";
        window = nullptr;
        return false;
    }

    deviceReady = true;
    frustumCulling = std::getenv("VERTEX_NO_CULLING") == nullptr;

    std::cout << "Graficos: " << RHI::BackendName(GPU().GetBackend()) << "\n"
              << "Versao: " << GPU().GetInfo().version << "\n"
              << "GPU: " << GPU().GetInfo().device << "\n";

    // Profundidade LESS e faces de tras descartadas (metade do trabalho para malhas fechadas).
    GPU().ResetState();

    if (!LoadShaders())
    {
        Shutdown();
        return false;
    }

    // Sem sombras o jogo ainda funciona, entao nao e erro fatal.
    if (!shadowMap.Initialize(2048, 2048))
    {
        std::cerr << "Renderer: sombras desativadas (ShadowMap falhou).\n";
    }

    SetVSync(true);

    // Terreno pintado usa as unidades de textura ate a 18 (e o numero da
    // unidade, nao quantas o shader usa: no celular o shader fica com 16).
    const int textureUnits = GPU().GetInfo().maxCombinedTextureUnits;
    terrainArraysSupported = textureUnits >= 19;

    if (!terrainArraysSupported)
    {
        std::cerr << "Renderer: so " << textureUnits << " unidades de textura; terreno pintado so com cores.\n";
    }

    std::cout << RHI::BackendName(GPU().GetBackend()) << " inicializado com sucesso.\n";

    return true;
}

SDL_Window* Renderer::CreateWindowAndDevice(const char* title, int width, int height, unsigned long long extraFlags,
                                            RHI::Preference preference)
{
    fallbackReason.clear();
    const std::vector<RHI::Backend> order = RHI::BackendOrder(preference);

    for (std::size_t i = 0; i < order.size(); ++i)
    {
        const RHI::Backend backend = order[i];
        const SDL_WindowFlags flags = static_cast<SDL_WindowFlags>(RHI::PrepareWindow(backend) | extraFlags);
        SDL_Window* created = SDL_CreateWindow(title, width, height, flags);
        std::string reason;

        if (!created)
        {
            reason = std::string("a janela nao abriu: ") + SDL_GetError();
            std::cerr << "Erro ao criar janela (" << RHI::BackendName(backend) << "): " << SDL_GetError() << "\n";
        }
        else if (Initialize(created, backend))
        {
            return created;
        }
        else
        {
            reason = RHI::GetLastError().empty() ? std::string("os shaders nao carregaram") : RHI::GetLastError();
            SDL_DestroyWindow(created);
        }

        if (i == 0)
        {
            fallbackReason = reason;
        }

        if (i + 1 < order.size())
        {
            std::cout << RHI::BackendName(backend) << " nao deu (" << fallbackReason << "); tentando "
                      << RHI::BackendName(order[i + 1]) << ".\n";
        }
    }

    return nullptr;
}

bool Renderer::LoadShaders()
{
    std::cout << "Carregando shaders...\n";

    if (!defaultShader.LoadFromFiles("Shaders/basic.vert", "Shaders/basic.frag"))
    {
        std::cerr << "Renderer: falha ao carregar shader padrao.\n";
        return false;
    }

    if (!shadowShader.LoadFromFiles("Shaders/shadow.vert", "Shaders/shadow.frag"))
    {
        std::cerr << "Renderer: falha ao carregar shader de sombras.\n";
        return false;
    }

    // Ceu, pos-processamento e particulas: sem eles a imagem sairia sem
    // tonemap (estourada), entao tambem sao obrigatorios.
    return LoadEffectShaders();
}

Shader* Renderer::GetDefaultShader()
{
    return &defaultShader;
}

const Shader* Renderer::GetDefaultShader() const
{
    return &defaultShader;
}

Vertex::ShadowMap& Renderer::GetShadowMap()
{
    return shadowMap;
}

void Renderer::BeginFrame(const Vertex::Vector3& clearColor)
{
    if (!deviceReady)
    {
        return;
    }

    stats = FrameStats();

    RestoreViewport();

    GPU().Clear(RHI::ClearColor | RHI::ClearDepth, clearColor.x, clearColor.y, clearColor.z, 1.0f);
}

void Renderer::EndFrame()
{
    if (window && deviceReady)
    {
        GPU().Present();
    }
}

bool Renderer::UploadMesh(const Vertex::Mesh& mesh, Vertex::GPUMesh& gpuMesh)
{
    if (gpuMesh.IsValid())
    {
        DestroyGPUMesh(gpuMesh);
    }

    if (!deviceReady || mesh.IsEmpty())
    {
        return false;
    }

    const std::vector<Vertex::Vertex>& vertices = mesh.GetVertices();
    const std::vector<unsigned int>& indices = mesh.GetIndices();

    RHI::Device& device = GPU();
    RHI::BufferHandle vbo = device.CreateBuffer(RHI::BufferType::Vertex, vertices.size() * sizeof(Vertex::Vertex), vertices.data(), RHI::BufferUsage::Static);
    RHI::BufferHandle ebo = device.CreateBuffer(RHI::BufferType::Index, indices.size() * sizeof(unsigned int), indices.data(), RHI::BufferUsage::Static);

    const int stride = static_cast<int>(sizeof(Vertex::Vertex));
    const RHI::VertexAttribute attributes[] = {
        { 0, 3, RHI::AttributeType::Float, false, stride, offsetof(Vertex::Vertex, position) },
        { 1, 3, RHI::AttributeType::Float, false, stride, offsetof(Vertex::Vertex, normal) },
        { 2, 3, RHI::AttributeType::Float, false, stride, offsetof(Vertex::Vertex, color) },
        { 3, 2, RHI::AttributeType::Float, false, stride, offsetof(Vertex::Vertex, texCoordU) },   // U e V sao vizinhos
        { 4, 4, RHI::AttributeType::Float, false, stride, offsetof(Vertex::Vertex, joints) },
        { 5, 4, RHI::AttributeType::Float, false, stride, offsetof(Vertex::Vertex, weights) },
    };

    RHI::VertexInputDesc input;
    input.vertexBuffer = vbo;
    input.indexBuffer = ebo;
    input.attributes = attributes;
    input.attributeCount = 6;
    RHI::VertexInputHandle vao = device.CreateVertexInput(input);

    if (!vao || !vbo || !ebo)
    {
        std::cerr << "Renderer: erro ao criar buffers da malha.\n";

        // Antes, em caso de erro, os buffers criados vazavam.
        device.DestroyVertexInput(vao);
        device.DestroyBuffer(vbo);
        device.DestroyBuffer(ebo);
        return false;
    }

    gpuMesh.input = vao;
    gpuMesh.vertexBuffer = vbo;
    gpuMesh.indexBuffer = ebo;
    gpuMesh.indexCount = indices.size();

    return true;
}

namespace
{
    // Duas somas diferentes do conteudo da malha (128 bits): copias identicas
    // dao a mesma chave; malhas diferentes, na pratica, nunca.
    void HashMeshContent(const Vertex::Mesh& mesh, unsigned long long& a, unsigned long long& b)
    {
        a = 1469598103934665603ull;   // FNV-1a
        b = 0x9E3779B97F4A7C15ull;    // mistura multiplicativa
        auto feed = [&](const void* data, size_t size)
        {
            const unsigned char* bytes = static_cast<const unsigned char*>(data);
            for (size_t i = 0; i < size; ++i)
            {
                a = (a ^ bytes[i]) * 1099511628211ull;
                b = (b + bytes[i] + 1) * 0xBF58476D1CE4E5B9ull;
                b ^= b >> 29;
            }
        };

        const std::vector<Vertex::Vertex>& vertices = mesh.GetVertices();
        const std::vector<unsigned int>& indices = mesh.GetIndices();
        const unsigned long long counts[2] = { vertices.size(), indices.size() };
        feed(counts, sizeof(counts));
        feed(vertices.data(), vertices.size() * sizeof(Vertex::Vertex));
        feed(indices.data(), indices.size() * sizeof(unsigned int));
        if (a == 0 && b == 0) a = 1;   // 0 = "nao dividida"
    }
}

bool Renderer::UploadSharedMesh(const Vertex::Mesh& mesh, Vertex::GPUMesh& gpuMesh)
{
    if (gpuMesh.IsValid())
    {
        DestroyGPUMesh(gpuMesh);
    }

    if (!deviceReady || mesh.IsEmpty())
    {
        return false;
    }

    MeshKey key;
    HashMeshContent(mesh, key.a, key.b);

    auto it = sharedMeshes.find(key);

    if (it == sharedMeshes.end())
    {
        SharedMesh entry;
        if (!UploadMesh(mesh, entry.mesh))
        {
            return false;
        }
        it = sharedMeshes.emplace(key, std::move(entry)).first;
    }

    ++it->second.references;
    gpuMesh.input = it->second.mesh.input;
    gpuMesh.vertexBuffer = it->second.mesh.vertexBuffer;
    gpuMesh.indexBuffer = it->second.mesh.indexBuffer;
    gpuMesh.indexCount = it->second.mesh.indexCount;
    gpuMesh.shareKey[0] = key.a;
    gpuMesh.shareKey[1] = key.b;
    return true;
}

int Renderer::GetSharedMeshReferences() const
{
    int total = 0;
    for (const auto& [key, entry] : sharedMeshes) total += entry.references;
    return total;
}

void Renderer::DestroyGPUMesh(Vertex::GPUMesh& gpuMesh)
{
    if (gpuMesh.IsShared())
    {
        // Dividida: so solta a referencia; os buffers saem com a ultima copia.
        auto it = sharedMeshes.find(MeshKey{ gpuMesh.shareKey[0], gpuMesh.shareKey[1] });
        if (it != sharedMeshes.end() && --it->second.references <= 0)
        {
            DestroyGPUMesh(it->second.mesh);
            sharedMeshes.erase(it);
        }
        gpuMesh.Clear();
        return;
    }

    if (RHI::IsReady())
    {
        GPU().DestroyVertexInput(gpuMesh.input);
        GPU().DestroyBuffer(gpuMesh.vertexBuffer);
        GPU().DestroyBuffer(gpuMesh.indexBuffer);
    }

    gpuMesh.Clear();
}

void Renderer::RenderScene(const Vertex::Scene& scene)
{
    if (!deviceReady)
    {
        return;
    }

    ++frameCounter;

    // VERTEX_FIXED_TIME=1: tempo das animacoes do shader (agua, vento, nuvens)
    // anda 1/60 s por frame, para comparar imagens entre builds.
    static const bool fixedTime = std::getenv("VERTEX_FIXED_TIME") != nullptr;
    frameTime = fixedTime ? static_cast<float>(frameCounter) / 60.0f
                          : static_cast<float>(SDL_GetTicks() % 3600000ull) / 1000.0f;
    lastFoliageInstances = 0;
    lastImpostorInstances = 0;
    lastLodDraws = 0;

    if (frameCounter % 120 == 0)
    {
        ReleaseUnusedTerrainSplats(false);
    }

    int width = 0;
    int height = 0;
    GetTargetSize(width, height);

    PostTargets* targets = GetPostTargets(width, height);
    frameWidth = width;
    frameHeight = height;

    // Ceu fisico e luz ambiente do ceu (imagem 360 + SH), sondas de luz.
    UpdateEnvironment(scene);
    GatherProbes(scene);

    // Quais luzes entram neste frame e quais fazem sombra.
    SelectLights(scene);

    // PASSE 1: profundidade vista pelas luzes (sol, spots e lampadas).
    RenderShadowPass(scene);
    RenderLocalShadows(scene);

    // PASSE 2: a cena em HDR (luz sem limite), numa imagem interna.
    if (targets)
    {
        GPU().BindFramebuffer(targets->hdrFramebuffer);
        GPU().SetViewport(0, 0, width, height);
    }
    else
    {
        RestoreViewport();
    }

    // Fundo de cor solida: alpha 0 avisa o pos-processamento para manter a cor exata.
    const Vertex::Vector3 background = scene.GetBackgroundColor();
    const bool solidBackground = scene.GetSky().mode == Vertex::SkyMode::Color;
    GPU().SetDepthWrite(true);
    GPU().Clear(RHI::ClearColor | RHI::ClearDepth, background.x, background.y, background.z, solidBackground ? 0.0f : 1.0f);

    RenderMainPass(scene, false);   // solidos e recortes
    RenderSky(scene);               // ceu so onde nao ha nada

    // Agua: copia a profundidade dos solidos (fundo do lago, beira).
    waterDepthReady = false;

    if (targets)
    {
        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
        {
            const Vertex::GameObject* object = scene.GetGameObject(i);

            if (object && object->HasWater() && object->IsActiveInHierarchy())
            {
                CopyWaterDepth(width, height);
                break;
            }
        }
    }

    RenderMainPass(scene, true);    // vidro, agua (de tras para frente)
    RenderParticles(scene);

    // PASSE 3: bloom, tonemap, cor e FXAA, ja no destino (janela ou painel).
    if (targets)
    {
        RenderPostProcess(scene, *targets);
    }

    RestoreViewport();

    if (debugDrawColliders)
    {
        RenderColliderDebug(scene);
    }
}

void Renderer::SetDebugDrawColliders(bool enabled)
{
    debugDrawColliders = enabled;
}

bool Renderer::GetDebugDrawColliders() const
{
    return debugDrawColliders;
}

void Renderer::RenderColliderDebug(const Vertex::Scene& scene)
{
    if (!EnsureDebugShader())
    {
        debugDrawColliders = false;
        return;
    }

    const Vertex::Camera& camera = scene.GetCamera();
    const Vertex::Matrix4 viewProjection = camera.GetProjectionMatrix() * camera.GetViewMatrix();

    debugShader.Use();

    // Linhas, sem teste de profundidade: os colisores aparecem
    // "por cima" de tudo, mesmo dentro ou atras dos objetos.
    GPU().SetWireframe(true);
    GPU().SetCullMode(RHI::CullMode::None);
    GPU().SetDepthTest(false);

    for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
    {
        const Vertex::GameObject* object = scene.GetGameObject(i);

        Vertex::WorldShape shape;

        if (!object || !object->IsActiveInHierarchy() || !Vertex::ComputeWorldShape(*object, shape))
        {
            continue;
        }

        Vertex::Vector3 color(0.2f, 1.0f, 0.3f); // Static

        if (object->GetCollider().isTrigger)
        {
            color = Vertex::Vector3(1.0f, 0.95f, 0.2f);
        }
        else if (object->GetBody().type == Vertex::BodyType::Dynamic)
        {
            color = Vertex::Vector3(1.0f, 0.5f, 0.1f);
        }
        else if (object->GetBody().type == Vertex::BodyType::Character)
        {
            color = Vertex::Vector3(0.3f, 1.0f, 0.5f);
        }
        else if (object->GetBody().type == Vertex::BodyType::Kinematic)
        {
            color = Vertex::Vector3(0.3f, 0.6f, 1.0f);
        }

        const bool sphere = shape.shape == Vertex::ColliderShape::Sphere;

        // As malhas de debug vao de -1 a 1, entao a escala e o
        // meio-tamanho (ou o raio).
        const Vertex::Matrix4 model =
            Vertex::Matrix4::Translation(shape.center) *
            shape.rotation *
            Vertex::Matrix4::Scale(shape.halfExtents);

        debugShader.SetMatrix4("uMVP", viewProjection * model);
        debugShader.SetVector3("uColor", color);

        DrawGPUMesh(sphere ? debugSphere : debugCube);
    }

    GPU().SetWireframe(false);
    GPU().SetCullMode(RHI::CullMode::Back);
    GPU().SetDepthTest(true);
}

bool Renderer::EnsureDebugShader()
{
    // Shader simples de cor unica (Shaders/debug.*).
    if (debugShader.IsValid())
    {
        return true;
    }

    if (!debugShader.LoadFromFiles("Shaders/debug.vert", "Shaders/debug.frag"))
    {
        return false;
    }

    UploadMesh(Vertex::Mesh::CreateCube(), debugCube);
    UploadMesh(Vertex::Mesh::CreateSphere(16, 8), debugSphere);

    return true;
}

void Renderer::SetRenderTarget(Vertex::RenderTarget* target)
{
    renderTarget = (target && target->IsValid()) ? target : nullptr;

    if (deviceReady)
    {
        RestoreViewport();
    }
}

Vertex::RenderTarget* Renderer::GetRenderTarget() const
{
    return renderTarget;
}

void Renderer::GetTargetSize(int& width, int& height) const
{
    if (renderTarget)
    {
        width = renderTarget->GetWidth();
        height = renderTarget->GetHeight();
        return;
    }

    GetDrawableSize(width, height);
}

void Renderer::DrawLines(
    const std::vector<LineVertex>& vertices,
    const Vertex::Camera& camera,
    bool depthTest,
    float fadeDistance
)
{
    if (!deviceReady || vertices.size() < 2)
    {
        return;
    }

    if (!lineShader.IsValid())
    {
        if (!lineShader.LoadFromFiles("Shaders/line.vert", "Shaders/line.frag"))
        {
            return;
        }

        lineVbo = GPU().CreateBuffer(RHI::BufferType::Vertex, 0, nullptr, RHI::BufferUsage::Dynamic);

        const int stride = static_cast<int>(sizeof(LineVertex));
        const RHI::VertexAttribute attributes[] = {
            { 0, 3, RHI::AttributeType::Float, false, stride, offsetof(LineVertex, position) },
            { 1, 4, RHI::AttributeType::Float, false, stride, offsetof(LineVertex, r) },
        };
        RHI::VertexInputDesc input;
        input.vertexBuffer = lineVbo;
        input.attributes = attributes;
        input.attributeCount = 2;
        lineVao = GPU().CreateVertexInput(input);
    }

    GPU().BindVertexInput(lineVao);

    const size_t bytes = vertices.size() * sizeof(LineVertex);

    if (vertices.size() > lineCapacity)
    {
        lineCapacity = vertices.size() * 2;
        GPU().ReallocateBuffer(lineVbo, lineCapacity * sizeof(LineVertex), nullptr, RHI::BufferUsage::Dynamic);
    }

    GPU().UpdateBuffer(lineVbo, 0, bytes, vertices.data());

    lineShader.Use();
    lineShader.SetMatrix4("uViewProjection", camera.GetProjectionMatrix() * camera.GetViewMatrix());
    lineShader.SetVector3("uCameraPosition", camera.GetPosition());
    lineShader.SetFloat("uFadeDistance", fadeDistance);

    GPU().SetBlend(RHI::BlendState::Alpha());
    GPU().SetDepthWrite(false);

    if (!depthTest)
    {
        GPU().SetDepthTest(false);
    }

    GPU().Draw(RHI::Primitive::Lines, 0, static_cast<int>(vertices.size()));
    ++stats.drawCalls;

    GPU().SetDepthTest(true);
    GPU().SetDepthWrite(true);
    GPU().SetBlend(RHI::BlendState::Off());
    GPU().BindVertexInput({});
}

void Renderer::DrawOutline(
    const std::vector<const Vertex::GameObject*>& objects,
    const Vertex::Camera& camera,
    const Vertex::Vector3& color,
    int thicknessPixels
)
{
    if (!deviceReady || objects.empty() || !EnsureDebugShader())
    {
        return;
    }

    int width = 0;
    int height = 0;
    GetTargetSize(width, height);

    if (!outlineMask.Resize(width, height))
    {
        return;
    }

    if (!outlineShader.IsValid())
    {
        // Contorno da selecao (Shaders/outline.*).
        if (!outlineShader.LoadFromFiles("Shaders/outline.vert", "Shaders/outline.frag"))
        {
            return;
        }

        emptyVao = GPU().CreateVertexInput(RHI::VertexInputDesc{});
    }

    // 1. Silhuetas em branco numa imagem separada (sem profundidade:
    //    o contorno aparece inteiro, mesmo atras de outros objetos).
    GPU().BindFramebuffer(outlineMask.GetFramebuffer());
    GPU().SetViewport(0, 0, width, height);
    GPU().Clear(RHI::ClearColor | RHI::ClearDepth, 0.0f, 0.0f, 0.0f, 1.0f);

    GPU().SetDepthTest(false);
    GPU().SetCullMode(RHI::CullMode::None);

    const Vertex::Matrix4 viewProjection = camera.GetProjectionMatrix() * camera.GetViewMatrix();

    debugShader.Use();
    debugShader.SetVector3("uColor", Vertex::Vector3(1.0f, 1.0f, 1.0f));

    for (const Vertex::GameObject* object : objects)
    {
        if (!object || !object->IsActiveInHierarchy() || !object->HasGPUMesh())
        {
            continue;
        }

        debugShader.SetMatrix4("uMVP", viewProjection * object->GetWorldMatrix());
        DrawGPUMesh(object->GetGPUMesh());
    }

    // 2. Volta para o destino e pinta so a borda das silhuetas.
    RestoreViewport();

    outlineShader.Use();
    outlineShader.SetInt("uMask", 0);
    outlineShader.SetVector3("uColor", color);
    outlineShader.SetInt("uRadius", std::max(1, thicknessPixels));
    outlineShader.SetVector2("uTexel", 1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height));

    GPU().BindTexture(0, outlineMask.GetColorHandle());

    GPU().BindVertexInput(emptyVao);
    GPU().Draw(RHI::Primitive::Triangles, 0, 3);
    GPU().BindVertexInput({});

    GPU().UnbindTexture(0);

    GPU().SetDepthTest(true);
    GPU().SetCullMode(RHI::CullMode::Back);
}

void Renderer::RenderShadowPass(const Vertex::Scene& scene)
{
    if (!shadowMap.IsValid() || !shadowShader.IsValid())
    {
        return;
    }

    // Garante que o mapa nao esta ligado como textura enquanto
    // escrevemos nele (isso e um "feedback loop" proibido).
    shadowMap.UnbindFromReading(ShadowTextureUnit);

    const Vertex::ShadowSettings& settings = scene.GetShadows();
    cascadesActive = settings.cascades && !cascadesFailed;

    if (cascadesActive && !cascadeMaps[0].IsValid())
    {
        for (int i = 0; i < CascadeCount && !cascadesFailed; ++i)
        {
            cascadesFailed = !cascadeMaps[i].Initialize(2048, 2048);
        }

        if (cascadesFailed)
        {
            std::cerr << "Renderer: sombras em cascata desativadas (sem memoria de video?).\n";
            cascadesActive = false;
        }
    }

    // Planos (uma face so) tambem precisam projetar sombra.
    GPU().SetCullMode(RHI::CullMode::None);
    GPU().SetDepthWrite(true);
    GPU().SetDepthTest(true);

    shadowShader.Use();
    shadowShader.SetInt("uTexture", 0);
    shadowShader.SetInt("uLinearDepth", 0);
    shadowShader.SetInt("uImpostor", 0);
    shadowShader.SetVector2("uImpostorRange", 0.0f, 0.0f);

    if (!cascadesActive)
    {
        shadowMap.SetCoverage(scene.GetShadowCenter(), scene.GetShadowRadius());
        shadowMap.UpdateLightMatrix(scene.GetDirectionalLight());

        shadowMap.BindForWriting();
        GPU().SetViewport(0, 0, shadowMap.GetWidth(), shadowMap.GetHeight());
        GPU().Clear(RHI::ClearDepth);

        shadowShader.SetMatrix4("uLightSpaceMatrix", shadowMap.GetLightSpaceMatrix());
        DrawShadowCasters(scene, shadowMap.GetLightSpaceMatrix());
    }
    else
    {
        // Faixas da camera: perto pequenas (nitidas), longe grandes.
        const Vertex::Camera& camera = scene.GetCamera();
        const float nearPlane = std::max(camera.GetNearPlane(), 0.05f);
        const float farPlane = std::max(settings.distance, nearPlane + 1.0f);
        const float tanHalf = std::tan(camera.GetFOV() * 3.14159265f / 360.0f);
        const float aspect = std::max(camera.GetAspectRatio(), 0.1f);
        const float diagonal = tanHalf * std::sqrt(1.0f + aspect * aspect);

        float sliceNear = nearPlane;

        for (int i = 0; i < CascadeCount; ++i)
        {
            const float t = static_cast<float>(i + 1) / CascadeCount;
            const float logarithmic = nearPlane * std::pow(farPlane / nearPlane, t);
            const float uniform = nearPlane + (farPlane - nearPlane) * t;
            const float sliceFar = 0.75f * logarithmic + 0.25f * uniform;
            cascadeSplits[i] = sliceFar;

            // Esfera que envolve o pedaco da visao da camera (nao muda ao
            // girar a camera, entao a sombra fica estavel).
            const float middle = (sliceNear + sliceFar) * 0.5f;
            const float farHalf = sliceFar * diagonal;
            const float half = (sliceFar - sliceNear) * 0.5f;
            const float radius = std::sqrt(half * half + farHalf * farHalf);
            const Vertex::Vector3 center = camera.GetPosition() + camera.GetForward() * middle;

            Vertex::ShadowMap& map = cascadeMaps[i];
            map.SetStabilized(true, 60.0f);
            map.SetCoverage(center, radius);
            map.UpdateLightMatrix(scene.GetDirectionalLight());

            map.BindForWriting();
            GPU().SetViewport(0, 0, map.GetWidth(), map.GetHeight());
            GPU().Clear(RHI::ClearDepth);

            shadowShader.SetMatrix4("uLightSpaceMatrix", map.GetLightSpaceMatrix());
            DrawShadowCasters(scene, map.GetLightSpaceMatrix());

            sliceNear = sliceFar;
        }
    }

    shadowShader.SetInt("uAlphaCutout", 0);

    GPU().SetCullMode(RHI::CullMode::Back);

    shadowMap.Unbind();

    RestoreViewport();
}

void Renderer::ApplyFrameUniforms(const Shader& shader, const Vertex::Scene& scene)
{
    const Vertex::Camera& camera = scene.GetCamera();
    const Vertex::DirectionalLight& light = scene.GetDirectionalLight();

    shader.SetMatrix4("uView", camera.GetViewMatrix());
    shader.SetMatrix4("uProjection", camera.GetProjectionMatrix());

    // Antes a posicao da camera era "extraida" da matriz View.
    // A camera ja sabe a propria posicao.
    shader.SetVector3("uCameraPosition", camera.GetPosition());
    shader.SetVector2("uCameraClip", camera.GetNearPlane(), camera.GetFarPlane());
    shader.SetFloat("uTime", frameTime);
    shader.SetInt("uInstanced", 0);
    shader.SetInt("uWater", 0);
    // Cada tipo de "sampler" na sua unidade (misturar tipos numa unidade e erro).
    shader.SetInt("uTerrainSplat0", 14);
    shader.SetInt("uTerrainSplat1", 3);
    shader.SetInt("uTerrainAlbedo", terrainArraysSupported ? 15 : 15);
    shader.SetInt("uTerrainNormals", terrainArraysSupported ? 16 : 15);
    shader.SetInt("uWaterDepth", 4);

    shader.SetVector3("uLightDirection", light.GetDirection());
    shader.SetVector3("uLightColor", light.GetColor());
    shader.SetFloat("uLightIntensity", light.GetIntensity());

    shader.SetVector3("uAmbientColor", scene.GetAmbientColor());

    // Luzes dos objetos (escolhidas no SelectLights: as 8 mais perto da camera).
    const int count = static_cast<int>(frameLights.size());
    shader.SetInt("uLightCount", count);

    for (int i = 0; i < count; ++i)
    {
        const FrameLight& frameLight = frameLights[static_cast<size_t>(i)];
        const Vertex::GameObject& object = *frameLight.object;
        const Vertex::Light& light = object.GetLight();
        const Vertex::Matrix4 world = object.GetWorldMatrix();
        const std::string index = "[" + std::to_string(i) + "]";

        shader.SetVector3(("uLightPositions" + index).c_str(), object.GetWorldPosition());
        shader.SetVector3(("uLightColors" + index).c_str(), light.color * light.intensity);
        shader.SetFloat(("uLightRanges" + index).c_str(), light.range);
        shader.SetVector3(("uLightDirections" + index).c_str(), Vertex::Vector3(world.m[8], world.m[9], world.m[10]).Normalized());
        shader.SetInt(("uLightShadows" + index).c_str(), localShadowsReady ? frameLight.shadowSlot : -1);

        const float degreesToRadians = 3.14159265f / 180.0f;
        const float cosInner = light.type == Vertex::LightType::Spot ? std::cos(light.innerAngle * degreesToRadians) : -2.0f;
        const float cosOuter = std::cos(light.outerAngle * degreesToRadians);
        shader.SetVector2(("uLightCones" + index).c_str(), cosInner, cosOuter);
    }

    // Sombras das luzes locais.
    for (int i = 0; i < MaxSpotShadows; ++i)
    {
        const std::string index = std::to_string(i);
        shader.SetMatrix4(("uSpotShadowMatrices[" + index + "]").c_str(), spotShadowMatrices[i]);
        shader.SetInt(("uSpotShadow" + index).c_str(), static_cast<int>(SpotShadowTextureUnit) + i);
    }

    for (int i = 0; i < MaxPointShadows; ++i)
    {
        shader.SetInt(("uPointShadow" + std::to_string(i)).c_str(), static_cast<int>(PointShadowTextureUnit) + i);
    }

    shader.SetFloat("uSpotShadowSize", static_cast<float>(SpotShadowSize));

    // Ceu (reflexos) e nevoa.
    const Vertex::SkySettings& sky = scene.GetSky();
    const bool skyTexture = sky.mode == Vertex::SkyMode::Texture && sky.texture && sky.texture->IsValid();
    int skyMode = sky.mode == Vertex::SkyMode::Color ? 0 : (skyTexture ? 2 : 1);

    shader.SetInt("uSkyMode", skyMode);
    shader.SetInt("uSkyReflections", sky.reflections ? 1 : 0);
    shader.SetVector3("uSkyTop", ToLinear(sky.topColor));
    shader.SetVector3("uSkyHorizon", ToLinear(sky.horizonColor));
    shader.SetVector3("uSkyGround", ToLinear(sky.groundColor));
    shader.SetFloat("uSkyIntensity", sky.intensity);
    shader.SetFloat("uSkyRotation", sky.rotation * 3.14159265f / 180.0f);
    shader.SetInt("uSkyTexture", static_cast<int>(SkyTextureUnit));
    shader.SetFloat("uSkyMaxLod", skyTexture
        ? std::log2(static_cast<float>(std::max(sky.texture->GetWidth(), sky.texture->GetHeight())))
        : 0.0f);

    const Vertex::FogSettings& fog = scene.GetFog();
    shader.SetInt("uFogEnabled", fog.enabled ? 1 : 0);
    shader.SetVector3("uFogColor", ToLinear(fog.color));
    shader.SetFloat("uFogStart", fog.start);
    shader.SetFloat("uFogEnd", fog.end);

    shader.SetInt("uNormalMap", static_cast<int>(NormalTextureUnit));
    shader.SetInt("uMetalRoughMap", static_cast<int>(MetalRoughTextureUnit));
    shader.SetInt("uEmissionMap", static_cast<int>(EmissionTextureUnit));

    shader.SetMatrix4("uLightSpaceMatrix", cascadesActive ? cascadeMaps[0].GetLightSpaceMatrix() : shadowMap.GetLightSpaceMatrix());

    // Cascatas: a primeira usa a unidade do mapa normal (uShadowMap).
    shader.SetInt("uCascadeCount", cascadesActive ? CascadeCount : 0);

    if (cascadesActive)
    {
        for (int i = 0; i < CascadeCount; ++i)
        {
            const std::string index = "[" + std::to_string(i) + "]";
            shader.SetMatrix4(("uCascadeMatrices" + index).c_str(), cascadeMaps[i].GetLightSpaceMatrix());
        }

        shader.SetVector3("uCascadeSplits", Vertex::Vector3(cascadeSplits[0], cascadeSplits[1], cascadeSplits[2]));
        shader.SetVector3("uCascadeTexel", Vertex::Vector3(
            cascadeMaps[0].GetCoverageRadius() * 2.0f / cascadeMaps[0].GetWidth(),
            cascadeMaps[1].GetCoverageRadius() * 2.0f / cascadeMaps[1].GetWidth(),
            cascadeMaps[2].GetCoverageRadius() * 2.0f / cascadeMaps[2].GetWidth()));
    }

    shader.SetInt("uCascade1", static_cast<int>(CascadeTextureUnit));
    shader.SetInt("uCascade2", static_cast<int>(CascadeTextureUnit) + 1);

    shader.SetInt("uTexture", static_cast<int>(AlbedoTextureUnit));
    shader.SetInt("uShadowMap", static_cast<int>(ShadowTextureUnit));
    shader.SetInt("uUseShadowMap", shadowMap.IsValid() ? 1 : 0);
    shader.SetFloat("uShadowMapSize", static_cast<float>(shadowMap.GetWidth()));

    ApplyIndirectFrameUniforms(shader, scene);
}

bool Renderer::IsInFrustum(const Vertex::GameObject& object, const Vertex::Frustum& frustum) const
{
    // Agua: as ondas mexem os vertices no shader (a caixa parada nao vale).
    if (object.HasWater())
    {
        return true;
    }

    Vertex::Vector3 localMin, localMax;

    if (!object.GetLocalBounds(localMin, localMax))
    {
        return true;
    }

    // Com esqueleto, a pose pode sair da caixa da malha parada: caixa dobrada.
    if (object.HasAnimator())
    {
        const Vertex::Vector3 center = (localMin + localMax) * 0.5f;
        const Vertex::Vector3 half = (localMax - localMin) * 1.0f + Vertex::Vector3(0.25f, 0.25f, 0.25f);
        localMin = center - half;
        localMax = center + half;
    }

    Vertex::Vector3 worldMin, worldMax;
    Vertex::Frustum::TransformBox(object.GetWorldMatrix(), localMin, localMax, worldMin, worldMax);

    // Folga pequena: nada some por arredondamento na borda da tela.
    const Vertex::Vector3 pad(0.05f, 0.05f, 0.05f);
    return frustum.IntersectsBox(worldMin - pad, worldMax + pad);
}

void Renderer::RenderMainPass(const Vertex::Scene& scene, bool transparent)
{
    if (shadowMap.IsValid())
    {
        shadowMap.BindForReading(ShadowTextureUnit);
    }

    if (cascadesActive)
    {
        cascadeMaps[0].BindForReading(ShadowTextureUnit);
        cascadeMaps[1].BindForReading(CascadeTextureUnit);
        cascadeMaps[2].BindForReading(CascadeTextureUnit + 1);
    }

    // Mapas das sombras locais (cada um na sua unidade).
    if (localShadowsReady)
    {
        for (int i = 0; i < MaxSpotShadows; ++i)
        {
            GPU().BindTexture(SpotShadowTextureUnit + static_cast<unsigned int>(i), spotShadowTextures[i]);
        }

        for (int i = 0; i < MaxPointShadows; ++i)
        {
            if (pointShadowTextures[i]) GPU().BindTexture(PointShadowTextureUnit + static_cast<unsigned int>(i), pointShadowTextures[i]);
            else GPU().UnbindTexture(PointShadowTextureUnit + static_cast<unsigned int>(i), RHI::TextureType::Cube);
        }
    }

    const Vertex::SkySettings& sky = scene.GetSky();

    if (sky.mode == Vertex::SkyMode::Texture && sky.texture && sky.texture->IsValid())
    {
        sky.texture->Bind(SkyTextureUnit);
    }
    else if (sky.mode == Vertex::SkyMode::Physical && environmentReady)
    {
        GPU().BindTexture(SkyTextureUnit, environmentTexture);
    }

    lastEye = scene.GetCamera().GetPosition();

    // Quem desenhar nesta passada (os translucidos de tras para frente).
    std::vector<const Vertex::GameObject*> objects;
    const Vertex::Vector3 eye = scene.GetCamera().GetPosition();
    const Vertex::Camera& viewCamera = scene.GetCamera();
    const Vertex::Frustum frustum = Vertex::Frustum::FromMatrix(viewCamera.GetProjectionMatrix() * viewCamera.GetViewMatrix());

    for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
    {
        const Vertex::GameObject* object = scene.GetGameObject(i);

        if (!object || !object->IsActiveInHierarchy() || !object->HasGPUMesh() || IsLodCulled(*object))
        {
            continue;
        }

        if (object->GetMaterial().GetSurface().IsTransparent() != transparent)
        {
            continue;
        }

        // Fora da camera: nem vai para a placa.
        if (frustumCulling && !IsInFrustum(*object, frustum))
        {
            ++stats.objectsCulled;
            continue;
        }

        objects.push_back(object);
    }

    if (transparent)
    {
        std::stable_sort(objects.begin(), objects.end(), [&eye](const Vertex::GameObject* a, const Vertex::GameObject* b)
        {
            return (a->GetWorldPosition() - eye).LengthSquared() > (b->GetWorldPosition() - eye).LengthSquared();
        });

        if (!objects.empty())
        {
            GPU().SetBlend(RHI::BlendState::AlphaKeepDestination());
            GPU().SetDepthWrite(false);
        }
    }

    const Shader* currentShader = nullptr;

    if (wireframe)
    {
        GPU().SetWireframe(true);
    }

    for (const Vertex::GameObject* object : objects)
    {
        const Vertex::Material& material = object->GetMaterial();

        // Material sem shader usa o padrao (antes o objeto sumia).
        const Shader* shader = material.IsValid() ? material.GetShader() : &defaultShader;

        if (!shader->IsValid())
        {
            continue;
        }

        if (shader != currentShader)
        {
            shader->Use();
            ApplyFrameUniforms(*shader, scene);
            currentShader = shader;
        }

        DrawLitObject(*shader, *object);

        ++stats.objectsRendered;
    }

    // Folhagem dos terrenos (grama, arvores, pedras) em lote.
    if (!transparent && defaultShader.IsValid())
    {
        if (currentShader != &defaultShader)
        {
            defaultShader.Use();
            ApplyFrameUniforms(defaultShader, scene);
        }

        ApplyIndirectObjectUniforms(defaultShader, nullptr);   // folhagem: luz do ceu
        DrawFoliage(scene, defaultShader, false, frustumCulling ? &frustum : nullptr);
    }

    if (wireframe)
    {
        GPU().SetWireframe(false);
    }

    if (transparent)
    {
        GPU().SetBlend(RHI::BlendState::Off());
        GPU().SetDepthWrite(true);
    }

    // Desliga cada textura NA SUA unidade.
    for (unsigned int unit : { AlbedoTextureUnit, NormalTextureUnit, MetalRoughTextureUnit, EmissionTextureUnit, SkyTextureUnit })
    {
        GPU().UnbindTexture(unit);
    }

    for (int i = 0; i < MaxSpotShadows; ++i)
    {
        GPU().UnbindTexture(SpotShadowTextureUnit + static_cast<unsigned int>(i));
    }

    for (int i = 0; i < MaxPointShadows; ++i)
    {
        GPU().UnbindTexture(PointShadowTextureUnit + static_cast<unsigned int>(i), RHI::TextureType::Cube);
    }

    shadowMap.UnbindFromReading(ShadowTextureUnit);
    shadowMap.UnbindFromReading(CascadeTextureUnit);
    shadowMap.UnbindFromReading(CascadeTextureUnit + 1);
}

void Renderer::DrawLitObject(const Shader& shader, const Vertex::GameObject& object)
{
    const Vertex::Material& material = object.GetMaterial();
    const Vertex::MaterialSurface& surface = material.GetSurface();

    shader.SetMatrix4("uModel", object.GetWorldMatrix());
    shader.SetMatrix4("uNormalMatrix", object.GetWorldNormalMatrix());
    ApplySkinning(shader, object);

    shader.SetVector3("uBaseColor", material.GetBaseColor());
    shader.SetFloat("uMetallic", material.GetMetallic());
    shader.SetFloat("uRoughness", material.GetRoughness());
    ApplyIndirectObjectUniforms(shader, &object);

    // Agua: ondas, reflexo e fundo (shader proprio dentro do basic).
    if (BindWater(shader, object))
    {
        shader.SetVector3("uBaseColor", Vertex::Vector3(1.0f, 1.0f, 1.0f));
        shader.SetFloat("uOpacity", 1.0f);
        shader.SetInt("uAlphaMode", 2);
        shader.SetInt("uDoubleSided", 0);
        shader.SetVector2("uUVScale", 1.0f, 1.0f);
        shader.SetVector3("uEmission", Vertex::Vector3(0.0f, 0.0f, 0.0f));
        DrawGPUMesh(object.GetGPUMesh());
        shader.SetInt("uWater", 0);
        return;
    }

    // Terreno pintado: as camadas ocupam as unidades dos mapas.
    if (BindTerrainLayers(shader, object))
    {
        shader.SetInt("uUseTexture", 0);
        shader.SetInt("uUseNormalMap", 0);
        shader.SetInt("uUseMetalRoughMap", 0);
        shader.SetInt("uUseEmissionMap", 0);
        shader.SetFloat("uNormalStrength", 1.0f);
        shader.SetVector3("uEmission", Vertex::Vector3(0.0f, 0.0f, 0.0f));
        shader.SetFloat("uOpacity", 1.0f);
        shader.SetInt("uAlphaMode", 0);
        shader.SetFloat("uAlphaCutoff", 0.5f);
        shader.SetInt("uDoubleSided", 0);
        shader.SetVector2("uUVScale", 1.0f, 1.0f);
        DrawGPUMesh(object.GetGPUMesh());
        return;
    }

    auto bindMap = [&shader](const Texture* texture, unsigned int unit, const char* flag)
    {
        const bool valid = texture && texture->IsValid();

        if (valid)
        {
            texture->Bind(unit);
        }

        shader.SetInt(flag, valid ? 1 : 0);
    };

    bindMap(material.GetTexture(), AlbedoTextureUnit, "uUseTexture");
    bindMap(surface.normalMap.texture, NormalTextureUnit, "uUseNormalMap");
    bindMap(surface.metalRoughMap.texture, MetalRoughTextureUnit, "uUseMetalRoughMap");
    bindMap(surface.emissionMap.texture, EmissionTextureUnit, "uUseEmissionMap");

    shader.SetFloat("uNormalStrength", surface.normalStrength);
    shader.SetVector3("uEmission", surface.emissionColor * surface.emissionStrength);
    shader.SetFloat("uOpacity", std::clamp(surface.opacity, 0.0f, 1.0f));
    shader.SetInt("uAlphaMode", static_cast<int>(surface.alphaMode));
    shader.SetFloat("uAlphaCutoff", surface.alphaCutoff);
    shader.SetInt("uDoubleSided", surface.doubleSided ? 1 : 0);
    shader.SetVector2("uUVScale", surface.tilingU, surface.tilingV);

    if (surface.doubleSided)
    {
        GPU().SetCullMode(RHI::CullMode::None);
    }

    DrawGPUMesh(SelectLodMesh(object));

    if (surface.doubleSided)
    {
        GPU().SetCullMode(RHI::CullMode::Back);
    }
}

void Renderer::ApplySkinning(const Shader& shader, const Vertex::GameObject& object)
{
    const Vertex::Mesh* mesh = object.GetMesh();
    const Vertex::Animator* animator = (mesh && mesh->IsSkinned()) ? object.FindAnimatorInParents() : nullptr;

    if (!animator || animator->GetBoneMatrices().empty())
    {
        // Sem animador (ou ainda na pose de descanso): malha como salva.
        shader.SetInt("uSkinned", 0);
        return;
    }

    const std::vector<Vertex::Matrix4>& bones = animator->GetBoneMatrices();
    const int count = std::min(static_cast<int>(bones.size()), Vertex::MaxBones);

    shader.SetInt("uSkinned", 1);
    shader.SetMatrix4Array("uBones[0]", bones.front().m, count);
}

void Renderer::DrawGPUMesh(const Vertex::GPUMesh& mesh)
{
    if (!mesh.IsValid())
    {
        return;
    }

    GPU().BindVertexInput(mesh.GetInput());
    GPU().DrawIndexed(RHI::Primitive::Triangles, static_cast<int>(mesh.GetIndexCount()), RHI::IndexType::UInt32);
    GPU().BindVertexInput({});

    ++stats.drawCalls;
}

bool Renderer::SaveScreenshot(const char* path)
{
    if (!deviceReady || !path)
    {
        return false;
    }

    int width = 0;
    int height = 0;
    GetTargetSize(width, height);

    if (width <= 0 || height <= 0)
    {
        return false;
    }

    const size_t rowBytes = static_cast<size_t>(width) * 4;
    std::vector<unsigned char> pixels(rowBytes * static_cast<size_t>(height));

    GPU().ReadPixels(GPU().SaveFramebufferBinding().read, -1, 0, 0, width, height, RHI::PixelLayout::RGBA, RHI::PixelType::UByte, pixels.data(), 1);

    SDL_Surface* surface = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGBA32);

    if (!surface)
    {
        return false;
    }

    // A RHI le de baixo para cima; a imagem e de cima para baixo.
    unsigned char* destination = static_cast<unsigned char*>(surface->pixels);

    for (int row = 0; row < height; ++row)
    {
        std::memcpy(
            destination + static_cast<size_t>(surface->pitch) * static_cast<size_t>(row),
            pixels.data() + rowBytes * static_cast<size_t>(height - 1 - row),
            rowBytes
        );
    }

    const bool saved = IMG_SavePNG(surface, path);

    SDL_DestroySurface(surface);

    if (saved)
    {
        std::cout << "Screenshot salva em " << path << "\n";
    }
    else
    {
        std::cerr << "Erro ao salvar screenshot: " << SDL_GetError() << "\n";
    }

    return saved;
}

void Renderer::SetVSync(bool enabled)
{
    if (deviceReady)
    {
        GPU().SetVSync(enabled);
    }
}

void Renderer::GetDrawableSize(int& width, int& height) const
{
    width = 0;
    height = 0;

    if (window)
    {
        SDL_GetWindowSizeInPixels(window, &width, &height);
    }
}

const Renderer::FrameStats& Renderer::GetStats() const
{
    return stats;
}

void Renderer::RestoreViewport()
{
    // Volta a desenhar no destino atual (a sombra liga outro framebuffer).
    GPU().BindFramebuffer(renderTarget ? renderTarget->GetFramebuffer() : RHI::FramebufferHandle{});

    int width = 0;
    int height = 0;

    GetTargetSize(width, height);

    if (width > 0 && height > 0)
    {
        GPU().SetViewport(0, 0, width, height);
    }
}

void Renderer::Shutdown()
{
    if (!deviceReady)
    {
        window = nullptr;
        return;
    }

    GPU().MakeCurrent();

    renderTarget = nullptr;
    outlineMask.Destroy();
    outlineShader.Destroy();
    lineShader.Destroy();

    GPU().DestroyVertexInput(lineVao);
    GPU().DestroyBuffer(lineVbo);
    GPU().DestroyVertexInput(emptyVao);
    lineCapacity = 0;

    DestroyGPUMesh(debugCube);
    DestroyGPUMesh(debugSphere);
    debugShader.Destroy();

    ReleaseLighting();
    DestroyEffects();

    for (Vertex::ShadowMap& map : cascadeMaps)
    {
        map.Destroy();
    }

    shadowMap.Destroy();
    shadowShader.Destroy();
    defaultShader.Destroy();

    // Malhas divididas que alguem nao soltou (cena ainda aberta ao fechar).
    for (auto& [key, entry] : sharedMeshes) DestroyGPUMesh(entry.mesh);
    sharedMeshes.clear();

    RHI::DestroyDevice();

    deviceReady = false;
    window = nullptr;
}

SDL_GLContext Renderer::GetGLContext() const
{
    return deviceReady ? static_cast<SDL_GLContext>(RHI::Get().GetNativeContext()) : nullptr;
}
