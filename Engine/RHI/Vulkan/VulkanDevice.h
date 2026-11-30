#pragma once

/*
    Backend Vulkan da RHI (Vulkan puro, 1.3).

    O renderizador fala com a RHI do jeito "OpenGL" (liga um framebuffer,
    muda o estado, desenha). Este backend traduz isso para o Vulkan:

      - Comandos: tudo vai para o command buffer do quadro. Ao desenhar, ele
        abre um "rendering" (dynamic rendering) no framebuffer ligado e so fecha
        quando precisa (outro framebuffer, copia, envio de dados, Present).
      - Estado -> pipeline: profundidade, faces, mistura, arame, formato dos
        vertices e das imagens viram uma chave; cada chave nova cria um
        VkPipeline, guardado para os proximos desenhos.
      - Uniforms: cada programa tem uma copia do bloco VertexUniforms (lida da
        reflexao). SetUniform* escreve nela; no desenho o bloco vai para um
        buffer do quadro e entra num descriptor set com as texturas.
      - Texturas: o Shader faz SetInt("uTextura", 3) como no OpenGL; o backend
        guarda que aquela textura le da unidade 3 e liga o que estiver la.
      - Memoria: VMA. Envio de pixels e de buffers passa por um buffer de
        "staging" do quadro e e copiado na ordem dos comandos (igual ao OpenGL).
      - Imagens ficam sempre no layout GENERAL, com barreiras completas entre
        passos. Simples e correto; a etapa 3 refina onde pesar.
      - Coordenadas: as imagens guardadas ficam iguais as do OpenGL (linha 0 =
        baixo). So o desenho na tela (framebuffer 0) e virado.
      - 2 quadros em voo; recurso apagado espera o quadro que o usou terminar.

    So existe com VERTEX_VULKAN.
*/

#include "../RHI.h"
#include "../ShaderReflection.h"
#include "VulkanContext.h"

#include <vk_mem_alloc.h>

