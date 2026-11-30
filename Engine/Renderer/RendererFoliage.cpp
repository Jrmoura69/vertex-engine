/*
    Renderer: terreno pintado (8 camadas), folhagem desenhada em lote
    (instancias) e agua. Separado do Renderer.cpp para ficar facil de achar.

    Unidades de textura (o resto esta no Renderer.cpp):
      3  pesos das camadas 5-8 (o terreno nao usa o mapa de metal)
      4  profundidade da cena para a agua (a agua nao usa brilho proprio)
      14 pesos das camadas 1-4
      15 cores das camadas (pilha de texturas 2D)
      16 relevo das camadas (pilha)
*/

#include "Renderer.h"

#include "Camera.h"

#include "RendererRHI.h"
#include "../Rendering/Model.h"
#include "../Scenes/FoliageMeshes.h"
#include "../Scenes/GameObject.h"
#include "../Scenes/Scene.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>

namespace
{
    constexpr unsigned int SplatUnit0 = 14;
    constexpr unsigned int SplatUnit1 = 3;
    constexpr unsigned int AlbedoArrayUnit = 15;
    constexpr unsigned int NormalArrayUnit = 16;
    constexpr unsigned int WaterDepthUnit = 4;
    constexpr int ArrayLayers = Vertex::Terrain::MaxLayers;
    constexpr float FoliageCellSize = 16.0f;

    struct FramebufferGuard
    {
        RHI::FramebufferBinding saved;

        FramebufferGuard() : saved(GPU().SaveFramebufferBinding()) {}
        ~FramebufferGuard() { GPU().RestoreFramebufferBinding(saved); }
    };

    Vertex::Vector3 Transform(const Vertex::Matrix4& m, const Vertex::Vector3& p)
    {
        return Vertex::Vector3(m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12],
                               m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13],
                               m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14]);
    }

    bool SameMatrix(const Vertex::Matrix4& a, const Vertex::Matrix4& b)
    {
        for (int i = 0; i < 16; ++i)
        {
            if (std::fabs(a.m[i] - b.m[i]) > 1e-5f) return false;
        }

        return true;
    }

    float WindFor(Vertex::Terrain::FoliageShape shape)
    {
        switch (shape)
        {
        case Vertex::Terrain::FoliageShape::Grass:  return 0.12f;
        case Vertex::Terrain::FoliageShape::Flower: return 0.10f;
        case Vertex::Terrain::FoliageShape::Bush:   return 0.05f;
        case Vertex::Terrain::FoliageShape::Pine:   return 0.15f;
        case Vertex::Terrain::FoliageShape::Tree:   return 0.18f;
        case Vertex::Terrain::FoliageShape::Rock:   return 0.0f;
        case Vertex::Terrain::FoliageShape::Model:  return 0.08f;
        }

        return 0.0f;
    }
}

// =====================================================================
// Terreno pintado
// =====================================================================

