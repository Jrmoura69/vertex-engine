/*
    Renderer: iluminacao indireta, ceu fisico e LOD.

      - Ceu fisico: a atmosfera e calculada numa imagem 360 pequena (256x128)
        e o ceu da tela le dela; as nuvens e o sol sao desenhados por pixel.
      - Luz ambiente do ceu: o ceu (sem o disco do sol) vira uma imagem 360
        de 128x64 com mipmaps (reflexos) e e resumido em 9 cores (harmonicos
        esfericos) — cada superficie recebe a luz da parte do ceu para onde
        esta virada.
      - Sondas de luz: fotos da cena em 6 direcoes a partir de um ponto;
        viram luz ambiente (SH) e reflexo (cubo) para quem esta perto.
      - SSAO: oclusao de ambiente na tela (cantos e frestas mais escuros).
      - LOD: versoes simplificadas das malhas por distancia, e impostores da
        folhagem (fotos da planta em 8 lados, com normal, viradas para a camera).

    Unidades de textura novas: 17 cubo da sonda, 18 normal do impostor.
*/

#include "Renderer.h"

#include "Camera.h"
#include "SkyModel.h"

#include "RendererRHI.h"
#include "../Rendering/MeshSimplify.h"
#include "../Rendering/Model.h"
#include "../Scenes/FoliageMeshes.h"
#include "../Scenes/GameObject.h"
#include "../Scenes/Scene.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iostream>

namespace
{
    constexpr unsigned int SkyTextureUnit = 5;
    constexpr unsigned int ProbeCubeUnit = 17;
    constexpr unsigned int ImpostorNormalUnit = 18;
    constexpr int AtmosphereWidth = 256;
    constexpr int AtmosphereHeight = 128;
    constexpr int EnvironmentWidth = 128;
    constexpr int EnvironmentHeight = 64;
    constexpr int ProbeSize = 64;
    constexpr float Pi = 3.14159265358979f;

    Vertex::Vector3 Linear(const Vertex::Vector3& c)
    {
        return Vertex::Vector3(std::pow(std::max(c.x, 0.0f), 2.2f), std::pow(std::max(c.y, 0.0f), 2.2f), std::pow(std::max(c.z, 0.0f), 2.2f));
    }

    // Textura de desenho: filtro de perto sempre linear (como antes).
    RHI::TextureHandle NewTexture(int width, int height, RHI::Format format, RHI::Filter minFilter, RHI::Wrap wrapU)
    {
        return CreateTargetTexture(format, width, height, minFilter, RHI::Filter::Linear, wrapU, RHI::Wrap::ClampToEdge);
    }

    bool NewFramebuffer(RHI::FramebufferHandle& framebuffer, RHI::TextureHandle color0, RHI::TextureHandle color1, RHI::TextureHandle depth)
    {
        framebuffer = GPU().CreateFramebuffer();
        GPU().AttachColor(framebuffer, 0, TextureAttachment(color0));
        if (color1)
        {
            GPU().AttachColor(framebuffer, 1, TextureAttachment(color1));
            GPU().SetColorTargets(framebuffer, 2);
        }
        if (depth) GPU().AttachDepth(framebuffer, TextureAttachment(depth));
        return GPU().IsFramebufferComplete(framebuffer);
    }

    // Guarda e devolve o destino e a area de desenho.
    struct StateGuard
    {
        RHI::FramebufferBinding binding;
        int viewport[4] = {};

        StateGuard() : binding(GPU().SaveFramebufferBinding())
        {
            GPU().GetViewport(viewport);
        }

        ~StateGuard()
        {
            GPU().RestoreFramebufferBinding(binding);
            GPU().SetViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
        }
    };

    void UploadSH(const Shader& shader, const Vertex::Vector3 sh[9])
    {
        static const char* names[9] = { "uSH[0]", "uSH[1]", "uSH[2]", "uSH[3]", "uSH[4]", "uSH[5]", "uSH[6]", "uSH[7]", "uSH[8]" };
        for (int k = 0; k < 9; ++k) shader.SetVector3(names[k], sh[k]);
    }

    // Luz ambiente antiga (hemisferica) escrita em SH: A * (0.675 + 0.325 * n.y).
    void AmbientToSH(const Vertex::Vector3& ambient, Vertex::Vector3 sh[9])
    {
        for (int k = 0; k < 9; ++k) sh[k] = Vertex::Vector3(0.0f, 0.0f, 0.0f);
        sh[0] = ambient * (0.675f / 0.282095f);
        sh[1] = ambient * (0.325f / 0.488603f);
    }

    float SmoothStep(float a, float b, float x)
    {
        const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }
}

// ================================================================
// Recursos
// ================================================================

