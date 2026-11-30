// Backend OpenGL 3.3 da RHI. E o UNICO lugar da engine que chama OpenGL
// (junto com GL.h/GL.cpp, que carregam as funcoes). O editor ainda usa o
// backend OpenGL do Dear ImGui para desenhar a propria interface.
//
// O mesmo backend roda em OpenGL ES 3.0 (celular; no PC com --gles). O que
// muda no ES fica aqui, marcado com "es":
//   - shaders: "#version 330 core" vira "#version 300 es" + precisao;
//   - sem glPolygonMode: o modo arame desenha linhas com um indice de
//     arestas montado de uma copia dos indices (so dos buffers de indices);
//   - sem glDrawBuffer (usa glDrawBuffers);
//   - cubos sempre sem costura (nao ha GL_TEXTURE_CUBE_MAP_SEAMLESS);
//   - borda das sombras e alvos HDR (16F/11F) dependem de extensoes
//     (EXT_texture_border_clamp, EXT_color_buffer_float), quase universais;
//     sem elas: borda vira "esticar" e o alvo HDR vira RGBA8;
//   - pixels RGB vao para texturas RGB8 (o ES nao converte RGB -> RGBA);
//   - ler pixels Red/RGB: le RGBA e converte.

#include "../RHI.h"
#include "../RHIBackends.h"
#include "GL.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstring>
#include <iostream>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace Vertex::RHI
{
    namespace
    {
        // Constantes que so o backend usa.
        constexpr GLenum GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS_ = 0x8B4D;
        constexpr GLenum GL_DRAW_FRAMEBUFFER_BINDING_ = 0x8CA6;
        constexpr GLenum GL_VERTEX_ARRAY_BINDING_ = 0x85B5;
        constexpr GLenum GL_UNSIGNED_SHORT_ = 0x1403;
        constexpr GLenum GL_MAX_TEXTURE_MAX_ANISOTROPY_ = 0x84FF;
        constexpr GLenum GL_TEXTURE_MAX_ANISOTROPY_ = 0x84FE;

        GLenum Target(TextureType type)
        {
            switch (type)
            {
            case TextureType::Texture2DArray: return GL_TEXTURE_2D_ARRAY;
            case TextureType::Cube: return GL_TEXTURE_CUBE_MAP;
            default: return GL_TEXTURE_2D;
            }
        }

        GLint InternalFormat(Format format)
        {
            switch (format)
            {
            case Format::SRGBA8: return static_cast<GLint>(GL_SRGB8_ALPHA8);
            case Format::RGBA16F: return static_cast<GLint>(GL_RGBA16F);
            case Format::RG11B10F: return static_cast<GLint>(GL_R11F_G11F_B10F);
            case Format::R8: return static_cast<GLint>(GL_R8);
            case Format::Depth24: return static_cast<GLint>(GL_DEPTH_COMPONENT24);
            case Format::Depth24Stencil8: return static_cast<GLint>(GL_DEPTH24_STENCIL8);
            default: return static_cast<GLint>(GL_RGBA8);
            }
        }

        GLenum Layout(PixelLayout layout)
        {
            switch (layout)
            {
            case PixelLayout::RGB: return GL_RGB;
            case PixelLayout::Red: return GL_RED;
            case PixelLayout::Depth: return GL_DEPTH_COMPONENT;
            default: return GL_RGBA;
            }
        }

        GLenum Type(PixelType type)
        {
            switch (type)
            {
            case PixelType::HalfFloat: return GL_HALF_FLOAT;
            case PixelType::Float: return GL_FLOAT;
            default: return GL_UNSIGNED_BYTE;
            }
        }

        GLint FilterGL(Filter filter)
        {
            switch (filter)
            {
            case Filter::Nearest: return static_cast<GLint>(GL_NEAREST);
            case Filter::LinearMipmapLinear: return static_cast<GLint>(GL_LINEAR_MIPMAP_LINEAR);
            default: return static_cast<GLint>(GL_LINEAR);
            }
        }

        GLint WrapGL(Wrap wrap)
        {
            switch (wrap)
            {
            case Wrap::Repeat: return static_cast<GLint>(GL_REPEAT);
            case Wrap::ClampToBorder: return static_cast<GLint>(GL_CLAMP_TO_BORDER);
            default: return static_cast<GLint>(GL_CLAMP_TO_EDGE);
            }
        }

        GLenum FactorGL(BlendFactor factor)
        {
            switch (factor)
            {
            case BlendFactor::Zero: return GL_ZERO;
            case BlendFactor::One: return GL_ONE;
            case BlendFactor::OneMinusSrcAlpha: return GL_ONE_MINUS_SRC_ALPHA;
            default: return GL_SRC_ALPHA;
            }
        }

        GLenum PrimitiveGL(Primitive primitive)
        {
            return primitive == Primitive::Lines ? GL_LINES : GL_TRIANGLES;
        }

        constexpr GLenum GL_RGB8_ = 0x8051;
        constexpr GLenum GL_SRGB8_ = 0x8C41;
        constexpr GLenum GL_UNSIGNED_INT_ = 0x1405;

        // Formato/tipo validos para alocar sem pixels.
        void DefaultUpload(Format format, GLenum& layout, GLenum& type, bool es)
        {
            switch (format)
            {
            // O ES so aceita DEPTH_COMPONENT24 com UNSIGNED_INT.
            case Format::Depth24: layout = GL_DEPTH_COMPONENT; type = es ? GL_UNSIGNED_INT_ : GL_FLOAT; break;
            case Format::Depth24Stencil8: layout = 0x84F9 /* GL_DEPTH_STENCIL */; type = 0x84FA /* GL_UNSIGNED_INT_24_8 */; break;
            case Format::RGBA16F: layout = GL_RGBA; type = GL_HALF_FLOAT; break;
            case Format::RG11B10F: layout = GL_RGB; type = GL_HALF_FLOAT; break;
            case Format::R8: layout = GL_RED; type = GL_UNSIGNED_BYTE; break;
            default: layout = GL_RGBA; type = GL_UNSIGNED_BYTE; break;
            }
        }

        class GLDevice final : public Device
        {
        public:
            GLDevice(SDL_Window* window, SDL_GLContext context, bool es) : window(window), context(context), es(es) {}

            ~GLDevice() override
            {
                if (context)
                {
                    Vertex::GL::Unload();
                    SDL_GL_DestroyContext(context);
                }
            }

            bool Initialize()
            {
                if (!Vertex::GL::Load(es))
                {
                    return false;
                }

                if (es)
                {
                    GLint count = 0;
                    glGetIntegerv(GL_NUM_EXTENSIONS, &count);
                    bool floatColor = false;
                    bool border = false;

                    for (GLint i = 0; i < count; ++i)
                    {
                        const GLubyte* raw = glGetStringi(GL_EXTENSIONS, static_cast<GLuint>(i));
                        if (!raw) continue;
                        const std::string name = reinterpret_cast<const char*>(raw);
                        if (name == "GL_EXT_color_buffer_float") floatColor = true;
                        if (name == "GL_EXT_texture_border_clamp" || name == "GL_OES_texture_border_clamp" || name == "GL_NV_texture_border_clamp") border = true;
                    }

                    floatTargets = floatColor;
                    borderClamp = border;

                    // VERTEX_GLES_MINIMO=1: finge um celular sem essas extensoes (teste do plano B).
                    if (SDL_getenv("VERTEX_GLES_MINIMO"))
                    {
                        floatTargets = false;
                        borderClamp = false;
                    }
                    std::cout << "OpenGL ES: alvos HDR " << (floatTargets ? "sim" : "nao (RGBA8)") << ", borda das sombras "
                              << (borderClamp ? "sim" : "nao") << "\n";
                }

                const GLubyte* version = glGetString(GL_VERSION);
                const GLubyte* renderer = glGetString(GL_RENDERER);
                info.version = version ? reinterpret_cast<const char*>(version) : "";
                info.device = renderer ? reinterpret_cast<const char*>(renderer) : "";

                GLint value = 0;
                glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &value);
                info.maxTextureUnits = value;

                // ES: muitos celulares so tem 16 texturas por shader (o basic usa 21 no PC).
                if (es)
                {
                    fewTextures = info.maxTextureUnits < 21 || SDL_getenv("VERTEX_GLES_MINIMO") != nullptr;
                    std::cout << "OpenGL ES: " << info.maxTextureUnits << " texturas por shader"
                              << (fewTextures ? " (modo celular: sombra so em 2 lanternas e 2 faixas do sol)" : "") << "\n";

                    // 100 ossos (400 vetores) nao cabem nos 256 vetores de uniform
                    // do vertex shader da maioria dos celulares.
                    GLint vertexVectors = 0;
                    glGetIntegerv(0x8DFB /* GL_MAX_VERTEX_UNIFORM_VECTORS */, &vertexVectors);
                    fewBones = vertexVectors < 512 || SDL_getenv("VERTEX_GLES_MINIMO") != nullptr;
                    std::cout << "OpenGL ES: " << vertexVectors << " vetores de uniform no vertex shader"
                              << (fewBones ? " (modo celular: ate 48 ossos por modelo)" : "") << "\n";
                }
                glGetIntegerv(GL_MAX_TEXTURE_SIZE, &value);
                info.maxTextureSize = value;

                // Unidade de trabalho: a ultima, que os shaders nunca usam.
                // Criar/enviar textura nao mexe nas unidades do desenho.
                GLint combined = 0;
                glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS_, &combined);
                info.maxCombinedTextureUnits = combined;
                scratchUnit = static_cast<unsigned int>(std::max(combined, 2) - 1);

                // Filtro anisotropico (padrao no 4.6; extensao em quase todas as placas).
                GLint anisotropy = 0;
                glGetIntegerv(GL_MAX_TEXTURE_MAX_ANISOTROPY_, &anisotropy);
                maxAnisotropy = glGetError() == GL_NO_ERROR ? anisotropy : 0;
                info.maxAnisotropy = static_cast<float>(std::max(maxAnisotropy, 1));
                return true;
            }

            Backend GetBackend() const override { return es ? Backend::OpenGLES : Backend::OpenGL; }
            const DeviceInfo& GetInfo() const override { return info; }

            // ---- Janela ----
            void Present() override { SDL_GL_SwapWindow(window); }
            void SetVSync(bool enabled) override { SDL_GL_SetSwapInterval(enabled ? 1 : 0); }
            void MakeCurrent() override { SDL_GL_MakeCurrent(window, context); }
            void GetDrawableSize(int& width, int& height) const override { SDL_GetWindowSizeInPixels(window, &width, &height); }
            void* GetNativeContext() const override { return context; }

            // ---- Texturas ----
            TextureHandle CreateTexture(const TextureDesc& desc) override
            {
                GLuint id = 0;
                glGenTextures(1, &id);
                if (id == 0) return {};

                textureTypes[id] = desc.type;
                const GLenum target = Target(desc.type);
                ScratchBind(target, id);

                GLenum layout = Layout(desc.dataLayout);
                GLenum type = Type(desc.dataType);
                Format format = desc.format;

                // ES sem EXT_color_buffer_float: alvo HDR vazio vira RGBA8 (desenhavel).
                if (es && !floatTargets && !desc.data && (format == Format::RGBA16F || format == Format::RG11B10F)) format = Format::RGBA8;

                if (!desc.data) DefaultUpload(format, layout, type, es);
                GLint internal = InternalFormat(format);

                // ES: pixels RGB so entram em textura RGB (alfa lido como 1, igual).
                if (es && desc.data && desc.dataLayout == PixelLayout::RGB && desc.dataType == PixelType::UByte)
                {
                    if (format == Format::RGBA8) internal = static_cast<GLint>(GL_RGB8_);
                    if (format == Format::SRGBA8) internal = static_cast<GLint>(GL_SRGB8_);
                }

                if (desc.rowAlignment != 4) glPixelStorei(GL_UNPACK_ALIGNMENT, desc.rowAlignment);

                switch (desc.type)
                {
                case TextureType::Texture2D:
                    glTexImage2D(GL_TEXTURE_2D, 0, internal, desc.width, desc.height, 0, layout, type, desc.data);
                    break;
                case TextureType::Texture2DArray:
                    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, internal, desc.width, desc.height, desc.layers, 0, layout, type, desc.data);
                    break;
                case TextureType::Cube:
                    for (int face = 0; face < 6; ++face)
                    {
                        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + static_cast<GLenum>(face), 0, internal,
                                     desc.width, desc.height, 0, layout, type, nullptr);
                    }
                    break;
                }

                if (desc.rowAlignment != 4) glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
                ScratchRelease(target);
                return TextureHandle{ id };
            }

            void UpdateTexture(TextureHandle texture, const TextureUpdate& u) override
            {
                if (!texture) return;
                const TextureType kind = GetTextureType(texture);
                const GLenum target = Target(kind);
                ScratchBind(target, texture.id);
                if (u.rowAlignment != 4) glPixelStorei(GL_UNPACK_ALIGNMENT, u.rowAlignment);

                if (kind == TextureType::Cube)
                {
                    glTexSubImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + static_cast<GLenum>(u.layer), u.level, u.x, u.y, u.width, u.height,
                                    Layout(u.layout), Type(u.type), u.data);
                }
                else
                {
                    glTexSubImage2D(GL_TEXTURE_2D, u.level, u.x, u.y, u.width, u.height, Layout(u.layout), Type(u.type), u.data);
                }

                if (u.rowAlignment != 4) glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
                ScratchRelease(target);
            }

            void GenerateMipmaps(TextureHandle texture) override
            {
                if (!texture) return;
                const GLenum target = Target(GetTextureType(texture));
                ScratchBind(target, texture.id);
                glGenerateMipmap(target);
                ScratchRelease(target);
            }

            void SetSampler(TextureHandle texture, const SamplerState& s) override
            {
                if (!texture) return;
                const GLenum target = Target(GetTextureType(texture));
                ScratchBind(target, texture.id);
                glTexParameteri(target, GL_TEXTURE_MIN_FILTER, FilterGL(s.minFilter));
                glTexParameteri(target, GL_TEXTURE_MAG_FILTER, FilterGL(s.magFilter));
                glTexParameteri(target, GL_TEXTURE_WRAP_S, Wrapping(s.wrapU));
                glTexParameteri(target, GL_TEXTURE_WRAP_T, Wrapping(s.wrapV));
                if (s.setWrapW) glTexParameteri(target, GL_TEXTURE_WRAP_R, Wrapping(s.wrapW));

                if (s.whiteBorder && (!es || borderClamp))
                {
                    const float border[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
                    glTexParameterfv(target, GL_TEXTURE_BORDER_COLOR, border);
                }

                if (s.disableCompare) glTexParameteri(target, GL_TEXTURE_COMPARE_MODE, static_cast<GLint>(GL_NONE));

                if (s.anisotropy > 1.0f && maxAnisotropy > 1)
                {
                    glTexParameteri(target, GL_TEXTURE_MAX_ANISOTROPY_, std::min(maxAnisotropy, static_cast<GLint>(s.anisotropy)));
                }

                ScratchRelease(target);
            }

            void DestroyTexture(TextureHandle& texture) override
            {
                if (texture)
                {
                    glDeleteTextures(1, &texture.id);
                    textureTypes.erase(texture.id);
                }
                texture = {};
            }

            void BindTexture(unsigned int unit, TextureHandle texture) override
            {
                glActiveTexture(GL_TEXTURE0 + unit);
                activeUnit = unit;
                glBindTexture(texture ? Target(GetTextureType(texture)) : GL_TEXTURE_2D, texture.id);
            }

            void UnbindTexture(unsigned int unit, TextureType type) override
            {
                glActiveTexture(GL_TEXTURE0 + unit);
                activeUnit = unit;
                glBindTexture(Target(type), 0);
            }

            std::uintptr_t NativeTexture(TextureHandle texture) const override { return texture.id; }

            TextureType GetTextureType(TextureHandle texture) const override
            {
                const auto it = textureTypes.find(texture.id);
                return it != textureTypes.end() ? it->second : TextureType::Texture2D;
            }

            RenderbufferHandle CreateRenderbuffer(Format format, int width, int height) override
            {
                GLuint id = 0;
                glGenRenderbuffers(1, &id);
                if (id == 0) return {};
                glBindRenderbuffer(GL_RENDERBUFFER, id);
                glRenderbufferStorage(GL_RENDERBUFFER, static_cast<GLenum>(InternalFormat(format)), width, height);
                glBindRenderbuffer(GL_RENDERBUFFER, 0);
                return RenderbufferHandle{ id };
            }

            void DestroyRenderbuffer(RenderbufferHandle& renderbuffer) override
            {
                if (renderbuffer) glDeleteRenderbuffers(1, &renderbuffer.id);
                renderbuffer = {};
            }

            // ---- Buffers ----
            BufferHandle CreateBuffer(BufferType type, std::size_t size, const void* data, BufferUsage usage) override
            {
                GLuint id = 0;
                glGenBuffers(1, &id);
                if (id == 0) return {};
                bufferTypes[id] = type;
                BufferHandle handle{ id };
                ReallocateBuffer(handle, size, data, usage);
                return handle;
            }

            void ReallocateBuffer(BufferHandle buffer, std::size_t size, const void* data, BufferUsage usage) override
            {
                if (!buffer) return;
                WithBuffer(buffer, [&](GLenum target)
                {
                    glBufferData(target, static_cast<GLsizeiptr>(size), data, usage == BufferUsage::Dynamic ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW);
                });

                if (IsIndexBuffer(buffer))   // ES: copia para o modo arame
                {
                    std::vector<std::uint32_t>& copy = indexCopies[buffer.id];
                    copy.assign(size / sizeof(std::uint32_t), 0u);
                    if (data && !copy.empty()) std::memcpy(copy.data(), data, copy.size() * sizeof(std::uint32_t));
                    DropLineBuffer(buffer.id);
                }
            }

            void UpdateBuffer(BufferHandle buffer, std::size_t offset, std::size_t size, const void* data) override
            {
                if (!buffer) return;
                WithBuffer(buffer, [&](GLenum target)
                {
                    glBufferSubData(target, static_cast<GLsizeiptr>(offset), static_cast<GLsizeiptr>(size), data);
                });

                if (IsIndexBuffer(buffer))
                {
                    std::vector<std::uint32_t>& copy = indexCopies[buffer.id];
                    const size_t bytes = copy.size() * sizeof(std::uint32_t);
                    if (data && offset < bytes) std::memcpy(reinterpret_cast<unsigned char*>(copy.data()) + offset, data, std::min(size, bytes - offset));
                    DropLineBuffer(buffer.id);
                }
            }

            void DestroyBuffer(BufferHandle& buffer) override
            {
                if (buffer)
                {
                    DropLineBuffer(buffer.id);
                    indexCopies.erase(buffer.id);
                    glDeleteBuffers(1, &buffer.id);
                    bufferTypes.erase(buffer.id);
                }
                buffer = {};
            }

            VertexInputHandle CreateVertexInput(const VertexInputDesc& desc) override
            {
                GLuint vao = 0;
                glGenVertexArrays(1, &vao);
                if (vao == 0) return {};

                glBindVertexArray(vao);

                for (int i = 0; i < desc.attributeCount; ++i)
                {
                    const VertexAttribute& a = desc.attributes[i];
                    const BufferHandle source = a.perInstance ? desc.instanceBuffer : desc.vertexBuffer;
                    glBindBuffer(GL_ARRAY_BUFFER, source.id);
                    SetAttribute(a, 0);
                }

                if (desc.indexBuffer) glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, desc.indexBuffer.id);

                glBindVertexArray(0);
                glBindBuffer(GL_ARRAY_BUFFER, 0);
                if (es) inputIndices[vao] = desc.indexBuffer.id;
                return VertexInputHandle{ vao };
            }

            void SetInstanceAttributes(VertexInputHandle input, BufferHandle buffer, const VertexAttribute* attributes, int count, std::size_t byteOffset) override
            {
                glBindVertexArray(input.id);
                glBindBuffer(GL_ARRAY_BUFFER, buffer.id);
                for (int i = 0; i < count; ++i) SetAttribute(attributes[i], byteOffset);
            }

            void DestroyVertexInput(VertexInputHandle& input) override
            {
                if (input)
                {
                    glDeleteVertexArrays(1, &input.id);
                    inputIndices.erase(input.id);
                }
                input = {};
            }

            // ---- Programas ----
            ProgramHandle CreateProgram(const char* vertexSource, const char* fragmentSource, const char* label, std::string& log) override
            {
                log.clear();
                const std::string vertexText = es ? ToES(vertexSource, fewTextures, fewBones) : std::string();
                const std::string fragmentText = es ? ToES(fragmentSource, fewTextures, fewBones) : std::string();
                const GLuint vs = Compile(GL_VERTEX_SHADER, es ? vertexText.c_str() : vertexSource, label, "vertex", log);
                if (vs == 0) return {};
                const GLuint fs = Compile(GL_FRAGMENT_SHADER, es ? fragmentText.c_str() : fragmentSource, label, "fragment", log);
                if (fs == 0)
                {
                    glDeleteShader(vs);
                    return {};
                }

                const GLuint program = glCreateProgram();
                glAttachShader(program, vs);
                glAttachShader(program, fs);
                glLinkProgram(program);
                glDeleteShader(vs);
                glDeleteShader(fs);

                GLint linked = GL_FALSE;
                glGetProgramiv(program, GL_LINK_STATUS, &linked);

                if (linked != GL_TRUE)
                {
                    GLint length = 0;
                    glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
                    std::string text(static_cast<size_t>(std::max(length, 1)), '\0');
                    glGetProgramInfoLog(program, length, nullptr, text.data());
                    log = text;
                    glDeleteProgram(program);
                    return {};
                }

                return ProgramHandle{ program };
            }

            void DestroyProgram(ProgramHandle& program) override
            {
                if (program) glDeleteProgram(program.id);
                program = {};
            }

            void UseProgram(ProgramHandle program) override { glUseProgram(program.id); }
            int GetUniformLocation(ProgramHandle program, const char* name) override { return glGetUniformLocation(program.id, name); }
            void SetUniformInt(int location, int value) override { glUniform1i(location, value); }
            void SetUniformFloat(int location, float value) override { glUniform1f(location, value); }
            void SetUniformVec2(int location, float x, float y) override { glUniform2f(location, x, y); }
            void SetUniformVec3(int location, float x, float y, float z) override { glUniform3f(location, x, y, z); }
            void SetUniformVec4(int location, float x, float y, float z, float w) override { glUniform4f(location, x, y, z, w); }
            void SetUniformMat4(int location, const float* matrices, int count) override { glUniformMatrix4fv(location, count, GL_FALSE, matrices); }

            // ---- Framebuffers ----
            FramebufferHandle CreateFramebuffer() override
            {
                GLuint id = 0;
                glGenFramebuffers(1, &id);
                return FramebufferHandle{ id };
            }

            void AttachColor(FramebufferHandle framebuffer, int index, const Attachment& a) override
            {
                WithFramebuffer(framebuffer, [&] { Attach(GL_COLOR_ATTACHMENT0 + static_cast<GLenum>(index), a); });
            }

            void AttachDepth(FramebufferHandle framebuffer, const Attachment& a, bool withStencil) override
            {
                WithFramebuffer(framebuffer, [&] { Attach(withStencil ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT, a); });
            }

            void SetColorTargets(FramebufferHandle framebuffer, int count) override
            {
                WithFramebuffer(framebuffer, [&]
                {
                    if (count <= 0)
                    {
                        DrawBuffer(GL_NONE);
                        glReadBuffer(GL_NONE);
                    }
                    else if (count == 1)
                    {
                        DrawBuffer(GL_COLOR_ATTACHMENT0);
                        glReadBuffer(GL_COLOR_ATTACHMENT0);
                    }
                    else
                    {
                        GLenum buffers[8];
                        const int n = std::min(count, 8);
                        for (int i = 0; i < n; ++i) buffers[i] = GL_COLOR_ATTACHMENT0 + static_cast<GLenum>(i);
                        glDrawBuffers(n, buffers);
                    }
                });
            }

            bool IsFramebufferComplete(FramebufferHandle framebuffer, unsigned int* status) override
            {
                GLenum result = 0;
                WithFramebuffer(framebuffer, [&] { result = glCheckFramebufferStatus(GL_FRAMEBUFFER); });
                if (status) *status = result;
                return result == GL_FRAMEBUFFER_COMPLETE;
            }

            void DestroyFramebuffer(FramebufferHandle& framebuffer) override
            {
                if (framebuffer) glDeleteFramebuffers(1, &framebuffer.id);
                framebuffer = {};
            }

            void BindFramebuffer(FramebufferHandle framebuffer) override { glBindFramebuffer(GL_FRAMEBUFFER, framebuffer.id); }

            FramebufferHandle GetBoundFramebuffer() const override
            {
                GLint draw = 0;
                glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_, &draw);
                return FramebufferHandle{ static_cast<std::uint32_t>(draw) };
            }

            FramebufferBinding SaveFramebufferBinding() const override
            {
                GLint draw = 0, read = 0;
                glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_, &draw);
                glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
                FramebufferBinding b;
                b.draw.id = static_cast<std::uint32_t>(draw);
                b.read.id = static_cast<std::uint32_t>(read);
                return b;
            }

            void RestoreFramebufferBinding(const FramebufferBinding& binding) override
            {
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER, binding.draw.id);
                glBindFramebuffer(GL_READ_FRAMEBUFFER, binding.read.id);
            }

            void SetViewport(int x, int y, int width, int height) override { glViewport(x, y, width, height); }

            void GetViewport(int out[4]) const override
            {
                GLint v[4] = {};
                glGetIntegerv(GL_VIEWPORT, v);
                for (int i = 0; i < 4; ++i) out[i] = v[i];
            }

            void Clear(unsigned int flags, float r, float g, float b, float a) override
            {
                GLbitfield mask = 0;
                if (flags & ClearColor)
                {
                    glClearColor(r, g, b, a);
                    mask |= GL_COLOR_BUFFER_BIT;
                }
                if (flags & ClearDepth) mask |= GL_DEPTH_BUFFER_BIT;
                glClear(mask);
            }

            void Blit(FramebufferHandle source, FramebufferHandle destination, int sx0, int sy0, int sx1, int sy1,
                      int dx0, int dy0, int dx1, int dy1, BlitMask mask, Filter filter) override
            {
                glBindFramebuffer(GL_READ_FRAMEBUFFER, source.id);
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER, destination.id);
                glBlitFramebuffer(sx0, sy0, sx1, sy1, dx0, dy0, dx1, dy1,
                                  mask == BlitMask::Depth ? GL_DEPTH_BUFFER_BIT : GL_COLOR_BUFFER_BIT,
                                  filter == Filter::Nearest ? GL_NEAREST : GL_LINEAR);
            }

            void ReadPixels(FramebufferHandle source, int colorIndex, int x, int y, int width, int height,
                            PixelLayout layout, PixelType type, void* out, int rowAlignment) override
            {
                GLint previous = 0;
                glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previous);
                glBindFramebuffer(GL_READ_FRAMEBUFFER, source.id);
                if (source && colorIndex >= 0) glReadBuffer(GL_COLOR_ATTACHMENT0 + static_cast<GLenum>(colorIndex));
                if (es && !floatTargets && type == PixelType::Float && layout == PixelLayout::RGBA)
                {
                    // Sem alvos HDR os alvos "float" viraram RGBA8: le bytes e converte.
                    std::vector<unsigned char> rgba(static_cast<size_t>(width) * static_cast<size_t>(height) * 4u);
                    glReadPixels(x, y, width, height, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
                    auto* values = static_cast<float*>(out);
                    for (size_t i = 0; i < rgba.size(); ++i) values[i] = static_cast<float>(rgba[i]) / 255.0f;
                }
                else if (es && type == PixelType::UByte && (layout == PixelLayout::Red || layout == PixelLayout::RGB))
                {
                    // O ES so garante ler RGBA: le assim e tira os canais que sobram.
                    std::vector<unsigned char> rgba(static_cast<size_t>(width) * static_cast<size_t>(height) * 4u);
                    glReadPixels(x, y, width, height, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
                    const int channels = layout == PixelLayout::Red ? 1 : 3;
                    const int align = std::max(rowAlignment, 1);
                    const size_t stride = static_cast<size_t>((width * channels + align - 1) / align * align);
                    auto* bytes = static_cast<unsigned char*>(out);
                    for (int row = 0; row < height; ++row)
                        for (int col = 0; col < width; ++col)
                            for (int c = 0; c < channels; ++c)
                                bytes[static_cast<size_t>(row) * stride + static_cast<size_t>(col * channels + c)] = rgba[(static_cast<size_t>(row) * static_cast<size_t>(width) + static_cast<size_t>(col)) * 4u + static_cast<size_t>(c)];
                }
                else
                {
                    if (rowAlignment != 4) glPixelStorei(GL_PACK_ALIGNMENT, rowAlignment);
                    glReadPixels(x, y, width, height, Layout(layout), Type(type), out);
                    if (rowAlignment != 4) glPixelStorei(GL_PACK_ALIGNMENT, 4);
                }
                glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(previous));
            }

            // ---- Estado ----
            void SetDepthTest(bool enabled) override { enabled ? glEnable(GL_DEPTH_TEST) : glDisable(GL_DEPTH_TEST); }
            void SetDepthWrite(bool enabled) override { glDepthMask(enabled ? GL_TRUE : GL_FALSE); }

            void SetDepthFunc(CompareFunc func) override
            {
                glDepthFunc(func == CompareFunc::LessEqual ? GL_LEQUAL : func == CompareFunc::Always ? GL_ALWAYS : GL_LESS);
            }

            void SetCullMode(CullMode mode) override
            {
                if (mode == CullMode::None)
                {
                    glDisable(GL_CULL_FACE);
                    return;
                }
                glEnable(GL_CULL_FACE);
                glCullFace(GL_BACK);
            }

            void SetBlend(const BlendState& blend) override
            {
                blend.enabled ? glEnable(GL_BLEND) : glDisable(GL_BLEND);
                glBlendFuncSeparate(FactorGL(blend.srcColor), FactorGL(blend.dstColor), FactorGL(blend.srcAlpha), FactorGL(blend.dstAlpha));
            }

            // ES: sem modo arame (o desenho continua normal).
            void SetWireframe(bool enabled) override
            {
                wireframe = enabled;
                if (!es) glPolygonMode(GL_FRONT_AND_BACK, enabled ? GL_LINE : GL_FILL);
            }

            // ES 3.0: cubos ja sao sempre sem costura.
            void SetSeamlessCubemaps(bool enabled) override
            {
                if (es) return;
                enabled ? glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS) : glDisable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
            }

            void ResetState() override
            {
                glEnable(GL_DEPTH_TEST);
                glDepthFunc(GL_LESS);
                glEnable(GL_CULL_FACE);
                glCullFace(GL_BACK);
                glFrontFace(GL_CCW);
            }

            // ---- Desenho ----
            void BindVertexInput(VertexInputHandle input) override
            {
                glBindVertexArray(input.id);
                boundInput = input.id;
                if (!input) glBindBuffer(GL_ARRAY_BUFFER, 0);
            }

            void Draw(Primitive primitive, int first, int count) override
            {
                glDrawArrays(PrimitiveGL(primitive), first, count);
            }

            void DrawIndexed(Primitive primitive, int count, IndexType, std::size_t offset) override
            {
                if (WireframeLines(primitive, [&](GLuint) { glDrawElements(GL_LINES, count * 2, GL_UNSIGNED_INT, reinterpret_cast<const void*>(offset * 2)); })) return;
                glDrawElements(PrimitiveGL(primitive), count, GL_UNSIGNED_INT, reinterpret_cast<const void*>(offset));
            }

            void DrawIndexedInstanced(Primitive primitive, int count, IndexType, int instances, std::size_t offset) override
            {
                if (WireframeLines(primitive, [&](GLuint) { glDrawElementsInstanced(GL_LINES, count * 2, GL_UNSIGNED_INT, reinterpret_cast<const void*>(offset * 2), instances); })) return;
                glDrawElementsInstanced(PrimitiveGL(primitive), count, GL_UNSIGNED_INT, reinterpret_cast<const void*>(offset), instances);
            }

            unsigned int PopError() override { return glGetError(); }

        private:
            // "#version 330 core" -> "#version 300 es" + precisao (o ES nao tem
            // precisao padrao para float no fragmento nem para varios samplers).
            static std::string ToES(const char* source, bool few, bool fewBonesOnly)
            {
                std::string text = source ? source : "";
                const size_t version = text.find("#version");
                size_t body = 0;
                if (version != std::string::npos)
                {
                    const size_t end = text.find('\n', version);
                    body = end == std::string::npos ? text.size() : end + 1;
                }

                static const char* header =
                    "#version 300 es\n"
                    "precision highp float;\n"
                    "precision highp int;\n"
                    "precision highp sampler2D;\n"
                    "precision highp sampler2DArray;\n"
                    "precision highp sampler2DShadow;\n"
                    "precision highp sampler2DArrayShadow;\n"
                    "precision highp samplerCube;\n"
                    "precision highp samplerCubeShadow;\n"
                    "precision highp sampler3D;\n"
                    "#define VERTEX_GLES 1\n";
                // Muitos celulares so tem 16 texturas por shader (o PC tem 32).
                return header + std::string(few ? "#define VERTEX_FEW_TEXTURES 1\n" : "") +
                       std::string(fewBonesOnly ? "#define MAX_BONES 48\n" : "") + text.substr(body);
            }

            bool IsIndexBuffer(BufferHandle buffer) const
            {
                if (!es) return false;
                const auto it = bufferTypes.find(buffer.id);
                return it != bufferTypes.end() && it->second == BufferType::Index;
            }

            void DropLineBuffer(std::uint32_t indexBuffer)
            {
                const auto it = lineBuffers.find(indexBuffer);
                if (it == lineBuffers.end()) return;
                glDeleteBuffers(1, &it->second);
                lineBuffers.erase(it);
            }

            // ES no modo arame: cada triangulo (a b c) vira 3 linhas (a b, b c, c a),
            // na mesma ordem; por isso o pedaco "offset/count" vira "offset*2/count*2".
            template <typename Fn>
            bool WireframeLines(Primitive primitive, Fn&& draw)
            {
                if (!es || !wireframe || primitive != Primitive::Triangles || boundInput == 0) return false;
                const auto input = inputIndices.find(boundInput);
                if (input == inputIndices.end() || input->second == 0) return false;
                const auto copy = indexCopies.find(input->second);
                if (copy == indexCopies.end()) return false;

                GLuint& lines = lineBuffers[input->second];
                if (lines == 0)
                {
                    const std::vector<std::uint32_t>& tri = copy->second;
                    std::vector<std::uint32_t> edges;
                    edges.reserve(tri.size() * 2);
                    for (size_t t = 0; t + 2 < tri.size(); t += 3)
                    {
                        const std::uint32_t a = tri[t], b = tri[t + 1], c = tri[t + 2];
                        edges.insert(edges.end(), { a, b, b, c, c, a });
                    }
                    glGenBuffers(1, &lines);
                    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, lines);   // (o VAO ligado guarda; volta logo abaixo)
                    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(edges.size() * sizeof(std::uint32_t)), edges.data(), GL_STATIC_DRAW);
                }

                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, lines);
                draw(lines);
                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, input->second);
                return true;
            }

            void DrawBuffer(GLenum buffer)
            {
                if (!es)
                {
                    glDrawBuffer(buffer);
                    return;
                }
                glDrawBuffers(1, &buffer);
            }

            GLint Wrapping(Wrap wrap) const
            {
                if (wrap == Wrap::ClampToBorder && es && !borderClamp) return static_cast<GLint>(GL_CLAMP_TO_EDGE);
                return WrapGL(wrap);
            }

            static GLuint Compile(GLenum type, const char* source, const char* label, const char* stage, std::string& log)
            {
                const GLuint shader = glCreateShader(type);
                glShaderSource(shader, 1, &source, nullptr);
                glCompileShader(shader);

                GLint ok = GL_FALSE;
                glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);

                if (ok != GL_TRUE)
                {
                    GLint length = 0;
                    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
                    std::string text(static_cast<size_t>(std::max(length, 1)), '\0');
                    glGetShaderInfoLog(shader, length, nullptr, text.data());
                    log = std::string(stage) + " (" + (label ? label : "?") + "): " + text;
                    glDeleteShader(shader);
                    return 0;
                }

                return shader;
            }

            void SetAttribute(const VertexAttribute& a, std::size_t baseOffset)
            {
                const GLenum type = a.type == AttributeType::UInt8 ? GL_UNSIGNED_BYTE : a.type == AttributeType::UInt16 ? GL_UNSIGNED_SHORT_ : GL_FLOAT;
                glEnableVertexAttribArray(a.location);
                glVertexAttribPointer(a.location, a.components, type, a.normalized ? GL_TRUE : GL_FALSE, a.stride,
                                      reinterpret_cast<const void*>(baseOffset + a.offset));
                if (a.perInstance) glVertexAttribDivisor(a.location, 1);
            }

            void Attach(GLenum point, const Attachment& a)
            {
                if (a.renderbuffer)
                {
                    glFramebufferRenderbuffer(GL_FRAMEBUFFER, point, GL_RENDERBUFFER, a.renderbuffer.id);
                    return;
                }

                const TextureType kind = a.texture ? GetTextureType(a.texture) : TextureType::Texture2D;

                if (kind == TextureType::Texture2DArray)
                {
                    glFramebufferTextureLayer(GL_FRAMEBUFFER, point, a.texture.id, a.level, std::max(a.layer, 0));
                }
                else if (kind == TextureType::Cube)
                {
                    glFramebufferTexture2D(GL_FRAMEBUFFER, point, GL_TEXTURE_CUBE_MAP_POSITIVE_X + static_cast<GLenum>(std::max(a.layer, 0)), a.texture.id, a.level);
                }
                else
                {
                    glFramebufferTexture2D(GL_FRAMEBUFFER, point, GL_TEXTURE_2D, a.texture.id, a.level);
                }
            }

            // Liga o framebuffer so durante 'fn' (o desenho continua onde estava).
            template <typename Fn>
            void WithFramebuffer(FramebufferHandle framebuffer, Fn&& fn)
            {
                const FramebufferBinding saved = SaveFramebufferBinding();
                glBindFramebuffer(GL_FRAMEBUFFER, framebuffer.id);
                fn();
                RestoreFramebufferBinding(saved);
            }

            // Buffer de indices mexe no VAO ligado: solta o VAO durante a operacao.
            template <typename Fn>
            void WithBuffer(BufferHandle buffer, Fn&& fn)
            {
                const auto it = bufferTypes.find(buffer.id);
                const bool index = it != bufferTypes.end() && it->second == BufferType::Index;

                if (index)
                {
                    GLint vao = 0;
                    glGetIntegerv(GL_VERTEX_ARRAY_BINDING_, &vao);
                    glBindVertexArray(0);
                    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffer.id);
                    fn(GL_ELEMENT_ARRAY_BUFFER);
                    glBindVertexArray(static_cast<GLuint>(vao));
                }
                else
                {
                    glBindBuffer(GL_ARRAY_BUFFER, buffer.id);
                    fn(GL_ARRAY_BUFFER);
                }
            }

            void ScratchBind(GLenum target, GLuint id)
            {
                glActiveTexture(GL_TEXTURE0 + scratchUnit);
                glBindTexture(target, id);
            }

            void ScratchRelease(GLenum target)
            {
                glBindTexture(target, 0);
                glActiveTexture(GL_TEXTURE0 + activeUnit);
            }

            SDL_Window* window = nullptr;
            SDL_GLContext context = nullptr;
            bool es = false;
            bool wireframe = false;
            GLuint boundInput = 0;
            std::unordered_map<std::uint32_t, std::uint32_t> inputIndices;            // ES: VAO -> buffer de indices
            std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> indexCopies; // ES: copia dos indices (arame)
            std::unordered_map<std::uint32_t, GLuint> lineBuffers;                     // ES: indices das arestas
            bool fewTextures = false;      // ES: so 16 texturas por shader
            bool fewBones = false;         // ES: 256 vetores de uniform no vertex shader
            bool floatTargets = true;      // ES: EXT_color_buffer_float
            bool borderClamp = true;       // ES: EXT_texture_border_clamp
            DeviceInfo info;
            unsigned int scratchUnit = 31;
            unsigned int activeUnit = 0;
            GLint maxAnisotropy = 0;
            std::unordered_map<std::uint32_t, TextureType> textureTypes;
            std::unordered_map<std::uint32_t, BufferType> bufferTypes;
        };

    }

    std::unique_ptr<Device> CreateOpenGLDevice(SDL_Window* window, bool es, std::string& error)
    {
        SDL_GLContext context = SDL_GL_CreateContext(window);

        if (!context)
        {
            error = std::string(es ? "erro ao criar contexto OpenGL ES 3.0: " : "erro ao criar contexto OpenGL: ") + SDL_GetError();
            return nullptr;
        }

        if (!SDL_GL_MakeCurrent(window, context))
        {
            error = std::string("erro ao ativar contexto OpenGL: ") + SDL_GetError();
            SDL_GL_DestroyContext(context);
            return nullptr;
        }

        auto device = std::make_unique<GLDevice>(window, context, es);

        if (!device->Initialize())   // (o ES foi passado no construtor)
        {
            error = "nao foi possivel carregar as funcoes OpenGL";
            return nullptr;
        }

        return device;
    }

    void PrepareOpenGLWindow(bool es)
    {
        if (es)
        {
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, 0);
        }
        else
        {
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#if defined(__APPLE__)
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
#endif
        }
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
        SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    }
}
