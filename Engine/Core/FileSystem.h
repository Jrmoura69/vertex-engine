#pragma once

#include <string>

namespace Vertex
{
    namespace FileSystem
    {
        /*
            Encontra um arquivo do projeto (shader, textura, modelo...)
            independente de onde o executavel foi iniciado.

            Ordem de busca:
              1. Pasta de trabalho atual          (ex.: raiz do projeto)
              2. Pasta do executavel              (o CMake copia Shaders/ e Assets/ para la)
              3. Ate 3 pastas acima do executavel (ex.: build/bin/Debug -> raiz)

            Se nao encontrar, devolve o caminho original
            (a mensagem de erro de quem chamou mostra o caminho).
        */
        std::string ResolvePath(const std::string& relativePath);

        // Simplifica o caminho: troca '\\' por '/' e resolve "pasta/../".
        //   "Assets/Models/../Textures/a.png" -> "Assets/Textures/a.png"
        // Assim o mesmo arquivo tem sempre o mesmo nome (os caches de
        // textura usam o caminho como chave).
        std::string NormalizePath(const std::string& path);

        // Onde GRAVAR um arquivo: se ele ja existe, no mesmo lugar;
        // se e novo e o caminho e relativo, na pasta do executavel
        // (e nao na pasta de onde o programa foi aberto).
        std::string ResolveWritePath(const std::string& path);

        // Onde gravar arquivos do usuario (configuracoes, arranjo de
        // janelas, quicksave): a pasta do executavel quando da para gravar
        // nela (jogo exportado, pasta de build), senao a pasta de dados do
        // usuario (SDL_GetPrefPath): engine instalada em /usr, /opt ou
        // "Arquivos de Programas", e no celular.
        std::string UserDataPath(const std::string& fileName);

        // Pasta da engine (Shaders/, Assets/, docs/). E a do executavel
        // (SDL_GetBasePath), menos no Android: la os arquivos ficam dentro
        // do APK e sao copiados para a memoria do app (Platform/AndroidFiles).
        const char* BasePath();
        void SetBasePath(const std::string& path);

        bool Exists(const std::string& path);

        bool ReadTextFile(const std::string& path, std::string& outContent);
    }
}