bool Renderer::EnsureLightingResources()
{
    if (lightingTried)
    {
        return lightingReady;
    }

    lightingTried = true;

    const bool shaders = ssaoShader.LoadFromFiles("Shaders/fullscreen.vert", "Shaders/ssao.frag") &&
                         impostorCaptureShader.LoadFromFiles("Shaders/impostor_capture.vert", "Shaders/impostor_capture.frag");

    if (!shaders)
    {
        std::cerr << "Renderer: shaders de iluminacao indireta nao carregaram (SSAO e impostores desligados).\n";
    }

    atmosphereTexture = NewTexture(AtmosphereWidth, AtmosphereHeight, RHI::Format::RGBA16F, RHI::Filter::Linear, RHI::Wrap::Repeat);
    environmentTexture = NewTexture(EnvironmentWidth, EnvironmentHeight, RHI::Format::RGBA16F, RHI::Filter::LinearMipmapLinear, RHI::Wrap::Repeat);
    GPU().GenerateMipmaps(environmentTexture);

    const bool targets = NewFramebuffer(atmosphereFramebuffer, atmosphereTexture, {}, {}) &&
                         NewFramebuffer(environmentFramebuffer, environmentTexture, {}, {});

    // Quadro do impostor: x de -0.5 a 0.5, y de 0 a 1.
    Vertex::Mesh quad;
    quad.SetVertices({ Vertex::Vertex(Vertex::Vector3(-0.5f, 0.0f, 0.0f), Vertex::Vector3(0, 0, 1), Vertex::Vector3(1, 1, 1), 0.0f, 0.0f),
                       Vertex::Vertex(Vertex::Vector3(0.5f, 0.0f, 0.0f), Vertex::Vector3(0, 0, 1), Vertex::Vector3(1, 1, 1), 1.0f, 0.0f),
                       Vertex::Vertex(Vertex::Vector3(0.5f, 1.0f, 0.0f), Vertex::Vector3(0, 0, 1), Vertex::Vector3(1, 1, 1), 1.0f, 1.0f),
                       Vertex::Vertex(Vertex::Vector3(-0.5f, 1.0f, 0.0f), Vertex::Vector3(0, 0, 1), Vertex::Vector3(1, 1, 1), 0.0f, 1.0f) });
    quad.SetIndices({ 0, 1, 2, 0, 2, 3 });
    UploadMesh(quad, impostorQuad);

    lightingReady = targets && shaders;

    if (!targets)
    {
        std::cerr << "Renderer: sem imagens para o ceu fisico e a luz ambiente.\n";
    }

    return lightingReady;
}

void Renderer::ReleaseLighting()
{
    if (!RHI::IsReady())
    {
        return;
    }

    for (auto& [object, probe] : probeCubes)
    {
        (void)object;
        GPU().DestroyTexture(probe.cube);
    }
    probeCubes.clear();

    for (auto& [object, lod] : lodMeshes)
    {
        (void)object;
        DestroyGPUMesh(lod.levels[0]);
        DestroyGPUMesh(lod.levels[1]);
    }
    lodMeshes.clear();

    for (auto& [key, impostor] : impostors)
    {
        (void)key;
        GPU().DestroyTexture(impostor.color);
        GPU().DestroyTexture(impostor.normal);
    }
    impostors.clear();

    DestroyGPUMesh(impostorQuad);

    for (RHI::TextureHandle* texture : { &atmosphereTexture, &environmentTexture, &probeColor, &probeDepth })
    {
        GPU().DestroyTexture(*texture);
    }

    for (RHI::FramebufferHandle* framebuffer : { &atmosphereFramebuffer, &environmentFramebuffer, &probeFramebuffer })
    {
        GPU().DestroyFramebuffer(*framebuffer);
    }

    ssaoShader.Destroy();
    impostorCaptureShader.Destroy();
    lightingTried = false;
    lightingReady = false;
    environmentReady = false;
    skySHReady = false;
    environmentKey.clear();
}

bool Renderer::GetSkySH(Vertex::Vector3 out[9]) const
{
    for (int k = 0; k < 9; ++k) out[k] = skySH[k];
    return skySHReady;
}

// ================================================================
// Ceu fisico e luz do ceu
// ================================================================

void Renderer::SetPhysicalSkyUniforms(const Shader& shader, const Vertex::Scene& scene)
{
    const Vertex::SkySettings& sky = scene.GetSky();
    const Vertex::DirectionalLight& sun = scene.GetDirectionalLight();
    shader.SetVector3("uSunToward", Vertex::SkyModel::SunToward(sky));
    shader.SetFloat("uTurbidity", sky.turbidity);
    shader.SetFloat("uClouds", sky.clouds);
    shader.SetFloat("uCloudTime", frameTime * sky.cloudSpeed + sky.timeOfDay * 37.0f);
    shader.SetInt("uStars", sky.stars ? 1 : 0);
    shader.SetVector3("uSunColor", sun.GetColor() * sun.GetIntensity());
    shader.SetVector3("uSkyGround", Linear(sky.groundColor));
}

