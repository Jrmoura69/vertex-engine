#pragma once

/*
    ================================================================
    RHI: a camada entre o renderizador e a placa de video
    ================================================================

    O renderizador (Renderer*, Texture, Shader, RenderTarget, ShadowMap,
    UIRenderer) NAO chama mais OpenGL. Ele pede para a RHI:
    "crie uma textura assim", "desenhe isto com este estado". Embaixo da
    RHI fica um backend:

        OpenGL 3.3   Engine/RHI/OpenGL/   (o padrao; o plano B)
        OpenGL ES 3.0  o mesmo backend em modo ES (celular; no PC com --gles)
        Vulkan 1.3   Engine/RHI/Vulkan/   (Vulkan puro; etapa 2: desenha cenas simples)

    Quem escolhe e quem abre a janela (Engine / editor):

        const SDL_WindowFlags extra = RHI::PrepareWindow(backend);
        window = SDL_CreateWindow(..., flags | extra);
        RHI::CreateDevice(backend, window);
        ...
        RHI::Get().CreateTexture(...);

    Regras para o backend novo funcionar igual:
      - recursos sao "handles" (um numero; 0 = nenhum), nunca nomes do OpenGL;
      - estado de desenho em pedacos neutros (profundidade, mistura, faces),
        que o backend Vulkan junta num "pipeline" antes do desenho;
      - o framebuffer 0 e a tela.

    Uniforms vao por nome (Shader::SetFloat("uTempo", ...)): o backend
    Vulkan monta o bloco de uniforms a partir da reflexao do SPIR-V.

    Coordenadas como no OpenGL: viewport, Blit e ReadPixels contam as linhas
    de baixo para cima, e a imagem guardada numa textura fica igual nos dois
    backends (o Vulkan so vira a imagem ao desenhar na tela).
*/

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

struct SDL_Window;

namespace Vertex::RHI
{
    enum class Backend
    {
        OpenGL,
        Vulkan,
        OpenGLES,     // OpenGL ES 3.0: celular (Android/iOS); no PC, com --gles para testar
    };

    const char* BackendName(Backend backend);

    // ---- Handles (0 = nenhum) ----
    template <typename Tag>
    struct Handle
    {
        std::uint32_t id = 0;

        bool IsValid() const { return id != 0; }
        explicit operator bool() const { return id != 0; }
        bool operator==(const Handle& other) const { return id == other.id; }
        bool operator!=(const Handle& other) const { return id != other.id; }
    };

    using TextureHandle = Handle<struct TextureTag>;
    using RenderbufferHandle = Handle<struct RenderbufferTag>;   // profundidade so para desenhar (nao e lida)
    using BufferHandle = Handle<struct BufferTag>;
    using VertexInputHandle = Handle<struct VertexInputTag>;     // como os vertices sao lidos dos buffers
    using FramebufferHandle = Handle<struct FramebufferTag>;     // 0 = a tela
    using ProgramHandle = Handle<struct ProgramTag>;

    // ---- Texturas ----
    enum class TextureType { Texture2D, Texture2DArray, Cube };

    enum class Format
    {
        RGBA8,
        SRGBA8,          // cor (albedo): o shader le em linear
        RGBA16F,         // luz sem limite (HDR)
        RG11B10F,        // HDR compacto
        R8,
        Depth24,
        Depth24Stencil8,
    };

    // Como os pixels estao na memoria (envio e leitura).
    enum class PixelLayout { RGBA, RGB, Red, Depth };
    enum class PixelType { UByte, HalfFloat, Float };

    enum class Filter { Nearest, Linear, LinearMipmapLinear };
    enum class Wrap { Repeat, ClampToEdge, ClampToBorder };

    struct SamplerState
    {
        Filter minFilter = Filter::Linear;
        Filter magFilter = Filter::Linear;
        Wrap wrapU = Wrap::ClampToEdge;
        Wrap wrapV = Wrap::ClampToEdge;
        Wrap wrapW = Wrap::ClampToEdge;
        bool setWrapW = false;           // cubos e pilhas tambem tem a 3a direcao
        bool whiteBorder = false;        // ClampToBorder com borda branca (sombras)
        float anisotropy = 0.0f;         // > 1 liga o filtro anisotropico
        bool disableCompare = false;     // textura de profundidade lida como numero
    };

