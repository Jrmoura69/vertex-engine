#pragma once

#include "../RHI/RHI.h"

#include "../Math/Matrix4.h"
#include "../Math/Vector3.h"

namespace Vertex
{
    class DirectionalLight;

    /*
        Mapa de sombras para a luz direcional.

        A "camera da luz" e ortografica e cobre uma esfera de raio
        'radius' em volta de 'center'. Objetos fora dessa area nao
        projetam/recebem sombra. Ajuste com SetCoverage().
    */
    class ShadowMap
    {
    public:
        ShadowMap();
        ~ShadowMap();

        ShadowMap(const ShadowMap&) = delete;
        ShadowMap& operator=(const ShadowMap&) = delete;

        bool Initialize(
            int width = 2048,
            int height = 2048
        );

        void Destroy();

        void BindForWriting();

        void Unbind();

        void BindForReading(unsigned int textureUnit = 1);

        void UnbindFromReading(unsigned int textureUnit = 1);

        void SetCoverage(const Vector3& center, float radius);

        // Cascatas: alinha o centro aos texels (a sombra nao "treme" quando
        // a camera anda) e alcanca objetos ate 'extraDepth' metros alem
        // da esfera, na direcao do sol (predios, arvores altas).
        void SetStabilized(bool stabilized, float extraDepth = 0.0f);
        float GetCoverageRadius() const { return coverageRadius; }

        void UpdateLightMatrix(const DirectionalLight& light);

        bool IsValid() const;

        RHI::FramebufferHandle GetFramebuffer() const;

        RHI::TextureHandle GetDepthTexture() const;

        int GetWidth() const;

        int GetHeight() const;

        const Matrix4& GetLightSpaceMatrix() const;

    private:
        RHI::FramebufferHandle framebuffer;
        RHI::TextureHandle depthTexture;

        int width;
        int height;

        Vector3 coverageCenter;
        float coverageRadius;
        bool stabilized = false;
        float extraDepth = 0.0f;

        Matrix4 lightSpaceMatrix;
    };
}
