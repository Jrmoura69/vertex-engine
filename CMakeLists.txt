cmake_minimum_required(VERSION 3.20)

project(VertexEngine
    VERSION 0.9.0
    LANGUAGES C CXX
)

# C++20: exigido pela biblioteca EnTT 4.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ------------------------------------------------------------------
# Saida: o executavel e as DLLs/.so do SDL vao para a MESMA pasta.
# Assim nao e preciso copiar DLL manualmente.
#   Visual Studio: build/bin/Debug, build/bin/Release ...
#   Ninja/Make:    build/bin
# ------------------------------------------------------------------
# ------------------------------------------------------------------
# Windows: runtime do C++ embutida nos executaveis (/MT). Assim o jogo
# exportado roda num PC sem o "Visual C++ Redistributable" instalado.
# (O SDL3 no Windows ja nao usa a runtime do C.)
# ------------------------------------------------------------------
option(VERTEX_STATIC_MSVC_RUNTIME "Windows: embutir a runtime do C++ (sem VC++ Redistributable)" ON)

if(MSVC AND VERTEX_STATIC_MSVC_RUNTIME)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# Android: o Gradle escolhe onde ficam as .so (e as coloca no APK de la).
if(NOT ANDROID)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
endif()

# ------------------------------------------------------------------
# SDL3
# ------------------------------------------------------------------
set(SDL_SHARED        ON  CACHE BOOL "" FORCE)
set(SDL_STATIC        OFF CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY  OFF CACHE BOOL "" FORCE)
set(SDL_TESTS         OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES      OFF CACHE BOOL "" FORCE)

add_subdirectory(External/SDL3-3.4.16 EXCLUDE_FROM_ALL)

# ------------------------------------------------------------------
# SDL3_image
# Sem bibliotecas externas: PNG/JPG/BMP/TGA sao lidos pelo stb_image
# embutido. Formatos que precisam de libs externas ficam desligados.
# ------------------------------------------------------------------
set(SDLIMAGE_VENDORED   OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_SAMPLES    OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_TESTS      OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_INSTALL    OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_PNG_LIBPNG OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_AVIF       OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_JXL        OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_TIF        OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_WEBP       OFF CACHE BOOL "" FORCE)

add_subdirectory(External/SDL3_image-3.4.6 EXCLUDE_FROM_ALL)

# ------------------------------------------------------------------
# Bibliotecas de um arquivo so (audio, fontes, glTF).
# Ficam numa biblioteca separada: compilam uma vez e sem os avisos
# rigorosos usados no codigo da engine.
# ------------------------------------------------------------------
add_library(VertexThirdParty STATIC
    External/miniaudio/miniaudio_impl.c
    External/stb/stb_truetype_impl.c
    External/cgltf/cgltf_impl.c
)

target_include_directories(VertexThirdParty SYSTEM PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/External/miniaudio"
    "${CMAKE_CURRENT_SOURCE_DIR}/External/stb"
    "${CMAKE_CURRENT_SOURCE_DIR}/External/cgltf"
)

# Audio OGG: basta colocar o stb_vorbis.c (github.com/nothings/stb) em External/stb.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/External/stb/stb_vorbis.c")
    target_compile_definitions(VertexThirdParty PRIVATE VERTEX_HAS_STB_VORBIS)
    target_compile_definitions(VertexThirdParty PUBLIC VERTEX_HAS_OGG)
    message(STATUS "Vertex: audio OGG ligado (stb_vorbis.c encontrado)")
else()
    message(STATUS "Vertex: audio OGG desligado (falta External/stb/stb_vorbis.c)")
endif()

