#include "Texture.h"

#include "../RHI/RHI.h"
#include "../Core/FileSystem.h"

#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>

#include <cstring>
#include <iostream>
#include <vector>

Texture::Texture()
    : width(0),
      height(0)
{
}

Texture::~Texture()
{
    Destroy();
}

Texture::Texture(Texture&& other) noexcept
    : textureID(other.textureID),
      width(other.width),
      height(other.height),
      sourcePath(std::move(other.sourcePath))
{
    other.textureID = {};
    other.width = 0;
    other.height = 0;
}

Texture& Texture::operator=(Texture&& other) noexcept
{
    if (this != &other)
    {
        Destroy();

        textureID = other.textureID;
        sourcePath = std::move(other.sourcePath);
        width = other.width;
        height = other.height;

        other.textureID = {};
        other.width = 0;
        other.height = 0;
    }

    return *this;
}

bool Texture::LoadFromFile(
    const char* path,
    bool srgb
)
{
    if (!path)
    {
        std::cerr << "Texture: caminho invalido.\n";
        return false;
    }

    const std::string resolvedPath = Vertex::FileSystem::ResolvePath(path);

    SDL_Surface* surface = IMG_Load(resolvedPath.c_str());

    if (!surface)
    {
        std::cerr << "Texture: erro ao carregar " << path << "\n"
                  << "SDL_image: " << SDL_GetError() << "\n";
        return false;
    }

    if (!LoadFromSurface(surface, path, srgb))
    {
        return false;
    }

    sourcePath = path;

    return true;
}

bool Texture::LoadFromMemory(
    const unsigned char* data,
    size_t size,
    bool srgb,
    const char* label
)
{
    if (!data || size == 0)
    {
        std::cerr << "Texture: dados invalidos.\n";
        return false;
    }

    SDL_IOStream* stream = SDL_IOFromConstMem(data, size);

    // 'true' = o SDL_image fecha o stream ao terminar.
    SDL_Surface* surface = stream ? IMG_Load_IO(stream, true) : nullptr;

    if (!surface)
    {
        std::cerr << "Texture: erro ao decodificar " << (label ? label : "imagem em memoria") << "\n"
                  << "SDL_image: " << SDL_GetError() << "\n";
        return false;
    }

    if (!LoadFromSurface(surface, label ? label : "imagem em memoria", srgb))
    {
        return false;
    }

    sourcePath = label ? label : "";

    return true;
}

// Converte para RGBA, envia para a GPU e libera a surface.
bool Texture::LoadFromDecodedSurface(SDL_Surface* surface, const char* label, bool srgb)
{
    if (!surface)
    {
        return false;
    }

    if (!LoadFromSurface(surface, label ? label : "imagem", srgb))
    {
        return false;
    }

    sourcePath = label ? label : "";
    return true;
}

