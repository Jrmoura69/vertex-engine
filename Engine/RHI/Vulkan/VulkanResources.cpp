// Backend Vulkan: texturas, renderbuffers, buffers e entrada de vertices.

#include "VulkanDevice.h"
#include "VulkanPixels.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>

namespace Vertex::RHI::Vulkan
{
    // =====================================================================
    // Formatos e imagens
    // =====================================================================

    VulkanDevice::FormatInfo VulkanDevice::GetFormatInfo(Format format) const
    {
        FormatInfo f;
        switch (format)
        {
        case Format::SRGBA8: f.format = VK_FORMAT_R8G8B8A8_SRGB; break;
        case Format::RGBA16F: f.format = VK_FORMAT_R16G16B16A16_SFLOAT; f.texelSize = 8; break;
        case Format::RG11B10F: f.format = VK_FORMAT_B10G11R11_UFLOAT_PACK32; break;
        case Format::R8: f.format = VK_FORMAT_R8_UNORM; f.texelSize = 1; break;
        case Format::Depth24: return depth24;
        case Format::Depth24Stencil8: return depth24Stencil8;
        default: f.format = VK_FORMAT_R8G8B8A8_UNORM; break;
        }
        return f;
    }

    VulkanDevice::Image* VulkanDevice::FindImage(std::uint32_t id)
    {
        auto it = images.find(id);
        return it != images.end() ? it->second.get() : nullptr;
    }

    const VulkanDevice::Image* VulkanDevice::FindImage(std::uint32_t id) const
    {
        auto it = images.find(id);
        return it != images.end() ? it->second.get() : nullptr;
    }

    VulkanDevice::Buffer* VulkanDevice::FindBuffer(BufferHandle handle)
    {
        auto it = buffers.find(handle.id);
        return it != buffers.end() ? it->second.get() : nullptr;
    }

