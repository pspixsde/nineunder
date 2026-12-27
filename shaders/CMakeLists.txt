# Slang -> SPIR-V. Slang sources are the single source of truth; the .spv outputs are build
# artifacts written next to the sources (and committed as a fallback for machines without slangc).
find_program(NU_SLANGC NAMES slangc HINTS ENV VULKAN_SDK PATH_SUFFIXES Bin bin)

if(NOT NU_SLANGC)
    message(WARNING "slangc not found: using the committed shaders/*.spv. Install the Vulkan SDK (1.4.363+) to rebuild shaders.")
    return()
endif()

set(NU_SHADER_OUTPUTS "")

# nu_compile_shader(<source.slang> <stage> <entry> <output.spv> [<included file>...])
function(nu_compile_shader source stage entry output)
    set(src "${CMAKE_CURRENT_SOURCE_DIR}/${source}")
    set(out "${CMAKE_CURRENT_SOURCE_DIR}/${output}")
    # Vertex positions must come out the same in every pass (transform() in mesh.slang).
    set(flags "")
    if(stage STREQUAL "vertex")
        set(flags -fp-mode precise)
    endif()
    add_custom_command(
        OUTPUT "${out}"
        COMMAND "${NU_SLANGC}" "${src}" -matrix-layout-column-major -target spirv ${flags}
                -stage ${stage} -entry ${entry} -o "${out}"
        DEPENDS "${src}" ${ARGN}
        COMMENT "slangc ${source}:${entry} -> ${output}"
        VERBATIM
    )
    set(NU_SHADER_OUTPUTS ${NU_SHADER_OUTPUTS} "${out}" PARENT_SCOPE)
endfunction()

set(NU_MESH_INCLUDES veil.slang comb.slang)
nu_compile_shader(mesh.slang vertex   vertexMain       mesh.vert.spv ${NU_MESH_INCLUDES})
nu_compile_shader(mesh.slang fragment fragmentMain     mesh.frag.spv ${NU_MESH_INCLUDES})
nu_compile_shader(mesh.slang vertex   shadowVertexMain shadow.vert.spv ${NU_MESH_INCLUDES})
nu_compile_shader(mesh.slang vertex   skinnedVertexMain       skinned.vert.spv ${NU_MESH_INCLUDES})
nu_compile_shader(mesh.slang vertex   skinnedShadowVertexMain skinned_shadow.vert.spv ${NU_MESH_INCLUDES})
nu_compile_shader(mesh.slang vertex   depthVertexMain         depth.vert.spv ${NU_MESH_INCLUDES})
nu_compile_shader(mesh.slang vertex   skinnedDepthVertexMain  skinned_depth.vert.spv ${NU_MESH_INCLUDES})
nu_compile_shader(vale.slang vertex   valeVertexMain          vale.vert.spv ${NU_MESH_INCLUDES} mesh.slang)
nu_compile_shader(vale.slang fragment valeFragmentMain        vale.frag.spv ${NU_MESH_INCLUDES} mesh.slang)
nu_compile_shader(post.slang vertex   fullscreenMain   post.vert.spv)
nu_compile_shader(post.slang fragment downsampleMain   bloom_down.frag.spv)
nu_compile_shader(post.slang fragment upsampleMain     bloom_up.frag.spv)
nu_compile_shader(post.slang fragment compositeMain    composite.frag.spv)
nu_compile_shader(post.slang fragment aoMain           ao.frag.spv)
nu_compile_shader(post.slang fragment aoBlurMain       ao_blur.frag.spv)

add_custom_target(nu_shaders ALL DEPENDS ${NU_SHADER_OUTPUTS})
message(STATUS "slangc found (${NU_SLANGC}): shader build step enabled")