bool Texture::LoadFromSurface(SDL_Surface* surface, const char* path, bool srgb)
{
    SDL_Surface* rgba = SDL_ConvertSurface(surface, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(surface);

    if (!rgba)
    {
        std::cerr << "Texture: erro ao converter " << path << " para RGBA: "
                  << SDL_GetError() << "\n";
        return false;
    }

    // Copia linha por linha para um buffer compacto, ja invertendo
    // verticalmente (OpenGL espera a linha de BAIXO primeiro).
    // Copiar por linha tambem respeita o 'pitch' da surface.
    const int w = rgba->w;
    const int h = rgba->h;
    const size_t rowBytes = static_cast<size_t>(w) * 4;

    std::vector<unsigned char> pixels(rowBytes * static_cast<size_t>(h));

    const unsigned char* source = static_cast<const unsigned char*>(rgba->pixels);

    for (int row = 0; row < h; ++row)
    {
        std::memcpy(
            pixels.data() + rowBytes * static_cast<size_t>(h - 1 - row),
            source + static_cast<size_t>(rgba->pitch) * static_cast<size_t>(row),
            rowBytes
        );
    }

    SDL_DestroySurface(rgba);

    return Upload(w, h, pixels.data(), srgb, true);
}

bool Texture::CreateFromPixels(
    int newWidth,
    int newHeight,
    const unsigned char* rgbaPixels,
    bool srgb,
    bool generateMipmaps
)
{
    if (newWidth <= 0 || newHeight <= 0 || !rgbaPixels)
    {
        std::cerr << "Texture: dados invalidos.\n";
        return false;
    }

    // Inverte verticalmente: OpenGL espera a linha de baixo primeiro.
    const size_t rowBytes = static_cast<size_t>(newWidth) * 4;
    std::vector<unsigned char> flipped(rowBytes * static_cast<size_t>(newHeight));

    for (int row = 0; row < newHeight; ++row)
    {
        std::memcpy(
            flipped.data() + rowBytes * static_cast<size_t>(newHeight - 1 - row),
            rgbaPixels + rowBytes * static_cast<size_t>(row),
            rowBytes
        );
    }

    return Upload(newWidth, newHeight, flipped.data(), srgb, generateMipmaps);
}

bool Texture::Upload(
    int newWidth,
    int newHeight,
    const unsigned char* bottomUpPixels,
    bool srgb,
    bool generateMipmaps
)
{
    if (!Vertex::RHI::IsReady())
    {
        std::cerr << "Texture: o dispositivo grafico nao foi criado.\n";
        return false;
    }

    Vertex::RHI::Device& device = Vertex::RHI::Get();
    const int maxSize = device.GetInfo().maxTextureSize;

    if (newWidth > maxSize || newHeight > maxSize)
    {
        std::cerr << "Texture: " << newWidth << "x" << newHeight
                  << " e maior que o maximo da GPU (" << maxSize << ").\n";
        return false;
    }

    Destroy();

    Vertex::RHI::TextureDesc desc;
    desc.format = srgb ? Vertex::RHI::Format::SRGBA8 : Vertex::RHI::Format::RGBA8;
    desc.width = newWidth;
    desc.height = newHeight;
    desc.data = bottomUpPixels;
    desc.rowAlignment = 1;
    textureID = device.CreateTexture(desc);

    if (!textureID)
    {
        std::cerr << "Texture: erro ao criar textura.\n";
        return false;
    }

    Vertex::RHI::SamplerState sampler;
    sampler.wrapU = sampler.wrapV = Vertex::RHI::Wrap::Repeat;

    if (generateMipmaps)
    {
        device.GenerateMipmaps(textureID);
        sampler.minFilter = Vertex::RHI::Filter::LinearMipmapLinear;
        sampler.anisotropy = 8.0f;
    }

    device.SetSampler(textureID, sampler);

    width = newWidth;
    height = newHeight;

    return true;
}

bool Texture::CreateSolidColor(
    unsigned char r,
    unsigned char g,
    unsigned char b,
    unsigned char a
)
{
    const unsigned char pixel[4] = { r, g, b, a };
    return CreateFromPixels(1, 1, pixel, true, false);
}

void Texture::Bind(unsigned int textureUnit) const
{
    if (!textureID)
    {
        return;
    }

    Vertex::RHI::Get().BindTexture(textureUnit, textureID);
}

void Texture::Unbind(unsigned int textureUnit) const
{
    if (!Vertex::RHI::IsReady())
    {
        return;
    }

    // Antes o Unbind nao escolhia a unidade de textura e acabava
    // desligando a textura que estivesse na unidade ATIVA (o shadow map).
    Vertex::RHI::Get().UnbindTexture(textureUnit);
}

void Texture::Destroy()
{
    if (textureID && Vertex::RHI::IsReady())
    {
        Vertex::RHI::Get().DestroyTexture(textureID);
    }

    textureID = {};
    width = 0;
    height = 0;
    sourcePath.clear();
}

bool Texture::IsValid() const
{
    return textureID.IsValid();
}

std::uintptr_t Texture::GetID() const
{
    return textureID && Vertex::RHI::IsReady() ? Vertex::RHI::Get().NativeTexture(textureID) : 0;
}

int Texture::GetWidth() const
{
    return width;
}

int Texture::GetHeight() const
{
    return height;
}

const std::string& Texture::GetSourcePath() const
{
    return sourcePath;
}