void Renderer::UpdateEnvironment(const Vertex::Scene& scene)
{
    const Vertex::SkySettings& sky = scene.GetSky();

    if (sky.mode == Vertex::SkyMode::Color || !skyShader.IsValid() || (!EnsureLightingResources() && !environmentFramebuffer))
    {
        skySHReady = false;
        return;
    }

    const bool physical = sky.mode == Vertex::SkyMode::Physical;
    const bool photo = sky.mode == Vertex::SkyMode::Texture && sky.texture && sky.texture->IsValid();

    if (sky.mode == Vertex::SkyMode::Texture && !photo)
    {
        skySHReady = false;
        return;
    }

    const Vertex::DirectionalLight& sun = scene.GetDirectionalLight();
    const Vertex::Vector3 toward = physical ? Vertex::SkyModel::SunToward(sky) : sun.GetDirection() * -1.0f;

    char key[640];
    std::snprintf(key, sizeof(key), "%d|%.3f %.3f %.3f|%.3f %.3f %.3f|%.3f %.3f %.3f|%.3f|%.2f|%p|%.3f|%.3f|%.3f|%.2f|%.2f|%d|%.3f %.3f %.3f|%.3f %.3f %.3f",
                  static_cast<int>(sky.mode), sky.topColor.x, sky.topColor.y, sky.topColor.z, sky.horizonColor.x, sky.horizonColor.y,
                  sky.horizonColor.z, sky.groundColor.x, sky.groundColor.y, sky.groundColor.z, sky.intensity, sky.rotation,
                  static_cast<const void*>(sky.texture), sky.timeOfDay, sky.turbidity, sky.clouds, sky.sunAzimuth, sky.sunMaxElevation,
                  sky.stars ? 1 : 0, toward.x, toward.y, toward.z, sun.GetColor().x * sun.GetIntensity(), sun.GetColor().y * sun.GetIntensity(),
                  sun.GetColor().z * sun.GetIntensity());

    const bool keyChanged = environmentKey != key;

    // Gradiente e foto so mudam quando mexem neles; o fisico tem nuvens andando.
    if (!keyChanged && environmentReady && (!physical || sky.clouds <= 0.0f || (frameCounter % 4) != 0))
    {
        return;
    }

    StateGuard guard;
    GPU().SetDepthTest(false);
    GPU().SetBlend(RHI::BlendState::Off());
    GPU().SetCullMode(RHI::CullMode::None);
    GPU().SetDepthWrite(false);
    GPU().BindVertexInput(emptyVao);

    skyShader.Use();
    skyShader.SetMatrix4("uInverseViewProjection", Vertex::Matrix4::Identity());
    skyShader.SetInt("uSkyMode", physical ? 3 : (photo ? 2 : 1));
    skyShader.SetVector3("uSkyTop", Linear(sky.topColor));
    skyShader.SetVector3("uSkyHorizon", Linear(sky.horizonColor));
    skyShader.SetVector3("uSkyGround", Linear(sky.groundColor));
    skyShader.SetFloat("uSkyIntensity", sky.intensity);
    skyShader.SetFloat("uSkyRotation", sky.rotation * Pi / 180.0f);
    skyShader.SetInt("uSkyTexture", static_cast<int>(SkyTextureUnit));
    skyShader.SetInt("uSunDisk", 0);
    skyShader.SetVector3("uSunDirection", sun.GetDirection());
    skyShader.SetVector3("uSunColor", sun.GetColor() * sun.GetIntensity());
    skyShader.SetInt("uFogEnabled", 0);
    skyShader.SetInt("uFogAffectsSky", 0);

    if (physical)
    {
        SetPhysicalSkyUniforms(skyShader, scene);

        if (keyChanged || !environmentReady)
        {
            GPU().BindFramebuffer(atmosphereFramebuffer);
            GPU().SetViewport(0, 0, AtmosphereWidth, AtmosphereHeight);
            skyShader.SetInt("uPass", 1);
            GPU().Draw(RHI::Primitive::Triangles, 0, 3);
            ++stats.drawCalls;
        }

        GPU().BindTexture(SkyTextureUnit, atmosphereTexture);
    }
    else if (photo)
    {
        sky.texture->Bind(SkyTextureUnit);
    }

    GPU().BindFramebuffer(environmentFramebuffer);
    GPU().SetViewport(0, 0, EnvironmentWidth, EnvironmentHeight);
    skyShader.SetInt("uPass", 2);
    GPU().Draw(RHI::Primitive::Triangles, 0, 3);
    ++stats.drawCalls;

    // Luz ambiente (SH): le a imagem 360 quando o ceu muda (ou de vez em quando, pelas nuvens).
    if (keyChanged || !skySHReady || frameCounter - environmentSHFrame >= 30)
    {
        std::vector<float> pixels(static_cast<size_t>(EnvironmentWidth * EnvironmentHeight * 4));
        GPU().ReadPixels(environmentFramebuffer, 0, 0, 0, EnvironmentWidth, EnvironmentHeight, RHI::PixelLayout::RGBA, RHI::PixelType::Float, pixels.data());
        Vertex::SkyModel::ProjectEquirect(pixels.data(), EnvironmentWidth, EnvironmentHeight, false, skySH);

        // Cor media logo acima do horizonte (a nevoa do ceu fisico usa essa cor).
        Vertex::Vector3 horizon(0.0f, 0.0f, 0.0f);
        int samples = 0;
        for (int y = EnvironmentHeight / 2 + 1; y < EnvironmentHeight / 2 + 4; ++y)
        {
            for (int x = 0; x < EnvironmentWidth; ++x)
            {
                const float* p = &pixels[static_cast<size_t>((y * EnvironmentWidth + x) * 4)];
                if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) continue;
                horizon += Vertex::Vector3(p[0], p[1], p[2]);
                ++samples;
            }
        }
        skyHorizon = samples > 0 ? horizon * (1.0f / static_cast<float>(samples)) : Vertex::Vector3(0.5f, 0.6f, 0.7f);
        Vertex::SkyModel::RadianceToIrradiance(skySH);
        skySHReady = true;
        environmentSHFrame = frameCounter;
    }

    GPU().GenerateMipmaps(environmentTexture);
    GPU().UnbindTexture(SkyTextureUnit);

    GPU().BindVertexInput({});
    GPU().SetDepthTest(true);
    GPU().SetCullMode(RHI::CullMode::Back);
    GPU().SetDepthWrite(true);

    environmentKey = key;
    environmentReady = true;
}

