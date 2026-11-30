// Backend Vulkan da RHI: quadros, tela (swapchain), rendering, framebuffers e
// desenho. Recursos em VulkanResources.cpp; programas e pipelines em
// VulkanPrograms.cpp. Explicacao geral em VulkanDevice.h.

#include "VulkanDevice.h"
#include "VulkanPixels.h"
#include "../RHIBackends.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iostream>

namespace Vertex::RHI
{
    std::unique_ptr<Device> CreateVulkanDevice(SDL_Window* window, std::string& error)
    {
        auto device = std::make_unique<Vulkan::VulkanDevice>();

        if (!device->Initialize(window, error))
        {
            return nullptr;
        }

        return device;
    }
}

namespace Vertex::RHI::Vulkan
{
    namespace
    {
        constexpr unsigned int ErrorVulkan = 0x10000u;   // PopError: 0x10000 | -VkResult
    }

    // =====================================================================
    // Criacao e destruicao
    // =====================================================================

    bool VulkanDevice::Initialize(SDL_Window* targetWindow, std::string& error)
    {
        window = targetWindow;

        ContextOptions options;
        options.window = window;
        const char* validation = std::getenv("VERTEX_VULKAN_VALIDATION");
        options.validation = validation && validation[0] == '1';

        if (!context.Create(options, error))
        {
            return false;
        }

        vkGetPhysicalDeviceProperties(context.GetPhysicalDevice(), &properties);
        vkGetPhysicalDeviceFeatures(context.GetPhysicalDevice(), &features);

        // Profundidade: D24 quando a placa tem (igual ao OpenGL); senao D32.
        auto supports = [&](VkFormat format, VkFormatFeatureFlags needed)
        {
            VkFormatProperties props{};
            vkGetPhysicalDeviceFormatProperties(context.GetPhysicalDevice(), format, &props);
            return (props.optimalTilingFeatures & needed) == needed;
        };

        const VkFormatFeatureFlags depthNeeds = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT |
                                                VK_FORMAT_FEATURE_TRANSFER_SRC_BIT | VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
        depth24.depth = true;
        depth24.aspect = VK_IMAGE_ASPECT_DEPTH_BIT;
        depth24.texelSize = 4;
        depth24.format = supports(VK_FORMAT_X8_D24_UNORM_PACK32, depthNeeds) ? VK_FORMAT_X8_D24_UNORM_PACK32 : VK_FORMAT_D32_SFLOAT;

        depth24Stencil8.depth = true;
        depth24Stencil8.stencil = true;
        depth24Stencil8.aspect = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
        depth24Stencil8.texelSize = 4;
        depth24Stencil8.format = supports(VK_FORMAT_D24_UNORM_S8_UINT, VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT)
                                     ? VK_FORMAT_D24_UNORM_S8_UINT
                                     : VK_FORMAT_D32_SFLOAT_S8_UINT;

        info.version = "Vulkan " + VersionText(properties.apiVersion);
        info.device = std::string(properties.deviceName) + " (" + context.GetInfo().deviceType + ")";
        info.maxTextureUnits = TextureUnits;
        info.maxCombinedTextureUnits = TextureUnits;
        info.maxTextureSize = static_cast<int>(properties.limits.maxImageDimension2D);
        info.maxAnisotropy = features.samplerAnisotropy ? properties.limits.maxSamplerAnisotropy : 1.0f;

        VkDevice device = context.GetDevice();

        auto cacheInfo = MakeVk<VkPipelineCacheCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO);
        vkCreatePipelineCache(device, &cacheInfo, nullptr, &pipelineCache);

        for (Frame& frame : frames)
        {
            auto poolInfo = MakeVk<VkCommandPoolCreateInfo>(VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO);
            poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
            poolInfo.queueFamilyIndex = context.GetInfo().queueFamily;

            auto allocInfo = MakeVk<VkCommandBufferAllocateInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO);
            allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            allocInfo.commandBufferCount = 1;

            auto fenceInfo = MakeVk<VkFenceCreateInfo>(VK_STRUCTURE_TYPE_FENCE_CREATE_INFO);
            fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;   // "livre": PrepareFrame espera e zera
            auto semaphoreInfo = MakeVk<VkSemaphoreCreateInfo>(VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO);

