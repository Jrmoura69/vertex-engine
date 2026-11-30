#include "Engine.h"

#include <cstdlib>
#include <cstring>
#include <iostream>

/*
    Opcoes de linha de comando (opcionais):
        --width 1600 --height 900
        --novsync
        --colliders                           (mostra os colisores da fisica)
        --model Assets/Models/house.obj       (visualiza um modelo .obj/.gltf/.glb)
        --noaudio                             (nao inicia o som)
        --tools                               (abre com as ferramentas de depuracao)
        --scene Assets/Scenes/arena.vscene    (abre outra cena)
        --export-demo saida.vscene            (salva a cena de exemplo do codigo e fecha)
        --frames 120 --screenshot saida.png   (renderiza 120 frames, salva e fecha)
        --vulkan / --gl                       (forca o backend; sem isso: Vulkan se der, senao OpenGL)
*/
int main(int argc, char** argv)
{
    std::cout << "=================================\n";
    std::cout << "          VERTEX ENGINE\n";
    std::cout << "=================================\n";

    EngineConfig config;
    config.iconPath = "Assets/Branding/vertex_icon.png"; // logo da Vertex na janela

    // 1) Valores salvos da ultima vez (se o arquivo existir)...
    config.settings.Load(Vertex::Settings::DefaultPath());
    config.width = config.settings.windowWidth;
    config.height = config.settings.windowHeight;
    config.vsync = config.settings.vsync;
    config.debugColliders = config.settings.showColliders;

    // 2) ...e a linha de comando tem a palavra final.

    for (int i = 1; i < argc; ++i)
    {
        const bool hasValue = i + 1 < argc;

        if (std::strcmp(argv[i], "--width") == 0 && hasValue)
        {
            config.width = std::atoi(argv[++i]);
        }
        else if (std::strcmp(argv[i], "--height") == 0 && hasValue)
        {
            config.height = std::atoi(argv[++i]);
        }
        else if (std::strcmp(argv[i], "--frames") == 0 && hasValue)
        {
            config.exitAfterFrames = std::atoi(argv[++i]);
            config.saveSettingsOnExit = false; // execucao automatica: nao mexe no arquivo
        }
        else if (std::strcmp(argv[i], "--screenshot") == 0 && hasValue)
        {
            config.screenshotPath = argv[++i];
        }
        else if (std::strcmp(argv[i], "--model") == 0 && hasValue)
        {
            config.modelPath = argv[++i];
        }
        else if (std::strcmp(argv[i], "--scene") == 0 && hasValue)
        {
            config.scenePath = argv[++i];
        }
        else if (std::strcmp(argv[i], "--export-demo") == 0 && hasValue)
        {
            config.exportDemoPath = argv[++i];
            config.saveSettingsOnExit = false;
        }
        else if (std::strcmp(argv[i], "--tools") == 0)
        {
            config.showTools = true;
        }
        else if (std::strcmp(argv[i], "--noaudio") == 0)
        {
            config.audio = false;
        }
        else if (std::strcmp(argv[i], "--colliders") == 0)
        {
            config.debugColliders = true;
        }
        else if (Vertex::RHI::ParsePreferenceFlag(argv[i], config.graphics))
        {
        }
        else if (std::strcmp(argv[i], "--novsync") == 0)
        {
            config.vsync = false;
        }
    }

    if (config.width <= 0) config.width = 1280;
    if (config.height <= 0) config.height = 720;

    Engine engine;

    if (!engine.Initialize(config))
    {
        std::cerr << "Falha ao inicializar o Vertex Engine.\n";
        return 1;
    }

    if (!config.exportDemoPath.empty())
    {
        engine.Shutdown(); // so queria gerar o arquivo
        return 0;
    }

    engine.Run();
    engine.Shutdown();

    return 0;
}
