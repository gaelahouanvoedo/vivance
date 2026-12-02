# Compile des shaders GLSL en SPIR-V à côté de l'exécutable : afl_add_shaders(<cible> <fichiers...>)
function(afl_add_shaders target)
    set(outputs)
    # Fichiers inclus (#include) : tout .glsl du dossier ; un changement recompile tous les shaders.
    file(GLOB includes CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/shaders/*.glsl)
    foreach(source IN LISTS ARGN)
        get_filename_component(name ${source} NAME)
        set(output ${AFL_SHADER_OUTPUT_DIR}/${name}.spv)
        add_custom_command(
            OUTPUT ${output}
            COMMAND ${CMAKE_COMMAND} -E make_directory ${AFL_SHADER_OUTPUT_DIR}
            COMMAND $<TARGET_FILE:glslang-standalone> -V --target-env vulkan1.3 -o ${output} ${source}
            DEPENDS ${source} ${includes} glslang-standalone
            COMMENT "Shader ${name}"
            VERBATIM)
        list(APPEND outputs ${output})
    endforeach()
    add_custom_target(${target}_shaders DEPENDS ${outputs})
    add_dependencies(${target} ${target}_shaders)
endfunction()
