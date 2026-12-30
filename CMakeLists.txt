cmake_minimum_required(VERSION 3.23)

project(Parto
    HOMEPAGE_URL https://github.com/AmirHosseinCH/Parto
    LANGUAGES CXX C
)

get_property(PARTO_MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(PROJECT_IS_TOP_LEVEL AND NOT PARTO_MULTI_CONFIG AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Debug, Release, RelWithDebInfo or MinSizeRel" FORCE)
endif()

include(CMakeDependentOption)
include(cmake/PartoShaders.cmake)

option(PARTO_BUILD_RENDER_JOB "Build PartoRenderJob, which renders in its own window" ${PROJECT_IS_TOP_LEVEL})
option(PARTO_BUILD_LOADER "Build PartoLoader, which reads model files with assimp" ${PROJECT_IS_TOP_LEVEL})
cmake_dependent_option(PARTO_BUILD_EXAMPLES "Build the Parto example apps" ${PROJECT_IS_TOP_LEVEL}
    "PARTO_BUILD_RENDER_JOB;PARTO_BUILD_LOADER" OFF)
cmake_dependent_option(PARTO_BUILD_TESTS "Build the Parto tests" ${PROJECT_IS_TOP_LEVEL}
    "PARTO_BUILD_RENDER_JOB;PARTO_BUILD_LOADER" OFF)

function(parto_target_defaults target)
    set_target_properties(${target} PROPERTIES
        CXX_EXTENSIONS OFF
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
    )
    target_compile_options(${target} PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra -Wpedantic>
        $<$<CXX_COMPILER_ID:MSVC>:/W4>
    )
endfunction()

include(GenerateExportHeader)

add_subdirectory(src)

if(PARTO_BUILD_RENDER_JOB)
    add_subdirectory(src/renderjob)
endif()

if(PARTO_BUILD_LOADER)
    add_subdirectory(src/loader)
endif()

if (PARTO_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

if (PARTO_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
