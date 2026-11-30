#pragma once

#include "Core/GameManifest.h"

#include <cstdint>
#include <string>
#include <vector>

namespace VertexEditor
{
    /*
        Exportar o jogo: monta uma pasta pronta para distribuir, sem compilar.

            MeuJogo/
              MeuJogo.exe          (o Vertex_Player renomeado, com o icone do jogo)
              SDL3.dll, SDL3_image.dll
              game.vgame           (nome, cena inicial, resolucao, tela cheia...)
              Assets/ Scenes/ Shaders/ ...   ou   Data.vpak (tudo num arquivo)
            MeuJogo_instalador.iss (script do Inno Setup para gerar o instalador)

        "So os assets usados": entram todas as cenas, prefabs e scripts do
        projeto, e tudo o que eles citam (modelos e suas texturas/.mtl/.bin,
        imagens, sons, outras cenas e prefabs). Um arquivo citado que nao
        esta no projeto mas existe na pasta do editor (os sons e fontes de
        exemplo da engine) e copiado de la.
    */
    struct ExportOptions
    {
        std::string projectRoot;     // pasta do projeto
        std::string outputFolder;    // pasta do jogo exportado (criada/limpa)
        std::string engineFolder;    // pasta do editor (Vertex_Player, DLLs, Shaders)
        Vertex::GameManifest manifest;
        bool pack = false;           // Data.vpak em vez de pastas soltas
    };

    struct ExportedFile
    {
        std::string name;            // caminho dentro do jogo ("Assets/Sounds/coin.wav")
        std::string source;          // de onde veio
        bool fromEngine = false;     // veio da pasta do editor, nao do projeto
    };

    struct ExportReport
    {
        bool ok = false;
        std::string error;
        std::string executable;      // caminho do .exe gerado
        std::string installerScript; // caminho do .iss
        std::vector<ExportedFile> files;
        std::vector<std::string> missing;   // citados mas nao encontrados
        std::vector<std::string> warnings;
        std::uint64_t totalBytes = 0;
    };

    // Lista o que o jogo precisa (sem copiar nada).
    std::vector<ExportedFile> CollectGameFiles(const ExportOptions& options, std::vector<std::string>& missing);

    ExportReport ExportGame(const ExportOptions& options);

    // Texto do script do Inno Setup (instalador para Windows).
    std::string MakeInstallerScript(const Vertex::GameManifest& manifest, const std::string& gameFolderName);

    // Windows: troca o icone do .exe (PNG ate 256x256; maior e reduzido).
    // Nos outros sistemas devolve false (o icone da janela vale do mesmo jeito).
    bool SetExecutableIcon(const std::string& exePath, const std::string& pngPath, std::string& error);
}