void Renderer::UpdateTerrainArrays(TerrainSplatGPU& gpu, const Vertex::Terrain& terrain)
{
    const int count = std::min(static_cast<int>(terrain.layers.size()), ArrayLayers);
    std::vector<const void*> signature;
    int biggest = 256;

    for (int i = 0; i < count; ++i)
    {
        const Vertex::Terrain::Layer& layer = terrain.layers[static_cast<size_t>(i)];
        const bool color = layer.textureRef && layer.textureRef->IsValid();
        const bool normal = layer.normalRef && layer.normalRef->IsValid();
        signature.push_back(color ? layer.textureRef : nullptr);
        signature.push_back(normal ? layer.normalRef : nullptr);
        if (color) biggest = std::max(biggest, layer.textureRef->GetWidth());
    }

    // Tamanho da pilha: potencia de 2 entre 256 e 1024.
    int size = 256;
    while (size < biggest && size < 1024) size *= 2;

    if (gpu.albedoArray && gpu.signature == signature && gpu.arraySize == size)
    {
        return;
    }

    gpu.signature = signature;

    auto create = [size](RHI::TextureHandle& texture, RHI::Format format, unsigned char r, unsigned char g, unsigned char b)
    {
        GPU().DestroyTexture(texture);

        // Todas as camadas comecam lisas (branco / relevo plano).
        std::vector<unsigned char> fill(static_cast<size_t>(size) * static_cast<size_t>(size) * ArrayLayers * 4);

        for (size_t i = 0; i < fill.size(); i += 4)
        {
            fill[i] = r; fill[i + 1] = g; fill[i + 2] = b; fill[i + 3] = 255;
        }

        RHI::TextureDesc desc;
        desc.type = RHI::TextureType::Texture2DArray;
        desc.format = format;
        desc.width = desc.height = size;
        desc.layers = ArrayLayers;
        desc.data = fill.data();
        desc.rowAlignment = 1;
        texture = GPU().CreateTexture(desc);

        RHI::SamplerState sampler;
        sampler.minFilter = RHI::Filter::LinearMipmapLinear;
        sampler.wrapU = sampler.wrapV = RHI::Wrap::Repeat;
        sampler.anisotropy = 8.0f;
        GPU().SetSampler(texture, sampler);
    };

    create(gpu.albedoArray, RHI::Format::SRGBA8, 255, 255, 255);
    create(gpu.normalArray, RHI::Format::RGBA8, 128, 128, 255);
    gpu.arraySize = size;

    if (!terrainBlitFramebuffers[0])
    {
        terrainBlitFramebuffers[0] = GPU().CreateFramebuffer();
        terrainBlitFramebuffers[1] = GPU().CreateFramebuffer();
    }

    {
        FramebufferGuard guard;

        // Copia (e redimensiona) cada textura para a sua camada na pilha.
        auto blit = [this, size](const Texture* source, RHI::TextureHandle array, int layer)
        {
            GPU().AttachColor(terrainBlitFramebuffers[0], 0, TextureAttachment(source->GetHandle()));
            GPU().AttachColor(terrainBlitFramebuffers[1], 0, TextureAttachment(array, layer));
            GPU().Blit(terrainBlitFramebuffers[0], terrainBlitFramebuffers[1], 0, 0, source->GetWidth(), source->GetHeight(), 0, 0, size, size,
                       RHI::BlitMask::Color, RHI::Filter::Linear);
        };

        for (int i = 0; i < count; ++i)
        {
            const Vertex::Terrain::Layer& layer = terrain.layers[static_cast<size_t>(i)];
            if (layer.textureRef && layer.textureRef->IsValid()) blit(layer.textureRef, gpu.albedoArray, i);
            if (layer.normalRef && layer.normalRef->IsValid()) blit(layer.normalRef, gpu.normalArray, i);
        }

        GPU().AttachColor(terrainBlitFramebuffers[0], 0, RHI::Attachment{});
        GPU().AttachColor(terrainBlitFramebuffers[1], 0, RHI::Attachment{});
    }

    for (RHI::TextureHandle array : { gpu.albedoArray, gpu.normalArray })
    {
        GPU().GenerateMipmaps(array);
    }
}