    std::uint32_t VulkanDevice::CreateImage(TextureType type, Format format, int width, int height, int layers, bool renderbuffer)
    {
        if (width <= 0 || height <= 0) return 0;

        auto image = std::make_unique<Image>();
        image->type = type;
        image->format = format;
        image->vk = GetFormatInfo(format);
        image->width = width;
        image->height = height;
        image->layers = type == TextureType::Cube ? 6 : std::max(layers, 1);
        image->renderbuffer = renderbuffer;

        // O OpenGL pode gerar mipmaps de qualquer textura depois; no Vulkan os
        // niveis sao fixos na criacao. Cor: cadeia inteira (o sampler sem
        // mipmap le so o nivel 0). Profundidade e renderbuffer: 1 nivel.
        if (!image->vk.depth && !renderbuffer)
        {
            image->mipLevels = static_cast<int>(std::floor(std::log2(static_cast<float>(std::max(width, height))))) + 1;
        }

        VkFormatProperties props{};
        vkGetPhysicalDeviceFormatProperties(context.GetPhysicalDevice(), image->vk.format, &props);

        VkImageUsageFlags usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        if (props.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT) usage |= VK_IMAGE_USAGE_SAMPLED_BIT;
        if (image->vk.depth) usage |= VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
        else if (props.optimalTilingFeatures & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT) usage |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;

        auto imageInfo = MakeVk<VkImageCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO);
        imageInfo.flags = type == TextureType::Cube ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0;
        imageInfo.imageType = VK_IMAGE_TYPE_2D;
        imageInfo.format = image->vk.format;
        imageInfo.extent = { static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), 1 };
        imageInfo.mipLevels = static_cast<std::uint32_t>(image->mipLevels);
        imageInfo.arrayLayers = static_cast<std::uint32_t>(image->layers);
        imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
        imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
        imageInfo.usage = usage;
        imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

        VmaAllocationCreateInfo allocInfo{};
        allocInfo.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;

        VkResult r = vmaCreateImage(context.GetAllocator(), &imageInfo, &allocInfo, &image->image, &image->allocation, nullptr);
        if (r != VK_SUCCESS)
        {
            Fail("nao criou a imagem", r);
            return 0;
        }

        if (usage & VK_IMAGE_USAGE_SAMPLED_BIT)
        {
            auto viewInfo = MakeVk<VkImageViewCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO);
            viewInfo.image = image->image;
            viewInfo.viewType = type == TextureType::Cube ? VK_IMAGE_VIEW_TYPE_CUBE : type == TextureType::Texture2DArray ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D;
            viewInfo.format = image->vk.format;
            // O shader le so a profundidade (o estencil fica de fora).
            viewInfo.subresourceRange = { image->vk.depth ? static_cast<VkImageAspectFlags>(VK_IMAGE_ASPECT_DEPTH_BIT) : image->vk.aspect, 0,
                                          static_cast<std::uint32_t>(image->mipLevels), 0, static_cast<std::uint32_t>(image->layers) };
            r = vkCreateImageView(context.GetDevice(), &viewInfo, nullptr, &image->view);
            if (r != VK_SUCCESS) Fail("nao criou a vista da imagem", r);
        }

        // Sampler padrao do OpenGL para textura nova: linear e repetindo.
        SamplerState defaults;
        defaults.minFilter = Filter::LinearMipmapLinear;
        defaults.wrapU = defaults.wrapV = defaults.wrapW = Wrap::Repeat;
        image->sampler = GetSampler(defaults);

        // Layout GENERAL para sempre, comecando zerada (o driver OpenGL tambem entrega zerada).
        if (rendering) EndRendering();
        ImageBarrier(image->image, image->vk.aspect, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);

        const VkImageSubresourceRange all{ image->vk.aspect, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS };
        if (image->vk.depth)
        {
            const VkClearDepthStencilValue zero{ 1.0f, 0 };
            vkCmdClearDepthStencilImage(Cmd(), image->image, VK_IMAGE_LAYOUT_GENERAL, &zero, 1, &all);
        }
        else
        {
            const VkClearColorValue zero{};
            vkCmdClearColorImage(Cmd(), image->image, VK_IMAGE_LAYOUT_GENERAL, &zero, 1, &all);
        }
        FullBarrier();

        const std::uint32_t id = nextId++;
        images[id] = std::move(image);
        ++stats.textures;
        return id;
    }

    void VulkanDevice::DestroyImageNow(Image& image)
    {
        VkDevice device = context.GetDevice();
        for (auto& [key, view] : image.attachmentViews) vkDestroyImageView(device, view, nullptr);
        image.attachmentViews.clear();
        if (image.view) vkDestroyImageView(device, image.view, nullptr);
        if (image.image) vmaDestroyImage(context.GetAllocator(), image.image, image.allocation);
        image.view = VK_NULL_HANDLE;
        image.image = VK_NULL_HANDLE;
        image.allocation = nullptr;
        --stats.textures;
    }

    VkImageView VulkanDevice::AttachmentView(Image& image, int level, int layer)
    {
        level = std::clamp(level, 0, image.mipLevels - 1);
        const int baseLayer = std::clamp(layer, 0, image.layers - 1);
        const std::uint32_t key = (static_cast<std::uint32_t>(level) << 16) | static_cast<std::uint32_t>(baseLayer);

        auto it = image.attachmentViews.find(key);
        if (it != image.attachmentViews.end()) return it->second;

        auto viewInfo = MakeVk<VkImageViewCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO);
        viewInfo.image = image.image;
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = image.vk.format;
        viewInfo.subresourceRange = { image.vk.aspect, static_cast<std::uint32_t>(level), 1, static_cast<std::uint32_t>(baseLayer), 1 };

        VkImageView view = VK_NULL_HANDLE;
        const VkResult r = vkCreateImageView(context.GetDevice(), &viewInfo, nullptr, &view);
        if (r != VK_SUCCESS)
        {
            Fail("nao criou a vista do alvo", r);
            return VK_NULL_HANDLE;
        }

        image.attachmentViews[key] = view;
        return view;
    }

    void VulkanDevice::UploadPixels(Image& image, int level, int layer, int x, int y, int width, int height,
                                    const void* data, PixelLayout layout, PixelType type, int rowAlignment)
    {
        if (!data || width <= 0 || height <= 0) return;
        if (level < 0 || level >= image.mipLevels || layer < 0 || layer >= image.layers) return;

        const VkImageAspectFlags aspect = image.vk.depth ? static_cast<VkImageAspectFlags>(VK_IMAGE_ASPECT_DEPTH_BIT) : image.vk.aspect;
        const int texel = Pixels::TexelSize(image.vk.format, aspect);
        const std::size_t size = static_cast<std::size_t>(width) * height * texel;

        UploadSpace space = Upload(size, static_cast<std::size_t>(std::max(texel, 4)));
        if (!space.data) return;

        if (!Pixels::ConvertUpload(static_cast<const std::uint8_t*>(data), layout, type, rowAlignment, width, height, image.vk.format, aspect, space.data))
        {
            std::cerr << "Vulkan: formato de pixels nao suportado no envio.\n";
            return;
        }

        EndRendering();

        VkBufferImageCopy copy{};
        copy.bufferOffset = space.offset;
        copy.imageSubresource = { aspect, static_cast<std::uint32_t>(level), static_cast<std::uint32_t>(layer), 1 };
        copy.imageOffset = { x, y, 0 };
        copy.imageExtent = { static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), 1 };
        vkCmdCopyBufferToImage(Cmd(), space.buffer, image.image, VK_IMAGE_LAYOUT_GENERAL, 1, &copy);
        FullBarrier();
    }

    VkSampler VulkanDevice::GetSampler(const SamplerState& s)
    {
        const bool anisotropic = s.anisotropy > 1.0f && features.samplerAnisotropy;
        const std::uint64_t key =
            static_cast<std::uint64_t>(s.minFilter) | (static_cast<std::uint64_t>(s.magFilter) << 4) |
            (static_cast<std::uint64_t>(s.wrapU) << 8) | (static_cast<std::uint64_t>(s.wrapV) << 12) |
            (static_cast<std::uint64_t>(s.setWrapW ? s.wrapW : s.wrapU) << 16) | (static_cast<std::uint64_t>(s.whiteBorder) << 20) |
            (static_cast<std::uint64_t>(anisotropic ? static_cast<int>(s.anisotropy) : 0) << 24);

        auto it = samplers.find(key);
        if (it != samplers.end()) return it->second;

        auto filter = [](Filter f) { return f == Filter::Nearest ? VK_FILTER_NEAREST : VK_FILTER_LINEAR; };
        auto wrap = [](Wrap w)
        {
            switch (w)
            {
            case Wrap::Repeat: return VK_SAMPLER_ADDRESS_MODE_REPEAT;
            case Wrap::ClampToBorder: return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
            default: return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            }
        };

        auto info = MakeVk<VkSamplerCreateInfo>(VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO);
        info.magFilter = filter(s.magFilter);
        info.minFilter = filter(s.minFilter);
        info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        info.addressModeU = wrap(s.wrapU);
        info.addressModeV = wrap(s.wrapV);
        // Sem 3a direcao definida o OpenGL fica com REPEAT; cubos e pilhas sempre definem.
        info.addressModeW = s.setWrapW ? wrap(s.wrapW) : VK_SAMPLER_ADDRESS_MODE_REPEAT;
        info.anisotropyEnable = anisotropic ? VK_TRUE : VK_FALSE;
        info.maxAnisotropy = anisotropic ? std::min(s.anisotropy, properties.limits.maxSamplerAnisotropy) : 1.0f;
        info.compareEnable = VK_FALSE;
        info.minLod = 0.0f;
        // Filtro sem mipmap (Nearest/Linear) le so o nivel 0, como no OpenGL.
        info.maxLod = s.minFilter == Filter::LinearMipmapLinear ? VK_LOD_CLAMP_NONE : 0.0f;
        info.borderColor = s.whiteBorder ? VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE : VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;

        VkSampler sampler = VK_NULL_HANDLE;
        const VkResult r = vkCreateSampler(context.GetDevice(), &info, nullptr, &sampler);
        if (r != VK_SUCCESS)
        {
            Fail("nao criou o sampler", r);
            return VK_NULL_HANDLE;
        }

        samplers[key] = sampler;
        return sampler;
    }

    // =====================================================================
    // Texturas
    // =====================================================================

    TextureHandle VulkanDevice::CreateTexture(const TextureDesc& desc)
    {
        const std::uint32_t id = CreateImage(desc.type, desc.format, desc.width, desc.height, desc.layers, false);
        if (!id) return {};

        if (desc.data && desc.type != TextureType::Cube)
        {
            Image& image = *images[id];
            const std::size_t layerBytes = Pixels::RowPitch(desc.width, desc.dataLayout, desc.dataType, desc.rowAlignment) * static_cast<std::size_t>(desc.height);
            const int layers = desc.type == TextureType::Texture2DArray ? image.layers : 1;

            for (int layer = 0; layer < layers; ++layer)
            {
                UploadPixels(image, 0, layer, 0, 0, desc.width, desc.height, static_cast<const std::uint8_t*>(desc.data) + layerBytes * layer,
                             desc.dataLayout, desc.dataType, desc.rowAlignment);
            }
        }

        return TextureHandle{ id };
    }

    void VulkanDevice::UpdateTexture(TextureHandle texture, const TextureUpdate& u)
    {
        Image* image = FindImage(texture.id);
        if (!image) return;
        UploadPixels(*image, u.level, u.layer, u.x, u.y, u.width, u.height, u.data, u.layout, u.type, u.rowAlignment);
    }

    void VulkanDevice::GenerateMipmaps(TextureHandle texture)
    {
        Image* image = FindImage(texture.id);
        if (!image || image->mipLevels <= 1) return;

        EndRendering();

        VkFormatProperties props{};
        vkGetPhysicalDeviceFormatProperties(context.GetPhysicalDevice(), image->vk.format, &props);
        const VkFilter filter = (props.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;

        int width = image->width;
        int height = image->height;

        for (int level = 1; level < image->mipLevels; ++level)
        {
            const int nextWidth = std::max(width / 2, 1);
            const int nextHeight = std::max(height / 2, 1);

            VkImageBlit region{};
            region.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, static_cast<std::uint32_t>(level - 1), 0, static_cast<std::uint32_t>(image->layers) };
            region.srcOffsets[1] = { width, height, 1 };
            region.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, static_cast<std::uint32_t>(level), 0, static_cast<std::uint32_t>(image->layers) };
            region.dstOffsets[1] = { nextWidth, nextHeight, 1 };
            vkCmdBlitImage(Cmd(), image->image, VK_IMAGE_LAYOUT_GENERAL, image->image, VK_IMAGE_LAYOUT_GENERAL, 1, &region, filter);
            FullBarrier();

            width = nextWidth;
            height = nextHeight;
        }
    }

    void VulkanDevice::SetSampler(TextureHandle texture, const SamplerState& sampler)
    {
        Image* image = FindImage(texture.id);
        if (!image) return;
        if (VkSampler s = GetSampler(sampler)) image->sampler = s;
        image->mipmapped = sampler.minFilter == Filter::LinearMipmapLinear;
    }

    void VulkanDevice::DestroyTexture(TextureHandle& texture)
    {
        auto it = images.find(texture.id);
        if (it != images.end())
        {
            std::shared_ptr<Image> image(std::move(it->second));
            images.erase(it);
            const std::uint32_t generation = uiGeneration;
            Defer([this, image, generation]
            {
                // O ImGui pode ter desenhado com ela neste quadro: sai junto.
                if (image->uiTexture && uiTextureRemove && generation == uiGeneration) uiTextureRemove(image->uiTexture);
                DestroyImageNow(*image);
            });
        }
        texture = {};
    }

    std::uintptr_t VulkanDevice::NativeTexture(TextureHandle texture) const
    {
        auto* self = const_cast<VulkanDevice*>(this);
        Image* image = self->FindImage(texture.id);
        if (!image) return 0;
        if (!uiTextureAdd) return texture.id;

        if (!image->uiTexture)
        {
            // O ImGui le uma imagem 2D com o sampler dele (que usa mipmaps). Como
            // no OpenGL, textura sem mipmap mostra so o nivel 0; pilhas e cubos, a camada 0.
            VkImageView view = VK_NULL_HANDLE;
            if (image->type == TextureType::Texture2D && (image->mipmapped || image->vk.depth)) view = image->view;
            else if (!image->vk.depth) view = self->AttachmentView(*image, 0, 0);
            if (view) image->uiTexture = uiTextureAdd(view);
        }

        return image->uiTexture;
    }

    void VulkanDevice::BindTexture(unsigned int unit, TextureHandle texture)
    {
        if (unit >= static_cast<unsigned int>(TextureUnits)) return;
        // Handle 0 solta a 2D (como glBindTexture(GL_TEXTURE_2D, 0)).
        const TextureType type = texture ? GetTextureType(texture) : TextureType::Texture2D;
        units[unit][static_cast<std::size_t>(type)] = texture;
    }

    void VulkanDevice::UnbindTexture(unsigned int unit, TextureType type)
    {
        if (unit < static_cast<unsigned int>(TextureUnits)) units[unit][static_cast<std::size_t>(type)] = {};
    }

    TextureType VulkanDevice::GetTextureType(TextureHandle texture) const
    {
        const Image* image = FindImage(texture.id);
        return image ? image->type : TextureType::Texture2D;
    }

    RenderbufferHandle VulkanDevice::CreateRenderbuffer(Format format, int width, int height)
    {
        return RenderbufferHandle{ CreateImage(TextureType::Texture2D, format, width, height, 1, true) };
    }

    void VulkanDevice::DestroyRenderbuffer(RenderbufferHandle& renderbuffer)
    {
        TextureHandle asTexture{ renderbuffer.id };
        DestroyTexture(asTexture);
        renderbuffer = {};
    }

    // =====================================================================
    // Buffers
    // =====================================================================

    bool VulkanDevice::CreateBufferObject(Buffer& buffer, std::size_t size)
    {
        buffer.size = std::max<std::size_t>(size, 4);

        auto bufferInfo = MakeVk<VkBufferCreateInfo>(VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO);
        bufferInfo.size = buffer.size;
        bufferInfo.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                           VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;

        VmaAllocationCreateInfo allocInfo{};
        allocInfo.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;

        const VkResult r = vmaCreateBuffer(context.GetAllocator(), &bufferInfo, &allocInfo, &buffer.buffer, &buffer.allocation, nullptr);
        if (r != VK_SUCCESS)
        {
            Fail("nao criou o buffer", r);
            buffer.buffer = VK_NULL_HANDLE;
            return false;
        }

        // Comeca zerado (como o OpenGL com glBufferData(nullptr) na pratica).
        EndRendering();
        vkCmdFillBuffer(Cmd(), buffer.buffer, 0, VK_WHOLE_SIZE, 0);
        FullBarrier();
        return true;
    }

    BufferHandle VulkanDevice::CreateBuffer(BufferType type, std::size_t size, const void* data, BufferUsage)
    {
        auto buffer = std::make_unique<Buffer>();
        buffer->type = type;
        if (!CreateBufferObject(*buffer, size)) return {};

        const std::uint32_t id = nextId++;
        buffers[id] = std::move(buffer);
        ++stats.buffers;

        if (data && size > 0) UpdateBuffer(BufferHandle{ id }, 0, size, data);
        return BufferHandle{ id };
    }

    void VulkanDevice::ReallocateBuffer(BufferHandle handle, std::size_t size, const void* data, BufferUsage)
    {
        Buffer* buffer = FindBuffer(handle);
        if (!buffer) return;

        // O buffer velho pode estar em uso pela placa: apaga depois.
        VkBuffer old = buffer->buffer;
        VmaAllocation oldAllocation = buffer->allocation;
        VmaAllocator allocator = context.GetAllocator();
        Defer([allocator, old, oldAllocation] { vmaDestroyBuffer(allocator, old, oldAllocation); });

        if (!CreateBufferObject(*buffer, size)) return;
        if (data && size > 0) UpdateBuffer(handle, 0, size, data);
    }

    void VulkanDevice::UpdateBuffer(BufferHandle handle, std::size_t offset, std::size_t size, const void* data)
    {
        Buffer* buffer = FindBuffer(handle);
        if (!buffer || !data || size == 0) return;
        if (offset + size > buffer->size)
        {
            std::cerr << "Vulkan: UpdateBuffer passou do tamanho do buffer.\n";
            return;
        }

        UploadSpace space = Upload(size, 16);
        if (!space.data) return;
        std::memcpy(space.data, data, size);

        // A copia entra na ordem dos comandos: desenhos anteriores leem o
        // conteudo antigo, os proximos leem o novo (igual ao glBufferSubData).
        EndRendering();
        VkBufferCopy region{ space.offset, offset, size };
        vkCmdCopyBuffer(Cmd(), space.buffer, buffer->buffer, 1, &region);
        FullBarrier();
    }

    void VulkanDevice::DestroyBuffer(BufferHandle& handle)
    {
        auto it = buffers.find(handle.id);
        if (it != buffers.end())
        {
            VkBuffer buffer = it->second->buffer;
            VmaAllocation allocation = it->second->allocation;
            VmaAllocator allocator = context.GetAllocator();
            Defer([allocator, buffer, allocation] { vmaDestroyBuffer(allocator, buffer, allocation); });
            buffers.erase(it);
            --stats.buffers;
        }
        handle = {};
    }

    // =====================================================================
    // Entrada de vertices
    // =====================================================================

    std::uint32_t VulkanDevice::LayoutId(const std::vector<VertexAttribute>& attributes)
    {
        std::vector<VertexAttribute> sorted = attributes;
        std::sort(sorted.begin(), sorted.end(), [](const VertexAttribute& a, const VertexAttribute& b) { return a.location < b.location; });

        std::string key;
        for (const VertexAttribute& a : sorted)
        {
            key += std::to_string(a.location) + ',' + std::to_string(a.components) + ',' + std::to_string(static_cast<int>(a.type)) + ',' +
                   std::to_string(a.normalized) + ',' + std::to_string(a.stride) + ',' + std::to_string(a.offset) + ',' +
                   std::to_string(a.perInstance) + ';';
        }

        auto it = layoutIds.find(key);
        if (it != layoutIds.end()) return it->second;

        auto bytes = [](const VertexAttribute& a)
        {
            const int size = a.type == AttributeType::Float ? 4 : a.type == AttributeType::UInt16 ? 2 : 1;
            return static_cast<std::uint32_t>(a.components * size);
        };

        VertexLayout layout;
        layout.attributes = sorted;
        for (const VertexAttribute& a : sorted)
        {
            const std::uint32_t stride = a.stride > 0 ? static_cast<std::uint32_t>(a.stride) : bytes(a);
            if (a.perInstance)
            {
                layout.usesInstance = true;
                layout.instanceStride = stride;
            }
            else
            {
                layout.usesVertex = true;
                layout.vertexStride = stride;
            }
        }

        const std::uint32_t id = static_cast<std::uint32_t>(layouts.size());
        layouts.push_back(std::move(layout));
        layoutIds[key] = id;
        return id;
    }

    VertexInputHandle VulkanDevice::CreateVertexInput(const VertexInputDesc& desc)
    {
        VertexInput input;
        input.vertexBuffer = desc.vertexBuffer;
        input.indexBuffer = desc.indexBuffer;
        input.instanceBuffer = desc.instanceBuffer;
        for (int i = 0; i < desc.attributeCount; ++i) input.attributes.push_back(desc.attributes[i]);
        input.layout = LayoutId(input.attributes);

        const std::uint32_t id = nextId++;
        inputs[id] = std::move(input);
        return VertexInputHandle{ id };
    }

    void VulkanDevice::SetInstanceAttributes(VertexInputHandle handle, BufferHandle buffer, const VertexAttribute* attributes, int count, std::size_t byteOffset)
    {
        auto it = inputs.find(handle.id);
        if (it == inputs.end()) return;
        VertexInput& input = it->second;

        for (int i = 0; i < count; ++i)
        {
            VertexAttribute a = attributes[i];
            a.perInstance = true;
            auto existing = std::find_if(input.attributes.begin(), input.attributes.end(), [&](const VertexAttribute& b) { return b.location == a.location; });
            if (existing != input.attributes.end()) *existing = a;
            else input.attributes.push_back(a);
        }

        input.instanceBuffer = buffer;
        input.instanceOffset = byteOffset;
        input.layout = LayoutId(input.attributes);
        currentInput = handle;   // como o OpenGL: a entrada fica ligada
    }

    void VulkanDevice::DestroyVertexInput(VertexInputHandle& input)
    {
        if (input)
        {
            inputs.erase(input.id);
            if (currentInput == input) currentInput = {};
        }
        input = {};
    }
}
