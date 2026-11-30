#include "Font.h"

#include "../Core/FileSystem.h"

#include <stb_truetype.h>

#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>

namespace Vertex
{
    Font::Font()
        : size(0.0f),
          ascent(0.0f),
          lineHeight(0.0f)
    {
    }

    bool Font::LoadFromFile(const char* path, float pixelHeight)
    {
        Destroy();

        if (!path || pixelHeight < 4.0f)
        {
            std::cerr << "Font: parametros invalidos.\n";
            return false;
        }

        std::ifstream file(FileSystem::ResolvePath(path), std::ios::binary);

        if (!file.is_open())
        {
            std::cerr << "Font: nao foi possivel abrir " << path << "\n";
            return false;
        }

        const std::vector<unsigned char> data(
            (std::istreambuf_iterator<char>(file)),
            std::istreambuf_iterator<char>()
        );

        stbtt_fontinfo info;

        const int offset = data.empty() ? -1 : stbtt_GetFontOffsetForIndex(data.data(), 0);

        if (offset < 0 || !stbtt_InitFont(&info, data.data(), offset))
        {
            std::cerr << "Font: " << path << " nao e uma fonte TrueType valida.\n";
            return false;
        }

        // Tenta texturas cada vez maiores ate todas as letras caberem.
        std::vector<stbtt_packedchar> packed(CharCount);
        std::vector<unsigned char> alpha;

        int atlasSize = 0;
        bool fits = false;

        for (int candidate = 256; candidate <= 4096 && !fits; candidate *= 2)
        {
            atlasSize = candidate;
            alpha.assign(static_cast<size_t>(atlasSize) * static_cast<size_t>(atlasSize), 0);

            stbtt_pack_context context;

            if (!stbtt_PackBegin(&context, alpha.data(), atlasSize, atlasSize, 0, 2, nullptr))
            {
                break;
            }

            // Letras pequenas ficam mais nitidas com "oversampling".
            const unsigned int oversample = pixelHeight <= 36.0f ? 2 : 1;
            stbtt_PackSetOversampling(&context, oversample, oversample);

            fits = stbtt_PackFontRange(
                &context, data.data(), 0, pixelHeight,
                static_cast<int>(FirstChar), static_cast<int>(CharCount), packed.data()
            ) != 0;

            stbtt_PackEnd(&context);
        }

        if (!fits)
        {
            std::cerr << "Font: tamanho " << pixelHeight << " grande demais para " << path << "\n";
            return false;
        }

        // Textura RGBA: branco, com a forma da letra no canal alpha.
        std::vector<unsigned char> rgba(alpha.size() * 4);

        for (size_t i = 0; i < alpha.size(); ++i)
        {
            rgba[i * 4 + 0] = 255;
            rgba[i * 4 + 1] = 255;
            rgba[i * 4 + 2] = 255;
            rgba[i * 4 + 3] = alpha[i];
        }

        if (!texture.CreateFromPixels(atlasSize, atlasSize, rgba.data(), false, false))
        {
            return false;
        }

        const float inverse = 1.0f / static_cast<float>(atlasSize);

        for (unsigned int i = 0; i < CharCount; ++i)
        {
            const stbtt_packedchar& source = packed[i];
            Glyph& glyph = glyphs[i];

            glyph.x0 = source.xoff;
            glyph.y0 = source.yoff;
            glyph.x1 = source.xoff2;
            glyph.y1 = source.yoff2;

            // A Texture inverte a imagem na carga (padrao do OpenGL),
            // por isso o V e "1 - y".
            glyph.u0 = static_cast<float>(source.x0) * inverse;
            glyph.u1 = static_cast<float>(source.x1) * inverse;
            glyph.v0 = 1.0f - static_cast<float>(source.y0) * inverse;
            glyph.v1 = 1.0f - static_cast<float>(source.y1) * inverse;

            glyph.advance = source.xadvance;
        }

        int rawAscent = 0;
        int rawDescent = 0;
        int rawLineGap = 0;

        stbtt_GetFontVMetrics(&info, &rawAscent, &rawDescent, &rawLineGap);

        const float scale = stbtt_ScaleForPixelHeight(&info, pixelHeight);

        size = pixelHeight;
        ascent = static_cast<float>(rawAscent) * scale;
        lineHeight = static_cast<float>(rawAscent - rawDescent + rawLineGap) * scale;

        return true;
    }

    void Font::Destroy()
    {
        texture.Destroy();

        size = 0.0f;
        ascent = 0.0f;
        lineHeight = 0.0f;
    }

    bool Font::IsValid() const
    {
        return texture.IsValid();
    }

    float Font::GetSize() const
    {
        return size;
    }

    float Font::GetAscent() const
    {
        return ascent;
    }

    float Font::GetLineHeight() const
    {
        return lineHeight;
    }

    const Texture& Font::GetTexture() const
    {
        return texture;
    }

    const Font::Glyph& Font::GetGlyph(unsigned int codepoint) const
    {
        if (codepoint < FirstChar || codepoint >= FirstChar + CharCount)
        {
            codepoint = '?';
        }

        return glyphs[codepoint - FirstChar];
    }

    float Font::MeasureWidth(const std::string& text, float scale) const
    {
        float widest = 0.0f;
        float current = 0.0f;

        for (size_t i = 0; i < text.size();)
        {
            const unsigned int codepoint = NextCodepoint(text, i);

            if (codepoint == '\n')
            {
                current = 0.0f;
                continue;
            }

            current += GetGlyph(codepoint).advance * scale;

            if (current > widest)
            {
                widest = current;
            }
        }

        return widest;
    }

    unsigned int Font::NextCodepoint(const std::string& text, size_t& index)
    {
        const auto byteAt = [&text](size_t i) -> unsigned int
        {
            return i < text.size() ? static_cast<unsigned char>(text[i]) : 0u;
        };

        const unsigned int first = byteAt(index);

        // Quantos bytes este caractere ocupa em UTF-8.
        int extra = 0;
        unsigned int codepoint = first;

        if (first >= 0xF0)      { extra = 3; codepoint = first & 0x07; }
        else if (first >= 0xE0) { extra = 2; codepoint = first & 0x0F; }
        else if (first >= 0xC0) { extra = 1; codepoint = first & 0x1F; }
        else if (first >= 0x80) { ++index; return '?'; } // byte solto invalido

        ++index;

        for (int i = 0; i < extra; ++i)
        {
            const unsigned int next = byteAt(index);

            if ((next & 0xC0) != 0x80)
            {
                return '?'; // sequencia cortada
            }

            codepoint = (codepoint << 6) | (next & 0x3F);
            ++index;
        }

        return codepoint;
    }
}
