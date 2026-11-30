#pragma once

#include <string>

namespace Vertex::Android
{
    /*
        Arquivos da engine no Android.

        No celular, Shaders/, Assets/ e docs/ vem dentro do APK, onde so da
        para ler pelo AssetManager (a engine usa std::ifstream e pastas de
        verdade). Na primeira vez que o app abre (ou depois de atualizar),
        tudo e copiado para a memoria do app:

            <memoria interna>/engine/Shaders/...
            <memoria interna>/engine/Assets/...
            <memoria interna>/engine/docs/...

        A lista do que copiar vem de "vertex_files.txt" (gerado pelo Gradle):
        1a linha = carimbo do build; depois um caminho por linha. Se o
        carimbo ja for o copiado, nada e copiado de novo.

        Depois disso FileSystem::BasePath() aponta para essa pasta e a pasta
        atual do programa tambem. Fora do Android nao faz nada.
    */
    bool PrepareEngineFiles(std::string& error);

    // Pasta para os projetos do usuario ("" fora do Android).
    std::string ProjectsFolder();
}
