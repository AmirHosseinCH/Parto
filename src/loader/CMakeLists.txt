find_package(assimp 5.3 CONFIG REQUIRED)

add_library(PartoLoader SHARED
	modelloader.cpp
	stbimage.cpp
)
add_library(Parto::Loader ALIAS PartoLoader)

target_sources(PartoLoader PUBLIC
	FILE_SET HEADERS
	BASE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}/include
	FILES
	include/parto/modelloader.h
)

parto_target_defaults(PartoLoader)

target_link_libraries(PartoLoader PUBLIC Parto::Parto PRIVATE assimp::assimp)

target_include_directories(PartoLoader SYSTEM PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb)

generate_export_header(PartoLoader
	BASE_NAME parto_loader
	EXPORT_FILE_NAME include/parto/loader_export.h
)

target_sources(PartoLoader PUBLIC
	FILE_SET HEADERS
	BASE_DIRS ${CMAKE_CURRENT_BINARY_DIR}/include
	FILES
	${CMAKE_CURRENT_BINARY_DIR}/include/parto/loader_export.h
)
