add_library(parto_glad STATIC glad.c)

target_include_directories(parto_glad PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_link_libraries(parto_glad PRIVATE ${CMAKE_DL_LIBS})

set_target_properties(parto_glad PROPERTIES
	POSITION_INDEPENDENT_CODE ON
	C_VISIBILITY_PRESET hidden
)