bool Renderer::BindTerrainLayers(const Shader& shader, const Vertex::GameObject& object)
{
    if (!object.HasTerrain() || object.GetTerrain().layers.empty())
    {
        shader.SetInt("uTerrainLayerCount", 0);
        return false;
    }

    const Vertex::Terrain& terrain = object.GetTerrain();
    const int count = std::min(static_cast<int>(terrain.layers.size()), Vertex::Terrain::MaxLayers);
    const size_t points = static_cast<size_t>(terrain.resolution * terrain.resolution);

    TerrainSplatGPU& gpu = terrainSplats[&object];
    gpu.lastUsed = frameCounter;

    // Mapas de pintura: 8 pesos por ponto viram duas imagens RGBA.
    if (terrain.splat.size() == points * Vertex::Terrain::MaxLayers &&
        (!gpu.texture || gpu.version != terrain.splatVersion || gpu.resolution != terrain.resolution))
    {
        const bool resize = !gpu.texture || gpu.resolution != terrain.resolution;

        splatScratch.resize(points * 4);

        for (int half = 0; half < 2; ++half)
        {
            for (size_t i = 0; i < points; ++i)
            {
                std::copy_n(&terrain.splat[i * Vertex::Terrain::MaxLayers + static_cast<size_t>(half * 4)], 4, &splatScratch[i * 4]);
            }

            RHI::TextureHandle& texture = half == 0 ? gpu.texture : gpu.texture2;

            if (resize)
            {
                GPU().DestroyTexture(texture);
                RHI::TextureDesc desc;
                desc.width = desc.height = terrain.resolution;
                desc.data = splatScratch.data();
                desc.rowAlignment = 1;
                texture = GPU().CreateTexture(desc);
                GPU().SetSampler(texture, RHI::SamplerState{});
            }
            else
            {
                RHI::TextureUpdate update;
                update.width = update.height = terrain.resolution;
                update.data = splatScratch.data();
                update.rowAlignment = 1;
                GPU().UpdateTexture(texture, update);
            }
        }

        gpu.version = terrain.splatVersion;
        gpu.resolution = terrain.resolution;
    }

    if (!gpu.texture)
    {
        shader.SetInt("uTerrainLayerCount", 0);
        return false;
    }

    if (terrainArraysSupported)
    {
        UpdateTerrainArrays(gpu, terrain);
        GPU().BindTexture(AlbedoArrayUnit, gpu.albedoArray);
        GPU().BindTexture(NormalArrayUnit, gpu.normalArray);
    }

    GPU().BindTexture(SplatUnit0, gpu.texture);
    GPU().BindTexture(SplatUnit1, gpu.texture2);

    shader.SetFloat("uTerrainSplatRes", static_cast<float>(terrain.resolution));
    shader.SetInt("uTerrainLayerCount", count);
    shader.SetFloat("uTerrainHeightBlend", std::clamp(terrain.heightBlend, 0.0f, 1.0f));
    shader.SetInt("uTerrainAntiTiling", terrain.antiTiling ? 1 : 0);

    for (int i = 0; i < Vertex::Terrain::MaxLayers; ++i)
    {
        const std::string index = "[" + std::to_string(i) + "]";
        const Vertex::Terrain::Layer* layer = i < count ? &terrain.layers[static_cast<size_t>(i)] : nullptr;
        const bool hasTexture = terrainArraysSupported && layer && layer->textureRef && layer->textureRef->IsValid();
        const bool hasNormal = terrainArraysSupported && layer && layer->normalRef && layer->normalRef->IsValid();

        shader.SetInt(("uTerrainHasTexture" + index).c_str(), hasTexture ? 1 : 0);
        shader.SetInt(("uTerrainHasNormal" + index).c_str(), hasNormal ? 1 : 0);
        shader.SetFloat(("uTerrainNormalStrength" + index).c_str(), layer ? layer->normalStrength : 1.0f);
        shader.SetVector3(("uTerrainTint" + index).c_str(), layer ? layer->tint : Vertex::Vector3(1.0f, 1.0f, 1.0f));
        shader.SetFloat(("uTerrainRepeat" + index).c_str(), layer ? terrain.size / std::max(layer->tiling, 0.1f) : 1.0f);
    }

    return true;
}

void Renderer::ReleaseUnusedTerrainSplats(bool all)
{
    for (auto it = terrainSplats.begin(); it != terrainSplats.end();)
    {
        // Terreno que nao aparece ha ~10 s (ou foi apagado): libera.
        if (all || frameCounter > it->second.lastUsed + 600)
        {
            TerrainSplatGPU& gpu = it->second;
            GPU().DestroyTexture(gpu.texture);
            GPU().DestroyTexture(gpu.texture2);
            GPU().DestroyTexture(gpu.albedoArray);
            GPU().DestroyTexture(gpu.normalArray);
            it = terrainSplats.erase(it);
        }
        else
        {
            ++it;
        }
    }

    ReleaseFoliage(all);

    if (all)
    {
        GPU().DestroyFramebuffer(terrainBlitFramebuffers[0]);
        GPU().DestroyFramebuffer(terrainBlitFramebuffers[1]);

        GPU().DestroyFramebuffer(waterDepthFramebuffer);
        GPU().DestroyTexture(waterDepthTexture);
        waterDepthWidth = waterDepthHeight = 0;
    }
}

// =====================================================================
// Folhagem
// =====================================================================

const Vertex::GPUMesh* Renderer::GetBuiltinFoliage(int shape, float& height)
{
    shape = std::clamp(shape, 0, 6);

    if (!builtinFoliage[shape].IsValid())
    {
        float built = 1.0f;
        const Vertex::Mesh mesh = Vertex::BuildFoliageMesh(static_cast<Vertex::Terrain::FoliageShape>(shape), built);
        UploadMesh(mesh, builtinFoliage[shape]);
        builtinFoliageHeight[shape] = built;
    }

    height = builtinFoliageHeight[shape];
    return builtinFoliage[shape].IsValid() ? &builtinFoliage[shape] : nullptr;
}

