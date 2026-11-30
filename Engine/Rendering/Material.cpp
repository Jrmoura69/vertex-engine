#include "Material.h"

#include "Shader.h"
#include "Texture.h"

namespace Vertex
{
    Material::Material()
        : shader(nullptr),
          texture(nullptr),
          baseColor(
              1.0f,
              1.0f,
              1.0f
          ),
          metallic(0.0f),
          roughness(0.5f)
    {
    }

    Material::~Material()
    {
    }

    Material::Material(
        Material&& other
    ) noexcept
        : shader(other.shader),
          texture(other.texture),
          baseColor(other.baseColor),
          metallic(other.metallic),
          roughness(other.roughness),
          textureSource(std::move(other.textureSource)),
          assetSource(std::move(other.assetSource))
    {
        surface = std::move(other.surface);
        other.shader = nullptr;
        other.texture = nullptr;
    }

    Material& Material::operator=(
        Material&& other
    ) noexcept
    {
        if (this == &other)
        {
            return *this;
        }

        shader = other.shader;
        texture = other.texture;
        baseColor = other.baseColor;
        metallic = other.metallic;
        roughness = other.roughness;
        textureSource = std::move(other.textureSource);
        assetSource = std::move(other.assetSource);
        surface = std::move(other.surface);

        other.shader = nullptr;
        other.texture = nullptr;

        return *this;
    }

    void Material::CopyFrom(const Material& other)
    {
        if (this == &other)
        {
            return;
        }

        shader = other.shader;
        texture = other.texture;
        baseColor = other.baseColor;
        metallic = other.metallic;
        roughness = other.roughness;
        textureSource = other.textureSource;
        assetSource = other.assetSource;
        surface = other.surface;
    }

    void Material::SetShader(
        Shader* newShader
    )
    {
        shader = newShader;
    }

    Shader* Material::GetShader()
    {
        return shader;
    }

    const Shader* Material::GetShader() const
    {
        return shader;
    }

    void Material::SetTexture(
        Texture* newTexture
    )
    {
        texture = newTexture;
        textureSource = newTexture ? newTexture->GetSourcePath() : std::string();
    }

    Texture* Material::GetTexture()
    {
        return texture;
    }

    const Texture* Material::GetTexture() const
    {
        return texture;
    }

    void Material::SetBaseColor(
        const Vector3& color
    )
    {
        baseColor = color;
    }

    const Vector3& Material::GetBaseColor() const
    {
        return baseColor;
    }

    void Material::SetMetallic(
        float value
    )
    {
        if (value < 0.0f)
        {
            value = 0.0f;
        }

        if (value > 1.0f)
        {
            value = 1.0f;
        }

        metallic = value;
    }

    float Material::GetMetallic() const
    {
        return metallic;
    }

    void Material::SetRoughness(
        float value
    )
    {
        if (value < 0.0f)
        {
            value = 0.0f;
        }

        if (value > 1.0f)
        {
            value = 1.0f;
        }

        roughness = value;
    }

    float Material::GetRoughness() const
    {
        return roughness;
    }

    bool Material::HasTexture() const
    {
        return texture != nullptr &&
               texture->IsValid();
    }

    bool Material::IsValid() const
    {
        return shader != nullptr &&
               shader->IsValid();
    }

    const std::string& Material::GetTextureSource() const
    {
        return textureSource;
    }

    void Material::SetTextureSource(const std::string& path)
    {
        textureSource = path;
    }
}
