#pragma once

/*
    ================================================================
    Carregador de OpenGL do Vertex Engine
    ================================================================

    Antes, cada classe (Renderer, Shader, Texture, ShadowMap) tinha
    sua propria lista de ponteiros void* e carregava as funcoes de
    novo. Isso tinha tres problemas:

      1. Converter o retorno de SDL_GL_GetProcAddress (ponteiro de
         FUNCAO) para void* nao e C++ valido. Compilava no MSVC,
         mas GCC/Clang recusam.
      2. Os typedefs nao tinham a convencao de chamada APIENTRY
         (__stdcall). Em Windows 32 bits isso corrompe a pilha.
      3. Muito codigo repetido.

    Agora existe UMA lista de funcoes, carregada uma vez pelo
    Renderer logo apos criar o contexto. Basta incluir este header
    e chamar glClear(...), glBindTexture(...) etc. normalmente.

    Para usar uma funcao OpenGL nova:
      - adicione uma linha em VERTEX_GL_FUNCTIONS abaixo;
      - adicione as constantes GL_* que precisar.

    NAO inclua <GL/gl.h> ou <SDL3/SDL_opengl.h> junto com este header.
*/

#include <cstddef>

#if defined(_WIN32)
    #define VERTEX_GLAPI __stdcall
#else
    #define VERTEX_GLAPI
#endif

using GLenum     = unsigned int;
using GLuint     = unsigned int;
using GLint      = int;
using GLsizei    = int;
using GLboolean  = unsigned char;
using GLbitfield = unsigned int;
using GLfloat    = float;
using GLchar     = char;
using GLubyte    = unsigned char;
using GLsizeiptr = std::ptrdiff_t;

// ----------------------------------------------------------------
// Constantes
// ----------------------------------------------------------------
constexpr GLenum GL_FALSE                    = 0;
constexpr GLenum GL_TRUE                     = 1;
constexpr GLenum GL_NONE                     = 0;
constexpr GLenum GL_NO_ERROR                 = 0;

constexpr GLenum GL_LINES                    = 0x0001;
constexpr GLenum GL_TRIANGLES                = 0x0004;
constexpr GLenum GL_ONE                      = 1;
constexpr GLenum GL_FRONT                    = 0x0404;
constexpr GLenum GL_BACK                     = 0x0405;
constexpr GLenum GL_FRONT_AND_BACK           = 0x0408;
constexpr GLenum GL_LINE                     = 0x1B01;
constexpr GLenum GL_FILL                     = 0x1B02;
constexpr GLenum GL_CCW                      = 0x0901;
constexpr GLenum GL_CULL_FACE                = 0x0B44;
constexpr GLenum GL_DEPTH_TEST               = 0x0B71;
constexpr GLenum GL_BLEND                    = 0x0BE2;
constexpr GLenum GL_SRC_ALPHA                = 0x0302;
constexpr GLenum GL_ONE_MINUS_SRC_ALPHA      = 0x0303;
constexpr GLenum GL_LESS                     = 0x0201;
constexpr GLenum GL_LEQUAL                   = 0x0203;
constexpr GLenum GL_UNPACK_ALIGNMENT         = 0x0CF5;
constexpr GLenum GL_PACK_ALIGNMENT           = 0x0D05;
constexpr GLenum GL_MAX_TEXTURE_SIZE         = 0x0D33;

constexpr GLenum GL_VENDOR                   = 0x1F00;
constexpr GLenum GL_RENDERER                 = 0x1F01;
constexpr GLenum GL_VERSION                  = 0x1F02;
constexpr GLenum GL_SHADING_LANGUAGE_VERSION = 0x8B8C;

constexpr GLenum GL_UNSIGNED_BYTE            = 0x1401;
constexpr GLenum GL_UNSIGNED_INT             = 0x1405;
constexpr GLenum GL_FLOAT                    = 0x1406;

constexpr GLenum GL_DEPTH_COMPONENT          = 0x1902;
constexpr GLenum GL_RGB                      = 0x1907;
constexpr GLenum GL_RGBA                     = 0x1908;
constexpr GLenum GL_RGBA8                    = 0x8058;
constexpr GLenum GL_SRGB8_ALPHA8             = 0x8C43;
constexpr GLenum GL_DEPTH_COMPONENT24        = 0x81A6;

