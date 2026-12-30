find_package(glfw3 3.3 CONFIG REQUIRED)

function(parto_add_test name executable source)
	add_executable(${executable} ${source})
	parto_target_defaults(${executable})
	target_link_libraries(${executable} PRIVATE ${ARGN})
	target_include_directories(${executable} SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/src/loader/third_party/stb)
	target_compile_definitions(${executable} PRIVATE
		PARTO_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data"
		PARTO_TEST_REFERENCES="${CMAKE_CURRENT_SOURCE_DIR}/references"
		PARTO_MODELS_DIR="${PROJECT_SOURCE_DIR}/examples/models")
	add_test(NAME ${name} COMMAND ${executable} WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
endfunction()

parto_add_test(scene PartoSceneTest scene_test.cpp Parto::Parto)
parto_add_test(loader PartoLoaderTest loader_test.cpp Parto::Loader)
parto_add_test(engine PartoEngineTest engine_test.cpp Parto::Parto glfw)
parto_add_test(render PartoRenderTest render_test.cpp Parto::Loader glfw)
parto_add_test(renderjob PartoRenderJobTest renderjob_test.cpp Parto::RenderJob glfw)

set_tests_properties(engine render renderjob PROPERTIES LABELS gpu SKIP_RETURN_CODE 77)
