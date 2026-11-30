#pragma once

#include <cstdint>
#include <cstddef>
#include <string>

#include "../RHI/RHI.h"

struct SDL_Surface;

/*
    Textura 2D.

    LoadFromFile:
      - aceita PNG, JPG, BMP, TGA, GIF, QOI... (via SDL_image);
      - inverte a imagem verticalmente (o OpenGL considera a linha 0
        como a de BAIXO; sem isso a textura aparece de cabeca para baixo);
      - gera mipmaps (sem eles texturas grandes "cintilam" de longe);
      - srgb = true para texturas de COR (albedo). Use false para
        dados (normal map, roughness...).
*/
class Texture
{
public:
    Texture();
    ~Texture();

    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    Texture(Texture&& other) noexcept;
    Texture& operator=(Texture&& other) noexcept;

    bool LoadFromFile(
        const char* path,
        bool srgb = true
    );

    // Carrega de um arquivo de imagem que ja esta na memoria (os bytes
    // de um PNG/JPG, ex.: textura embutida num modelo .glb).
    bool LoadFromMemory(
        const unsigned char* data,
        size_t size,
        bool srgb = true,
        const char* label = nullptr
    );

    // Cria uma textura a partir de pixels RGBA (8 bits por canal),
    // primeira linha = topo da imagem.
    bool CreateFromPixels(
        int width,
        int height,
        const unsigned char* rgbaPixels,
        bool srgb = true,
        bool generateMipmaps = true
    );

    // Imagem ja decodificada (por exemplo numa thread de carregamento).
    // A textura fica DONA da surface (ela e liberada aqui).
    bool LoadFromDecodedSurface(SDL_Surface* surface, const char* label, bool srgb = true);

    // Textura 1x1 de uma cor so (util como textura "padrao").
    bool CreateSolidColor(
        unsigned char r,
        unsigned char g,
        unsigned char b,
        unsigned char a = 255
    );

    void Bind(unsigned int textureUnit = 0) const;

    void Unbind(unsigned int textureUnit = 0) const;

    void Destroy();

    bool IsValid() const;

    // Numero da textura para a interface do editor (ImGui::Image).
    // Id para mostrar no ImGui (OpenGL: numero da textura; Vulkan: descriptor set, 64 bits).
    std::uintptr_t GetID() const;

    Vertex::RHI::TextureHandle GetHandle() const { return textureID; }

    int GetWidth() const;

    int GetHeight() const;

    // Caminho usado para carregar (vazio se veio de pixels ou de
    // CreateSolidColor). E o que vai para o arquivo de cena.
    const std::string& GetSourcePath() const;

private:
    bool LoadFromSurface(SDL_Surface* surface, const char* path, bool srgb);

    // Envia pixels RGBA com a linha de baixo primeiro (convencao da RHI).
    bool Upload(
        int width,
        int height,
        const unsigned char* bottomUpPixels,
        bool srgb,
        bool generateMipmaps
    );

    Vertex::RHI::TextureHandle textureID;

    int width;

    int height;

    std::string sourcePath;
};
