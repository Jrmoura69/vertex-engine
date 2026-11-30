#include "DebugUI.h"

#include "../Core/FileSystem.h"
#include "../RHI/RHI.h"

#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl3.h>
#include <ImGuizmo.h>

#if defined(VERTEX_VULKAN)
#include "../RHI/Vulkan/VulkanDevice.h"
#include <imgui_impl_vulkan.h>
#endif

#include <iostream>
#include <string>

namespace Vertex
{
    DebugUI::DebugUI()
        : initialized(false),
          visible(false),
          frameStarted(false),
          autoDockSpace(true)
    {
    }

    DebugUI::~DebugUI()
    {
        Shutdown();
    }

    bool DebugUI::Initialize(SDL_Window* window, SDL_GLContext context)
    {
        if (initialized)
        {
            return true;
        }

        vulkan = RHI::IsReady() && RHI::Get().GetBackend() == RHI::Backend::Vulkan;

        if (!window || (!vulkan && !context))
        {
            return false;
        }

        IMGUI_CHECKVERSION();
        ImGui::CreateContext();

        ImGuiIO& io = ImGui::GetIO();
        // Sem navegacao por teclado: com ela, uma janela de ferramentas
        // focada "segura" o teclado inteiro e os atalhos do jogo param.
        // Assim o teclado so vai para o ImGui ao digitar num campo de texto.

        // Docking: janelas encaixaveis nas bordas e em abas.
        // (Multi-viewport, janelas fora da janela do jogo, fica desligado.)
        io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;

        // Arranjo das janelas salvo na pasta do executavel.
        if (layoutFile.empty())
        {
            layoutFile = FileSystem::UserDataPath("imgui_layout.ini");
        }

        io.IniFilename = layoutFile.c_str();

        ImGui::StyleColorsDark();
        ImGui::GetStyle().WindowRounding = 4.0f;
        ImGui::GetStyle().FrameRounding = 3.0f;

        // Mesma fonte do jogo (com acentos). Se nao achar, usa a padrao.
        const std::string fontPath = FileSystem::ResolvePath("Assets/Fonts/DejaVuSans.ttf");

        if (FileSystem::Exists(fontPath))
        {
            io.Fonts->AddFontFromFileTTF(fontPath.c_str(), 16.0f);
        }

        if (vulkan)
        {
#if defined(VERTEX_VULKAN)
            auto* device = dynamic_cast<RHI::Vulkan::VulkanDevice*>(&RHI::Get());

            if (!device || !ImGui_ImplSDL3_InitForVulkan(window))
            {
                std::cerr << "DebugUI: falha ao iniciar o ImGui (SDL3/Vulkan).\n";
                ImGui::DestroyContext();
                return false;
            }

            const RHI::Vulkan::VulkanDevice::OverlayInfo overlay = device->GetOverlayInfo();
            static VkFormat screenFormat = VK_FORMAT_UNDEFINED;   // o ImGui guarda o ponteiro
            screenFormat = overlay.format;

            ImGui_ImplVulkan_InitInfo init{};
            init.ApiVersion = VK_API_VERSION_1_3;
            init.Instance = overlay.instance;
            init.PhysicalDevice = overlay.physicalDevice;
            init.Device = overlay.device;
            init.QueueFamily = overlay.queueFamily;
            init.Queue = overlay.queue;
            init.DescriptorPoolSize = 512;          // fonte + imagens mostradas na interface
            init.MinImageCount = 2;
            init.ImageCount = overlay.imageCount;
            init.PipelineCache = overlay.pipelineCache;
            init.UseDynamicRendering = true;
            init.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
            init.PipelineInfoMain.PipelineRenderingCreateInfo = {};
            init.PipelineInfoMain.PipelineRenderingCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
            init.PipelineInfoMain.PipelineRenderingCreateInfo.colorAttachmentCount = 1;
            init.PipelineInfoMain.PipelineRenderingCreateInfo.pColorAttachmentFormats = &screenFormat;
            init.CheckVkResultFn = [](VkResult result)
            {
                if (result < 0) std::cerr << "DebugUI (Vulkan): erro " << static_cast<int>(result) << "\n";
            };

            if (!ImGui_ImplVulkan_Init(&init))
            {
                std::cerr << "DebugUI: falha ao iniciar o ImGui (Vulkan).\n";
                ImGui_ImplSDL3_Shutdown();
                ImGui::DestroyContext();
                return false;
            }

            // Texture::GetID() / RenderTarget::GetColorTexture() viram ids do ImGui.
            device->SetUiTextureHooks(
                [](VkImageView view) { return reinterpret_cast<std::uintptr_t>(ImGui_ImplVulkan_AddTexture(view, VK_IMAGE_LAYOUT_GENERAL)); },
                [](std::uintptr_t id) { ImGui_ImplVulkan_RemoveTexture(reinterpret_cast<VkDescriptorSet>(id)); });
#else
            ImGui::DestroyContext();
            return false;
#endif
        }
        else
        {
            if (!ImGui_ImplSDL3_InitForOpenGL(window, context))
            {
                std::cerr << "DebugUI: falha ao iniciar o ImGui (SDL3).\n";
                ImGui::DestroyContext();
                return false;
            }

            const bool es = RHI::IsReady() && RHI::Get().GetBackend() == RHI::Backend::OpenGLES;
            if (!ImGui_ImplOpenGL3_Init(es ? "#version 300 es" : "#version 330 core"))
            {
                std::cerr << "DebugUI: falha ao iniciar o ImGui (OpenGL).\n";
                ImGui_ImplSDL3_Shutdown();
                ImGui::DestroyContext();
                return false;
            }
        }

        initialized = true;

        return true;
    }

