#include "AssetCache.h"

#include "../Rendering/ObjLoader.h"
#include "../Rendering/GltfLoader.h"
#include "../Scenes/Scene.h"

#include <SDL3/SDL.h>

#include <cctype>
#include <iostream>

namespace Vertex
{
    ::Texture* AssetCache::LoadTexture(const std::string& path)
    {
        return LoadTexture(path, true);
    }

    ::Texture* AssetCache::LoadTexture(const std::string& path, bool srgb)
    {
        // A mesma imagem pode ser usada como cor (sRGB) e como dados (linear).
        const std::string key = srgb ? path : path + "|linear";
        auto it = textures.find(key);

        if (it != textures.end())
        {
            return it->second.get();
        }

        // "modelo.glb#image0" = textura guardada dentro do arquivo do modelo
        // (assim aparece no arquivo de cena). Os bytes vem do modelo.
        const size_t hash = path.find('#');

        if (hash != std::string::npos)
        {
            if (const Model* model = LoadModel(path.substr(0, hash)))
            {
                auto image = model->embeddedImages.find(path);

                if (image != model->embeddedImages.end() && image->second)
                {
                    return LoadTextureFromMemory(key, image->second->data(), image->second->size(), srgb);
                }

                for (const ModelPart& part : model->parts)
                {
                    if (part.texturePath == path && part.textureData)
                    {
                        return LoadTextureFromMemory(key, part.textureData->data(), part.textureData->size(), srgb);
                    }
                }
            }

            std::cerr << "Aviso: textura embutida nao encontrada: " << path << "\n";
            return nullptr;
        }

        auto texture = std::make_unique<::Texture>();

        // Ja lida pela tela de carregamento? So falta enviar para a GPU.
        auto pending = pendingImages.find(path);

        if (pending != pendingImages.end())
        {
            SDL_Surface* surface = pending->second;
            pendingImages.erase(pending);

            if (!texture->LoadFromDecodedSurface(surface, path.c_str(), srgb))
            {
                return nullptr;
            }
        }
        else if (!texture->LoadFromFile(path.c_str(), srgb))
        {
            return nullptr;
        }

        std::cout << "Textura carregada: " << path << " ("
                  << texture->GetWidth() << "x" << texture->GetHeight() << ")\n";

        ::Texture* result = texture.get();
        textures.emplace(key, std::move(texture));

        return result;
    }

    ::Texture* AssetCache::LoadTextureFromMemory(
        const std::string& name,
        const unsigned char* data,
        size_t size,
        bool srgb
    )
    {
        auto it = textures.find(name);

        if (it != textures.end())
        {
            return it->second.get();
        }

        auto texture = std::make_unique<::Texture>();

        if (!texture->LoadFromMemory(data, size, srgb, name.c_str()))
        {
            return nullptr;
        }

        ::Texture* result = texture.get();
        textures.emplace(name, std::move(texture));

        return result;
    }

