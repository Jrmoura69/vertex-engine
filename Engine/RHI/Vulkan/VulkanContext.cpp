#include "VulkanContext.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#include <vk_mem_alloc.h>

#include <algorithm>
#include <cstring>

namespace Vertex::RHI::Vulkan
{
    std::string VersionText(std::uint32_t v)
    {
        return std::to_string(VK_API_VERSION_MAJOR(v)) + "." + std::to_string(VK_API_VERSION_MINOR(v)) + "." + std::to_string(VK_API_VERSION_PATCH(v));
    }

    namespace
    {
        // Estrutura do Vulkan zerada com o sType certo.
        template <typename T>
        T Make(VkStructureType type)
        {
            T value{};
            value.sType = type;
            return value;
        }

        const char* TypeName(VkPhysicalDeviceType type)
        {
            switch (type)
            {
            case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU: return "dedicada";
            case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: return "integrada";
            case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU: return "virtual";
            case VK_PHYSICAL_DEVICE_TYPE_CPU: return "por software";
            default: return "outra";
            }
        }

        int TypeScore(VkPhysicalDeviceType type)
        {
            switch (type)
            {
            case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU: return 4;
            case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: return 3;
            case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU: return 2;
            case VK_PHYSICAL_DEVICE_TYPE_CPU: return 1;
            default: return 0;
            }
        }

        bool HasExtension(const std::vector<VkExtensionProperties>& list, const char* name)
        {
            return std::any_of(list.begin(), list.end(), [name](const VkExtensionProperties& e) { return std::strcmp(e.extensionName, name) == 0; });
        }

        std::string ResultText(VkResult r)
        {
            switch (r)
            {
            case VK_ERROR_INCOMPATIBLE_DRIVER: return "driver incompativel";
            case VK_ERROR_INITIALIZATION_FAILED: return "falha ao iniciar";
            case VK_ERROR_EXTENSION_NOT_PRESENT: return "extensao ausente";
            case VK_ERROR_LAYER_NOT_PRESENT: return "camada ausente";
            case VK_ERROR_FEATURE_NOT_PRESENT: return "recurso ausente";
            case VK_ERROR_OUT_OF_HOST_MEMORY: return "sem memoria";
            case VK_ERROR_OUT_OF_DEVICE_MEMORY: return "sem memoria na placa";
            case VK_ERROR_DEVICE_LOST: return "placa perdida";
            default: return "codigo " + std::to_string(static_cast<int>(r));
            }
        }
    }

    struct ContextCallbacks
    {
        static VKAPI_ATTR VkBool32 VKAPI_CALL Message(VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT,
                                                      const VkDebugUtilsMessengerCallbackDataEXT* data, void* user)
        {
            if (severity >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT)
            {
                ++static_cast<VulkanContext*>(user)->validationMessages;
                SDL_Log("[Vulkan] %s", data && data->pMessage ? data->pMessage : "?");
            }
            return VK_FALSE;
        }
    };

    VulkanContext::~VulkanContext()
    {
        Destroy();
    }