    struct TextureDesc
    {
        TextureType type = TextureType::Texture2D;
        Format format = Format::RGBA8;
        int width = 0;
        int height = 0;
        int layers = 1;                  // Texture2DArray
        // Pixels iniciais do nivel 0 (2D: a imagem; Cube: nullptr; Array: nullptr ou todas as camadas).
        const void* data = nullptr;
        PixelLayout dataLayout = PixelLayout::RGBA;
        PixelType dataType = PixelType::UByte;
        // Alinhamento das linhas dos pixels enviados (1 para imagens sem preenchimento).
        int rowAlignment = 4;
    };

    struct TextureUpdate
    {
        int level = 0;
        int layer = 0;                   // camada da pilha ou face do cubo (0..5: +X -X +Y -Y +Z -Z)
        int x = 0, y = 0;
        int width = 0, height = 0;
        const void* data = nullptr;
        PixelLayout layout = PixelLayout::RGBA;
        PixelType type = PixelType::UByte;
        int rowAlignment = 4;
    };

    // ---- Buffers e entrada de vertices ----
    enum class BufferType { Vertex, Index };
    enum class BufferUsage { Static, Dynamic };

    enum class AttributeType { Float, UInt8, UInt16 };

    struct VertexAttribute
    {
        unsigned int location = 0;
        int components = 3;
        AttributeType type = AttributeType::Float;
        bool normalized = false;
        int stride = 0;
        std::size_t offset = 0;
        bool perInstance = false;        // le do buffer de instancias, um por instancia
    };

    struct VertexInputDesc
    {
        BufferHandle vertexBuffer;
        BufferHandle indexBuffer;
        BufferHandle instanceBuffer;
        const VertexAttribute* attributes = nullptr;
        int attributeCount = 0;
    };

    // ---- Estado de desenho ----
    enum class CompareFunc { Less, LessEqual, Always };
    enum class CullMode { None, Back };
    enum class BlendFactor { Zero, One, SrcAlpha, OneMinusSrcAlpha };

    struct BlendState
    {
        bool enabled = false;
        BlendFactor srcColor = BlendFactor::SrcAlpha;
        BlendFactor dstColor = BlendFactor::OneMinusSrcAlpha;
        BlendFactor srcAlpha = BlendFactor::SrcAlpha;
        BlendFactor dstAlpha = BlendFactor::OneMinusSrcAlpha;

        static BlendState Off() { return BlendState{}; }
        static BlendState Alpha() { BlendState b; b.enabled = true; return b; }
        // Cor misturada pelo alfa, mas o alfa do destino acumula (UI/linhas por cima).
        static BlendState AlphaKeepDestination()
        {
            BlendState b = Alpha();
            b.srcAlpha = BlendFactor::One;
            return b;
        }
        static BlendState Additive()
        {
            BlendState b;
            b.enabled = true;
            b.srcColor = b.srcAlpha = BlendFactor::One;
            b.dstColor = b.dstAlpha = BlendFactor::One;
            return b;
        }
    };

    enum class Primitive { Triangles, Lines };
    enum class IndexType { UInt32 };

    enum ClearFlags : unsigned int
    {
        ClearColor = 1u,
        ClearDepth = 2u,
    };

    enum class BlitMask { Color, Depth };

    // Algo preso num framebuffer: textura (nivel, camada/face) ou renderbuffer.
    struct Attachment
    {
        TextureHandle texture;
        RenderbufferHandle renderbuffer;
        int level = 0;
        int layer = -1;                  // -1 = textura 2D inteira; >= 0 = camada da pilha ou face do cubo
    };

    // Framebuffers ligados para desenhar e para ler (guardar e voltar).
    struct FramebufferBinding
    {
        FramebufferHandle draw;
        FramebufferHandle read;
    };

    struct DeviceInfo
    {
        std::string version;             // ex.: "4.5 (Core Profile) Mesa 25.0"
        std::string device;              // ex.: "llvmpipe (LLVM 20.1.2, 256 bits)"
        int maxTextureUnits = 16;          // texturas por shader (fragment)
        int maxCombinedTextureUnits = 32;  // unidades de textura que existem (os numeros usados no BindTexture)
        int maxTextureSize = 4096;
        float maxAnisotropy = 1.0f;
    };