void Renderer::ApplyIndirectFrameUniforms(const Shader& shader, const Vertex::Scene& scene)
{
    const Vertex::SkySettings& sky = scene.GetSky();

    shader.SetInt("uProbeCube", static_cast<int>(ProbeCubeUnit));
    shader.SetInt("uImpostorNormal", static_cast<int>(ImpostorNormalUnit));
    shader.SetInt("uImpostor", 0);
    shader.SetVector2("uImpostorRange", 0.0f, 0.0f);
    shader.SetInt("uUseProbeCube", 0);
    shader.SetFloat("uProbeMaxLod", std::log2(static_cast<float>(ProbeSize)));

    frameUsesSH = false;

    if (sky.ambientFromSky && skySHReady && sky.mode != Vertex::SkyMode::Color)
    {
        for (int k = 0; k < 9; ++k) frameSH[k] = skySH[k] * std::max(sky.skyLight, 0.0f);
        frameUsesSH = true;
        // Agua e outros que usam a cor ambiente: a luz do ceu de cima.
        shader.SetVector3("uAmbientColor", Vertex::SkyModel::EvaluateSH(frameSH, Vertex::Vector3(0.0f, 1.0f, 0.0f)) * 0.8f);
    }
    else if (!frameProbes.empty())
    {
        AmbientToSH(scene.GetAmbientColor(), frameSH);
        frameUsesSH = true;
    }

    shader.SetInt("uUseSH", frameUsesSH ? 1 : 0);
    if (frameUsesSH) UploadSH(shader, frameSH);

    // Ceu fisico: reflexos leem a imagem 360 (ja com a forca do ceu) e a
    // nevoa tem a cor do horizonte (muda com a hora).
    if (sky.mode == Vertex::SkyMode::Physical && environmentReady)
    {
        if (skySHReady) shader.SetVector3("uFogColor", skyHorizon);
        shader.SetInt("uSkyMode", 2);
        shader.SetFloat("uSkyRotation", 0.0f);
        shader.SetFloat("uSkyIntensity", 1.0f);
        shader.SetFloat("uSkyMaxLod", std::log2(static_cast<float>(EnvironmentWidth)));
    }

    objectSHChanged = false;
}

void Renderer::ApplyIndirectObjectUniforms(const Shader& shader, const Vertex::GameObject* object)
{
    if (frameProbes.empty())
    {
        return;
    }

    const FrameProbe* best = nullptr;
    float weight = 0.0f;

    if (object)
    {
        const Vertex::Vector3 position = object->GetWorldPosition();

        for (const FrameProbe& probe : frameProbes)
        {
            const float distance = (probe.position - position).Length();
            if (distance >= probe.radius) continue;
            const float w = 1.0f - SmoothStep(probe.radius * 0.7f, probe.radius, distance);
            if (w > weight)
            {
                weight = w;
                best = &probe;
            }
        }
    }

    if (!best)
    {
        if (objectSHChanged)
        {
            shader.SetInt("uUseSH", frameUsesSH ? 1 : 0);
            if (frameUsesSH) UploadSH(shader, frameSH);
            shader.SetInt("uUseProbeCube", 0);
            objectSHChanged = false;
        }

        return;
    }

    Vertex::Vector3 sh[9];
    Vertex::SkyModel::LerpSH(frameSH, best->sh, weight, sh);
    shader.SetInt("uUseSH", 1);
    UploadSH(shader, sh);

    const bool cube = best->cube.IsValid() && weight > 0.5f;
    shader.SetInt("uUseProbeCube", cube ? 1 : 0);

    if (cube)
    {
        GPU().BindTexture(ProbeCubeUnit, best->cube);
    }

    objectSHChanged = true;
}

// ================================================================
// Sondas de luz
// ================================================================

void Renderer::GatherProbes(const Vertex::Scene& scene)
{
    frameProbes.clear();

    if (bakingProbes)
    {
        return;
    }

    bool needBake = false;

    for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
    {
        const Vertex::GameObject* object = scene.GetGameObject(i);

        if (!object || !object->IsActiveInHierarchy() || !object->HasLightProbe())
        {
            continue;
        }

        const Vertex::LightProbe& probe = object->GetLightProbe();
        const auto gpu = probeCubes.find(object);
        const bool hasCube = gpu != probeCubes.end() && gpu->second.cube.IsValid();

        if (!probe.baked || (probe.reflections && !hasCube))
        {
            needBake = true;
        }
    }

    // Sonda nova ou cena recem-aberta: calcula uma vez sozinha.
    if (needBake && deviceReady)
    {
        BakeLightProbes(const_cast<Vertex::Scene&>(scene));
    }

    for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
    {
        const Vertex::GameObject* object = scene.GetGameObject(i);

        if (!object || !object->IsActiveInHierarchy() || !object->HasLightProbe() || !object->GetLightProbe().baked)
        {
            continue;
        }

        const Vertex::LightProbe& probe = object->GetLightProbe();
        FrameProbe frame;
        frame.object = object;
        frame.position = object->GetWorldPosition();
        frame.radius = std::max(probe.radius, 0.1f);
        for (int k = 0; k < 9; ++k) frame.sh[k] = probe.sh[k] * std::max(probe.intensity, 0.0f);
        const auto gpu = probeCubes.find(object);
        frame.cube = probe.reflections && gpu != probeCubes.end() ? gpu->second.cube : RHI::TextureHandle{};
        frameProbes.push_back(frame);
    }
}

