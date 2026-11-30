#pragma once

#include "../Math/Vector3.h"

#include <string>

class Shader;
class Texture;

namespace Vertex
{
    // Como a transparencia funciona no material.
    enum class AlphaMode
    {
        Opaque, // solido (padrao)
        Cutout, // recorte: o que tem alpha abaixo do limite some (folhas, grades)
        Blend   // translucido: vidro, agua, fantasma
    };

    // Uma textura extra do material (normal map, etc.) + caminho para o arquivo de cena.
    struct MaterialMap
    {
        Texture* texture = nullptr;
        std::string source;

        bool IsSet() const { return texture != nullptr || !source.empty(); }
    };

    /*
        Detalhes da superficie (alem de cor, metal e aspereza):

            auto& s = material.GetSurface();
            s.normalMap.texture = tijoloNormal;   // relevo sem mais poligonos
            s.emissionColor = Vector3(1, 0.4, 0); // brilho proprio (neon, lava)
            s.alphaMode = AlphaMode::Blend;       // vidro
            s.opacity = 0.3f;
    */
    struct MaterialSurface
    {
        MaterialMap normalMap;          // relevo (textura azulada, formato OpenGL/glTF)
        float normalStrength = 1.0f;

        MaterialMap metalRoughMap;      // padrao glTF: verde = aspereza, azul = metal
        MaterialMap emissionMap;        // onde brilha (multiplica emissionColor)

        Vector3 emissionColor = Vector3(0.0f, 0.0f, 0.0f);
        float emissionStrength = 1.0f;  // acima de 1 "estoura" e brilha com o bloom

        AlphaMode alphaMode = AlphaMode::Opaque;
        float opacity = 1.0f;           // 0 = invisivel, 1 = solido
        float alphaCutoff = 0.5f;       // Cutout: abaixo disto some

        bool doubleSided = false;       // desenha os dois lados (folhas, planos finos)

        // Repeticao das texturas (2 = a imagem aparece 2 vezes em cada direcao).
        float tilingU = 1.0f;
        float tilingV = 1.0f;

        bool IsTransparent() const { return alphaMode == AlphaMode::Blend; }
    };

    class Material
    {
    public:
        Material();
        ~Material();

        Material(const Material&) = delete;
        Material& operator=(const Material&) = delete;

        Material(Material&& other) noexcept;
        Material& operator=(Material&& other) noexcept;

        void SetShader(
            Shader* shader
        );

        Shader* GetShader();
        const Shader* GetShader() const;

        void SetTexture(
            Texture* texture
        );

        Texture* GetTexture();
        const Texture* GetTexture() const;

        void SetBaseColor(
            const Vector3& color
        );

        const Vector3& GetBaseColor() const;

        void SetMetallic(
            float value
        );

        float GetMetallic() const;

        void SetRoughness(
            float value
        );

        float GetRoughness() const;

        bool HasTexture() const;

        /*
            Caminho da textura, para o arquivo de cena. SetTexture() o
            preenche sozinho. Se a textura nao pode ser carregada (arquivo
            sumiu), o caminho fica guardado mesmo assim: salvar a cena de
            novo nao apaga a referencia.
        */
        const std::string& GetTextureSource() const;
        void SetTextureSource(const std::string& path);

        bool IsValid() const;

        /*
            Arquivo de material (.vmat) de onde este veio, ou vazio se o
            material e so deste objeto. O editor usa para atualizar todos
            os objetos quando o arquivo muda; a cena guarda uma copia dos
            valores, entao o jogo nao precisa do .vmat para desenhar.
        */
        const std::string& GetAssetSource() const { return assetSource; }
        void SetAssetSource(const std::string& path) { assetSource = path; }

        // Copia todos os valores de outro material (texturas sao
        // compartilhadas: quem cuida delas e o cache de assets).
        void CopyFrom(const Material& other);

        MaterialSurface& GetSurface() { return surface; }
        const MaterialSurface& GetSurface() const { return surface; }

    private:
        MaterialSurface surface;

        Shader* shader;
        Texture* texture;

        Vector3 baseColor;

        float metallic;
        float roughness;

        std::string textureSource;
        std::string assetSource;
    };
}