    /*
        O dispositivo grafico. Um so por programa (RHI::Get()).
        Todas as funcoes rodam na thread que criou o dispositivo.
    */
    class Device
    {
    public:
        virtual ~Device() = default;

        virtual Backend GetBackend() const = 0;
        virtual const DeviceInfo& GetInfo() const = 0;

        // ---- Janela ----
        virtual void Present() = 0;
        virtual void SetVSync(bool enabled) = 0;
        virtual void MakeCurrent() = 0;
        virtual void GetDrawableSize(int& width, int& height) const = 0;
        // Para a interface do editor (Dear ImGui): contexto nativo do backend.
        virtual void* GetNativeContext() const = 0;

        // ---- Texturas ----
        virtual TextureHandle CreateTexture(const TextureDesc& desc) = 0;
        virtual void UpdateTexture(TextureHandle texture, const TextureUpdate& update) = 0;
        virtual void GenerateMipmaps(TextureHandle texture) = 0;
        virtual void SetSampler(TextureHandle texture, const SamplerState& sampler) = 0;
        virtual void DestroyTexture(TextureHandle& texture) = 0;
        virtual void BindTexture(unsigned int unit, TextureHandle texture) = 0;
        // Solta o que estiver na unidade (do tipo indicado).
        virtual void UnbindTexture(unsigned int unit, TextureType type = TextureType::Texture2D) = 0;
        // Numero que a interface (ImGui::Image) usa para mostrar a textura.
        virtual std::uintptr_t NativeTexture(TextureHandle texture) const = 0;
        virtual TextureType GetTextureType(TextureHandle texture) const = 0;

        virtual RenderbufferHandle CreateRenderbuffer(Format format, int width, int height) = 0;
        virtual void DestroyRenderbuffer(RenderbufferHandle& renderbuffer) = 0;

        // ---- Buffers ----
        virtual BufferHandle CreateBuffer(BufferType type, std::size_t size, const void* data, BufferUsage usage) = 0;
        // Novo tamanho (o conteudo antigo some).
        virtual void ReallocateBuffer(BufferHandle buffer, std::size_t size, const void* data, BufferUsage usage) = 0;
        virtual void UpdateBuffer(BufferHandle buffer, std::size_t offset, std::size_t size, const void* data) = 0;
        virtual void DestroyBuffer(BufferHandle& buffer) = 0;

        virtual VertexInputHandle CreateVertexInput(const VertexInputDesc& desc) = 0;
        // Liga atributos por instancia a 'input' lendo de 'buffer' a partir de byteOffset
        // (desenho instanciado em pedacos do mesmo buffer). Deixa 'input' ligado.
        virtual void SetInstanceAttributes(VertexInputHandle input, BufferHandle buffer, const VertexAttribute* attributes, int count, std::size_t byteOffset) = 0;
        virtual void DestroyVertexInput(VertexInputHandle& input) = 0;

        // ---- Programas (shaders) ----
        // Devolve 0 e preenche 'log' se nao compilar/ligar.
        virtual ProgramHandle CreateProgram(const char* vertexSource, const char* fragmentSource, const char* label, std::string& log) = 0;
        virtual void DestroyProgram(ProgramHandle& program) = 0;
        virtual void UseProgram(ProgramHandle program) = 0;
        virtual int GetUniformLocation(ProgramHandle program, const char* name) = 0;
        virtual void SetUniformInt(int location, int value) = 0;
        virtual void SetUniformFloat(int location, float value) = 0;
        virtual void SetUniformVec2(int location, float x, float y) = 0;
        virtual void SetUniformVec3(int location, float x, float y, float z) = 0;
        virtual void SetUniformVec4(int location, float x, float y, float z, float w) = 0;
        virtual void SetUniformMat4(int location, const float* matrices, int count) = 0;

        // ---- Framebuffers ----
        virtual FramebufferHandle CreateFramebuffer() = 0;
        virtual void AttachColor(FramebufferHandle framebuffer, int index, const Attachment& attachment) = 0;
        virtual void AttachDepth(FramebufferHandle framebuffer, const Attachment& attachment, bool withStencil = false) = 0;
        // Quantas cores sao desenhadas (0 = so profundidade).
        virtual void SetColorTargets(FramebufferHandle framebuffer, int count) = 0;
        virtual bool IsFramebufferComplete(FramebufferHandle framebuffer, unsigned int* status = nullptr) = 0;
        virtual void DestroyFramebuffer(FramebufferHandle& framebuffer) = 0;