#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace Vertex::RHI::Vulkan
{
    template <typename T>
    T MakeVk(VkStructureType type)
    {
        T value{};
        value.sType = type;
        return value;
    }

    // Numeros do backend (o teste e o painel de estatisticas leem).
    struct DeviceStats
    {
        int pipelines = 0;           // criados desde o inicio
        int programs = 0;            // vivos
        int textures = 0;            // vivas (inclui renderbuffers)
        int buffers = 0;             // vivos
        int framesPresented = 0;
        int flushes = 0;             // esperas no meio do quadro (ReadPixels)
        int swapchainRebuilds = 0;
        int drawsThisFrame = 0;
        int renderPassesThisFrame = 0;
    };

    class VulkanDevice final : public Device
    {
    public:
        VulkanDevice() = default;
        ~VulkanDevice() override;

        bool Initialize(SDL_Window* window, std::string& error);

        const VulkanContext& GetContext() const { return context; }

        // ---- Interface do editor (Dear ImGui) ----
        // O que o imgui_impl_vulkan precisa para iniciar.
        struct OverlayInfo
        {
            VkInstance instance = VK_NULL_HANDLE;
            VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
            VkDevice device = VK_NULL_HANDLE;
            std::uint32_t queueFamily = 0;
            VkQueue queue = VK_NULL_HANDLE;
            VkPipelineCache pipelineCache = VK_NULL_HANDLE;
            VkFormat format = VK_FORMAT_UNDEFINED;   // formato da tela
            std::uint32_t imageCount = 2;
        };
        OverlayInfo GetOverlayInfo() const;

        // Grava comandos direto na imagem da tela (so cor, sem virar: a
        // interface ja desenha com y para baixo). Usado pelo ImGui.
        void RecordOnScreen(const std::function<void(VkCommandBuffer)>& record);

        // NativeTexture() vira o id de textura do ImGui (um descriptor set) quando
        // estes ganchos estao ligados. Sem eles, devolve o numero da textura.
        using UiTextureAdd = std::function<std::uintptr_t(VkImageView)>;
        using UiTextureRemove = std::function<void(std::uintptr_t)>;
        void SetUiTextureHooks(UiTextureAdd add, UiTextureRemove remove);

        // Espera a placa terminar tudo (antes de desligar o ImGui, por exemplo).
        void WaitIdle();
        const DeviceStats& GetStats() const { return stats; }
        bool HasSwapchain() const { return swapchain != VK_NULL_HANDLE; }

        Backend GetBackend() const override { return Backend::Vulkan; }
        const DeviceInfo& GetInfo() const override { return info; }

        // ---- Janela ----
        void Present() override;
        void SetVSync(bool enabled) override;
        void MakeCurrent() override {}
        void GetDrawableSize(int& width, int& height) const override;
        void* GetNativeContext() const override { return const_cast<VulkanContext*>(&context); }

        // ---- Texturas ----
        TextureHandle CreateTexture(const TextureDesc& desc) override;
        void UpdateTexture(TextureHandle texture, const TextureUpdate& update) override;
        void GenerateMipmaps(TextureHandle texture) override;
        void SetSampler(TextureHandle texture, const SamplerState& sampler) override;
        void DestroyTexture(TextureHandle& texture) override;
        void BindTexture(unsigned int unit, TextureHandle texture) override;
        void UnbindTexture(unsigned int unit, TextureType type) override;
        std::uintptr_t NativeTexture(TextureHandle texture) const override;
        TextureType GetTextureType(TextureHandle texture) const override;

        RenderbufferHandle CreateRenderbuffer(Format format, int width, int height) override;
        void DestroyRenderbuffer(RenderbufferHandle& renderbuffer) override;

        // ---- Buffers ----
        BufferHandle CreateBuffer(BufferType type, std::size_t size, const void* data, BufferUsage usage) override;
        void ReallocateBuffer(BufferHandle buffer, std::size_t size, const void* data, BufferUsage usage) override;
        void UpdateBuffer(BufferHandle buffer, std::size_t offset, std::size_t size, const void* data) override;
        void DestroyBuffer(BufferHandle& buffer) override;

        VertexInputHandle CreateVertexInput(const VertexInputDesc& desc) override;
        void SetInstanceAttributes(VertexInputHandle input, BufferHandle buffer, const VertexAttribute* attributes, int count, std::size_t byteOffset) override;
        void DestroyVertexInput(VertexInputHandle& input) override;

        // ---- Programas ----
        ProgramHandle CreateProgram(const char* vertexSource, const char* fragmentSource, const char* label, std::string& log) override;
        void DestroyProgram(ProgramHandle& program) override;
        void UseProgram(ProgramHandle program) override;
        int GetUniformLocation(ProgramHandle program, const char* name) override;
        void SetUniformInt(int location, int value) override;
        void SetUniformFloat(int location, float value) override;
        void SetUniformVec2(int location, float x, float y) override;
        void SetUniformVec3(int location, float x, float y, float z) override;
        void SetUniformVec4(int location, float x, float y, float z, float w) override;
        void SetUniformMat4(int location, const float* matrices, int count) override;

        // ---- Framebuffers ----
        FramebufferHandle CreateFramebuffer() override;
        void AttachColor(FramebufferHandle framebuffer, int index, const Attachment& attachment) override;
        void AttachDepth(FramebufferHandle framebuffer, const Attachment& attachment, bool withStencil) override;
        void SetColorTargets(FramebufferHandle framebuffer, int count) override;
        bool IsFramebufferComplete(FramebufferHandle framebuffer, unsigned int* status) override;
        void DestroyFramebuffer(FramebufferHandle& framebuffer) override;

        void BindFramebuffer(FramebufferHandle framebuffer) override;
        FramebufferHandle GetBoundFramebuffer() const override { return drawFramebuffer; }
        FramebufferBinding SaveFramebufferBinding() const override { return { drawFramebuffer, readFramebuffer }; }
        void RestoreFramebufferBinding(const FramebufferBinding& binding) override;
        void SetViewport(int x, int y, int width, int height) override;
        void GetViewport(int out[4]) const override;
        void Clear(unsigned int flags, float r, float g, float b, float a) override;

        void Blit(FramebufferHandle source, FramebufferHandle destination, int sx0, int sy0, int sx1, int sy1,
                  int dx0, int dy0, int dx1, int dy1, BlitMask mask, Filter filter) override;
        void ReadPixels(FramebufferHandle source, int colorIndex, int x, int y, int width, int height,
                        PixelLayout layout, PixelType type, void* out, int rowAlignment) override;

        // ---- Estado ----
        void SetDepthTest(bool enabled) override { state.depthTest = enabled; }
        void SetDepthWrite(bool enabled) override { state.depthWrite = enabled; }
        void SetDepthFunc(CompareFunc func) override { state.depthFunc = func; }
        void SetCullMode(CullMode mode) override { state.cull = mode; }
        void SetBlend(const BlendState& blend) override { state.blend = blend; }
        void SetWireframe(bool enabled) override { state.wireframe = enabled; }
        void SetSeamlessCubemaps(bool) override {}   // o Vulkan sempre filtra cubos sem costura
        void ResetState() override;

        // ---- Desenho ----
        void BindVertexInput(VertexInputHandle input) override { currentInput = input; }
        void Draw(Primitive primitive, int first, int count) override;
        void DrawIndexed(Primitive primitive, int count, IndexType type, std::size_t offset) override;
        void DrawIndexedInstanced(Primitive primitive, int count, IndexType type, int instances, std::size_t offset) override;

        unsigned int PopError() override;

    private:
        // ---- Tipos internos ----
        struct FormatInfo
        {
            VkFormat format = VK_FORMAT_UNDEFINED;
            VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT;
            int texelSize = 4;
            bool depth = false;
            bool stencil = false;
        };

        struct Image
        {
            VkImage image = VK_NULL_HANDLE;
            VmaAllocation allocation = nullptr;
            VkImageView view = VK_NULL_HANDLE;        // para ler no shader (todas as camadas e niveis)
            VkSampler sampler = VK_NULL_HANDLE;
            TextureType type = TextureType::Texture2D;
            Format format = Format::RGBA8;
            FormatInfo vk;
            int width = 0;
            int height = 0;
            int layers = 1;                           // cubo = 6
            int mipLevels = 1;
            bool renderbuffer = false;
            std::uintptr_t uiTexture = 0;             // id no ImGui (descriptor set), criado sob pedido
            bool mipmapped = true;                    // o sampler usa mipmaps (senao o ImGui le so o nivel 0)
            std::unordered_map<std::uint32_t, VkImageView> attachmentViews;   // (nivel << 16) | camada
        };

        struct Buffer
        {
            VkBuffer buffer = VK_NULL_HANDLE;
            VmaAllocation allocation = nullptr;
            std::size_t size = 0;
            BufferType type = BufferType::Vertex;
        };

        struct VertexLayout
        {
            std::vector<VertexAttribute> attributes;
            std::uint32_t vertexStride = 0;
            std::uint32_t instanceStride = 0;
            bool usesVertex = false;
            bool usesInstance = false;
        };

        struct VertexInput
        {
            BufferHandle vertexBuffer;
            BufferHandle indexBuffer;
            BufferHandle instanceBuffer;
            std::vector<VertexAttribute> attributes;
            std::size_t instanceOffset = 0;
            std::uint32_t layout = 0;
        };

        struct Framebuffer
        {
            std::array<Attachment, 8> colors{};
            std::array<bool, 8> hasColor{};
            Attachment depth;
            bool hasDepth = false;
            int colorTargets = 1;                     // como o OpenGL: so a cor 0 ate SetColorTargets
            int readIndex = 0;
        };

        struct Program
        {
            VkShaderModule vertex = VK_NULL_HANDLE;
            VkShaderModule fragment = VK_NULL_HANDLE;
            ShaderReflection reflection;
            VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
            VkPipelineLayout layout = VK_NULL_HANDLE;
            std::vector<std::uint8_t> block;          // copia do bloco de uniforms (std140)
            std::vector<int> samplerUnits;            // unidade de textura de cada sampler
            std::vector<std::uint32_t> vertexInputs;  // locations que o vertex shader le (do SPIR-V)
            std::string label;
        };

        struct DrawState
        {
            bool depthTest = false;                   // padrao do OpenGL
            bool depthWrite = true;
            CompareFunc depthFunc = CompareFunc::Less;
            CullMode cull = CullMode::None;
            BlendState blend;
            bool wireframe = false;
        };

        // Sem valores padrao: e zerada com memset (os bytes viram o hash).
        struct PipelineKey
        {
            std::uint32_t program;
            std::uint32_t layout;
            std::uint8_t primitive, depthTest, depthWrite, depthFunc;
            std::uint8_t cull, flipped, wireframe, colorCount;
            std::uint8_t blend[5];
            std::uint8_t pad[3];
            VkFormat colors[8];
            VkFormat depth;
            VkFormat stencil;
        };
        static_assert(sizeof(PipelineKey) == 64, "PipelineKey sem buracos");

        struct PipelineKeyHash { std::size_t operator()(const PipelineKey& key) const; };
        struct PipelineKeyEqual { bool operator()(const PipelineKey& a, const PipelineKey& b) const; };

        struct UploadChunk
        {
            VkBuffer buffer = VK_NULL_HANDLE;
            VmaAllocation allocation = nullptr;
            std::uint8_t* mapped = nullptr;
            std::size_t size = 0;
            std::size_t used = 0;
        };

        struct UploadSpace
        {
            VkBuffer buffer = VK_NULL_HANDLE;
            VkDeviceSize offset = 0;
            std::uint8_t* data = nullptr;
            VmaAllocation allocation = nullptr;
        };

        struct Frame
        {
            VkCommandPool pool = VK_NULL_HANDLE;
            VkCommandBuffer commands = VK_NULL_HANDLE;
            VkFence fence = VK_NULL_HANDLE;
            VkSemaphore imageAcquired = VK_NULL_HANDLE;
            std::vector<VkDescriptorPool> descriptorPools;
            std::size_t descriptorPool = 0;
            std::vector<UploadChunk> chunks;
            std::size_t chunk = 0;
            std::vector<std::function<void()>> deletions;
        };

        // O que esta preso no "rendering" aberto.
        struct RenderTargets
        {
            VkImageView colorViews[8] = {};
            VkImage colorImages[8] = {};
            VkFormat colorFormats[8] = {};
            int colorCount = 0;
            VkImageView depthView = VK_NULL_HANDLE;
            VkFormat depthFormat = VK_FORMAT_UNDEFINED;
            VkFormat stencilFormat = VK_FORMAT_UNDEFINED;
            VkExtent2D extent{};
            bool flipped = false;                     // a tela: imagem virada
        };

        // ---- Quadros e comandos (VulkanDevice.cpp) ----
        VkCommandBuffer Cmd() const { return frames[frameIndex].commands; }
        void BeginCommands();
        void SubmitFrame(bool present);
        void Flush();
        void PrepareFrame(Frame& frame);
        void Defer(std::function<void()> fn);
        void FullBarrier();
        void HostReadBarrier();
        void ImageBarrier(VkImage image, VkImageAspectFlags aspect, VkImageLayout from, VkImageLayout to);
        UploadSpace Upload(std::size_t size, std::size_t alignment);
        void Fail(const char* what, VkResult result);

        // ---- Tela ----
        bool CreateSwapchain(std::string& error);
        void DestroySwapchainResources(bool deferDepth);
        bool AcquireScreen();

        // ---- Rendering ----
        bool CollectTargets(FramebufferHandle framebuffer, RenderTargets& out);
        bool BeginRendering(FramebufferHandle framebuffer, unsigned int clearFlags, const float clearColor[4]);
        void EndRendering();
        bool PrepareDraw(Primitive primitive, bool indexed);

        // ---- Recursos (VulkanResources.cpp) ----
        FormatInfo GetFormatInfo(Format format) const;
        Image* FindImage(std::uint32_t id);
        const Image* FindImage(std::uint32_t id) const;
        Buffer* FindBuffer(BufferHandle handle);
        std::uint32_t CreateImage(TextureType type, Format format, int width, int height, int layers, bool renderbuffer);
        void DestroyImageNow(Image& image);
        VkImageView AttachmentView(Image& image, int level, int layer);
        void UploadPixels(Image& image, int level, int layer, int x, int y, int width, int height,
                          const void* data, PixelLayout layout, PixelType type, int rowAlignment);
        VkSampler GetSampler(const SamplerState& state);
        bool CreateBufferObject(Buffer& buffer, std::size_t size);
        std::uint32_t LayoutId(const std::vector<VertexAttribute>& attributes);

        // ---- Programas e pipelines (VulkanPrograms.cpp) ----
        bool FindProgramFiles(const char* vertexSource, const char* fragmentSource, std::string& folder);
        VkPipeline GetPipeline(const PipelineKey& key);
        VkDescriptorSet AllocateDescriptorSet(VkDescriptorSetLayout layout);
        bool BindProgramResources(Program& program);
        void DestroyProgramNow(Program& program);

        // ---- Dados ----
        VulkanContext context;
        DeviceInfo info;
        DeviceStats stats;
        SDL_Window* window = nullptr;
        VkPhysicalDeviceProperties properties{};
        VkPhysicalDeviceFeatures features{};
        VkPipelineCache pipelineCache = VK_NULL_HANDLE;
        FormatInfo depth24;
        FormatInfo depth24Stencil8;

        static constexpr int FramesInFlight = 2;
        std::array<Frame, FramesInFlight> frames{};
        int frameIndex = 0;
        bool recording = false;

        // Tela (swapchain)
        VkSwapchainKHR swapchain = VK_NULL_HANDLE;
        VkFormat swapchainFormat = VK_FORMAT_UNDEFINED;
        VkExtent2D swapchainExtent{};
        std::vector<VkImage> swapchainImages;
        std::vector<VkImageView> swapchainViews;
        std::vector<VkSemaphore> renderFinished;     // um por imagem da swapchain
        std::uint32_t screenDepth = 0;               // imagem de profundidade da tela
        std::uint32_t imageIndex = 0;
        bool imageAcquired = false;
        bool waitAcquire = false;
        bool rebuildSwapchain = false;
        bool vsync = true;

        // Rendering aberto
        bool rendering = false;
        FramebufferHandle renderingFramebuffer;
        RenderTargets targets;
        VkPipeline boundPipeline = VK_NULL_HANDLE;

        // Estado no estilo OpenGL
        DrawState state;
        FramebufferHandle drawFramebuffer;
        FramebufferHandle readFramebuffer;
        int viewport[4] = { 0, 0, 0, 0 };
        ProgramHandle currentProgram;
        VertexInputHandle currentInput;
        static constexpr int TextureUnits = 32;
        // Como no OpenGL, cada unidade guarda uma textura por tipo (2D, pilha, cubo):
        // ligar um cubo na unidade 3 nao solta a textura 2D que estava nela.
        std::array<std::array<TextureHandle, 3>, TextureUnits> units{};

        // Recursos (id -> objeto). Texturas e renderbuffers dividem os numeros.
        std::uint32_t nextId = 1;
        std::unordered_map<std::uint32_t, std::unique_ptr<Image>> images;
        std::unordered_map<std::uint32_t, std::unique_ptr<Buffer>> buffers;
        std::unordered_map<std::uint32_t, VertexInput> inputs;
        std::unordered_map<std::uint32_t, Framebuffer> framebuffers;
        std::unordered_map<std::uint32_t, std::unique_ptr<Program>> programs;
        std::unordered_map<PipelineKey, VkPipeline, PipelineKeyHash, PipelineKeyEqual> pipelines;
        std::unordered_map<std::uint64_t, VkSampler> samplers;
        std::vector<VertexLayout> layouts;           // layout 0 = sem vertices
        std::unordered_map<std::string, std::uint32_t> layoutIds;
        std::unordered_map<std::string, std::string> programFolders;   // fontes GLSL -> pasta do SPIR-V
        bool programFoldersLoaded = false;

        // Atributo que a malha nao tem: o OpenGL entrega (0, 0, 0, 1). Binding 2.
        BufferHandle defaultAttribute;

        // Texturas vazias (pretas) para sampler sem textura ligada.
        std::uint32_t dummy2D = 0;
        std::uint32_t dummyArray = 0;
        std::uint32_t dummyCube = 0;

        std::deque<unsigned int> errors;

        UiTextureAdd uiTextureAdd;
        UiTextureRemove uiTextureRemove;
        std::uint32_t uiGeneration = 0;              // muda a cada SetUiTextureHooks (ids antigos nao valem mais)
    };
}
