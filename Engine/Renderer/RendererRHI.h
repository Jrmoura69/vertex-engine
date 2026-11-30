#pragma once

// Atalhos da RHI para os arquivos do Renderer (so .cpp do renderizador).

#include "../RHI/RHI.h"

namespace RHI = Vertex::RHI;

namespace
{
    inline RHI::Device& GPU()
    {
        return RHI::Get();
    }

    inline RHI::Attachment TextureAttachment(RHI::TextureHandle texture, int layer = -1, int level = 0)
    {
        RHI::Attachment a;
        a.texture = texture;
        a.layer = layer;
        a.level = level;
        return a;
    }

    // Textura 2D sem pixels (alvo de desenho), com filtro e bordas presas.
    inline RHI::TextureHandle CreateTargetTexture(RHI::Format format, int width, int height, RHI::Filter minFilter, RHI::Filter magFilter,
                                                  RHI::Wrap wrapU = RHI::Wrap::ClampToEdge, RHI::Wrap wrapV = RHI::Wrap::ClampToEdge)
    {
        RHI::TextureDesc desc;
        desc.format = format;
        desc.width = width;
        desc.height = height;
        const RHI::TextureHandle texture = GPU().CreateTexture(desc);

        RHI::SamplerState sampler;
        sampler.minFilter = minFilter;
        sampler.magFilter = magFilter;
        sampler.wrapU = wrapU;
        sampler.wrapV = wrapV;
        GPU().SetSampler(texture, sampler);
        return texture;
    }
}