        virtual void BindFramebuffer(FramebufferHandle framebuffer) = 0;
        virtual FramebufferHandle GetBoundFramebuffer() const = 0;
        virtual FramebufferBinding SaveFramebufferBinding() const = 0;
        virtual void RestoreFramebufferBinding(const FramebufferBinding& binding) = 0;
        virtual void SetViewport(int x, int y, int width, int height) = 0;
        virtual void GetViewport(int out[4]) const = 0;
        virtual void Clear(unsigned int flags, float r = 0.0f, float g = 0.0f, float b = 0.0f, float a = 1.0f) = 0;

        // Copia de um framebuffer para outro (dst 0 = tela). Depois, 'source'
        // fica ligado para leitura e 'destination' para desenho.
        virtual void Blit(FramebufferHandle source, FramebufferHandle destination, int sx0, int sy0, int sx1, int sy1,
                          int dx0, int dy0, int dx1, int dy1, BlitMask mask, Filter filter) = 0;
        // Le pixels (colorIndex = qual cor; -1 = nao muda qual cor e lida;
        // para profundidade use layout Depth).
        virtual void ReadPixels(FramebufferHandle source, int colorIndex, int x, int y, int width, int height,
                                PixelLayout layout, PixelType type, void* out, int rowAlignment = 4) = 0;

        // ---- Estado ----
        virtual void SetDepthTest(bool enabled) = 0;
        virtual void SetDepthWrite(bool enabled) = 0;
        virtual void SetDepthFunc(CompareFunc func) = 0;
        virtual void SetCullMode(CullMode mode) = 0;
        virtual void SetBlend(const BlendState& blend) = 0;
        virtual void SetWireframe(bool enabled) = 0;
        virtual void SetSeamlessCubemaps(bool enabled) = 0;
        // Estado padrao da engine (profundidade LESS, faces de tras cortadas, sem mistura).
        virtual void ResetState() = 0;

        // ---- Desenho ----
        virtual void BindVertexInput(VertexInputHandle input) = 0;
        virtual void Draw(Primitive primitive, int first, int count) = 0;
        virtual void DrawIndexed(Primitive primitive, int count, IndexType type, std::size_t offset = 0) = 0;
        virtual void DrawIndexedInstanced(Primitive primitive, int count, IndexType type, int instances, std::size_t offset = 0) = 0;

        // ---- Depuracao ----
        // Proximo erro guardado pelo backend (0 = nenhum). Chame ate dar 0 para limpar.
        virtual unsigned int PopError() = 0;
    };

    // Ajusta o SDL antes de criar a janela e devolve as flags extras dela.
    unsigned long long PrepareWindow(Backend backend);

    // Cria o dispositivo para a janela (que precisa ter sido criada com PrepareWindow).
    // false: GetLastError() explica (sem driver, placa sem Vulkan 1.3...).
    bool CreateDevice(Backend backend, SDL_Window* window);
    const std::string& GetLastError();

    // O backend foi compilado nesta engine (Vulkan precisa do glslang no build).
    bool IsBackendCompiled(Backend backend);

    // Escolha do backend ao abrir. Auto: tenta o Vulkan e, se a placa ou o
    // driver nao der (ou faltar o SPIR-V), abre com OpenGL.
    enum class Preference
    {
        Auto,
        OpenGL,
        Vulkan,
        OpenGLES
    };

    // Ordem de tentativa para a preferencia.
    std::vector<Backend> BackendOrder(Preference preference);

    // Le "--gl" / "--opengl" / "--vulkan" / "--gles" / "--auto". false: nao e uma dessas.
    bool ParsePreferenceFlag(const char* argument, Preference& out);

    // VERTEX_BACKEND=gl|vulkan|gles|auto muda a preferencia (util para testes).
    Preference ApplyEnvironment(Preference preference);

    const char* PreferenceName(Preference preference);
    void DestroyDevice();

    bool IsReady();
    Device& Get();
}
