set(PARTO_EMBED_SHADERS_SCRIPT ${CMAKE_CURRENT_LIST_DIR}/EmbedShaders.cmake)

function(parto_embed_shaders target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "OUTPUT" "SOURCES")
    if(NOT arg_OUTPUT OR NOT arg_SOURCES)
        message(FATAL_ERROR "parto_embed_shaders: OUTPUT and SOURCES are required")
    endif()

    set(output ${CMAKE_CURRENT_BINARY_DIR}/generated/${arg_OUTPUT})

    set(sources)
    foreach(source IN LISTS arg_SOURCES)
        cmake_path(ABSOLUTE_PATH source NORMALIZE)
        list(APPEND sources ${source})
    endforeach()

    list(JOIN sources "|" sourceArg)

    add_custom_command(
        OUTPUT ${output}
        COMMAND ${CMAKE_COMMAND} -D OUTPUT=${output} -D SOURCES=${sourceArg} -P ${PARTO_EMBED_SHADERS_SCRIPT}
        DEPENDS ${sources} ${PARTO_EMBED_SHADERS_SCRIPT}
        COMMENT "Embedding shaders into ${arg_OUTPUT}"
        VERBATIM
    )

    target_sources(${target} PRIVATE ${output} ${sources})
    target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
endfunction()
