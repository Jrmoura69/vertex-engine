#pragma once

// Conversao de pixels entre o que a engine entrega/pede (layout e tipo no
// estilo OpenGL) e o formato das imagens do Vulkan. So CPU; usado no envio
// de texturas e no ReadPixels.

#include "../RHI.h"

#include <volk.h>

#include <cstdint>

namespace Vertex::RHI::Vulkan::Pixels
{
    float HalfToFloat(std::uint16_t half);
    std::uint16_t FloatToHalf(float value);

    // Bytes por pixel da imagem (aspecto de profundidade: 4).
    int TexelSize(VkFormat format, VkImageAspectFlags aspect);

    // Bytes de uma linha enviada/lida, com o alinhamento do OpenGL.
    std::size_t RowPitch(int width, PixelLayout layout, PixelType type, int rowAlignment);

    // Pixels da engine -> formato da imagem ('dst' tem width*height*TexelSize).
    // Devolve false se a combinacao nao existe.
    bool ConvertUpload(const std::uint8_t* src, PixelLayout layout, PixelType type, int rowAlignment, int width, int height,
                       VkFormat format, VkImageAspectFlags aspect, std::uint8_t* dst);

    // Imagem (linhas na ordem da memoria) -> pedido da engine.
    // flipped: a imagem e a tela (linha 0 em cima), a engine quer de baixo para cima.
    void ConvertRead(const std::uint8_t* src, VkFormat format, VkImageAspectFlags aspect, int width, int height, bool flipped,
                     PixelLayout layout, PixelType type, std::uint8_t* out, int rowAlignment);
}
