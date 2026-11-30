#pragma once

#include "../Rendering/Model.h"
#include "../Rendering/Texture.h"
#include "../Scenes/SceneSerializer.h"

#include <memory>

struct SDL_Surface;
#include <string>
#include <unordered_map>

namespace Vertex
{
    class Scene;
    class GameObject;

    /*
        Guarda texturas e modelos ja carregados (cada arquivo e lido uma
        vez so). Usado pelo jogo (Engine) e pelo editor, e e quem o
        leitor de cenas chama para carregar os arquivos.

            Texture* tex = assets.LoadTexture("Assets/Textures/brick.png");
            GameObject* casa = assets.SpawnModel(scene, "Assets/Models/house.obj", "Casa");
    */
    class AssetCache final : public AssetProvider
    {
    public:
        AssetCache() = default;
        ~AssetCache();

        AssetCache(const AssetCache&) = delete;
        AssetCache& operator=(const AssetCache&) = delete;

        // srgb = true para texturas de cor.
        ::Texture* LoadTexture(const std::string& path, bool srgb) override;

        // AssetProvider (leitor de cenas): textura de cor.
        ::Texture* LoadTexture(const std::string& path) override;

        ::Texture* LoadTextureFromMemory(
            const std::string& name,
            const unsigned char* data,
            size_t size,
            bool srgb = true
        );

        // .obj, .gltf ou .glb (pela extensao).
        const Model* LoadModel(const std::string& path) override;

        // Cria o modelo na cena (um objeto, ou um objeto com um filho
        // por material). nullptr se o arquivo nao abrir.
        GameObject* SpawnModel(Scene& scene, const std::string& path, const char* name);

        // Carregamento em segundo plano (ScenePreloader): recebe o que a
        // thread ja leu do disco. A textura vai para a GPU no primeiro uso.
        void AdoptModel(const std::string& path, std::unique_ptr<Model> model);
        void AdoptImage(const std::string& path, SDL_Surface* surface);
        bool HasModel(const std::string& path) const;
        bool HasTexture(const std::string& path) const;

        // Libera tudo (precisa do contexto OpenGL ainda ativo).
        void Clear();

        static bool IsModelFile(const std::string& path);
        static bool IsTextureFile(const std::string& path);

        // ".png", ".obj"... em minusculas ("" se nao tiver).
        static std::string Extension(const std::string& path);

    private:
        std::unordered_map<std::string, std::unique_ptr<::Texture>> textures;
        std::unordered_map<std::string, std::unique_ptr<Model>> models;

        // Imagens decodificadas esperando ir para a GPU (vindas do ScenePreloader).
        std::unordered_map<std::string, SDL_Surface*> pendingImages;
    };
}
