#pragma once

#include <string>

namespace Vertex
{
    /*
        Configuracoes que ficam salvas entre uma execucao e outra, num
        arquivo JSON (usa a biblioteca nlohmann/json).

        O arquivo "vertex_settings.json" fica na pasta do executavel e
        pode ser editado no Bloco de Notas:

            {
                "window": { "width": 1280, "height": 720, "vsync": true },
                "audio":  { "master": 1.0, "music": 0.25, "musicOn": true },
                "debug":  { "colliders": false, "hud": true }
            }

        Arquivo ausente, corrompido ou com valores absurdos nunca da
        erro: os valores padrao sao usados no lugar.

        Para guardar algo novo: adicione o campo aqui, e uma linha em
        Load() e outra em Save() (Settings.cpp).
    */
    struct Settings
    {
        int windowWidth = 1280;
        int windowHeight = 720;
        bool vsync = true;

        float masterVolume = 1.0f;
        float musicVolume = 0.25f;
        bool musicOn = true;

        bool showColliders = false;
        bool showHud = true;

        // Le o arquivo. false se nao existir ou estiver invalido
        // (os campos mantem o valor padrao).
        bool Load(const std::string& path);

        bool Save(const std::string& path) const;

        // Caminho padrao: "vertex_settings.json" na pasta do executavel.
        static std::string DefaultPath();
    };
}