if(MSVC)
    target_compile_options(VertexThirdParty PRIVATE /W0)
    target_compile_definitions(VertexThirdParty PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(VertexThirdParty PRIVATE -w)
endif()

# O miniaudio precisa das bibliotecas de som/threads do sistema.
if(APPLE)
    target_link_libraries(VertexThirdParty PUBLIC
        "-framework CoreFoundation" "-framework CoreAudio" "-framework AudioToolbox")
elseif(UNIX)
    find_package(Threads REQUIRED)
    target_link_libraries(VertexThirdParty PUBLIC Threads::Threads ${CMAKE_DL_LIBS} m)
endif()

# ------------------------------------------------------------------
# Dear ImGui (branch DOCKING, nao a master) + ImGuizmo.
# Janelas de ferramentas (F1) e, na fase 2, o editor visual.
# ------------------------------------------------------------------
add_library(VertexImGui STATIC
    External/imgui/imgui.cpp
    External/imgui/imgui_demo.cpp
    External/imgui/imgui_draw.cpp
    External/imgui/imgui_tables.cpp
    External/imgui/imgui_widgets.cpp
    External/imgui/backends/imgui_impl_sdl3.cpp
    External/imgui/backends/imgui_impl_opengl3.cpp
    External/ImGuizmo/ImGuizmo.cpp
)

target_include_directories(VertexImGui SYSTEM PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/External/imgui"
    "${CMAKE_CURRENT_SOURCE_DIR}/External/imgui/backends"
    "${CMAKE_CURRENT_SOURCE_DIR}/External/ImGuizmo"
)

target_link_libraries(VertexImGui PUBLIC SDL3::SDL3 ${CMAKE_DL_LIBS})

# Android/iOS: o backend OpenGL do ImGui fala OpenGL ES 3 direto (sem libGL).
if(ANDROID)
    target_compile_definitions(VertexImGui PUBLIC IMGUI_IMPL_OPENGL_ES3)
    target_link_libraries(VertexImGui PUBLIC GLESv3)
endif()

if(MSVC)
    target_compile_options(VertexImGui PRIVATE /W0 /utf-8)
else()
    target_compile_options(VertexImGui PRIVATE -w)
endif()

# ------------------------------------------------------------------
# Lua 5.4.8 (linguagem dos scripts) + sol2 3.3.0 (ponte Lua <-> C++).
# A Lua e compilada como C, sem o interpretador (lua.c) nem o luac.c.
#   #include <sol/sol.hpp>   (so em Engine/Scripting/ScriptSystem.cpp)
# ------------------------------------------------------------------
file(GLOB VERTEX_LUA_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/External/lua-5.4.8/src/*.c")
list(FILTER VERTEX_LUA_SOURCES EXCLUDE REGEX "/(lua|luac)\\.c$")

add_library(VertexLua STATIC ${VERTEX_LUA_SOURCES})
set_target_properties(VertexLua PROPERTIES LINKER_LANGUAGE C)

target_include_directories(VertexLua SYSTEM PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/External/lua-5.4.8/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/External/sol2/include"
)

if(UNIX AND NOT APPLE)
    # os.tmpname / io.popen como no Makefile oficial (linux).
    target_compile_definitions(VertexLua PRIVATE LUA_USE_LINUX)
    target_link_libraries(VertexLua PUBLIC m ${CMAKE_DL_LIBS})
elseif(APPLE)
    target_compile_definitions(VertexLua PRIVATE LUA_USE_MACOSX)
endif()

if(MSVC)
    target_compile_options(VertexLua PRIVATE /W0)
else()
    target_compile_options(VertexLua PRIVATE -w)
endif()

# ------------------------------------------------------------------
# Bibliotecas so de cabecalho: nlohmann/json e EnTT.
#   #include <json.hpp>
#   #include <entt/entt.hpp>
# ------------------------------------------------------------------
add_library(VertexHeaderLibs INTERFACE)

target_include_directories(VertexHeaderLibs SYSTEM INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/External/nlohmann"
    "${CMAKE_CURRENT_SOURCE_DIR}/External/entt/src"
)

# ------------------------------------------------------------------
# Jolt Physics: fisica completa (rotacao, objetos tombando, etc.).
#
# VERTEX_USE_JOLT=OFF volta para a fisica simples da propria engine
# (compila bem mais rapido; util em maquinas fracas):
#   cmake -S . -B build -DVERTEX_USE_JOLT=OFF
# ------------------------------------------------------------------
option(VERTEX_USE_JOLT "Usa a Jolt Physics em vez da fisica simples" ON)

if(VERTEX_USE_JOLT)
    # As opcoes abaixo precisam combinar com o resto do projeto.
    set(JPH_BUILD_SHARED_LIBS           OFF CACHE BOOL "" FORCE) # embutida no executavel
    # A Jolt usa a mesma runtime do resto (senao o link falha no Windows).
    set(USE_STATIC_MSVC_RUNTIME_LIBRARY ${VERTEX_STATIC_MSVC_RUNTIME} CACHE BOOL "" FORCE)
    set(OVERRIDE_CXX_FLAGS              OFF CACHE BOOL "" FORCE)
    set(GENERATE_DEBUG_SYMBOLS          OFF CACHE BOOL "" FORCE)
    set(INTERPROCEDURAL_OPTIMIZATION    OFF CACHE BOOL "" FORCE)
    set(ENABLE_ALL_WARNINGS             OFF CACHE BOOL "" FORCE)
    set(ENABLE_INSTALL                  OFF CACHE BOOL "" FORCE)
    set(CPP_RTTI_ENABLED                ON  CACHE BOOL "" FORCE) # a engine usa RTTI
    set(CPP_EXCEPTIONS_ENABLED          ON  CACHE BOOL "" FORCE)
    set(FLOATING_POINT_EXCEPTIONS_ENABLED OFF CACHE BOOL "" FORCE)
    set(ENABLE_OBJECT_STREAM            OFF CACHE BOOL "" FORCE)
    set(DEBUG_RENDERER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
    set(PROFILER_IN_DEBUG_AND_RELEASE   OFF CACHE BOOL "" FORCE)
    set(JPH_USE_DX12                    OFF CACHE BOOL "" FORCE)
    set(JPH_USE_VK                      OFF CACHE BOOL "" FORCE)
    set(JPH_USE_MTL                     OFF CACHE BOOL "" FORCE)
    set(JPH_USE_CPU_COMPUTE             OFF CACHE BOOL "" FORCE)

    # So SSE4.2: roda em qualquer PC dos ultimos ~15 anos. AVX2 seria
    # um pouco mais rapido, mas o jogo nao abriria em CPUs antigas.
    set(USE_AVX    OFF CACHE BOOL "" FORCE)
    set(USE_AVX2   OFF CACHE BOOL "" FORCE)
    set(USE_AVX512 OFF CACHE BOOL "" FORCE)
    set(USE_LZCNT  OFF CACHE BOOL "" FORCE)
    set(USE_TZCNT  OFF CACHE BOOL "" FORCE)
    set(USE_F16C   OFF CACHE BOOL "" FORCE)
    set(USE_FMADD  OFF CACHE BOOL "" FORCE)

    add_subdirectory(External/JoltPhysics/Build EXCLUDE_FROM_ALL)
endif()

# ------------------------------------------------------------------
# Vertex Engine
# Qualquer .cpp/.h novo dentro de Engine/ entra automaticamente.
#
# O codigo da engine vira uma biblioteca (VertexCore), usada tanto
# pelo executavel do jogo quanto pelo de testes.
# ------------------------------------------------------------------
file(GLOB_RECURSE VERTEX_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Engine/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Engine/*.h"
)

list(FILTER VERTEX_SOURCES EXCLUDE REGEX "Engine/Core/main\\.cpp$")

# ------------------------------------------------------------------
# Vulkan (backend novo da RHI, Engine/RHI/Vulkan). Precisa do compilador
# de shader glslangValidator (Vulkan SDK; no Linux, pacote glslang-tools)
# para gerar o SPIR-V. Sem ele, so o OpenGL e compilado.
# ------------------------------------------------------------------
option(VERTEX_VULKAN "Compila o backend Vulkan da RHI" ON)

# Android (por enquanto): so OpenGL ES 3.0, e nada dos executaveis de PC.
if(ANDROID)
    set(VERTEX_VULKAN OFF)
    set(VERTEX_BUILD_TESTS OFF CACHE BOOL "" FORCE)
endif()

if(VERTEX_VULKAN)
    find_program(VERTEX_GLSLANG NAMES glslangValidator glslang HINTS "$ENV{VULKAN_SDK}/bin" "$ENV{VULKAN_SDK}/Bin")
    find_program(VERTEX_SPIRV_VAL NAMES spirv-val HINTS "$ENV{VULKAN_SDK}/bin" "$ENV{VULKAN_SDK}/Bin")

    if(NOT VERTEX_GLSLANG)
        message(WARNING "glslangValidator nao encontrado: o backend Vulkan fica desligado (instale o Vulkan SDK ou glslang-tools).")
        set(VERTEX_VULKAN OFF)
    endif()
endif()

if(NOT VERTEX_VULKAN)
    list(FILTER VERTEX_SOURCES EXCLUDE REGEX "Engine/RHI/Vulkan/")
endif()

# O VMA e codigo de terceiros: compila na VertexVulkanLibs (sem -Wpedantic).
list(FILTER VERTEX_SOURCES EXCLUDE REGEX "Engine/RHI/Vulkan/VmaImplementation\\.cpp$")

file(GLOB VERTEX_SHADERS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Shaders/*"
)

add_library(VertexCore STATIC ${VERTEX_SOURCES} ${VERTEX_SHADERS})

source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${VERTEX_SOURCES} ${VERTEX_SHADERS})

target_include_directories(VertexCore PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/Engine")

# Pasta do projeto: o Engine grava cenas salvas tambem aqui, para nao
# serem apagadas quando o build copia Assets/ para junto do executavel.
target_compile_definitions(VertexCore PRIVATE VERTEX_PROJECT_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(VertexCore PUBLIC VERTEX_VERSION="${PROJECT_VERSION}")

# OpenGL NAO e linkado: todas as funcoes sao carregadas em tempo de
# execucao via SDL_GL_GetProcAddress (veja Engine/RHI/OpenGL/GL.cpp).
target_link_libraries(VertexCore
    PUBLIC
        SDL3::SDL3
        SDL3_image::SDL3_image
        VertexThirdParty
        VertexImGui
        VertexHeaderLibs
        VertexLua
)

if(VERTEX_VULKAN)
    # Cabecalhos oficiais, volk (carrega as funcoes do driver; nada e linkado)
    # e VMA (memoria da placa). Versoes em External/VULKAN_VERSIONS.txt.
    add_library(VertexVulkanLibs STATIC External/volk-1.4.363/volk.c Engine/RHI/Vulkan/VmaImplementation.cpp)
    target_include_directories(VertexVulkanLibs SYSTEM PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/External/Vulkan-Headers-1.4.363/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/External/volk-1.4.363"
        "${CMAKE_CURRENT_SOURCE_DIR}/External/VulkanMemoryAllocator-3.5.0/include"
    )
    target_compile_definitions(VertexVulkanLibs PUBLIC VK_NO_PROTOTYPES)
    if(NOT WIN32)
        target_link_libraries(VertexVulkanLibs PUBLIC ${CMAKE_DL_LIBS})
    endif()

    # Backend Vulkan do Dear ImGui (mesmo commit do imgui de External/imgui:
    # veja External/imgui/VERSAO.txt), usando o volk.
    add_library(VertexImGuiVulkan STATIC External/imgui/backends/imgui_impl_vulkan.cpp)
    target_link_libraries(VertexImGuiVulkan PUBLIC VertexImGui VertexVulkanLibs)
    target_compile_definitions(VertexImGuiVulkan PUBLIC IMGUI_IMPL_VULKAN_USE_VOLK)
    if(MSVC)
        target_compile_options(VertexImGuiVulkan PRIVATE /W0 /utf-8)
    else()
        target_compile_options(VertexImGuiVulkan PRIVATE -w)
    endif()

    target_link_libraries(VertexCore PUBLIC VertexVulkanLibs VertexImGuiVulkan)
    target_compile_definitions(VertexCore PUBLIC VERTEX_VULKAN)
    message(STATUS "Vertex: backend Vulkan ligado (shaders com ${VERTEX_GLSLANG})")
endif()

if(VERTEX_USE_JOLT)
    target_link_libraries(VertexCore PUBLIC Jolt)

    # SYSTEM: os avisos rigorosos da engine nao valem para os headers da Jolt.
    target_include_directories(VertexCore SYSTEM PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/External/JoltPhysics")
    target_compile_definitions(VertexCore PUBLIC VERTEX_USE_JOLT)
endif()

if(MSVC)
    # /bigobj: o sol2 gera muitas funcoes num arquivo so.
    target_compile_options(VertexCore PRIVATE /W4 /utf-8 /permissive- /bigobj)
    target_compile_definitions(VertexCore PUBLIC _CRT_SECURE_NO_WARNINGS NOMINMAX)
else()
    target_compile_options(VertexCore PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(Vertex_Engine Engine/Core/main.cpp)
target_link_libraries(Vertex_Engine PRIVATE VertexCore)

# Icone (logo da Vertex) no arquivo .exe.
if(WIN32)
    target_sources(Vertex_Engine PRIVATE Resources/vertex.rc)
endif()

if(MSVC)
    target_compile_options(Vertex_Engine PRIVATE /W4 /utf-8 /permissive-)
endif()

# ------------------------------------------------------------------
# Copia Shaders/ e Assets/ para junto do executavel a CADA build
# (antes so copiava quando o executavel era religado, e arquivos novos
# em Assets/ nao chegavam la).
# ------------------------------------------------------------------
get_property(VERTEX_MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)

if(VERTEX_MULTI_CONFIG)
    set(VERTEX_BIN_DIR "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/$<CONFIG>") # Visual Studio: bin/Debug, bin/Release
else()
    set(VERTEX_BIN_DIR "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
endif()

add_custom_target(Vertex_CopyAssets ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/Shaders" "${VERTEX_BIN_DIR}/Shaders"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/Assets" "${VERTEX_BIN_DIR}/Assets"
    # Guias e tutoriais lidos pelo editor (Ajuda > Guias, Hub > Aprender).
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/docs" "${VERTEX_BIN_DIR}/docs"
    COMMENT "Copiando Shaders, Assets e docs para a pasta do executavel..."
)

add_dependencies(Vertex_Engine Vertex_CopyAssets)

# SPIR-V dos shaders para o backend Vulkan (bin/Shaders/spirv/<programa>/).
if(VERTEX_VULKAN)
    include(cmake/VertexShaders.cmake)
    vertex_add_spirv_shaders("${VERTEX_BIN_DIR}/Shaders/spirv")
    add_dependencies(Vertex_ShadersSPIRV Vertex_CopyAssets)
    add_dependencies(Vertex_Engine Vertex_ShadersSPIRV)
endif()

# ------------------------------------------------------------------
# Vertex_Player: o executavel dos jogos exportados (engine sem editor e
# sem demo). O editor copia este arquivo como "MeuJogo.exe" ao exportar.
# ------------------------------------------------------------------
add_executable(Vertex_Player Player/main.cpp)
target_link_libraries(Vertex_Player PRIVATE VertexCore)

set_target_properties(Vertex_Player PROPERTIES
    WIN32_EXECUTABLE TRUE            # Windows: sem a janela preta de console
    BUILD_RPATH "\$ORIGIN"           # Linux: acha o libSDL3.so ao lado dele
    INSTALL_RPATH "\$ORIGIN"
)

if(MSVC)
    target_compile_options(Vertex_Player PRIVATE /W4 /utf-8 /permissive-)
else()
    target_compile_options(Vertex_Player PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_dependencies(Vertex_Player Vertex_CopyAssets)
if(VERTEX_VULKAN)
    add_dependencies(Vertex_Player Vertex_ShadersSPIRV)
endif()

# ------------------------------------------------------------------
# Editor (Vertex_Editor): programa separado, onde as cenas sao montadas
# com o mouse. O codigo fica em Editor/ e NAO entra no jogo.
# VertexEditorLib = tudo menos o main.cpp (os testes tambem usam).
# ------------------------------------------------------------------
file(GLOB VERTEX_EDITOR_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/*.h"
    # Vertex Editor: camada propria de interface (componentes, comandos,
    # layouts, temas, ferramentas). So ela fala direto com o Dear ImGui.
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/Framework/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Editor/Framework/*.h"
)

list(FILTER VERTEX_EDITOR_SOURCES EXCLUDE REGEX "Editor/main\\.cpp$")

add_library(VertexEditorLib STATIC ${VERTEX_EDITOR_SOURCES})
target_include_directories(VertexEditorLib PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/Editor")
target_link_libraries(VertexEditorLib PUBLIC VertexCore)
# (VERTEX_VERSION vem do VertexCore: Engine/Core/Version.h)
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${VERTEX_EDITOR_SOURCES})

if(MSVC)
    target_compile_options(VertexEditorLib PRIVATE /W4 /utf-8 /permissive-)
else()
    target_compile_options(VertexEditorLib PRIVATE -Wall -Wextra -Wpedantic)
endif()

# ------------------------------------------------------------------
# Android: o editor e a biblioteca libmain.so que o app Java (SDLActivity)
# carrega. O projeto Gradle fica em android/ (veja docs/Android.md).
# ------------------------------------------------------------------
if(ANDROID)
    add_library(main SHARED Editor/main.cpp)
    target_link_libraries(main PRIVATE VertexEditorLib android log)
    return()
endif()

add_executable(Vertex_Editor Editor/main.cpp)
target_link_libraries(Vertex_Editor PRIVATE VertexEditorLib)

if(WIN32)
    target_sources(Vertex_Editor PRIVATE Resources/vertex.rc)
endif()

if(MSVC)
    target_compile_options(Vertex_Editor PRIVATE /W4 /utf-8 /permissive-)
endif()

# O editor usa os shaders/fontes copiados e abre o jogo no "Testar no jogo".
add_dependencies(Vertex_Editor Vertex_CopyAssets Vertex_Engine Vertex_Player)

set_target_properties(Vertex_Editor PROPERTIES
    VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:Vertex_Editor>"
)

# ------------------------------------------------------------------
# Testes automaticos. Nao abrem janela.
#   cmake --build build --target Vertex_Tests
#   build/bin/Vertex_Tests
# ------------------------------------------------------------------
option(VERTEX_BUILD_TESTS "Compila o executavel de testes" ON)

if(VERTEX_BUILD_TESTS)
    add_executable(Vertex_Tests Tests/PhysicsTests.cpp)
    target_link_libraries(Vertex_Tests PRIVATE VertexCore VertexEditorLib)

    if(VERTEX_VULKAN)
        add_dependencies(Vertex_Tests Vertex_ShadersSPIRV)
    endif()

    if(MSVC)
        target_compile_options(Vertex_Tests PRIVATE /W3 /utf-8 /permissive-)
    endif()
endif()

# Gerador do mapa de corrida (Tools/corrida): monta Assets/Scenes/corrida.vscene
# a partir dos dados de Tools/corrida/gerar_dados.py. Nao entra no jogo.
add_executable(Vertex_GerarCorrida Tools/corrida/GerarCorrida.cpp)
target_link_libraries(Vertex_GerarCorrida PRIVATE VertexCore VertexEditorLib)
if(MSVC)
    target_compile_options(Vertex_GerarCorrida PRIVATE /W3 /utf-8 /permissive-)
endif()

# Visual Studio: F5 executa o Vertex_Engine (e nao o ALL_BUILD)
# e com a pasta de trabalho correta.
set_property(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" PROPERTY VS_STARTUP_PROJECT Vertex_Engine)
set_target_properties(Vertex_Engine PROPERTIES
    VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:Vertex_Engine>"
)

# Instalacao e pacotes (cpack): cmake/VertexPackaging.cmake
include(cmake/VertexPackaging.cmake)