constexpr GLenum GL_ZERO                     = 0;
constexpr GLenum GL_ALWAYS                   = 0x0207;
constexpr GLenum GL_HALF_FLOAT               = 0x140B;
constexpr GLenum GL_RED                      = 0x1903;
constexpr GLenum GL_RGBA16F                  = 0x881A;
constexpr GLenum GL_RGB16F                   = 0x881B;
constexpr GLenum GL_R11F_G11F_B10F           = 0x8C3A;
constexpr GLenum GL_TEXTURE_CUBE_MAP         = 0x8513;
constexpr GLenum GL_TEXTURE_CUBE_MAP_POSITIVE_X = 0x8515;
constexpr GLenum GL_TEXTURE_CUBE_MAP_SEAMLESS = 0x884F;
constexpr GLenum GL_TEXTURE_WRAP_R           = 0x8072;
constexpr GLenum GL_TEXTURE_BASE_LEVEL       = 0x813C;
constexpr GLenum GL_TEXTURE_MAX_LEVEL        = 0x813D;
constexpr GLenum GL_TEXTURE_COMPARE_MODE     = 0x884C;

constexpr GLbitfield GL_DEPTH_BUFFER_BIT     = 0x00000100;
constexpr GLbitfield GL_COLOR_BUFFER_BIT     = 0x00004000;

constexpr GLenum GL_TEXTURE_2D_ARRAY         = 0x8C1A;
constexpr GLenum GL_READ_FRAMEBUFFER         = 0x8CA8;
constexpr GLenum GL_DRAW_FRAMEBUFFER         = 0x8CA9;
constexpr GLenum GL_MAX_TEXTURE_IMAGE_UNITS  = 0x8872;
constexpr GLenum GL_TEXTURE_2D               = 0x0DE1;
constexpr GLenum GL_TEXTURE0                 = 0x84C0;
constexpr GLenum GL_TEXTURE_MAG_FILTER       = 0x2800;
constexpr GLenum GL_TEXTURE_MIN_FILTER       = 0x2801;
constexpr GLenum GL_TEXTURE_WRAP_S           = 0x2802;
constexpr GLenum GL_TEXTURE_WRAP_T           = 0x2803;
constexpr GLenum GL_TEXTURE_BORDER_COLOR     = 0x1004;
constexpr GLenum GL_NEAREST                  = 0x2600;
constexpr GLenum GL_LINEAR                   = 0x2601;
constexpr GLenum GL_LINEAR_MIPMAP_LINEAR     = 0x2703;
constexpr GLenum GL_REPEAT                   = 0x2901;
constexpr GLenum GL_CLAMP_TO_EDGE            = 0x812F;
constexpr GLenum GL_CLAMP_TO_BORDER          = 0x812D;

constexpr GLenum GL_ARRAY_BUFFER             = 0x8892;
constexpr GLenum GL_ELEMENT_ARRAY_BUFFER     = 0x8893;
constexpr GLenum GL_STATIC_DRAW              = 0x88E4;
constexpr GLenum GL_DYNAMIC_DRAW             = 0x88E8;

constexpr GLenum GL_FRAGMENT_SHADER          = 0x8B30;
constexpr GLenum GL_VERTEX_SHADER            = 0x8B31;
constexpr GLenum GL_COMPILE_STATUS           = 0x8B81;
constexpr GLenum GL_LINK_STATUS              = 0x8B82;
constexpr GLenum GL_INFO_LOG_LENGTH          = 0x8B84;

constexpr GLenum GL_FRAMEBUFFER              = 0x8D40;
constexpr GLenum GL_FRAMEBUFFER_COMPLETE     = 0x8CD5;
constexpr GLenum GL_DEPTH_ATTACHMENT         = 0x8D00;
constexpr GLenum GL_COLOR_ATTACHMENT0        = 0x8CE0;
constexpr GLenum GL_COLOR_ATTACHMENT1        = 0x8CE1;
constexpr GLenum GL_R8                       = 0x8229;
constexpr GLenum GL_DEPTH_STENCIL_ATTACHMENT = 0x821A;
constexpr GLenum GL_RENDERBUFFER             = 0x8D41;
constexpr GLenum GL_DEPTH24_STENCIL8         = 0x88F0;
constexpr GLenum GL_FRAMEBUFFER_BINDING      = 0x8CA6;
constexpr GLenum GL_READ_FRAMEBUFFER_BINDING = 0x8CAA;
constexpr GLenum GL_VIEWPORT                 = 0x0BA2;
constexpr GLenum GL_EXTENSIONS               = 0x1F03;
constexpr GLenum GL_NUM_EXTENSIONS           = 0x821D;

