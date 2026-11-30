#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace Vertex
{
    /*
        Data.vpak: os arquivos do jogo (cenas, scripts, modelos, texturas,
        sons, shaders) juntos num arquivo so.

        Formato (little-endian):
            "VPAK"  versao(u32 = 1)  quantidade(u32)
            para cada arquivo: tamanhoDoNome(u32) nome(UTF-8, com '/') tamanho(u64)
            depois, o conteudo de todos os arquivos, na mesma ordem.

        O Vertex_Player abre o pacote extraindo-o uma vez para a pasta de
        dados do usuario (no Windows, %APPDATA%); as vezes seguintes usam
        o que ja foi extraido. Assim todos os carregadores (imagens, sons,
        glTF, Lua) funcionam sem mudanca.
    */
    namespace AssetPack
    {
        struct Entry
        {
            std::string name;     // caminho dentro do jogo ("Assets/Sounds/coin.wav")
            std::string source;   // arquivo de origem no disco (so para gravar)
            std::uint64_t size = 0;
        };

        bool Write(const std::string& packPath, const std::vector<Entry>& files, std::string& error);

        bool List(const std::string& packPath, std::vector<Entry>& out, std::string& error);

        // Extrai tudo para 'folder' (criando subpastas).
        bool Extract(const std::string& packPath, const std::string& folder, std::string& error, int* fileCount = nullptr);
    }
}