int Renderer::BakeLightProbes(Vertex::Scene& scene)
{
    if (!deviceReady || bakingProbes || !defaultShader.IsValid())
    {
        return 0;
    }

    EnsureLightingResources();

    if (!probeFramebuffer)
    {
        probeColor = NewTexture(ProbeSize, ProbeSize, RHI::Format::RGBA16F, RHI::Filter::Linear, RHI::Wrap::ClampToEdge);
        probeDepth = NewTexture(ProbeSize, ProbeSize, RHI::Format::Depth24, RHI::Filter::Nearest, RHI::Wrap::ClampToEdge);

        if (!NewFramebuffer(probeFramebuffer, probeColor, {}, probeDepth))
        {
            std::cerr << "Renderer: sondas de luz sem imagem para desenhar.\n";
            return 0;
        }
    }

    StateGuard guard;
    bakingProbes = true;
    const Vertex::Camera savedCamera = scene.GetCamera();
    const int savedWidth = frameWidth;
    const int savedHeight = frameHeight;
    const std::vector<FrameProbe> savedProbes = frameProbes;
    frameWidth = ProbeSize;
    frameHeight = ProbeSize;

    UpdateEnvironment(scene);

    const Vertex::Vector3 directions[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    std::vector<float> faces[6];
    Vertex::Matrix4 viewProjection[6];
    Vertex::Vector3 forwards[6];
    int baked = 0;

    // Duas passadas: na segunda, as fotos ja usam a luz das sondas (o chao
    // de uma sala aparece escuro no reflexo, como e de verdade).
    for (int bounce = 0; bounce < 2; ++bounce)
    {
    if (bounce == 1)
    {
        frameProbes.clear();
        for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
        {
            const Vertex::GameObject* object = scene.GetGameObject(i);
            if (!object || !object->IsActiveInHierarchy() || !object->HasLightProbe() || !object->GetLightProbe().baked) continue;
            FrameProbe frame;
            frame.object = object;
            frame.position = object->GetWorldPosition();
            frame.radius = std::max(object->GetLightProbe().radius, 0.1f);
            for (int k = 0; k < 9; ++k) frame.sh[k] = object->GetLightProbe().sh[k] * std::max(object->GetLightProbe().intensity, 0.0f);
            const auto gpu = probeCubes.find(object);
            frame.cube = object->GetLightProbe().reflections && gpu != probeCubes.end() ? gpu->second.cube : RHI::TextureHandle{};
            frameProbes.push_back(frame);
        }
        if (frameProbes.empty()) break;
        baked = 0;
    }

    for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
    {
        Vertex::GameObject* object = scene.GetGameObject(i);

        if (!object || !object->IsActiveInHierarchy() || !object->HasLightProbe())
        {
            continue;
        }

        Vertex::LightProbe& probe = object->GetLightProbe();
        const Vertex::Vector3 position = object->GetWorldPosition();

        for (int f = 0; f < 6; ++f)
        {
            Vertex::Camera camera = savedCamera;
            camera.SetPosition(position);
            camera.SetFOV(100.0f);   // sobra nas bordas (as faces de cima e de baixo nao chegam a 90 graus certinhos)
            camera.SetAspectRatio(1.0f);
            camera.SetNearPlane(0.05f);
            camera.SetFarPlane(std::max(savedCamera.GetFarPlane(), 500.0f));
            Vertex::Vector3 target = position + directions[f];
            if (f == 2 || f == 3) target = target + Vertex::Vector3(0.0f, 0.0f, -0.0001f);
            camera.LookAt(target);
            scene.SetCamera(camera);

            SelectLights(scene);
            RenderShadowPass(scene);
            RenderLocalShadows(scene);

            GPU().BindFramebuffer(probeFramebuffer);
            GPU().SetViewport(0, 0, ProbeSize, ProbeSize);
            const Vertex::Vector3 background = Linear(scene.GetBackgroundColor());
            GPU().SetDepthWrite(true);
            GPU().Clear(RHI::ClearColor | RHI::ClearDepth, background.x, background.y, background.z, 1.0f);
            RenderMainPass(scene, false);
            RenderSky(scene);

            faces[f].assign(static_cast<size_t>(ProbeSize * ProbeSize * 4), 0.0f);
            GPU().BindFramebuffer(probeFramebuffer);
            GPU().ReadPixels(probeFramebuffer, 0, 0, 0, ProbeSize, ProbeSize, RHI::PixelLayout::RGBA, RHI::PixelType::Float, faces[f].data());
            viewProjection[f] = camera.GetProjectionMatrix() * camera.GetViewMatrix();
            forwards[f] = camera.GetForward();
        }

        // Le a foto certa para uma direcao.
        auto sample = [&](const Vertex::Vector3& d) -> Vertex::Vector3
        {
            int bestFace = 0;
            float bestDot = -2.0f;
            for (int f = 0; f < 6; ++f)
            {
                const float dot = forwards[f].Dot(d);
                if (dot > bestDot) { bestDot = dot; bestFace = f; }
            }
            const Vertex::Matrix4& m = viewProjection[bestFace];
            const Vertex::Vector3 p = position + d;
            const float cx = m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12];
            const float cy = m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13];
            const float cw = m.m[3] * p.x + m.m[7] * p.y + m.m[11] * p.z + m.m[15];
            if (cw <= 1e-6f) return Vertex::Vector3(0.0f, 0.0f, 0.0f);
            const int px = std::clamp(static_cast<int>((cx / cw * 0.5f + 0.5f) * ProbeSize), 0, ProbeSize - 1);
            const int py = std::clamp(static_cast<int>((cy / cw * 0.5f + 0.5f) * ProbeSize), 0, ProbeSize - 1);
            const float* texel = &faces[bestFace][static_cast<size_t>((py * ProbeSize + px) * 4)];
            return Vertex::Vector3(texel[0], texel[1], texel[2]);
        };

        // Luz ambiente: imagem 360 montada das 6 fotos -> SH.
        const int ew = 64, eh = 32;
        std::vector<float> equirect(static_cast<size_t>(ew * eh * 4), 0.0f);
        for (int y = 0; y < eh; ++y)
        {
            for (int x = 0; x < ew; ++x)
            {
                const float v = (static_cast<float>(y) + 0.5f) / eh;
                const float theta = (1.0f - v) * Pi;
                const float phi = ((static_cast<float>(x) + 0.5f) / ew - 0.5f) * 2.0f * Pi;
                const Vertex::Vector3 d(std::sin(theta) * std::cos(phi), std::cos(theta), std::sin(theta) * std::sin(phi));
                const Vertex::Vector3 c = sample(d);
                float* out = &equirect[static_cast<size_t>((y * ew + x) * 4)];
                out[0] = c.x; out[1] = c.y; out[2] = c.z; out[3] = 1.0f;
            }
        }
        Vertex::SkyModel::ProjectEquirect(equirect.data(), ew, eh, false, probe.sh);
        Vertex::SkyModel::RadianceToIrradiance(probe.sh);
        probe.baked = true;

        // Reflexo: cubo (faces +X -X +Y -Y +Z -Z).
        ProbeGPU& gpu = probeCubes[object];
        if (probe.reflections)
        {
            GPU().DestroyTexture(gpu.cube);
            RHI::TextureDesc desc;
            desc.type = RHI::TextureType::Cube;
            desc.format = RHI::Format::RGBA16F;
            desc.width = desc.height = ProbeSize;
            gpu.cube = GPU().CreateTexture(desc);
            std::vector<float> face(static_cast<size_t>(ProbeSize * ProbeSize * 4));

            for (int f = 0; f < 6; ++f)
            {
                for (int y = 0; y < ProbeSize; ++y)
                {
                    for (int x = 0; x < ProbeSize; ++x)
                    {
                        const float s = (static_cast<float>(x) + 0.5f) / ProbeSize * 2.0f - 1.0f;
                        const float t = (static_cast<float>(y) + 0.5f) / ProbeSize * 2.0f - 1.0f;
                        Vertex::Vector3 d;
                        switch (f)
                        {
                        case 0: d = Vertex::Vector3(1.0f, -t, -s); break;
                        case 1: d = Vertex::Vector3(-1.0f, -t, s); break;
                        case 2: d = Vertex::Vector3(s, 1.0f, t); break;
                        case 3: d = Vertex::Vector3(s, -1.0f, -t); break;
                        case 4: d = Vertex::Vector3(s, -t, 1.0f); break;
                        default: d = Vertex::Vector3(-s, -t, -1.0f); break;
                        }
                        const Vertex::Vector3 c = sample(d.Normalized());
                        float* out = &face[static_cast<size_t>((y * ProbeSize + x) * 4)];
                        out[0] = c.x; out[1] = c.y; out[2] = c.z; out[3] = 1.0f;
                    }
                }

                RHI::TextureUpdate update;
                update.layer = f;
                update.width = update.height = ProbeSize;
                update.data = face.data();
                update.type = RHI::PixelType::Float;
                GPU().UpdateTexture(gpu.cube, update);
            }

            RHI::SamplerState sampler;
            sampler.minFilter = RHI::Filter::LinearMipmapLinear;
            sampler.setWrapW = true;
            GPU().SetSampler(gpu.cube, sampler);
            GPU().GenerateMipmaps(gpu.cube);
        }
        gpu.baked = true;
        ++baked;
    }
    }

    scene.SetCamera(savedCamera);
    frameWidth = savedWidth;
    frameHeight = savedHeight;
    frameProbes = savedProbes;
    bakingProbes = false;

    // Sombras e luzes voltam para a camera de verdade.
    SelectLights(scene);
    RenderShadowPass(scene);
    RenderLocalShadows(scene);

    return baked;
}

