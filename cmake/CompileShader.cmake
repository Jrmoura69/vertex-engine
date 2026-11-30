# Compila um programa (vertex + fragment) para SPIR-V (Vulkan 1.3) e guarda
# a reflexao (onde fica cada uniform e o binding de cada textura).
#
# Rodado pelo build (cmake -P) para cada programa listado em VertexShaders.cmake:
#   -DGLSLANG=... -DSPIRV_VAL=... -DVERT=... -DFRAG=... -DOUT_DIR=...
#
# Saida em OUT_DIR: vert.spv, frag.spv, reflection.txt e as fontes originais
# (source.vert, source.frag), que o backend usa para achar o programa certo
# quando o Shader entrega o texto GLSL.
#
# Profundidade: no OpenGL o z vai de -1 a 1; no Vulkan, de 0 a 1. O build
# gera vulkan.vert = o vertex shader original com um main() por fora que
# converte o z no fim. Os arquivos em Shaders/ nao mudam, e a profundidade
# gravada fica igual a do OpenGL (sombras, agua e SSAO leem os mesmos numeros).
#
# -R: modo "relaxado" do glslang para Vulkan. Os shaders continuam em GLSL 3.30
#     com uniforms soltos (como no OpenGL); o glslang junta todos num bloco
#     (gl_DefaultUniformBlock) e o backend Vulkan preenche esse bloco pela
#     reflexao. Assim o MESMO arquivo serve para os dois backends.
#
# Bindings fixos (set 0): o bloco de uniforms (VertexUniforms) no 0 e as
# texturas a partir do 1. Sem isso o glslang chegava a dar o mesmo numero
# para o bloco e para a primeira textura (erro no Vulkan).

foreach(var GLSLANG VERT FRAG OUT_DIR)
    if(NOT DEFINED ${var})
        message(FATAL_ERROR "CompileShader.cmake: falta -D${var}")
    endif()
endforeach()

file(MAKE_DIRECTORY "${OUT_DIR}")
file(REMOVE "${OUT_DIR}/vert.spv" "${OUT_DIR}/frag.spv" "${OUT_DIR}/reflection.txt")

# ---- vulkan.vert: original + ajuste do z ----
file(READ "${VERT}" vertex_source)
string(REGEX MATCH "^[^\n]*#version[^\n]*\n" version_line "${vertex_source}")
if(NOT version_line)
    message(FATAL_ERROR "Shader sem #version na primeira linha: ${VERT}")
endif()
string(LENGTH "${version_line}" version_length)
string(SUBSTRING "${vertex_source}" ${version_length} -1 vertex_body)
file(WRITE "${OUT_DIR}/vulkan.vert"
    "${version_line}#define main VertexOriginalMain\n#line 2\n${vertex_body}\n"
    "#undef main\n"
    "// Vulkan: z de [-1, 1] (OpenGL) para [0, 1]\n"
    "void main()\n{\n    VertexOriginalMain();\n    gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;\n}\n")

configure_file("${VERT}" "${OUT_DIR}/source.vert" COPYONLY)
configure_file("${FRAG}" "${OUT_DIR}/source.frag" COPYONLY)

execute_process(
    COMMAND "${GLSLANG}" -V -R --aml --amb --target-env vulkan1.3
            --set-default-uniform-block VertexUniforms 0 0
            --shift-texture-binding 1 --shift-sampler-binding 1
            -l "${OUT_DIR}/vulkan.vert" "${FRAG}" -q
    WORKING_DIRECTORY "${OUT_DIR}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE errors
)

if(NOT result EQUAL 0 OR NOT EXISTS "${OUT_DIR}/vert.spv" OR NOT EXISTS "${OUT_DIR}/frag.spv")
    message(FATAL_ERROR "Shader nao compilou para SPIR-V: ${VERT} + ${FRAG}\n${output}\n${errors}")
endif()

file(WRITE "${OUT_DIR}/reflection.txt" "${output}")

# Versao com o z do OpenGL (sem a conversao), em gl/: placas com
# VK_EXT_depth_clip_control usam esta e convertem o z como o OpenGL
# (mesma conta, mesma profundidade bit a bit).
file(MAKE_DIRECTORY "${OUT_DIR}/gl")
file(REMOVE "${OUT_DIR}/gl/vert.spv" "${OUT_DIR}/gl/frag.spv")
execute_process(
    COMMAND "${GLSLANG}" -V -R --aml --amb --target-env vulkan1.3
            --set-default-uniform-block VertexUniforms 0 0
            --shift-texture-binding 1 --shift-sampler-binding 1
            -l "${VERT}" "${FRAG}"
    WORKING_DIRECTORY "${OUT_DIR}/gl"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE errors
)
if(NOT result EQUAL 0 OR NOT EXISTS "${OUT_DIR}/gl/vert.spv")
    message(FATAL_ERROR "Shader nao compilou para SPIR-V (z do OpenGL): ${VERT}\n${output}\n${errors}")
endif()
file(REMOVE "${OUT_DIR}/gl/frag.spv")   # o fragment e o mesmo

# Confere se o SPIR-V e valido (quando o spirv-val existe).
if(SPIRV_VAL)
    foreach(stage vert frag gl/vert)
        execute_process(
            COMMAND "${SPIRV_VAL}" --target-env vulkan1.3 "${OUT_DIR}/${stage}.spv"
            RESULT_VARIABLE valid
            ERROR_VARIABLE invalid
        )
        if(NOT valid EQUAL 0)
            message(FATAL_ERROR "SPIR-V invalido (${stage}): ${VERT} + ${FRAG}\n${invalid}")
        endif()
    endforeach()
endif()
