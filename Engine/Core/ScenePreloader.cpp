#include "ScenePreloader.h"

#include "AssetCache.h"
#include "FileSystem.h"
#include "../Rendering/GltfLoader.h"
#include "../Rendering/ObjLoader.h"

#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <json.hpp>

#include <algorithm>
#include <cctype>
#include <iostream>
#include <unordered_set>

namespace Vertex
{
    namespace
    {
        std::string Extension(const std::string& path)
        {
            const size_t dot = path.find_last_of('.');
            const size_t slash = path.find_last_of("/\\");

            if (dot == std::string::npos || (slash != std::string::npos && dot < slash))
            {
                return std::string();
            }

            std::string extension = path.substr(dot);

            for (char& c : extension)
            {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }

            return extension;
        }

        void Strings(const nlohmann::json& json, std::vector<std::string>& out)
        {
            if (json.is_string())
            {
                out.push_back(json.get<std::string>());
            }
            else if (json.is_array() || json.is_object())
            {
                for (const auto& item : json)
                {
                    Strings(item, out);
                }
            }
        }
    }

    ScenePreloader::~ScenePreloader()
    {
        if (worker.joinable())
        {
            worker.join();
        }

        for (SDL_Surface* surface : images)
        {
            if (surface) SDL_DestroySurface(surface);
        }
    }

    void ScenePreloader::CollectAssets(const std::string& sceneText, std::vector<std::string>& outModels, std::vector<std::string>& outImages)
    {
        const nlohmann::json json = nlohmann::json::parse(sceneText, nullptr, false);

        if (json.is_discarded())
        {
            return;
        }

        std::vector<std::string> strings;
        Strings(json, strings);

        std::unordered_set<std::string> seen;

        for (const std::string& text : strings)
        {
            if (text.find('#') != std::string::npos || !seen.insert(text).second)
            {
                continue; // "modelo.glb#image0" vem junto com o modelo
            }

            const std::string extension = Extension(text);

            if (extension == ".glb" || extension == ".gltf" || extension == ".obj")
            {
                outModels.push_back(text);
            }
            else if (extension == ".png" || extension == ".jpg" || extension == ".jpeg" ||
                     extension == ".bmp" || extension == ".tga")
            {
                outImages.push_back(text);
            }
        }
    }

    bool ScenePreloader::Start(const std::string& scenePath, const AssetCache& assets)
    {
        if (running)
        {
            return false;
        }

        std::string text;

        if (!FileSystem::ReadTextFile(scenePath, text))
        {
            return false;
        }

        std::vector<std::string> allModels;
        std::vector<std::string> allImages;
        CollectAssets(text, allModels, allImages);

        modelPaths.clear();
        imagePaths.clear();

        // So o que ainda nao esta na memoria (voltar ao menu e instantaneo).
        for (const std::string& path : allModels)
        {
            if (!assets.HasModel(path)) modelPaths.push_back(path);
        }

        for (const std::string& path : allImages)
        {
            if (!assets.HasTexture(path)) imagePaths.push_back(path);
        }

        models.clear();
        models.resize(modelPaths.size());
        images.assign(imagePaths.size(), nullptr);

        done = 0;
        finished = false;
        running = true;

        worker = std::thread([this]() { Work(); });
        return true;
    }

    void ScenePreloader::Work()
    {
        for (size_t i = 0; i < modelPaths.size(); ++i)
        {
            const std::string& path = modelPaths[i];
            auto model = std::make_unique<Model>();
            const std::string extension = Extension(path);

            const bool ok = (extension == ".obj") ? ObjLoader::Load(path, *model) : GltfLoader::Load(path, *model);

            if (ok)
            {
                models[i] = std::move(model);
            }

            ++done;
        }

        for (size_t i = 0; i < imagePaths.size(); ++i)
        {
            images[i] = IMG_Load(FileSystem::ResolvePath(imagePaths[i]).c_str());
            ++done;
        }

        finished = true;
    }

    bool ScenePreloader::IsRunning() const
    {
        return running;
    }

    bool ScenePreloader::IsDone() const
    {
        return running && finished;
    }

    int ScenePreloader::GetTotal() const
    {
        return static_cast<int>(modelPaths.size() + imagePaths.size());
    }

    float ScenePreloader::GetProgress() const
    {
        const int total = GetTotal();
        return total > 0 ? std::clamp(static_cast<float>(done.load()) / static_cast<float>(total), 0.0f, 1.0f) : 1.0f;
    }

    void ScenePreloader::Finish(AssetCache& assets)
    {
        if (!running)
        {
            return;
        }

        if (worker.joinable())
        {
            worker.join();
        }

        for (size_t i = 0; i < models.size(); ++i)
        {
            if (models[i])
            {
                std::cout << "Modelo carregado: " << modelPaths[i] << " (em segundo plano)\n";
                assets.AdoptModel(modelPaths[i], std::move(models[i]));
            }
        }

        for (size_t i = 0; i < images.size(); ++i)
        {
            assets.AdoptImage(imagePaths[i], images[i]); // a cache fica dona da surface
            images[i] = nullptr;
        }

        models.clear();
        images.clear();
        running = false;
    }
}
