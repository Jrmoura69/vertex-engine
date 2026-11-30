#include "RenderTarget.h"

#include "../RHI/RHI.h"

#include <iostream>

namespace Vertex
{
    RenderTarget::RenderTarget()
        : width(0),
          height(0)
    {
    }

    RenderTarget::~RenderTarget()
    {
        Destroy();
    }

    bool RenderTarget::Resize(int newWidth, int newHeight)
    {
        if (newWidth <= 0 || newHeight <= 0 || !RHI::IsReady())
        {
            return false;
        }

        if (IsValid() && newWidth == width && newHeight == height)
        {
            return true;
        }

        Destroy();

        width = newWidth;
        height = newHeight;

        RHI::Device& device = RHI::Get();

        RHI::TextureDesc desc;
        desc.format = RHI::Format::RGBA8;
        desc.width = width;
        desc.height = height;
        colorTexture = device.CreateTexture(desc);
        device.SetSampler(colorTexture, RHI::SamplerState{});

        depthBuffer = device.CreateRenderbuffer(RHI::Format::Depth24Stencil8, width, height);

        framebuffer = device.CreateFramebuffer();
        RHI::Attachment color;
        color.texture = colorTexture;
        device.AttachColor(framebuffer, 0, color);
        RHI::Attachment depth;
        depth.renderbuffer = depthBuffer;
        device.AttachDepth(framebuffer, depth, true);

        const bool complete = device.IsFramebufferComplete(framebuffer);

        if (!complete)
        {
            std::cerr << "RenderTarget: framebuffer incompleto (" << width << "x" << height << ").\n";
            Destroy();
            return false;
        }

        return true;
    }

    void RenderTarget::Destroy()
    {
        if (RHI::IsReady())
        {
            RHI::Get().DestroyFramebuffer(framebuffer);
            RHI::Get().DestroyTexture(colorTexture);
            RHI::Get().DestroyRenderbuffer(depthBuffer);
        }

        framebuffer = {};
        colorTexture = {};
        depthBuffer = {};
        width = 0;
        height = 0;
    }

    bool RenderTarget::IsValid() const
    {
        return framebuffer.IsValid();
    }

    RHI::FramebufferHandle RenderTarget::GetFramebuffer() const
    {
        return framebuffer;
    }

    RHI::TextureHandle RenderTarget::GetColorHandle() const
    {
        return colorTexture;
    }

    std::uintptr_t RenderTarget::GetColorTexture() const
    {
        return colorTexture && RHI::IsReady() ? RHI::Get().NativeTexture(colorTexture) : 0;
    }

    int RenderTarget::GetWidth() const
    {
        return width;
    }

    int RenderTarget::GetHeight() const
    {
        return height;
    }
}