// ----------------------------------------------------------------
// Lista de funcoes: X(retorno, nome, (parametros))
// ----------------------------------------------------------------
#define VERTEX_GL_FUNCTIONS(X)                                                                  \
    /* Estado / frame */                                                                        \
    X(void,           glClear,                   (GLbitfield mask))                             \
    X(const GLubyte*, glGetStringi,              (GLenum name, GLuint index))                   \
    X(void,           glClearColor,              (GLfloat r, GLfloat g, GLfloat b, GLfloat a))  \
    X(void,           glEnable,                  (GLenum cap))                                  \
    X(void,           glDisable,                 (GLenum cap))                                  \
    X(void,           glViewport,                (GLint x, GLint y, GLsizei w, GLsizei h))      \
    X(void,           glCullFace,                (GLenum mode))                                 \
    X(void,           glPolygonMode,             (GLenum face, GLenum mode))                    \
    X(void,           glFrontFace,               (GLenum mode))                                 \
    X(void,           glDepthFunc,               (GLenum func))                                 \
    X(void,           glDepthMask,               (GLboolean flag))                              \
    X(void,           glBlendFunc,               (GLenum src, GLenum dst))                      \
    X(void,           glBlendFuncSeparate,       (GLenum srcRGB, GLenum dstRGB,                 \
                                                  GLenum srcAlpha, GLenum dstAlpha))            \
    X(void,           glColorMask,               (GLboolean r, GLboolean g, GLboolean b,        \
                                                  GLboolean a))                                 \
    X(void,           glPixelStorei,             (GLenum pname, GLint param))                   \
    X(void,           glGetIntegerv,             (GLenum pname, GLint* data))                   \
    X(const GLubyte*, glGetString,               (GLenum name))                                 \
    X(GLenum,         glGetError,                (void))                                        \
    X(void,           glReadPixels,              (GLint x, GLint y, GLsizei w, GLsizei h,       \
                                                  GLenum format, GLenum type, void* pixels))    \
    X(void,           glDrawBuffer,              (GLenum buf))                                  \
    X(void,           glDrawBuffers,             (GLsizei n, const GLenum* bufs))               \
    X(void,           glReadBuffer,              (GLenum src))                                  \
    /* Texturas */                                                                              \
    X(void,           glGenTextures,             (GLsizei n, GLuint* textures))                 \
    X(void,           glDeleteTextures,          (GLsizei n, const GLuint* textures))           \
    X(void,           glBindTexture,             (GLenum target, GLuint texture))               \
    X(void,           glActiveTexture,           (GLenum texture))                              \
    X(void,           glTexImage2D,              (GLenum target, GLint level, GLint internal,   \
                                                  GLsizei w, GLsizei h, GLint border,           \
                                                  GLenum format, GLenum type, const void* px))  \
    X(void,           glTexSubImage2D,           (GLenum target, GLint level, GLint x, GLint y, \
                                                  GLsizei w, GLsizei h, GLenum format,          \
                                                  GLenum type, const void* px))                 \
    X(void,           glTexParameteri,           (GLenum target, GLenum pname, GLint param))    \
    X(void,           glTexImage3D,              (GLenum target, GLint level, GLint internal,   \
                                                  GLsizei w, GLsizei h, GLsizei d, GLint border, \
                                                  GLenum format, GLenum type, const void* px))  \
    X(void,           glFramebufferTextureLayer, (GLenum target, GLenum attachment,             \
                                                  GLuint texture, GLint level, GLint layer))    \
    X(void,           glBlitFramebuffer,         (GLint sx0, GLint sy0, GLint sx1, GLint sy1,   \
                                                  GLint dx0, GLint dy0, GLint dx1, GLint dy1,   \
                                                  GLbitfield mask, GLenum filter))              \
    X(void,           glVertexAttribDivisor,     (GLuint index, GLuint divisor))                \
    X(void,           glDrawElementsInstanced,   (GLenum mode, GLsizei count, GLenum type,      \
                                                  const void* indices, GLsizei instances))      \
    X(void,           glTexParameterfv,          (GLenum target, GLenum pname, const GLfloat* p))\
    X(void,           glGenerateMipmap,          (GLenum target))                               \
    /* Buffers / VAO */                                                                         \
    X(void,           glGenBuffers,              (GLsizei n, GLuint* buffers))                  \
    X(void,           glDeleteBuffers,           (GLsizei n, const GLuint* buffers))            \
    X(void,           glBindBuffer,              (GLenum target, GLuint buffer))                \
    X(void,           glBufferData,              (GLenum target, GLsizeiptr size,               \
                                                  const void* data, GLenum usage))              \
    X(void,           glGenVertexArrays,         (GLsizei n, GLuint* arrays))                   \
    X(void,           glDeleteVertexArrays,      (GLsizei n, const GLuint* arrays))             \
    X(void,           glBindVertexArray,         (GLuint array))                                \
    X(void,           glEnableVertexAttribArray, (GLuint index))                                \
    X(void,           glVertexAttribPointer,     (GLuint index, GLint size, GLenum type,        \
                                                  GLboolean normalized, GLsizei stride,         \
                                                  const void* pointer))                         \
    X(void,           glBufferSubData,           (GLenum target, GLsizeiptr offset,             \
                                                  GLsizeiptr size, const void* data))           \
    X(void,           glDrawArrays,              (GLenum mode, GLint first, GLsizei count))     \
    X(void,           glDrawElements,            (GLenum mode, GLsizei count, GLenum type,      \
                                                  const void* indices))                         \
    /* Shaders */                                                                               \
    X(GLuint,         glCreateShader,            (GLenum type))                                 \
    X(void,           glShaderSource,            (GLuint shader, GLsizei count,                 \
                                                  const GLchar* const* str, const GLint* len))  \
    X(void,           glCompileShader,           (GLuint shader))                               \
    X(void,           glGetShaderiv,             (GLuint shader, GLenum pname, GLint* params))  \
    X(void,           glGetShaderInfoLog,        (GLuint shader, GLsizei max, GLsizei* len,     \
                                                  GLchar* log))                                 \
    X(void,           glDeleteShader,            (GLuint shader))                               \
    X(GLuint,         glCreateProgram,           (void))                                        \
    X(void,           glAttachShader,            (GLuint program, GLuint shader))               \
    X(void,           glLinkProgram,             (GLuint program))                              \
    X(void,           glGetProgramiv,            (GLuint program, GLenum pname, GLint* params)) \
    X(void,           glGetProgramInfoLog,       (GLuint program, GLsizei max, GLsizei* len,    \
                                                  GLchar* log))                                 \
    X(void,           glDeleteProgram,           (GLuint program))                              \
    X(void,           glUseProgram,              (GLuint program))                              \
    X(GLint,          glGetUniformLocation,      (GLuint program, const GLchar* name))          \
    X(void,           glUniform1i,               (GLint location, GLint v0))                    \
    X(void,           glUniform1f,               (GLint location, GLfloat v0))                  \
    X(void,           glUniform2f,               (GLint location, GLfloat v0, GLfloat v1))      \
    X(void,           glUniform4f,               (GLint location, GLfloat x, GLfloat y,         \
                                                  GLfloat z, GLfloat w))                        \
    X(void,           glUniform3f,               (GLint location, GLfloat v0, GLfloat v1,       \
                                                  GLfloat v2))                                  \
    X(void,           glUniformMatrix4fv,        (GLint location, GLsizei count,                \
                                                  GLboolean transpose, const GLfloat* value))   \
    /* Framebuffers */                                                                          \
    X(void,           glGenFramebuffers,         (GLsizei n, GLuint* framebuffers))             \
    X(void,           glDeleteFramebuffers,      (GLsizei n, const GLuint* framebuffers))       \
    X(void,           glBindFramebuffer,         (GLenum target, GLuint framebuffer))           \
    X(void,           glFramebufferTexture2D,    (GLenum target, GLenum attachment,             \
                                                  GLenum textarget, GLuint texture,             \
                                                  GLint level))                                 \
    X(GLenum,         glCheckFramebufferStatus,  (GLenum target))                               \
    X(void,           glGenRenderbuffers,        (GLsizei n, GLuint* renderbuffers))            \
    X(void,           glDeleteRenderbuffers,     (GLsizei n, const GLuint* renderbuffers))      \
    X(void,           glBindRenderbuffer,        (GLenum target, GLuint renderbuffer))          \
    X(void,           glRenderbufferStorage,     (GLenum target, GLenum internal,               \
                                                  GLsizei w, GLsizei h))                        \
    X(void,           glFramebufferRenderbuffer, (GLenum target, GLenum attachment,             \
                                                  GLenum rbtarget, GLuint renderbuffer))

