// Escolha do backend da RHI (OpenGL ou Vulkan) e o dispositivo atual.

#include "RHI.h"
#include "RHIBackends.h"

#include <SDL3/SDL.h>

#include <iostream>
#include <memory>

namespace Vertex::RHI
{
    namespace
    {
        std::unique_ptr<Device> current;
        std::string lastError;
    }

    const char* BackendName(Backend backend)
    {
        switch (backend)
        {
        case Backend::Vulkan: return "Vulkan";
        case Backend::OpenGLES: return "OpenGL ES 3.0";
        default: return "OpenGL 3.3";
        }
    }

    bool IsBackendCompiled(Backend backend)
    {
#if defined(VERTEX_VULKAN)
        (void)backend;
        return true;
#else
        return backend != Backend::Vulkan;
#endif
    }

    std::vector<Backend> BackendOrder(Preference preference)
    {
        switch (preference)
        {
        case Preference::OpenGL: return { Backend::OpenGL };
        case Preference::Vulkan: return { Backend::Vulkan };
        case Preference::OpenGLES: return { Backend::OpenGLES };
        default: break;
        }

#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
        // Celular: OpenGL ES primeiro (todo aparelho tem; o Vulkan dos
        // celulares ainda varia muito de um fabricante para outro).
        return { Backend::OpenGLES };
#endif

        if (IsBackendCompiled(Backend::Vulkan)) return { Backend::Vulkan, Backend::OpenGL };
        return { Backend::OpenGL };
    }

    bool ParsePreferenceFlag(const char* argument, Preference& out)
    {
        if (!argument) return false;
        const std::string a = argument;
        if (a == "--gl" || a == "--opengl") { out = Preference::OpenGL; return true; }
        if (a == "--vulkan") { out = Preference::Vulkan; return true; }
        if (a == "--gles") { out = Preference::OpenGLES; return true; }
        if (a == "--auto") { out = Preference::Auto; return true; }
        return false;
    }

    Preference ApplyEnvironment(Preference preference)
    {
        const char* value = SDL_getenv("VERTEX_BACKEND");
        if (!value) return preference;
        const std::string v = value;
        if (v == "gl" || v == "opengl") return Preference::OpenGL;
        if (v == "vulkan") return Preference::Vulkan;
        if (v == "gles") return Preference::OpenGLES;
        if (v == "auto") return Preference::Auto;
        return preference;
    }

    const char* PreferenceName(Preference preference)
    {
        switch (preference)
        {
        case Preference::OpenGL: return "OpenGL";
        case Preference::Vulkan: return "Vulkan";
        case Preference::OpenGLES: return "OpenGL ES";
        default: return "automatico";
        }
    }

    unsigned long long PrepareWindow(Backend backend)
    {
        if (backend == Backend::OpenGL || backend == Backend::OpenGLES)
        {
            PrepareOpenGLWindow(backend == Backend::OpenGLES);
            return SDL_WINDOW_OPENGL;
        }

        return SDL_WINDOW_VULKAN;
    }

    bool CreateDevice(Backend backend, SDL_Window* window)
    {
        current.reset();
        lastError.clear();

        if (!window)
        {
            lastError = "sem janela";
        }
        else if (backend == Backend::OpenGL || backend == Backend::OpenGLES)
        {
            current = CreateOpenGLDevice(window, backend == Backend::OpenGLES, lastError);
        }
        else
        {
#if defined(VERTEX_VULKAN)
            current = CreateVulkanDevice(window, lastError);
#else
            lastError = "a engine foi compilada sem Vulkan (falta o glslang no build)";
#endif
        }

        if (!current)
        {
            std::cerr << "RHI: " << BackendName(backend) << ": " << lastError << "\n";
            return false;
        }

        return true;
    }

    const std::string& GetLastError()
    {
        return lastError;
    }

    void DestroyDevice()
    {
        current.reset();
    }

    bool IsReady()
    {
        return current != nullptr;
    }

    Device& Get()
    {
        return *current;
    }
}
