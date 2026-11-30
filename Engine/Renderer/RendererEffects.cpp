// Efeitos do Renderer: pos-processamento (bloom, tonemap, cor, FXAA),
// ceu, sombras das luzes locais e particulas.
#include "Renderer.h"

#include "Camera.h"

#include "RendererRHI.h"
#include "../Scenes/Scene.h"
#include "../Scenes/GameObject.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>

namespace
{
    // Unidades de textura (as mesmas do Renderer.cpp).
    constexpr unsigned int SkyTextureUnit = 5;

    Vertex::Vector3 ToLinear(const Vertex::Vector3& c)
    {
        return Vertex::Vector3(std::pow(std::max(c.x, 0.0f), 2.2f),
                               std::pow(std::max(c.y, 0.0f), 2.2f),
                               std::pow(std::max(c.z, 0.0f), 2.2f));
    }

    // Alvo de desenho com cor (ou profundidade). Sem cor = so profundidade.
    bool MakeFramebuffer(RHI::FramebufferHandle& framebuffer, RHI::TextureHandle color, RHI::TextureHandle depth)
    {
        framebuffer = GPU().CreateFramebuffer();

        if (color)
        {
            GPU().AttachColor(framebuffer, 0, TextureAttachment(color));
        }
        else
        {
            GPU().SetColorTargets(framebuffer, 0);
        }

        if (depth)
        {
            GPU().AttachDepth(framebuffer, TextureAttachment(depth));
        }

        return GPU().IsFramebufferComplete(framebuffer);
    }
}

// ================================================================
// Shaders e alvos
// ================================================================

bool Renderer::LoadEffectShaders()
{
    const bool ok =
        skyShader.LoadFromFiles("Shaders/fullscreen.vert", "Shaders/sky.frag") &&
        postShader.LoadFromFiles("Shaders/fullscreen.vert", "Shaders/post.frag") &&
        fxaaShader.LoadFromFiles("Shaders/fullscreen.vert", "Shaders/fxaa.frag") &&
        bloomDownShader.LoadFromFiles("Shaders/fullscreen.vert", "Shaders/bloom_down.frag") &&
        bloomUpShader.LoadFromFiles("Shaders/fullscreen.vert", "Shaders/bloom_up.frag") &&
        particleShader.LoadFromFiles("Shaders/particle.vert", "Shaders/particle.frag");

    if (!ok)
    {
        std::cerr << "Renderer: falha ao carregar os shaders de efeitos.\n";
        return false;
    }

    if (!emptyVao)
    {
        emptyVao = GPU().CreateVertexInput(RHI::VertexInputDesc{});
    }

    // Particula padrao: bolinha suave (64x64, branca com borda transparente).
    if (!defaultParticleTexture.IsValid())
    {
        const int size = 64;
        std::vector<unsigned char> pixels(static_cast<size_t>(size * size * 4));

        for (int y = 0; y < size; ++y)
        {
            for (int x = 0; x < size; ++x)
            {
                const float dx = (static_cast<float>(x) + 0.5f) / size * 2.0f - 1.0f;
                const float dy = (static_cast<float>(y) + 0.5f) / size * 2.0f - 1.0f;
                const float d = std::sqrt(dx * dx + dy * dy);
                float a = std::clamp(1.0f - d, 0.0f, 1.0f);
                a = a * a * (3.0f - 2.0f * a);

                unsigned char* p = &pixels[static_cast<size_t>((y * size + x) * 4)];
                p[0] = p[1] = p[2] = 255;
                p[3] = static_cast<unsigned char>(a * 255.0f + 0.5f);
            }
        }

        defaultParticleTexture.CreateFromPixels(size, size, pixels.data(), false, true);
    }

    GPU().SetSeamlessCubemaps(true);

    effectsReady = true;
    return true;
}