    void DebugUI::Shutdown()
    {
        if (!initialized)
        {
            return;
        }

        if (vulkan)
        {
#if defined(VERTEX_VULKAN)
            if (auto* device = RHI::IsReady() ? dynamic_cast<RHI::Vulkan::VulkanDevice*>(&RHI::Get()) : nullptr)
            {
                device->WaitIdle();                 // a placa pode estar desenhando a interface ainda
                device->SetUiTextureHooks(nullptr, nullptr);
            }
            ImGui_ImplVulkan_Shutdown();
#endif
        }
        else
        {
            ImGui_ImplOpenGL3_Shutdown();
        }

        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();

        initialized = false;
        frameStarted = false;
    }

    bool DebugUI::IsInitialized() const
    {
        return initialized;
    }

    void DebugUI::SetLayoutFile(const std::string& path)
    {
        layoutFile = path;
    }

    void DebugUI::SetAutoDockSpace(bool enabled)
    {
        autoDockSpace = enabled;
    }

    void DebugUI::SetVisible(bool newVisible)
    {
        visible = newVisible;
    }

    bool DebugUI::IsVisible() const
    {
        return visible && initialized;
    }

    void DebugUI::ProcessEvent(const SDL_Event& event)
    {
        if (initialized)
        {
            ImGui_ImplSDL3_ProcessEvent(&event);
        }
    }

    bool DebugUI::WantsMouse() const
    {
        return IsVisible() && ImGui::GetIO().WantCaptureMouse;
    }

    bool DebugUI::WantsKeyboard() const
    {
        return IsVisible() && ImGui::GetIO().WantCaptureKeyboard;
    }

    void DebugUI::BeginFrame()
    {
        if (!initialized)
        {
            return;
        }

        if (vulkan)
        {
#if defined(VERTEX_VULKAN)
            ImGui_ImplVulkan_NewFrame();
#endif
        }
        else
        {
            ImGui_ImplOpenGL3_NewFrame();
        }
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();

        // Area de encaixe cobrindo a tela. PassthruCentralNode: o meio
        // fica transparente (o jogo aparece) e nao bloqueia o mouse.
        if (autoDockSpace)
        {
            ImGui::DockSpaceOverViewport(0, nullptr, ImGuiDockNodeFlags_PassthruCentralNode);
        }

        // ImGuizmo precisa comecar o frame junto com o ImGui.
        ImGuizmo::BeginFrame();

        frameStarted = true;
    }

    void DebugUI::EndFrame()
    {
        if (!initialized || !frameStarted)
        {
            return;
        }

        ImGui::Render();

        if (vulkan)
        {
#if defined(VERTEX_VULKAN)
            if (auto* device = dynamic_cast<RHI::Vulkan::VulkanDevice*>(&RHI::Get()))
            {
                ImDrawData* data = ImGui::GetDrawData();
                device->RecordOnScreen([data](VkCommandBuffer commands) { ImGui_ImplVulkan_RenderDrawData(data, commands); });
            }
#endif
        }
        else
        {
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        }

        frameStarted = false;
    }
}
