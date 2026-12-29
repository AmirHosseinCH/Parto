add_executable(PartoChessScene
	main.cpp)

target_compile_definitions(PartoChessScene PRIVATE PARTO_MODELS_DIR="${PROJECT_SOURCE_DIR}/examples/models")

target_link_libraries(PartoChessScene PRIVATE Parto::RenderJob Parto::Loader)