Renderer::PostTargets* Renderer::GetPostTargets(int width, int height)
{
    if (width <= 0 || height <= 0)
    {
        return nullptr;
    }

    for (PostTargets& targets : postTargets)
    {
        if (targets.width == width && targets.height == height)
        {
            targets.lastUsed = frameCounter;
            return &targets;
        }
    }

    // Guarda ate 3 tamanhos (cena do editor, previa da camera, jogo):
    // o menos usado recentemente da lugar ao novo.
    if (postTargets.size() >= 3)
    {
        auto oldest = std::min_element(postTargets.begin(), postTargets.end(),
            [](const PostTargets& a, const PostTargets& b) { return a.lastUsed < b.lastUsed; });
        DestroyPostTargets(*oldest);
        postTargets.erase(oldest);
    }

    PostTargets targets;
    targets.width = width;
    targets.height = height;
    targets.lastUsed = frameCounter;

    targets.hdrColor = CreateTargetTexture(RHI::Format::RGBA16F, width, height, RHI::Filter::Linear, RHI::Filter::Linear);
    targets.hdrDepth = CreateTargetTexture(RHI::Format::Depth24, width, height, RHI::Filter::Nearest, RHI::Filter::Nearest);
    targets.ldrColor = CreateTargetTexture(RHI::Format::RGBA8, width, height, RHI::Filter::Linear, RHI::Filter::Linear);

    bool ok = MakeFramebuffer(targets.hdrFramebuffer, targets.hdrColor, targets.hdrDepth) &&
              MakeFramebuffer(targets.ldrFramebuffer, targets.ldrColor, {});

    // Bloom: metade do tamanho, depois um quarto... ate ~8 pixels (6 niveis).
    int w = width / 2;
    int h = height / 2;

    for (int level = 0; ok && level < 6 && w >= 4 && h >= 4; ++level)
    {
        PostTargets::Mip mip;
        mip.width = w;
        mip.height = h;
        mip.texture = CreateTargetTexture(RHI::Format::RG11B10F, w, h, RHI::Filter::Linear, RHI::Filter::Linear);
        ok = MakeFramebuffer(mip.framebuffer, mip.texture, {});
        targets.bloom.push_back(mip);
        w /= 2;
        h /= 2;
    }

    if (!ok)
    {
        std::cerr << "Renderer: nao foi possivel criar as imagens do pos-processamento ("
                  << width << "x" << height << ").\n";
        DestroyPostTargets(targets);
        return nullptr;
    }

    postTargets.push_back(targets);
    return &postTargets.back();
}

void Renderer::DestroyPostTargets(PostTargets& targets)
{
    if (!RHI::IsReady())
    {
        return;
    }

    for (PostTargets::Mip& mip : targets.bloom)
    {
        GPU().DestroyFramebuffer(mip.framebuffer);
        GPU().DestroyTexture(mip.texture);
    }

    targets.bloom.clear();

    GPU().DestroyFramebuffer(targets.hdrFramebuffer);
    GPU().DestroyFramebuffer(targets.ldrFramebuffer);
    GPU().DestroyFramebuffer(targets.aoFramebuffer);
    GPU().DestroyTexture(targets.aoTexture);
    GPU().DestroyTexture(targets.hdrColor);
    GPU().DestroyTexture(targets.hdrDepth);
    GPU().DestroyTexture(targets.ldrColor);

    targets = PostTargets();
}

void Renderer::DestroyEffects()
{
    ReleaseUnusedTerrainSplats(true);

    for (PostTargets& targets : postTargets)
    {
        DestroyPostTargets(targets);
    }

    postTargets.clear();

    if (RHI::IsReady())
    {
        for (int i = 0; i < MaxSpotShadows; ++i)
        {
            GPU().DestroyFramebuffer(spotShadowFramebuffers[i]);
            GPU().DestroyTexture(spotShadowTextures[i]);
        }

        GPU().DestroyFramebuffer(pointShadowFramebuffer);

        for (int i = 0; i < MaxPointShadows; ++i)
        {
            GPU().DestroyTexture(pointShadowTextures[i]);
        }

        GPU().DestroyVertexInput(particleVao);
        GPU().DestroyBuffer(particleVbo);
    }

    particleVao = {};
    particleVbo = {};
    particleCapacity = 0;
    localShadowsReady = false;

    defaultParticleTexture.Destroy();
    skyShader.Destroy();
    postShader.Destroy();
    fxaaShader.Destroy();
    bloomDownShader.Destroy();
    bloomUpShader.Destroy();
    particleShader.Destroy();
    effectsReady = false;
}

// ================================================================
// Luzes locais e as sombras delas
// ================================================================

