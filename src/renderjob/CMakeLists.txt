find_package(glfw3 3.3 CONFIG REQUIRED)

add_library(PartoRenderJob SHARED
	renderjob.cpp
)
add_library(Parto::RenderJob ALIAS PartoRenderJob)

target_sources(PartoRenderJob PUBLIC
	FILE_SET HEADERS
	BASE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}/include
	FILES
	include/parto/renderjob.h
)

parto_target_defaults(PartoRenderJob)

target_link_libraries(PartoRenderJob PUBLIC Parto::Parto PRIVATE glfw)

generate_export_header(PartoRenderJob
	BASE_NAME parto_renderjob
	EXPORT_FILE_NAME include/parto/renderjob_export.h
)

target_sources(PartoRenderJob PUBLIC
	FILE_SET HEADERS
	BASE_DIRS ${CMAKE_CURRENT_BINARY_DIR}/include
	FILES
	${CMAKE_CURRENT_BINARY_DIR}/include/parto/renderjob_export.h
)