// ================================================================
// SSAO
// ================================================================

void Renderer::RenderSSAO(const Vertex::Scene& scene, PostTargets& targets)
{
    if (!EnsureLightingResources() || !ssaoShader.IsValid())
    {
        return;
    }

    const int width = std::max(targets.width / 2, 1);
    const int height = std::max(targets.height / 2, 1);

    if (!targets.aoTexture || targets.aoWidth != width || targets.aoHeight != height)
    {
        GPU().DestroyFramebuffer(targets.aoFramebuffer);
        GPU().DestroyTexture(targets.aoTexture);
        targets.aoTexture = NewTexture(width, height, RHI::Format::R8, RHI::Filter::Linear, RHI::Wrap::ClampToEdge);
        if (!NewFramebuffer(targets.aoFramebuffer, targets.aoTexture, {}, {}))
        {
            GPU().DestroyTexture(targets.aoTexture);
            return;
        }
        targets.aoWidth = width;
        targets.aoHeight = height;
    }

    const Vertex::Camera& camera = scene.GetCamera();
    const Vertex::Matrix4 projection = camera.GetProjectionMatrix();

    GPU().BindFramebuffer(targets.aoFramebuffer);
    GPU().SetViewport(0, 0, width, height);
    GPU().SetDepthTest(false);
    GPU().SetBlend(RHI::BlendState::Off());

    ssaoShader.Use();
    ssaoShader.SetInt("uDepth", 0);
    ssaoShader.SetMatrix4("uProjection", projection);
    ssaoShader.SetMatrix4("uInverseProjection", projection.Inverse());
    ssaoShader.SetVector2("uTexel", 1.0f / targets.width, 1.0f / targets.height);
    ssaoShader.SetFloat("uRadius", std::clamp(scene.GetPostProcess().ssaoRadius, 0.05f, 10.0f));

    GPU().BindTexture(0, targets.hdrDepth);
    GPU().BindVertexInput(emptyVao);
    GPU().Draw(RHI::Primitive::Triangles, 0, 3);
    ++stats.drawCalls;
}