void Renderer::SelectLights(const Vertex::Scene& scene)
{
    const Vertex::Camera& camera = scene.GetCamera();

    struct Candidate
    {
        const Vertex::GameObject* object;
        float distance;
    };

    std::vector<Candidate> candidates;

    for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
    {
        const Vertex::GameObject* object = scene.GetGameObject(i);

        if (object && object->HasLight() && object->GetLight().enabled && object->IsActiveInHierarchy())
        {
            const float distance = (object->GetWorldPosition() - camera.GetPosition()).Length() - object->GetLight().range;
            candidates.push_back({ object, distance });
        }
    }

    std::stable_sort(candidates.begin(), candidates.end(),
        [](const Candidate& a, const Candidate& b) { return a.distance < b.distance; });

    constexpr size_t MaxLights = 8;
    frameLights.clear();

    int spots = 0;
    int points = 0;

    for (size_t i = 0; i < candidates.size() && i < MaxLights; ++i)
    {
        FrameLight light;
        light.object = candidates[i].object;

        const Vertex::Light& data = light.object->GetLight();

        if (data.castShadows && !localShadowsFailed)
        {
            if (data.type == Vertex::LightType::Spot && spots < MaxSpotShadows)
            {
                light.shadowSlot = spots++;
            }
            else if (data.type == Vertex::LightType::Point && points < MaxPointShadows)
            {
                light.shadowSlot = 4 + points++;
            }
        }

        frameLights.push_back(light);
    }
}

bool Renderer::EnsureLocalShadowMaps()
{
    if (localShadowsReady)
    {
        return true;
    }

    if (localShadowsFailed)
    {
        return false;
    }

    bool ok = true;

    for (int i = 0; i < MaxSpotShadows && ok; ++i)
    {
        spotShadowTextures[i] = CreateTargetTexture(RHI::Format::Depth24, SpotShadowSize, SpotShadowSize, RHI::Filter::Nearest, RHI::Filter::Nearest);
        ok = MakeFramebuffer(spotShadowFramebuffers[i], {}, spotShadowTextures[i]);
    }

    for (int i = 0; i < MaxPointShadows && ok; ++i)
    {
        RHI::TextureDesc desc;
        desc.type = RHI::TextureType::Cube;
        desc.format = RHI::Format::Depth24;
        desc.width = desc.height = PointShadowSize;
        pointShadowTextures[i] = GPU().CreateTexture(desc);

        RHI::SamplerState sampler;
        sampler.minFilter = sampler.magFilter = RHI::Filter::Nearest;
        sampler.setWrapW = true;
        GPU().SetSampler(pointShadowTextures[i], sampler);
    }

    if (ok)
    {
        // Um framebuffer so: cada face do cubo e ligada na hora de desenhar.
        pointShadowFramebuffer = GPU().CreateFramebuffer();
        GPU().SetColorTargets(pointShadowFramebuffer, 0);
        GPU().AttachDepth(pointShadowFramebuffer, TextureAttachment(pointShadowTextures[0], 0));
        ok = GPU().IsFramebufferComplete(pointShadowFramebuffer);
    }

    if (!ok)
    {
        std::cerr << "Renderer: sombras de lampadas e spots desativadas (framebuffer falhou).\n";
        localShadowsFailed = true;
        return false;
    }

    localShadowsReady = true;
    return true;
}

void Renderer::DrawShadowCasters(const Vertex::Scene& scene, const Vertex::Matrix4& lightSpace)
{
    // So o que cai dentro do mapa de sombra desta luz (o resto nem seria gravado).
    const Vertex::Frustum frustum = Vertex::Frustum::FromMatrix(lightSpace);

    for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
    {
        const Vertex::GameObject* object = scene.GetGameObject(i);

        if (!object || !object->IsActiveInHierarchy() || !object->GetCastShadows() || !object->HasGPUMesh() || object->HasWater() ||
            IsLodCulled(*object))
        {
            continue;
        }

        if (frustumCulling && !IsInFrustum(*object, frustum))
        {
            ++stats.shadowCastersCulled;
            continue;
        }

        const Vertex::Material& material = object->GetMaterial();
        const Vertex::MaterialSurface& surface = material.GetSurface();

        // Bem transparente (vidro fino) nao faz sombra.
        if (surface.alphaMode == Vertex::AlphaMode::Blend && surface.opacity < 0.5f)
        {
            continue;
        }

        const bool cutout = surface.alphaMode == Vertex::AlphaMode::Cutout;
        const Texture* texture = material.GetTexture();
        const bool hasTexture = texture && texture->IsValid();

        shadowShader.SetInt("uAlphaCutout", cutout ? 1 : 0);

        if (cutout)
        {
            shadowShader.SetFloat("uAlphaCutoff", surface.alphaCutoff);
            shadowShader.SetFloat("uOpacity", surface.opacity);
            shadowShader.SetInt("uUseTexture", hasTexture ? 1 : 0);
            shadowShader.SetVector2("uUVScale", surface.tilingU, surface.tilingV);

            if (hasTexture)
            {
                texture->Bind(0);
            }
        }

        shadowShader.SetMatrix4("uModel", object->GetWorldMatrix());
        ApplySkinning(shadowShader, *object);

        DrawGPUMesh(SelectLodMesh(*object));
    }

    // Arvores e pedras tambem fazem sombra (a grama nao, por padrao).
    DrawFoliage(scene, shadowShader, true, frustumCulling ? &frustum : nullptr);
}