    const Model* AssetCache::LoadModel(const std::string& path)
    {
        auto it = models.find(path);

        if (it != models.end())
        {
            return it->second.get();
        }

        auto model = std::make_unique<Model>();

        // Escolhe o leitor pela extensao do arquivo.
        std::string extension;
        const size_t dot = path.find_last_of('.');

        if (dot != std::string::npos)
        {
            extension = path.substr(dot);

            for (char& c : extension)
            {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
        }

        const bool loaded = (extension == ".gltf" || extension == ".glb")
            ? GltfLoader::Load(path, *model)
            : ObjLoader::Load(path, *model);

        if (!loaded)
        {
            return nullptr;
        }

        std::cout << "Modelo carregado: " << path << " ("
                  << model->GetTriangleCount() << " triangulos, "
                  << model->parts.size() << " material(is))\n";

        const Model* result = model.get();
        models.emplace(path, std::move(model));

        return result;
    }

    GameObject* AssetCache::SpawnModel(Scene& scene, const std::string& path, const char* name)
    {
        const Model* model = LoadModel(path);

        if (!model)
        {
            return nullptr;
        }

        const std::string baseName = name ? name : "Model";

        auto applyPart = [this, &path, model](GameObject& object, const ModelPart& part)
        {
            // Guarda de onde a malha veio: e o que vai para o arquivo de cena.
            const int index = static_cast<int>(&part - model->parts.data());
            object.SetMesh(part.mesh, MeshSource::FromModel(path, part.name, index));

            Material& material = object.GetMaterial();
            material.SetBaseColor(part.baseColor);
            material.SetMetallic(part.metallic);
            material.SetRoughness(part.roughness);

            if (!part.texturePath.empty())
            {
                // Textura embutida no arquivo do modelo (.glb) ou num arquivo ao lado.
                ::Texture* texture = part.textureData
                    ? LoadTextureFromMemory(part.texturePath, part.textureData->data(), part.textureData->size())
                    : LoadTexture(part.texturePath);

                if (texture)
                {
                    material.SetTexture(texture);
                }
                else
                {
                    std::cerr << "Aviso: textura do modelo nao encontrada: "
                              << part.texturePath << "\n";
                }
            }

            // Relevo, metal/aspereza, brilho proprio e transparencia.
            MaterialSurface& surface = material.GetSurface();

            auto map = [this](MaterialMap& target, const std::string& path, bool srgb)
            {
                if (!path.empty())
                {
                    target.source = path;
                    target.texture = LoadTexture(path, srgb);
                }
            };

            map(surface.normalMap, part.normalTexturePath, false);
            map(surface.metalRoughMap, part.metalRoughTexturePath, false);
            map(surface.emissionMap, part.emissiveTexturePath, true);

            surface.normalStrength = part.normalScale;
            surface.emissionColor = part.emissive;
            surface.emissionStrength = part.emissiveStrength;
            surface.alphaMode = part.alphaMode;
            surface.opacity = part.alpha;
            surface.alphaCutoff = part.alphaCutoff;
            surface.doubleSided = part.doubleSided;

            // glTF: com textura de metal/aspereza os fatores multiplicam a
            // textura (o padrao do arquivo e 1 = "usa o que a textura diz").
        };

        GameObject& root = scene.CreateGameObject(baseName.c_str());

        // Modelo com esqueleto: o animador fica no objeto principal.
        if (model->animation)
        {
            root.SetAnimator(model->animation, path);
        }

        if (model->parts.size() == 1)
        {
            applyPart(root, model->parts[0]);
            return &root;
        }

        // Varios materiais: o objeto principal fica vazio e cada parte
        // vira um filho que o acompanha.
        for (const ModelPart& part : model->parts)
        {
            const std::string childName = baseName + "/" + part.name;

            GameObject& child = scene.CreateGameObject(childName.c_str());
            child.SetParent(&root);

            applyPart(child, part);
        }

        return &root;
    }

    void AssetCache::Clear()
    {
        textures.clear();
        models.clear();

        for (auto& entry : pendingImages)
        {
            SDL_DestroySurface(entry.second);
        }

        pendingImages.clear();
    }

    AssetCache::~AssetCache()
    {
        for (auto& entry : pendingImages)
        {
            SDL_DestroySurface(entry.second);
        }
    }

    bool AssetCache::IsModelFile(const std::string& path)
    {
        const std::string e = Extension(path);
        return e == ".obj" || e == ".gltf" || e == ".glb";
    }

    bool AssetCache::IsTextureFile(const std::string& path)
    {
        const std::string e = Extension(path);
        return e == ".png" || e == ".jpg" || e == ".jpeg" || e == ".bmp" || e == ".tga" || e == ".qoi" || e == ".gif";
    }

    std::string AssetCache::Extension(const std::string& path)
    {
        const size_t dot = path.find_last_of('.');
        const size_t slash = path.find_last_of("/\\");

        if (dot == std::string::npos || (slash != std::string::npos && dot < slash))
        {
            return "";
        }

        std::string extension = path.substr(dot);

        for (char& c : extension)
        {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }

        return extension;
    }

    void AssetCache::AdoptModel(const std::string& path, std::unique_ptr<Model> model)
    {
        if (model && models.find(path) == models.end())
        {
            models.emplace(path, std::move(model));
        }
    }

    void AssetCache::AdoptImage(const std::string& path, SDL_Surface* surface)
    {
        if (!surface)
        {
            return;
        }

        auto it = pendingImages.find(path);

        if (it != pendingImages.end() || textures.find(path) != textures.end())
        {
            SDL_DestroySurface(surface);
            return;
        }

        pendingImages.emplace(path, surface);
    }

    bool AssetCache::HasModel(const std::string& path) const
    {
        return models.find(path) != models.end();
    }

    bool AssetCache::HasTexture(const std::string& path) const
    {
        return textures.find(path) != textures.end() || pendingImages.find(path) != pendingImages.end();
    }
}
