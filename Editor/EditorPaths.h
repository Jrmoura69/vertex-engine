#pragma once

#include <filesystem>
#include <string>

namespace VertexEditor
{
    /*
        Conversao entre std::string (UTF-8, como todo texto da engine e
        do ImGui) e std::filesystem::path. No Windows o construtor comum
        de path usa a pagina de codigo antiga e estraga acentos
        ("Área de Trabalho"); estas funcoes sempre usam UTF-8.
    */
    inline std::filesystem::path ToPath(const std::string& utf8)
    {
        return std::filesystem::path(std::u8string(utf8.begin(), utf8.end()));
    }

    // Pastas que o editor e a exportacao ignoram: ocultas (.vertex, .git)
    // e de build ("build", "Build", "build-rel"...).
    inline bool IsIgnoredFolder(const std::string& name)
    {
        if (name.empty() || name[0] == '.')
        {
            return true;
        }

        std::string lower;

        for (char c : name)
        {
            lower += static_cast<char>((c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c);
        }

        // "saves": saves feitos testando no editor (nao vao para o jogo exportado).
        return lower == "build" || lower == "saves" || lower.rfind("build-", 0) == 0 || lower.rfind("build_", 0) == 0;
    }

    // Caminho com '/' (mesmo no Windows), em UTF-8.
    inline std::string FromPath(const std::filesystem::path& path)
    {
        const std::u8string text = path.generic_u8string();
        return std::string(text.begin(), text.end());
    }
}
