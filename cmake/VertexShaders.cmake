# Programas de shader da engine (vertex + fragment). Cada um vira SPIR-V para o
# backend Vulkan em <bin>/Shaders/spirv/<nome>/ (vert.spv, frag.spv, reflection.txt).
# O backend OpenGL continua lendo os .vert/.frag direto de Shaders/.
#
# Programa novo: acrescente uma linha aqui (nome  vertex  fragment).

set(VERTEX_SHADER_PROGRAMS
    "basic            basic.vert             basic.frag"
    "shadow           shadow.vert            shadow.frag"
    "sky              fullscreen.vert        sky.frag"
    "post             fullscreen.vert        post.frag"
    "fxaa             fullscreen.vert        fxaa.frag"
    "bloom_down       fullscreen.vert        bloom_down.frag"
    "bloom_up         fullscreen.vert        bloom_up.frag"
    "ssao             fullscreen.vert        ssao.frag"
    "particle         particle.vert          particle.frag"
    "impostor_capture impostor_capture.vert  impostor_capture.frag"
    "debug            debug.vert             debug.frag"
    "line             line.vert              line.frag"
    "outline          outline.vert           outline.frag"
    "ui               ui.vert                ui.frag"
)

# Cria o alvo Vertex_ShadersSPIRV. out_root = pasta de saida (bin/Shaders/spirv).
function(vertex_add_spirv_shaders out_root)
    set(outputs "")

    foreach(entry IN LISTS VERTEX_SHADER_PROGRAMS)
        string(REGEX REPLACE " +" ";" fields "${entry}")
        list(GET fields 0 name)
        list(GET fields 1 vert)
        list(GET fields 2 frag)

        set(src_vert "${CMAKE_CURRENT_SOURCE_DIR}/Shaders/${vert}")
        set(src_frag "${CMAKE_CURRENT_SOURCE_DIR}/Shaders/${frag}")
        set(out_dir "${out_root}/${name}")

        add_custom_command(
            OUTPUT "${out_dir}/vert.spv" "${out_dir}/frag.spv" "${out_dir}/reflection.txt" "${out_dir}/gl/vert.spv"
            COMMAND ${CMAKE_COMMAND}
                -DGLSLANG=${VERTEX_GLSLANG}
                -DSPIRV_VAL=${VERTEX_SPIRV_VAL}
                -DVERT=${src_vert}
                -DFRAG=${src_frag}
                -DOUT_DIR=${out_dir}
                -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CompileShader.cmake"
            DEPENDS "${src_vert}" "${src_frag}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CompileShader.cmake"
            COMMENT "SPIR-V: ${name}"
            VERBATIM
        )

        list(APPEND outputs "${out_dir}/vert.spv" "${out_dir}/frag.spv" "${out_dir}/reflection.txt")
    endforeach()

    add_custom_target(Vertex_ShadersSPIRV ALL DEPENDS ${outputs})
endfunction()