// ================================================================
// LOD das malhas
// ================================================================

bool Renderer::IsLodCulled(const Vertex::GameObject& object) const
{
    const Vertex::LodSettings& lod = object.GetLod();
    return lod.enabled && lod.cullDistance > 0.0f && (object.GetWorldPosition() - lastEye).Length() > lod.cullDistance;
}

const Vertex::GPUMesh& Renderer::SelectLodMesh(const Vertex::GameObject& object)
{
    const Vertex::GPUMesh& full = object.GetGPUMesh();
    const Vertex::LodSettings& lod = object.GetLod();
    const Vertex::Mesh* mesh = object.GetMesh();

    if (!lod.enabled || !mesh || mesh->GetIndices().size() < 96)
    {
        return full;
    }

    const float distance = (object.GetWorldPosition() - lastEye).Length();
    const int level = distance >= lod.distance2 ? 2 : (distance >= lod.distance1 ? 1 : 0);

    if (level == 0)
    {
        return full;
    }

    // Copias da mesma malha (dividida) dividem tambem o LOD.
    const MeshKey lodKey = full.IsShared() ? MeshKey{ full.shareKey[0], full.shareKey[1] }
                                           : MeshKey{ static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(&object)), 0 };
    LodGPU& gpu = lodMeshes[lodKey];
    gpu.lastUsed = frameCounter;
    const float q1 = std::clamp(lod.quality1, 0.05f, 1.0f);
    const float q2 = std::clamp(lod.quality2, 0.02f, 1.0f);

    if (gpu.sourceVertices != mesh->GetVertices().size() || gpu.sourceIndices != mesh->GetIndices().size() || gpu.quality[0] != q1 ||
        gpu.quality[1] != q2)
    {
        DestroyGPUMesh(gpu.levels[0]);
        DestroyGPUMesh(gpu.levels[1]);
        UploadMesh(Vertex::MeshSimplify::Simplify(*mesh, q1), gpu.levels[0]);
        UploadMesh(Vertex::MeshSimplify::Simplify(*mesh, q2), gpu.levels[1]);
        gpu.sourceVertices = mesh->GetVertices().size();
        gpu.sourceIndices = mesh->GetIndices().size();
        gpu.quality[0] = q1;
        gpu.quality[1] = q2;
    }

    const Vertex::GPUMesh& chosen = gpu.levels[level - 1];

    if (!chosen.IsValid())
    {
        return full;
    }

    ++lastLodDraws;
    return chosen;
}

// ================================================================
// Impostores da folhagem
// ================================================================

const Renderer::ImpostorGPU* Renderer::GetImpostor(const Vertex::Terrain::FoliageType& type)
{
    if (!EnsureLightingResources() || !impostorCaptureShader.IsValid())
    {
        return nullptr;
    }

    char key[64];
    if (type.shape == Vertex::Terrain::FoliageShape::Model)
    {
        if (!type.modelRef) return nullptr;
        std::snprintf(key, sizeof(key), "model:%p", static_cast<const void*>(type.modelRef));
    }
    else
    {
        std::snprintf(key, sizeof(key), "shape:%d", static_cast<int>(type.shape));
    }

    auto found = impostors.find(key);

    if (found != impostors.end())
    {
        return found->second.ok ? &found->second : nullptr;
    }

    ImpostorGPU& impostor = impostors[key];
    std::vector<const Vertex::Mesh*> meshes;
    std::vector<const Texture*> textures;
    std::vector<Vertex::Vector3> colors;
    Vertex::Mesh builtin;

    if (type.shape == Vertex::Terrain::FoliageShape::Model)
    {
        for (size_t p = 0; p < type.modelRef->parts.size(); ++p)
        {
            meshes.push_back(&type.modelRef->parts[p].mesh);
            textures.push_back(p < type.partTextures.size() ? type.partTextures[p] : nullptr);
            colors.push_back(type.modelRef->parts[p].baseColor);
        }
    }
    else
    {
        float height = 1.0f;
        builtin = Vertex::BuildFoliageMesh(type.shape, height);
        meshes.push_back(&builtin);
        textures.push_back(nullptr);
        colors.push_back(Vertex::Vector3(1.0f, 1.0f, 1.0f));
    }

    impostor.ok = CaptureImpostor(impostor, meshes, textures, colors);
    return impostor.ok ? &impostor : nullptr;
}