            if (vkCreateCommandPool(device, &poolInfo, nullptr, &frame.pool) != VK_SUCCESS ||
                (allocInfo.commandPool = frame.pool, vkAllocateCommandBuffers(device, &allocInfo, &frame.commands)) != VK_SUCCESS ||
                vkCreateFence(device, &fenceInfo, nullptr, &frame.fence) != VK_SUCCESS ||
                vkCreateSemaphore(device, &semaphoreInfo, nullptr, &frame.imageAcquired) != VK_SUCCESS)
            {
                error = "nao criou os comandos do Vulkan";
                return false;
            }
        }

        layouts.emplace_back();   // layout 0: sem vertices
        layoutIds[""] = 0;

        frameIndex = 0;
        PrepareFrame(frames[0]);
        BeginCommands();

        if (context.GetSurface() && !CreateSwapchain(error))
        {
            return false;
        }

        // Texturas pretas para samplers sem textura (o OpenGL le (0, 0, 0, 1)).
        const std::uint8_t black[4] = { 0, 0, 0, 255 };
        dummy2D = CreateImage(TextureType::Texture2D, Format::RGBA8, 1, 1, 1, false);
        dummyArray = CreateImage(TextureType::Texture2DArray, Format::RGBA8, 1, 1, 1, false);
        dummyCube = CreateImage(TextureType::Cube, Format::RGBA8, 1, 1, 6, false);

        if (!dummy2D || !dummyArray || !dummyCube)
        {
            error = "nao criou as texturas basicas";
            return false;
        }

        UploadPixels(*images[dummy2D], 0, 0, 0, 0, 1, 1, black, PixelLayout::RGBA, PixelType::UByte, 4);
        UploadPixels(*images[dummyArray], 0, 0, 0, 0, 1, 1, black, PixelLayout::RGBA, PixelType::UByte, 4);
        for (int face = 0; face < 6; ++face)
        {
            UploadPixels(*images[dummyCube], 0, face, 0, 0, 1, 1, black, PixelLayout::RGBA, PixelType::UByte, 4);
        }

        const float defaults[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
        defaultAttribute = CreateBuffer(BufferType::Vertex, sizeof(defaults), defaults, BufferUsage::Static);

        int width = 0, height = 0;
        GetDrawableSize(width, height);
        viewport[2] = width;
        viewport[3] = height;
        return true;
    }

    VulkanDevice::~VulkanDevice()
    {
        VkDevice device = context.GetDevice();

        if (!device)
        {
            return;
        }

        if (recording)
        {
            EndRendering();
            vkEndCommandBuffer(Cmd());
            recording = false;
        }

        vkDeviceWaitIdle(device);

        for (Frame& frame : frames)
        {
            for (auto& fn : frame.deletions) fn();
            frame.deletions.clear();
        }

        for (auto& [id, program] : programs) DestroyProgramNow(*program);
        programs.clear();

        for (auto& [key, pipeline] : pipelines) vkDestroyPipeline(device, pipeline, nullptr);
        pipelines.clear();

        DestroySwapchainResources(false);
        if (swapchain) vkDestroySwapchainKHR(device, swapchain, nullptr);
        swapchain = VK_NULL_HANDLE;

        for (auto& [id, image] : images) DestroyImageNow(*image);
        images.clear();

        for (auto& [id, buffer] : buffers)
        {
            vmaDestroyBuffer(context.GetAllocator(), buffer->buffer, buffer->allocation);
        }
        buffers.clear();

        for (auto& [key, sampler] : samplers) vkDestroySampler(device, sampler, nullptr);
        samplers.clear();

        for (Frame& frame : frames)
        {
            for (UploadChunk& chunk : frame.chunks) vmaDestroyBuffer(context.GetAllocator(), chunk.buffer, chunk.allocation);
            for (VkDescriptorPool pool : frame.descriptorPools) vkDestroyDescriptorPool(device, pool, nullptr);
            if (frame.imageAcquired) vkDestroySemaphore(device, frame.imageAcquired, nullptr);
            if (frame.fence) vkDestroyFence(device, frame.fence, nullptr);
            if (frame.pool) vkDestroyCommandPool(device, frame.pool, nullptr);
        }

        if (pipelineCache) vkDestroyPipelineCache(device, pipelineCache, nullptr);
        context.Destroy();
    }

    // =====================================================================
    // Quadros
    // =====================================================================

    void VulkanDevice::Fail(const char* what, VkResult result)
    {
        std::cerr << "Vulkan: " << what << " (codigo " << static_cast<int>(result) << ")\n";
        errors.push_back(ErrorVulkan | static_cast<unsigned int>(-static_cast<int>(result)));
        if (errors.size() > 64) errors.pop_front();
    }

    unsigned int VulkanDevice::PopError()
    {
        if (errors.empty()) return 0;
        const unsigned int code = errors.front();
        errors.pop_front();
        return code;
    }

    void VulkanDevice::BeginCommands()
    {
        auto begin = MakeVk<VkCommandBufferBeginInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO);
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(Cmd(), &begin);
        recording = true;
        boundPipeline = VK_NULL_HANDLE;
    }

    void VulkanDevice::Defer(std::function<void()> fn)
    {
        frames[frameIndex].deletions.push_back(std::move(fn));
    }

    void VulkanDevice::FullBarrier()
    {
        auto barrier = MakeVk<VkMemoryBarrier2>(VK_STRUCTURE_TYPE_MEMORY_BARRIER_2);
        barrier.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        barrier.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
        barrier.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        barrier.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;

        auto dependency = MakeVk<VkDependencyInfo>(VK_STRUCTURE_TYPE_DEPENDENCY_INFO);
        dependency.memoryBarrierCount = 1;
        dependency.pMemoryBarriers = &barrier;
        vkCmdPipelineBarrier2(Cmd(), &dependency);
    }

    void VulkanDevice::HostReadBarrier()
    {
        auto barrier = MakeVk<VkMemoryBarrier2>(VK_STRUCTURE_TYPE_MEMORY_BARRIER_2);
        barrier.srcStageMask = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
        barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        barrier.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
        barrier.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;

        auto dependency = MakeVk<VkDependencyInfo>(VK_STRUCTURE_TYPE_DEPENDENCY_INFO);
        dependency.memoryBarrierCount = 1;
        dependency.pMemoryBarriers = &barrier;
        vkCmdPipelineBarrier2(Cmd(), &dependency);
    }

    void VulkanDevice::ImageBarrier(VkImage image, VkImageAspectFlags aspect, VkImageLayout from, VkImageLayout to)
    {
        auto barrier = MakeVk<VkImageMemoryBarrier2>(VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2);
        barrier.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        barrier.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
        barrier.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        barrier.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
        barrier.oldLayout = from;
        barrier.newLayout = to;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = image;
        barrier.subresourceRange = { aspect, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS };

        auto dependency = MakeVk<VkDependencyInfo>(VK_STRUCTURE_TYPE_DEPENDENCY_INFO);
        dependency.imageMemoryBarrierCount = 1;
        dependency.pImageMemoryBarriers = &barrier;
        vkCmdPipelineBarrier2(Cmd(), &dependency);
    }

    VulkanDevice::UploadSpace VulkanDevice::Upload(std::size_t size, std::size_t alignment)
    {
        Frame& frame = frames[frameIndex];
        alignment = std::max<std::size_t>(alignment, 16);

        while (frame.chunk < frame.chunks.size())
        {
            UploadChunk& chunk = frame.chunks[frame.chunk];
            const std::size_t start = (chunk.used + alignment - 1) / alignment * alignment;

            if (start + size <= chunk.size)
            {
                chunk.used = start + size;
                return { chunk.buffer, start, chunk.mapped + start, chunk.allocation };
            }

            ++frame.chunk;
        }

        // Pedaco novo (4 MB ou o tamanho pedido).
        UploadChunk chunk;
        chunk.size = std::max<std::size_t>(size, 4u << 20);

        auto bufferInfo = MakeVk<VkBufferCreateInfo>(VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO);
        bufferInfo.size = chunk.size;
        bufferInfo.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;

        VmaAllocationCreateInfo allocInfo{};
        allocInfo.usage = VMA_MEMORY_USAGE_AUTO;
        allocInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;

        VmaAllocationInfo result{};
        const VkResult r = vmaCreateBuffer(context.GetAllocator(), &bufferInfo, &allocInfo, &chunk.buffer, &chunk.allocation, &result);

        if (r != VK_SUCCESS)
        {
            Fail("sem memoria para envio", r);
            return {};
        }

        chunk.mapped = static_cast<std::uint8_t*>(result.pMappedData);
        chunk.used = size;
        frame.chunks.push_back(chunk);
        frame.chunk = frame.chunks.size() - 1;
        return { chunk.buffer, 0, chunk.mapped, chunk.allocation };
    }

    // Prepara o quadro para ser reaproveitado (a placa ja terminou com ele).
    void VulkanDevice::PrepareFrame(Frame& frame)
    {
        VkDevice device = context.GetDevice();
        vkWaitForFences(device, 1, &frame.fence, VK_TRUE, UINT64_MAX);
        vkResetFences(device, 1, &frame.fence);

        for (auto& fn : frame.deletions) fn();
        frame.deletions.clear();

        for (VkDescriptorPool pool : frame.descriptorPools) vkResetDescriptorPool(device, pool, 0);
        frame.descriptorPool = 0;

        for (UploadChunk& chunk : frame.chunks) chunk.used = 0;
        frame.chunk = 0;
    }

    void VulkanDevice::SubmitFrame(bool present)
    {
        EndRendering();

        Frame& frame = frames[frameIndex];
        const bool presenting = present && imageAcquired;

        if (presenting)
        {
            ImageBarrier(swapchainImages[imageIndex], VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
        }

        for (UploadChunk& chunk : frame.chunks)
        {
            if (chunk.used > 0) vmaFlushAllocation(context.GetAllocator(), chunk.allocation, 0, chunk.used);
        }

        vkEndCommandBuffer(frame.commands);
        recording = false;

        const VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        auto submit = MakeVk<VkSubmitInfo>(VK_STRUCTURE_TYPE_SUBMIT_INFO);
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &frame.commands;

        if (waitAcquire)
        {
            submit.waitSemaphoreCount = 1;
            submit.pWaitSemaphores = &frame.imageAcquired;
            submit.pWaitDstStageMask = &waitStage;
            waitAcquire = false;
        }

        if (presenting)
        {
            submit.signalSemaphoreCount = 1;
            submit.pSignalSemaphores = &renderFinished[imageIndex];
        }

        VkResult r = vkQueueSubmit(context.GetQueue(), 1, &submit, frame.fence);
        if (r != VK_SUCCESS) Fail("vkQueueSubmit", r);

        if (presenting)
        {
            auto presentInfo = MakeVk<VkPresentInfoKHR>(VK_STRUCTURE_TYPE_PRESENT_INFO_KHR);
            presentInfo.waitSemaphoreCount = 1;
            presentInfo.pWaitSemaphores = &renderFinished[imageIndex];
            presentInfo.swapchainCount = 1;
            presentInfo.pSwapchains = &swapchain;
            presentInfo.pImageIndices = &imageIndex;

            r = vkQueuePresentKHR(context.GetQueue(), &presentInfo);
            if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR) rebuildSwapchain = true;
            else if (r != VK_SUCCESS) Fail("vkQueuePresentKHR", r);
            ++stats.framesPresented;
        }

        imageAcquired = false;
        stats.drawsThisFrame = 0;
        stats.renderPassesThisFrame = 0;

        frameIndex = (frameIndex + 1) % FramesInFlight;
        PrepareFrame(frames[frameIndex]);
        BeginCommands();
    }

    // Manda o que foi gravado e espera a placa (para ler pixels no meio do quadro).
    void VulkanDevice::Flush()
    {
        EndRendering();
        Frame& frame = frames[frameIndex];

        for (UploadChunk& chunk : frame.chunks)
        {
            if (chunk.used > 0) vmaFlushAllocation(context.GetAllocator(), chunk.allocation, 0, chunk.used);
        }

        vkEndCommandBuffer(frame.commands);
        recording = false;

        const VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        auto submit = MakeVk<VkSubmitInfo>(VK_STRUCTURE_TYPE_SUBMIT_INFO);
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &frame.commands;

        if (waitAcquire)
        {
            submit.waitSemaphoreCount = 1;
            submit.pWaitSemaphores = &frame.imageAcquired;
            submit.pWaitDstStageMask = &waitStage;
            waitAcquire = false;
        }

        const VkResult r = vkQueueSubmit(context.GetQueue(), 1, &submit, frame.fence);
        if (r != VK_SUCCESS) Fail("vkQueueSubmit", r);

        vkWaitForFences(context.GetDevice(), 1, &frame.fence, VK_TRUE, UINT64_MAX);
        vkResetFences(context.GetDevice(), 1, &frame.fence);
        ++stats.flushes;
        BeginCommands();
    }

    void VulkanDevice::Present()
    {
        SubmitFrame(true);
    }

    void VulkanDevice::SetVSync(bool enabled)
    {
        if (enabled != vsync)
        {
            vsync = enabled;
            rebuildSwapchain = true;
        }
    }

    void VulkanDevice::GetDrawableSize(int& width, int& height) const
    {
        width = 0;
        height = 0;
        if (window) SDL_GetWindowSizeInPixels(window, &width, &height);
    }

    // =====================================================================
    // Tela (swapchain)
    // =====================================================================

    bool VulkanDevice::CreateSwapchain(std::string& error)
    {
        VkPhysicalDevice gpu = context.GetPhysicalDevice();
        VkSurfaceKHR surface = context.GetSurface();
        VkDevice device = context.GetDevice();

        VkSurfaceCapabilitiesKHR caps{};
        vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu, surface, &caps);

        std::uint32_t count = 0;
        vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &count, nullptr);
        std::vector<VkSurfaceFormatKHR> formats(count);
        vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &count, formats.data());

        if (formats.empty())
        {
            error = "a janela nao tem formato de imagem";
            return false;
        }

        // Sem sRGB, como a tela do OpenGL (a engine ja corrige a cor no shader).
        VkSurfaceFormatKHR chosen = formats[0];
        for (const VkSurfaceFormatKHR& f : formats)
        {
            if ((f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM) && f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
            {
                chosen = f;
                break;
            }
        }

        vkGetPhysicalDeviceSurfacePresentModesKHR(gpu, surface, &count, nullptr);
        std::vector<VkPresentModeKHR> modes(count);
        vkGetPhysicalDeviceSurfacePresentModesKHR(gpu, surface, &count, modes.data());

        VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR;   // sempre existe (vsync)
        if (!vsync)
        {
            if (std::find(modes.begin(), modes.end(), VK_PRESENT_MODE_MAILBOX_KHR) != modes.end()) mode = VK_PRESENT_MODE_MAILBOX_KHR;
            else if (std::find(modes.begin(), modes.end(), VK_PRESENT_MODE_IMMEDIATE_KHR) != modes.end()) mode = VK_PRESENT_MODE_IMMEDIATE_KHR;
        }

        VkExtent2D extent = caps.currentExtent;
        if (extent.width == UINT32_MAX)
        {
            int w = 0, h = 0;
            GetDrawableSize(w, h);
            extent.width = std::clamp(static_cast<std::uint32_t>(std::max(w, 1)), caps.minImageExtent.width, caps.maxImageExtent.width);
            extent.height = std::clamp(static_cast<std::uint32_t>(std::max(h, 1)), caps.minImageExtent.height, caps.maxImageExtent.height);
        }

        if (extent.width == 0 || extent.height == 0)
        {
            // Janela minimizada: tenta de novo no proximo quadro.
            rebuildSwapchain = true;
            return true;
        }

        std::uint32_t imageCount = std::max(caps.minImageCount + 1, 2u);
        if (caps.maxImageCount > 0) imageCount = std::min(imageCount, caps.maxImageCount);

        VkImageUsageFlags usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        if (caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;

        VkCompositeAlphaFlagBitsKHR alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        if (!(caps.supportedCompositeAlpha & alpha))
        {
            for (VkCompositeAlphaFlagBitsKHR candidate : { VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR, VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR, VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR })
            {
                if (caps.supportedCompositeAlpha & candidate) { alpha = candidate; break; }
            }
        }

        VkSwapchainKHR old = swapchain;

        auto createInfo = MakeVk<VkSwapchainCreateInfoKHR>(VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR);
        createInfo.surface = surface;
        createInfo.minImageCount = imageCount;
        createInfo.imageFormat = chosen.format;
        createInfo.imageColorSpace = chosen.colorSpace;
        createInfo.imageExtent = extent;
        createInfo.imageArrayLayers = 1;
        createInfo.imageUsage = usage;
        createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        createInfo.preTransform = (caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR) ? VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR : caps.currentTransform;
        createInfo.compositeAlpha = alpha;
        createInfo.presentMode = mode;
        createInfo.clipped = VK_TRUE;
        createInfo.oldSwapchain = old;

        VkSwapchainKHR created = VK_NULL_HANDLE;
        const VkResult r = vkCreateSwapchainKHR(device, &createInfo, nullptr, &created);

        if (r != VK_SUCCESS)
        {
            error = "nao criou a swapchain (codigo " + std::to_string(static_cast<int>(r)) + ")";
            return false;
        }

        // A profundidade velha pode estar nos comandos deste quadro (criacao): apaga depois.
        DestroySwapchainResources(true);
        if (old) vkDestroySwapchainKHR(device, old, nullptr);

        swapchain = created;
        swapchainFormat = chosen.format;
        swapchainExtent = extent;

        vkGetSwapchainImagesKHR(device, swapchain, &count, nullptr);
        swapchainImages.resize(count);
        vkGetSwapchainImagesKHR(device, swapchain, &count, swapchainImages.data());

        auto semaphoreInfo = MakeVk<VkSemaphoreCreateInfo>(VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO);

        for (VkImage image : swapchainImages)
        {
            auto viewInfo = MakeVk<VkImageViewCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO);
            viewInfo.image = image;
            viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
            viewInfo.format = swapchainFormat;
            viewInfo.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };

            VkImageView view = VK_NULL_HANDLE;
            vkCreateImageView(device, &viewInfo, nullptr, &view);
            swapchainViews.push_back(view);

            VkSemaphore semaphore = VK_NULL_HANDLE;
            vkCreateSemaphore(device, &semaphoreInfo, nullptr, &semaphore);
            renderFinished.push_back(semaphore);
        }

        // Profundidade da tela (o OpenGL pede 24 bits na janela).
        screenDepth = CreateImage(TextureType::Texture2D, Format::Depth24, static_cast<int>(extent.width), static_cast<int>(extent.height), 1, true);
        rebuildSwapchain = false;
        return true;
    }

    void VulkanDevice::DestroySwapchainResources(bool deferDepth)
    {
        VkDevice device = context.GetDevice();

        for (VkImageView view : swapchainViews) vkDestroyImageView(device, view, nullptr);
        for (VkSemaphore semaphore : renderFinished) vkDestroySemaphore(device, semaphore, nullptr);
        swapchainViews.clear();
        renderFinished.clear();
        swapchainImages.clear();

        if (screenDepth)
        {
            auto it = images.find(screenDepth);
            if (it != images.end())
            {
                if (deferDepth)
                {
                    std::shared_ptr<Image> image(std::move(it->second));
                    Defer([this, image] { DestroyImageNow(*image); });
                }
                else
                {
                    DestroyImageNow(*it->second);
                }
                images.erase(it);
            }
            screenDepth = 0;
        }
    }

    // Pega a imagem da tela deste quadro (na primeira vez que o quadro usa o framebuffer 0).
    bool VulkanDevice::AcquireScreen()
    {
        if (imageAcquired) return true;
        if (!context.GetSurface()) return false;

        int width = 0, height = 0;
        GetDrawableSize(width, height);
        if (width <= 0 || height <= 0) return false;

        if (swapchain && (static_cast<std::uint32_t>(width) != swapchainExtent.width || static_cast<std::uint32_t>(height) != swapchainExtent.height))
        {
            rebuildSwapchain = true;
        }

        for (int attempt = 0; attempt < 2; ++attempt)
        {
            if (rebuildSwapchain || !swapchain)
            {
                // Os quadros anteriores podem usar a swapchain velha.
                vkDeviceWaitIdle(context.GetDevice());
                std::string error;
                if (!CreateSwapchain(error))
                {
                    std::cerr << "Vulkan: " << error << "\n";
                    return false;
                }
                ++stats.swapchainRebuilds;
                if (!swapchain || rebuildSwapchain) return false;
            }

            const VkResult r = vkAcquireNextImageKHR(context.GetDevice(), swapchain, UINT64_MAX, frames[frameIndex].imageAcquired, VK_NULL_HANDLE, &imageIndex);

            if (r == VK_ERROR_OUT_OF_DATE_KHR)
            {
                rebuildSwapchain = true;
                continue;
            }

            if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR)
            {
                Fail("vkAcquireNextImageKHR", r);
                return false;
            }

            if (r == VK_SUBOPTIMAL_KHR) rebuildSwapchain = true;

            imageAcquired = true;
            waitAcquire = true;
            ImageBarrier(swapchainImages[imageIndex], VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
            return true;
        }

        return false;
    }

    // =====================================================================
    // Rendering (dynamic rendering)
    // =====================================================================

    bool VulkanDevice::CollectTargets(FramebufferHandle framebuffer, RenderTargets& out)
    {
        out = RenderTargets{};

        if (!framebuffer)
        {
            if (!AcquireScreen()) return false;
            Image* depth = FindImage(screenDepth);
            out.colorViews[0] = swapchainViews[imageIndex];
            out.colorImages[0] = swapchainImages[imageIndex];
            out.colorFormats[0] = swapchainFormat;
            out.colorCount = 1;
            out.depthView = depth ? AttachmentView(*depth, 0, -1) : VK_NULL_HANDLE;
            out.depthFormat = depth ? depth->vk.format : VK_FORMAT_UNDEFINED;
            out.extent = swapchainExtent;
            out.flipped = true;
            return true;
        }

        auto it = framebuffers.find(framebuffer.id);
        if (it == framebuffers.end()) return false;
        const Framebuffer& fb = it->second;

        std::uint32_t width = UINT32_MAX, height = UINT32_MAX;
        auto fit = [&](const Image& image, int level)
        {
            width = std::min(width, static_cast<std::uint32_t>(std::max(image.width >> level, 1)));
            height = std::min(height, static_cast<std::uint32_t>(std::max(image.height >> level, 1)));
        };

        const int count = std::clamp(fb.colorTargets, 0, 8);
        for (int i = 0; i < count; ++i)
        {
            if (!fb.hasColor[i]) continue;
            const Attachment& a = fb.colors[i];
            Image* image = FindImage(a.texture ? a.texture.id : a.renderbuffer.id);
            if (!image) continue;
            out.colorViews[i] = AttachmentView(*image, a.level, a.layer);
            out.colorImages[i] = image->image;
            out.colorFormats[i] = image->vk.format;
            out.colorCount = i + 1;
            fit(*image, a.level);
        }

        if (fb.hasDepth)
        {
            const Attachment& a = fb.depth;
            if (Image* image = FindImage(a.texture ? a.texture.id : a.renderbuffer.id))
            {
                out.depthView = AttachmentView(*image, a.level, a.layer);
                out.depthFormat = image->vk.format;
                out.stencilFormat = image->vk.stencil ? image->vk.format : VK_FORMAT_UNDEFINED;
                fit(*image, a.level);
            }
        }

        if (width == UINT32_MAX) return false;   // nada preso
        out.extent = { width, height };
        return true;
    }

    bool VulkanDevice::BeginRendering(FramebufferHandle framebuffer, unsigned int clearFlags, const float clearColor[4])
    {
        EndRendering();

        if (!CollectTargets(framebuffer, targets)) return false;

        VkRenderingAttachmentInfo colors[8];
        for (int i = 0; i < targets.colorCount; ++i)
        {
            colors[i] = MakeVk<VkRenderingAttachmentInfo>(VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO);
            colors[i].imageView = targets.colorViews[i];
            colors[i].imageLayout = VK_IMAGE_LAYOUT_GENERAL;
            colors[i].loadOp = (clearFlags & ClearColor) ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
            colors[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            if (clearColor) std::memcpy(colors[i].clearValue.color.float32, clearColor, sizeof(float) * 4);
        }

        auto depth = MakeVk<VkRenderingAttachmentInfo>(VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO);
        depth.imageView = targets.depthView;
        depth.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        depth.loadOp = (clearFlags & ClearDepth) ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
        depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        depth.clearValue.depthStencil = { 1.0f, 0 };

        auto stencil = depth;
        stencil.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;

        auto renderingInfo = MakeVk<VkRenderingInfo>(VK_STRUCTURE_TYPE_RENDERING_INFO);
        renderingInfo.renderArea = { { 0, 0 }, targets.extent };
        renderingInfo.layerCount = 1;
        renderingInfo.colorAttachmentCount = static_cast<std::uint32_t>(targets.colorCount);
        renderingInfo.pColorAttachments = targets.colorCount > 0 ? colors : nullptr;
        renderingInfo.pDepthAttachment = targets.depthView ? &depth : nullptr;
        renderingInfo.pStencilAttachment = targets.stencilFormat != VK_FORMAT_UNDEFINED ? &stencil : nullptr;

        vkCmdBeginRendering(Cmd(), &renderingInfo);
        rendering = true;
        renderingFramebuffer = framebuffer;
        boundPipeline = VK_NULL_HANDLE;
        ++stats.renderPassesThisFrame;
        return true;
    }

    void VulkanDevice::EndRendering()
    {
        if (!rendering) return;
        vkCmdEndRendering(Cmd());
        rendering = false;
        FullBarrier();
    }

    // =====================================================================
    // Framebuffers
    // =====================================================================

    FramebufferHandle VulkanDevice::CreateFramebuffer()
    {
        const std::uint32_t id = nextId++;
        framebuffers[id] = Framebuffer{};
        return FramebufferHandle{ id };
    }

    void VulkanDevice::AttachColor(FramebufferHandle framebuffer, int index, const Attachment& attachment)
    {
        auto it = framebuffers.find(framebuffer.id);
        if (it == framebuffers.end() || index < 0 || index >= 8) return;
        if (rendering && renderingFramebuffer == framebuffer) EndRendering();
        it->second.colors[index] = attachment;
        it->second.hasColor[index] = attachment.texture.IsValid() || attachment.renderbuffer.IsValid();
    }

    void VulkanDevice::AttachDepth(FramebufferHandle framebuffer, const Attachment& attachment, bool)
    {
        auto it = framebuffers.find(framebuffer.id);
        if (it == framebuffers.end()) return;
        if (rendering && renderingFramebuffer == framebuffer) EndRendering();
        it->second.depth = attachment;
        it->second.hasDepth = attachment.texture.IsValid() || attachment.renderbuffer.IsValid();
    }

    void VulkanDevice::SetColorTargets(FramebufferHandle framebuffer, int count)
    {
        auto it = framebuffers.find(framebuffer.id);
        if (it == framebuffers.end()) return;
        if (rendering && renderingFramebuffer == framebuffer) EndRendering();
        it->second.colorTargets = std::clamp(count, 0, 8);
        if (count >= 1) it->second.readIndex = 0;
    }

    bool VulkanDevice::IsFramebufferComplete(FramebufferHandle framebuffer, unsigned int* status)
    {
        constexpr unsigned int Complete = 0x8CD5;            // mesmos codigos do OpenGL
        constexpr unsigned int MissingAttachment = 0x8CD7;
        constexpr unsigned int IncompleteAttachment = 0x8CD6;

        unsigned int result = Complete;

        if (framebuffer)
        {
            auto it = framebuffers.find(framebuffer.id);
            if (it == framebuffers.end())
            {
                result = MissingAttachment;
            }
            else
            {
                const Framebuffer& fb = it->second;
                bool any = false;
                for (int i = 0; i < 8; ++i)
                {
                    if (!fb.hasColor[i]) continue;
                    any = true;
                    if (!FindImage(fb.colors[i].texture ? fb.colors[i].texture.id : fb.colors[i].renderbuffer.id)) result = IncompleteAttachment;
                }
                if (fb.hasDepth)
                {
                    any = true;
                    if (!FindImage(fb.depth.texture ? fb.depth.texture.id : fb.depth.renderbuffer.id)) result = IncompleteAttachment;
                }
                if (!any) result = MissingAttachment;
            }
        }

        if (status) *status = result;
        return result == Complete;
    }

    void VulkanDevice::DestroyFramebuffer(FramebufferHandle& framebuffer)
    {
        if (framebuffer)
        {
            if (rendering && renderingFramebuffer == framebuffer) EndRendering();
            framebuffers.erase(framebuffer.id);
            if (drawFramebuffer == framebuffer) drawFramebuffer = {};
            if (readFramebuffer == framebuffer) readFramebuffer = {};
        }
        framebuffer = {};
    }

    void VulkanDevice::BindFramebuffer(FramebufferHandle framebuffer)
    {
        drawFramebuffer = framebuffer;
        readFramebuffer = framebuffer;
    }

    void VulkanDevice::RestoreFramebufferBinding(const FramebufferBinding& binding)
    {
        drawFramebuffer = binding.draw;
        readFramebuffer = binding.read;
    }

    void VulkanDevice::SetViewport(int x, int y, int width, int height)
    {
        viewport[0] = x;
        viewport[1] = y;
        viewport[2] = width;
        viewport[3] = height;
    }

    void VulkanDevice::GetViewport(int out[4]) const
    {
        for (int i = 0; i < 4; ++i) out[i] = viewport[i];
    }

    void VulkanDevice::ResetState()
    {
        state.depthTest = true;
        state.depthFunc = CompareFunc::Less;
        state.cull = CullMode::Back;
    }

    void VulkanDevice::Clear(unsigned int flags, float r, float g, float b, float a)
    {
        // Como no OpenGL: sem escrita de profundidade, o glClear nao limpa a profundidade.
        if (!state.depthWrite) flags &= ~static_cast<unsigned int>(ClearDepth);
        if (flags == 0) return;

        const float color[4] = { r, g, b, a };

        if (rendering && renderingFramebuffer == drawFramebuffer)
        {
            VkClearAttachment clears[9];
            std::uint32_t count = 0;

            if (flags & ClearColor)
            {
                for (int i = 0; i < targets.colorCount; ++i)
                {
                    if (!targets.colorViews[i]) continue;
                    clears[count] = {};
                    clears[count].aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
                    clears[count].colorAttachment = static_cast<std::uint32_t>(i);
                    std::memcpy(clears[count].clearValue.color.float32, color, sizeof(color));
                    ++count;
                }
            }

            if ((flags & ClearDepth) && targets.depthView)
            {
                clears[count] = {};
                clears[count].aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
                clears[count].clearValue.depthStencil = { 1.0f, 0 };
                ++count;
            }

            if (count > 0)
            {
                VkClearRect rect{};
                rect.rect = { { 0, 0 }, targets.extent };
                rect.layerCount = 1;
                vkCmdClearAttachments(Cmd(), count, clears, 1, &rect);
            }
            return;
        }

        BeginRendering(drawFramebuffer, flags, color);
    }

    // =====================================================================
    // Interface do editor (ImGui)
    // =====================================================================

    VulkanDevice::OverlayInfo VulkanDevice::GetOverlayInfo() const
    {
        OverlayInfo out;
        out.instance = context.GetInstance();
        out.physicalDevice = context.GetPhysicalDevice();
        out.device = context.GetDevice();
        out.queueFamily = context.GetInfo().queueFamily;
        out.queue = context.GetQueue();
        out.pipelineCache = pipelineCache;
        out.format = swapchainFormat;
        // O ImGui gira buffers por quadro: pelo menos os quadros em voo + 1.
        out.imageCount = std::max<std::uint32_t>(static_cast<std::uint32_t>(swapchainImages.size()), FramesInFlight + 1);
        return out;
    }

    void VulkanDevice::RecordOnScreen(const std::function<void(VkCommandBuffer)>& record)
    {
        EndRendering();
        if (!AcquireScreen()) return;

        auto color = MakeVk<VkRenderingAttachmentInfo>(VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO);
        color.imageView = swapchainViews[imageIndex];
        color.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;

        auto renderingInfo = MakeVk<VkRenderingInfo>(VK_STRUCTURE_TYPE_RENDERING_INFO);
        renderingInfo.renderArea = { { 0, 0 }, swapchainExtent };
        renderingInfo.layerCount = 1;
        renderingInfo.colorAttachmentCount = 1;
        renderingInfo.pColorAttachments = &color;

        vkCmdBeginRendering(Cmd(), &renderingInfo);
        record(Cmd());
        vkCmdEndRendering(Cmd());
        FullBarrier();
        boundPipeline = VK_NULL_HANDLE;   // o ImGui trocou o pipeline e os buffers
        ++stats.renderPassesThisFrame;
    }

    void VulkanDevice::SetUiTextureHooks(UiTextureAdd add, UiTextureRemove remove)
    {
        // Os ids antigos morrem com o pool do ImGui: esquece todos.
        for (auto& [id, image] : images) image->uiTexture = 0;
        ++uiGeneration;
        uiTextureAdd = std::move(add);
        uiTextureRemove = std::move(remove);
    }

    void VulkanDevice::WaitIdle()
    {
        vkDeviceWaitIdle(context.GetDevice());
    }

    // =====================================================================
    // Copias
    // =====================================================================

    void VulkanDevice::Blit(FramebufferHandle source, FramebufferHandle destination, int sx0, int sy0, int sx1, int sy1,
                            int dx0, int dy0, int dx1, int dy1, BlitMask mask, Filter filter)
    {
        EndRendering();
        readFramebuffer = source;
        drawFramebuffer = destination;

        const bool depth = mask == BlitMask::Depth;

        struct Side
        {
            VkImage image = VK_NULL_HANDLE;
            VkFormat format = VK_FORMAT_UNDEFINED;
            VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT;
            int level = 0;
            int layer = 0;
            int width = 0;
            int height = 0;                     // para virar a tela
            bool flipped = false;
        };

        auto fromAttachment = [&](const Attachment& a, Side& side)
        {
            Image* image = FindImage(a.texture ? a.texture.id : a.renderbuffer.id);
            if (!image) return false;
            side.image = image->image;
            side.format = image->vk.format;
            side.aspect = depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
            side.level = a.level;
            side.layer = std::max(a.layer, 0);
            side.width = std::max(image->width >> a.level, 1);
            side.height = std::max(image->height >> a.level, 1);
            return true;
        };

        auto screen = [&](Side& side)
        {
            if (!AcquireScreen()) return false;
            if (depth)
            {
                Image* d = FindImage(screenDepth);
                if (!d) return false;
                side.image = d->image;
                side.format = d->vk.format;
                side.aspect = VK_IMAGE_ASPECT_DEPTH_BIT;
            }
            else
            {
                side.image = swapchainImages[imageIndex];
                side.format = swapchainFormat;
            }
            side.width = static_cast<int>(swapchainExtent.width);
            side.height = static_cast<int>(swapchainExtent.height);
            side.flipped = true;
            return true;
        };

        Side src;
        if (!source) { if (!screen(src)) return; }
        else
        {
            auto it = framebuffers.find(source.id);
            if (it == framebuffers.end()) return;
            const Framebuffer& fb = it->second;
            const Attachment* a = depth ? (fb.hasDepth ? &fb.depth : nullptr) : (fb.hasColor[fb.readIndex] ? &fb.colors[fb.readIndex] : nullptr);
            if (!a || !fromAttachment(*a, src)) return;
        }

        std::vector<Side> dsts;
        if (!destination)
        {
            Side side;
            if (!screen(side)) return;
            dsts.push_back(side);
        }
        else
        {
            auto it = framebuffers.find(destination.id);
            if (it == framebuffers.end()) return;
            const Framebuffer& fb = it->second;
            if (depth)
            {
                Side side;
                if (fb.hasDepth && fromAttachment(fb.depth, side)) dsts.push_back(side);
            }
            else
            {
                for (int i = 0; i < std::clamp(fb.colorTargets, 0, 8); ++i)
                {
                    Side side;
                    if (fb.hasColor[i] && fromAttachment(fb.colors[i], side)) dsts.push_back(side);
                }
            }
        }

        auto row = [](const Side& side, int y) { return side.flipped ? side.height - y : y; };

        // O OpenGL (sem GL_FRAMEBUFFER_SRGB, que a engine nao liga) copia imagens
        // sRGB byte a byte, sem converter. O vkCmdBlitImage converteria para
        // linear e de volta. Para ficar igual: a copia passa por imagens
        // RGBA8 comuns (vkCmdCopyImage copia os bytes sem converter).
        auto isSrgb = [](VkFormat f) { return f == VK_FORMAT_R8G8B8A8_SRGB || f == VK_FORMAT_B8G8R8A8_SRGB; };
        auto proxy = [&](const Side& side, bool copyIn, Side& out) -> std::uint32_t
        {
            const std::uint32_t id = CreateImage(TextureType::Texture2D, Format::RGBA8, side.width, side.height, 1, true);
            Image* temp = FindImage(id);
            if (!temp) return 0;
            if (copyIn)
            {
                VkImageCopy copy{};
                copy.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, static_cast<std::uint32_t>(side.level), static_cast<std::uint32_t>(side.layer), 1 };
                copy.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
                copy.extent = { static_cast<std::uint32_t>(side.width), static_cast<std::uint32_t>(side.height), 1 };
                vkCmdCopyImage(Cmd(), side.image, VK_IMAGE_LAYOUT_GENERAL, temp->image, VK_IMAGE_LAYOUT_GENERAL, 1, &copy);
                FullBarrier();
            }
            out = side;
            out.image = temp->image;
            out.format = temp->vk.format;
            out.level = 0;
            out.layer = 0;
            return id;
        };
        auto dropProxy = [&](std::uint32_t id)
        {
            TextureHandle handle{ id };
            DestroyTexture(handle);   // apagada depois do quadro
        };

        for (const Side& dst : dsts)
        {
            if (depth && dst.format != src.format)
            {
                std::cerr << "Vulkan: copia de profundidade entre formatos diferentes (ainda nao suportada).\n";
                continue;
            }

            VkImageBlit region{};
            region.srcSubresource = { src.aspect, static_cast<std::uint32_t>(src.level), static_cast<std::uint32_t>(src.layer), 1 };
            region.srcOffsets[0] = { sx0, row(src, sy0), 0 };
            region.srcOffsets[1] = { sx1, row(src, sy1), 1 };
            region.dstSubresource = { dst.aspect, static_cast<std::uint32_t>(dst.level), static_cast<std::uint32_t>(dst.layer), 1 };
            region.dstOffsets[0] = { dx0, row(dst, dy0), 0 };
            region.dstOffsets[1] = { dx1, row(dst, dy1), 1 };

            const VkFilter vkFilter = (filter == Filter::Nearest || depth) ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;

            if (!depth && (isSrgb(src.format) || isSrgb(dst.format)) && !(src.flipped || dst.flipped))
            {
                Side from = src, to = dst;
                const std::uint32_t tempSrc = isSrgb(src.format) ? proxy(src, true, from) : 0;
                const std::uint32_t tempDst = isSrgb(dst.format) ? proxy(dst, true, to) : 0;
                region.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, static_cast<std::uint32_t>(from.level), static_cast<std::uint32_t>(from.layer), 1 };
                region.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, static_cast<std::uint32_t>(to.level), static_cast<std::uint32_t>(to.layer), 1 };
                vkCmdBlitImage(Cmd(), from.image, VK_IMAGE_LAYOUT_GENERAL, to.image, VK_IMAGE_LAYOUT_GENERAL, 1, &region, vkFilter);
                FullBarrier();

                if (tempDst)
                {
                    VkImageCopy back{};
                    back.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
                    back.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, static_cast<std::uint32_t>(dst.level), static_cast<std::uint32_t>(dst.layer), 1 };
                    back.extent = { static_cast<std::uint32_t>(dst.width), static_cast<std::uint32_t>(dst.height), 1 };
                    vkCmdCopyImage(Cmd(), to.image, VK_IMAGE_LAYOUT_GENERAL, dst.image, VK_IMAGE_LAYOUT_GENERAL, 1, &back);
                    dropProxy(tempDst);
                }
                if (tempSrc) dropProxy(tempSrc);
                continue;
            }

            vkCmdBlitImage(Cmd(), src.image, VK_IMAGE_LAYOUT_GENERAL, dst.image, VK_IMAGE_LAYOUT_GENERAL, 1, &region, vkFilter);
        }

        FullBarrier();
    }

    void VulkanDevice::ReadPixels(FramebufferHandle source, int colorIndex, int x, int y, int width, int height,
                                  PixelLayout layout, PixelType type, void* out, int rowAlignment)
    {
        if (!out || width <= 0 || height <= 0) return;
        EndRendering();

        VkImage image = VK_NULL_HANDLE;
        VkFormat format = VK_FORMAT_UNDEFINED;
        VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT;
        int level = 0, layer = 0, imageHeight = 0;
        bool flipped = false;

        if (!source)
        {
            if (!AcquireScreen()) return;
            if (layout == PixelLayout::Depth)
            {
                Image* d = FindImage(screenDepth);
                if (!d) return;
                image = d->image;
                format = d->vk.format;
                aspect = VK_IMAGE_ASPECT_DEPTH_BIT;
            }
            else
            {
                image = swapchainImages[imageIndex];
                format = swapchainFormat;
            }
            imageHeight = static_cast<int>(swapchainExtent.height);
            flipped = true;
        }
        else
        {
            auto it = framebuffers.find(source.id);
            if (it == framebuffers.end()) return;
            Framebuffer& fb = it->second;
            if (colorIndex >= 0 && colorIndex < 8) fb.readIndex = colorIndex;

            const Attachment* a = layout == PixelLayout::Depth ? (fb.hasDepth ? &fb.depth : nullptr)
                                                                : (fb.hasColor[fb.readIndex] ? &fb.colors[fb.readIndex] : nullptr);
            Image* img = a ? FindImage(a->texture ? a->texture.id : a->renderbuffer.id) : nullptr;
            if (!img) return;
            image = img->image;
            format = img->vk.format;
            aspect = layout == PixelLayout::Depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
            level = a->level;
            layer = std::max(a->layer, 0);
            imageHeight = std::max(img->height >> a->level, 1);
        }

        const int texel = Pixels::TexelSize(format, aspect);
        const VkDeviceSize size = static_cast<VkDeviceSize>(width) * height * texel;

        auto bufferInfo = MakeVk<VkBufferCreateInfo>(VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO);
        bufferInfo.size = size;
        bufferInfo.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;

        VmaAllocationCreateInfo allocInfo{};
        allocInfo.usage = VMA_MEMORY_USAGE_AUTO;
        allocInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;

        VkBuffer buffer = VK_NULL_HANDLE;
        VmaAllocation allocation = nullptr;
        VmaAllocationInfo mapped{};
        const VkResult r = vmaCreateBuffer(context.GetAllocator(), &bufferInfo, &allocInfo, &buffer, &allocation, &mapped);
        if (r != VK_SUCCESS)
        {
            Fail("sem memoria para ler pixels", r);
            return;
        }

        VkBufferImageCopy copy{};
        copy.imageSubresource = { aspect, static_cast<std::uint32_t>(level), static_cast<std::uint32_t>(layer), 1 };
        copy.imageOffset = { x, flipped ? imageHeight - y - height : y, 0 };
        copy.imageExtent = { static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), 1 };
        vkCmdCopyImageToBuffer(Cmd(), image, VK_IMAGE_LAYOUT_GENERAL, buffer, 1, &copy);
        HostReadBarrier();
        Flush();

        vmaInvalidateAllocation(context.GetAllocator(), allocation, 0, VK_WHOLE_SIZE);
        Pixels::ConvertRead(static_cast<const std::uint8_t*>(mapped.pMappedData), format, aspect, width, height, flipped,
                            layout, type, static_cast<std::uint8_t*>(out), rowAlignment);

        vmaDestroyBuffer(context.GetAllocator(), buffer, allocation);
    }

    // =====================================================================
    // Desenho
    // =====================================================================

    bool VulkanDevice::PrepareDraw(Primitive primitive, bool indexed)
    {
        auto programIt = programs.find(currentProgram.id);
        if (programIt == programs.end()) return false;
        Program& program = *programIt->second;

        if (viewport[2] <= 0 || viewport[3] <= 0) return false;

        if (!rendering || renderingFramebuffer != drawFramebuffer)
        {
            if (!BeginRendering(drawFramebuffer, 0, nullptr)) return false;
        }

        const VertexInput* input = nullptr;
        if (currentInput)
        {
            auto it = inputs.find(currentInput.id);
            if (it != inputs.end()) input = &it->second;
        }

        PipelineKey key;
        std::memset(&key, 0, sizeof(key));
        key.program = currentProgram.id;
        key.layout = input ? input->layout : 0;
        key.primitive = static_cast<std::uint8_t>(primitive);
        key.depthTest = (state.depthTest && targets.depthView) ? 1 : 0;
        key.depthWrite = (key.depthTest && state.depthWrite) ? 1 : 0;
        key.depthFunc = static_cast<std::uint8_t>(state.depthFunc);
        key.cull = static_cast<std::uint8_t>(state.cull);
        key.flipped = targets.flipped ? 1 : 0;
        key.wireframe = (state.wireframe && features.fillModeNonSolid) ? 1 : 0;
        key.colorCount = static_cast<std::uint8_t>(targets.colorCount);
        key.blend[0] = state.blend.enabled ? 1 : 0;
        if (state.blend.enabled)
        {
            key.blend[1] = static_cast<std::uint8_t>(state.blend.srcColor);
            key.blend[2] = static_cast<std::uint8_t>(state.blend.dstColor);
            key.blend[3] = static_cast<std::uint8_t>(state.blend.srcAlpha);
            key.blend[4] = static_cast<std::uint8_t>(state.blend.dstAlpha);
        }
        for (int i = 0; i < targets.colorCount; ++i) key.colors[i] = targets.colorFormats[i];
        key.depth = targets.depthFormat;
        key.stencil = targets.stencilFormat;

        VkPipeline pipeline = GetPipeline(key);
        if (!pipeline) return false;

        VkCommandBuffer cmd = Cmd();
        if (pipeline != boundPipeline)
        {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
            boundPipeline = pipeline;

            if (Buffer* defaults = FindBuffer(defaultAttribute))
            {
                const VkDeviceSize zero = 0;
                vkCmdBindVertexBuffers(cmd, 2, 1, &defaults->buffer, &zero);
            }
        }

        if (!BindProgramResources(program)) return false;

        // Vertices
        const VertexLayout& layout = layouts[key.layout];
        if (input && layout.usesVertex)
        {
            Buffer* vb = FindBuffer(input->vertexBuffer);
            if (!vb) return false;
            const VkDeviceSize offset = 0;
            vkCmdBindVertexBuffers(cmd, 0, 1, &vb->buffer, &offset);
        }
        if (input && layout.usesInstance)
        {
            Buffer* ib = FindBuffer(input->instanceBuffer);
            if (!ib) return false;
            const VkDeviceSize offset = input->instanceOffset;
            vkCmdBindVertexBuffers(cmd, 1, 1, &ib->buffer, &offset);
        }
        if (indexed)
        {
            Buffer* index = input ? FindBuffer(input->indexBuffer) : nullptr;
            if (!index) return false;
            vkCmdBindIndexBuffer(cmd, index->buffer, 0, VK_INDEX_TYPE_UINT32);
        }

        // Viewport no estilo OpenGL (y de baixo para cima). Na tela, virado.
        const int h = static_cast<int>(targets.extent.height);
        VkViewport vp{};
        vp.x = static_cast<float>(viewport[0]);
        vp.width = static_cast<float>(viewport[2]);
        vp.minDepth = 0.0f;
        vp.maxDepth = 1.0f;
        if (targets.flipped)
        {
            vp.y = static_cast<float>(h - viewport[1]);
            vp.height = -static_cast<float>(viewport[3]);
        }
        else
        {
            vp.y = static_cast<float>(viewport[1]);
            vp.height = static_cast<float>(viewport[3]);
        }
        vkCmdSetViewport(cmd, 0, 1, &vp);

        int top = targets.flipped ? h - viewport[1] - viewport[3] : viewport[1];
        int x0 = std::max(viewport[0], 0);
        int y0 = std::max(top, 0);
        int x1 = std::min(viewport[0] + viewport[2], static_cast<int>(targets.extent.width));
        int y1 = std::min(top + viewport[3], h);
        if (x1 <= x0 || y1 <= y0) return false;

        VkRect2D scissor{ { x0, y0 }, { static_cast<std::uint32_t>(x1 - x0), static_cast<std::uint32_t>(y1 - y0) } };
        vkCmdSetScissor(cmd, 0, 1, &scissor);

        ++stats.drawsThisFrame;
        return true;
    }

    void VulkanDevice::Draw(Primitive primitive, int first, int count)
    {
        if (count <= 0 || !PrepareDraw(primitive, false)) return;
        vkCmdDraw(Cmd(), static_cast<std::uint32_t>(count), 1, static_cast<std::uint32_t>(first), 0);
    }

    void VulkanDevice::DrawIndexed(Primitive primitive, int count, IndexType, std::size_t offset)
    {
        if (count <= 0 || !PrepareDraw(primitive, true)) return;
        vkCmdDrawIndexed(Cmd(), static_cast<std::uint32_t>(count), 1, static_cast<std::uint32_t>(offset / 4), 0, 0);
    }

    void VulkanDevice::DrawIndexedInstanced(Primitive primitive, int count, IndexType, int instances, std::size_t offset)
    {
        if (count <= 0 || instances <= 0 || !PrepareDraw(primitive, true)) return;
        vkCmdDrawIndexed(Cmd(), static_cast<std::uint32_t>(count), static_cast<std::uint32_t>(instances), static_cast<std::uint32_t>(offset / 4), 0, 0);
    }
}