std::vector<Vertex::GPUMesh>* Renderer::GetFoliageModel(const Vertex::Model* model)
{
    if (!model)
    {
        return nullptr;
    }

    auto found = foliageModels.find(model);

    if (found == foliageModels.end())
    {
        std::vector<Vertex::GPUMesh>& meshes = foliageModels[model];
        meshes.resize(model->parts.size());

        for (size_t i = 0; i < model->parts.size(); ++i)
        {
            UploadMesh(model->parts[i].mesh, meshes[i]);
        }

        return &meshes;
    }

    return &found->second;
}

void Renderer::UpdateFoliage(TerrainFoliageGPU& gpu, const Vertex::GameObject& object)
{
    const Vertex::Terrain& terrain = object.GetTerrain();
    const Vertex::Matrix4 world = object.GetWorldMatrix();

    if (gpu.version == terrain.foliageVersion && gpu.types.size() == terrain.foliageTypes.size() && SameMatrix(gpu.world, world))
    {
        return;
    }

    gpu.version = terrain.foliageVersion;
    gpu.world = world;

    for (FoliageTypeGPU& type : gpu.types)
    {
        GPU().DestroyBuffer(type.instanceBuffer);
    }

    gpu.types.assign(terrain.foliageTypes.size(), FoliageTypeGPU());

    const float half = terrain.size * 0.5f;
    const int cellsPerSide = std::max(1, static_cast<int>(std::ceil(terrain.size / FoliageCellSize)));
    const float worldScale = std::max(std::fabs(object.GetWorldScale().x), std::fabs(object.GetWorldScale().z));

    // Separa por tipo e por pedaco do terreno (para nao desenhar o que esta longe).
    std::vector<std::vector<std::vector<const Vertex::Terrain::FoliageInstance*>>> buckets(
        terrain.foliageTypes.size(), std::vector<std::vector<const Vertex::Terrain::FoliageInstance*>>(static_cast<size_t>(cellsPerSide * cellsPerSide)));

    for (const Vertex::Terrain::FoliageInstance& instance : terrain.foliage)
    {
        if (instance.type >= terrain.foliageTypes.size()) continue;
        const int cx = std::clamp(static_cast<int>((instance.x + half) / FoliageCellSize), 0, cellsPerSide - 1);
        const int cz = std::clamp(static_cast<int>((instance.z + half) / FoliageCellSize), 0, cellsPerSide - 1);
        buckets[instance.type][static_cast<size_t>(cz * cellsPerSide + cx)].push_back(&instance);
    }

    std::vector<float> data;

    for (size_t t = 0; t < terrain.foliageTypes.size(); ++t)
    {
        const Vertex::Terrain::FoliageType& type = terrain.foliageTypes[t];
        FoliageTypeGPU& out = gpu.types[t];
        data.clear();
        float meshHeight = 1.0f;

        if (type.shape == Vertex::Terrain::FoliageShape::Model && type.modelRef)
        {
            meshHeight = std::max(type.modelRef->boundsMax.y, 0.5f);
        }
        else
        {
            GetBuiltinFoliage(static_cast<int>(type.shape), meshHeight);
        }

        unsigned int written = 0;

        for (int cell = 0; cell < cellsPerSide * cellsPerSide; ++cell)
        {
            const auto& list = buckets[t][static_cast<size_t>(cell)];

            if (list.empty())
            {
                continue;
            }

            FoliageCell info;
            info.first = written;
            info.count = static_cast<unsigned int>(list.size());
            const int cx = cell % cellsPerSide;
            const int cz = cell / cellsPerSide;
            const float centerX = -half + (cx + 0.5f) * FoliageCellSize;
            const float centerZ = -half + (cz + 0.5f) * FoliageCellSize;
            info.center = Transform(world, Vertex::Vector3(centerX, terrain.HeightAt(centerX, centerZ), centerZ));
            info.radius = (FoliageCellSize * 0.75f + terrain.maxHeight + meshHeight * type.maxScale) * worldScale;
            out.cells.push_back(info);

            for (const Vertex::Terrain::FoliageInstance* instance : list)
            {
                // Base do objeto: em pe ou deitado junto com o chao.
                Vertex::Vector3 up(0.0f, 1.0f, 0.0f);

                if (type.alignToSlope)
                {
                    up = (terrain.NormalAt(instance->x, instance->z) * 0.75f + Vertex::Vector3(0.0f, 0.25f, 0.0f)).Normalized();
                }

                const Vertex::Vector3 right = up.Cross(Vertex::Vector3(0.0f, 0.0f, 1.0f)).Normalized();
                const Vertex::Vector3 forward = right.Cross(up);
                const float c = std::cos(instance->rotation);
                const float s = std::sin(instance->rotation);
                const Vertex::Vector3 x = (right * c - forward * s) * instance->scale;
                const Vertex::Vector3 z = (right * s + forward * c) * instance->scale;
                const Vertex::Vector3 y = up * instance->scale;
                // Afunda um pouco para nao "flutuar" em encostas.
                const float sink = type.shape == Vertex::Terrain::FoliageShape::Rock ? 0.15f : 0.05f;
                const Vertex::Vector3 base(instance->x, terrain.HeightAt(instance->x, instance->z) - sink * instance->scale, instance->z);

                Vertex::Matrix4 local = Vertex::Matrix4::Identity();
                local.m[0] = x.x; local.m[1] = x.y; local.m[2] = x.z;
                local.m[4] = y.x; local.m[5] = y.y; local.m[6] = y.z;
                local.m[8] = z.x; local.m[9] = z.y; local.m[10] = z.z;
                local.m[12] = base.x; local.m[13] = base.y; local.m[14] = base.z;

                Vertex::Matrix4 m = world * local;
                // Numero sorteado (cor e vento) vai no canto que sempre vale 0.
                unsigned int bx = 0, bz = 0;
                std::memcpy(&bx, &instance->x, 4);
                std::memcpy(&bz, &instance->z, 4);
                unsigned int hash = (bx * 73856093u) ^ (bz * 19349663u);
                hash ^= hash >> 13; hash *= 0x5bd1e995u; hash ^= hash >> 15;
                m.m[3] = static_cast<float>(hash >> 8 & 0xFFFF) / 65535.0f;
                data.insert(data.end(), m.m, m.m + 16);
                ++written;
            }
        }

        out.instances = written;

        if (written > 0)
        {
            out.instanceBuffer = GPU().CreateBuffer(RHI::BufferType::Vertex, data.size() * sizeof(float), data.data(), RHI::BufferUsage::Static);
        }
    }
}

