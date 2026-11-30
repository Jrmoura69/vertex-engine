#pragma once

#include <string>

namespace Vertex
{
    /*
        game.vgame: o arquivo que fica ao lado do executavel de um jogo
        exportado e diz ao Vertex_Player o que abrir.

            {
              "format": "vertex-game", "version": 1,
              "name": "Meu Jogo", "gameVersion": "1.0",
              "startScene": "Scenes/main.vscene",
              "width": 1280, "height": 720, "fullscreen": false, "vsync": true,
              "icon": "Assets/icone.png",
              "packed": false
            }

        O editor guarda os mesmos campos no Projeto.vproject ("game") e
        escreve este arquivo ao exportar.
    */
    struct GameManifest
    {
        static constexpr const char* FileName = "game.vgame";
        static constexpr const char* PackName = "Data.vpak";

        std::string name = "Meu Jogo";
        std::string gameVersion = "1.0";
        std::string startScene;
        int width = 1280;
        int height = 720;
        bool fullscreen = false;
        bool vsync = true;
        std::string icon;          // PNG (relativo ao projeto); "" = sem icone
        std::string loadingImage;  // imagem da tela de carregamento; "" = usa o icone
        bool packed = false;       // assets dentro de Data.vpak

        bool Load(const std::string& path, std::string& error);
        bool Save(const std::string& path, std::string& error) const;

        bool LoadFromJson(const std::string& text, std::string& error);
        std::string ToJson() const;

        // Nome seguro para arquivo/pasta: "Meu Jogo: a volta!" -> "Meu_Jogo_a_volta".
        static std::string SafeFileName(const std::string& name);
    };
}