/*
    Os ponteiros ficam num "inline namespace": no codigo voce escreve
    glClear(...) normalmente, mas o simbolo gerado e VertexGL::glClear,
    entao nao colide com o glClear exportado pela libGL/opengl32.
*/
inline namespace VertexGL
{
#define VERTEX_GL_DECLARE(ret, name, params)          \
    using PFN_##name = ret (VERTEX_GLAPI*) params;    \
    extern PFN_##name name;

    VERTEX_GL_FUNCTIONS(VERTEX_GL_DECLARE)

#undef VERTEX_GL_DECLARE
}

namespace Vertex
{
    namespace GL
    {
        // Carrega todas as funcoes. Precisa de um contexto OpenGL atual.
        // es: OpenGL ES 3.0, que nao tem glPolygonMode nem glDrawBuffer
        // (esses ficam nulos e o backend nao os chama).
        bool Load(bool es = false);

        // Zera os ponteiros (chamado quando o contexto e destruido).
        void Unload();

        // true entre Load() e Unload(). Usado pelos destrutores para
        // nao chamar OpenGL sem contexto.
        bool IsLoaded();

        // Imprime erros pendentes do OpenGL (util para depurar).
        bool CheckError(const char* where);

        // Filtro anisotropico (texturas nitidas vistas de lado, como o chao).
        // Liga ate 8x na textura ligada em 'target' se a placa tiver; senao nada.
        void ApplyAnisotropy(GLenum target);
    }
}