void Renderer::DrawFoliageInstances(const Vertex::GPUMesh& mesh, const FoliageTypeGPU& type, const Vertex::Vector3& eye,
                                    const Vertex::Vector3& forward, float minDistance, float maxDistance, bool shadowPass, bool impostor,
                                    const Vertex::Frustum* frustum)
{
    if (!mesh.IsValid() || !type.instanceBuffer || maxDistance <= minDistance)
    {
        return;
    }

    // Matriz de cada planta: 4 colunas (locais 6 a 9), uma por instancia.
    RHI::VertexAttribute columns[4];

    for (unsigned int column = 0; column < 4; ++column)
    {
        columns[column].location = 6 + column;
        columns[column].components = 4;
        columns[column].stride = 16 * sizeof(float);
        columns[column].offset = column * 4 * sizeof(float);
        columns[column].perInstance = true;
    }

    // Pedacos vizinhos visiveis viram um desenho so (as plantas estao em
    // sequencia no buffer): bem menos chamadas de desenho.
    unsigned int runFirst = 0;
    unsigned int runCount = 0;

    auto flush = [&]()
    {
        if (runCount == 0) return;
        const size_t offset = static_cast<size_t>(runFirst) * 16 * sizeof(float);

        GPU().SetInstanceAttributes(mesh.GetInput(), type.instanceBuffer, columns, 4, offset);
        GPU().DrawIndexedInstanced(RHI::Primitive::Triangles, static_cast<int>(mesh.GetIndexCount()), RHI::IndexType::UInt32,
                                   static_cast<int>(runCount));
        ++stats.drawCalls;

        if (!shadowPass)
        {
            (impostor ? lastImpostorInstances : lastFoliageInstances) += runCount;
        }

        runCount = 0;
    };

    for (const FoliageCell& cell : type.cells)
    {
        const Vertex::Vector3 toCell = cell.center - eye;
        const float distance = toCell.Length();
        bool visible = distance - cell.radius <= maxDistance && distance + cell.radius >= minDistance;

        // Atras da camera (a sombra precisa de tudo que esta por perto).
        if (visible && !shadowPass && distance > cell.radius && toCell.Dot(forward) < -cell.radius)
        {
            visible = false;
        }

        // Fora da camera (ou do alcance da luz, na sombra). A esfera da celula ja
        // conta a altura do terreno e das plantas; +1 m para o vento.
        if (visible && frustum && !frustum->IntersectsSphere(cell.center, cell.radius + 1.0f))
        {
            visible = false;
        }

        if (!visible)
        {
            flush();
            continue;
        }

        if (runCount > 0 && runFirst + runCount == cell.first)
        {
            runCount += cell.count;
        }
        else
        {
            flush();
            runFirst = cell.first;
            runCount = cell.count;
        }
    }

    flush();

    GPU().BindVertexInput({});
}