bool Renderer::CaptureImpostor(ImpostorGPU& out, const std::vector<const Vertex::Mesh*>& meshes, const std::vector<const Texture*>& textures,
                               const std::vector<Vertex::Vector3>& colors)
{
    float minY = 1e9f, maxY = -1e9f, radius = 0.0f;

    for (const Vertex::Mesh* mesh : meshes)
    {
        for (const Vertex::Vertex& v : mesh->GetVertices())
        {
            minY = std::min(minY, v.position.y);
            maxY = std::max(maxY, v.position.y);
            radius = std::max(radius, std::sqrt(v.position.x * v.position.x + v.position.z * v.position.z));
        }
    }

    if (maxY <= minY || radius <= 0.0f)
    {
        return false;
    }

    radius *= 1.04f;
    const float height = (maxY - minY) * 1.02f;
    const int width = ImpostorFrames * ImpostorFrameSize;

    out.color = NewTexture(width, ImpostorFrameSize, RHI::Format::RGBA16F, RHI::Filter::LinearMipmapLinear, RHI::Wrap::ClampToEdge);
    out.normal = NewTexture(width, ImpostorFrameSize, RHI::Format::RGBA8, RHI::Filter::LinearMipmapLinear, RHI::Wrap::ClampToEdge);
    RHI::TextureHandle depth = NewTexture(width, ImpostorFrameSize, RHI::Format::Depth24, RHI::Filter::Nearest, RHI::Wrap::ClampToEdge);
    RHI::FramebufferHandle framebuffer;

    if (!NewFramebuffer(framebuffer, out.color, out.normal, depth))
    {
        GPU().DestroyTexture(depth);
        GPU().DestroyFramebuffer(framebuffer);
        return false;
    }

    std::vector<Vertex::GPUMesh> gpu(meshes.size());
    for (size_t i = 0; i < meshes.size(); ++i) UploadMesh(*meshes[i], gpu[i]);

    {
        StateGuard guard;
        GPU().BindFramebuffer(framebuffer);
        GPU().SetViewport(0, 0, width, ImpostorFrameSize);
        GPU().SetBlend(RHI::BlendState::Off());
        GPU().SetCullMode(RHI::CullMode::None);
        GPU().SetDepthTest(true);
        GPU().SetDepthFunc(RHI::CompareFunc::Less);
        GPU().SetDepthWrite(true);
        // Fundo transparente com a cor parecida com a da planta (os mipmaps nao escurecem a borda).
        GPU().Clear(RHI::ClearColor | RHI::ClearDepth, 0.2f, 0.3f, 0.15f, 0.0f);

        impostorCaptureShader.Use();
        impostorCaptureShader.SetInt("uTexture", 0);

        const Vertex::Vector3 center(0.0f, (minY + maxY) * 0.5f, 0.0f);
        const Vertex::Matrix4 projection = Vertex::Matrix4::Orthographic(-radius, radius, -height * 0.5f, height * 0.5f, 0.01f, radius * 8.0f + 2.0f);
        impostorCaptureShader.SetMatrix4("uProjection", projection);

        for (int frame = 0; frame < ImpostorFrames; ++frame)
        {
            const float angle = static_cast<float>(frame) * 2.0f * Pi / ImpostorFrames;
            const Vertex::Vector3 eye = center + Vertex::Vector3(std::sin(angle), 0.0f, std::cos(angle)) * (radius * 4.0f + 1.0f);
            impostorCaptureShader.SetMatrix4("uView", Vertex::Matrix4::LookAt(eye, center, Vertex::Vector3(0.0f, 1.0f, 0.0f)));
            GPU().SetViewport(frame * ImpostorFrameSize, 0, ImpostorFrameSize, ImpostorFrameSize);

            for (size_t i = 0; i < gpu.size(); ++i)
            {
                const Texture* texture = i < textures.size() ? textures[i] : nullptr;
                const bool hasTexture = texture && texture->IsValid();
                if (hasTexture) texture->Bind(0);
                impostorCaptureShader.SetInt("uUseTexture", hasTexture ? 1 : 0);
                impostorCaptureShader.SetFloat("uAlphaCutoff", hasTexture ? 0.5f : -1.0f);
                impostorCaptureShader.SetVector3("uBaseColor", i < colors.size() ? colors[i] : Vertex::Vector3(1.0f, 1.0f, 1.0f));
                DrawGPUMesh(gpu[i]);
            }
        }

        GPU().SetCullMode(RHI::CullMode::Back);
    }

    for (Vertex::GPUMesh& mesh : gpu) DestroyGPUMesh(mesh);
    GPU().DestroyFramebuffer(framebuffer);
    GPU().DestroyTexture(depth);

    for (RHI::TextureHandle texture : { out.color, out.normal })
    {
        GPU().GenerateMipmaps(texture);
    }
    GPU().UnbindTexture(0);

    out.size = Vertex::Vector3(radius * 2.0f, height, minY);
    return true;
}