    bool VulkanContext::Create(const ContextOptions& options, std::string& error)
    {
        Destroy();
        error.clear();

        if (!SDL_WasInit(SDL_INIT_VIDEO))
        {
            error = "o video do SDL nao foi iniciado";
            return false;
        }

        // ---- Carregador: o SDL acha o libvulkan / vulkan-1.dll do sistema ----
        if (!SDL_Vulkan_LoadLibrary(nullptr))
        {
            error = std::string("sem Vulkan nesta maquina (") + SDL_GetError() + ")";
            return false;
        }
        libraryLoaded = true;

        auto getProc = reinterpret_cast<PFN_vkGetInstanceProcAddr>(SDL_Vulkan_GetVkGetInstanceProcAddr());
        if (!getProc)
        {
            error = "o carregador do Vulkan nao tem vkGetInstanceProcAddr";
            Destroy();
            return false;
        }

        volkInitializeCustom(getProc);
        info.loaderVersion = volkGetInstanceVersion();

        if (info.loaderVersion < VK_API_VERSION_1_3)
        {
            error = "o carregador do Vulkan e " + VersionText(info.loaderVersion) + " (precisa 1.3)";
            Destroy();
            return false;
        }

        // ---- Instancia ----
        std::uint32_t count = 0;
        vkEnumerateInstanceExtensionProperties(nullptr, &count, nullptr);
        std::vector<VkExtensionProperties> available(count);
        vkEnumerateInstanceExtensionProperties(nullptr, &count, available.data());

        std::vector<const char*> extensions;
        Uint32 sdlCount = 0;
        if (const char* const* sdlExtensions = SDL_Vulkan_GetInstanceExtensions(&sdlCount))
        {
            for (Uint32 i = 0; i < sdlCount; ++i) extensions.push_back(sdlExtensions[i]);
        }

        VkInstanceCreateFlags flags = 0;
        if (HasExtension(available, VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME))
        {
            // MoltenVK (Mac): sem isso a placa nao aparece.
            extensions.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
            flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
        }

        std::vector<const char*> layers;
        if (options.validation)
        {
            std::uint32_t layerCount = 0;
            vkEnumerateInstanceLayerProperties(&layerCount, nullptr);
            std::vector<VkLayerProperties> layerList(layerCount);
            vkEnumerateInstanceLayerProperties(&layerCount, layerList.data());
            const bool hasValidation = std::any_of(layerList.begin(), layerList.end(),
                                                   [](const VkLayerProperties& l) { return std::strcmp(l.layerName, "VK_LAYER_KHRONOS_validation") == 0; });
            if (hasValidation && HasExtension(available, VK_EXT_DEBUG_UTILS_EXTENSION_NAME))
            {
                layers.push_back("VK_LAYER_KHRONOS_validation");
                extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
                info.validation = true;
            }
        }

        auto app = Make<VkApplicationInfo>(VK_STRUCTURE_TYPE_APPLICATION_INFO);
        app.pApplicationName = "Vertex";
        app.pEngineName = "Vertex Engine";
        app.engineVersion = VK_MAKE_API_VERSION(0, 0, 5, 0);
        app.apiVersion = VK_API_VERSION_1_3;

        auto instanceInfo = Make<VkInstanceCreateInfo>(VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO);
        instanceInfo.flags = flags;
        instanceInfo.pApplicationInfo = &app;
        instanceInfo.enabledExtensionCount = static_cast<std::uint32_t>(extensions.size());
        instanceInfo.ppEnabledExtensionNames = extensions.data();
        instanceInfo.enabledLayerCount = static_cast<std::uint32_t>(layers.size());
        instanceInfo.ppEnabledLayerNames = layers.data();

        VkResult result = vkCreateInstance(&instanceInfo, nullptr, &instance);
        if (result != VK_SUCCESS)
        {
            error = "nao criou a instancia Vulkan (" + ResultText(result) + ")";
            instance = VK_NULL_HANDLE;
            Destroy();
            return false;
        }

        volkLoadInstanceOnly(instance);

        if (info.validation)
        {
            auto debugInfo = Make<VkDebugUtilsMessengerCreateInfoEXT>(VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT);
            debugInfo.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
            debugInfo.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
            debugInfo.pfnUserCallback = &ContextCallbacks::Message;
            debugInfo.pUserData = this;
            vkCreateDebugUtilsMessengerEXT(instance, &debugInfo, nullptr, &messenger);
        }

        // ---- Superficie da janela ----
        if (options.window)
        {
            if (!SDL_Vulkan_CreateSurface(options.window, instance, nullptr, &surface))
            {
                error = std::string("nao criou a superficie da janela (") + SDL_GetError() + ")";
                surface = VK_NULL_HANDLE;
                Destroy();
                return false;
            }
        }

        // ---- Placa ----
        std::uint32_t deviceCount = 0;
        vkEnumeratePhysicalDevices(instance, &deviceCount, nullptr);
        std::vector<VkPhysicalDevice> devices(deviceCount);
        vkEnumeratePhysicalDevices(instance, &deviceCount, devices.data());

        int bestScore = -1;
        std::string rejected;

        for (VkPhysicalDevice candidate : devices)
        {
            VkPhysicalDeviceProperties props{};
            vkGetPhysicalDeviceProperties(candidate, &props);
            info.devices.push_back(std::string(props.deviceName) + " (Vulkan " + VersionText(props.apiVersion) + ", " + TypeName(props.deviceType) + ")");

            auto reject = [&](const std::string& why) { rejected += std::string(props.deviceName) + ": " + why + "; "; };

            if (props.apiVersion < VK_API_VERSION_1_3) { reject("Vulkan " + VersionText(props.apiVersion)); continue; }

            auto f13 = Make<VkPhysicalDeviceVulkan13Features>(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES);
            auto f2 = Make<VkPhysicalDeviceFeatures2>(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2);
            f2.pNext = &f13;
            vkGetPhysicalDeviceFeatures2(candidate, &f2);
            if (!f13.dynamicRendering || !f13.synchronization2) { reject("sem dynamic rendering/synchronization2"); continue; }

            std::uint32_t extCount = 0;
            vkEnumerateDeviceExtensionProperties(candidate, nullptr, &extCount, nullptr);
            std::vector<VkExtensionProperties> deviceExtensions(extCount);
            vkEnumerateDeviceExtensionProperties(candidate, nullptr, &extCount, deviceExtensions.data());
            if (surface && !HasExtension(deviceExtensions, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) { reject("sem swapchain"); continue; }

            std::uint32_t familyCount = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(candidate, &familyCount, nullptr);
            std::vector<VkQueueFamilyProperties> families(familyCount);
            vkGetPhysicalDeviceQueueFamilyProperties(candidate, &familyCount, families.data());

            int family = -1;
            for (std::uint32_t i = 0; i < familyCount; ++i)
            {
                if (!(families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) continue;
                if (surface)
                {
                    VkBool32 present = VK_FALSE;
                    vkGetPhysicalDeviceSurfaceSupportKHR(candidate, i, surface, &present);
                    if (!present) continue;
                }
                family = static_cast<int>(i);
                break;
            }

            if (family < 0) { reject(surface ? "nenhuma fila desenha e apresenta" : "sem fila de desenho"); continue; }

            const int score = TypeScore(props.deviceType);
            if (score > bestScore)
            {
                bestScore = score;
                physicalDevice = candidate;
                info.queueFamily = static_cast<std::uint32_t>(family);
                info.deviceName = props.deviceName;
                info.deviceType = TypeName(props.deviceType);
                info.apiVersion = props.apiVersion;
                info.driverVersion = props.driverVersion;
                info.vendorId = props.vendorID;
                info.canPresent = surface != VK_NULL_HANDLE;
                info.depthClipControl = HasExtension(deviceExtensions, VK_EXT_DEPTH_CLIP_CONTROL_EXTENSION_NAME);
            }
        }

        if (physicalDevice == VK_NULL_HANDLE)
        {
            error = devices.empty() ? "nenhuma placa com Vulkan" : "nenhuma placa serve: " + rejected;
            Destroy();
            return false;
        }

        // ---- Device ----
        VkPhysicalDeviceFeatures supported{};
        vkGetPhysicalDeviceFeatures(physicalDevice, &supported);

        auto enable13 = Make<VkPhysicalDeviceVulkan13Features>(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES);
        enable13.dynamicRendering = VK_TRUE;
        enable13.synchronization2 = VK_TRUE;

        // z de -1 a 1 como no OpenGL (se a placa tiver): a profundidade sai igual bit a bit.
        auto clipSupported = Make<VkPhysicalDeviceDepthClipControlFeaturesEXT>(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DEPTH_CLIP_CONTROL_FEATURES_EXT);
        if (info.depthClipControl)
        {
            auto query = Make<VkPhysicalDeviceFeatures2>(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2);
            query.pNext = &clipSupported;
            vkGetPhysicalDeviceFeatures2(physicalDevice, &query);
            info.depthClipControl = clipSupported.depthClipControl == VK_TRUE;
        }
        auto enableClip = Make<VkPhysicalDeviceDepthClipControlFeaturesEXT>(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DEPTH_CLIP_CONTROL_FEATURES_EXT);
        enableClip.depthClipControl = VK_TRUE;
        if (info.depthClipControl) enable13.pNext = &enableClip;

        auto enable = Make<VkPhysicalDeviceFeatures2>(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2);
        enable.pNext = &enable13;
        enable.features.samplerAnisotropy = supported.samplerAnisotropy;
        enable.features.fillModeNonSolid = supported.fillModeNonSolid;   // arame do editor

        const float priority = 1.0f;
        auto queueInfo = Make<VkDeviceQueueCreateInfo>(VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO);
        queueInfo.queueFamilyIndex = info.queueFamily;
        queueInfo.queueCount = 1;
        queueInfo.pQueuePriorities = &priority;

        std::vector<const char*> deviceExtensions;
        if (surface) deviceExtensions.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
        if (info.depthClipControl) deviceExtensions.push_back(VK_EXT_DEPTH_CLIP_CONTROL_EXTENSION_NAME);

        auto deviceInfo = Make<VkDeviceCreateInfo>(VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO);
        deviceInfo.pNext = &enable;
        deviceInfo.queueCreateInfoCount = 1;
        deviceInfo.pQueueCreateInfos = &queueInfo;
        deviceInfo.enabledExtensionCount = static_cast<std::uint32_t>(deviceExtensions.size());
        deviceInfo.ppEnabledExtensionNames = deviceExtensions.data();

        result = vkCreateDevice(physicalDevice, &deviceInfo, nullptr, &device);
        if (result != VK_SUCCESS)
        {
            error = "nao criou o device Vulkan (" + ResultText(result) + ")";
            device = VK_NULL_HANDLE;
            Destroy();
            return false;
        }

        volkLoadDevice(device);
        vkGetDeviceQueue(device, info.queueFamily, 0, &queue);

        // ---- Memoria (VMA) ----
        VmaAllocatorCreateInfo allocatorInfo{};
        allocatorInfo.physicalDevice = physicalDevice;
        allocatorInfo.device = device;
        allocatorInfo.instance = instance;
        allocatorInfo.vulkanApiVersion = VK_API_VERSION_1_3;

        VmaVulkanFunctions functions{};
        result = vmaImportVulkanFunctionsFromVolk(&allocatorInfo, &functions);
        if (result == VK_SUCCESS)
        {
            allocatorInfo.pVulkanFunctions = &functions;
            result = vmaCreateAllocator(&allocatorInfo, &allocator);
        }

        if (result != VK_SUCCESS)
        {
            error = "nao criou o alocador de memoria (" + ResultText(result) + ")";
            allocator = nullptr;
            Destroy();
            return false;
        }

        return true;
    }

    void VulkanContext::Destroy()
    {
        if (device) vkDeviceWaitIdle(device);
        if (allocator) vmaDestroyAllocator(allocator);
        if (device) vkDestroyDevice(device, nullptr);
        if (surface && instance) SDL_Vulkan_DestroySurface(instance, surface, nullptr);
        if (messenger && instance) vkDestroyDebugUtilsMessengerEXT(instance, messenger, nullptr);
        if (instance) vkDestroyInstance(instance, nullptr);
        if (libraryLoaded) SDL_Vulkan_UnloadLibrary();

        allocator = nullptr;
        device = VK_NULL_HANDLE;
        queue = VK_NULL_HANDLE;
        surface = VK_NULL_HANDLE;
        messenger = VK_NULL_HANDLE;
        instance = VK_NULL_HANDLE;
        physicalDevice = VK_NULL_HANDLE;
        libraryLoaded = false;
    }

    bool Probe(const ContextOptions& options, ContextInfo& info, std::string& error)
    {
        VulkanContext context;
        const bool ok = context.Create(options, error);
        info = context.GetInfo();
        return ok;
    }
}