void Renderer::DrawFoliage(const Vertex::Scene& scene, const Shader& shader, bool shadowPass, const Vertex::Frustum* frustum)
{
    const Vertex::Camera& camera = scene.GetCamera();
    const Vertex::Vector3 eye = camera.GetPosition();
    const Vertex::Matrix4 view = camera.GetViewMatrix();
    const Vertex::Vector3 forward(-view.m[2], -view.m[6], -view.m[10]);
    bool any = false;

    for (size_t i = 0; i < scene.GetGameObjectCount(); ++i)
    {
        const Vertex::GameObject* object = scene.GetGameObject(i);

        if (!object || !object->IsActiveInHierarchy() || !object->HasTerrain() || object->GetTerrain().foliage.empty())
        {
            continue;
        }

        TerrainFoliageGPU& gpu = terrainFoliage[object];
        gpu.lastUsed = frameCounter;
        UpdateFoliage(gpu, *object);

        const Vertex::Terrain& terrain = object->GetTerrain();

        if (!any)
        {
            any = true;
            GPU().SetCullMode(RHI::CullMode::None);   // folhas e laminas finas: os dois lados
            shader.SetInt("uInstanced", 1);
            shader.SetInt("uSkinned", 0);
            shader.SetFloat("uTime", frameTime);
            shader.SetVector3("uCameraPosition", eye);

            if (!shadowPass)
            {
                shader.SetMatrix4("uModel", Vertex::Matrix4::Identity());
                shader.SetMatrix4("uNormalMatrix", Vertex::Matrix4::Identity());
                shader.SetInt("uTerrainLayerCount", 0);
                shader.SetInt("uUseNormalMap", 0);
                shader.SetInt("uUseMetalRoughMap", 0);
                shader.SetInt("uUseEmissionMap", 0);
                shader.SetVector3("uEmission", Vertex::Vector3(0.0f, 0.0f, 0.0f));
                shader.SetFloat("uOpacity", 1.0f);
                shader.SetInt("uDoubleSided", 0);
                shader.SetVector2("uUVScale", 1.0f, 1.0f);
                shader.SetFloat("uMetallic", 0.0f);
            }
        }

        for (size_t t = 0; t < terrain.foliageTypes.size() && t < gpu.types.size(); ++t)
        {
            const Vertex::Terrain::FoliageType& type = terrain.foliageTypes[t];
            const FoliageTypeGPU& batch = gpu.types[t];

            if (batch.instances == 0 || (shadowPass && !type.castShadows))
            {
                continue;
            }

            const float distance = std::max(type.drawDistance, 5.0f);
            shader.SetVector2("uFoliageFade", distance * 0.8f, distance);
            shader.SetFloat("uWindStrength", type.wind ? WindFor(type.shape) : 0.0f);

            // LOD: longe da camera a planta vira impostor (a malha some ali).
            const bool wantsImpostor = type.impostorDistance > 0.0f && type.impostorDistance < distance &&
                                       type.shape != Vertex::Terrain::FoliageShape::Grass && type.shape != Vertex::Terrain::FoliageShape::Flower;
            const ImpostorGPU* impostor = wantsImpostor ? GetImpostor(type) : nullptr;
            if (wantsImpostor) shader.Use();   // a foto do impostor (1a vez) usa outro shader
            const float impostorStart = impostor ? type.impostorDistance : 0.0f;
            const float meshDistance = impostor ? std::min(distance, impostorStart / 0.85f) : distance;
            shader.SetVector2("uImpostorRange", impostorStart, 0.0f);

            auto drawImpostor = [&]()
            {
                if (!impostor) return;
                shader.SetInt("uImpostor", 1);
                shader.SetFloat("uImpostorFrames", static_cast<float>(ImpostorFrames));
                shader.SetVector3("uImpostorSize", impostor->size);
                GPU().BindTexture(0, impostor->color);
                GPU().BindTexture(18, impostor->normal);
                shader.SetInt("uUseTexture", 1);
                shader.SetFloat("uAlphaCutoff", 0.5f);
                shader.SetFloat("uOpacity", 1.0f);
                shader.SetVector2("uUVScale", 1.0f, 1.0f);

                if (shadowPass)
                {
                    shader.SetInt("uAlphaCutout", 1);
                }
                else
                {
                    shader.SetVector3("uBaseColor", Vertex::Vector3(1.0f, 1.0f, 1.0f));
                    shader.SetVector3("uFoliageTint", type.tint);
                    shader.SetFloat("uRoughness", 0.9f);
                    shader.SetInt("uAlphaMode", 1);
                    shader.SetInt("uUseNormalMap", 0);
                }

                DrawFoliageInstances(impostorQuad, batch, eye, forward, impostorStart / 1.15f, distance, shadowPass, true, frustum);
                shader.SetInt("uImpostor", 0);
                if (shadowPass) shader.SetInt("uAlphaCutout", 0);
                else shader.SetInt("uAlphaMode", 0);
                GPU().UnbindTexture(18);
            };

            if (type.shape == Vertex::Terrain::FoliageShape::Model && type.modelRef)
            {
                std::vector<Vertex::GPUMesh>* meshes = GetFoliageModel(type.modelRef);
                const float height = std::max(type.modelRef->boundsMax.y, 0.5f);
                shader.SetFloat("uFoliageHeight", height);

                for (size_t p = 0; meshes && p < meshes->size() && p < type.modelRef->parts.size(); ++p)
                {
                    const Vertex::ModelPart& part = type.modelRef->parts[p];
                    const Texture* texture = p < type.partTextures.size() ? type.partTextures[p] : nullptr;
                    const bool hasTexture = texture && texture->IsValid();
                    const bool cutout = part.alphaMode != Vertex::AlphaMode::Opaque;

                    if (hasTexture) texture->Bind(0);

                    if (shadowPass)
                    {
                        shader.SetInt("uAlphaCutout", cutout && hasTexture ? 1 : 0);
                        shader.SetFloat("uAlphaCutoff", part.alphaCutoff);
                        shader.SetFloat("uOpacity", 1.0f);
                        shader.SetInt("uUseTexture", hasTexture ? 1 : 0);
                        shader.SetVector2("uUVScale", 1.0f, 1.0f);
                    }
                    else
                    {
                        shader.SetInt("uUseTexture", hasTexture ? 1 : 0);
                        shader.SetVector3("uBaseColor", part.baseColor);
                        shader.SetVector3("uFoliageTint", type.tint);
                        shader.SetFloat("uRoughness", part.roughness);
                        shader.SetInt("uAlphaMode", cutout ? 1 : 0);
                        shader.SetFloat("uAlphaCutoff", part.alphaCutoff);
                    }

                    DrawFoliageInstances((*meshes)[p], batch, eye, forward, 0.0f, meshDistance, shadowPass, false, frustum);
                }

                drawImpostor();
                shader.SetVector2("uImpostorRange", 0.0f, 0.0f);
                continue;
            }

            float height = 1.0f;
            const Vertex::GPUMesh* mesh = GetBuiltinFoliage(static_cast<int>(type.shape), height);

            if (!mesh)
            {
                continue;
            }

            shader.SetFloat("uFoliageHeight", height);

            if (shadowPass)
            {
                shader.SetInt("uAlphaCutout", 0);
            }
            else
            {
                shader.SetInt("uUseTexture", 0);
                shader.SetVector3("uBaseColor", Vertex::Vector3(1.0f, 1.0f, 1.0f));
                shader.SetVector3("uFoliageTint", type.tint);
                shader.SetFloat("uRoughness", type.shape == Vertex::Terrain::FoliageShape::Rock ? 0.8f : 0.9f);
                shader.SetInt("uAlphaMode", 0);
            }

            DrawFoliageInstances(*mesh, batch, eye, forward, 0.0f, meshDistance, shadowPass, false, frustum);
            drawImpostor();
            shader.SetVector2("uImpostorRange", 0.0f, 0.0f);
        }
    }

    if (any)
    {
        shader.SetInt("uImpostor", 0);
        shader.SetVector2("uImpostorRange", 0.0f, 0.0f);
        shader.SetInt("uInstanced", 0);
        shader.SetFloat("uWindStrength", 0.0f);
        GPU().SetCullMode(RHI::CullMode::Back);
    }
}

