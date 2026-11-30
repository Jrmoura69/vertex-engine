#pragma once

#include <atomic>
#include <memory>
#include <string>
#include <thread>
#include <vector>

struct SDL_Surface;

namespace Vertex
{
    class AssetCache;
    struct Model;

    /*
        Tela de carregamento: le do disco, numa thread separada, os
        modelos e imagens que uma cena usa. Enquanto isso o jogo desenha
        a tela de "Carregando..." com a barra de progresso. No fim, o que
        foi lido vai para o AssetCache e abrir a cena fica rapido (so
        falta enviar as texturas para a GPU).

            preloader.Start("Assets/Scenes/fase2.vscene", assets);
            // todo frame: desenhar preloader.GetProgress() (0 a 1)
            if (preloader.IsDone()) { preloader.Finish(assets); LoadScene(...); }
    */
    class ScenePreloader
    {
    public:
        ScenePreloader() = default;
        ~ScenePreloader();

        ScenePreloader(const ScenePreloader&) = delete;
        ScenePreloader& operator=(const ScenePreloader&) = delete;

        // false = arquivo de cena nao existe/invalido (abra do jeito normal).
        bool Start(const std::string& scenePath, const AssetCache& assets);

        bool IsRunning() const;
        bool IsDone() const;
        float GetProgress() const;
        int GetTotal() const;

        // Espera a thread e entrega tudo ao AssetCache.
        void Finish(AssetCache& assets);

        // Caminhos de modelos e imagens citados num texto de cena/prefab.
        static void CollectAssets(const std::string& sceneText, std::vector<std::string>& models, std::vector<std::string>& images);

    private:
        void Work();

        std::thread worker;
        std::atomic<int> done{ 0 };
        std::atomic<bool> finished{ false };
        bool running = false;

        std::vector<std::string> modelPaths;
        std::vector<std::string> imagePaths;
        std::vector<std::unique_ptr<Model>> models;
        std::vector<SDL_Surface*> images;
    };
}
