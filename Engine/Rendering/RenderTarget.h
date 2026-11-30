#pragma once

#include <cstdint>
#include "../RHI/RHI.h"

namespace Vertex
{
    /*
        Imagem onde o Renderer pode desenhar em vez da janela
        (framebuffer da RHI): cor RGBA + profundidade.

        O editor desenha a cena num RenderTarget e mostra a imagem
        dentro de um painel do ImGui:

            target.Resize(largura, altura);
            renderer.SetRenderTarget(&target);
            renderer.BeginFrame(cor);
            scene.Render(renderer);
            renderer.SetRenderTarget(nullptr);    // volta para a janela

            ImGui::Image(target.GetColorTexture(), tamanho, {0, 1}, {1, 0});
    */
    class RenderTarget
    {
    public:
        RenderTarget();
        ~RenderTarget();

        RenderTarget(const RenderTarget&) = delete;
        RenderTarget& operator=(const RenderTarget&) = delete;

        // Cria ou recria com outro tamanho. Mesmo tamanho = nao faz nada.
        bool Resize(int width, int height);

        void Destroy();

        bool IsValid() const;

        RHI::FramebufferHandle GetFramebuffer() const;
        RHI::TextureHandle GetColorHandle() const;
        // Numero da cor para a interface do editor (ImGui::Image).
        std::uintptr_t GetColorTexture() const;   // id para o ImGui (64 bits no Vulkan)

        int GetWidth() const;
        int GetHeight() const;

    private:
        RHI::FramebufferHandle framebuffer;
        RHI::TextureHandle colorTexture;
        RHI::RenderbufferHandle depthBuffer;
        int width;
        int height;
    };
}
