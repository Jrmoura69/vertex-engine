#pragma once

// Versao da engine (vem do project(VERSION ...) do CMakeLists.txt).
// Vai gravada nos arquivos (cena, projeto, prefab...) e aparece no editor.

#ifndef VERTEX_VERSION
#define VERTEX_VERSION "dev"
#endif

namespace Vertex
{
    inline constexpr const char* EngineVersion = VERTEX_VERSION;
}
