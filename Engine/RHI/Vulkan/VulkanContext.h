#pragma once

/*
    Base do backend Vulkan (Vulkan puro, sem SDL_GPU).

    VulkanContext cria e guarda o que todo o backend usa:
      - a instancia Vulkan 1.3 (funcoes carregadas pelo volk a partir do
        driver que o SDL acha; nada e linkado no executavel);
      - a placa escolhida (dedicada > integrada > por software), que precisa
        de Vulkan 1.3 com "dynamic rendering" e "synchronization2";
      - o device e a fila de desenho (que tambem apresenta na janela);
      - o alocador de memoria (VMA).

    Probe() faz isso tudo e desmonta: serve para a engine decidir, ao abrir,
    se usa Vulkan ou cai para o OpenGL (proxima etapa).

    So existe com VERTEX_VULKAN (CMake acha o glslang).
*/

#include <volk.h>

#include <cstdint>
#include <string>
#include <vector>

struct SDL_Window;

// Mesmo tipo que o vk_mem_alloc.h declara (sem incluir o VMA aqui).
typedef struct VmaAllocator_T* VmaAllocator;

namespace Vertex::RHI::Vulkan
{
    struct ContextInfo
    {
        std::string deviceName;
        std::string deviceType;         // "dedicada", "integrada", "virtual", "por software"
        std::uint32_t apiVersion = 0;   // da placa (VK_MAKE_API_VERSION)
        std::uint32_t driverVersion = 0;
        std::uint32_t vendorId = 0;
        std::uint32_t loaderVersion = 0; // do carregador (instancia)
        std::uint32_t queueFamily = 0;
        bool canPresent = false;         // a fila apresenta na janela
        bool validation = false;         // camada de validacao ligada
        bool depthClipControl = false;   // VK_EXT_depth_clip_control: z de -1 a 1 como no OpenGL
        std::vector<std::string> devices; // todas as placas vistas (nome e versao)
    };

    struct ContextOptions
    {
        SDL_Window* window = nullptr;   // nullptr = sem janela (teste/probe)
        bool validation = false;        // liga VK_LAYER_KHRONOS_validation se existir
    };

    class VulkanContext
    {
    public:
        VulkanContext() = default;
        ~VulkanContext();

        VulkanContext(const VulkanContext&) = delete;
        VulkanContext& operator=(const VulkanContext&) = delete;

        // false + 'error' explica (sem driver, placa velha, falta recurso...).
        bool Create(const ContextOptions& options, std::string& error);
        void Destroy();

        bool IsReady() const { return device != VK_NULL_HANDLE; }
        const ContextInfo& GetInfo() const { return info; }

        VkInstance GetInstance() const { return instance; }
        VkPhysicalDevice GetPhysicalDevice() const { return physicalDevice; }
        VkDevice GetDevice() const { return device; }
        VkQueue GetQueue() const { return queue; }
        VkSurfaceKHR GetSurface() const { return surface; }
        VmaAllocator GetAllocator() const { return allocator; }

        // Mensagens da camada de validacao (erros e avisos) desde a criacao.
        int GetValidationMessages() const { return validationMessages; }

    private:
        ContextInfo info;
        VkInstance instance = VK_NULL_HANDLE;
        VkDebugUtilsMessengerEXT messenger = VK_NULL_HANDLE;
        VkSurfaceKHR surface = VK_NULL_HANDLE;
        VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
        VkDevice device = VK_NULL_HANDLE;
        VkQueue queue = VK_NULL_HANDLE;
        VmaAllocator allocator = nullptr;
        bool libraryLoaded = false;
        int validationMessages = 0;

        friend struct ContextCallbacks;
    };

    // Tenta criar tudo e desmonta. true = Vulkan 1.3 utilizavel nesta maquina.
    bool Probe(const ContextOptions& options, ContextInfo& info, std::string& error);

    std::string VersionText(std::uint32_t apiVersion);
}
