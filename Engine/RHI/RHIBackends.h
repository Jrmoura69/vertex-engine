#pragma once

// Fabricas dos backends (uso interno da RHI: so RHI.cpp chama).

#include "RHI.h"

#include <memory>
#include <string>

namespace Vertex::RHI
{
    // es = OpenGL ES 3.0 (celular). O mesmo codigo, com o que o ES nao tem trocado.
    void PrepareOpenGLWindow(bool es);
    std::unique_ptr<Device> CreateOpenGLDevice(SDL_Window* window, bool es, std::string& error);

#if defined(VERTEX_VULKAN)
    std::unique_ptr<Device> CreateVulkanDevice(SDL_Window* window, std::string& error);
#endif
}
