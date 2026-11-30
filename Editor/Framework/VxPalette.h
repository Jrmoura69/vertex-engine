#pragma once

// Paleta de cores do Vertex Editor (sem Dear ImGui: da para testar e salvar).
// O tema (EditorTheme.cpp) transforma a paleta nas cores do ImGui.

#include <cstdint>
#include <string>
#include <vector>

namespace VertexEditor
{
    // Cor RGBA 0-255.
    struct VxColor
    {
        std::uint8_t r = 0, g = 0, b = 0, a = 255;

        bool operator==(const VxColor& o) const { return r == o.r && g == o.g && b == o.b && a == o.a; }
        bool operator!=(const VxColor& o) const { return !(*this == o); }

        // "#0A0F14" ou "#0A0F14FF" (com ou sem #). false se o texto for invalido.
        static bool FromHex(const std::string& text, VxColor& out);
        std::string ToHex() const;          // "#0A0F14" (ou com alfa se a < 255)

        // Mistura com outra cor (t = 0 so esta, 1 so a outra).
        VxColor Mix(const VxColor& other, float t) const;
        VxColor WithAlpha(std::uint8_t alpha) const { VxColor c = *this; c.a = alpha; return c; }
        float Luminance() const;            // 0 a 1 (para decidir texto claro/escuro)
    };

    // Papeis das cores na interface. Todo o editor pede a cor pelo papel.
    struct VxPalette
    {
        std::string name = "Vertex Escuro";
        VxColor background;     // fundo principal (atras dos paineis, barras)
        VxColor panel;          // paineis
        VxColor panelAlt;       // paineis secundarios, campos, cabecalhos
        VxColor accent;         // destaque (azul-ciano da marca)
        VxColor selection;      // selecao
        VxColor text;           // texto
        VxColor textMuted;      // texto apagado / desabilitado
        VxColor border;         // bordas e divisorias
        VxColor success;
        VxColor warning;
        VxColor error;
        bool light = false;     // tema claro (icones e sombras mudam)

        // Paletas prontas. A primeira e a padrao da Vertex.
        static const std::vector<VxPalette>& Presets();
        static VxPalette Default() { return Presets().front(); }
        static const VxPalette* FindPreset(const std::string& name);

        // Lista "papel=#RRGGBB" para salvar e ler nas preferencias.
        std::vector<std::pair<std::string, std::string>> ToPairs() const;
        // Aplica os pares conhecidos; ignora os desconhecidos e cores invalidas.
        // Devolve quantos foram aplicados.
        int FromPairs(const std::vector<std::pair<std::string, std::string>>& pairs);

        static const char* const* RoleNames(int& count);   // nomes dos papeis (ordem do ToPairs)
        VxColor* Role(const std::string& role);
    };
}
