#include "GL.h"

#include <SDL3/SDL.h>

#include <cstring>
#include <iostream>

inline namespace VertexGL
{
#define VERTEX_GL_DEFINE(ret, name, params) PFN_##name name = nullptr;
    VERTEX_GL_FUNCTIONS(VERTEX_GL_DEFINE)
#undef VERTEX_GL_DEFINE
}

namespace
{
    bool glLoaded = false;
}

namespace Vertex
{
    namespace GL
    {
        bool Load(bool es)
        {
            bool ok = true;

            // Funcoes que o OpenGL ES 3.0 nao tem.
            auto optional = [es](const char* name)
            {
                return es && (std::strcmp(name, "glPolygonMode") == 0 || std::strcmp(name, "glDrawBuffer") == 0);
            };

            // SDL_GL_GetProcAddress devolve SDL_FunctionPointer (ponteiro de
            // funcao). reinterpret_cast entre ponteiros de funcao e valido.
#define VERTEX_GL_LOAD(ret, name, params)                                       \
            name = optional(#name) ? nullptr                                    \
                 : reinterpret_cast<PFN_##name>(SDL_GL_GetProcAddress(#name));  \
            if (!name && !optional(#name))                                      \
            {                                                                   \
                std::cerr << "OpenGL: funcao nao encontrada: " #name "\n";     \
                ok = false;                                                     \
            }

            VERTEX_GL_FUNCTIONS(VERTEX_GL_LOAD)

#undef VERTEX_GL_LOAD

            glLoaded = ok;

            if (!ok)
            {
                Unload();
            }

            return ok;
        }

        void Unload()
        {
#define VERTEX_GL_UNLOAD(ret, name, params) name = nullptr;
            VERTEX_GL_FUNCTIONS(VERTEX_GL_UNLOAD)
#undef VERTEX_GL_UNLOAD

            glLoaded = false;
        }

        bool IsLoaded()
        {
            return glLoaded;
        }

        bool CheckError(const char* where)
        {
            if (!glLoaded)
            {
                return false;
            }

            bool hadError = false;

            for (GLenum error = glGetError(); error != GL_NO_ERROR; error = glGetError())
            {
                std::cerr << "OpenGL erro 0x" << std::hex << error << std::dec
                          << " em " << (where ? where : "?") << "\n";
                hadError = true;
            }

            return hadError;
        }
    }

    namespace GL
    {
        void ApplyAnisotropy(GLenum target)
        {
            // GL_MAX_TEXTURE_MAX_ANISOTROPY / GL_TEXTURE_MAX_ANISOTROPY
            // (padrao no OpenGL 4.6; extensao em quase todas as placas).
            static int maximum = -1;

            if (maximum < 0)
            {
                GLint value = 0;
                glGetIntegerv(0x84FF, &value);
                maximum = glGetError() == GL_NO_ERROR ? value : 0;
            }

            if (maximum > 1)
            {
                glTexParameteri(target, 0x84FE, maximum < 8 ? maximum : 8);
            }
        }
    }
}
