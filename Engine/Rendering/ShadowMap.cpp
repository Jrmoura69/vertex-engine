#include "ShadowMap.h"

#include "../RHI/RHI.h"
#include "../Renderer/DirectionalLight.h"

#include <cmath>
#include <iostream>

namespace Vertex
{
    ShadowMap::ShadowMap()
        : width(0),
          height(0),
          coverageCenter(0.0f, 0.0f, 0.0f),
          coverageRadius(15.0f),
          lightSpaceMatrix(Matrix4::Identity())
    {
    }

    ShadowMap::~ShadowMap()
    {
        Destroy();
    }

    bool ShadowMap::Initialize(int newWidth, int newHeight)
    {
        if (newWidth <= 0 || newHeight <= 0)
        {
            return false;
        }

        Destroy();

        if (!RHI::IsReady())
        {
            std::cerr << "ShadowMap: o dispositivo grafico nao foi criado.\n";
            return false;
        }

        width = newWidth;
        height = newHeight;

        RHI::Device& device = RHI::Get();
        framebuffer = device.CreateFramebuffer();

        RHI::TextureDesc desc;
        desc.format = RHI::Format::Depth24;
        desc.width = width;
        desc.height = height;
        depthTexture = device.CreateTexture(desc);

        if (!framebuffer || !depthTexture)
        {
            std::cerr << "ShadowMap: falha ao criar Framebuffer ou Depth Texture.\n";
            Destroy();
            return false;
        }

        // Fora do mapa = profundidade maxima = sem sombra.
        RHI::SamplerState sampler;
        sampler.minFilter = sampler.magFilter = RHI::Filter::Nearest;
        sampler.wrapU = sampler.wrapV = RHI::Wrap::ClampToBorder;
        sampler.whiteBorder = true;
        device.SetSampler(depthTexture, sampler);

        RHI::Attachment depth;
        depth.texture = depthTexture;
        device.AttachDepth(framebuffer, depth);

        // So profundidade, sem cor.
        device.SetColorTargets(framebuffer, 0);

        unsigned int status = 0;
        const bool complete = device.IsFramebufferComplete(framebuffer, &status);

        if (!complete)
        {
            std::cerr << "ShadowMap: Framebuffer incompleto (0x"
                      << std::hex << status << std::dec << ").\n";
            Destroy();
            return false;
        }

        std::cout << "ShadowMap inicializado: " << width << "x" << height << "\n";

        return true;
    }

    void ShadowMap::Destroy()
    {
        if (RHI::IsReady())
        {
            RHI::Get().DestroyTexture(depthTexture);
            RHI::Get().DestroyFramebuffer(framebuffer);
        }

        framebuffer = {};
        depthTexture = {};
        width = 0;
        height = 0;
    }

    void ShadowMap::BindForWriting()
    {
        if (IsValid())
        {
            RHI::Get().BindFramebuffer(framebuffer);
        }
    }

    void ShadowMap::Unbind()
    {
        if (RHI::IsReady())
        {
            RHI::Get().BindFramebuffer({});
        }
    }

    void ShadowMap::BindForReading(unsigned int textureUnit)
    {
        if (IsValid())
        {
            RHI::Get().BindTexture(textureUnit, depthTexture);
        }
    }

    void ShadowMap::UnbindFromReading(unsigned int textureUnit)
    {
        if (RHI::IsReady())
        {
            RHI::Get().UnbindTexture(textureUnit);
        }
    }

    void ShadowMap::SetCoverage(const Vector3& center, float radius)
    {
        coverageCenter = center;
        coverageRadius = radius > 0.1f ? radius : 0.1f;
    }

    void ShadowMap::SetStabilized(bool value, float depth)
    {
        stabilized = value;
        extraDepth = depth > 0.0f ? depth : 0.0f;
    }

    void ShadowMap::UpdateLightMatrix(const DirectionalLight& light)
    {
        Vector3 direction = light.GetDirection().Normalized();

        if (direction.LengthSquared() == 0.0f)
        {
            direction = Vector3(0.0f, -1.0f, 0.0f);
        }

        Vector3 center = coverageCenter;

        if (stabilized && width > 0)
        {
            // Move o centro em passos de 1 texel, medidos no plano da luz.
            const Matrix4 rotation = Matrix4::LookAt(Vector3(0.0f, 0.0f, 0.0f), direction, Vector3::Up());
            Vector3 local = rotation.TransformPoint(center);
            const float texel = coverageRadius * 2.0f / static_cast<float>(width);
            local.x = std::floor(local.x / texel) * texel;
            local.y = std::floor(local.y / texel) * texel;
            center = rotation.Inverse().TransformPoint(local);
        }

        // A luz VIAJA na direcao 'direction', entao a camera da luz fica
        // "atras" do centro, no sentido oposto, olhando para ele.
        const float distance = coverageRadius * 2.0f + extraDepth;
        const Vector3 eye = center - direction * distance;

        const Matrix4 view = Matrix4::LookAt(eye, center, Vector3::Up());

        const Matrix4 projection = Matrix4::Orthographic(
            -coverageRadius, coverageRadius,
            -coverageRadius, coverageRadius,
            0.1f, distance + coverageRadius * 2.0f
        );

        lightSpaceMatrix = projection * view;
    }

    bool ShadowMap::IsValid() const
    {
        return framebuffer.IsValid() && depthTexture.IsValid();
    }

    RHI::FramebufferHandle ShadowMap::GetFramebuffer() const
    {
        return framebuffer;
    }

    RHI::TextureHandle ShadowMap::GetDepthTexture() const
    {
        return depthTexture;
    }

    int ShadowMap::GetWidth() const
    {
        return width;
    }

    int ShadowMap::GetHeight() const
    {
        return height;
    }

    const Matrix4& ShadowMap::GetLightSpaceMatrix() const
    {
        return lightSpaceMatrix;
    }
}
