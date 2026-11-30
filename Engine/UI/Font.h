#pragma once

#include "../Rendering/Texture.h"

#include <string>

namespace Vertex
{
    /*
        Fonte para escrever texto na tela (usa a biblioteca stb_truetype).

        Le um arquivo .ttf e "assa" as letras numa textura, no tamanho
        pedido. Para outro tamanho, carregue outra Font (ou use o
        parametro 'scale' ao desenhar, que estica a mesma textura).

        Caracteres suportados: ASCII + acentos do portugues e de outras
        linguas latinas (codigos 32 a 255). Os demais viram '?'.
        O texto deve estar em UTF-8 (padrao no codigo-fonte; o CMake ja
        passa /utf-8 para o Visual Studio).

        Normalmente voce nao cria Font direto: use Engine::LoadFont().
    */
    class Font
    {
    public:
        struct Glyph
        {
            // Retangulo da letra em relacao a "caneta" (y cresce para baixo;
            // y = 0 e a linha de base do texto).
            float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f;

            // Regiao da textura.
            float u0 = 0.0f, v0 = 0.0f, u1 = 0.0f, v1 = 0.0f;

            // Quanto a caneta anda depois desta letra.
            float advance = 0.0f;
        };

        Font();

        bool LoadFromFile(const char* path, float pixelHeight);

        void Destroy();

        bool IsValid() const;

        float GetSize() const;
        float GetAscent() const;     // da linha de base ate o topo
        float GetLineHeight() const; // distancia entre linhas

        const Texture& GetTexture() const;

        const Glyph& GetGlyph(unsigned int codepoint) const;

        // Largura em pixels da linha mais larga do texto.
        float MeasureWidth(const std::string& text, float scale = 1.0f) const;

        // Le o proximo caractere de um texto UTF-8 e avanca 'index'.
        static unsigned int NextCodepoint(const std::string& text, size_t& index);

    private:
        static constexpr unsigned int FirstChar = 32;
        static constexpr unsigned int CharCount = 224; // 32..255

        Texture texture;

        Glyph glyphs[CharCount];

        float size;
        float ascent;
        float lineHeight;
    };
}