void Renderer::RenderLocalShadows(const Vertex::Scene& scene)
{
    bool any = false;

    for (const FrameLight& light : frameLights)
    {
        any = any || light.shadowSlot >= 0;
    }

    if (!any || !shadowShader.IsValid() || !EnsureLocalShadowMaps())
    {
        return;
    }

    GPU().SetCullMode(RHI::CullMode::None);
    GPU().SetDepthTest(true);
    GPU().SetDepthWrite(true);

    shadowShader.Use();
    shadowShader.SetInt("uTexture", 0);

    const float degreesToRadians = 3.14159265f / 180.0f;

    for (const FrameLight& frameLight : frameLights)
    {
        if (frameLight.shadowSlot < 0)
        {
            continue;
        }

        const Vertex::GameObject& object = *frameLight.object;
        const Vertex::Light& light = object.GetLight();
        const Vertex::Vector3 position = object.GetWorldPosition();
        const float range = std::max(light.range, 0.1f);

        if (frameLight.shadowSlot < 4)
        {
            // Spot: uma camera em perspectiva olhando para onde ele aponta.
            const Vertex::Matrix4 world = object.GetWorldMatrix();
            const Vertex::Vector3 direction = Vertex::Vector3(world.m[8], world.m[9], world.m[10]).Normalized();
            const float fov = std::clamp(light.outerAngle * 2.0f + 8.0f, 10.0f, 170.0f) * degreesToRadians;

            const Vertex::Matrix4 matrix =
                Vertex::Matrix4::Perspective(fov, 1.0f, 0.05f, range) *
                Vertex::Matrix4::LookAt(position, position + direction, Vertex::Vector3(0.0f, 1.0f, 0.0f));

            const int slot = frameLight.shadowSlot;
            spotShadowMatrices[slot] = matrix;

            GPU().BindFramebuffer(spotShadowFramebuffers[slot]);
            GPU().SetViewport(0, 0, SpotShadowSize, SpotShadowSize);
            GPU().Clear(RHI::ClearDepth);

            shadowShader.SetInt("uLinearDepth", 0);
            shadowShader.SetMatrix4("uLightSpaceMatrix", matrix);
            DrawShadowCasters(scene, matrix);
        }
        else
        {
            // Lampada: 6 cameras de 90 graus, uma para cada face do cubo.
            static const Vertex::Vector3 directions[6] = {
                { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
            static const Vertex::Vector3 ups[6] = {
                { 0, -1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 }, { 0, -1, 0 }, { 0, -1, 0 } };

            const RHI::TextureHandle cube = pointShadowTextures[frameLight.shadowSlot - 4];
            const Vertex::Matrix4 projection = Vertex::Matrix4::Perspective(90.0f * degreesToRadians, 1.0f, 0.05f, range);

            GPU().BindFramebuffer(pointShadowFramebuffer);
            GPU().SetViewport(0, 0, PointShadowSize, PointShadowSize);

            shadowShader.SetInt("uLinearDepth", 1);
            shadowShader.SetVector3("uShadowLightPosition", position);
            shadowShader.SetFloat("uShadowLightRange", range);

            for (int face = 0; face < 6; ++face)
            {
                GPU().AttachDepth(pointShadowFramebuffer, TextureAttachment(cube, face));
                GPU().Clear(RHI::ClearDepth);

                const Vertex::Matrix4 view = Vertex::Matrix4::LookAt(position, position + directions[face], ups[face]);
                shadowShader.SetMatrix4("uLightSpaceMatrix", projection * view);
                DrawShadowCasters(scene, projection * view);
            }
        }
    }

    shadowShader.SetInt("uLinearDepth", 0);
    shadowShader.SetInt("uAlphaCutout", 0);

    GPU().SetCullMode(RHI::CullMode::Back);
    GPU().BindFramebuffer({});
}

// ================================================================
// Ceu
// ================================================================

void Renderer::RenderSky(const Vertex::Scene& scene)
{
    const Vertex::SkySettings& sky = scene.GetSky();

    if (sky.mode == Vertex::SkyMode::Color || !skyShader.IsValid())
    {
        return;
    }

    const bool useTexture = sky.mode == Vertex::SkyMode::Texture && sky.texture && sky.texture->IsValid();
    const bool physical = sky.mode == Vertex::SkyMode::Physical && atmosphereTexture && environmentReady;

    const Vertex::Camera& camera = scene.GetCamera();
    const Vertex::Matrix4 viewProjection = camera.GetProjectionMatrix() * camera.GetViewMatrix();

    // So onde nada foi desenhado (profundidade 1), sem escrever profundidade.
    GPU().SetDepthTest(true);
    GPU().SetDepthFunc(RHI::CompareFunc::LessEqual);
    GPU().SetDepthWrite(false);
    GPU().SetCullMode(RHI::CullMode::None);

    skyShader.Use();
    skyShader.SetMatrix4("uInverseViewProjection", viewProjection.Inverse());
    skyShader.SetInt("uPass", 0);
    skyShader.SetInt("uSkyMode", physical ? 3 : (useTexture ? 2 : 1));
    skyShader.SetVector3("uSkyTop", ToLinear(sky.topColor));
    skyShader.SetVector3("uSkyHorizon", ToLinear(sky.horizonColor));
    skyShader.SetVector3("uSkyGround", ToLinear(sky.groundColor));
    skyShader.SetFloat("uSkyIntensity", sky.intensity);
    skyShader.SetFloat("uSkyRotation", sky.rotation * 3.14159265f / 180.0f);
    skyShader.SetInt("uSkyTexture", static_cast<int>(SkyTextureUnit));

    const Vertex::DirectionalLight& sun = scene.GetDirectionalLight();
    skyShader.SetInt("uSunDisk", sky.sunDisk ? 1 : 0);
    skyShader.SetVector3("uSunDirection", sun.GetDirection());
    skyShader.SetVector3("uSunColor", sun.GetColor() * sun.GetIntensity());

    const Vertex::FogSettings& fog = scene.GetFog();
    skyShader.SetInt("uFogEnabled", fog.enabled ? 1 : 0);
    skyShader.SetInt("uFogAffectsSky", fog.affectsSky ? 1 : 0);
    skyShader.SetVector3("uFogColor", ToLinear(fog.color));

    if (physical)
    {
        SetPhysicalSkyUniforms(skyShader, scene);
        if (skySHReady) skyShader.SetVector3("uFogColor", skyHorizon);
        GPU().BindTexture(SkyTextureUnit, atmosphereTexture);
    }
    else if (useTexture)
    {
        sky.texture->Bind(SkyTextureUnit);
    }

    GPU().BindVertexInput(emptyVao);
    GPU().Draw(RHI::Primitive::Triangles, 0, 3);
    GPU().BindVertexInput({});

    GPU().SetDepthWrite(true);
    GPU().SetDepthFunc(RHI::CompareFunc::Less);
    GPU().SetCullMode(RHI::CullMode::Back);
    ++stats.drawCalls;
}

// ================================================================
// Particulas
// ================================================================

void Renderer::RenderParticles(const Vertex::Scene& scene)
{
    lastParticleCount = 0;

    if (!particleShader.IsValid())
    {
        return;
    }

    const Vertex::Camera& camera = scene.GetCamera();
    const Vertex::Vector3 eye = camera.GetPosition();
    const Vertex::Matrix4 view = camera.GetViewMatrix();

    // Eixos da camera no mundo (linhas da matriz de visao).
    const Vertex::Vector3 cameraRight(view.m[0], view.m[4], view.m[8]);
    const Vertex::Vector3 cameraUp(view.m[1], view.m[5], view.m[9]);

    struct Batch
    {
        const Vertex::GameObject* object;
        float distance;
    };

    std::vector<Batch> batches;

    for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
    {
        const Vertex::GameObject* object = scene.GetGameObject(i);

        if (object && object->HasParticles() && object->IsActiveInHierarchy() && object->GetParticles().GetCount() > 0)
        {
            batches.push_back({ object, (object->GetWorldPosition() - eye).LengthSquared() });
        }
    }

    if (batches.empty())
    {
        return;
    }

    // Os que cobrem (fumaca) de tras para frente; os que somam luz no fim.
    std::stable_sort(batches.begin(), batches.end(), [](const Batch& a, const Batch& b)
    {
        const bool aAdd = a.object->GetParticles().settings.blend == Vertex::ParticleBlend::Additive;
        const bool bAdd = b.object->GetParticles().settings.blend == Vertex::ParticleBlend::Additive;

        if (aAdd != bAdd)
        {
            return !aAdd;
        }

        return a.distance > b.distance;
    });

    if (!particleVao)
    {
        particleVbo = GPU().CreateBuffer(RHI::BufferType::Vertex, 0, nullptr, RHI::BufferUsage::Dynamic);

        const int stride = 9 * sizeof(float);
        const RHI::VertexAttribute attributes[] = {
            { 0, 3, RHI::AttributeType::Float, false, stride, 0 },
            { 1, 2, RHI::AttributeType::Float, false, stride, 3 * sizeof(float) },
            { 2, 4, RHI::AttributeType::Float, false, stride, 5 * sizeof(float) },
        };
        RHI::VertexInputDesc input;
        input.vertexBuffer = particleVbo;
        input.attributes = attributes;
        input.attributeCount = 3;
        particleVao = GPU().CreateVertexInput(input);
    }

    GPU().SetDepthTest(true);
    GPU().SetDepthWrite(false);
    GPU().SetCullMode(RHI::CullMode::None);
    GPU().SetBlend(RHI::BlendState::Alpha());

    particleShader.Use();
    particleShader.SetMatrix4("uViewProjection", camera.GetProjectionMatrix() * view);
    particleShader.SetVector3("uCameraPosition", eye);
    particleShader.SetInt("uTexture", 0);

    const Vertex::FogSettings& fog = scene.GetFog();
    particleShader.SetInt("uFogEnabled", fog.enabled ? 1 : 0);
    particleShader.SetVector3("uFogColor", ToLinear(fog.color));
    particleShader.SetFloat("uFogStart", fog.start);
    particleShader.SetFloat("uFogEnd", fog.end);

    GPU().BindVertexInput(particleVao);

    std::vector<size_t> order;

    for (const Batch& batch : batches)
    {
        const Vertex::ParticleEmitter& emitter = batch.object->GetParticles();
        const Vertex::ParticleSettings& s = emitter.settings;
        const std::vector<Vertex::Particle>& particles = emitter.GetParticles();
        const Vertex::Matrix4 world = batch.object->GetWorldMatrix();
        const bool additive = s.blend == Vertex::ParticleBlend::Additive;

        auto worldPosition = [&](const Vertex::Particle& p)
        {
            return s.worldSpace ? p.position : world.TransformPoint(p.position);
        };

        order.resize(particles.size());

        for (size_t i = 0; i < order.size(); ++i)
        {
            order[i] = i;
        }

        if (!additive)
        {
            std::sort(order.begin(), order.end(), [&](size_t a, size_t b)
            {
                return (worldPosition(particles[a]) - eye).LengthSquared() > (worldPosition(particles[b]) - eye).LengthSquared();
            });
        }

        particleVertices.clear();
        particleVertices.reserve(particles.size() * 6 * 9);

        for (size_t index : order)
        {
            const Vertex::Particle& p = particles[index];
            const float t = std::clamp(p.age / p.lifetime, 0.0f, 1.0f);
            const float size = std::max((s.startSize + (s.endSize - s.startSize) * t) * p.sizeScale, 0.0f);
            const Vertex::Vector3 color = (s.startColor + (s.endColor - s.startColor) * t) * s.brightness;
            const float alpha = std::clamp(s.startAlpha + (s.endAlpha - s.startAlpha) * t, 0.0f, 1.0f);

            if (size <= 0.0f || alpha <= 0.0f)
            {
                continue;
            }

            const Vertex::Vector3 center = worldPosition(p);
            Vertex::Vector3 right;
            Vertex::Vector3 up;

            Vertex::Vector3 velocity = s.worldSpace ? p.velocity : world.TransformDirection(p.velocity);
            const float speed = velocity.Length();

            if (s.stretch > 0.0f && speed > 0.01f)
            {
                // Esticada na direcao do movimento (chuva, faiscas).
                const Vertex::Vector3 toEye = (eye - center).Normalized();
                Vertex::Vector3 axis = velocity / speed;
                axis = (axis - toEye * axis.Dot(toEye));

                if (axis.LengthSquared() < 1e-6f)
                {
                    axis = cameraUp;
                }

                axis = axis.Normalized();
                up = axis * (size * 0.5f + speed * s.stretch * 0.5f);
                right = axis.Cross(toEye).Normalized() * (size * 0.5f);
            }
            else
            {
                const float angle = p.rotation * 3.14159265f / 180.0f;
                const float c = std::cos(angle);
                const float sn = std::sin(angle);
                right = (cameraRight * c + cameraUp * sn) * (size * 0.5f);
                up = (cameraUp * c - cameraRight * sn) * (size * 0.5f);
            }

            const Vertex::Vector3 corners[4] = {
                center - right - up, center + right - up, center + right + up, center - right + up };
            const float uvs[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
            const int triangle[6] = { 0, 1, 2, 2, 3, 0 };

            for (int k : triangle)
            {
                particleVertices.insert(particleVertices.end(), {
                    corners[k].x, corners[k].y, corners[k].z,
                    uvs[k][0], uvs[k][1],
                    color.x, color.y, color.z, alpha });
            }
        }

        if (particleVertices.empty())
        {
            continue;
        }

        const size_t bytes = particleVertices.size() * sizeof(float);

        if (bytes > particleCapacity)
        {
            particleCapacity = std::max(bytes, particleCapacity * 2);
            GPU().ReallocateBuffer(particleVbo, particleCapacity, nullptr, RHI::BufferUsage::Dynamic);
        }

        GPU().UpdateBuffer(particleVbo, 0, bytes, particleVertices.data());

        if (additive)
        {
            // Soma luz (fogo, faiscas); o alfa do destino acumula.
            RHI::BlendState add;
            add.enabled = true;
            add.srcColor = RHI::BlendFactor::SrcAlpha;
            add.dstColor = RHI::BlendFactor::One;
            add.srcAlpha = RHI::BlendFactor::One;
            add.dstAlpha = RHI::BlendFactor::OneMinusSrcAlpha;
            GPU().SetBlend(add);
        }
        else
        {
            GPU().SetBlend(RHI::BlendState::AlphaKeepDestination());
        }

        particleShader.SetInt("uAdditive", additive ? 1 : 0);

        const Texture* texture = s.texture && s.texture->IsValid() ? s.texture : &defaultParticleTexture;
        texture->Bind(0);

        const int vertexCount = static_cast<int>(particleVertices.size() / 9);
        GPU().Draw(RHI::Primitive::Triangles, 0, vertexCount);

        lastParticleCount += static_cast<size_t>(vertexCount / 6);
        ++stats.drawCalls;
    }

    GPU().BindVertexInput({});
    GPU().SetBlend(RHI::BlendState::Off());
    GPU().SetDepthWrite(true);
    GPU().SetCullMode(RHI::CullMode::Back);
}

// ================================================================
// Pos-processamento
// ================================================================

void Renderer::RenderPostProcess(const Vertex::Scene& scene, PostTargets& targets)
{
    const Vertex::PostProcessSettings& post = scene.GetPostProcess();

    GPU().SetDepthTest(false);
    GPU().SetCullMode(RHI::CullMode::None);
    GPU().SetBlend(RHI::BlendState::Off());
    GPU().BindVertexInput(emptyVao);

    // ---- Bloom: desce reduzindo, sobe somando ----
    const bool bloom = post.bloom && post.bloomIntensity > 0.0f && !targets.bloom.empty();

    if (bloom)
    {
        bloomDownShader.Use();
        bloomDownShader.SetInt("uSource", 0);
        bloomDownShader.SetFloat("uThreshold", std::max(post.bloomThreshold, 0.0f));

        for (size_t i = 0; i < targets.bloom.size(); ++i)
        {
            const PostTargets::Mip& mip = targets.bloom[i];
            const bool first = i == 0;
            const int sourceWidth = first ? targets.width : targets.bloom[i - 1].width;
            const int sourceHeight = first ? targets.height : targets.bloom[i - 1].height;

            GPU().BindFramebuffer(mip.framebuffer);
            GPU().SetViewport(0, 0, mip.width, mip.height);
            GPU().BindTexture(0, first ? targets.hdrColor : targets.bloom[i - 1].texture);
            bloomDownShader.SetInt("uFirstPass", first ? 1 : 0);
            bloomDownShader.SetVector2("uTexel", 1.0f / sourceWidth, 1.0f / sourceHeight);
            GPU().Draw(RHI::Primitive::Triangles, 0, 3);
        }

        bloomUpShader.Use();
        bloomUpShader.SetInt("uSource", 0);
        GPU().SetBlend(RHI::BlendState::Additive());

        for (size_t i = targets.bloom.size() - 1; i > 0; --i)
        {
            const PostTargets::Mip& source = targets.bloom[i];
            const PostTargets::Mip& target = targets.bloom[i - 1];

            GPU().BindFramebuffer(target.framebuffer);
            GPU().SetViewport(0, 0, target.width, target.height);
            GPU().BindTexture(0, source.texture);
            bloomUpShader.SetVector2("uTexel", 1.0f / source.width, 1.0f / source.height);
            GPU().Draw(RHI::Primitive::Triangles, 0, 3);
        }

        GPU().SetBlend(RHI::BlendState::Off());
    }

    // ---- SSAO (cantos e frestas) ----
    const bool ssao = post.ssao && post.ssaoIntensity > 0.0f;

    if (ssao)
    {
        RenderSSAO(scene, targets);
    }

    const bool useAO = ssao && targets.aoTexture.IsValid();

    // ---- Tonemap + cor (direto no destino, ou numa imagem para o FXAA) ----
    const RHI::FramebufferHandle finalFramebuffer = renderTarget ? renderTarget->GetFramebuffer() : RHI::FramebufferHandle{};
    const bool fxaa = post.antiAliasing && fxaaShader.IsValid();

    GPU().BindFramebuffer(fxaa ? targets.ldrFramebuffer : finalFramebuffer);
    GPU().SetViewport(0, 0, targets.width, targets.height);

    // A profundidade da cena vai junto para o destino (grade e gizmos do editor).
    GPU().SetDepthTest(true);
    GPU().SetDepthFunc(RHI::CompareFunc::Always);
    GPU().SetDepthWrite(true);

    postShader.Use();
    postShader.SetInt("uScene", 0);
    postShader.SetInt("uBloom", 1);
    postShader.SetInt("uDepth", 2);
    postShader.SetInt("uUseBloom", bloom ? 1 : 0);
    postShader.SetFloat("uBloomIntensity", post.bloomIntensity);
    postShader.SetFloat("uExposure", std::max(post.exposure, 0.0f));
    postShader.SetFloat("uContrast", post.contrast);
    postShader.SetFloat("uSaturation", post.saturation);
    postShader.SetVector3("uTint", post.tint);
    postShader.SetFloat("uVignette", std::clamp(post.vignette, 0.0f, 1.0f));
    postShader.SetInt("uAO", 3);
    postShader.SetInt("uUseAO", useAO ? 1 : 0);
    postShader.SetFloat("uAOIntensity", post.ssaoIntensity);
    postShader.SetVector2("uAOTexel", 1.0f / std::max(targets.aoWidth, 1), 1.0f / std::max(targets.aoHeight, 1));

    GPU().BindTexture(0, targets.hdrColor);
    GPU().BindTexture(1, bloom ? targets.bloom[0].texture : RHI::TextureHandle{});
    GPU().BindTexture(2, targets.hdrDepth);
    GPU().BindTexture(3, useAO ? targets.aoTexture : RHI::TextureHandle{});

    GPU().Draw(RHI::Primitive::Triangles, 0, 3);

    if (fxaa)
    {
        GPU().BindFramebuffer(finalFramebuffer);
        GPU().SetViewport(0, 0, targets.width, targets.height);

        fxaaShader.Use();
        fxaaShader.SetInt("uImage", 0);
        fxaaShader.SetInt("uDepth", 2);
        fxaaShader.SetVector2("uTexel", 1.0f / targets.width, 1.0f / targets.height);

        GPU().BindTexture(0, targets.ldrColor);

        GPU().Draw(RHI::Primitive::Triangles, 0, 3);
    }

    // Arruma o estado para quem desenha depois (linhas, ImGui).
    for (unsigned int unit = 4; unit-- > 0;)
    {
        GPU().UnbindTexture(unit);
    }

    GPU().BindVertexInput({});
    GPU().SetDepthFunc(RHI::CompareFunc::Less);
    GPU().SetCullMode(RHI::CullMode::Back);
    stats.drawCalls += fxaa ? 2 : 1;
}