void Renderer::ReleaseFoliage(bool all)
{
    for (auto it = terrainFoliage.begin(); it != terrainFoliage.end();)
    {
        if (all || frameCounter > it->second.lastUsed + 600)
        {
            for (FoliageTypeGPU& type : it->second.types)
            {
                GPU().DestroyBuffer(type.instanceBuffer);
            }

            it = terrainFoliage.erase(it);
        }
        else
        {
            ++it;
        }
    }

    if (all)
    {
        for (Vertex::GPUMesh& mesh : builtinFoliage)
        {
            DestroyGPUMesh(mesh);
        }

        for (auto& entry : foliageModels)
        {
            for (Vertex::GPUMesh& mesh : entry.second)
            {
                DestroyGPUMesh(mesh);
            }
        }

        foliageModels.clear();
    }
}

// =====================================================================
// Agua
// =====================================================================

void Renderer::CopyWaterDepth(int width, int height)
{
    waterDepthReady = false;

    const RHI::FramebufferHandle source = GPU().GetBoundFramebuffer();

    if (width <= 0 || height <= 0)
    {
        return;
    }

    if (!waterDepthTexture || waterDepthWidth != width || waterDepthHeight != height)
    {
        GPU().DestroyTexture(waterDepthTexture);

        RHI::TextureDesc desc;
        desc.format = RHI::Format::Depth24;
        desc.width = width;
        desc.height = height;
        waterDepthTexture = GPU().CreateTexture(desc);

        RHI::SamplerState sampler;
        sampler.minFilter = sampler.magFilter = RHI::Filter::Nearest;
        sampler.disableCompare = true;
        GPU().SetSampler(waterDepthTexture, sampler);

        if (!waterDepthFramebuffer) waterDepthFramebuffer = GPU().CreateFramebuffer();
        GPU().AttachDepth(waterDepthFramebuffer, TextureAttachment(waterDepthTexture));
        GPU().SetColorTargets(waterDepthFramebuffer, 0);
        const bool complete = GPU().IsFramebufferComplete(waterDepthFramebuffer);
        GPU().BindFramebuffer(source);

        if (!complete)
        {
            std::cerr << "Renderer: agua sem profundidade (framebuffer incompleto).\n";
            return;
        }

        waterDepthWidth = width;
        waterDepthHeight = height;
    }

    // Profundidade dos solidos: a agua sabe quanto "fundo" tem embaixo.
    GPU().Blit(source, waterDepthFramebuffer, 0, 0, width, height, 0, 0, width, height, RHI::BlitMask::Depth, RHI::Filter::Nearest);
    GPU().BindFramebuffer(source);
    waterDepthReady = true;
}

