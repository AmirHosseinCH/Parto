add_subdirectory(third_party/glad)

set(PARTO_SOURCES
	renderengine.cpp
	scene.cpp
	bvh.cpp
	bvh.h
	gl/program.cpp
	gl/program.h
	gl/objects.h
)

add_library(Parto SHARED
	${PARTO_SOURCES})
add_library(Parto::Parto ALIAS Parto)

target_sources(Parto PUBLIC
	FILE_SET HEADERS
	BASE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}/include
	FILES
	include/parto/renderengine.h
	include/parto/scene.h
	include/parto/sphere.h
	include/parto/camera.h
	include/parto/math.h
	include/parto/material.h
	include/parto/mesh.h
	include/parto/object.h
	include/parto/image.h
	include/parto/light.h
)

target_compile_features(Parto PUBLIC cxx_std_23)

parto_target_defaults(Parto)

target_link_libraries(Parto PRIVATE parto_glad)

parto_embed_shaders(Parto
	OUTPUT embedded_shaders.h
	SOURCES
	shaders/pathtrace.comp
	shaders/display.comp
)

generate_export_header(Parto
	BASE_NAME parto
	EXPORT_FILE_NAME include/parto/export.h
)

target_sources(Parto PUBLIC
	FILE_SET HEADERS
	BASE_DIRS ${CMAKE_CURRENT_BINARY_DIR}/include/
	FILES
	${CMAKE_CURRENT_BINARY_DIR}/include/parto/export.h
)
