#include "VulkanPixels.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace Vertex::RHI::Vulkan::Pixels
{
    float HalfToFloat(std::uint16_t h)
    {
        const std::uint32_t sign = static_cast<std::uint32_t>(h & 0x8000u) << 16;
        std::uint32_t exponent = (h >> 10) & 0x1Fu;
        std::uint32_t mantissa = h & 0x3FFu;
        std::uint32_t bits = 0;

        if (exponent == 0)
        {
            if (mantissa != 0)
            {
                // Subnormal: normaliza.
                exponent = 127 - 15 + 1;
                while ((mantissa & 0x400u) == 0)
                {
                    mantissa <<= 1;
                    --exponent;
                }
                mantissa &= 0x3FFu;
                bits = sign | (exponent << 23) | (mantissa << 13);
            }
            else
            {
                bits = sign;
            }
        }
        else if (exponent == 31)
        {
            bits = sign | 0x7F800000u | (mantissa << 13);
        }
        else
        {
            bits = sign | ((exponent + 127 - 15) << 23) | (mantissa << 13);
        }

        float value = 0.0f;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    std::uint16_t FloatToHalf(float value)
    {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof(bits));

        const std::uint32_t sign = (bits >> 16) & 0x8000u;
        const std::int32_t exponent = static_cast<std::int32_t>((bits >> 23) & 0xFFu) - 127 + 15;
        std::uint32_t mantissa = bits & 0x7FFFFFu;

        if (((bits >> 23) & 0xFFu) == 0xFFu)
        {
            return static_cast<std::uint16_t>(sign | 0x7C00u | (mantissa ? 0x200u : 0u));   // Inf / NaN
        }

        if (exponent >= 31)
        {
            return static_cast<std::uint16_t>(sign | 0x7C00u);   // grande demais: infinito
        }

        if (exponent <= 0)
        {
            if (exponent < -10) return static_cast<std::uint16_t>(sign);
            mantissa |= 0x800000u;
            const int shift = 14 - exponent;
            std::uint32_t half = mantissa >> shift;
            // Arredonda para o par mais proximo.
            const std::uint32_t rest = mantissa & ((1u << shift) - 1u);
            const std::uint32_t middle = 1u << (shift - 1);
            if (rest > middle || (rest == middle && (half & 1u))) ++half;
            return static_cast<std::uint16_t>(sign | half);
        }

        std::uint32_t half = sign | (static_cast<std::uint32_t>(exponent) << 10) | (mantissa >> 13);
        const std::uint32_t rest = mantissa & 0x1FFFu;
        if (rest > 0x1000u || (rest == 0x1000u && (half & 1u))) ++half;
        return static_cast<std::uint16_t>(half);
    }

    namespace
    {
        int Components(PixelLayout layout)
        {
            switch (layout)
            {
            case PixelLayout::RGB: return 3;
            case PixelLayout::Red: return 1;
            case PixelLayout::Depth: return 1;
            default: return 4;
            }
        }

        int TypeBytes(PixelType type)
        {
            switch (type)
            {
            case PixelType::HalfFloat: return 2;
            case PixelType::Float: return 4;
            default: return 1;
            }
        }

        bool IsDepth(VkImageAspectFlags aspect) { return (aspect & VK_IMAGE_ASPECT_DEPTH_BIT) != 0; }

        // 11 e 10 bits sem sinal (formato B10G11R11) a partir do half.
        std::uint32_t PackSmallFloat(float v, int mantissaBits)
        {
            if (!(v > 0.0f)) return 0;
            const std::uint16_t half = FloatToHalf(v);
            const int shift = 10 - mantissaBits;
            return static_cast<std::uint32_t>(half >> shift);
        }

        float UnpackSmallFloat(std::uint32_t bits, int mantissaBits)
        {
            const int shift = 10 - mantissaBits;
            return HalfToFloat(static_cast<std::uint16_t>(bits << shift));
        }

        void ReadTexel(const std::uint8_t* p, VkFormat format, VkImageAspectFlags aspect, float out[4])
        {
            out[0] = out[1] = out[2] = 0.0f;
            out[3] = 1.0f;

            if (IsDepth(aspect))
            {
                if (format == VK_FORMAT_D32_SFLOAT || format == VK_FORMAT_D32_SFLOAT_S8_UINT)
                {
                    std::memcpy(&out[0], p, 4);
                }
                else
                {
                    std::uint32_t v = 0;
                    std::memcpy(&v, p, 4);
                    out[0] = static_cast<float>(v & 0xFFFFFFu) / 16777215.0f;
                }
                return;
            }

            switch (format)
            {
            case VK_FORMAT_R8G8B8A8_UNORM:
            case VK_FORMAT_R8G8B8A8_SRGB:
                for (int i = 0; i < 4; ++i) out[i] = p[i] / 255.0f;
                break;
            case VK_FORMAT_B8G8R8A8_UNORM:
            case VK_FORMAT_B8G8R8A8_SRGB:
                out[0] = p[2] / 255.0f;
                out[1] = p[1] / 255.0f;
                out[2] = p[0] / 255.0f;
                out[3] = p[3] / 255.0f;
                break;
            case VK_FORMAT_R8_UNORM:
                out[0] = p[0] / 255.0f;
                break;
            case VK_FORMAT_R16G16B16A16_SFLOAT:
                for (int i = 0; i < 4; ++i)
                {
                    std::uint16_t h = 0;
                    std::memcpy(&h, p + i * 2, 2);
                    out[i] = HalfToFloat(h);
                }
                break;
            case VK_FORMAT_B10G11R11_UFLOAT_PACK32:
            {
                std::uint32_t v = 0;
                std::memcpy(&v, p, 4);
                out[0] = UnpackSmallFloat(v & 0x7FFu, 6);
                out[1] = UnpackSmallFloat((v >> 11) & 0x7FFu, 6);
                out[2] = UnpackSmallFloat((v >> 22) & 0x3FFu, 5);
                break;
            }
            default:
                break;
            }
        }

        void WriteTexel(std::uint8_t* p, VkFormat format, VkImageAspectFlags aspect, const float in[4])
        {
            auto unorm = [](float v) { return static_cast<std::uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };

            if (IsDepth(aspect))
            {
                if (format == VK_FORMAT_D32_SFLOAT || format == VK_FORMAT_D32_SFLOAT_S8_UINT)
                {
                    std::memcpy(p, &in[0], 4);
                }
                else
                {
                    const std::uint32_t v = static_cast<std::uint32_t>(std::clamp(in[0], 0.0f, 1.0f) * 16777215.0f + 0.5f);
                    std::memcpy(p, &v, 4);
                }
                return;
            }

            switch (format)
            {
            case VK_FORMAT_R8G8B8A8_UNORM:
            case VK_FORMAT_R8G8B8A8_SRGB:
                for (int i = 0; i < 4; ++i) p[i] = unorm(in[i]);
                break;
            case VK_FORMAT_R8_UNORM:
                p[0] = unorm(in[0]);
                break;
            case VK_FORMAT_R16G16B16A16_SFLOAT:
                for (int i = 0; i < 4; ++i)
                {
                    const std::uint16_t h = FloatToHalf(in[i]);
                    std::memcpy(p + i * 2, &h, 2);
                }
                break;
            case VK_FORMAT_B10G11R11_UFLOAT_PACK32:
            {
                const std::uint32_t v = PackSmallFloat(in[0], 6) | (PackSmallFloat(in[1], 6) << 11) | (PackSmallFloat(in[2], 5) << 22);
                std::memcpy(p, &v, 4);
                break;
            }
            default:
                break;
            }
        }

        float ReadComponent(const std::uint8_t* p, PixelType type)
        {
            switch (type)
            {
            case PixelType::HalfFloat:
            {
                std::uint16_t h = 0;
                std::memcpy(&h, p, 2);
                return HalfToFloat(h);
            }
            case PixelType::Float:
            {
                float f = 0.0f;
                std::memcpy(&f, p, 4);
                return f;
            }
            default:
                return p[0] / 255.0f;
            }
        }

        void WriteComponent(std::uint8_t* p, PixelType type, float v)
        {
            switch (type)
            {
            case PixelType::HalfFloat:
            {
                const std::uint16_t h = FloatToHalf(v);
                std::memcpy(p, &h, 2);
                break;
            }
            case PixelType::Float:
                std::memcpy(p, &v, 4);
                break;
            default:
                p[0] = static_cast<std::uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
                break;
            }
        }
    }

    int TexelSize(VkFormat format, VkImageAspectFlags aspect)
    {
        if (IsDepth(aspect)) return 4;

        switch (format)
        {
        case VK_FORMAT_R8_UNORM: return 1;
        case VK_FORMAT_R16G16B16A16_SFLOAT: return 8;
        default: return 4;
        }
    }

    std::size_t RowPitch(int width, PixelLayout layout, PixelType type, int rowAlignment)
    {
        const std::size_t raw = static_cast<std::size_t>(width) * Components(layout) * TypeBytes(type);
        const std::size_t align = static_cast<std::size_t>(std::max(rowAlignment, 1));
        return (raw + align - 1) / align * align;
    }

    bool ConvertUpload(const std::uint8_t* src, PixelLayout layout, PixelType type, int rowAlignment, int width, int height,
                       VkFormat format, VkImageAspectFlags aspect, std::uint8_t* dst)
    {
        const int texel = TexelSize(format, aspect);
        const std::size_t pitch = RowPitch(width, layout, type, rowAlignment);
        const std::size_t dstPitch = static_cast<std::size_t>(width) * texel;

        // Caminho direto: bytes iguais.
        const bool same =
            (type == PixelType::UByte && layout == PixelLayout::RGBA && (format == VK_FORMAT_R8G8B8A8_UNORM || format == VK_FORMAT_R8G8B8A8_SRGB)) ||
            (type == PixelType::UByte && layout == PixelLayout::Red && format == VK_FORMAT_R8_UNORM) ||
            (type == PixelType::HalfFloat && layout == PixelLayout::RGBA && format == VK_FORMAT_R16G16B16A16_SFLOAT);

        if (same)
        {
            for (int y = 0; y < height; ++y) std::memcpy(dst + y * dstPitch, src + y * pitch, dstPitch);
            return true;
        }

        // UByte RGB -> RGBA8 sem passar por float (exato).
        if (type == PixelType::UByte && layout == PixelLayout::RGB && (format == VK_FORMAT_R8G8B8A8_UNORM || format == VK_FORMAT_R8G8B8A8_SRGB))
        {
            for (int y = 0; y < height; ++y)
            {
                const std::uint8_t* s = src + y * pitch;
                std::uint8_t* d = dst + y * dstPitch;
                for (int x = 0; x < width; ++x)
                {
                    d[x * 4 + 0] = s[x * 3 + 0];
                    d[x * 4 + 1] = s[x * 3 + 1];
                    d[x * 4 + 2] = s[x * 3 + 2];
                    d[x * 4 + 3] = 255;
                }
            }
            return true;
        }

        const int components = Components(layout);
        const int bytes = TypeBytes(type);

        for (int y = 0; y < height; ++y)
        {
            const std::uint8_t* s = src + y * pitch;
            std::uint8_t* d = dst + y * dstPitch;
            for (int x = 0; x < width; ++x)
            {
                float rgba[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
                for (int c = 0; c < components; ++c) rgba[c] = ReadComponent(s + (x * components + c) * bytes, type);
                WriteTexel(d + x * texel, format, aspect, rgba);
            }
        }

        return true;
    }

    void ConvertRead(const std::uint8_t* src, VkFormat format, VkImageAspectFlags aspect, int width, int height, bool flipped,
                     PixelLayout layout, PixelType type, std::uint8_t* out, int rowAlignment)
    {
        const int texel = TexelSize(format, aspect);
        const std::size_t srcPitch = static_cast<std::size_t>(width) * texel;
        const std::size_t pitch = RowPitch(width, layout, type, rowAlignment);
        const int components = Components(layout);
        const int bytes = TypeBytes(type);

        const bool direct = !IsDepth(aspect) && type == PixelType::UByte && layout == PixelLayout::RGBA &&
                            (format == VK_FORMAT_R8G8B8A8_UNORM || format == VK_FORMAT_R8G8B8A8_SRGB);

        for (int y = 0; y < height; ++y)
        {
            const std::uint8_t* s = src + static_cast<std::size_t>(flipped ? height - 1 - y : y) * srcPitch;
            std::uint8_t* d = out + y * pitch;

            if (direct)
            {
                std::memcpy(d, s, srcPitch);
                continue;
            }

            for (int x = 0; x < width; ++x)
            {
                float rgba[4];
                ReadTexel(s + x * texel, format, aspect, rgba);
                for (int c = 0; c < components; ++c) WriteComponent(d + (x * components + c) * bytes, type, rgba[c]);
            }
        }
    }
}