bool Renderer::BindWater(const Shader& shader, const Vertex::GameObject& object)
{
    if (!object.HasWater())
    {
        return false;
    }

    const Vertex::Water& water = object.GetWater();

    if (waterDepthReady)
    {
        GPU().BindTexture(WaterDepthUnit, waterDepthTexture);
    }

    shader.SetInt("uWater", 1);
    shader.SetInt("uWaterHasDepth", waterDepthReady ? 1 : 0);
    shader.SetVector3("uWaterShallow", water.shallowColor);
    shader.SetVector3("uWaterDeep", water.deepColor);
    shader.SetFloat("uWaterClarity", std::max(water.clarity, 0.05f));
    shader.SetFloat("uWaveHeight", water.waveHeight);
    shader.SetFloat("uWaveScale", std::max(water.waveScale, 0.1f));
    shader.SetFloat("uWaveSpeed", water.waveSpeed);
    shader.SetFloat("uWaterReflection", std::clamp(water.reflection, 0.0f, 1.0f));
    shader.SetFloat("uWaterFoam", std::clamp(water.foam, 0.0f, 1.0f));
    shader.SetFloat("uTime", frameTime);
    shader.SetVector2("uScreenSize", static_cast<float>(std::max(frameWidth, 1)), static_cast<float>(std::max(frameHeight, 1)));
    shader.SetInt("uUseTexture", 0);
    shader.SetInt("uUseNormalMap", 0);
    shader.SetInt("uUseMetalRoughMap", 0);
    shader.SetInt("uUseEmissionMap", 0);
    shader.SetInt("uTerrainLayerCount", 0);
    return true;
}
